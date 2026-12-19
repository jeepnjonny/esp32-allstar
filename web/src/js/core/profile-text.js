/**
 * Radio profile text, as the override file on the node holds it. Pure
 * functions with no DOM, so tools/test-profiles.mjs runs them in Node.
 * The format is in docs/how-to/radio-control-cat.md.
 */

/** Limits of the override file; they match main/radio_profiles.h. */
export const PROFILE_FILE_MAX = 4096;
export const PROFILE_MAX_CUSTOM = 8;
export const PROFILE_ID_RE = /^[a-z0-9_-]{1,11}$/;

const CAP_ORDER = ["ssb", "fm", "shift", "tone", "power", "mem", "dig", "tuner"];

function mhz(hz) {
  return String(Number((hz / 1e6).toFixed(6)));
}

/**
 * A profile from GET /api/cat/profiles as a file block. Built-in profiles
 * read the same way, so the user sees every value a profile sets.
 * comment, when given, goes on the line after "profile <id>".
 */
export function profileToText(profile, { id = profile.id, label = profile.label, comment = "" } = {}) {
  const lines = [`profile ${id}`];
  if (comment) lines.push(`  # ${comment}`);
  lines.push(`  name = ${label}`);
  lines.push(`  proto = ${profile.proto}`);
  if (profile.proto === "civ" && profile.civ) {
    lines.push(`  civ = 0x${profile.civ.toString(16).toUpperCase().padStart(2, "0")}`);
  }
  const caps = CAP_ORDER.filter(cap => (profile.caps || []).includes(cap));
  if (caps.length) lines.push(`  caps = ${caps.join(", ")}`);
  if (profile.max_w) lines.push(`  max_w = ${profile.max_w}`);
  const power = profile.power || {};
  if (power.kind === "steps" && power.watts?.length) lines.push(`  power = ${power.watts.join(", ")}`);
  if (power.kind === "range" && power.watts?.length === 2) lines.push(`  power = ${power.watts[0]}-${power.watts[1]}`);
  if (profile.any_band) lines.push("  band = any");
  for (const band of profile.bands || []) lines.push(`  band = ${mhz(band.low_hz)}-${mhz(band.high_hz)}`);
  return lines.join("\n") + "\n";
}

/** Short version tag of a built-in profile: changes when a firmware update changes it. */
export function profileVersion(profile) {
  const text = profileToText(profile);
  let hash = 0x811c9dc5;  // FNV-1a, 32 bit
  for (let i = 0; i < text.length; i++) {
    hash ^= text.charCodeAt(i);
    hash = Math.imul(hash, 0x01000193) >>> 0;
  }
  return hash.toString(16).padStart(8, "0");
}

/** Comment written into a copy so the page can tell when its built-in changes. */
export function copyComment(base) {
  return `copy of built-in ${base.id}, version ${profileVersion(base)}`;
}

/** The built-in ID and version a block was copied from, or null. */
export function copiedFrom(blockText) {
  const match = /^\s*#\s*copy of built-in ([a-z0-9_-]{1,11}), version ([0-9a-f]{8})\s*$/m.exec(blockText || "");
  return match ? { id: match[1], version: match[2] } : null;
}

const PROFILE_LINE = /^\s*profile(?:\s+(\S*))?\s*$/;

/**
 * Split override text into the lines before the first profile (comments) and
 * one entry per "profile" block. Each block runs to the next profile line, so
 * joining head and every block text gives the file back unchanged.
 * line is the 1-based file line of the block's profile line.
 */
export function splitProfiles(text) {
  const lines = (text || "").split(/(?<=\n)/);
  const out = { head: "", blocks: [] };
  let block = null;
  lines.forEach((line, index) => {
    const match = PROFILE_LINE.exec(line.replace(/\r?\n$/, ""));
    if (match) {
      block = { id: match[1] || "", text: "", line: index + 1 };
      out.blocks.push(block);
    }
    if (block) block.text += line;
    else out.head += line;
  });
  return out;
}

/** Number of profile lines in a piece of text. */
export function countProfiles(text) {
  return splitProfiles(text).blocks.length;
}

/** Make a block end with exactly one blank line, so blocks stay apart. */
function tidyBlock(text) {
  return text.replace(/\s*$/, "") + "\n\n";
}

/**
 * The file with one block replaced (id given), added (id null) or removed
 * (newText empty). Returns { text, line }: line is where the new block
 * starts, so line errors from the node can be shown against the editor.
 */
export function replaceProfile(fileText, id, newText) {
  const { head, blocks } = splitProfiles(fileText);
  let out = head && !head.endsWith("\n") ? head + "\n" : head;
  let line = 0;
  let placed = false;
  const put = text => {
    line = out.split("\n").length;
    out += tidyBlock(text);
    placed = true;
  };
  for (const block of blocks) {
    if (id !== null && block.id === id) {
      if (newText.trim()) put(newText);
      else placed = true;
    } else {
      out += tidyBlock(block.text);
    }
  }
  if (!placed && newText.trim()) put(newText);
  out = out.replace(/\s*$/, "\n");
  return { text: out.trim() ? out : "", line };
}

/** Bytes the node counts for the file. */
export function byteLength(text) {
  return new TextEncoder().encode(text).length;
}

/** A free profile ID based on another, for a copy. */
export function freeProfileId(baseId, taken) {
  for (let n = 2; n < 100; n++) {
    const suffix = `_${n}`;
    const id = baseId.slice(0, 11 - suffix.length) + suffix;
    if (!taken.has(id)) return id;
  }
  return "";
}
