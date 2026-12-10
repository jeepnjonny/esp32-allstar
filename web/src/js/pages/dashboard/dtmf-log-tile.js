import { h } from "../../core/dom.js";
import { formatDuration } from "../../core/format.js";
import { dashData } from "../../features/dash-data.js";

/**
 * DTMF log tile: the commands the node ran or refused, newest first, from
 * /api/dash?k=dtmf. The node masks login codes, so no secret shows here.
 */
export function buildDtmfLog(card) {
  card.append(h("div", { id: "dtmf-log" }));
}

/** Redraw on full status (1 Hz). */
export function renderDtmfLog(element) {
  if (!element) return;

  const entry = dashData("dtmf", () => renderDtmfLog(document.getElementById("dtmf-log")));
  if (!entry) {
    element.replaceChildren(h("p", { class: "muted" }, "Loading…"));
    return;
  }

  const items = entry.data.items;
  if (!items.length) {
    element.replaceChildren(h("p", { class: "muted" }, "No commands since the last restart."));
    return;
  }

  const sinceFetch = (Date.now() - entry.at) / 1000;
  element.replaceChildren(h("div", { class: "dl" }, ...items.flatMap(([age, source, digits, ok, result]) => [
    h("span", { class: "muted" }, formatDuration(Math.round(age + sinceFetch)) + " ago"),
    h("span", { class: "muted" }, source),
    h("code", {}, digits),
    h("span", { class: ok ? "" : "err" }, result),
  ])));
}
