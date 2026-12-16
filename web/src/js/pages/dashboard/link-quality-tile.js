import { h } from "../../core/dom.js";
import { peerName } from "../../features/peer-names.js";
import { sparkline } from "../../ui/sparkline.js";

const KEEP_SAMPLES = 120;   // RTT history: the last 120 full statuses (about 2 minutes)
const LOSS_WINDOW_S = 60;

/** node -> [{ t (s), rtt, lost, played }], oldest first, kept while the tile is shown. */
const history = new Map();
let lastSampleAt = 0;

/** Link quality tile: how healthy each IAX link (node or phone) is right now. */
export function buildLinkQuality(card) {
  card.append(h("div", { id: "linkq" }));
}

/** Redraw on full status (1 Hz). */
export function renderLinkQuality(element, links) {
  if (!element) return;

  const iaxLinks = links.filter(link => link.kind === "node" || link.kind === "phone");
  recordSamples(iaxLinks);

  if (!iaxLinks.length) {
    element.replaceChildren(h("p", { class: "muted" }, "No links."));
    return;
  }

  element.replaceChildren(...iaxLinks.map(linkRow));
}

/** Keep one sample per link per status; links that went away lose their history. */
function recordSamples(links) {
  const now = Date.now();
  if (now - lastSampleAt < 800) return;   // a redraw of the same status
  lastSampleAt = now;

  for (const node of history.keys()) {
    if (!links.some(link => link.node === node)) history.delete(node);
  }

  for (const link of links) {
    const samples = history.get(link.node) || [];
    const previous = samples[samples.length - 1];
    // The counters start again after a reconnect: begin a new history.
    if (previous && link.played < previous.played) samples.length = 0;

    samples.push({ t: now / 1000, rtt: link.rtt, lost: link.lost, played: link.played });
    if (samples.length > KEEP_SAMPLES) samples.shift();
    history.set(link.node, samples);
  }
}

/** Lost frames as a percent of lost + played, between two samples. */
export function lossPercent(from, to) {
  const lost = to.lost - from.lost;
  const total = lost + (to.played - from.played);
  return total > 0 ? lost / total * 100 : 0;
}

function qualityClass(value, goodBelow, fairBelow) {
  return value < goodBelow ? "okt" : value < fairBelow ? "warnt" : "err";
}

function linkRow(link) {
  const samples = history.get(link.node) || [];
  const newest = samples[samples.length - 1];
  const windowStart = samples.find(sample => newest.t - sample.t <= LOSS_WINDOW_S);
  const hasCounts = link.played != null;

  const recent = hasCounts && newest ? lossPercent(windowStart, newest) : 0;
  const total = hasCounts ? lossPercent({ lost: 0, played: 0 }, link) : 0;
  const name = link.name || peerName(link.node);

  return h("div", { class: "lk lq" },
    h("div", { class: "lk1" },
      h("b", {}, link.node),
      name ? h("span", {}, name) : "",
      link.state === "up" ? "" : h("span", { class: "muted" }, link.state + "…")),
    h("div", { class: "lq2" },
      h("div", { class: "lq-stats" },
        stat("RTT", `${link.rtt} ms`),
        stat("Jitter", link.jit == null ? "n/a" : `${link.jit} ms`, link.jit == null ? "" : qualityClass(link.jit, 20, 60)),
        stat("Loss", hasCounts ? `${recent.toFixed(1)} % (60 s), ${total.toFixed(1)} % total` : `${link.lost} frames`,
          hasCounts ? qualityClass(recent, 1, 5) : ""),
        stat("Buffer", `${link.jb_ms} ms`)),
      sparkline(samples.map(sample => sample.rtt), { unit: " ms" })));
}

function stat(label, value, quality = "") {
  return h("span", {}, h("span", { class: "muted" }, label + " "), h("span", { class: quality }, value));
}
