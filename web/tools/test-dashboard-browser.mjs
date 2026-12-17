/**
 * Browser-level tests for the dashboard tiles, run in headless Chrome or Edge.
 * Starts a small test server (API + WebSocket + web/src) and drives the real
 * page over the Chrome DevTools Protocol.
 *
 * Run: npm run test:browser
 * Set CHROME_PATH to choose the browser executable.
 */
import assert from "node:assert/strict";
import { spawn, spawnSync } from "node:child_process";
import { existsSync } from "node:fs";
import { mkdtemp, readFile, rm } from "node:fs/promises";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import { WebSocket, WebSocketServer } from "ws";

const webRoot = path.resolve(import.meta.dirname, "..");
const srcDir = path.join(webRoot, "src");
const MIME = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".svg": "image/svg+xml",
  ".png": "image/png",
};
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
const meterPercent = db => Math.max(0, Math.min(100, ((db + 60) / 60) * 100));

/* ---------- Test node API and WebSocket ---------- */

function baseStatus() {
  const now = Math.floor(Date.now() / 1000);
  return {
    node: "42424",
    callsign: "N0CALL",
    version: "v1.4.2-test",
    uptime: 3725,
    ports: [
      {
        label: "2 m repeater", on: true, cos: true, ctcss: true, vox: false, rx: true, ptt: false,
        timeout: false, ptt_fault: false, forced_drop: false, cos_locked: false,
        cos_src: 1, ctcss_and_cos: true, tx_left: 105,
      },
      {
        label: "Link to Mt. Ord", on: true, cos: false, ctcss: false, vox: true, rx: true, ptt: false,
        timeout: false, ptt_fault: false, forced_drop: false, cos_locked: false,
        cos_src: 2, ctcss_and_cos: false, node: "1999", link: "transceive", codec_ok: true, tot_left: 32,
      },
    ],
    mic_ptt: false,
    meters: { rx: -42, tx: -60, mic: -70, spk: -24, rx2: -80, tx2: -60 },
    net: {
      up: true, ip: "192.168.1.42", ap: false, via: "wifi", rssi: -58,
      mode: "internet", eth_present: false, eth_link: false,
    },
    reg: { enabled: true, ok: true, msg: "registered" },
    sys: {
      heap_int: 142000, heap_int_total: 327680, heap_psram: 3200000, heap_psram_total: 8388608,
      panel_spk: true, supply_low: false, supply_mv: 12000, cpu: [18, 6],
    },
    links: [
      {
        node: "1999", name: "Link to Mt. Ord", kind: "port", state: "up", mode: "transceive",
        dir: "local", permanent: false, rx: false, tx: true, up_s: 3600,
      },
      {
        node: "2000", name: "", kind: "node", state: "up", mode: "T", dir: "OUT", permanent: true,
        up_s: 600, last_keyed_s: 12, rtt: 42, jb_ms: 60, lost: 0, played: 100, jit: 6,
        rx: true, tx: false, linked: "3000",
      },
      {
        node: "2345", name: "Phone", kind: "phone", state: "up", mode: "M", dir: "IN", permanent: false,
        up_s: 95, last_keyed_s: 4, rtt: 51, jb_ms: 60, lost: 2, played: 100, jit: 14,
        rx: false, tx: true,
      },
    ],
    events: [
      { id: 1, node: "2000", msg: "connected", ok: true, age_s: 600 },
      { id: 2, node: "2345", msg: "phone app logged in", ok: false, age_s: 95 },
    ],
    ctl: {
      tx_disabled: false, link_disabled: false, user_disabled: false, tot_disabled: false,
      no_incoming: false, alt_hang: false, telem: 2, telem_setting: 2, login: null,
      login_left_s: -1, lat_left_s: -1, lat_enabled: false,
    },
    cat: {
      radio: "Icom IC-7300", ok: true, paused: false, freq: 146520000, mode: "FM",
      caps: 31, tone: 100, tone_mode: 2, err: "",
    },
    sched: {
      running: true, enable: true, dtmf_off: false, clock: "ntp",
      next: [[0, now + 3600, "Net reminder", "18:55"]],
      last: [0, now - 120, "Net reminder", "ok", ""],
    },
    dash: { act: 1, dtmf: 1, hl: 1 },
  };
}

function defaultDashData() {
  return {
    act: {
      seq: 1,
      items: [
        ["Port 1", 30, 5.2, 0],
        ["2000", 120, 10.0, 1],
        ["Mic", 45, 2.0, 0],
      ],
    },
    dtmf: {
      seq: 1,
      items: [
        [10, "radio", "*70", true, "status"],
        [20, "web", "*A1xxxxxx", false, "needs login"],
      ],
    },
    health: {
      seq: 1, every_s: 30, age_s: 5,
      v: [12000, 12100, 12200],
      rssi: [-58, -60, null],
      heap: [140, 141, 142],
      psram: [3100, 3110, 3120],
      cpu: [18, 22, 20],
    },
  };
}

async function startServer() {
  const node = {
    config: {},
    session: {},
    status: baseStatus(),
    configPosts: [],
    sockets: new Set(),
    dashData: defaultDashData(),
    dashRequests: { act: 0, dtmf: 0, health: 0 },
    connectPosts: [],
    dtmfPosts: [],
    linkDtmfPosts: [],
    disconnectPosts: [],
    catPosts: [],
    schedPosts: [],
    schedRunPosts: [],
    helpRequests: 0,
    wsMessages: [],
  };

  const json = (res, data, code = 200) => {
    res.writeHead(code, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store" });
    res.end(JSON.stringify(data));
  };
  const readBody = async req => {
    const chunks = [];
    for await (const chunk of req) chunks.push(chunk);
    return Buffer.concat(chunks);
  };

  const server = http.createServer(async (req, res) => {
    const url = new URL(req.url, `http://${req.headers.host}`);

    if (url.pathname.startsWith("/api/")) {
      try {
        if (url.pathname === "/api/session") return json(res, node.session);
        if (url.pathname === "/api/status") return json(res, node.status);
        if (url.pathname === "/api/schema") return json(res, []);
        if (url.pathname === "/api/actions") return json(res, []);
        if (url.pathname === "/api/config") {
          if (req.method === "POST") {
            const patch = JSON.parse((await readBody(req)).toString() || "{}");
            node.configPosts.push(patch);
            Object.assign(node.config, patch);
            if (patch.dash_tiles !== undefined) node.session.dash_tiles = patch.dash_tiles;
            return json(res, { saved: true, reboot_needed: false });
          }
          return json(res, node.config);
        }
        if (url.pathname === "/api/dash") {
          const kind = url.searchParams.get("k");
          node.dashRequests[kind] = (node.dashRequests[kind] || 0) + 1;
          return json(res, node.dashData[kind] || { seq: 0, items: [] });
        }
        if (url.pathname === "/api/help") {
          node.helpRequests++;
          res.writeHead(200, { "Content-Type": "text/plain; charset=utf-8" });
          return res.end("*70  read status\n*3<node>  connect\n");
        }
        if (url.pathname === "/api/time") return json(res, { ok: true });
        if (req.method === "POST") {
          const body = JSON.parse((await readBody(req)).toString() || "{}");
          if (url.pathname === "/api/connect") {
            node.connectPosts.push(body);
            const id = Math.max(0, ...node.status.events.map(event => event.id)) + 1;
            node.status.events.push({ id, node: body.node, msg: "connected", ok: true, age_s: 0 });
            return json(res, { ok: true });
          }
          if (url.pathname === "/api/dtmf") {
            node.dtmfPosts.push(body);
            return json(res, { ok: true });
          }
          if (url.pathname === "/api/link_dtmf") {
            node.linkDtmfPosts.push(body);
            return json(res, { ok: true });
          }
          if (url.pathname === "/api/disconnect") {
            node.disconnectPosts.push(body);
            return json(res, { ok: true });
          }
          if (url.pathname === "/api/cat") {
            node.catPosts.push(body);
            return json(res, { ok: true });
          }
          if (url.pathname === "/api/sched") {
            node.schedPosts.push(body);
            if (typeof body.enable === "boolean") {
              node.status.sched.enable = body.enable;
              node.config.sched_enable = body.enable ? 1 : 0;
            }
            return json(res, { ok: true });
          }
          if (url.pathname === "/api/sched/run") {
            node.schedRunPosts.push(body);
            return json(res, { ok: true });
          }
          return json(res, { error: "not found" }, 404);
        }
        return json(res, { error: "not found" }, 404);
      } catch (error) {
        return json(res, { error: error.message }, 500);
      }
    }

    if (url.pathname === "/favicon.ico") {
      res.writeHead(204).end();
      return;
    }

    const relative = url.pathname === "/" ? "index.html" : url.pathname.slice(1);
    const file = path.resolve(srcDir, relative);
    if (!file.startsWith(srcDir + path.sep) && file !== srcDir) {
      res.writeHead(403).end("Forbidden");
      return;
    }
    try {
      const body = await readFile(file);
      res.writeHead(200, {
        "Content-Type": MIME[path.extname(file)] || "application/octet-stream",
        "Cache-Control": "no-store",
      });
      res.end(body);
    } catch {
      res.writeHead(404).end("Not found");
    }
  });

  const wss = new WebSocketServer({ server, path: "/ws" });
  wss.on("connection", socket => {
    node.sockets.add(socket);
    socket.on("close", () => node.sockets.delete(socket));
    socket.on("message", data => node.wsMessages.push(data.toString()));
    socket.send(JSON.stringify({ t: "status", ...node.status }));
  });

  await new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", resolve);
  });
  const port = server.address().port;

  const broadcast = message => {
    const text = JSON.stringify(message);
    for (const socket of node.sockets) {
      if (socket.readyState === WebSocket.OPEN) socket.send(text);
    }
  };

  return {
    url: `http://127.0.0.1:${port}/`,
    state: node,
    reset({ authed = true, dashTiles, panelSpk = true, netIface = 0 } = {}) {
      node.status = baseStatus();
      node.status.sys.panel_spk = panelSpk;
      const tiles = dashTiles === undefined
        ? "connect,dtmf,links,radio,radio2,panel,node"
        : dashTiles;
      node.config = {
        net_iface: netIface,
        sched_enable: 1,
        dash_tiles: tiles,
        peers: [
          { node: "2000", name: "Club hub", host: "10.0.0.20", port: 4569 },
          { node: "3000", name: "Repeater", host: "10.0.0.30", port: 4569 },
        ],
        quick: [
          { label: "Status", cmd: "*70" },
          { label: "Parrot", cmd: "*355553" },
        ],
      };
      node.session = {
        authed,
        needs_setup: false,
        public_dash: true,
        dash_tiles: tiles,
      };
      node.configPosts = [];
      node.dashData = defaultDashData();
      node.dashRequests = { act: 0, dtmf: 0, health: 0 };
      node.connectPosts = [];
      node.dtmfPosts = [];
      node.linkDtmfPosts = [];
      node.disconnectPosts = [];
      node.catPosts = [];
      node.schedPosts = [];
      node.schedRunPosts = [];
      node.helpRequests = 0;
      node.wsMessages = [];
    },
    patchStatus(patch) {
      Object.assign(node.status, patch);
      if (patch.sys) node.status.sys = { ...node.status.sys, ...patch.sys };
      if (patch.meters) node.status.meters = { ...node.status.meters, ...patch.meters };
      broadcast({ t: "status", ...node.status });
    },
    sendMeters({ m, f }) {
      broadcast({ t: "m", m, f });
    },
    setDash(kind, data) {
      node.dashData[kind] = data;
      const key = kind === "health" ? "hl" : kind;
      node.status.dash[key] = (node.status.dash[key] || 0) + 1;
      broadcast({ t: "status", ...node.status });
    },
    async waitFor(check, label, timeout = 4000) {
      const end = Date.now() + timeout;
      while (Date.now() < end) {
        if (check()) return;
        await delay(20);
      }
      throw new Error(`Timed out waiting for ${label}`);
    },
    async waitForSockets(count, timeout = 4000) {
      const end = Date.now() + timeout;
      while (Date.now() < end) {
        if (node.sockets.size === count) return;
        await delay(20);
      }
      throw new Error(`Timed out waiting for ${count} WebSocket connection(s); got ${node.sockets.size}`);
    },
    async close() {
      for (const socket of node.sockets) socket.close();
      await new Promise(resolve => wss.close(resolve));
      await new Promise(resolve => server.close(resolve));
    },
  };
}

/* ---------- Headless browser and CDP ---------- */

function findBrowser() {
  const configured = process.env.CHROME_PATH || process.env.BROWSER_PATH;
  if (configured && existsSync(configured)) return configured;

  const programFiles = process.env.PROGRAMFILES || "C:\\Program Files";
  const programFilesX86 = process.env["PROGRAMFILES(X86)"] || "C:\\Program Files (x86)";
  const candidates = [
    process.platform === "win32" && path.join(programFiles, "Google", "Chrome", "Application", "chrome.exe"),
    process.platform === "win32" && path.join(programFilesX86, "Google", "Chrome", "Application", "chrome.exe"),
    process.platform === "win32" && path.join(programFilesX86, "Microsoft", "Edge", "Application", "msedge.exe"),
    process.platform === "darwin" && "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    process.platform === "darwin" && "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge",
    "/usr/bin/google-chrome",
    "/usr/bin/google-chrome-stable",
    "/usr/bin/chromium",
    "/usr/bin/chromium-browser",
  ].filter(Boolean);
  for (const candidate of candidates) {
    if (existsSync(candidate)) return candidate;
  }
  for (const name of ["google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "chrome", "msedge"]) {
    const found = spawnSync(process.platform === "win32" ? "where" : "which", [name], { encoding: "utf8" });
    const line = found.status === 0 ? found.stdout.split(/\r?\n/).map(text => text.trim()).find(Boolean) : "";
    if (line && existsSync(line)) return line;
  }
  throw new Error("No Chrome or Edge browser found. Set CHROME_PATH to the browser executable.");
}

async function launchBrowser() {
  const executable = findBrowser();
  const profileDir = await mkdtemp(path.join(os.tmpdir(), "allstar-dashboard-test-"));
  const args = [
    "--headless=new",
    "--disable-gpu",
    "--no-first-run",
    "--no-default-browser-check",
    "--disable-extensions",
    "--disable-background-networking",
    "--disable-component-update",
    "--disable-sync",
    "--mute-audio",
    "--disable-dev-shm-usage",
    "--remote-debugging-port=0",
    `--user-data-dir=${profileDir}`,
    "about:blank",
  ];
  if (process.platform === "linux" && (process.env.CI || process.getuid?.() === 0)) args.unshift("--no-sandbox");

  const proc = spawn(executable, args, { stdio: ["ignore", "ignore", "pipe"] });
  let stderr = "";
  const wsUrl = await new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error(`Browser did not start in time.\n${stderr}`)), 20000);
    proc.stderr.on("data", chunk => {
      stderr += chunk.toString();
      const match = stderr.match(/DevTools listening on (ws:\/\/[^\s]+)/);
      if (match) {
        clearTimeout(timer);
        resolve(match[1]);
      }
    });
    proc.once("error", error => {
      clearTimeout(timer);
      reject(error);
    });
    proc.once("exit", (code, signal) => {
      clearTimeout(timer);
      reject(new Error(`Browser exited early (code ${code}, signal ${signal}).\n${stderr}`));
    });
  });
  return { proc, profileDir, wsUrl, stderr: () => stderr };
}

async function openCdp(wsUrl) {
  const socket = new WebSocket(wsUrl, { perMessageDeflate: false });
  const pending = new Map();
  const listeners = new Map();
  let nextId = 0;

  await new Promise((resolve, reject) => {
    socket.once("open", resolve);
    socket.once("error", reject);
  });
  socket.on("message", data => {
    const message = JSON.parse(data.toString());
    if (message.id) {
      const entry = pending.get(message.id);
      if (!entry) return;
      pending.delete(message.id);
      if (message.error) entry.reject(new Error(message.error.message));
      else entry.resolve(message.result);
      return;
    }
    if (message.method) {
      for (const listener of listeners.get(message.method) || []) listener(message.params, message.sessionId);
    }
  });

  return {
    on(method, listener) {
      if (!listeners.has(method)) listeners.set(method, []);
      listeners.get(method).push(listener);
    },
    send(method, params = {}, sessionId) {
      const id = ++nextId;
      const message = { id, method, params };
      if (sessionId) message.sessionId = sessionId;
      return new Promise((resolve, reject) => {
        pending.set(id, { resolve, reject });
        socket.send(JSON.stringify(message));
      });
    },
    close() {
      socket.close();
    },
  };
}

async function openPage(cdp, url, pageErrors) {
  const { targetId } = await cdp.send("Target.createTarget", { url: "about:blank" });
  const { sessionId } = await cdp.send("Target.attachToTarget", { targetId, flatten: true });
  const page = { targetId, sessionId, errors: pageErrors };
  await cdp.send("Page.enable", {}, sessionId);
  await cdp.send("Runtime.enable", {}, sessionId);
  await cdp.send("Page.navigate", { url }, sessionId);
  return page;
}

async function closePage(cdp, page) {
  await cdp.send("Target.closeTarget", { targetId: page.targetId }).catch(() => {});
}

async function evaluate(cdp, page, expression) {
  const result = await cdp.send("Runtime.evaluate", {
    expression, returnByValue: true, awaitPromise: true,
  }, page.sessionId);
  if (result.exceptionDetails) {
    const detail = result.exceptionDetails.exception?.description || result.exceptionDetails.text || "evaluation failed";
    throw new Error(`Page evaluation failed: ${detail}`);
  }
  return result.result.value;
}

async function waitFor(cdp, page, expression, label, timeout = 6000) {
  const end = Date.now() + timeout;
  let last;
  while (Date.now() < end) {
    try {
      last = await evaluate(cdp, page, expression);
      if (last) return last;
    } catch (error) {
      last = error.message;
    }
    await delay(25);
  }
  throw new Error(`Timed out waiting for ${label}; last value: ${JSON.stringify(last)}`);
}

const tileTitles = (cdp, page) =>
  evaluate(cdp, page, `[...document.querySelectorAll(".tiles > .card > h2")].map(el => el.textContent)`);

const waitForTiles = async (cdp, page, expected) => {
  const wanted = JSON.stringify(expected);
  const expression = `JSON.stringify([...document.querySelectorAll(".tiles > .card > h2")].map(el => el.textContent)) === ${JSON.stringify(wanted)}`;
  await waitFor(cdp, page, expression, `tiles ${expected.join(", ")}`);
  assert.deepEqual(await tileTitles(cdp, page), expected);
};

const panelIndicatorsInPage = (cdp, page) => evaluate(cdp, page, `[...document.querySelectorAll("#panel-indicators .ind")].map(el => ({
  text: el.textContent,
  className: el.className,
}))`);

async function waitForPanelIndicators(cdp, page, labels) {
  const wanted = JSON.stringify(labels);
  const expression = `JSON.stringify([...document.querySelectorAll("#panel-indicators .ind")].map(el => el.textContent)) === ${JSON.stringify(wanted)}`;
  await waitFor(cdp, page, expression, `panel indicators ${labels.join(", ")}`);
  return panelIndicatorsInPage(cdp, page);
}

const waitForMeterWidth = async (cdp, page, id, expected, label) => {
  await waitFor(cdp, page, `(() => {
    const value = Number.parseFloat(document.getElementById(${JSON.stringify(id)})?.style.width || "NaN");
    return Math.abs(value - ${expected}) < 0.05;
  })()`, label);
};

async function clickButton(cdp, page, text) {
  const clicked = await evaluate(cdp, page, `(() => {
    const button = [...document.querySelectorAll("button")].find(el => el.textContent.trim() === ${JSON.stringify(text)});
    if (!button || button.disabled) return false;
    button.click();
    return true;
  })()`);
  assert.equal(clicked, true, `button "${text}" must exist and be enabled`);
}

async function customizerRow(cdp, page, title) {
  return evaluate(cdp, page, `(() => {
    const row = [...document.querySelectorAll(".cz .czr")].find(el => el.querySelector("label")?.textContent.trim() === ${JSON.stringify(title)});
    if (!row) return null;
    return {
      checked: row.querySelector("input[type=checkbox]").checked,
      upDisabled: row.querySelector('button[aria-label="Move up"]').disabled,
      downDisabled: row.querySelector('button[aria-label="Move down"]').disabled,
    };
  })()`);
}

async function toggleCustomizerTile(cdp, page, title) {
  const changed = await evaluate(cdp, page, `(() => {
    const row = [...document.querySelectorAll(".cz .czr")].find(el => el.querySelector("label")?.textContent.trim() === ${JSON.stringify(title)});
    const box = row?.querySelector("input[type=checkbox]");
    if (!box) return false;
    box.click();
    return true;
  })()`);
  assert.equal(changed, true, `customizer row "${title}" must exist`);
}

async function moveCustomizerTile(cdp, page, title, direction) {
  const label = direction === "up" ? "Move up" : "Move down";
  const moved = await evaluate(cdp, page, `(() => {
    const row = [...document.querySelectorAll(".cz .czr")].find(el => el.querySelector("label")?.textContent.trim() === ${JSON.stringify(title)});
    const button = row?.querySelector(${JSON.stringify(`button[aria-label="${label}"]`)});
    if (!button || button.disabled) return false;
    button.click();
    return true;
  })()`);
  assert.equal(moved, true, `${label} for "${title}" must exist and be enabled`);
}

async function setValue(cdp, page, selector, value) {
  const changed = await evaluate(cdp, page, `(() => {
    const element = document.querySelector(${JSON.stringify(selector)});
    if (!element) return false;
    element.value = ${JSON.stringify(value)};
    element.dispatchEvent(new Event("input", { bubbles: true }));
    element.dispatchEvent(new Event("change", { bubbles: true }));
    return true;
  })()`);
  assert.equal(changed, true, `element ${selector} must exist`);
}

async function clickButtonInCard(cdp, page, cardTitle, text) {
  const clicked = await evaluate(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")]
      .find(el => el.querySelector("h2")?.textContent === ${JSON.stringify(cardTitle)});
    const button = [...(card?.querySelectorAll("button") || [])]
      .find(el => el.textContent.trim() === ${JSON.stringify(text)});
    if (!button || button.disabled) return false;
    button.click();
    return true;
  })()`);
  assert.equal(clicked, true, `button "${text}" in "${cardTitle}" must exist and be enabled`);
}

async function factRows(cdp, page, selector) {
  return evaluate(cdp, page, `(() => {
    const elements = [...document.querySelectorAll(${JSON.stringify(selector + " > span")})];
    const rows = [];
    for (let i = 0; i + 1 < elements.length; i += 2) {
      rows.push({ label: elements[i].textContent, value: elements[i + 1].textContent, className: elements[i + 1].className });
    }
    return rows;
  })()`);
}

/* ---------- Tests ---------- */

const AUTO_DEFAULT = ["Connect", "Send DTMF", "Connected nodes", "Port 1", "Port 2", "Front panel", "Node"];

async function testDefaultLayoutAndFrontPanel({ harness, cdp, pageErrors }) {
  harness.reset({ authed: true, panelSpk: true });
  const page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, AUTO_DEFAULT);
  await harness.waitForSockets(1);

  const card = await evaluate(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")]
      .find(el => el.querySelector("h2")?.textContent === "Front panel");
    if (!card) return null;
    return {
      className: card.className,
      labels: [...card.querySelectorAll(".muted")].map(el => el.textContent).filter(text => text === "Mic" || text === "Speaker"),
      hasMicMeter: !!card.querySelector("#meter-mic"),
      hasSpeakerMeter: !!card.querySelector("#meter-spk"),
      micWidth: document.getElementById("meter-mic")?.style.width,
      speakerWidth: document.getElementById("meter-spk")?.style.width,
    };
  })()`);
  assert.ok(card, "Front panel card is on the dashboard");
  assert.match(card.className, /\bw2\b/);
  assert.deepEqual(card.labels, ["Mic", "Speaker"]);
  assert.equal(card.hasMicMeter, true);
  assert.equal(card.hasSpeakerMeter, true);
  assert.ok(Math.abs(Number.parseFloat(card.micWidth) - 0) < 0.05, "mic meter starts at 0 % for -70 dBFS");
  assert.ok(Math.abs(Number.parseFloat(card.speakerWidth) - 60) < 0.05, "speaker meter starts at 60 % for -24 dBFS");

  let indicators = await waitForPanelIndicators(cdp, page, ["Mic PTT", "Panel speaker on"]);
  assert.equal(indicators[0].className.includes("tx"), false);
  assert.equal(indicators[1].className.includes("on"), true);

  harness.patchStatus({ mic_ptt: true, sys: { panel_spk: false } });
  indicators = await waitForPanelIndicators(cdp, page, ["Mic PTT", "Panel speaker off"]);
  assert.equal(indicators[0].className.includes("tx"), true);
  assert.equal(indicators[1].className.includes("on"), false);

  harness.sendMeters({ m: [-42, -60, -20, -12, -80, -60], f: 1 << 20 });
  await waitForMeterWidth(cdp, page, "meter-mic", meterPercent(-20), "mic meter update to -20 dBFS");
  await waitForMeterWidth(cdp, page, "meter-spk", meterPercent(-12), "speaker meter update to -12 dBFS");
  indicators = await panelIndicatorsInPage(cdp, page);
  assert.deepEqual(indicators.map(item => item.text), ["Mic PTT", "Panel speaker off"]);
  assert.equal(indicators[0].className.includes("tx"), true, "meter message mic PTT bit turns Mic PTT on");

  harness.sendMeters({ m: [-42, -60, -70, -24, -80, -60], f: 0 });
  await waitForMeterWidth(cdp, page, "meter-mic", 0, "mic meter back to 0 %");
  await waitForMeterWidth(cdp, page, "meter-spk", 60, "speaker meter back to 60 %");
  await waitFor(cdp, page, `!document.querySelector("#panel-indicators .ind").className.includes("tx")`, "Mic PTT off from meter message");

  await closePage(cdp, page);
  await harness.waitForSockets(0);
  harness.reset({ authed: true, panelSpk: true });
  const reloaded = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, reloaded, AUTO_DEFAULT);
  await harness.waitForSockets(1);
  assert.deepEqual(await waitForPanelIndicators(cdp, reloaded, ["Mic PTT", "Panel speaker on"]), await panelIndicatorsInPage(cdp, reloaded));
  await closePage(cdp, reloaded);
  await harness.waitForSockets(0);
}

async function testTileSelection({ harness, cdp, pageErrors }) {
  // Configured order is kept; unknown ids are dropped.
  harness.reset({ authed: true, dashTiles: "radio,unknown,panel,radio2" });
  let page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Port 1", "Front panel", "Port 2"]);
  const hasCustomize = await evaluate(cdp, page, `[...document.querySelectorAll("button")].some(el => el.textContent.trim() === "Customize dashboard")`);
  assert.equal(hasCustomize, true, "logged-in dashboard offers Customize dashboard");
  await closePage(cdp, page);
  await harness.waitForSockets(0);

  // Empty layout shows the empty message.
  harness.reset({ authed: true, dashTiles: "" });
  page = await openPage(cdp, harness.url, pageErrors);
  await waitFor(cdp, page, `document.body.textContent.includes("No tiles shown.")`, "empty dashboard message");
  assert.equal(await evaluate(cdp, page, `!!document.querySelector(".tiles")`), false);
  await closePage(cdp, page);
  await harness.waitForSockets(0);

  // Public dashboard: login-only tiles are hidden and there is no customizer.
  harness.reset({ authed: false, dashTiles: "connect,panel,spectrum,node" });
  page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Front panel", "Node"]);
  assert.equal(await evaluate(cdp, page, `[...document.querySelectorAll("button")].some(el => el.textContent.trim() === "Customize dashboard")`), false);
  assert.equal(await evaluate(cdp, page, `[...document.querySelectorAll("button")].some(el => el.textContent.trim() === "Log in")`), true);
  await closePage(cdp, page);
  await harness.waitForSockets(0);
  harness.reset({ authed: true });
}

async function testRadioTiles({ harness, cdp, pageErrors }) {
  harness.reset({ authed: true, dashTiles: "radio,radio2" });
  const page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Port 1", "Port 2"]);
  await harness.waitForSockets(1);

  await waitFor(cdp, page, `document.getElementById("port-name-0")?.textContent === "2 m repeater"`, "Port 1 name");
  await waitFor(cdp, page, `document.getElementById("port-name-1")?.textContent === "Link to Mt. Ord · node 1999, transceive"`, "Port 2 name and link");

  const initial = await evaluate(cdp, page, `[...document.querySelectorAll("#radio-indicators .ind")].map(el => ({ text: el.textContent, className: el.className }))`);
  assert.deepEqual(initial.map(item => item.text), ["COS", "CTCSS", "RX", "PTT"]);
  for (const index of [0, 1, 2]) assert.equal(initial[index].className.includes("on"), true);
  assert.equal(initial[3].className.includes("tx"), false);
  assert.deepEqual(await evaluate(cdp, page, `[...document.querySelectorAll("#radio-indicators-2 .ind")].map(el => el.textContent)`), ["VOX", "RX", "PTT"]);

  const port1Flags = (1 << 4) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 9);
  const port2Flags = (1 << (10 + 2)) | (1 << (10 + 3));
  harness.sendMeters({ m: [-30, -12, -70, -24, -30, -15], f: port1Flags | port2Flags });
  const warnLabels = ["COS", "CTCSS", "RX", "PTT", "TIMEOUT", "PTT FAULT", "TX TIME-OUT", "STUCK COS"];
  await waitFor(cdp, page, `JSON.stringify([...document.querySelectorAll("#radio-indicators .ind")].map(el => el.textContent)) === ${JSON.stringify(JSON.stringify(warnLabels))}`, "Port 1 warning indicators");
  const warn = await evaluate(cdp, page, `[...document.querySelectorAll("#radio-indicators .ind")].map(el => ({ text: el.textContent, className: el.className }))`);
  assert.equal(warn.find(item => item.text === "PTT").className.includes("tx"), true);
  for (const text of ["TIMEOUT", "PTT FAULT", "TX TIME-OUT", "STUCK COS"]) {
    assert.equal(warn.find(item => item.text === text).className.includes("bad"), true, `${text} is red`);
  }
  for (const text of ["COS", "CTCSS", "RX"]) {
    assert.equal(warn.find(item => item.text === text).className.includes("on"), false, `${text} is off`);
  }
  await waitForMeterWidth(cdp, page, "meter-rx", meterPercent(-30), "Port 1 RX meter");
  await waitForMeterWidth(cdp, page, "meter-tx", meterPercent(-12), "Port 1 TX meter");
  await waitForMeterWidth(cdp, page, "meter-rx2", meterPercent(-30), "Port 2 RX meter");
  await waitForMeterWidth(cdp, page, "meter-tx2", meterPercent(-15), "Port 2 TX meter");
  const port2Indicators = await evaluate(cdp, page, `[...document.querySelectorAll("#radio-indicators-2 .ind")].map(el => ({ text: el.textContent, className: el.className }))`);
  assert.deepEqual(port2Indicators.map(item => item.text), ["VOX", "RX", "PTT"]);
  assert.equal(port2Indicators[0].className.includes("on"), true);
  assert.equal(port2Indicators[1].className.includes("on"), true);
  assert.equal(port2Indicators[2].className.includes("tx"), false);

  harness.state.status.ports[1].codec_ok = false;
  harness.patchStatus({});
  await waitFor(cdp, page, `document.getElementById("port-name-1")?.textContent.includes("no audio from codec 2")`, "codec warning");

  await closePage(cdp, page);
  await harness.waitForSockets(0);
}

async function testNodeLinksAndControl({ harness, cdp, pageErrors }) {
  harness.reset({ authed: true, dashTiles: "node,links,ctl,log" });
  const status = harness.state.status;
  Object.assign(status.ctl, { tx_disabled: true, login: "N0CALL", login_left_s: 90, lat_left_s: 45 });
  status.sys.supply_low = true;
  status.sys.supply_mv = 10500;
  status.net.rssi = -65;
  const page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Node", "Connected nodes", "Control operator", "Recent link activity"]);
  await harness.waitForSockets(1);

  await waitFor(cdp, page, `document.querySelectorAll("#ctl-facts > span").length === 18`, "Control operator rows");
  const nodeRows = await factRows(cdp, page, "#node-facts");
  const nodeValues = Object.fromEntries(nodeRows.map(row => [row.label, row.value]));
  assert.deepEqual(nodeRows.map(row => row.label), [
    "Uptime", "Firmware", "IP address", "Connection", "Mode", "Registration", "Internal RAM", "PSRAM", "Supply",
  ]);
  assert.equal(nodeValues.Uptime, "1h 2m");
  assert.equal(nodeValues.Firmware, "v1.4.2-test");
  assert.equal(nodeValues["IP address"], "192.168.1.42");
  assert.equal(nodeValues.Connection, "WiFi, -65 dBm (fair)");
  assert.equal(nodeValues.Mode, "Internet");
  assert.equal(nodeValues.Registration, "registered");
  assert.equal(nodeValues["Internal RAM"], "138 / 320 KB, 43 % free");
  assert.equal(nodeValues.PSRAM, "3125 / 8192 KB, 38 % free");
  assert.equal(nodeValues.Supply, "10.5 V, too low");
  assert.equal(nodeRows.find(row => row.label === "Supply").className, "err");

  const ctlRows = await factRows(cdp, page, "#ctl-facts");
  const ctlValues = Object.fromEntries(ctlRows.map(row => [row.label, row.value]));
  assert.deepEqual(ctlRows.map(row => row.label), [
    "Transmitter", "Linking commands", "User commands", "RX timeout timer", "Incoming links",
    "Hang time", "Announcements", "DTMF login", "Link activity timer",
  ]);
  assert.equal(ctlValues.Transmitter, "off");
  assert.equal(ctlRows.find(row => row.label === "Transmitter").className, "err");
  assert.equal(ctlValues["Linking commands"], "on");
  assert.equal(ctlValues["Incoming links"], "accepted");
  assert.equal(ctlValues.Announcements, "after commands");
  assert.equal(ctlValues["DTMF login"], "N0CALL, 1m 30s left");
  assert.equal(ctlValues["Link activity timer"], "45s left");

  await waitFor(cdp, page, `document.querySelectorAll("#links .lk").length === 3`, "three links");
  const links = await evaluate(cdp, page, `[...document.querySelectorAll("#links .lk")].map(link => {
    const lk1 = link.querySelector(".lk1");
    const spans = [...lk1.children].filter(el => el.tagName === "SPAN");
    return {
      node: lk1.querySelector("b").textContent,
      name: spans.find(el => !el.classList.contains("muted") && !el.classList.contains("ind"))?.textContent || "",
      details: lk1.querySelector(".muted")?.textContent || "",
      indicators: [...lk1.querySelectorAll(".ind")].map(el => ({ text: el.textContent, className: el.className })),
      disconnect: [...link.querySelectorAll("button")].some(button => button.textContent.trim() === "Disconnect"),
      sub: link.querySelector(".lk2")?.textContent || "",
    };
  })`);
  assert.deepEqual(links.map(link => link.node), ["1999", "2000", "2345"]);
  assert.deepEqual(links.map(link => link.name), ["Link to Mt. Ord", "Club hub", "Phone"]);
  assert.equal(links[0].details, "radio port 2 · transceive");
  assert.equal(links[1].details, "Transceive · outbound, permanent · 10m 0s");
  assert.equal(links[2].details, "phone · Monitor · inbound · 1m 35s");
  assert.equal(links[0].sub, "");
  assert.equal(links[1].sub, "Last keyed 12s · 42 ms, buffer 60 ms, lost 0 · links: 3000");
  assert.equal(links[2].sub, "Last keyed 4s · 51 ms, buffer 60 ms, lost 2");
  assert.deepEqual(links.map(link => link.disconnect), [true, true, true]);
  assert.equal(links[1].indicators.find(item => item.text === "RX").className.includes("on"), true);
  assert.equal(links[1].indicators.find(item => item.text === "TX").className.includes("tx"), false);
  assert.equal(links[2].indicators.find(item => item.text === "TX").className.includes("tx"), true);

  await waitFor(cdp, page, `document.querySelectorAll("#event-log .kv > span").length === 4`, "link activity rows");
  const events = await factRows(cdp, page, "#event-log .kv");
  assert.deepEqual(events.map(row => [row.label, row.value, row.className]), [
    ["1m 35s ago", "2345 phone app logged in", "err"],
    ["10m 0s ago", "2000 connected", ""],
  ]);

  const clicked = await evaluate(cdp, page, `(() => {
    const link = [...document.querySelectorAll("#links .lk")].find(el => el.querySelector(".lk1 b")?.textContent === "2000");
    const button = [...link.querySelectorAll("button")].find(el => el.textContent.trim() === "Disconnect");
    if (!button) return false;
    button.click();
    return true;
  })()`);
  assert.equal(clicked, true);
  await waitFor(cdp, page, `document.getElementById("toast").textContent === "Disconnecting 2000"`, "disconnect toast");
  assert.deepEqual(harness.state.disconnectPosts, [{ node: "2000" }]);

  harness.patchStatus({ links: [], events: [] });
  await waitFor(cdp, page, `document.getElementById("links")?.textContent.includes("No links.")`, "empty links message");
  await waitFor(cdp, page, `document.getElementById("event-log")?.textContent.includes("Nothing since the last restart.")`, "empty event log message");

  await closePage(cdp, page);
  await harness.waitForSockets(0);
}

async function testNodeFallbackAndConnection({ harness, cdp, pageErrors }) {
  harness.reset({ authed: true, dashTiles: "node" });
  const status = harness.state.status;
  Object.assign(status.ctl, { tx_disabled: true, login: "N0CALL", login_left_s: 45, lat_left_s: 30 });
  status.net = { up: true, ip: "10.0.0.5", ap: false, via: "ethernet", rssi: 0, mode: "internet", eth_present: true, eth_link: true };
  const page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Node"]);
  await harness.waitForSockets(1);

  await waitFor(cdp, page, `document.getElementById("node-facts")?.textContent.includes("Ethernet")`, "ethernet connection");
  let rows = await factRows(cdp, page, "#node-facts");
  let values = Object.fromEntries(rows.map(row => [row.label, row.value]));
  assert.equal(values.Connection, "Ethernet");
  assert.equal(values.Control, "transmitter off (until restart)");
  assert.equal(rows.find(row => row.label === "Control").className, "err");
  assert.equal(values["DTMF login"], "N0CALL, 45s left");
  assert.equal(values["Link activity timer"], "30s left");

  harness.patchStatus({
    net: { up: true, ip: "192.168.1.42", ap: false, via: "wifi", rssi: -75, mode: "aredn", eth_present: false, eth_link: false },
    reg: { enabled: false, ok: false, msg: "" },
  });
  await waitFor(cdp, page, `document.getElementById("node-facts")?.textContent.includes("WiFi, -75 dBm (weak)")`, "weak WiFi connection");
  rows = await factRows(cdp, page, "#node-facts");
  values = Object.fromEntries(rows.map(row => [row.label, row.value]));
  assert.equal(values.Connection, "WiFi, -75 dBm (weak)");
  assert.equal(values.Mode, "AREDN mesh");
  assert.equal(values.Registration, "off");

  harness.patchStatus({ net: { up: false, ip: "", ap: true, via: "none", rssi: 0, mode: "internet", eth_present: false, eth_link: false } });
  await waitFor(cdp, page, `document.getElementById("node-facts")?.textContent.includes("setup portal (192.168.4.1)")`, "setup portal IP");
  rows = await factRows(cdp, page, "#node-facts");
  values = Object.fromEntries(rows.map(row => [row.label, row.value]));
  assert.equal(values["IP address"], "setup portal (192.168.4.1)");
  assert.equal(values.Connection, "none");

  await closePage(cdp, page);
  await harness.waitForSockets(0);
}

async function testOptionalDiagnostics({ harness, cdp, pageErrors }) {
  harness.reset({ authed: true, dashTiles: "levels,linkq,activity,health,dtmflog,spectrum" });
  const page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Audio levels", "Link quality", "Activity", "Node health", "DTMF log", "Audio spectrum"]);
  await harness.waitForSockets(1);

  await waitFor(cdp, page, `document.querySelectorAll("#levels .lv").length === 6`, "audio level rows");
  await waitFor(cdp, page, `document.querySelectorAll("#linkq .lk.lq").length === 2`, "link quality rows");
  await waitFor(cdp, page, `!!document.querySelector("#activity .al")`, "activity list");
  await waitFor(cdp, page, `document.querySelectorAll("#health .spark").length === 5`, "health trends");
  await waitFor(cdp, page, `document.querySelectorAll("#dtmf-log .dl > *").length === 8`, "DTMF log rows");
  assert.equal(harness.state.dashRequests.act, 1);
  assert.equal(harness.state.dashRequests.dtmf, 1);
  assert.equal(harness.state.dashRequests.health, 1);

  harness.patchStatus({});
  await delay(200);
  assert.deepEqual(harness.state.dashRequests, { act: 1, dtmf: 1, health: 1 }, "unchanged counters do not refetch");

  const levels = await evaluate(cdp, page, `[...document.querySelectorAll("#levels .lv")].map(row => ({
    label: row.querySelector(".muted").textContent,
    value: row.querySelector(".lv-db").textContent,
    hidden: row.hidden,
    width: row.querySelector(".meter i").style.width,
    clip: row.querySelector(".meter").classList.contains("clip"),
    clipText: row.querySelector(".lv-clip").textContent.trim(),
  }))`);
  assert.deepEqual(levels.map(row => row.label), ["Port 1 RX", "Port 1 TX", "Port 2 RX", "Port 2 TX", "Mic", "Speaker"]);
  assert.deepEqual(levels.map(row => row.value), ["-42 dBFS", "< -60 dBFS", "< -60 dBFS", "< -60 dBFS", "< -60 dBFS", "-24 dBFS"]);
  assert.deepEqual(levels.map(row => row.hidden), [false, false, false, false, false, false]);
  assert.ok(Math.abs(Number.parseFloat(levels[0].width) - meterPercent(-42)) < 0.05);
  assert.ok(Math.abs(Number.parseFloat(levels[5].width) - meterPercent(-24)) < 0.05);

  harness.sendMeters({ m: [-2, -60, -70, -24, -80, -60], f: 0 });
  await waitFor(cdp, page, `document.querySelector("#levels .lv .lv-db")?.textContent === "-2 dBFS"`, "clip level value");
  await waitFor(cdp, page, `document.querySelector("#levels .lv .meter")?.classList.contains("clip")`, "clip warning");
  assert.equal(await evaluate(cdp, page, `document.querySelector("#levels .lv .lv-clip")?.textContent.trim()`), "clip 1");

  harness.sendMeters({ m: [-2, -60, -70, -30, -80, -60], f: 0 });
  await waitFor(cdp, page, `Math.abs(Number.parseFloat([...document.querySelectorAll("#levels .lv")].at(-1).querySelector(".meter i").style.width) - ${meterPercent(-30)}) < 0.05`, "speaker bar update");
  assert.equal(await evaluate(cdp, page, `document.querySelector("#levels .lv .lv-clip")?.textContent.trim()`), "clip 1", "one clip for a sustained level");

  harness.sendMeters({ m: [-40, -60, -70, -24, -80, -60], f: 0 });
  await waitFor(cdp, page, `document.querySelector("#levels .lv .lv-db")?.textContent === "-40 dBFS"`, "level back below clip");
  assert.equal(await evaluate(cdp, page, `document.querySelector("#levels .lv .meter")?.classList.contains("clip")`), false);
  assert.equal(await evaluate(cdp, page, `document.querySelector("#levels .lv .lv-clip")?.textContent.trim()`), "clip 1", "clip count keeps the earlier clip");

  harness.state.status.ports[1].on = false;
  harness.patchStatus({});
  await waitFor(cdp, page, `[...document.querySelectorAll("#levels .lv")].map(row => row.hidden).join() === "false,false,true,true,false,false"`, "Port 2 level rows hidden");

  const linkq = await evaluate(cdp, page, `[...document.querySelectorAll("#linkq .lk.lq")].map(row => ({ node: row.querySelector("b").textContent, text: row.textContent }))`);
  assert.deepEqual(linkq.map(row => row.node), ["2000", "2345"]);
  assert.ok(linkq[0].text.includes("RTT 42 ms"));
  assert.ok(linkq[0].text.includes("Jitter 6 ms"));
  assert.ok(linkq[0].text.includes("Buffer 60 ms"));
  assert.ok(linkq[1].text.includes("RTT 51 ms"));
  assert.ok(linkq[1].text.includes("Jitter 14 ms"));
  assert.ok(linkq[1].text.includes("Loss 0.0 % (60 s), 2.0 % total"));

  harness.patchStatus({ links: [] });
  await waitFor(cdp, page, `document.getElementById("linkq")?.textContent.includes("No links.")`, "empty link quality");

  const banners = await evaluate(cdp, page, `[...document.querySelectorAll("#activity .banner")].map(el => el.textContent)`);
  assert.deepEqual(banners, ["Port 1 TX: 1:45 left before time-out", "Port 2 RX time-out in 0:32"]);
  const activityText = await evaluate(cdp, page, `document.getElementById("activity").textContent`);
  assert.ok(activityText.includes("Port 1"));
  assert.ok(activityText.includes("2000 · Club hub"));
  assert.ok(activityText.includes("Mic"));
  assert.ok(activityText.includes("keyed"));
  assert.equal(await evaluate(cdp, page, `document.querySelectorAll("#activity .strip i").length`), 3);

  const health = await evaluate(cdp, page, `(() => {
    const kids = [...document.querySelectorAll("#health > span")];
    const rows = [];
    for (let i = 0; i + 2 < kids.length; i += 3) rows.push({ label: kids[i].textContent, value: kids[i + 1].textContent, trend: kids[i + 2].className });
    return rows;
  })()`);
  assert.deepEqual(health.map(row => row.label), ["Supply", "WiFi", "Internal RAM", "PSRAM", "CPU", "Uptime"]);
  assert.deepEqual(health.map(row => row.value), [
    "12.0 V", "-58 dBm", "138 / 320 KB, 43 % free", "3125 / 8192 KB, 38 % free", "18 % / 6 %", "1h 2m",
  ]);
  assert.deepEqual(health.map(row => row.trend), ["spark", "spark", "spark", "spark", "spark", "no-trend"]);

  const dtmfText = await evaluate(cdp, page, `document.getElementById("dtmf-log").textContent`);
  assert.ok(dtmfText.includes("*70"));
  assert.ok(dtmfText.includes("*A1xxxxxx"));
  assert.equal(dtmfText.includes("*A1234567"), false, "login digits stay masked");
  assert.equal(await evaluate(cdp, page, `document.querySelector("#dtmf-log .dl .err")?.textContent`), "needs login");

  harness.setDash("act", { seq: 2, items: [] });
  await waitFor(cdp, page, `document.getElementById("activity")?.textContent.includes("Nobody has keyed since the last restart.")`, "empty activity");
  assert.equal(harness.state.dashRequests.act, 2);
  harness.setDash("dtmf", { seq: 2, items: [] });
  await waitFor(cdp, page, `document.getElementById("dtmf-log")?.textContent.includes("No commands since the last restart.")`, "empty DTMF log");
  assert.equal(harness.state.dashRequests.dtmf, 2);
  harness.setDash("health", {
    seq: 2, every_s: 30, age_s: 5,
    v: [11000, 11100, 11200], rssi: [-58, -60, null],
    heap: [140, 141, 142], psram: [3100, 3110, 3120], cpu: [18, 22, 20],
  });
  await waitFor(cdp, page, `[...document.querySelectorAll("#health .spark")].some(el => el.getAttribute("title") === "11.0–11.2 V")`, "updated health history");
  assert.equal(harness.state.dashRequests.health, 2);

  await waitFor(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")].find(el => el.querySelector("h2")?.textContent === "Audio spectrum");
    return card?.querySelector(".spec-read")?.textContent === "Stopped";
  })()`, "spectrum initial readout");
  const spectrumCard = await evaluate(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")].find(el => el.querySelector("h2")?.textContent === "Audio spectrum");
    return card ? {
      sourceOptions: [...card.querySelectorAll('select[aria-label="Audio source"] option')].map(o => [o.value, o.textContent]),
      viewOptions: [...card.querySelectorAll('select[aria-label="Frequency range"] option')].map(o => [o.value, o.textContent]),
      hasCanvases: card.querySelectorAll("canvas").length === 2,
      readout: card.querySelector(".spec-read").textContent,
      button: [...card.querySelectorAll("button")].find(el => el.textContent.trim() === "Start")?.textContent,
    } : null;
  })()`);
  assert.deepEqual(spectrumCard.sourceOptions, [
    ["1", "Speaker"], ["2", "Port 1 RX before filters"], ["3", "Port 2 RX before filters"],
  ]);
  assert.deepEqual(spectrumCard.viewOptions, [
    ["voice", "0 to 4 kHz (voice)"], ["hum", "0 to 1 kHz (hum)"], ["ctcss", "0 to 300 Hz (CTCSS)"],
  ]);
  assert.equal(spectrumCard.hasCanvases, true);
  assert.equal(spectrumCard.readout, "Stopped");
  assert.equal(spectrumCard.button, "Start");

  await clickButtonInCard(cdp, page, "Audio spectrum", "Start");
  await harness.waitFor(() => harness.state.wsMessages.includes("L1"), "spectrum L1 request");
  await waitFor(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")].find(el => el.querySelector("h2")?.textContent === "Audio spectrum");
    return card?.querySelector(".spec-read")?.textContent === "Listening…"
      && [...card.querySelectorAll("button")].some(el => el.textContent.trim() === "Stop");
  })()`, "spectrum started");

  await setValue(cdp, page, 'select[aria-label="Audio source"]', "2");
  await harness.waitFor(() => harness.state.wsMessages.includes("L2"), "spectrum L2 request");
  await clickButtonInCard(cdp, page, "Audio spectrum", "Stop");
  await harness.waitFor(() => harness.state.wsMessages.includes("L0"), "spectrum L0 request");
  await waitFor(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")].find(el => el.querySelector("h2")?.textContent === "Audio spectrum");
    return card?.querySelector(".spec-read")?.textContent === "Stopped"
      && [...card.querySelectorAll("button")].some(el => el.textContent.trim() === "Start");
  })()`, "spectrum stopped");

  await closePage(cdp, page);
  await harness.waitForSockets(0);
}

async function testFormAndActionTiles({ harness, cdp, pageErrors }) {
  harness.reset({ authed: true, dashTiles: "connect,dtmf,quick,cat,sched" });
  const page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Connect", "Send DTMF", "Quick commands", "Radio control", "Scheduler"]);
  await harness.waitForSockets(1);

  // Connect tile: the static peer picker fills the form; connect and disconnect actions post.
  const pickerOptions = await waitFor(cdp, page, `(() => {
    const options = [...document.querySelectorAll('select[aria-label="Recent and saved nodes"] option')].map(o => [o.value, o.textContent]);
    return options.length === 3 ? options : null;
  })()`, "connect picker options");
  assert.deepEqual(pickerOptions, [
    ["", "Recent and saved nodes…"], ["p2000", "2000 · Club hub"], ["p3000", "3000 · Repeater"],
  ]);
  await setValue(cdp, page, 'select[aria-label="Recent and saved nodes"]', "p2000");
  await waitFor(cdp, page, `document.querySelector('input[aria-label="Node number"]')?.value === "2000"`, "picker fills node number");
  assert.equal(await evaluate(cdp, page, `document.querySelector('select[aria-label="Link mode"]')?.value`), "T");
  await clickButtonInCard(cdp, page, "Connect", "Connect");
  await harness.waitFor(() => harness.state.connectPosts.length === 1, "connect POST");
  assert.deepEqual(harness.state.connectPosts[0], { node: "2000", mode: "T" });
  await waitFor(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")].find(el => el.querySelector("h2")?.textContent === "Connect");
    return card?.textContent.includes("2000: connected");
  })()`, "connect result indicator");
  await clickButtonInCard(cdp, page, "Connect", "Disconnect all");
  await harness.waitFor(() => harness.state.disconnectPosts.length === 1, "disconnect all POST");
  assert.deepEqual(harness.state.disconnectPosts[0], { node: "all" });
  await waitFor(cdp, page, `document.getElementById("toast")?.textContent === "Disconnecting all"`, "disconnect all toast");

  // Send DTMF tile: target list follows connected nodes; local and link sends post.
  const targets = await waitFor(cdp, page, `(() => {
    const options = [...document.querySelectorAll("#dtmf-target option")].map(o => [o.value, o.textContent]);
    return options.length === 2 ? options : null;
  })()`, "DTMF target options");
  assert.deepEqual(targets, [["", "This node"], ["2000", "Connected node 2000 · Club hub"]]);
  await setValue(cdp, page, 'input[aria-label="DTMF digits"]', "*70");
  await clickButtonInCard(cdp, page, "Send DTMF", "Send");
  await harness.waitFor(() => harness.state.dtmfPosts.length === 1, "local DTMF POST");
  assert.deepEqual(harness.state.dtmfPosts[0], { cmd: "*70" });
  await waitFor(cdp, page, `document.getElementById("toast")?.textContent === "Sent *70"`, "local DTMF toast");
  await waitFor(cdp, page, `document.querySelector(".chips .chip")?.textContent === "*70"`, "DTMF history chip");
  await setValue(cdp, page, "#dtmf-target", "2000");
  await waitFor(cdp, page, `(() => {
    const card = [...document.querySelectorAll(".tiles > .card")].find(el => el.querySelector("h2")?.textContent === "Send DTMF");
    const note = [...card.querySelectorAll("p.muted")].find(el => el.textContent.startsWith("Digits go to the connected node"));
    const help = card.querySelector("details");
    return note && help && !note.hidden && help.hidden;
  })()`, "link DTMF note");
  await setValue(cdp, page, 'input[aria-label="DTMF digits"]', "*1");
  await clickButtonInCard(cdp, page, "Send DTMF", "Send");
  await harness.waitFor(() => harness.state.linkDtmfPosts.length === 1, "link DTMF POST");
  assert.deepEqual(harness.state.linkDtmfPosts[0], { node: "2000", digits: "*1" });
  await waitFor(cdp, page, `document.getElementById("toast")?.textContent === "Sent *1 to 2000"`, "link DTMF toast");

  // Quick commands tile posts the configured command.
  await clickButtonInCard(cdp, page, "Quick commands", "Status");
  await harness.waitFor(() => harness.state.dtmfPosts.length === 2, "quick command POST");
  assert.deepEqual(harness.state.dtmfPosts[1], { cmd: "*70" });
  await waitFor(cdp, page, `document.getElementById("toast")?.textContent === "Sent: Status"`, "quick command toast");

  // Radio control tile: readings, capability hiding, mode and frequency actions, then no radio.
  await waitFor(cdp, page, `document.getElementById("cat-freq")?.textContent === "146.520 000 FM"`, "CAT frequency");
  const catState = await evaluate(cdp, page, `document.getElementById("cat-state")?.textContent`);
  assert.ok(catState.includes("Icom IC-7300"));
  assert.ok(catState.includes("Radio answers"));
  assert.ok(catState.includes("TSQL 100"));
  assert.deepEqual(await evaluate(cdp, page, `({ off: document.getElementById("cat-off").hidden, controls: document.getElementById("cat-controls").hidden })`), { off: true, controls: false });
  const catButtons = await evaluate(cdp, page, `[...document.querySelectorAll("#cat-controls [data-mode]")].map(el => [el.dataset.mode, el.hidden, el.classList.contains("on")])`);
  assert.deepEqual(catButtons.find(item => item[0] === "FM"), ["FM", false, true]);
  assert.deepEqual(catButtons.find(item => item[0] === "USB"), ["USB", false, false]);
  assert.deepEqual(catButtons.find(item => item[0] === "DIG"), ["DIG", true, false]);
  await clickButtonInCard(cdp, page, "Radio control", "USB");
  await harness.waitFor(() => harness.state.catPosts.length === 1, "CAT mode POST");
  assert.deepEqual(harness.state.catPosts[0], { mode: "USB" });
  await waitFor(cdp, page, `document.getElementById("toast")?.textContent === "Mode USB"`, "CAT mode toast");
  await setValue(cdp, page, 'input[aria-label="Frequency in MHz"]', "147.52");
  await clickButtonInCard(cdp, page, "Radio control", "Set");
  await harness.waitFor(() => harness.state.catPosts.length === 2, "CAT frequency POST");
  assert.deepEqual(harness.state.catPosts[1], { freq: 147520000 });
  await waitFor(cdp, page, `document.getElementById("toast")?.textContent === "Frequency set"`, "CAT frequency toast");
  await waitFor(cdp, page, `document.querySelector('input[aria-label="Frequency in MHz"]')?.value === ""`, "frequency input cleared");

  delete harness.state.status.cat;
  harness.patchStatus({});
  await waitFor(cdp, page, `(() => {
    const state = {
      off: document.getElementById("cat-off").hidden,
      freq: document.getElementById("cat-freq").hidden,
      controls: document.getElementById("cat-controls").hidden,
      status: document.getElementById("cat-state").textContent,
    };
    return !state.off && state.freq && state.controls && state.status === "";
  })()`, "no radio state");

  // Scheduler tile: next and last run, Run now, and the on/off switch.
  await waitFor(cdp, page, `(() => {
    const text = document.getElementById("sched-facts")?.textContent || "";
    return text.includes("Run scheduled entries") && text.includes("Net reminder")
      && text.includes("Run now") && text.includes("Last: Net reminder")
      && document.getElementById("sched-switch")?.checked === true;
  })()`, "scheduler tile content");
  await clickButtonInCard(cdp, page, "Scheduler", "Run now");
  await harness.waitFor(() => harness.state.schedRunPosts.length === 1, "scheduler Run now POST");
  assert.deepEqual(harness.state.schedRunPosts[0], { i: 0 });
  await waitFor(cdp, page, `document.getElementById("toast")?.textContent === "Running Net reminder"`, "scheduler run toast");
  await evaluate(cdp, page, `document.getElementById("sched-switch").click()`);
  await harness.waitFor(() => harness.state.schedPosts.length === 1, "scheduler switch POST");
  assert.deepEqual(harness.state.schedPosts[0], { enable: false });
  assert.equal(harness.state.config.sched_enable, 0);

  await closePage(cdp, page);
  await harness.waitForSockets(0);
}

async function testCustomizer({ harness, cdp, pageErrors }) {
  harness.reset({ authed: true, dashTiles: "connect,panel,node" });
  const page = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, page, ["Connect", "Front panel", "Node"]);
  await harness.waitForSockets(1);

  await clickButton(cdp, page, "Customize dashboard");
  await waitFor(cdp, page, `!!document.querySelector(".cz")`, "customizer panel");
  await waitForTiles(cdp, page, ["Connect", "Front panel", "Node"]);

  const initialRows = await evaluate(cdp, page, `[...document.querySelectorAll(".cz .czr")].map(row => ({
    label: row.querySelector("label").textContent.trim(),
    checked: row.querySelector("input[type=checkbox]").checked,
    upDisabled: row.querySelector('button[aria-label="Move up"]').disabled,
    downDisabled: row.querySelector('button[aria-label="Move down"]').disabled,
  }))`);
  assert.deepEqual(initialRows.slice(0, 3).map(row => row.label), ["Connect", "Front panel", "Node"]);
  assert.equal(initialRows.length, 18, "all dashboard tiles are listed when logged in");
  assert.deepEqual(initialRows.slice(0, 3).map(row => row.checked), [true, true, true]);
  assert.deepEqual(initialRows.slice(0, 3).map(row => [row.upDisabled, row.downDisabled]), [
    [true, false], [false, false], [false, true],
  ]);
  assert.deepEqual(initialRows.slice(3).map(row => [row.checked, row.upDisabled, row.downDisabled]),
    initialRows.slice(3).map(() => [false, true, true]), "unshown tiles are unchecked with disabled arrows");

  // Hide Front panel: preview updates and the row stays unchecked.
  await toggleCustomizerTile(cdp, page, "Front panel");
  await waitForTiles(cdp, page, ["Connect", "Node"]);
  assert.deepEqual(await customizerRow(cdp, page, "Front panel"), { checked: false, upDisabled: true, downDisabled: true });
  assert.equal(await evaluate(cdp, page, `!!document.querySelector(".cz")`), true, "customizer stays open");

  // Show it again: it is added at the end of the selected list.
  await toggleCustomizerTile(cdp, page, "Front panel");
  await waitForTiles(cdp, page, ["Connect", "Node", "Front panel"]);
  assert.deepEqual(await customizerRow(cdp, page, "Front panel"), { checked: true, upDisabled: false, downDisabled: true });

  // Move up twice to the front, then back down one position.
  await moveCustomizerTile(cdp, page, "Front panel", "up");
  await waitForTiles(cdp, page, ["Connect", "Front panel", "Node"]);
  await moveCustomizerTile(cdp, page, "Front panel", "up");
  await waitForTiles(cdp, page, ["Front panel", "Connect", "Node"]);
  assert.deepEqual(await customizerRow(cdp, page, "Front panel"), { checked: true, upDisabled: true, downDisabled: false });
  await moveCustomizerTile(cdp, page, "Front panel", "down");
  await waitForTiles(cdp, page, ["Connect", "Front panel", "Node"]);

  // Reset to default previews the default order without saving.
  await clickButton(cdp, page, "Reset to default");
  await waitForTiles(cdp, page, AUTO_DEFAULT);
  assert.equal((await customizerRow(cdp, page, "Front panel")).checked, true);
  assert.equal(harness.state.configPosts.length, 0, "reset only changes the preview");

  // Cancel throws the preview away.
  await clickButton(cdp, page, "Cancel");
  await waitFor(cdp, page, `!document.querySelector(".cz")`, "customizer closed after Cancel");
  await waitForTiles(cdp, page, ["Connect", "Front panel", "Node"]);
  assert.equal(harness.state.configPosts.length, 0);

  // Edit again and save: hide Front panel, show Port 1, save.
  await clickButton(cdp, page, "Customize dashboard");
  await waitFor(cdp, page, `!!document.querySelector(".cz")`, "customizer reopened");
  await toggleCustomizerTile(cdp, page, "Front panel");
  await waitForTiles(cdp, page, ["Connect", "Node"]);
  await toggleCustomizerTile(cdp, page, "Port 1");
  await waitForTiles(cdp, page, ["Connect", "Node", "Port 1"]);
  await clickButton(cdp, page, "Save layout");
  await waitFor(cdp, page, `!document.querySelector(".cz")`, "customizer closed after Save");
  await waitForTiles(cdp, page, ["Connect", "Node", "Port 1"]);
  assert.deepEqual(harness.state.configPosts, [{ dash_tiles: "connect,node,radio" }]);
  assert.deepEqual(harness.state.config.dash_tiles, "connect,node,radio");
  const toast = await evaluate(cdp, page, `document.getElementById("toast").textContent`);
  assert.equal(toast, "Saved");

  // Reloading the page uses the saved layout.
  await closePage(cdp, page);
  await harness.waitForSockets(0);
  const reloaded = await openPage(cdp, harness.url, pageErrors);
  await waitForTiles(cdp, reloaded, ["Connect", "Node", "Port 1"]);
  await harness.waitForSockets(1);

  await closePage(cdp, reloaded);
  await harness.waitForSockets(0);
}

/* ---------- Runner ---------- */

const harness = await startServer();
const browser = await launchBrowser();
const cdp = await openCdp(browser.wsUrl);
const pageErrors = new Map();
let failed = false;

cdp.on("Runtime.exceptionThrown", (params, sessionId) => {
  const list = pageErrors.get(sessionId) || [];
  list.push(params.exceptionDetails?.exception?.description || params.exceptionDetails?.text || "uncaught exception");
  pageErrors.set(sessionId, list);
});
cdp.on("Runtime.consoleAPICalled", (params, sessionId) => {
  if (params.type !== "error") return;
  const list = pageErrors.get(sessionId) || [];
  list.push(params.args.map(arg => arg.value ?? arg.description ?? "").join(" "));
  pageErrors.set(sessionId, list);
});

try {
  const tests = [
    ["default layout and Front panel tile", testDefaultLayoutAndFrontPanel],
    ["tile selection and public filtering", testTileSelection],
    ["radio tiles and meter updates", testRadioTiles],
    ["node, links, control operator and link activity tiles", testNodeLinksAndControl],
    ["node tile control fallback and connection labels", testNodeFallbackAndConnection],
    ["optional diagnostic tiles", testOptionalDiagnostics],
    ["connect, DTMF, quick, radio control and scheduler tiles", testFormAndActionTiles],
    ["customizer show, move, reset, cancel and save", testCustomizer],
  ];
  for (const [name, run] of tests) {
    await run({ harness, cdp, pageErrors });
    const errors = [...pageErrors.values()].flat();
    assert.deepEqual(errors, [], `page errors during ${name}`);
    console.log("  ok", name);
  }
  console.log("dashboard browser tests passed");
} catch (error) {
  failed = true;
  console.error("FAIL", error.message);
  if (browser.stderr()) console.error(browser.stderr().trim());
  throw error;
} finally {
  await cdp.send("Browser.close").catch(() => {});
  cdp.close();
  await new Promise(resolve => {
    if (browser.proc.exitCode !== null) return resolve();
    const timer = setTimeout(() => { browser.proc.kill(); resolve(); }, 3000);
    browser.proc.once("exit", () => { clearTimeout(timer); resolve(); });
  });
  await rm(browser.profileDir, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 }).catch(() => {});
  await harness.close().catch(() => {});
  if (failed) process.exitCode = 1;
}
