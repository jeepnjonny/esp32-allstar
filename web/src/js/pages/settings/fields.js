import { h } from "../../core/dom.js";
import { splitLabelUnit } from "../../core/format.js";
import { state } from "../../core/state.js";
import { showToast } from "../../ui/toast.js";
import {
  COMBINED, HINTS, SWITCH_KEYS, TIME_ZONES, VISIBILITY, combinedChoice, combinedValues,
} from "./schema.js";

/** On/off switches: true settings, and two-choice lists listed in SWITCH_KEYS. */
const isSwitch = field => field.type === "bool" || SWITCH_KEYS.includes(field.key);

/** Build the input that matches a schema field type. */
export function fieldInput(field, value) {
  const options = field.options ? field.options.split("|") : null;
  const id = "setting-" + field.key;
  let input;

  if (isSwitch(field)) {
    input = h("input", { type: "checkbox", class: "toggle", id, role: "switch" });
    input.checked = !!Number(value);
  } else if (field.type === "combined") {
    input = h("select", { id },
      ...COMBINED[field.key].choices.map(([label], index) => h("option", { value: index }, label)));
    input.value = combinedChoice(field.key, state.config);
  } else if (field.type === "enum") {
    input = h("select", { id }, ...options.map((option, index) => h("option", { value: index }, option)));
    input.value = Number(value);
  } else if (field.type === "int" || field.type === "float") {
    input = h("input", {
      type: "number",
      id,
      min: field.min,
      max: field.max,
      step: field.type === "float" ? (/_mhz$/.test(field.key) ? "0.0025" : "0.1") : "1",
      value,
      inputmode: "decimal",
      required: true,
    });
  } else {
    input = h("input", { id, value: value ?? "", autocomplete: "off" });
  }

  input.dataset.key = field.key;
  input.dataset.type = field.type === "enum" && isSwitch(field) ? "switch" : field.type;
  return input;
}

/** One setting: name, hint and control, in the shared grid. */
export function fieldRow(field, value) {
  const [name, unit] = splitLabelUnit(field.label);
  const input = fieldInput(field, value);
  const labelCell = h("div", { class: "lbl" },
    h("label", { for: input.id }, name),
    HINTS[field.key] ? h("span", { class: "hint" }, HINTS[field.key]) : "");

  let control = input;

  if (isSwitch(field)) {
    const stateLabel = h("span", { class: "state" }, input.checked ? "On" : "Off");
    input.addEventListener("change", () => {
      stateLabel.textContent = input.checked ? "On" : "Off";
    });
    control = h("div", { class: "row", style: "flex-wrap:nowrap" }, stateLabel, input);
  } else if (unit) {
    control = h("div", { class: "unit" }, input, h("span", {}, unit));
  }

  // Time zone: a list of common zones plus a free-text POSIX string.
  if (field.key === "tz") {
    const isKnown = TIME_ZONES.some(([, posix]) => posix === value);
    const select = h("select", { "aria-label": "Time zone" },
      ...TIME_ZONES.map(([zoneName, posix]) => h("option", { value: posix }, zoneName)),
      h("option", { value: "" }, "Custom (type a POSIX TZ string)"));
    select.value = isKnown ? value : "";
    input.hidden = isKnown;

    select.addEventListener("change", () => {
      input.hidden = !!select.value;
      if (select.value) input.value = select.value;
      else input.focus();
    });

    control = h("div", { style: "display:flex;flex-direction:column;gap:6px" }, select, input);
  }

  return h("div", {
    class: "field" + (isSwitch(field) ? " sw" : ""),
    "data-row": field.key,
  }, labelCell, control);
}

/** Show a problem under one setting's name, or clear every message in root. */
export function fieldError(root, key, message) {
  if (!key) {
    root.querySelectorAll(".ferr").forEach(element => element.remove());
    return;
  }

  const row = root.querySelector(`[data-row="${key}"]`);
  if (!row) return false;

  row.querySelector(".lbl").append(h("span", { class: "ferr err", role: "alert" }, message));
  return true;
}

/**
 * The server names the setting by key ("tx_max_s must be between...").
 * Show that message on the row with that setting, using its label.
 */
export function showServerError(box, message) {
  const field = state.schema.find(item => message.startsWith(item.key + " "));

  if (field && fieldError(box, field.key, splitLabelUnit(field.label)[0] + message.slice(field.key.length))) {
    showToast("Not saved: check the highlighted setting", true);
  } else {
    showToast(message, true);
  }
}

/** Check a card before saving: numbers in range, nothing blank that needs a value. */
export function validateCard(box) {
  fieldError(box);
  let firstBad = null;

  box.querySelectorAll("[data-key]").forEach(element => {
    if (element.closest("[hidden]") || element.checkValidity()) return;

    const field = state.schema.find(item => item.key === element.dataset.key);
    fieldError(box, element.dataset.key, element.type === "number" && field
      ? `Enter a number from ${field.min} to ${field.max}.`
      : element.validationMessage);
    firstBad = firstBad || element;
  });

  if (firstBad) {
    const details = firstBad.closest("details");
    if (details) details.open = true;
    firstBad.focus();
    showToast("Check the highlighted setting", true);
  }
  return !firstBad;
}

/**
 * Read the values of every setting input under root. A switch shown for a
 * two-choice list reads 0 or 1; a combined list reads as its stored keys.
 */
export function readInputs(root) {
  const values = {};

  root.querySelectorAll("[data-key]").forEach(element => {
    const type = element.dataset.type;
    if (type === "combined") {
      Object.assign(values, combinedValues(element.dataset.key, Number(element.value)));
      return;
    }
    values[element.dataset.key] = type === "bool" ? element.checked
      : type === "switch" ? Number(element.checked)
      : type === "string" ? element.value
      : Number(element.value);
  });

  return values;
}

/** Show only the settings that apply to the current choices. */
export function applyVisibility() {
  const app = document.getElementById("app");
  const values = { ...state.config, ...readInputs(app) };

  document.querySelectorAll("[data-row]").forEach(row => {
    const rule = VISIBILITY[row.dataset.row];
    row.hidden = rule ? !rule(values) : false;
  });

  document.querySelectorAll("details.adv").forEach(details => {
    const count = details.querySelectorAll("[data-row]:not([hidden])").length;
    details.hidden = !count;
    details.firstChild.textContent = `Advanced (${count})`;
  });
}
