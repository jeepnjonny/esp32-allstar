import { h } from "../../core/dom.js";
import { formatDuration } from "../../core/format.js";
import { state } from "../../core/state.js";
import { dashData } from "../../features/dash-data.js";
import { nodeLabel } from "../../features/peer-names.js";

const STRIP_S = 600;   // the strip shows the last 10 minutes
/** Colours for the sources in the strip, from tokens.css, in order of first appearance. */
const SOURCE_COLORS = ["--acc", "--ok", "--warn", "--tx", "--bad"];

/**
 * Activity tile: who keyed, when and for how long. The banner on top warns
 * when a port is close to a time-out; the data comes from /api/dash?k=act.
 */
export function buildActivity(card) {
  card.append(h("div", { id: "activity" }));
}

/** Redraw on full status (1 Hz). */
export function renderActivity(element, status) {
  if (!element) return;

  const entry = dashData("act", () => renderActivity(document.getElementById("activity"), state.status));
  const items = entry ? entry.data.items : [];
  const sinceFetch = entry ? (Date.now() - entry.at) / 1000 : 0;

  element.replaceChildren(
    ...timeoutBanner(status.ports || []),
    ...(!entry ? [h("p", { class: "muted" }, "Loading…")]
      : items.length ? [strip(items, sinceFetch), activityList(items, sinceFetch)]
        : [h("p", { class: "muted" }, "Nobody has keyed since the last restart.")]));
}

/** "1:45" from seconds. */
function minutesSeconds(seconds) {
  return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, "0")}`;
}

/** Port 1 TX: 1:45 left before time-out; RX time-out in 0:32. */
function timeoutBanner(ports) {
  const lines = [];
  ports.forEach((port, index) => {
    if (port.tx_left >= 0) lines.push(`Port ${index + 1} TX: ${minutesSeconds(port.tx_left)} left before time-out`);
    if (port.tot_left >= 0) lines.push(`Port ${index + 1} RX time-out in ${minutesSeconds(port.tot_left)}`);
  });
  return lines.map(text => h("p", { class: "banner" }, text));
}

/** A node number shows with its name from Settings, ports and the mic as they are. */
function sourceLabel(who) {
  return /^\d+$/.test(who) ? nodeLabel(who) : who;
}

/**
 * Each source keeps its colour while the page is open, so colours and the
 * legend don't swap places as stations key up.
 */
const sourceColors = new Map();

function colorFor(who) {
  if (!sourceColors.has(who)) {
    sourceColors.set(who, `var(${SOURCE_COLORS[sourceColors.size % SOURCE_COLORS.length]})`);
  }
  return sourceColors.get(who);
}

/** One row of coloured segments, left = 10 minutes ago, right = now. */
function strip(items, sinceFetch) {
  const shown = new Set();
  const segments = [];

  for (const [who, age, duration, open] of items) {
    const start = age + sinceFetch;                                  // seconds ago
    const end = open ? 0 : Math.max(0, start - duration);
    if (end > STRIP_S) continue;
    shown.add(who);

    const from = Math.max(0, STRIP_S - start) / STRIP_S * 100;
    const to = (STRIP_S - end) / STRIP_S * 100;
    segments.push(h("i", {
      title: sourceLabel(who),
      style: `left:${from}%;width:${Math.max(0.4, to - from)}%;background:${colorFor(who)}`,
    }));
  }

  return h("div", {},
    h("div", { class: "strip", role: "img", "aria-label": "Activity in the last 10 minutes" }, segments),
    h("div", { class: "legend muted" },
      h("span", {}, "10 min ago"),
      // sorted by name, so the legend stays put
      ...[...shown].sort().map(who => h("span", {}, h("i", { style: "background:" + colorFor(who) }), sourceLabel(who))),
      h("span", {}, "now")));
}

/** The newest key-ups shown before "Earlier": keeps the tile about as tall as its neighbours. */
const LIST_SHOWN = 8;

function activityList(items, sinceFetch) {
  const recent = rows(items.slice(0, LIST_SHOWN), sinceFetch);
  if (items.length <= LIST_SHOWN) return recent;

  const earlier = h("details", {},
    h("summary", { class: "muted" }, `Earlier (${items.length - LIST_SHOWN})`),
    rows(items.slice(LIST_SHOWN), sinceFetch));
  // Rebuilt every second: keep it open once the user opened it.
  earlier.open = !!document.getElementById("activity-earlier")?.open;
  earlier.id = "activity-earlier";
  return h("div", {}, recent, earlier);
}

function rows(items, sinceFetch) {
  return h("div", { class: "al" }, ...items.flatMap(([who, age, duration, open]) => {
    const started = new Date(Date.now() - (age + sinceFetch) * 1000);
    const length = Math.round(open ? duration + sinceFetch : duration);
    const rowClass = open ? "now" : "";

    return [
      h("span", { class: rowClass }, h("b", {}, sourceLabel(who))),
      h("span", { class: "muted " + rowClass }, started.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit", second: "2-digit" })),
      h("span", { class: rowClass }, open ? h("b", { class: "okt" }, formatDuration(length) + " keyed") : formatDuration(length)),
    ];
  }));
}
