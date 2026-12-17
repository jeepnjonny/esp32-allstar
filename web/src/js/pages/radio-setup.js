import { api } from "../core/api.js";
import { h } from "../core/dom.js";
import { renderApp } from "../core/commands.js";
import { dbToPercent } from "../core/format.js";
import { state } from "../core/state.js";
import { indicator } from "../ui/indicator.js";
import { showToast } from "../ui/toast.js";
import { fieldRow, readInputs, showServerError, validateCard } from "./settings/fields.js";
import { clearDirty, confirmLeave, markDirty } from "./settings/dirty.js";

/**
 * Radio setup wizard: a guided pass over one radio port. It runs the node in
 * setup mode (firmware pauses links, repeating and commands), shows live RX
 * and TX levels and raw COS state from the existing status socket, edits the
 * few existing port settings involved, and runs the 10 s PTT test tone.
 * Nothing extra is stored on the node: only the existing settings change.
 */

const STEPS = ["Port", "Jumpers", "Receive", "Transmit", "Finish"];
const CLIP_DB = -3;
const HOLD_MS = 2000;
const FALL_DB_PER_S = 10;
const SIGNAL_DB = -45;      // a level above this counts as a receive signal seen
const KEEPALIVE_MS = 10000;
const SETUP_TIMEOUT_MIN = 3;  // firmware setup_mode.c: SETUP_TIMEOUT_MS
const PAUSED = "Radio test mode is on: links are dropped, repeating is paused, DTMF commands are ignored, and scheduled runs are skipped.";

/**
 * This page's own id. The node lets only the session and page that started
 * setup mode keep it alive or end it, so a second tab or another browser
 * cannot take it over.
 */
const PAGE_ID = Array.from(crypto.getRandomValues(new Uint8Array(12)), b => b.toString(16).padStart(2, "0")).join("");
const setupApi = body => api("/api/radio_setup", { id: PAGE_ID, ...body });

/** The schema keys for the same setting on each port. */
const PORT_KEYS = [
  {
    label: "p1_label", role: "p1_role", cos_src: "cos_src", cos_active_high: "cos_active_high",
    ctcss_and_cos: "ctcss_and_cos", ctcss_rx_hz: "ctcss_rx_hz", vox_db: "vox_db", vox_hang_ms: "vox_hang_ms",
    rx_deemph: "rx_deemph", tx_preemph: "tx_preemph",
    rx_gain_db: "rx_gain_db", tx_gain_db: "tx_gain_db", ctcss_tx_hz: "ctcss_tx_hz",
  },
  {
    label: "p2_label", role: "p2_role", cos_src: "p2_cos_src", cos_active_high: "p2_cos_active_high",
    ctcss_and_cos: "p2_ctcss_and_cos", ctcss_rx_hz: "p2_ctcss_rx_hz", vox_db: "p2_vox_db", vox_hang_ms: "p2_vox_hang_ms",
    rx_deemph: "p2_rx_deemph", tx_preemph: "p2_tx_preemph",
    rx_gain_db: "p2_rx_gain_db", tx_gain_db: "p2_tx_gain_db", ctcss_tx_hz: "p2_ctcss_tx_hz",
  },
];

const wiz = {
  active: false, step: 0, port: 0, finished: false,
  rxPeak: -100, txPeak: -100, rawIdle: undefined, startedAt: 0,
  seen: {},
  live: null, keepalive: 0, testUntil: 0, testTimer: 0, pagehideBound: false,
};

const keys = () => PORT_KEYS[wiz.port];
const cfg = key => (state.config ? state.config[key] : undefined);
const portName = () => cfg(keys().label) || `Port ${wiz.port + 1}`;

/* ---------- setup mode session ---------- */

function resetRun() {
  wiz.step = 0;
  wiz.rxPeak = -100;
  wiz.txPeak = -100;
  wiz.rawIdle = undefined;
  wiz.seen = { rx: false, carrier: false, rawChanged: false, txKeyed: false, pttFault: false };
  stopTone();
}

function endLocal() {
  wiz.active = false;
  wiz.live = null;
  stopKeepalive();
  stopTone();
  wiz.testTimer && clearInterval(wiz.testTimer);
  wiz.testTimer = 0;
}

async function startSetup() {
  try {
    const reply = await setupApi({ on: true });
    if (!reply.on) throw new Error("radio test mode did not start");
  } catch (error) {
    showToast(error.message, true);
    return;
  }
  wiz.active = true;
  wiz.finished = false;
  wiz.startedAt = Date.now();
  wiz.port = !cfg("p1_role") && cfg("p2_role") ? 1 : 0;
  resetRun();
  startKeepalive();
  if (state.status?.sys) state.status.sys.setup_mode = true;
  updateSetupLock();
  renderApp();
}

async function exitSetup(message) {
  endLocal();
  let ok = false;
  try {
    const reply = await setupApi({ on: false });
    ok = !!reply.ok && !reply.on;
  } catch (error) {
    showToast(error.message, true);
  }
  if (ok) {
    if (state.status?.sys) state.status.sys.setup_mode = false;
    if (message) showToast("Radio test mode is off");
  }
  clearDirty();
  updateSetupLock();
  return ok;
}

async function finishSetup() {
  if (!await exitSetup(false)) {
    renderApp();  // setup mode may still be on: show the resume card
    return;
  }
  wiz.finished = true;
  showToast("Setup finished. Radio test mode is off.");
  renderApp();
}

let pageOpen = false;

/** Called by the router when the user opens another page. */
export function leaveRadioSetup() {
  pageOpen = false;
  if (!wiz.active) return;  // setup mode run by another window is not ours to end
  endLocal();
  setupApi({ on: false }).catch(() => {});
  if (state.status?.sys) state.status.sys.setup_mode = false;
  clearDirty();
  updateSetupLock();
}

/**
 * Banner on every page while another window or session runs the wizard:
 * this session is read-only until it ends. Called on each full status.
 */
export function updateSetupLock() {
  let note = document.getElementById("setup-lock");
  const show = !!state.session?.authed && !!state.status?.sys?.setup_mode && !wiz.active;
  if (!show) {
    note?.remove();
    return;
  }
  if (!note) {
    note = h("div", { id: "setup-lock", class: "banner", role: "status" });
    document.getElementById("app")?.before(note);
  }
  const text = `Radio setup is running in another window or browser. Links, repeating and commands are paused, and this session is read-only until it ends. If that window was closed, the node returns to normal within ${SETUP_TIMEOUT_MIN} minutes.`;
  if (note.textContent !== text) note.textContent = text;
}

function startKeepalive() {
  stopKeepalive();
  wiz.keepalive = setInterval(keepalive, KEEPALIVE_MS);

  if (!wiz.pagehideBound) {
    wiz.pagehideBound = true;
    window.addEventListener("pagehide", onPageHide);
    // A locked phone pauses the timer: check in as soon as the page is back.
    document.addEventListener("visibilitychange", () => {
      if (document.visibilityState === "visible" && wiz.active) keepalive();
    });
  }
}

async function keepalive() {
  if (!wiz.active) return;
  try {
    const reply = await setupApi({ alive: true });
    if (!reply.on && wiz.active) {
      endLocal();
      clearDirty();
      showToast("Radio test mode ended on the node", true);
      renderApp();
    }
  } catch {
    // Offline banner shows; the node leaves setup mode by itself after 3 minutes.
  }
}

function stopKeepalive() {
  if (wiz.keepalive) clearInterval(wiz.keepalive);
  wiz.keepalive = 0;
}

function onPageHide() {
  if (!wiz.active) return;
  wiz.active = false;
  wiz.live = null;
  stopKeepalive();
  stopTestTimer();
  const body = JSON.stringify({ id: PAGE_ID, on: false });
  if (navigator.sendBeacon) navigator.sendBeacon("/api/radio_setup", body);
  else fetch("/api/radio_setup", {
    method: "POST", headers: { "Content-Type": "application/json" }, body, keepalive: true,
  }).catch(() => {});
}

/* ---------- settings helpers ---------- */

function resetResultsFor(changed) {
  const k = keys();
  const has = list => list.some(key => changed.includes(key));
  if (has([k.cos_src, k.cos_active_high, k.ctcss_and_cos, k.ctcss_rx_hz, k.rx_deemph, k.vox_db, k.vox_hang_ms])) {
    wiz.seen.carrier = false;
    wiz.seen.rawChanged = false;
    wiz.rawIdle = undefined;
  }
  if (has([k.rx_gain_db, k.rx_deemph])) {
    wiz.seen.rx = false;
    wiz.rxPeak = -100;
  }
  if (has([k.tx_gain_db, k.tx_preemph, k.ctcss_tx_hz])) {
    wiz.seen.txKeyed = false;
    wiz.txPeak = -100;
  }
}

async function applyPatch(patch, message, box) {
  try {
    await api("/api/config", patch);
    state.config = await api("/api/config");
    resetResultsFor(Object.keys(patch));
    clearDirty();
    if (message) showToast(message);
    return true;
  } catch (error) {
    if (box) showServerError(box, error.message);
    else showToast(error.message, true);
    return false;
  }
}

function settingRow(key) {
  const field = state.schema?.find(item => item.key === key);
  return field ? fieldRow(field, state.config[key]) : "";
}

/** The edited controls in the open step that differ from the node, or null if one is invalid. */
function pendingPatch() {
  const box = document.getElementById("setup-step");
  if (!box) return {};
  if (!validateCard(box)) return null;
  const patch = {};
  for (const [key, value] of Object.entries(readInputs(box))) {
    const old = state.config[key];
    const changed = typeof value === "boolean" ? !!old !== value : String(old) !== String(value);
    if (changed) patch[key] = value;
  }
  return patch;
}

/**
 * Save the open step's edits plus extra (a button's own change) in one go:
 * "saved", "same" or "" on error. Every way out of a step uses this, so
 * typed values are never dropped.
 */
async function saveWith(extra = {}) {
  const pending = pendingPatch();
  if (!pending) return "";
  const patch = { ...pending, ...extra };
  if (!Object.keys(patch).length) return "same";
  const box = document.getElementById("setup-step");
  return await applyPatch(patch, "Saved", box) ? "saved" : "";
}

const saveCurrent = () => saveWith();

/* ---------- live meters and indicators ---------- */

function liveMeter(label) {
  const bar = h("i");
  const tick = h("b", { class: "peak" });
  const value = h("span");
  const clips = h("span", { class: "err lv-clip" });
  const el = h("div", { class: "lv" },
    h("span", { class: "muted" }, label),
    h("div", { class: "meter" }, bar, tick),
    h("span", { class: "lv-val" }, value, clips));
  return { el, bar, tick, value, clips, peak: -100, heldAt: 0, seenAt: 0, clipping: false, clipCount: 0 };
}

function updateMeter(row, level) {
  const now = Date.now();
  const elapsed = row.seenAt ? (now - row.seenAt) / 1000 : 0;
  row.seenAt = now;

  if (level >= row.peak) {
    row.peak = level;
    row.heldAt = now;
  } else if (now - row.heldAt > HOLD_MS) {
    row.peak = Math.max(level, row.peak - FALL_DB_PER_S * elapsed);
  }

  const clipping = level >= CLIP_DB;
  if (clipping && !row.clipping) row.clipCount++;
  row.clipping = clipping;

  row.bar.style.width = dbToPercent(level) + "%";
  row.bar.parentElement.classList.toggle("clip", clipping);
  row.tick.style.left = dbToPercent(row.peak) + "%";
  row.value.textContent = level <= -60 ? "< -60 dBFS" : Math.round(level) + " dBFS";
  row.clips.textContent = row.clipCount ? ` clip ${row.clipCount}` : "";
}

function setInd(element, on, variant) {
  if (!element) return;
  const cls = "ind " + (on ? variant : "");
  if (element.className !== cls) element.className = cls;
}

function carrierText(ps) {
  const src = cfg(keys().cos_src);
  if (src === 0) return ["Carrier detect is set to None. Pick COS pin, CTCSS or VOX on the Jumpers step.", "muted"];
  if (ps.rx) return ["Carrier detected.", "okt"];
  if (src === 1 && wiz.seen.rawChanged) {
    return ["The COS line changed but the node did not see a carrier. Flip COS active high or check the CTCSS tone.", "warnt"];
  }
  return ["Key the radio with no microphone audio and watch for the carrier.", "muted"];
}

/**
 * Live update from the status WebSocket. Changes only meters, pills and the
 * carrier note, so an input the user is typing in is never rebuilt.
 */
export function renderSetupLive() {
  if (!wiz.active || state.page !== "radio") return;
  const status = state.status;
  if (!status) return;
  // Setup mode ended on the node (timeout, other tab, or restart). Ignore a
  // status message that was already in flight just after Start.
  if (status.sys && status.sys.setup_mode === false && Date.now() - wiz.startedAt > 3000) {
    endLocal();
    showToast("Radio test mode ended on the node", true);
    renderApp();
    return;
  }

  const ps = status.ports?.[wiz.port] || {};
  if (wiz.rawIdle === undefined && wiz.live?.rx) wiz.rawIdle = !!ps.cos_raw;
  if (!wiz.live) return;
  const meters = status.meters || {};
  const live = wiz.live;

  if (ps.rx) wiz.seen.carrier = true;
  // A change from the idle COS line level means a carrier was presented,
  // whichever polarity the radio uses.
  if (live.rx && wiz.rawIdle !== undefined && !!ps.cos_raw !== wiz.rawIdle) wiz.seen.rawChanged = true;
  if (ps.ptt) wiz.seen.txKeyed = true;
  if (ps.ptt_fault) wiz.seen.pttFault = true;

  if (live.rx) {
    const level = meters[wiz.port ? "rx2" : "rx"] ?? -100;
    updateMeter(live.rx, level);
    // Count only audio heard with a carrier, so squelch noise is not taken
    // for speech (with carrier detect None, count everything).
    if (ps.rx || cfg(keys().cos_src) === 0) {
      if (level > wiz.rxPeak) wiz.rxPeak = level;
      if (level > SIGNAL_DB) wiz.seen.rx = true;
    }
  }
  if (live.tx) {
    const level = meters[wiz.port ? "tx2" : "tx"] ?? -100;
    updateMeter(live.tx, level);
    if (level > wiz.txPeak) wiz.txPeak = level;
  }

  if (live.inds) {
    const ind = live.inds;
    setInd(ind.rawCos, !!ps.cos_raw, "on");
    setInd(ind.rx, !!ps.rx, "on");
    if (ind.ctcss) setInd(ind.ctcss, !!ps.ctcss, "on");
    if (ind.vox) setInd(ind.vox, !!ps.vox, "on");
    if (ind.ptt) setInd(ind.ptt, !!ps.ptt, "tx");
    if (ind.fault) setInd(ind.fault, !!ps.ptt_fault, "bad");
  }

  if (live.carrierNote) {
    const [text, cls] = carrierText(ps);
    if (live.carrierNote.textContent !== text) {
      live.carrierNote.textContent = text;
      live.carrierNote.className = cls;
    }
  }
}

/* ---------- PTT test tone ---------- */

function stopTestTimer() {
  if (wiz.testTimer) clearInterval(wiz.testTimer);
  wiz.testTimer = 0;
}

function stopTone() {
  if (wiz.testUntil > Date.now()) {
    api("/api/ptt_test", { port: wiz.port + 1, seconds: 0 }).catch(() => {});
  }
  wiz.testUntil = 0;
  stopTestTimer();
}

function updateTestUi() {
  const live = wiz.live;
  if (!live?.testBtn) return;
  const left = Math.max(0, Math.ceil((wiz.testUntil - Date.now()) / 1000));
  const on = left > 0;
  live.testBtn.disabled = on;
  live.testBtn.textContent = on ? `Sending tone… ${left} s` : "Play test tone (10 s)";
  live.stopBtn.hidden = !on;
}

function startTestCountdown(seconds) {
  wiz.testUntil = Date.now() + seconds * 1000;
  stopTestTimer();
  updateTestUi();
  wiz.testTimer = setInterval(() => {
    if (Date.now() >= wiz.testUntil) stopTestTimer();
    updateTestUi();
  }, 200);
}

/* ---------- step views ---------- */

function hardwareRow(name, hint, control) {
  return h("div", { class: "field" },
    h("div", { class: "lbl" }, h("b", {}, name), h("span", { class: "hint" }, hint)),
    control || h("span", { class: "muted" }, "Set by hand"));
}

function stepPort() {
  const k = keys();
  const portButtons = [0, 1].map(index => {
    const label = state.config[PORT_KEYS[index].label] || `Port ${index + 1}`;
    return h("button", {
      class: "b sec" + (wiz.port === index ? " on" : ""),
      "aria-pressed": String(wiz.port === index),
      onclick: () => {
        if (wiz.port === index) return;
        stopTone();
        wiz.port = index;
        resetRun();
        paint();
      },
    }, `Port ${index + 1}: ${label}`);
  });

  const roles = wiz.port === 0
    ? [[1, "Repeater or hotspot"]]
    : [[1, "Link radio (simplex RF link)"], [2, "Hotspot or repeater"]];
  const roleButtons = roles.map(([value, label]) => h("button", {
    class: "b sec" + (cfg(k.role) === value ? " on" : ""),
    "aria-pressed": String(cfg(k.role) === value),
    onclick: async () => {
      if (cfg(k.role) === value) return;
      if (await saveWith({ [k.role]: value })) paint();
    },
  }, label));

  return [h("div", { class: "card" },
    h("h2", { tabindex: "-1" }, "1. Port and radio"),
    h("p", { class: "muted" }, "Pick the radio port you are setting up. The wizard enables the port so the transmit test can key its radio."),
    h("div", { class: "field" },
      h("div", { class: "lbl" }, h("b", {}, "Radio port")),
      h("div", { class: "row" }, ...portButtons)),
    h("div", { class: "field" },
      h("div", { class: "lbl" },
        h("b", {}, "What is connected"),
        h("span", { class: "hint" }, "Port 1 is usually a repeater or hotspot. Port 2 is usually a simplex link radio.")),
      h("div", { class: "row" }, ...roleButtons)),
    !cfg(k.role)
      ? h("p", { class: "warnt" }, "This port is off. Choose what is connected to enable it.")
      : h("p", { class: "muted" }, "You can change the duplex mode and other port settings later in Settings."))];
}

function stepJumpers() {
  const k = keys();
  const pinJumper = wiz.port === 0 ? "J5" : "J7";
  const gainJumper = wiz.port === 0 ? "J4" : "J6";
  const pullJumper = wiz.port === 0 ? "JP1" : "JP2";
  const padSwitch = wiz.port === 0 ? "SW3" : "SW4";
  const deemph = !!cfg(k.rx_deemph);

  const pinButton = flat => h("button", {
    class: "b sec" + (deemph === flat ? " on" : ""),
    "aria-pressed": String(deemph === flat),
    onclick: async () => {
      if (deemph === flat) return;
      if (await saveWith({ [k.rx_deemph]: flat })) paint();
    },
  }, flat ? "Pin 4 (flat, 9600)" : "Pin 5 (de-emphasized, 1200)");

  const cosRow = settingRow(k.cos_src);
  const activeWrap = h("div", {}, settingRow(k.cos_active_high));
  const ctcssAndWrap = h("div", {}, settingRow(k.ctcss_and_cos));
  const ctcssWrap = h("div", {}, settingRow(k.ctcss_rx_hz));
  const voxWrap = h("div", {}, settingRow(k.vox_db), settingRow(k.vox_hang_ms));

  const sync = () => {
    const select = cosRow.querySelector ? cosRow.querySelector("select") : null;
    const src = select ? Number(select.value) : Number(cfg(k.cos_src));
    const andInput = ctcssAndWrap.querySelector ? ctcssAndWrap.querySelector("input") : null;
    const needCtcss = src === 3 || (src === 1 && !!(andInput ? andInput.checked : cfg(k.ctcss_and_cos)));
    activeWrap.hidden = src !== 1;
    ctcssAndWrap.hidden = src !== 1;
    ctcssWrap.hidden = !needCtcss;
    voxWrap.hidden = src !== 2;
  };
  cosRow.querySelector?.("select")?.addEventListener("change", sync);
  ctcssAndWrap.querySelector?.("input")?.addEventListener("change", sync);
  sync();

  return [h("div", { class: "card" },
    h("h2", { tabindex: "-1" }, "2. Jumpers and switches"),
    h("p", { class: "muted" }, "The node cannot read these jumpers or switches. Set them by hand, then pick the matching choices below."),
    hardwareRow(`RX audio jumper (${pinJumper})`,
      "Jumper 1-2 selects mini-DIN pin 4 (flat audio, usually 9600). Jumper 2-3 selects pin 5 (de-emphasized, usually 1200). Firmware CTCSS decode needs pin 4.",
      h("div", { class: "row" }, pinButton(true), pinButton(false))),
    hardwareRow(`RX gain jumper (${gainJumper})`,
      "Positions x1, x4 and x10 set the receive amplifier gain. Start at x1. Use x4 or x10 if the receive level is too low, or x1 if it clips."),
    hardwareRow(`TX audio pad switch (${padSwitch})`,
      "Full level or 30 dB pad. Use the pad if the radio over-deviates or distorts even with TX gain low; use full level if the tone is too weak."),
    hardwareRow(`COS pull-up solder jumper (${pullJumper})`,
      "Leave open for a radio whose squelch output (mini-DIN pin 6) drives high and low. Close it with solder if the output is open-collector (it only pulls low); otherwise the COS line never changes."),
    h("h3", {}, "Carrier detect"),
    h("p", { class: "muted" }, "COS pin is the usual choice when the radio has a squelch output. VOX works from the receive audio when it has none."),
    cosRow, activeWrap, ctcssAndWrap, ctcssWrap, voxWrap,
    h("div", { class: "row", style: "margin-top:10px" },
      h("button", {
        class: "b", onclick: async () => {
          if (await saveCurrent() === "saved") paint();
        },
      }, "Save settings")))];
}

function stepReceive() {
  const k = keys();
  const src = cfg(k.cos_src);
  const row = liveMeter("RX level");
  const indRaw = indicator("COS pin");
  const indRx = indicator("RX carrier");
  const indCtcss = src === 3 || (src === 1 && cfg(k.ctcss_and_cos)) ? indicator("CTCSS") : null;
  const indVox = src === 2 ? indicator("VOX") : null;
  const note = h("p", { class: "muted", role: "status" }, "");
  const polarity = src === 1
    ? h("button", {
      class: "b sec",
      onclick: async () => {
        if (await saveWith({ [k.cos_active_high]: !cfg(k.cos_active_high) })) paint();
      },
    }, `COS active ${cfg(k.cos_active_high) ? "high" : "low"}: flip`)
    : "";
  wiz.rawIdle = undefined;  // the next status gives the idle COS line level
  wiz.live = { rx: row, inds: { rawCos: indRaw, rx: indRx, ctcss: indCtcss, vox: indVox }, carrierNote: note };

  return [h("div", { class: "card" },
    h("h2", { tabindex: "-1" }, "3. Receive level"),
    h("p", { class: "muted" }, "Talk into the radio at a normal level and watch the bar. Aim for speech peaks near -12 dBFS. Above -3 dBFS the bar turns red: lower RX gain or move the gain jumper."),
    row.el,
    settingRow(k.rx_gain_db),
    h("div", { class: "row", style: "margin-top:8px" },
      h("button", {
        class: "b", onclick: async () => {
          if (await saveCurrent() === "saved") paint();
        },
      }, "Save RX gain")),
    h("p", { class: "muted" }, "If the peak stays below about -35 dBFS with RX gain at +20 dB, move the RX gain jumper to x4 or x10. If it clips with gain low, move it back to x1."),
    h("h3", {}, "Carrier detect test"),
    h("p", { class: "muted" }, `Key the radio with no microphone audio and watch the pills. COS pin shows whether the radio's squelch line is high; many radios pull it low on a signal. RX carrier shows what the node detects with the current settings. If COS pin never changes, the radio's output may be open-collector: close solder jumper ${wiz.port === 0 ? "JP1" : "JP2"}.`),
    h("div", { class: "row" }, indRaw, indRx, indCtcss, indVox),
    polarity ? h("div", { class: "row", style: "margin-top:8px" }, polarity) : "",
    note)];
}

function stepTransmit() {
  const k = keys();
  const row = liveMeter("TX level");
  const indPtt = indicator("PTT");
  const indFault = indicator("PTT FAULT");
  const testBtn = h("button", { class: "b" }, "Play test tone (10 s)");
  const stopBtn = h("button", { class: "b sec", hidden: true }, "Stop tone");

  testBtn.onclick = async () => {
    testBtn.disabled = true;
    try {
      await api("/api/ptt_test", { port: wiz.port + 1, seconds: 10 });
      wiz.seen.pttFault = false;
      wiz.seen.txKeyed = false;
      wiz.txPeak = -100;
      row.peak = -100;
      row.clipCount = 0;
      startTestCountdown(10);
    } catch (error) {
      showToast(error.message, true);
      updateTestUi();
    }
  };
  stopBtn.onclick = async () => {
    try {
      await api("/api/ptt_test", { port: wiz.port + 1, seconds: 0 });
    } catch (error) {
      showToast(error.message, true);
    }
    wiz.testUntil = 0;
    stopTestTimer();
    updateTestUi();
  };

  const gainRow = settingRow(k.tx_gain_db);
  const gainInput = gainRow.querySelector?.(`[data-key="${k.tx_gain_db}"]`);
  const field = state.schema?.find(item => item.key === k.tx_gain_db) || { min: -40, max: 6 };
  let gainTimer = 0;
  const nudgeGain = step => {
    if (!gainInput) return;
    const now = Number(gainInput.value) || 0;
    gainInput.value = String(Math.max(field.min, Math.min(field.max, Math.round(now) + step)));
    clearTimeout(gainTimer);
    // short pause so a run of presses is one save (each save writes flash)
    gainTimer = setTimeout(() => saveWith(), 350);
  };

  wiz.live = { tx: row, inds: { ptt: indPtt, fault: indFault }, testBtn, stopBtn };
  updateTestUi();

  return [h("div", { class: "card" },
    h("h2", { tabindex: "-1" }, "4. Transmit level"),
    h("p", { class: "muted" }, "Press Play test tone and watch the TX bar and your radio. The node keys the radio with a 1 kHz tone for up to 10 seconds. Set the radio's deviation as your channel and licence need using TX gain."),
    h("div", { class: "row tone-row" }, testBtn, stopBtn),
    row.el,
    h("div", { class: "row" }, indPtt, indFault),
    gainRow,
    h("div", { class: "tx-step", role: "group", "aria-label": "Change TX gain now" },
      ...[-3, -1, 1, 3].map(step => h("button", { class: "b sec", onclick: () => nudgeGain(step) },
        `${step > 0 ? "+" : "\u2212"}${Math.abs(step)} dB`)),
      h("span", { class: "muted" }, "Applies at once, also while the tone plays.")),
    h("p", { class: "muted" }, "With the default -6 dB TX gain the tone reads about -19 dBFS. Each 6 dB doubles or halves the level. The bar turns red at -3 dBFS (clipping)."),
    h("p", { class: "muted" }, "If the radio over-deviates or distorts with TX gain at -40 dB, move the TX pad switch to the 30 dB pad. If PTT FAULT shows, the node could not see its PTT output: check the radio cable and power."),
    settingRow(k.tx_preemph),
    h("p", { class: "muted" }, cfg(k.rx_deemph)
      ? "You chose flat RX audio (pin 4), so the radio is probably in 9600 mode: its data input is flat too, so turn on Pre-emphasize TX audio."
      : "With the radio in 1200 mode its data input already has pre-emphasis: leave Pre-emphasize TX audio off."),
    settingRow(k.ctcss_tx_hz),
    h("div", { class: "row", style: "margin-top:8px" },
      h("button", {
        class: "b", onclick: async () => {
          if (await saveCurrent() === "saved") paint();
        },
      }, "Save TX settings")))];
}

function stepFinish(go) {
  const k = keys();
  const role = cfg(k.role);
  const src = cfg(k.cos_src);
  const rows = [];

  rows.push({
    step: 0,
    name: "Port",
    hint: role ? `Port ${wiz.port + 1} (${portName()}) is on.` : "The port is off. Choose what is connected on the Port step.",
    text: role ? "OK" : "Check",
    cls: role ? "okt" : "warnt",
  });

  let rxText, rxCls;
  if (!wiz.seen.rx) {
    rxText = "No receive signal with a carrier seen yet.";
    rxCls = "warnt";
  } else if (wiz.rxPeak >= CLIP_DB) {
    rxText = `Peaks reached ${Math.round(wiz.rxPeak)} dBFS: clipping. Lower RX gain or change the gain jumper.`;
    rxCls = "err";
  } else if (wiz.rxPeak < -35) {
    rxText = `Signal is low (${Math.round(wiz.rxPeak)} dBFS peak). Check RX gain and the gain jumper.`;
    rxCls = "warnt";
  } else {
    rxText = `Speech peaks reached ${Math.round(wiz.rxPeak)} dBFS. Good.`;
    rxCls = "okt";
  }
  rows.push({ step: 2, name: "Receive level", hint: rxText, text: rxCls === "okt" ? "OK" : "Check", cls: rxCls });

  let carrierTextOut, carrierCls;
  if (src === 0) {
    carrierTextOut = "Carrier detect is None. Set COS pin, CTCSS or VOX if the node should see a carrier.";
    carrierCls = "warnt";
  } else if (wiz.seen.carrier) {
    carrierTextOut = "Carrier detected on the selected source.";
    carrierCls = "okt";
  } else if (src === 1 && wiz.seen.rawChanged) {
    carrierTextOut = "The COS line changed but the node did not see a carrier. Flip COS active high or check the CTCSS tone.";
    carrierCls = "err";
  } else {
    carrierTextOut = "No carrier seen yet. Key the radio during the receive check.";
    carrierCls = "warnt";
  }
  rows.push({ step: 2, name: "Carrier detect", hint: carrierTextOut, text: carrierCls === "okt" ? "OK" : "Check", cls: carrierCls });

  let txText, txCls;
  if (wiz.seen.pttFault) {
    txText = "PTT readback fault during the test. Check the radio and PTT wiring.";
    txCls = "err";
  } else if (wiz.seen.txKeyed) {
    if (wiz.txPeak >= CLIP_DB) {
      txText = `The node keyed the radio, but the TX level clips (${Math.round(wiz.txPeak)} dBFS). Lower TX gain or use the pad.`;
      txCls = "warnt";
    } else {
      txText = `The node keyed the radio and the tone played (TX meter ${Math.round(wiz.txPeak)} dBFS).`;
      txCls = "okt";
    }
  } else {
    txText = "The 10 s test tone has not run yet.";
    txCls = "warnt";
  }
  rows.push({ step: 3, name: "Transmit test", hint: txText, text: txCls === "okt" ? "OK" : "Check", cls: txCls });

  return [h("div", { class: "card" },
    h("h2", { tabindex: "-1" }, "5. Check and finish"),
    h("p", { class: "muted" }, "These results use the runs you just made. Recheck an item to go back to its step."),
    ...rows.map(row => h("div", { class: "field" },
      h("div", { class: "lbl" }, h("b", {}, row.name), h("span", { class: "hint" }, row.hint)),
      h("div", { class: "row chk" },
        h("span", { class: row.cls }, row.text),
        h("button", { class: "b sec", onclick: () => go(row.step) }, "Recheck")))),
    h("p", { class: "muted" }, "The node cannot check that your radio transmits on frequency or that other stations hear you. Listen on a second radio if you can."),
    h("p", { class: "muted" }, "You can run this wizard again at any time to check your settings or change radios."))];
}

/* ---------- page and wizard frame ---------- */

let frame = null;   // { steps, body, footer } of the open wizard

function paint() {
  if (!frame) return;
  wiz.live = null;
  const { steps, body, footer } = frame;

  const roleSet = !!cfg(keys().role);
  steps.replaceChildren(...STEPS.map((label, index) => h("button", {
    class: index === wiz.step ? "on" : "",
    "aria-current": index === wiz.step ? "step" : false,
    disabled: index > 0 && !roleSet,
    title: index > 0 && !roleSet ? "Choose what is connected on the Port step first" : false,
    onclick: () => {
      if (index === wiz.step) return;
      go(index);
    },
  }, h("b", {}, String(index + 1)), h("span", {}, label))));

  // Every way to another step saves the open step's edits first.
  const go = async step => {
    if (!await saveCurrent()) return;
    if (wiz.step === 3 && step !== 3) stopTone();
    wiz.step = step;
    paint();
    scrollTo(0, 0);
    body.querySelector("h2")?.focus({ preventScroll: true });
  };

  const next = async () => {
    if (wiz.step === 0) {
      if (!cfg(keys().role)) {
        showToast(`Choose what is connected to Port ${wiz.port + 1} first`, true);
        return;
      }
    }
    go(wiz.step + 1);
  };

  let content;
  if (wiz.step === 0) content = stepPort();
  else if (wiz.step === 1) content = stepJumpers();
  else if (wiz.step === 2) content = stepReceive();
  else if (wiz.step === 3) content = stepTransmit();
  else content = stepFinish(go);
  body.replaceChildren(...content);
  clearDirty();  // the step now shows what the node has

  footer.replaceChildren(
    h("button", { class: "b sec", disabled: wiz.step === 0, onclick: () => go(wiz.step - 1) }, "Back"),
    wiz.step < STEPS.length - 1
      ? h("button", { class: "b", onclick: next }, "Next")
      : h("button", { class: "b", onclick: finishSetup },
        h("span", { class: "long" }, "Finish and leave test mode"), h("span", { class: "short" }, "Finish")));
  renderSetupLive();
}

function renderWizard(app) {
  const steps = h("div", { class: "steps", role: "navigation", "aria-label": "Setup steps" });
  const body = h("div", { id: "setup-step", oninput: markDirty, onchange: markDirty });
  const footer = h("div", { class: "wiz-actions" });
  frame = { steps, body, footer };
  app.append(
    h("div", { class: "setup-top" },
      h("div", { class: "banner" },
        h("b", {}, "Radio test mode is on. "), h("span", { class: "long" }, "Links are dropped, repeating is paused, DTMF commands are ignored, and scheduled runs are skipped.")),
      h("button", {
        class: "b sec",
        onclick: async () => {
          if (!await saveCurrent() && !confirmLeave()) return;
          await exitSetup(true);
          renderApp();
        },
      }, h("span", { class: "long" }, "Leave test mode"), h("span", { class: "short" }, "Leave"))),
    steps, body, footer);
  paint();
}

function renderStart(app) {
  app.append(h("div", { class: "card" },
    h("h2", {}, "Radio setup"),
    wiz.finished ? h("p", { class: "okt" }, "Setup finished. Radio test mode is off.") : "",
    h("p", {}, "This wizard sets up a radio on port 1 or port 2. It steps through the receive and transmit levels and the jumpers and switches, then checks that carrier detect and PTT work."),
    h("p", { class: "muted" }, `While you run it, the node enters radio test mode: links drop, repeating and ID stop, DTMF commands are ignored, scheduled runs due meanwhile are skipped, and other browsers can only look. Permanent links come back when test mode ends. If this page closes, the node returns to normal after ${SETUP_TIMEOUT_MIN} minutes.`),
    h("details", {},
      h("summary", {}, "Before you start"),
      h("ul", { class: "wiz-list" },
        h("li", {}, "Connect the radio to the port and its antenna (or a dummy load)."),
        h("li", {}, "The transmit test keys the radio with a 1 kHz tone. Use a dummy load or a quiet frequency."),
        h("li", {}, "A deviation meter is optional; it makes setting TX gain easier."))),
    h("div", { class: "row", style: "margin-top:10px" },
      h("button", { class: "b wide", onclick: startSetup }, "Start radio setup"))));
}

function renderBusy(app) {
  app.append(h("div", { class: "card" },
    h("h2", {}, "Radio setup"),
    h("p", {}, "Radio setup is already running in another window or browser. Only that window can change it or end radio test mode."),
    h("p", { class: "muted" }, `If that window was closed or the phone went to sleep, the node returns to normal within ${SETUP_TIMEOUT_MIN} minutes of its last check-in. Then you can start radio setup here.`),
    h("div", { class: "row" },
      h("button", { class: "b sec", onclick: () => renderApp() }, "Check again"))));
}

export function pageRadioSetup(app) {
  frame = null;
  updateSetupLock();
  pageOpen = true;
  if (wiz.active) return renderWizard(app);
  if (state.status?.sys?.setup_mode) return renderBusy(app);
  renderStart(app);
}
