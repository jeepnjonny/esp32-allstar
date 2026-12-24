import { api } from "../../core/api.js";
import { catBandHint, currentCatProfile, loadCatProfiles } from "../../core/cat-profiles.js";
import { h } from "../../core/dom.js";
import { state } from "../../core/state.js";
import { indicator } from "../../ui/indicator.js";
import { showToast } from "../../ui/toast.js";

/* Radio control (CAT through the rear CAT port). The controls are built
 * once; renderRadioControl() fills in what the radio reports and hides the
 * controls this radio model has no CAT command for. */

// main/cat_proto.h CATCAP_*
const CAP = { SSB: 1, SHIFT: 2, TONE: 4, POWER: 8, MEM: 16, DIG: 32, FM: 64, TUNER: 128 };

const CTCSS = [
  67.0, 69.3, 71.9, 74.4, 77.0, 79.7, 82.5, 85.4, 88.5, 91.5, 94.8, 97.4, 100.0, 103.5, 107.2,
  110.9, 114.8, 118.8, 123.0, 127.3, 131.8, 136.5, 141.3, 146.2, 151.4, 156.7, 159.8, 162.2,
  165.5, 167.9, 171.3, 173.8, 177.3, 179.9, 183.5, 186.2, 189.9, 192.8, 196.6, 199.5, 203.5,
  206.5, 210.7, 218.1, 225.7, 229.1, 233.6, 241.8, 250.3, 254.1,
];

const STEPS = [["−100 kHz", -1e5], ["−1 kHz", -1e3], ["+1 kHz", 1e3], ["+100 kHz", 1e5]];

/** True when the profile's TX bands (as sent by /api/cat/profiles) allow this frequency. */
export function profileAllowsFreq(profile, hz) {
  if (!profile) return false;
  if (profile.any_band) return true;
  return (profile.bands || []).some(band => hz >= band.low_hz && hz <= band.high_hz);
}

let tunedFreq = 0;  // the frequency the step buttons start from

const MODES = [["LSB", CAP.SSB], ["USB", CAP.SSB], ["CW", CAP.SSB], ["FM", CAP.FM], ["AM", 0], ["DIG", CAP.DIG]];

/** 146520000 -> "146.520 000" */
export function formatFrequency(hz) {
  if (!hz) return "---.---";
  const mhz = Math.floor(hz / 1e6);
  const rest = String(hz % 1e6).padStart(6, "0");
  return `${mhz}.${rest.slice(0, 3)} ${rest.slice(3)}`;
}

/** "146.52" (MHz) -> 146520000, or null */
export function parseFrequency(text) {
  const value = Number(String(text).trim().replace(",", "."));
  if (!Number.isFinite(value) || value <= 0) return null;
  const hz = Math.round(value * 1e6);
  return hz >= 100000 && hz <= 2e9 ? hz : null;
}

// The radio is only polled about once a second. After a change from this page, keep the
// control where the user put it until the next polls have had time to confirm it.
const HOLD_MS = 2500;
const heldUntil = {};
const hold = key => { heldUntil[key] = Date.now() + HOLD_MS; };
const held = key => Date.now() < (heldUntil[key] || 0);

function send(body, label) {
  return api("/api/cat", body)
    .then(() => {
      showToast(label);
      // the node already holds what was just set: show it now, not at the next push
      api("/api/status").then(status => { state.status = status; renderRadioControl(status.cat); }).catch(() => {});
      return true;
    })
    .catch(error => { showToast(error.message, true); return false; });
}

/**
 * The power choices a profile offers: three levels (10, 50 and 100 % of
 * max_w, with the watts shown where the node sends watts), fixed watt steps,
 * or a range for a slider. Matches main/radio_profiles.h.
 */
export function powerChoices(profile) {
  const plain = [["Low", { power: "low" }, "Low power"], ["Med", { power: "med" }, "Medium power"], ["High", { power: "high" }, "High power"]];
  const power = profile?.power;
  if (!profile || !power) return { kind: "levels", items: plain };
  if (power.kind === "range") return { kind: "range", min: power.watts[0], max: power.watts[1] };
  if (power.kind === "steps") {
    return { kind: "steps", items: power.watts.map(w => [`${w} W`, { power_w: w }, `${w} W`]) };
  }
  const exact = profile.proto === "kenwood" || profile.proto === "yaesu" || profile.proto === "civ";
  if (!exact || !profile.max_w) return { kind: "levels", items: plain };
  // Kenwood and Yaesu radios take at least 5 W; the CI-V scale is 25, 128 and 255 of 255.
  const floor = profile.proto === "civ" ? 0 : Math.min(5, profile.max_w);
  return {
    kind: "levels",
    items: plain.map(([label, body], i) => {
      const watts = Math.max(floor, Math.round(profile.max_w * [0.1, 0.5, 1][i]));
      return [`${label} ${watts} W`, body, `${label} power, ${watts} W`];
    }),
  };
}

let lastPowerW = {};  // last slider value sent, per profile ID (the radios are not asked)

let profilesLoading = false;

/** Ask for the shared profile list when a status shows a radio and there is no cache. */
function ensureProfiles() {
  if (state.catProfiles || profilesLoading) return;
  profilesLoading = true;
  loadCatProfiles()
    .then(() => renderRadioControl(state.status?.cat))
    .catch(() => {})
    .finally(() => { profilesLoading = false; });
}

export function buildRadioControl(card) {
  const status = h("div", { id: "cat-state" });
  const reading = h("div", { class: "cat-freq", id: "cat-freq" }, "---.---");
  const controls = h("div", { id: "cat-controls" });
  const bandHint = h("div", { class: "muted cat-bands", id: "cat-bands", hidden: true });

  const freqInput = h("input", {
    placeholder: "MHz, e.g. 146.52",
    inputmode: "decimal",
    autocomplete: "off",
    "aria-label": "Frequency in MHz",
  });
  const setFrequency = () => {
    const hz = parseFrequency(freqInput.value);
    if (!hz) { showToast("Enter a frequency in MHz", true); return; }
    send({ freq: hz }, "Frequency set").then(ok => { if (ok) freqInput.value = ""; });
  };
  freqInput.addEventListener("keydown", event => { if (event.key === "Enter") setFrequency(); });

  const button = (label, body, title, cls = "b sec") =>
    h("button", { class: cls, title: title || "", onclick: () => send(body, title || label) }, label);

  const modeRow = h("div", { class: "row", "data-cap": "mode" },
    ...MODES.map(([mode, cap]) => {
      const b = button(mode, { mode }, "Mode " + mode);
      b.dataset.mode = mode;
      b.dataset.need = cap;
      return b;
    }));

  const toneSelect = h("select", { "aria-label": "CTCSS tone" },
    ...CTCSS.map(tone => h("option", { value: tone }, tone.toFixed(1))));
  toneSelect.value = "100";

  const memInput = h("input", { placeholder: "Channel", inputmode: "numeric", "aria-label": "Memory channel", style: "max-width:110px" });
  const recall = () => {
    const ch = Number(memInput.value);
    if (!Number.isInteger(ch) || ch < 0) { showToast("Enter a channel number", true); return; }
    send({ mem: ch }, "Memory " + ch).then(() => { memInput.value = ""; });
  };

  const tunerSwitch = h("input", {
    type: "checkbox", class: "toggle", role: "switch", id: "cat-tuner-switch", "aria-label": "Antenna tuner in line",
  });
  tunerSwitch.addEventListener("change", () => {
    const on = tunerSwitch.checked;
    hold("tuner");
    send({ tuner: on }, on ? "Tuner on" : "Tuner off").then(ok => { if (!ok) tunerSwitch.checked = !on; });
  });
  const tuneButton = h("button", {
    class: "b sec", id: "cat-tune", title: "Start a tuning cycle. The radio transmits a carrier while it tunes.",
    onclick: () => { hold("tuner"); send({ tune: true }, "Tuning"); },
  }, "Tune");

  const stepRow = h("div", { class: "row", id: "cat-step" },
    ...STEPS.map(([label, delta]) => {
      const b = h("button", {
        class: "b sec", title: `Tune ${label}`, "aria-label": `Tune ${label}`,
        onclick: () => {
          const hz = tunedFreq + delta;
          hold("freq");
          send({ freq: hz }, `Frequency ${formatFrequency(hz)}`).then(ok => { if (ok) tunedFreq = hz; });
        },
      }, label);
      b.dataset.delta = delta;
      return b;
    }));

  controls.append(
    h("div", { class: "dtrow" }, freqInput, h("button", { class: "b", onclick: setFrequency }, "Set")),
    stepRow,
    bandHint,
    modeRow,
    h("div", { class: "row", "data-need": CAP.SHIFT },
      h("span", { class: "muted cat-label" }, "Shift"),
      button("−", { shift: "-" }, "Shift minus"),
      button("Simplex", { shift: "s" }, "Simplex"),
      button("+", { shift: "+" }, "Shift plus")),
    h("div", { class: "row", "data-need": CAP.TONE },
      h("span", { class: "muted cat-label" }, "Tone"),
      toneSelect,
      h("button", { class: "b sec", onclick: () => send({ tone: Number(toneSelect.value) }, `Tone ${toneSelect.value} Hz`) }, "Set"),
      button("Off", { tone_mode: "off" }, "Tone off"),
      button("TX", { tone_mode: "enc" }, "Tone on transmit"),
      button("TSQL", { tone_mode: "tsql" }, "Tone squelch")),
    h("div", { class: "row", id: "cat-power", "data-need": CAP.POWER }),
    h("div", { class: "row", "data-need": CAP.TUNER },
      h("span", { class: "muted cat-label" }, "Tuner"),
      tunerSwitch,
      h("label", { for: "cat-tuner-switch", class: "muted" }, "On"),
      tuneButton,
      h("span", { class: "muted", id: "cat-tuning" })),
    h("div", { class: "row", "data-need": CAP.MEM },
      h("span", { class: "muted cat-label" }, "Memory"),
      memInput,
      h("button", { class: "b sec", onclick: recall }, "Recall")));

  const off = h("p", { class: "muted", id: "cat-off", hidden: true },
    "No radio chosen. Pick one in Settings, CAT port.");

  card.append(status, reading, controls, off);
  renderRadioControl(state.status?.cat);
}

let powerKey = "";

/** Rebuild the power row only when the profile's power choices change. */
function renderPower(profile) {
  const row = document.getElementById("cat-power");
  if (!row) return;
  const choices = powerChoices(profile);
  const key = JSON.stringify([profile?.id, choices]);
  if (key === powerKey) return;
  powerKey = key;
  const label = h("span", { class: "muted cat-label" }, "Power");
  if (choices.kind === "range") {
    const id = profile.id;
    const start = Math.min(choices.max, Math.max(choices.min, lastPowerW[id] || choices.max));
    const value = h("span", { class: "cat-watts" }, `${start} W`);
    const slider = h("input", {
      type: "range", class: "cat-slider", min: choices.min, max: choices.max, step: 1, value: start,
      "aria-label": "Output power in watts",
    });
    slider.addEventListener("input", () => { hold("power"); value.textContent = `${slider.value} W`; });
    slider.addEventListener("change", () => {
      const watts = Number(slider.value);
      hold("power");
      send({ power_w: watts }, `Power ${watts} W`).then(ok => { if (ok) lastPowerW[id] = watts; });
    });
    row.replaceChildren(label, slider, value);
    return;
  }
  row.replaceChildren(label, ...choices.items.map(([text, body, title]) =>
    h("button", { class: "b sec", title: title || text, onclick: () => send(body, title || text) }, text)));
}

/** Called with status.cat on each full status (absent when no radio is chosen). */
export function renderRadioControl(cat) {
  const byId = id => document.getElementById(id);
  const status = byId("cat-state");
  if (!status) return;
  const controls = byId("cat-controls");
  const authed = !!state.session?.authed;

  byId("cat-off").hidden = !!cat;
  byId("cat-freq").hidden = !cat;
  if (!cat) {
    status.replaceChildren();
    controls.hidden = true;
    return;
  }

  const text = `${formatFrequency(cat.freq)}${cat.mode ? " " + cat.mode : ""}`;
  if (byId("cat-freq").textContent !== text) byId("cat-freq").textContent = text;

  if (authed) ensureProfiles();
  const profile = authed ? currentCatProfile(cat) : null;
  renderPower(profile);
  // step buttons: off until the radio's frequency is known and the profile allows the new one
  if (cat.freq && !held("freq")) tunedFreq = cat.freq;
  for (const b of byId("cat-step").children) {
    b.disabled = !tunedFreq || !profileAllowsFreq(profile, tunedFreq + Number(b.dataset.delta));
  }
  // follow the radio's own power setting (read back over CI-V), unless the slider is being moved
  const slider = byId("cat-power")?.querySelector(".cat-slider");
  if (slider && cat.power_w && !held("power") && document.activeElement !== slider && Number(slider.value) !== cat.power_w) {
    slider.value = cat.power_w;
    slider.nextElementSibling.textContent = `${slider.value} W`;
  }
  // tuner: 0 off, 1 on, 2 tuning (absent until the radio has answered)
  const tunerSwitch = byId("cat-tuner-switch");
  if (tunerSwitch && cat.tuner !== undefined) {
    if (!held("tuner") && document.activeElement !== tunerSwitch) tunerSwitch.checked = cat.tuner >= 1;
    byId("cat-tune").disabled = cat.tuner === 2;
    byId("cat-tuning").textContent = cat.tuner === 2 ? "Tuning..." : "";
  }

  const bandHint = byId("cat-bands");
  if (bandHint) {
    const hint = catBandHint(profile);
    if (bandHint.textContent !== hint) bandHint.textContent = hint;
    bandHint.hidden = !hint;
  }

  status.replaceChildren(
    h("div", { class: "muted" }, cat.radio),
    cat.paused
      ? indicator("TCP client has the port", true, "tx")
      : cat.ok ? indicator("Radio answers", true) : indicator("No reply", true, "bad"),
    cat.tone_mode ? indicator(cat.tone_mode === 2 ? `TSQL ${cat.tone || ""}` : `Tone ${cat.tone || ""}`, true) : "",
    cat.err && !cat.ok && !cat.paused ? h("div", { class: "err" }, cat.err) : "");

  controls.hidden = !authed;
  const caps = cat.caps || 0;
  for (const element of controls.querySelectorAll("[data-need]")) {
    const need = Number(element.dataset.need);
    element.hidden = need ? !(caps & need) : false;
  }
  for (const element of controls.querySelectorAll("[data-mode]")) {
    element.classList.toggle("on", element.dataset.mode === cat.mode);
  }
}
