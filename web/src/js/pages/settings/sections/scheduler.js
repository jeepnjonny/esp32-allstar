import { api } from "../../../core/api.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { setClockFromBrowser } from "../../../features/clock-sync.js";
import { showToast } from "../../../ui/toast.js";
import { stackCell } from "../../../ui/table.js";
import { markDirty } from "../dirty.js";
import { entryEditor } from "./scheduler-editor.js";
import {
  MAX_ENTRIES, TEMPLATES, blankEntry, describeAction, describeWhen, entryForSave,
} from "./scheduler-words.js";

const CLOCK_SOURCES = { kept: "kept from before the restart", browser: "set from a browser", ntp: "from the internet" };

/**
 * Scheduler: the clock, and the list of timed actions (up to 20).
 *
 * The list is edited here and saved with the section's Save button, to
 * /api/sched as a whole. The on/off switch above is an ordinary setting.
 */
export function pageScheduler(app) {
  const clockCard = h("div", { class: "card" }, h("h2", {}, "Clock"));
  const listCard = h("div", { class: "card", "data-saver": "sched" }, h("h2", {}, "Entries"));
  const editorBox = h("div");
  app.append(clockCard, listCard, editorBox);

  let info = null;
  let entries = [];

  const fail = error => showToast(error.message, true);

  /* ----- clock ----- */

  const drawClock = () => {
    const clock = info.clock;
    const notSet = !clock.set || clock.src === "browser";
    const line = clock.set
      ? h("p", {}, `${clock.local} (${CLOCK_SOURCES[clock.src] || clock.src}). Time zone: ${clock.tz}`)
      : h("p", { class: "err" }, "Clock not set. Timed entries wait until it is.");

    clockCard.replaceChildren(clockCard.firstChild, line,
      notSet ? h("div", { class: "row", "data-non-field": true },
        h("button", {
          class: "b sec",
          onclick: () => setClockFromBrowser().then(load).then(() => showToast("Clock set")).catch(fail),
        }, "Set from this browser"),
        h("span", { class: "muted" }, "The internet time replaces it when the node can reach a time server.")) : "");
  };

  /* ----- list ----- */

  const move = (index, delta) => {
    [entries[index], entries[index + delta]] = [entries[index + delta], entries[index]];
    markDirty();
    drawList();
  };

  const runNow = index => {
    if (state.dirty) return showToast("Save the changes first", true);
    api("/api/sched/run", { i: index })
      .then(() => showToast("Running " + entries[index].name))
      .catch(fail);
  };

  const remove = index => {
    if (!confirm(`Delete "${entries[index].name}"?`)) return;
    entries.splice(index, 1);
    markDirty();
    drawList();
  };

  const edit = index => {
    const isNew = index === entries.length;
    editorBox.replaceChildren(entryEditor(isNew ? blankEntry() : entries[index], {
      onDone: entry => {
        entries[index] = { ...entries[index], ...entry };
        editorBox.replaceChildren();
        markDirty();
        drawList();
      },
      onCancel: () => editorBox.replaceChildren(),
    }));
    editorBox.firstChild.scrollIntoView({ block: "nearest" });
  };

  const statusLine = entry => {
    if (!entry.next_local && !entry.result) return "";
    const next = entry.next_local ? "Next " + entry.next_local : "";
    const last = entry.result ? `Last: ${entry.result}${entry.why ? ", " + entry.why : ""}` : "";
    return h("div", { class: "muted", style: "font-size:12px" }, [next, last].filter(Boolean).join(". "));
  };

  const drawRow = (entry, index) => {
    const onBox = h("input", { type: "checkbox", class: "toggle", role: "switch", "aria-label": "On" });
    onBox.checked = entry.on;
    onBox.addEventListener("change", () => { entry.on = onBox.checked; });

    return h("tr", {},
      stackCell("On", onBox),
      stackCell("Name", h("b", {}, entry.name)),
      stackCell("When", describeWhen(entry), entry.on ? statusLine(entry) : ""),
      stackCell("Action", h("span", { style: "font-family:monospace" }, describeAction(entry))),
      stackCell("", h("div", { class: "row", "data-non-field": true },
        h("button", { class: "b sec", onclick: () => runNow(index) }, "Run now"),
        h("button", { class: "b sec", onclick: () => edit(index) }, "Edit"),
        h("button", { class: "b sec", "aria-label": "Move up", disabled: index === 0, onclick: () => move(index, -1) }, "↑"),
        h("button", { class: "b sec", "aria-label": "Move down", disabled: index === entries.length - 1, onclick: () => move(index, 1) }, "↓"),
        h("button", { class: "b sec", onclick: () => remove(index) }, "Delete"))));
  };

  const addTemplate = select => {
    const template = TEMPLATES[Number(select.value)];
    select.value = "";
    if (!template) return;

    const made = template.make();
    if (entries.length + made.length > MAX_ENTRIES) return showToast(`Only ${MAX_ENTRIES} entries fit`, true);
    entries.push(...made);
    markDirty();
    drawList();
    showToast("Added. Check the times, then Save.");
  };

  const drawList = () => {
    const full = entries.length >= MAX_ENTRIES;
    const templates = h("select", {
      "aria-label": "Add from a template",
      "data-non-field": true,
      style: "width:auto",
      onchange: event => addTemplate(event.target),
    },
    h("option", { value: "" }, "Add from a template..."),
    ...TEMPLATES.map((template, index) => h("option", { value: index }, template.label)));

    listCard.replaceChildren(listCard.firstChild,
      h("p", { class: "muted" }, "Run commands, say a phrase or send CW at set times. Times are the node's local time. A missed run is not made up, unless Run after a restart is on."),
      info.dtmf_off ? h("p", { class: "err" }, "Switched off by a DTMF command until the node restarts.") : "",
      entries.length
        ? h("table", { class: "stack" },
          h("thead", {}, h("tr", {}, ...["On", "Name", "When", "Action", ""].map(label => h("th", {}, label)))),
          h("tbody", {}, ...entries.map(drawRow)))
        : h("p", {}, "No entries yet."),
      h("div", { class: "row", style: "margin-top:10px", "data-non-field": true },
        h("button", { class: "b sec", disabled: full, onclick: () => edit(entries.length) }, "Add entry"),
        templates,
        h("span", { class: "muted" }, `${entries.length} of ${MAX_ENTRIES}`)));
  };

  /* ----- load and save ----- */

  const load = async () => {
    info = await api("/api/sched");
    entries = info.entries;
    drawClock();
    drawList();
  };

  /** Called by the section's Save button. Returns true when saved. */
  listCard.save = async () => {
    try {
      await api("/api/sched", { entries: entries.map(entryForSave) });
      await load();
      return true;
    } catch (error) {
      fail(error);
      return false;
    }
  };

  load().catch(error => listCard.append(h("p", { class: "err" }, error.message)));
}
