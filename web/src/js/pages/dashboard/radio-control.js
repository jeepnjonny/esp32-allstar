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
const CAP = { SSB: 1, SHIFT: 2, TONE: 4, POWER: 8, MEM: 16, DIG: 32 };

const CTCSS = [
  67.0, 69.3, 71.9, 74.4, 77.0, 79.7, 82.5, 85.4, 88.5, 91.5, 94.8, 97.4, 100.0, 103.5, 107.2,
  110.9, 114.8, 118.8, 123.0, 127.3, 131.8, 136.5, 141.3, 146.2, 151.4, 156.7, 159.8, 162.2,
  165.5, 167.9, 171.3, 173.8, 177.3, 179.9, 183.5, 186.2, 189.9, 192.8, 196.6, 199.5, 203.5,
  206.5, 210.7, 218.1, 225.7, 229.1, 233.6, 241.8, 250.3, 254.1,
];

const MODES = [["LSB", CAP.SSB], ["USB", CAP.SSB], ["CW", CAP.SSB], ["FM", 0], ["AM", 0], ["DIG", CAP.DIG]];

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

function send(body, label) {
  return api("/api/cat", body)
    .then(() => { showToast(label); return true; })
    .catch(error => { showToast(error.message, true); return false; });
}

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

  controls.append(
    h("div", { class: "dtrow" }, freqInput, h("button", { class: "b", onclick: setFrequency }, "Set")),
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
    h("div", { class: "row", "data-need": CAP.POWER },
      h("span", { class: "muted cat-label" }, "Power"),
      button("Low", { power: "low" }, "Low power"),
      button("Med", { power: "med" }, "Medium power"),
      button("High", { power: "high" }, "High power")),
    h("div", { class: "row", "data-need": CAP.MEM },
      h("span", { class: "muted cat-label" }, "Memory"),
      memInput,
      h("button", { class: "b sec", onclick: recall }, "Recall")));

  const off = h("p", { class: "muted", id: "cat-off", hidden: true },
    "No radio chosen. Pick one in Settings, CAT port.");

  card.append(status, reading, controls, off);
  renderRadioControl(state.status?.cat);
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

  const bandHint = byId("cat-bands");
  if (bandHint) {
    if (authed) ensureProfiles();
    const profile = authed ? currentCatProfile(cat) : null;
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
