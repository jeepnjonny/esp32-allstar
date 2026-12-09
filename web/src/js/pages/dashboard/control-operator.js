import { h } from "../../core/dom.js";
import { formatDuration } from "../../core/format.js";

const ANNOUNCEMENT_MODES = ["off", "on", "after commands"];

/**
 * Control operator switches set by DTMF: one line each, red when not at the
 * usual state.
 */
export function controlOperatorFacts(control) {
  const row = (name, value, isBad) => [
    name,
    isBad ? h("span", { class: "err" }, value) : value,
  ];

  return [
    row("Transmitter", control.tx_disabled ? "off" : "on", control.tx_disabled),
    row("Linking commands", control.link_disabled ? "off" : "on", control.link_disabled),
    row("User commands", control.user_disabled ? "off" : "on", control.user_disabled),
    row("RX timeout timer", control.tot_disabled ? "off" : "on", control.tot_disabled),
    row("Incoming links", control.no_incoming ? "refused" : "accepted", control.no_incoming),
    row("Hang time", control.alt_hang ? "alternate" : "normal", control.alt_hang),
    row("Announcements", ANNOUNCEMENT_MODES[control.telem] || "?", control.telem !== control.telem_setting),
    row("DTMF login", control.login ? `${control.login}, ${formatDuration(control.login_left_s)} left` : "nobody"),
    row("Link activity timer", control.lat_left_s >= 0
      ? formatDuration(control.lat_left_s) + " left"
      : control.lat_enabled ? "on, no link" : "off"),
  ];
}

/**
 * The same switches in short form, for the Node tile when the Control
 * operator tile is not on the dashboard.
 */
export function controlOperatorRows(control) {
  if (!control) return [];

  const changes = [];
  if (control.tx_disabled) changes.push("transmitter off");
  if (control.link_disabled) changes.push("linking commands off");
  if (control.user_disabled) changes.push("user commands off");
  if (control.tot_disabled) changes.push("RX timeout timer off");
  if (control.no_incoming) changes.push("refusing incoming links");
  if (control.alt_hang) changes.push("alternate hang time");
  if (control.telem !== control.telem_setting) changes.push(ANNOUNCEMENT_MODES[control.telem]);

  const rows = changes.length
    ? [["Control", h("span", { class: "err" }, changes.join(", ") + " (until restart)")]]
    : [];

  if (control.login) rows.push(["DTMF login", `${control.login}, ${formatDuration(control.login_left_s)} left`]);
  if (control.lat_left_s >= 0) rows.push(["Link activity timer", formatDuration(control.lat_left_s) + " left"]);
  return rows;
}
