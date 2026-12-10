import { h } from "../../core/dom.js";
import { dbToPercent } from "../../core/format.js";

const CLIP_DB = -3;          // at or above this the bar turns red
const HOLD_MS = 2000;        // the peak tick stays this long, then falls
const FALL_DB_PER_S = 10;

/** key = status.meters key; port2 rows only show when port 2 is on. */
const ROWS = [
  { key: "rx", label: "Port 1 RX" },
  { key: "tx", label: "Port 1 TX" },
  { key: "rx2", label: "Port 2 RX", port2: true },
  { key: "tx2", label: "Port 2 TX", port2: true },
  { key: "mic", label: "Mic" },
  { key: "spk", label: "Speaker" },
];

/** Per row: its elements and the peak-hold / clip bookkeeping. Rebuilt with the tile. */
let rows = [];

/**
 * Audio levels tile: a bar per meter with the level in dBFS, a peak tick
 * that holds for 2 s and then falls, and a count of how often the level
 * reached the clip mark since the tile was opened.
 */
export function buildLevels(card) {
  rows = ROWS.map(spec => {
    const bar = h("i");
    const tick = h("b", { class: "peak" });
    const value = h("span", { class: "lv-db" });
    const clips = h("span", { class: "err lv-clip" });
    const element = h("div", { class: "lv" },
      h("span", { class: "muted" }, spec.label),
      h("div", { class: "meter" }, bar, tick),
      h("span", { class: "lv-val" }, value, clips));
    return { spec, element, bar, tick, value, clips, peak: -100, heldAt: 0, seenAt: 0, clipping: false, clipCount: 0 };
  });

  card.append(h("div", { id: "levels", class: "lvs" }, ...rows.map(row => row.element)));
}

/** Redraw from status.meters (5 Hz). */
export function renderLevels(element, status) {
  if (!element) return;

  const now = Date.now();
  const meters = status.meters || {};
  const port2On = !!status.ports?.[1]?.on;

  for (const row of rows) {
    row.element.hidden = !!row.spec.port2 && !port2On;
    if (row.element.hidden) continue;

    const level = meters[row.spec.key] ?? -100;
    updatePeak(row, level, now);
    countClip(row, level);

    row.bar.style.width = dbToPercent(level) + "%";
    row.bar.parentElement.classList.toggle("clip", level >= CLIP_DB);
    row.tick.style.left = dbToPercent(row.peak) + "%";
    row.value.textContent = level <= -60 ? "< -60 dBFS" : Math.round(level) + " dBFS";
    row.clips.textContent = row.clipCount ? ` clip ${row.clipCount}` : "";
  }
}

/** Peak hold: jump up at once, stay for HOLD_MS, then fall 10 dB per second. */
function updatePeak(row, level, now) {
  const elapsed = row.seenAt ? (now - row.seenAt) / 1000 : 0;
  row.seenAt = now;

  if (level >= row.peak) {
    row.peak = level;
    row.heldAt = now;
  } else if (now - row.heldAt > HOLD_MS) {
    row.peak = Math.max(level, row.peak - FALL_DB_PER_S * elapsed);
  }
}

/** One clip per crossing of the mark, not one per sample above it. */
function countClip(row, level) {
  const clipping = level >= CLIP_DB;
  if (clipping && !row.clipping) row.clipCount++;
  row.clipping = clipping;
}
