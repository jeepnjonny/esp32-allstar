import { h } from "../core/dom.js";
import { dbToPercent } from "../core/format.js";

/** Label plus level bar. Returns two elements to append. */
export function meter(label, key) {
  return [
    h("div", { class: "muted" }, label),
    h("div", { class: "meter" }, h("i", { id: "meter-" + key })),
  ];
}

/** Update one bar; a missing bar is ignored, so hidden tiles cost nothing. */
export function setMeter(key, db) {
  const bar = document.getElementById("meter-" + key);
  if (bar) bar.style.width = dbToPercent(db ?? -100) + "%";
}
