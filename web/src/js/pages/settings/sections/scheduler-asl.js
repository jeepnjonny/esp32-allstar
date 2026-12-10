import { EVERY_DAY, MAX_ACTION, blankEntry } from "./scheduler-words.js";

/**
 * AllStarLink rpt.conf [schedule] and [macro] stanzas, to and from scheduler
 * entries. Pure functions: no DOM, so the node test script can run them.
 *
 * ASL writes a schedule line as "<macro number> = MM HH DayOfMonth Month DayOfWeek",
 * each field one number or "*", Sunday = 0. A macro line is "<n> = <dtmf string>",
 * optionally followed by a ";" comment. Only the shapes our scheduler has are
 * taken; every other line is reported with the reason.
 */

const pad = number => String(number).padStart(2, "0");

/** A field as a number inside min..max, "*" as null, anything else as NaN. */
function field(text, min, max) {
  if (text === "*") return null;
  const number = /^\d{1,2}$/.test(text) ? Number(text) : NaN;
  return number >= min && number <= max ? number : NaN;
}

/** The lines of one stanza as [key, value] pairs, comments removed. */
function stanzaLines(text, name) {
  const pairs = [];
  let inside = false;
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.replace(/;.*$/, "").trim();
    if (!line) continue;
    const header = line.match(/^\[(.+)\]$/);
    if (header) { inside = header[1].trim() === name; continue; }
    const split = line.indexOf("=");
    if (inside && split > 0) pairs.push([line.slice(0, split).trim(), line.slice(split + 1).trim()]);
  }
  return pairs;
}

/**
 * Our entry for five parsed fields, or a string saying why there is none.
 * Fields are [minute, hour, day of month, month, day of week].
 */
function entryFor([minute, hour, dom, month, dow], action, name) {
  if ([minute, hour, dom, month, dow].some(Number.isNaN)) return "a field is not a number or *";
  if (month !== null) return "a fixed month is not supported";
  if (minute === null) return "every minute is not supported";
  if (hour === null) {
    if (minute !== 0) return "hourly only works on the hour (minute 0)";
    if (dom !== null || dow !== null) return "hourly with a day is not supported";
    return blankEntry({ name, type: "interval", every: 60, from: "00:00", to: "00:00", act: "cmd", action });
  }
  const at = `${pad(hour)}:${pad(minute)}`;
  if (dom !== null) {
    if (dow !== null) return "a day of the month and a weekday together is not supported";
    return blankEntry({ name, type: "monthly", mday: dom, at, act: "cmd", action });
  }
  const days = dow === null ? EVERY_DAY : 1 << (dow % 7);
  return blankEntry({ name, type: "daily", days, at, act: "cmd", action });
}

/**
 * Entries from pasted rpt.conf text.
 * Returns { entries, skipped: [{ line, reason }] }; room is how many more entries fit.
 */
export function parseAsl(text, room = Infinity) {
  const macros = new Map(stanzaLines(text, "macro"));
  const entries = [];
  const skipped = [];

  for (const [number, rule] of stanzaLines(text, "schedule")) {
    const line = `${number} = ${rule}`;
    const skip = reason => skipped.push({ line, reason });
    const action = macros.get(number);
    const fields = rule.split(/\s+/);

    if (number === "0") skip("macro 0 cannot be scheduled");
    else if (action === undefined) skip(`no [macro] text for macro ${number}`);
    else if (action.length > MAX_ACTION) skip(`macro ${number} is longer than ${MAX_ACTION} characters`);
    else if (fields.length !== 5) skip("expected five time fields");
    else {
      const limits = [[0, 59], [0, 23], [1, 31], [1, 12], [0, 7]];
      const entry = entryFor(fields.map((text, i) => field(text, ...limits[i])), action, `ASL macro ${number}`);
      if (typeof entry === "string") skip(entry);
      else if (entries.length >= room) skip("the list is full");
      else entries.push(entry);
    }
  }
  return { entries, skipped };
}

/** The five ASL time fields for an entry, or a string saying why it has none. */
function timeFields(entry) {
  const [hour, minute] = String(entry.at).split(":").map(Number);
  if (entry.act !== "cmd") return "only Run commands entries can be exported";
  if (!String(entry.action).trim()) return "it has no commands";
  if (entry.type === "daily") {
    if (entry.days === EVERY_DAY) return `${minute} ${hour} * * *`;
    const day = [0, 1, 2, 3, 4, 5, 6].filter(index => entry.days === 1 << index);
    return day.length ? `${minute} ${hour} * * ${day[0]}` : "several days of the week are not supported";
  }
  if (entry.type === "interval") {
    const ok = entry.every === 60 && entry.from === entry.to && entry.days === EVERY_DAY;
    return ok ? "0 * * * *" : "only every 60 minutes, all day, every day, is supported";
  }
  if (entry.type === "monthly") {
    return entry.mday > 0 ? `${minute} ${hour} ${entry.mday} * *` : "a weekday of the month is not supported";
  }
  return "this kind of entry has no ASL form";
}

/** rpt.conf text for a list of entries: [schedule], [macro], then comments for the rest. */
export function formatAsl(entries) {
  const schedule = [];
  const macros = [];
  const notes = [];

  for (const entry of entries) {
    const when = timeFields(entry);
    /* Times start with a digit; reasons are words. */
    if (!/^[\d*]/.test(when)) { notes.push(`; not exported: ${entry.name} (${when})`); continue; }
    const text = entry.action.trim().split(/\s+/).join("");
    let number = macros.indexOf(text) + 1;
    if (!number) number = macros.push(text);
    schedule.push(`${number} = ${when}`);
  }

  const lines = ["[schedule]", ...schedule, "", "[macro]", ...macros.map((text, index) => `${index + 1} = ${text}`)];
  return [...lines, ...(notes.length ? ["", ...notes] : [])].join("\n") + "\n";
}
