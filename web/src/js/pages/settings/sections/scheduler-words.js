import { state } from "../../../core/state.js";

/**
 * Scheduler wording: names for days and types, a plain-words description of
 * an entry, blank entries and the ready-made templates.
 *
 * Days are a bit mask, bit 0 = Sunday ... bit 6 = Saturday, as the node
 * stores them.
 */

export const MAX_ENTRIES = 20;
export const MAX_NAME = 15;
export const MAX_ACTION = 47;

export const DAY_LETTERS = ["S", "M", "T", "W", "T", "F", "S"];
export const DAY_NAMES = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"];
const DAY_SHORT = ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"];

export const EVERY_DAY = 127;
export const WEEKDAYS = 0b0111110;
export const WEEKENDS = 0b1000001;

export const TYPES = [
  ["daily", "At a time of day"],
  ["interval", "Every so often"],
  ["startup", "After the node starts"],
  ["monthly", "Once a month"],
  ["once", "One time only"],
];

export const ACTIONS = [
  ["cmd", "Run commands"],
  ["say", "Say a phrase"],
  ["cw", "Send CW"],
];

export const NTH_NAMES = [[1, "First"], [2, "Second"], [3, "Third"], [4, "Fourth"], [5, "Last"]];

/** A new entry with every field the node expects. */
export function blankEntry(fields = {}) {
  return {
    on: true, name: "", type: "daily", act: "cmd", action: "",
    at: "12:00", days: EVERY_DAY, mday: 1, nth: 1, wday: 1, date: "",
    every: 60, from: "00:00", to: "00:00", delay: 60, reapply: false,
    ...fields,
  };
}

/** The fields the node accepts, without the status it adds on output. */
export function entryForSave(entry) {
  const { next, next_local, last, result, why, ...rest } = entry;
  return rest;
}

/**
 * The editor's line under the form for a /api/sched/preview answer.
 * Older firmware answered a bad entry or a clock that is not set with
 * {"error"} and no lists, so a missing list is not a crash.
 */
export function previewText(result) {
  if (result?.error) return { problem: result.error };
  if (result?.clock === false) return { text: "Next runs: shown once the clock is set (see Clock, above)." };
  const runs = Array.isArray(result?.local) ? result.local : [];
  return { text: "Next runs: " + (runs.length ? runs.join(", ") : "none") };
}

/** "Mon, Wed and Fri", "Weekdays", "Every day". */
export function describeDays(mask) {
  if (mask === EVERY_DAY) return "every day";
  if (mask === WEEKDAYS) return "weekdays";
  if (mask === WEEKENDS) return "weekends";
  const names = DAY_SHORT.filter((_, index) => mask >> index & 1);
  if (!names.length) return "no days";
  return names.length === 1 ? names[0] : names.slice(0, -1).join(", ") + " and " + names.at(-1);
}

function describeEvery(minutes) {
  if (minutes === 60) return "Every hour";
  if (minutes % 60 === 0) return `Every ${minutes / 60} hours`;
  return `Every ${minutes} min`;
}

function describeDelay(seconds) {
  if (seconds === 0) return "When the node starts";
  if (seconds % 60 === 0) return `${seconds / 60} min after the node starts`;
  return `${seconds} s after the node starts`;
}

function describeMonthDay(entry) {
  if (entry.mday > 0) return `Day ${entry.mday} of each month at ${entry.at}`;
  const nth = NTH_NAMES.find(([value]) => value === entry.nth)?.[1] || "First";
  return `${nth} ${DAY_NAMES[entry.wday]} of each month at ${entry.at}`;
}

/** When an entry runs, in a short plain sentence. */
export function describeWhen(entry) {
  switch (entry.type) {
    case "daily": return `At ${entry.at}, ${describeDays(entry.days)}`;
    case "interval": {
      const window = entry.from === entry.to ? "" : `, ${entry.from} to ${entry.to}`;
      return `${describeEvery(entry.every)}${window}, ${describeDays(entry.days)}`;
    }
    case "startup": return describeDelay(entry.delay);
    case "monthly": return describeMonthDay(entry);
    case "once": return `${entry.date || "no date"} at ${entry.at}, one time`;
    default: return "";
  }
}

/** What an entry does, for the list. */
export function describeAction(entry) {
  const verb = { cmd: "Run", say: "Say", cw: "CW" }[entry.act] || "";
  return `${verb} ${entry.action}`.trim();
}

/** The DTMF code the command table has for an action, "" when none. */
function codeFor(actionName) {
  const commands = state.config.commands || state.config.commands_default || [];
  return commands.find(command => command.action === actionName)?.code || "";
}

/** A command string such as "*32000" from an action name and its argument. */
function commandFor(actionName, argument = "") {
  const code = codeFor(actionName);
  return code ? code + argument : "";
}

/** The hub the node links to at start, or a placeholder to edit. */
function hubNode() {
  return String(state.config.autoconnect || "").split(/[ ,]/)[0] || "2000";
}

/**
 * Ready-made entries. Each template makes one or more entries that the user
 * then adjusts in the editor.
 */
export const TEMPLATES = [
  {
    label: "Time announcement every hour, 07:00 to 22:00",
    make: () => [blankEntry({
      name: "Hourly time", type: "interval", every: 60, from: "07:00", to: "22:00",
      act: "say", action: "T",
    })],
  },
  {
    label: "Weekly net reminder",
    make: () => [blankEntry({
      name: "Net reminder", at: "18:55", days: 1 << 3,
      act: "say", action: "custom/msg1",
    })],
  },
  {
    label: "Disconnect all at night, then reconnect the hub",
    make: () => [
      blankEntry({ name: "Night disconnect", at: "03:00", act: "cmd", action: commandFor("disconnect_all") }),
      blankEntry({ name: "Reconnect hub", at: "03:01", act: "cmd", action: commandFor("connect_perm", hubNode()) }),
    ],
  },
  {
    label: "Night mode: linking off at 22:00, on at 06:00",
    make: () => [
      blankEntry({ name: "Night mode on", at: "22:00", act: "cmd", action: commandFor("link_disable"), reapply: true }),
      blankEntry({ name: "Night mode off", at: "06:00", act: "cmd", action: commandFor("link_enable"), reapply: true }),
    ],
  },
  {
    label: "Radio memory channel at 07:00",
    make: () => [blankEntry({
      name: "Radio channel", at: "07:00", act: "cmd", action: commandFor("cat_mem", "1"),
    })],
  },
];
