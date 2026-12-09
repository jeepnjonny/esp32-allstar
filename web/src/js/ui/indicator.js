import { h } from "../core/dom.js";

/**
 * A status pill. variant is "on" (green), "tx" (orange), "bad" (red) or
 * "warn"; without isOn the pill stays grey.
 */
export function indicator(label, isOn, variant = "on") {
  return h("span", { class: "ind " + (isOn ? variant : "") }, label);
}
