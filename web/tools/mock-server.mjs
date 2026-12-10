/**
 * Local preview server. It serves web/src and answers the node's API with
 * fixed sample data, so the page can be developed and looked at without
 * hardware. It is a development tool: it is not part of the build.
 *
 * Run: npm run dev   (port 3000, or PORT=...)
 */
import http from "node:http";
import { readFile } from "node:fs/promises";
import path from "node:path";
import { WebSocketServer } from "ws";

const webRoot = path.resolve(import.meta.dirname, "..");
const srcDir = path.join(webRoot, "src");
const port = Number(process.env.PORT || 3000);

const MIME = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".svg": "image/svg+xml",
  ".png": "image/png",
};

/* Settings schema, defaults and command actions come from the firmware's own
 * sources, so the mock never drifts from the node: main/config.h
 * (CONFIG_FIELDS) and main/cmd_table.c (CMD_ACTIONS). */
const repoRoot = path.resolve(webRoot, "..");
const TYPES = { S: "string", B: "bool", I: "int", F: "float", E: "enum" };

function readSchema(header) {
  const fields = [];
  const defaults = {};
  const row = /X\((\w+),\s*([SBIFE]),\s*\w+,\s*("[^"]*"|[-\d.]+),\s*([-\d.]+),\s*([-\d.]+),\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)"\)/g;
  for (const [, key, code, value, min, max, group, label, options] of header.matchAll(row)) {
    const type = TYPES[code];
    const field = { key, type, group, label, min: Number(min), max: Number(max) };
    if (options) field.options = options;
    fields.push(field);
    defaults[key] = type === "string" ? JSON.parse(value)
      : type === "bool" ? Number(value) !== 0
      : Number(value);
  }
  return { fields, defaults };
}

function readActions(table) {
  const row = /\{\s*"(\w+)",\s*"([^"]+)",\s*(true|false)/g;
  return [...table.matchAll(row)]
    .map(([, name, label, node]) => ({ name, label, node: node === "true" }))
    .filter(action => action.name !== "none");
}

const { fields: schema, defaults } = readSchema(
  await readFile(path.join(repoRoot, "main/config.h"), "utf8"));

// The scheduler switch, until main/config.h has it.
if (!schema.some(field => field.key === "sched_enable")) {
  schema.push({ key: "sched_enable", type: "bool", group: "Scheduler", label: "Run scheduled entries", min: 0, max: 1 });
  defaults.sched_enable = true;
}
const actions = readActions(
  await readFile(path.join(repoRoot, "main/cmd_table.c"), "utf8"));

// The node's defaults, plus sample values so every page has something to show.
const config = {
  ...defaults,
  node: "42424",
  callsign: "N0CALL",
  autoconnect: "2000",
  dash_tiles: "connect,cat,dtmf,links,radio,radio2,panel,node",
  p1_label: "2 m repeater",
  p2_label: "Link to Mt. Ord",
  p2_role: 1,
  peers: [
    { node: "2000", name: "Club hub", host: "10.0.0.20", port: 4569 },
    { node: "2345", host: "10.0.0.45", port: 4569 },
  ],
  phones: [{ user: "n0call", callsign: "N0CALL", enabled: true }],
  ct_local: [
    { f1: 880, f2: 0, ms: 80 },
    { f1: 1320, f2: 0, ms: 60 },
  ],
  ct_link: [{ f1: 660, f2: 880, ms: 120 }],
  ct_port: [{ f1: 1200, f2: 0, ms: 80 }],
  macros: [{ code: "*51", cmd: "*355553" }],
  quick: [
    { label: "Status", cmd: "*70" },
    { label: "Parrot", cmd: "*355553" },
    { label: "Disconnect all", cmd: "*806" },
  ],
  commands_default: [
    { code: "*1", action: "disconnect", login: false },
    { code: "*3", action: "connect", login: false },
    { code: "*70", action: "status", login: false },
    { code: "*806", action: "disconnect_all", login: false },
    { code: "*A1", action: "login", login: false },
  ],
  commands: null,
  dtmf_users: [{ id: "1234", name: "N0CALL" }],
  secrets_set: {
    admin_password: true,
    node_pass: true,
    wifi_ssid: "HomeNet",
    phones: { n0call: true },
    otp: { 1234: true },
  },
};

const status = {
  node: "42424",
  callsign: "N0CALL",
  version: "v1.4.2",
  uptime: 3725,
  ports: [
    {
      label: "2 m repeater", on: true, cos: false, ctcss: true, vox: false, rx: false, ptt: false,
      timeout: false, ptt_fault: false, forced_drop: false, cos_locked: false,
      cos_src: 1, ctcss_and_cos: false,
    },
    {
      label: "Link to Mt. Ord", on: true, cos: false, ctcss: false, vox: false, rx: false, ptt: false,
      timeout: false, ptt_fault: false, forced_drop: false, cos_locked: false,
      cos_src: 1, ctcss_and_cos: false, node: "1999", link: "transceive", codec_ok: true,
    },
  ],
  mic_ptt: false,
  cat: {
    radio: "Icom IC-7300", ok: true, paused: false, freq: 146520000, mode: "FM",
    caps: 31, tone: 100, tone_mode: 1, err: "",
  },
  meters: { rx: -42, tx: -60, mic: -70, spk: -24, rx2: -80, tx2: -60 },
  net: {
    up: true, ip: "192.168.1.42", ap: false, via: "wifi", rssi: -58,
    mode: "internet", eth_present: false, eth_link: false,
  },
  reg: { enabled: true, ok: true, msg: "registered" },
  sys: {
    heap_int: 142000, heap_int_min: 120000, heap_psram: 3200000,
    panel_spk: true, supply_low: false, supply_mv: 12000,
    usb_only: false, mic_sense_mv: 1200, ptt_sense_mv: 3300,
    audio_overruns: 0, reset_reason: "power on", ptt_faults: 0,
    keyups: 14, tx_s: 320, timeouts: 0,
    stack_free: { audio: 2400, net: 3100, ui: 5200 },
  },
  links: [
    {
      node: "1999", name: "Link to Mt. Ord", kind: "port", state: "up", mode: "transceive",
      dir: "local", permanent: false, rx: false, tx: true,
    },
    {
      node: "2000", name: "W0ABC hub", kind: "node", state: "up", mode: "T",
      dir: "OUT", permanent: false, up_s: 600, last_keyed_s: 12, rtt: 42,
      jb_ms: 60, lost: 0, rx: true, tx: false, linked: "3000",
    },
    {
      node: "2345", name: "", kind: "phone", state: "up", mode: "T",
      dir: "IN", permanent: false, up_s: 95, last_keyed_s: 4, rtt: 51,
      jb_ms: 60, lost: 2, rx: false, tx: true,
    },
  ],
  events: [
    { id: 1, node: "2000", msg: "connected", ok: true, age_s: 600 },
    { id: 2, node: "2345", msg: "phone app logged in", ok: true, age_s: 95 },
  ],
  ctl: {
    tx_disabled: false, link_disabled: false, user_disabled: false,
    tot_disabled: false, no_incoming: false, alt_hang: false,
    telem: 2, telem_setting: 2, login: null, login_left_s: -1,
    lat_left_s: -1, lat_enabled: false,
  },
};

const ota = {
  running: { version: "v1.4.2", date: "2026-11-20", pending: false },
  other: { usable: true, version: "v1.4.1", date: "2026-10-02" },
  last: "2026-11-20 09:12",
  progress: { state: "idle" },
};

const voice = {
  mounted: true,
  formatting: false,
  used: 2400000,
  total: 8000000,
  pack: { words: 412, bytes: 1800000, credits: "Asterisk and AllStarLink recordings." },
  id_seconds: 0,
  names: [],
  msgs: [8.5, 0, 0, 0, 0, 0, 0, 0],
};

const wifiNetworks = [
  { ssid: "HomeNet", rssi: -48, secure: true },
  { ssid: "HomeNet-5G", rssi: -61, secure: true },
  { ssid: "Neighbour", rssi: -73, secure: true },
  { ssid: "Cafe guest", rssi: -81, secure: false },
];

const session = {
  authed: true,
  needs_setup: false,
  public_dash: true,
  dash_tiles: config.dash_tiles,
};

/* ---------- HTTP ---------- */

function json(res, data, code = 200) {
  const body = JSON.stringify(data);
  res.writeHead(code, {
    "Content-Type": "application/json; charset=utf-8",
    "Cache-Control": "no-store",
  });
  res.end(body);
}

async function readBody(req) {
  const chunks = [];
  for await (const chunk of req) chunks.push(chunk);
  return Buffer.concat(chunks);
}

async function handleApi(req, res, url) {
  const route = url.pathname;

  if (route === "/api/session") return json(res, session);
  if (route === "/api/status") {
    refreshSchedStatus();
    return json(res, status);
  }
  if (route === "/api/schema") return json(res, schema);
  if (route === "/api/actions") return json(res, actions);
  if (route === "/api/config") {
    if (req.method === "POST") {
      const patch = JSON.parse((await readBody(req)).toString() || "{}");
      Object.assign(config, patch);
      return json(res, { saved: true, reboot_needed: false });
    }
    return json(res, config);
  }
  if (route === "/api/ota") {
    if (req.method === "POST") {
      ota.progress = { state: "done", msg: "Installed", done: 1, total: 1 };
      return json(res, { started: true });
    }
    return json(res, ota);
  }
  if (route === "/api/ota/check") return json(res, { newer: false, latest: "v1.4.2" });
  if (route === "/api/ota/install") {
    ota.progress = { state: "done", msg: "Installed", done: 1, total: 1 };
    return json(res, { started: true });
  }
  if (route === "/api/ota/switch") return json(res, { restarting: true });
  if (route === "/api/voice") return json(res, voice);
  if (route === "/api/voice/upload") {
    await readBody(req);
    const message = /^msg\/([1-8])$/.exec(url.searchParams.get("what") || "");
    if (message) voice.msgs[message[1] - 1] = 6.2;
    else voice.id_seconds = 12;
    return json(res, voice);
  }
  if (route === "/api/voice/delete") {
    const body = JSON.parse((await readBody(req)).toString() || "{}");
    const message = /^msg\/([1-8])$/.exec(body.what || "");
    if (message) voice.msgs[message[1] - 1] = 0;
    return json(res, voice);
  }
  if (route === "/api/voice/test") {
    await readBody(req);
    return json(res, { ok: true });
  }
  if (route === "/api/wifi/scan") return json(res, wifiNetworks);
  if (route === "/api/help") {
    res.writeHead(200, { "Content-Type": "text/plain; charset=utf-8" });
    return res.end("*1<node>  disconnect\n*3<node>  connect\n*70  read status\n*806  disconnect all\n");
  }
  if (route === "/api/logs") {
    res.writeHead(200, { "Content-Type": "text/plain; charset=utf-8" });
    return res.end("[00:00:01] node started\n[00:00:04] WiFi connected, 192.168.1.42\n[00:00:05] registered with AllStarLink\n[00:10:12] link 2000 up\n");
  }
  if (route === "/api/connect") {
    const body = JSON.parse((await readBody(req)).toString() || "{}");
    status.events.push({ id: status.events.length + 1, node: body.node, msg: "connected", ok: true, age_s: 0 });
    return json(res, { ok: true });
  }

  if (route === "/api/sched") return handleSched(req, res);
  if (req.method !== "POST") return json(res, { error: "not found" }, 404);

  const body = JSON.parse((await readBody(req)).toString() || "{}");
  if (route === "/api/sched/run") return runSchedEntry(res, body);
  if (route === "/api/sched/preview") return previewSched(res, body);
  if (route === "/api/time") return setClock(res, body);
  if (route === "/api/login" || route === "/api/logout") return json(res, { ok: true });
  if (route === "/api/setup") return json(res, { ok: true });
  if (route === "/api/secrets") return json(res, { ok: true });
  if (route === "/api/peer_check") {
    return json(res, { reachable: true, rtt_ms: 42, ip: "10.0.0.20" });
  }
  if (route === "/api/ct_test" || route === "/api/ptt_test") return json(res, { ok: true });
  if (route === "/api/dtmf" || route === "/api/link_dtmf") return json(res, { ok: true });
  if (route === "/api/cat") {
    if (body.freq) status.cat.freq = body.freq;
    if (body.mode) status.cat.mode = body.mode;
    if (body.tone) status.cat.tone = body.tone;
    if (body.tone_mode) status.cat.tone_mode = { off: 0, enc: 1, tsql: 2 }[body.tone_mode];
    return json(res, { ok: true });
  }
  if (route === "/api/disconnect") return json(res, { ok: true });
  if (route === "/api/reboot" || route === "/api/factory_reset") return json(res, { ok: true });

  return json(res, { error: "not found" }, 404);
}

/* ---------- Scheduler ---------- */

// MOCK_CLOCK=none starts with no clock, to try "Set from this browser"; kept, browser, http or ntp start with that source.
const clock = { src: process.env.MOCK_CLOCK || "ntp", setAt: Date.now() / 1000, offset: 0 };
const sched = { enable: config.sched_enable, dtmf_off: false, last: null, entries: [
  { on: true, name: "Net reminder", type: "daily", act: "say", action: "custom/msg1", at: "18:55", days: 1 << 3 },
  { on: true, name: "Hourly time", type: "interval", act: "say", action: "T", every: 60, from: "07:00", to: "22:00", days: 127 },
  { on: true, name: "Night mode on", type: "daily", act: "cmd", action: "*A3", at: "22:00", days: 127, reapply: true },
  { on: false, name: "Monthly test", type: "monthly", act: "cw", action: "TEST", at: "10:00", mday: 0, nth: 1, wday: 6 },
].map(entry => blankSchedEntry(entry)) };
sched.entries[0].last = Math.floor(Date.now() / 1000) - 86400;
sched.entries[0].result = "ok";
sched.last = [0, sched.entries[0].last, "Net reminder", "ok", ""];

function blankSchedEntry(fields) {
  return {
    on: true, name: "", type: "daily", act: "cmd", action: "", at: "00:00", days: 127,
    mday: 0, nth: 0, wday: 0, date: "", every: 0, from: "00:00", to: "00:00",
    delay: 0, reapply: false, ...fields,
  };
}

const pad = number => String(number).padStart(2, "0");
const minutesOf = text => Number(text.slice(0, 2)) * 60 + Number(text.slice(3, 5));
const nodeNow = () => Math.floor(Date.now() / 1000) + clock.offset;

/** True when the entry is due in the minute that starts at date (server local time). */
function isDue(entry, date) {
  const minute = date.getHours() * 60 + date.getMinutes();
  const day = date.getDay();
  const dayOk = (entry.days >> day) & 1;

  if (entry.type === "daily") return dayOk && minute === minutesOf(entry.at);
  if (entry.type === "interval") {
    const [start, end] = [minutesOf(entry.from), minutesOf(entry.to)];
    const inside = start === end || (start < end ? minute >= start && minute < end : minute >= start || minute < end);
    return dayOk && inside && minute % entry.every === 0;
  }
  if (entry.type === "monthly") {
    if (minute !== minutesOf(entry.at)) return false;
    if (entry.mday > 0) return date.getDate() === entry.mday;
    const nth = Math.floor((date.getDate() - 1) / 7) + 1;
    const isLast = date.getDate() + 7 > new Date(date.getFullYear(), date.getMonth() + 1, 0).getDate();
    return day === entry.wday && (entry.nth === 5 ? isLast : nth === entry.nth);
  }
  if (entry.type === "once") {
    return minute === minutesOf(entry.at) && entry.date === `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`;
  }
  return false;
}

/** The next runs (epoch seconds) of an entry, found by stepping minute by minute. */
function nextRuns(entry, count) {
  const runs = [];
  if (entry.type === "startup") return runs;
  const start = Math.floor(nodeNow() / 60 + 1) * 60;
  for (let t = start; runs.length < count && t < start + 400 * 86400; t += 60) {
    if (isDue(entry, new Date(t * 1000))) runs.push(t);
  }
  return runs;
}

const localText = epoch => new Date(epoch * 1000)
  .toLocaleString("en-GB", { weekday: "short", day: "2-digit", month: "short", hour: "2-digit", minute: "2-digit" })
  .replace(",", "");

/** Check an entry the way the node does and return a message, or "" when fine. */
function entryProblem(entry) {
  if (!entry.name || entry.name.length > 15) return "name must be 1 to 15 characters";
  if (!entry.action || entry.action.length > 47) return "action must be 1 to 47 characters";
  if (entry.act === "cmd" && entry.action.trim().split(/\s+/).length > 3) return "at most 3 commands";
  if (entry.type === "interval" && !(entry.every >= 5 && entry.every <= 1440)) return "every must be 5 to 1440 minutes";
  if (entry.type === "once" && !/^\d{4}-\d{2}-\d{2}$/.test(entry.date)) return "date is missing";
  return "";
}

function schedInfo() {
  const now = nodeNow();
  const set = clock.src !== "none";
  return {
    enable: sched.enable,
    running: sched.enable && !sched.dtmf_off,
    dtmf_off: sched.dtmf_off,
    max: 20,
    clock: {
      set, src: clock.src, age_s: set ? Math.round(Date.now() / 1000 - clock.setAt) : -1,
      now, local: set ? localText(now) : "", tz: config.tz,
    },
    entries: sched.entries.map(entry => {
      const [next] = set ? nextRuns(entry, 1) : [];
      return { ...entry, next: next || 0, next_local: next ? localText(next) : "", last: entry.last || 0, result: entry.result || "", why: entry.why || "" };
    }),
  };
}

/** The "sched" object of the status message. */
function schedStatus() {
  const info = schedInfo();
  const soonest = info.entries
    .map((entry, index) => [index, entry.next, entry.name, entry.next_local.replace(/ \d+ \w+ /, " ")])
    .filter(([index, next]) => next && sched.entries[index].on)
    .sort((a, b) => a[1] - b[1])
    .slice(0, 3);
  return { running: info.running, enable: sched.enable, dtmf_off: sched.dtmf_off, clock: clock.src, next: soonest, last: sched.last };
}

let statusAt = 0;
function refreshSchedStatus() {
  if (Date.now() - statusAt < 1000) return;
  statusAt = Date.now();
  status.sched = schedStatus();
}

async function handleSched(req, res) {
  if (req.method === "POST") {
    const body = JSON.parse((await readBody(req)).toString() || "{}");
    if (body.entries) {
      for (const [index, entry] of body.entries.entries()) {
        const problem = entryProblem(entry);
        if (problem) return json(res, { error: `entry ${index + 1}: ${problem}` }, 400);
      }
      sched.entries = body.entries.map(entry => {
        const old = sched.entries.find(item => item.name === entry.name) || {};
        return blankSchedEntry({ ...entry, last: old.last, result: old.result, why: old.why });
      });
    }
    if (typeof body.enable === "boolean") {
      sched.enable = body.enable;
      config.sched_enable = body.enable;
    }
    statusAt = 0;
  }
  json(res, schedInfo());
}

function runSchedEntry(res, body) {
  const entry = sched.entries[body.i];
  if (!entry) return json(res, { error: "no such entry" }, 400);
  entry.last = nodeNow();
  entry.result = "ok";
  sched.last = [body.i, entry.last, entry.name, "ok", ""];
  statusAt = 0;
  json(res, { ok: true });
}

function previewSched(res, entry) {
  const problem = entryProblem(entry);
  if (problem) return json(res, { error: problem }, 400);
  const next = nextRuns(entry, 3);
  json(res, { next, local: next.map(localText) });
}

function setClock(res, body) {
  if (clock.src === "ntp" || clock.src === "http") return json(res, { ok: false, src: clock.src });
  clock.src = "browser";
  clock.setAt = Date.now() / 1000;
  clock.offset = body.t - Math.floor(Date.now() / 1000);
  statusAt = 0;
  json(res, { ok: true, src: clock.src });
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, `http://${req.headers.host}`);

  if (url.pathname.startsWith("/api/")) {
    try {
      await handleApi(req, res, url);
    } catch (error) {
      json(res, { error: error.message }, 500);
    }
    return;
  }

  const relative = url.pathname === "/" ? "index.html" : url.pathname.slice(1);
  const file = path.join(srcDir, relative);

  if (!file.startsWith(srcDir)) {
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

/* ---------- Live updates ---------- */

const sockets = new WebSocketServer({ server, path: "/ws" });

sockets.on("connection", socket => {
  const flags = () => {
    const phase = Math.floor(Date.now() / 1000) % 8;
    const ptt = phase > 5;
    // per port (port 2 shifted by 10): cos, ctcss, vox, rx, timeout, ptt,
    // ptt_sense, ptt_fault, forced_drop, cos_locked; bit 20 mic_ptt.
    // Port 1 hears someone, port 2 (the link radio) transmits it.
    return (ptt ? 1 << 5 : 0) | (ptt ? 0 : 1 << 3 | 1) | (ptt ? 0 : 1 << 15);
  };

  const sendMeters = () => {
    const time = Date.now() / 1000;
    const level = ptt => (ptt ? -18 : -42) + Math.sin(time * 1.7) * 4;
    socket.send(JSON.stringify({
      t: "m",
      m: [
        Number(level(false).toFixed(1)),
        Number(level(flags() & 32).toFixed(1)),
        -70,
        -24,
        -80,
        Number(level(!(flags() & 32)).toFixed(1)),
      ],
      f: flags(),
    }));
  };

  const sendStatus = () => {
    refreshSchedStatus();
    socket.send(JSON.stringify({ t: "status", ...status }));
  };
  sendStatus();
  const fullTimer = setInterval(sendStatus, 1000);
  const meterTimer = setInterval(sendMeters, 200);

  // Listen: "L1" starts a soft 440 Hz tone as 8 kHz mu-law, 100 ms per message.
  let listenTimer = null, phase = 0;
  const muLaw = sample => {
    let value = Math.max(-32635, Math.min(32635, Math.round(sample)));
    const sign = value < 0 ? 0x80 : 0;
    value = Math.abs(value) + 0x84;
    let exponent = 7;
    for (let mask = 0x4000; !(value & mask) && exponent > 0; mask >>= 1) exponent--;
    return ~(sign | (exponent << 4) | ((value >> (exponent + 3)) & 0x0f)) & 0xff;
  };
  socket.on("message", (data, isBinary) => {
    if (isBinary) return;
    const text = data.toString();
    if (text === "L1" && !listenTimer) {
      listenTimer = setInterval(() => {
        const bytes = Buffer.alloc(800);
        for (let i = 0; i < bytes.length; i++, phase++) bytes[i] = muLaw(4000 * Math.sin(2 * Math.PI * 440 * phase / 8000));
        socket.send(bytes, { binary: true });
      }, 100);
    } else if (text === "L0") {
      clearInterval(listenTimer);
      listenTimer = null;
    }
  });

  socket.on("close", () => {
    clearInterval(fullTimer);
    clearInterval(meterTimer);
    clearInterval(listenTimer);
  });
});

// Local only by default; HOST=0.0.0.0 to try it from a phone on the LAN.
const host = process.env.HOST || "127.0.0.1";
server.listen(port, host, () => {
  console.log(`Mock node on http://${host === "0.0.0.0" ? "localhost" : host}:${port}`);
});
