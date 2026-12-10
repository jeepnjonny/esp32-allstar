import { api } from "../../../core/api.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import {
  ACTIONS, DAY_LETTERS, DAY_NAMES, EVERY_DAY, MAX_ACTION, MAX_NAME, NTH_NAMES, TYPES,
  WEEKDAYS, WEEKENDS, entryForSave,
} from "./scheduler-words.js";

/**
 * The form for one scheduler entry. Nothing is kept until Done: the caller
 * gets the edited entry through onDone, or nothing through onCancel.
 *
 * Which fields show depends on the rule type and the action type.
 */
export function entryEditor(entry, { onDone, onCancel }) {
  const draft = { ...entry };
  const rows = {};
  let timer;

  const card = h("div", { class: "card", "data-non-field": true, id: "sched-editor" },
    h("h2", {}, entry.name ? "Edit " + entry.name : "New entry"));

  /** One labelled row in the settings grid. Rows are shown or hidden by showFields. */
  const addRow = (id, label, control, hint) => {
    rows[id] = h("div", { class: "field" },
      h("div", { class: "lbl" }, h("label", {}, label), hint ? h("span", { class: "hint" }, hint) : ""),
      control);
    card.append(rows[id]);
  };

  const textInput = (key, extra = {}) => {
    const input = h("input", { value: draft[key], autocomplete: "off", ...extra });
    input.addEventListener("input", () => { draft[key] = input.value; changed(); });
    return input;
  };

  const numberInput = (key, min, max) => {
    const input = h("input", { type: "number", min, max, value: draft[key], inputmode: "numeric" });
    input.addEventListener("input", () => { draft[key] = Number(input.value); changed(); });
    return input;
  };

  const timeInput = key => {
    const input = h("input", { type: "time", value: draft[key], required: true });
    input.addEventListener("input", () => { draft[key] = input.value; changed(); });
    return input;
  };

  const selectInput = (key, options, asNumber = false) => {
    const select = h("select", {}, ...options.map(([value, label]) => h("option", { value }, label)));
    select.value = draft[key];
    select.addEventListener("change", () => {
      draft[key] = asNumber ? Number(select.value) : select.value;
      showFields();
      changed();
    });
    return select;
  };

  const onBox = h("input", { type: "checkbox", class: "toggle", role: "switch" });
  onBox.checked = draft.on;
  onBox.addEventListener("change", () => { draft.on = onBox.checked; });

  addRow("name", "Name", textInput("name", { maxlength: MAX_NAME, placeholder: "Net reminder" }));
  addRow("on", "On", onBox);
  addRow("type", "When", selectInput("type", TYPES));
  addRow("at", "Time", timeInput("at"));
  addRow("days", "Days", dayChips(draft, changed));
  addRow("every", "Every (minutes)", numberInput("every", 5, 1440),
    "From 5 to 1440. Counted from midnight, so 60 is on the hour.");
  addRow("from", "Window starts", timeInput("from"),
    "Only inside this window. Same start and end means all day.");
  addRow("to", "Window ends", timeInput("to"));
  addRow("delay", "Delay (seconds)", numberInput("delay", 0, 600),
    "Runs this long after the node starts. Works without a clock.");
  addRow("monthKind", "Day of the month", selectInput("mday", monthChoices(), true));
  addRow("nth", "Which", selectInput("nth", NTH_NAMES, true));
  addRow("wday", "Weekday", selectInput("wday", DAY_NAMES.map((name, index) => [index, name]), true));
  addRow("date", "Date", dateInput());
  const actSelect = selectInput("act", ACTIONS);
  actSelect.addEventListener("change", clearAction);
  addRow("act", "Action", actSelect);
  addRow("cmd", "Commands", commandPicker(draft, changed),
    "Up to 3, with a space between. Add the node number after a code, for example *32000.");
  addRow("say", "Phrase", phraseBuilder(draft, changed),
    "Spoken on the air when the channel is clear.");
  addRow("cw", "CW text", textInput("action", { value: draft.act === "cw" ? draft.action : "", maxlength: MAX_ACTION, placeholder: "NET TONIGHT", "data-action-input": true }));
  addRow("reapply", "Run after a restart", reapplyBox(),
    "If the node was off at that time, run the latest missed run once the clock is set.");

  /** The three action fields share one value, so a new action type starts empty. */
  function clearAction() {
    draft.action = "";
    card.querySelectorAll("[data-action-input]").forEach(input => { input.value = ""; });
  }

  function dateInput() {
    const input = h("input", { type: "date", value: draft.date, required: true });
    input.addEventListener("input", () => { draft.date = input.value; changed(); });
    return input;
  }

  function reapplyBox() {
    const box = h("input", { type: "checkbox", class: "toggle", role: "switch" });
    box.checked = draft.reapply;
    box.addEventListener("change", () => { draft.reapply = box.checked; });
    return box;
  }

  const preview = h("p", { class: "muted", id: "sched-preview" });
  const problem = h("p", { class: "err", role: "alert" });
  card.append(preview, problem, h("div", { class: "row" },
    h("button", { class: "b", onclick: done }, "Done"),
    h("button", { class: "b sec", onclick: onCancel }, "Cancel")));

  function showFields() {
    const type = draft.type;
    const showAt = ["daily", "monthly", "once"].includes(type);
    const set = (id, visible) => { rows[id].hidden = !visible; };

    set("at", showAt);
    set("days", type === "daily" || type === "interval");
    for (const id of ["every", "from", "to"]) set(id, type === "interval");
    set("delay", type === "startup");
    set("monthKind", type === "monthly");
    set("nth", type === "monthly" && draft.mday === 0);
    set("wday", type === "monthly" && draft.mday === 0);
    set("date", type === "once");
    set("cmd", draft.act === "cmd");
    set("say", draft.act === "say");
    set("cw", draft.act === "cw");
    set("reapply", type !== "startup");
  }

  function changed() {
    clearTimeout(timer);
    timer = setTimeout(showPreview, 300);
  }

  /** Ask the node for the next three runs of the entry as edited. */
  async function showPreview() {
    if (!card.isConnected) return;
    try {
      const result = await api("/api/sched/preview", entryForSave({ ...draft, name: draft.name || "-", action: draft.action || "-" }));
      preview.textContent = result.local.length
        ? "Next runs: " + result.local.join(", ")
        : "Next runs: none";
      problem.textContent = "";
    } catch (error) {
      preview.textContent = "";
      problem.textContent = error.message;
    }
  }

  function done() {
    if (!draft.name.trim()) return void (problem.textContent = "Give the entry a name.");
    if (!draft.action.trim()) return void (problem.textContent = "Say what the entry does.");
    onDone({ ...draft, name: draft.name.trim(), action: draft.action.trim() });
  }

  showFields();
  showPreview();
  return card;
}

/** Day of the month choices: 1 to 31, or a weekday such as the first Monday. */
function monthChoices() {
  return [[0, "A weekday, such as the first Monday"],
    ...Array.from({ length: 31 }, (_, index) => [index + 1, "Day " + (index + 1)])];
}

/** S M T W T F S chips plus Weekdays, Weekends and Every day. */
function dayChips(draft, changed) {
  const chips = DAY_LETTERS.map((letter, index) => h("button", {
    class: "chip",
    type: "button",
    style: "padding:4px 9px",
    title: DAY_NAMES[index],
    "aria-label": DAY_NAMES[index],
    "aria-pressed": "false",
    onclick: () => setDays(draft.days ^ 1 << index),
  }, letter));

  const setDays = mask => {
    draft.days = mask;
    chips.forEach((chip, index) => {
      const isOn = !!(mask >> index & 1);
      chip.classList.toggle("on", isOn);
      chip.setAttribute("aria-pressed", String(isOn));
    });
    changed();
  };

  const preset = (label, mask) => h("button", {
    class: "b sec", type: "button", onclick: () => setDays(mask),
  }, label);

  setDays(draft.days);
  return h("div", { class: "row" },
    ...chips,
    h("div", { class: "row" }, preset("Weekdays", WEEKDAYS), preset("Weekends", WEEKENDS), preset("Every day", EVERY_DAY)));
}

/** Command text with a list that adds a code from the command table or a macro. */
function commandPicker(draft, changed) {
  const input = h("input", { value: draft.act === "cmd" ? draft.action : "", maxlength: MAX_ACTION, autocomplete: "off", placeholder: "*806", "data-action-input": true });
  input.addEventListener("input", () => { draft.action = input.value; changed(); });

  const actionLabel = name => state.actions?.find(action => action.name === name)?.label || name;
  const commands = (state.config.commands || state.config.commands_default || [])
    .map(command => [command.code, `${command.code}  ${actionLabel(command.action)}`]);
  const macros = (state.config.macros || [])
    .map(macro => [macro.code, `${macro.code}  Macro: ${macro.cmd}`]);

  const picker = h("select", { "aria-label": "Add a command" },
    h("option", { value: "" }, "Add a command..."),
    h("optgroup", { label: "Commands" }, ...commands.map(([code, label]) => h("option", { value: code }, label))),
    macros.length ? h("optgroup", { label: "Macros" }, ...macros.map(([code, label]) => h("option", { value: code }, label))) : "");

  picker.onchange = () => {
    if (!picker.value) return;
    input.value = (input.value.trim() + " " + picker.value).trim();
    picker.value = "";
    input.dispatchEvent(new Event("input"));
  };

  return h("div", { style: "display:flex;flex-direction:column;gap:6px" }, input, picker);
}

/** Phrase text with chips for the Time, a node name and an uploaded message. */
function phraseBuilder(draft, changed) {
  const input = h("input", { value: draft.act === "say" ? draft.action : "", maxlength: MAX_ACTION, autocomplete: "off", placeholder: "custom/msg1", "data-action-input": true });
  input.addEventListener("input", () => { draft.action = input.value; changed(); });

  const add = token => {
    input.value = (input.value.trim() + " " + token).trim();
    input.dispatchEvent(new Event("input"));
  };

  const node = h("input", { placeholder: "Node", inputmode: "numeric", size: 6, "aria-label": "Node number", style: "width:80px" });
  const message = h("select", { "aria-label": "Custom message", style: "width:auto" },
    h("option", { value: "" }, "Custom message..."),
    ...Array.from({ length: 8 }, (_, index) => h("option", { value: "custom/msg" + (index + 1) }, "Message " + (index + 1))));
  message.onchange = () => {
    if (message.value) add(message.value);
    message.value = "";
  };

  return h("div", { style: "display:flex;flex-direction:column;gap:6px" },
    input,
    h("div", { class: "row" },
      h("button", { class: "chip", type: "button", onclick: () => add("T") }, "Time"),
      node,
      h("button", {
        class: "chip",
        type: "button",
        onclick: () => { if (/^\d{1,7}$/.test(node.value.trim())) { add("N" + node.value.trim()); node.value = ""; } },
      }, "Add node"),
      message));
}
