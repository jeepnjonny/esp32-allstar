import { h } from "../../core/dom.js";
import { formatDuration, formatMemory } from "../../core/format.js";
import { state } from "../../core/state.js";
import { dashData } from "../../features/dash-data.js";
import { sparkline } from "../../ui/sparkline.js";

/**
 * Node health tile: supply, WiFi, free memory (internal and PSRAM), CPU and uptime, each with the
 * value now (from the status) and a one-hour trend (from /api/dash?k=health,
 * one sample every 30 s).
 */
export function buildHealth(card) {
  card.append(h("div", { id: "health", class: "hl" }));
}

/** Redraw on full status (1 Hz). */
export function renderHealth(element, status) {
  if (!element) return;

  const entry = dashData("health", () => renderHealth(document.getElementById("health"), state.status));
  const history = entry?.data;
  const system = status.sys || {};
  const network = status.net || {};

  const wifiNow = network.via === "ethernet" ? "Ethernet"
    : network.up && network.via === "wifi" ? network.rssi + " dBm" : "off";
  const cores = system.cpu || [];

  const rows = [
    ["Supply", system.supply_mv > 0 ? (system.supply_mv / 1000).toFixed(1) + " V" : "n/a",
      history && sparkline(history.v.map(mv => mv / 1000), { unit: " V", digits: 1 })],
    ["WiFi", wifiNow, history && sparkline(history.rssi, { unit: " dBm" })],
    ["Internal RAM", formatMemory(system.heap_int, system.heap_int_total), history && sparkline(history.heap, { unit: " KB" })],
    ["PSRAM", formatMemory(system.heap_psram, system.heap_psram_total),
      history?.psram && sparkline(history.psram, { unit: " KB" })],
    ["CPU", cores.length ? cores.map(percent => percent + " %").join(" / ") : "n/a",
      history && sparkline(history.cpu, { unit: " %" })],
    ["Uptime", formatDuration(status.uptime), ""],
  ];

  element.replaceChildren(...rows.flatMap(([label, now, trend]) => [
    h("span", { class: "muted" }, label),
    h("span", {}, now),
    trend || h("span", { class: "no-trend" }),   // fills the graph and range columns
  ]));
}
