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
  const defines = {};
  for (const [, name, value] of header.matchAll(/^#define\s+(\w+)\s+([-\d.]+)\b/gm))
    defines[name] = Number(value);
  const bound = token => (Object.hasOwn(defines, token) ? defines[token] : Number(token));
  const fields = [];
  const defaults = {};
  const row = /X\((\w+),\s*([SBIFE]),\s*\w+,\s*("[^"]*"|[-\d.]+),\s*([-\d.]+|\w+),\s*([-\d.]+|\w+),\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)"\)/g;
  for (const [, key, code, value, min, max, group, label, options] of header.matchAll(row)) {
    const type = TYPES[code];
    const field = { key, type, group, label, min: bound(min), max: bound(max) };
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
  cat_profile: "ic7300",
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
      label: "2 m repeater", on: true, cos: false, cos_raw: false, ctcss: true, vox: false, rx: false, ptt: false,
      timeout: false, ptt_fault: false, forced_drop: false, cos_locked: false,
      cos_src: 1, ctcss_and_cos: false,
    },
    {
      label: "Link to Mt. Ord", on: true, cos: false, cos_raw: false, ctcss: false, vox: false, rx: false, ptt: false,
      timeout: false, ptt_fault: false, forced_drop: false, cos_locked: false,
      cos_src: 1, ctcss_and_cos: false, node: "1999", link: "transceive", codec_ok: true,
    },
  ],
  mic_ptt: false,
  dash: { act: 0, dtmf: 0, hl: 0 },
  cat: {
    radio: "Icom IC-7300", ok: true, paused: false, freq: 146520000, mode: "FM",
    caps: 223, tone: 100, tone_mode: 1, power_w: 50, tuner: 1, err: "",
  },
  meters: { rx: -42, tx: -60, mic: -70, spk: -24, rx2: -80, tx2: -60 },
  net: {
    up: true, ip: "192.168.1.42", ap: false, via: "wifi", rssi: -58,
    mode: "internet", eth_present: false, eth_link: false,
  },
  reg: { enabled: true, ok: true, msg: "registered" },
  sys: {
    heap_int: 142000, heap_int_min: 120000, heap_psram: 3200000,
    heap_int_total: 327680, heap_psram_total: 8388608,
    panel_spk: true, setup_mode: false, supply_low: false, supply_mv: 12000,
    usb_only: false, mic_sense_mv: 1200, ptt_sense_mv: 3300,
    audio_overruns: 0, reset_reason: "power on", ptt_faults: 0,
    keyups: 14, tx_s: 320, timeouts: 0, cpu: [18, 6],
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
      jb_ms: 60, lost: 0, played: 0, jit: 6, rx: true, tx: false, linked: "3000",
    },
    {
      node: "2345", name: "", kind: "phone", state: "up", mode: "T",
      dir: "IN", permanent: false, up_s: 95, last_keyed_s: 4, rtt: 51,
      jb_ms: 60, lost: 2, played: 0, jit: 14, rx: false, tx: true,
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

// Radio setup wizard: PTT test tone and setup mode.
const pttTest = { port: -1, until: 0 };
let setupOn = false;
let setupOwner = "";   // the wizard page id that owns setup mode (firmware also checks the session)
let setupTouch = 0;
const SETUP_TIMEOUT_MS = 180000;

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

// Sample of the built-in table in main/radio_profiles.c for the offline
// preview. Bands, limits and effective caps match the firmware.
const bands = rows => rows.map(([low, high]) => ({ low_hz: low, high_hz: high }));
const HF_LOW = [[1800000, 2000000], [3500000, 4000000]];
const HF_HIGH = [
  [7000000, 7300000], [10100000, 10150000], [14000000, 14350000],
  [18068000, 18168000], [21000000, 21450000], [24890000, 24990000], [28000000, 29700000],
];
const baseProfiles = [
  {
    id: "ic7300", label: "Icom IC-7300", source: "builtin", proto: "civ", civ: 0x94,
    caps: ["ssb", "fm", "shift", "tone", "power", "mem", "tuner"], max_w: 100, any_band: false,
    bands: bands([...HF_LOW, [5351500, 5366500], ...HF_HIGH, [50000000, 54000000]]),
  },
  {
    id: "ic7100", label: "Icom IC-7100", source: "builtin", proto: "civ", civ: 0x88,
    caps: ["ssb", "fm", "shift", "tone", "power", "mem", "tuner"], max_w: 100, any_band: false,
    bands: bands([...HF_LOW, [5255000, 5405000], ...HF_HIGH, [50000000, 54000000],
      [144000000, 148000000], [430000000, 450000000], [1240000000, 1320000000]]),
  },
  {
    id: "g90", label: "Xiegu G90", source: "builtin", proto: "civ", civ: 0x88,
    caps: ["ssb", "power", "tuner"], max_w: 20, any_band: false, power: { kind: "range", watts: [1, 20] },
    bands: bands([...HF_LOW, [5351500, 5366500], ...HF_HIGH]),
  },
  {
    id: "tmd710", label: "Kenwood TM-D710", source: "builtin", proto: "kenwood_fm", civ: 0,
    caps: ["fm", "shift", "tone", "power"], max_w: 50, any_band: false,
    bands: bands([[144000000, 148000000], [430000000, 450000000]]),
  },
  {
    id: "ft991a", label: "Yaesu FT-991A", source: "builtin", proto: "yaesu", civ: 0,
    caps: ["ssb", "fm", "shift", "tone", "power", "mem", "dig"], max_w: 100, any_band: false,
    bands: bands([...HF_LOW, ...HF_HIGH, [50000000, 54000000], [144000000, 148000000], [430000000, 450000000]]),
  },
  {
    id: "ts480", label: "Kenwood TS-480", source: "builtin", proto: "kenwood", civ: 0,
    caps: ["ssb", "fm", "power"], max_w: 100, any_band: false,
    bands: bands([...HF_LOW, [5250000, 5450000], ...HF_HIGH, [50000000, 52000000]]),
  },
];

let overrideText = "";
let overrideProfiles = [];
let override = { state: "none", count: 0, errors: [] };

const MOCK_PROTOCOLS = new Set(["kenwood", "kenwood_fm", "yaesu", "yaesu5", "civ"]);
const MOCK_CAPS = new Set(["ssb", "fm", "shift", "tone", "power", "mem", "dig", "tuner"]);

// "5, 100" (2 to 4 rising watts) or "1-20" (a range), like the firmware parser.
function mockPower(text) {
  const whole = part => (/^\d+$/.test(part.trim()) && Number(part) >= 1 && Number(part) <= 65535 ? Number(part) : null);
  if (text.includes("-")) {
    const [low, high] = text.split("-").map(whole);
    return low !== null && high !== null && low < high ? { kind: "range", watts: [low, high] } : null;
  }
  const watts = text.split(",").map(whole);
  const rising = watts.every((w, i) => w !== null && (i === 0 || w > watts[i - 1]));
  return rising && watts.length >= 2 && watts.length <= 4 ? { kind: "steps", watts } : null;
}

function mockMhz(text) {
  const match = /^(\d+)(?:\.(\d{1,6}))?$/.exec(text);
  if (!match) return null;
  const hz = Number(match[1]) * 1000000 + Number((match[2] || "").padEnd(6, "0"));
  return hz >= 100000 && hz <= 2000000000 ? hz : null;
}

function mockCiv(text) {
  let value;
  if (/^0x[0-9a-f]+$/i.test(text)) value = parseInt(text.slice(2), 16);
  else if (/^\d+$/.test(text)) value = Number(text);
  else return null;
  return value >= 1 && value <= 0xDF ? value : null;
}

// Small copy of the firmware validator and parser contract, enough for the
// preview to show the same acceptance and line errors as the node.
function parseMockOverride(text) {
  const errors = [];
  const add = (line, message) => { if (errors.length < 8) errors.push({ line, message }); };
  if (Buffer.byteLength(text, "utf8") > 4096)
    return { ok: false, errors: [{ line: 0, message: "file is larger than 4096 bytes" }] };
  if (text.charCodeAt(0) === 0xFEFF) text = text.slice(1);
  const out = [];
  let block = null;
  let skipping = false;

  const finish = () => {
    if (!block) return;
    if (!block.seen.has("name")) add(block.header, `profile ${block.id}: missing name`);
    if (!block.seen.has("proto")) add(block.header, `profile ${block.id}: missing proto`);
    else if (block.civLine && block.proto !== "civ") add(block.civLine, "civ is only for CI-V profiles");
    if (!block.bandSeen) add(block.header, `profile ${block.id}: missing band`);
    if (block.power) {
      const top = block.power.watts[block.power.watts.length - 1];
      if (block.proto === "kenwood_fm") add(block.powerLine, "power steps and ranges do not fit kenwood_fm");
      else if (!block.caps.includes("power") || block.maxW === 0) add(block.powerLine, "power needs caps = power and max_w");
      else if (top > block.maxW) add(block.powerLine, "power is above max_w");
    }
    block = null;
  };

  const lines = text.split(/\r\n|\n|\r/);
  for (let i = 0; i < lines.length; i++) {
    const lineNo = i + 1;
    const raw = lines[i];
    if (raw.length > 96) {
      add(lineNo, `line is longer than 96 chars`);
      continue;
    }
    const line = raw.trim();
    if (!line || line[0] === "#" || line[0] === ";") continue;
    if (/^profile(?:\s|$)/.test(line)) {
      finish();
      skipping = false;
      const id = line.slice(7).trim();
      if (!id) { add(lineNo, "missing profile id"); skipping = true; continue; }
      if (!/^[a-z0-9_-]{1,11}$/.test(id)) { add(lineNo, `bad profile id '${id}'`); skipping = true; continue; }
      if (out.some(profile => profile.id === id)) {
        add(lineNo, `duplicate profile id '${id}'`);
        skipping = true;
        continue;
      }
      if (out.length >= 8) { add(lineNo, "more than 8 override profiles"); skipping = true; continue; }
      block = {
        id, header: lineNo, seen: new Set(), keys: new Set(), name: "", proto: "", civ: 0, civLine: 0,
        caps: [], maxW: 0, bands: [], bandSeen: false, bandAny: false, bandLines: 0,
      };
      out.push(block);
      continue;
    }
    if (skipping) continue;
    if (!block) { add(lineNo, "key outside a profile block"); continue; }
    const eq = line.indexOf("=");
    if (eq < 0) { add(lineNo, "expected key = value"); continue; }
    const key = line.slice(0, eq).trim();
    const value = line.slice(eq + 1).trim();
    if (!key) { add(lineNo, "missing key"); continue; }
    if (key === "name" || key === "proto" || key === "civ" || key === "caps" || key === "max_w" || key === "power") {
      if (block.keys.has(key)) { add(lineNo, `duplicate key '${key}'`); continue; }
      block.keys.add(key);
    }
    if (key === "name") {
      block.seen.add("name");
      if (!value) { add(lineNo, "name is empty"); continue; }
      if (value.length > 63) { add(lineNo, "name is longer than 63 chars"); continue; }
      block.name = value;
    } else if (key === "proto") {
      block.seen.add("proto");
      if (!MOCK_PROTOCOLS.has(value)) { add(lineNo, `bad proto '${value}'`); continue; }
      block.proto = value;
    } else if (key === "civ") {
      const addr = mockCiv(value);
      if (addr === null) { add(lineNo, "civ must be 0x01 to 0xDF"); continue; }
      block.civ = addr;
      block.civLine = lineNo;
    } else if (key === "caps") {
      const items = value ? value.split(",").map(item => item.trim()) : [];
      if (items.some(item => !item)) { add(lineNo, "empty cap in list"); continue; }
      const bad = items.find(item => !MOCK_CAPS.has(item));
      if (bad) { add(lineNo, `bad cap '${bad}'`); continue; }
      block.caps = items;
    } else if (key === "max_w") {
      if (!/^\d+$/.test(value) || Number(value) > 65535) { add(lineNo, "max_w must be 0 to 65535"); continue; }
      block.maxW = Number(value);
    } else if (key === "power") {
      const power = mockPower(value);
      if (!power) { add(lineNo, "power: 2 to 4 rising watts, or lo-hi"); continue; }
      block.power = power;
      block.powerLine = lineNo;
    } else if (key === "band") {
      block.bandSeen = true;
      if (value === "any") {
        if (block.bandAny) { add(lineNo, "duplicate band = any"); continue; }
        if (block.bands.length) { add(lineNo, "band = any cannot be combined with ranges"); continue; }
        block.bandAny = true;
        continue;
      }
      if (block.bandAny) { add(lineNo, "band = any cannot be combined with ranges"); continue; }
      if (block.bandLines >= 16) { add(lineNo, "more than 16 bands"); continue; }
      block.bandLines++;
      const dash = value.indexOf("-");
      if (dash < 0) { add(lineNo, "bad band range"); continue; }
      const low = mockMhz(value.slice(0, dash).trim());
      const high = mockMhz(value.slice(dash + 1).trim());
      if (low === null || high === null) { add(lineNo, "bad band range"); continue; }
      if (low >= high) { add(lineNo, "band low must be below high"); continue; }
      block.bands.push({ low_hz: low, high_hz: high });
    } else {
      add(lineNo, `unknown key '${key}'`);
    }
  }
  finish();
  if (errors.length) return { ok: false, errors };
  const profiles = out.map(profile => ({
    id: profile.id, label: profile.name, source: "file", proto: profile.proto, civ: profile.civ,
    caps: profile.maxW === 0 ? profile.caps.filter(cap => cap !== "power") : profile.caps,
    power: profile.power || { kind: "levels", watts: [] },
    max_w: profile.maxW, any_band: profile.bandAny, bands: profile.bandAny ? [] : profile.bands,
  }));
  return { ok: true, profiles };
}

function mockProfiles() {
  const byId = new Map(overrideProfiles.map(profile => [profile.id, profile]));
  const withPower = profile => ({ power: { kind: "levels", watts: [] }, ...profile });
  // a file profile with a built-in ID replaces it and carries the built-in as base
  const list = baseProfiles.map(profile => (byId.has(profile.id)
    ? { ...byId.get(profile.id), base: withPower(profile) }
    : withPower(profile)));
  for (const profile of overrideProfiles) {
    if (!baseProfiles.some(base => base.id === profile.id)) list.push(profile);
  }
  return list;
}

const MOCK_CAP_BITS = { ssb: 1, shift: 2, tone: 4, power: 8, mem: 16, dig: 32, fm: 64, tuner: 128 };

function syncMockCat() {
  if (!config.cat_profile) {
    delete status.cat;
    return;
  }
  const profile = mockProfiles().find(item => item.id === config.cat_profile);
  if (!profile) {
    status.cat = { radio: config.cat_profile, ok: false, paused: false, freq: 0, mode: "", caps: 0, tone: 0, tone_mode: 0, err: "saved radio profile is missing" };
    return;
  }
  if (!status.cat) status.cat = { radio: profile.label, ok: true, paused: false, freq: 146520000, mode: "FM", caps: 0, tone: 100, tone_mode: 1, err: "" };
  status.cat.radio = profile.label;
  status.cat.caps = profile.caps.reduce((mask, cap) => mask | (MOCK_CAP_BITS[cap] || 0), 0);
}

function saveMockOverride(text) {
  const parsed = parseMockOverride(text);
  if (!parsed.ok) return parsed;
  overrideText = text;
  overrideProfiles = parsed.profiles;
  override = overrideProfiles.length
    ? { state: "active", count: overrideProfiles.length, errors: [] }
    : { state: "none", count: 0, errors: [] };
  return { ok: true, profiles: overrideProfiles.length, errors: [] };
}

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
      syncMockCat();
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
  if (route === "/api/dash") return json(res, dashJson(url.searchParams.get("k")));
  if (route === "/api/cat/detect" && req.method === "GET") return json(res, catDetectState());
  if (route === "/api/cat/profiles" && req.method === "GET") return json(res, { profiles: mockProfiles(), override });
  if (route === "/api/cat/profiles/file" && req.method === "GET") {
    res.writeHead(200, { "Content-Type": "text/plain; charset=utf-8", "Cache-Control": "no-store" });
    return res.end(overrideText);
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
  if (route === "/api/ct_test") return json(res, { ok: true });
  if (route === "/api/ptt_test") {
    const port = body.port === 2 ? 1 : 0;
    const seconds = Number.isFinite(body.seconds) ? Math.max(0, Math.min(10, body.seconds)) : 10;
    const on = port ? config.p2_role !== 0 : config.p1_role !== 0;
    if (!on && seconds > 0) return json(res, { error: "this port is off: choose what is connected first" }, 409);
    pttTest.port = seconds > 0 ? port : -1;
    pttTest.until = seconds > 0 ? Date.now() + seconds * 1000 : 0;
    return json(res, { ok: true });
  }
  if (route === "/api/radio_setup") {
    if (!body.id) return json(res, { error: "id (the wizard page's id) is required" }, 400);
    if (setupOn && Date.now() - setupTouch > SETUP_TIMEOUT_MS) setupOn = false;
    const mine = setupOn && body.id === setupOwner;
    if (body.alive) {
      if (mine) setupTouch = Date.now();
      return json(res, { ok: true, on: mine });
    }
    if (setupOn && !mine) return json(res, { error: "radio setup is open in another window or session" }, 409);
    setupOn = !!body.on;
    setupOwner = setupOn ? body.id : "";
    setupTouch = Date.now();
    status.sys.setup_mode = setupOn;
    if (!setupOn) {  // leaving setup stops any PTT test tone
      pttTest.port = -1;
      pttTest.until = 0;
    }
    return json(res, { ok: true, on: setupOn });
  }
  if (route === "/api/dtmf" || route === "/api/link_dtmf") {
    logDtmf(route === "/api/dtmf" ? "web" : "link", body.cmd || body.digits || "");
    return json(res, { ok: true });
  }
  if (route === "/api/cat/detect") {
    catDetect.started = Date.now();
    return json(res, { ok: true });
  }
  if (route === "/api/cat/profiles/file") {
    if (typeof body.text !== "string") return json(res, { error: "text is required" }, 400);
    const result = saveMockOverride(body.text);
    if (result.ok) {
      syncMockCat();
      return json(res, result);
    }
    return json(res, { error: "profile file rejected", errors: result.errors }, 400);
  }
  if (route === "/api/cat/profiles/clear") {
    overrideText = "";
    overrideProfiles = [];
    override = { state: "none", count: 0, errors: [] };
    syncMockCat();
    return json(res, { ok: true });
  }
  if (route === "/api/cat") {
    if (!status.cat) return json(res, { error: "radio control is off" }, 409);
    if (body.freq) {
      const hz = Number(body.freq);
      if (!Number.isInteger(hz) || hz < 100000 || hz > 2000000000)
        return json(res, { error: "frequency out of range" }, 400);
      const profile = mockProfiles().find(item => item.id === config.cat_profile);
      if (profile && !profile.any_band && !profile.bands.some(band => hz >= band.low_hz && hz <= band.high_hz))
        return json(res, { error: "frequency is outside this radio's bands" }, 409);
      status.cat.freq = hz;
    }
    if (body.mode) {
      const profile = mockProfiles().find(item => item.id === config.cat_profile);
      if (body.mode === "FM" && profile && !profile.caps.includes("fm"))
        return json(res, { error: "not supported by this radio" }, 409);
      status.cat.mode = body.mode;
    }
    if (body.power_w !== undefined) {
      const profile = mockProfiles().find(item => item.id === config.cat_profile);
      const power = profile?.power || { kind: "levels", watts: [] };
      const w = Number(body.power_w);
      const ok = Number.isInteger(w) && w >= 1 && (power.kind === "steps" ? power.watts.includes(w)
        : power.kind === "range" ? w >= power.watts[0] && w <= power.watts[1] : w <= (profile?.max_w || 0));
      if (!ok) return json(res, { error: "power is outside this radio's range" }, 409);
      status.cat.power_w = w;
    }
    if (typeof body.tuner === "boolean") status.cat.tuner = body.tuner ? 1 : 0;
    if (body.tune) status.cat.tuner = 2;
    if (body.tone) status.cat.tone = body.tone;
    if (body.tone_mode) status.cat.tone_mode = { off: 0, enc: 1, tsql: 2 }[body.tone_mode];
    return json(res, { ok: true });
  }
  if (route === "/api/disconnect") return json(res, { ok: true });
  if (route === "/api/reboot" || route === "/api/factory_reset") return json(res, { ok: true });

  return json(res, { error: "not found" }, 404);
}

/* ---------- Detect radio ---------- */

// A pretend sweep: about 3 s of progress, then it finds a Xiegu G90.
const catDetect = { started: 0 };
function catDetectState() {
  if (!catDetect.started) return { running: false, found: false, msg: "" };
  const s = (Date.now() - catDetect.started) / 1000;
  if (s < 1.5) return { running: true, found: false, msg: "Looking for an Icom on the 3.5 mm jack (CI-V)" };
  if (s < 3) return { running: true, found: false, msg: "Looking for a Kenwood or Yaesu" };
  Object.assign(config, { cat_profile: "ic7100", ser_baud: 4, ser_line: 0, cat_civ_addr: "" });
  syncMockCat();
  return { running: false, found: true, msg: "Found Icom IC-7100 (CI-V 88) at 19200 baud on the 3.5 mm jack. Saved." };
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
  // Like the firmware: no clock gives empty lists and clock false.
  if (clock.src === "none") return json(res, { next: [], local: [], clock: false });
  const next = nextRuns(entry, 3);
  json(res, { next, local: next.map(localText), clock: true });
}

function setClock(res, body) {
  if (clock.src === "ntp" || clock.src === "http") return json(res, { ok: false, src: clock.src });
  clock.src = "browser";
  clock.setAt = Date.now() / 1000;
  clock.offset = body.t - Math.floor(Date.now() / 1000);
  statusAt = 0;
  json(res, { ok: true, src: clock.src });
}

/* ---------- Optional dashboard tiles ---------- */

/*
 * Plausible, changing data for the Activity, DTMF log, Node health, Audio
 * levels and Link quality tiles. Port 1 keys for 6 s of every 8 s (the same
 * rhythm as the meters), link 2000 now and then, and a health sample is
 * added every 30 s (seeded with an hour so the trends have a shape).
 */
const startedAt = Date.now();
const activity = [];   // { who, start (ms), end (ms, 0 = open) }, oldest first
const dtmfLog = [];    // { at (ms), src, digits, ok, result }, oldest first
const health = [];     // { mv, rssi (null = no WiFi), heap, cpu }, oldest first
const HEALTH_EVERY_MS = 30000;

const wobble = (time, period, size) => Math.sin(time / 1000 / period * 2 * Math.PI) * size;

activity.push({ who: "2000", start: startedAt - 420000, end: startedAt - 400000 });
activity.push({ who: "Port 1", start: startedAt - 300000, end: startedAt - 291000 });
activity.push({ who: "2345", start: startedAt - 200000, end: startedAt - 188000 });
dtmfLog.push({ at: startedAt - 580000, src: "link", digits: "*3 2000", ok: true, result: "connect 2000" });
dtmfLog.push({ at: startedAt - 90000, src: "radio", digits: "*A1xxxxxx", ok: false, result: "needs login" });
dtmfLog.push({ at: startedAt - 40000, src: "radio", digits: "*70", ok: true, result: "status" });

function logDtmf(src, digits) {
  const known = status.dash.dtmf % 2 === 0;
  dtmfLog.push({ at: Date.now(), src, digits, ok: known, result: known ? "status" : "unknown command" });
  if (dtmfLog.length > 16) dtmfLog.shift();
  status.dash.dtmf++;
}

function healthSample(time) {
  return {
    mv: Math.round(12000 + wobble(time, 900, 150)),
    rssi: Math.round(-58 + wobble(time, 600, 5)),
    heap: Math.round(139 + wobble(time, 1200, 6)),
    psram: Math.round(3125 + wobble(time, 1500, 40)),
    cpu: Math.round(18 + wobble(time, 300, 8) + (time / 7000 % 5)),
  };
}

for (let i = 120; i > 0; i--) {
  const at = startedAt - i * HEALTH_EVERY_MS;
  health.push({ ...healthSample(at), at });
}
status.dash.hl = 1;

/** Open and close activity entries and move the per-port, per-link figures. Once a second. */
function tickDashboard() {
  const now = Date.now();
  const phase = Math.floor(now / 1000) % 8;
  const portKeyed = phase <= 5;

  setKeyed("Port 1", portKeyed, now);
  setKeyed("2000", phase === 2 || phase === 3, now);

  // Port 1 receives (RX time-out counts down from 3 minutes); port 2 sends it on (TX limit 2 minutes).
  status.ports[0].tot_left = portKeyed ? 180 - phase : -1;
  status.ports[0].tx_left = portKeyed ? -1 : 120 - (phase - 5) * 5;
  status.ports[1].tot_left = -1;
  status.ports[1].tx_left = portKeyed ? 120 - phase * 5 : -1;

  // setup wizard sample state: raw COS lines, carrier, PTT test keying
  const testing = now < pttTest.until;
  for (const index of [0, 1]) {
    const keyed = testing && pttTest.port === index;
    status.ports[index].ptt = keyed;
    status.ports[index].ptt_sense = keyed;
    status.ports[index].cos_raw = index === 0 ? phase <= 1 : phase === 2;
    status.ports[index].cos = status.ports[index].cos_raw;
    status.ports[index].rx = (index === 0 ? phase <= 1 : phase === 2) && !keyed;
  }

  status.sys.cpu = [Math.round(18 + wobble(now, 7, 9)), Math.round(6 + wobble(now, 11, 3))];
  status.sys.heap_int = Math.round((139 + wobble(now, 1200, 6)) * 1024);

  const seconds = (now - startedAt) / 1000;
  status.links.filter(link => link.kind !== "port").forEach((link, index) => {
    link.jit = Math.max(1, Math.round(8 + index * 10 + wobble(now, 20 + index * 7, 5)));
    link.rtt = Math.round(42 + index * 10 + wobble(now, 15, 8));
    link.played = Math.round(seconds * 50);
    if (index === 1 && phase === 4) link.lost += 1;   // the phone link drops a frame now and then
  });

  if (now - (health.at(-1)?.at || 0) >= HEALTH_EVERY_MS) {
    health.push({ ...healthSample(now), at: now });
    if (health.length > 120) health.shift();
    status.dash.hl++;
  }
}

function setKeyed(who, keyed, now) {
  const open = activity.findLast(entry => entry.who === who && !entry.end);
  if (keyed && !open) {
    activity.push({ who, start: now, end: 0 });
    if (activity.length > 24) activity.shift();
    status.dash.act++;
  } else if (!keyed && open) {
    open.end = now;
    status.dash.act++;
  }
}

function dashJson(kind) {
  const now = Date.now();
  const seconds = ms => Math.round(ms / 100) / 10;

  if (kind === "act") {
    return { seq: status.dash.act, items: [...activity].reverse().map(entry =>
      [entry.who, Math.round((now - entry.start) / 1000), seconds((entry.end || now) - entry.start), entry.end ? 0 : 1]) };
  }
  if (kind === "dtmf") {
    return { seq: status.dash.dtmf, items: [...dtmfLog].reverse().map(entry =>
      [Math.round((now - entry.at) / 1000), entry.src, entry.digits, entry.ok, entry.result]) };
  }
  if (kind === "health") {
    return {
      seq: status.dash.hl, every_s: 30,
      age_s: Math.round((now - (health.at(-1)?.at || startedAt)) / 1000),
      v: health.map(sample => sample.mv), rssi: health.map(sample => sample.rssi),
      heap: health.map(sample => sample.heap), psram: health.map(sample => sample.psram), cpu: health.map(sample => sample.cpu),
    };
  }
  return { error: "unknown kind" };
}

setInterval(tickDashboard, 1000);
tickDashboard();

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
    // ptt_sense, ptt_fault, forced_drop, cos_locked; bit 20 mic_ptt,
    // bits 21/22 raw COS lines.
    // Port 1 hears someone, port 2 (the link radio) transmits it.
    let f = (ptt ? 1 << 5 : 0) | (ptt ? 0 : 1 << 3 | 1) | (ptt ? 0 : 1 << 15);
    f |= (phase <= 1 ? 1 << 21 : 0) | (phase === 2 ? 1 << 22 : 0);
    if (Date.now() < pttTest.until) {  // setup PTT test: only the tested port keys
      f &= ~((1 << 5) | (1 << 6) | (1 << 15) | (1 << 16));
      const base = pttTest.port === 0 ? 0 : 10;
      f |= (1 << (base + 5)) | (1 << (base + 6));
    }
    return f;
  };

  const sendMeters = () => {
    const time = Date.now() / 1000;
    const level = ptt => (ptt ? -18 : -42) + Math.sin(time * 1.7) * 4;
    socket.send(JSON.stringify({
      t: "m",
      m: [
        Number(level(false).toFixed(1)),
        Number((Date.now() < pttTest.until && pttTest.port === 0 ? -19 : level(flags() & 32)).toFixed(1)),
        -70,
        -24,
        -80,
        Number((Date.now() < pttTest.until && pttTest.port === 1 ? -19 : level(!(flags() & 32))).toFixed(1)),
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

  // Listen: "L1" is a soft 440 Hz tone, "L2" / "L3" mimic a port's raw receive audio
  // (a CTCSS tone, 60 Hz hum and voice-like partials). 8 kHz mu-law, 100 ms per message.
  let listenTimer = null, listenSource = 1, phase = 0;
  const muLaw = sample => {
    let value = Math.max(-32635, Math.min(32635, Math.round(sample)));
    const sign = value < 0 ? 0x80 : 0;
    value = Math.abs(value) + 0x84;
    let exponent = 7;
    for (let mask = 0x4000; !(value & mask) && exponent > 0; mask >>= 1) exponent--;
    return ~(sign | (exponent << 4) | ((value >> (exponent + 3)) & 0x0f)) & 0xff;
  };
  const tone = (hz, amplitude) => amplitude * Math.sin(2 * Math.PI * hz * phase / 8000);
  const listenSample = () => {
    if (listenSource === 1) return tone(440, 0.12);
    const ctcss = listenSource === 2 ? 100 : 141.3;                     // -20 dBFS
    const syllable = 0.5 + 0.5 * Math.sin(2 * Math.PI * 3 * phase / 8000);
    const voice = [400, 760, 1250, 1830, 2400].reduce((sum, hz, i) => sum + tone(hz + i * 3, 0.03 / (i + 1)), 0);
    return tone(ctcss, 0.1) + tone(60, 0.0056) + voice * syllable;      // hum at -45 dBFS
  };
  socket.on("message", (data, isBinary) => {
    if (isBinary) return;
    const text = data.toString();
    const wanted = /^L([123])$/.exec(text);
    if (wanted) {
      listenSource = Number(wanted[1]);
      if (listenTimer) return;
      listenTimer = setInterval(() => {
        const bytes = Buffer.alloc(800);
        for (let i = 0; i < bytes.length; i++, phase++) bytes[i] = muLaw(32767 * listenSample());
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
