import { h } from "../core/dom.js";

/**
 * A table cell that works in both layouts.
 * On a phone the table collapses; the CSS shows "label" before the value
 * through the data-label attribute. An empty label hides it.
 */
export function stackCell(label, ...children) {
  return h("td", { "data-label": label }, ...children);
}
