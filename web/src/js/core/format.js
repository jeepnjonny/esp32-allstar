/** Number and label formatting shared by dashboard and settings. */

/**
 * Human duration from seconds: "3d 4h", "2h 5m", "9m 12s", "8s".
 * Negative values mean "never".
 */
export function formatDuration(seconds) {
  if (seconds < 0) return "never";
  const days = Math.floor(seconds / 86400);
  const hours = Math.floor((seconds % 86400) / 3600);
  const minutes = Math.floor((seconds % 3600) / 60);
  if (days) return `${days}d ${hours}h`;
  if (hours) return `${hours}h ${minutes}m`;
  if (minutes) return `${minutes}m ${seconds % 60}s`;
  return `${seconds}s`;
}

/**
 * Free memory against the total: "142 / 320 KB, 44 % free".
 * A node too old to send the total gives just "142 KB free".
 */
export function formatMemory(freeBytes, totalBytes) {
  const free = freeBytes / 1024 | 0;
  if (!totalBytes) return `${free} KB free`;
  const total = totalBytes / 1024 | 0;
  return `${free} / ${total} KB, ${Math.round(freeBytes * 100 / totalBytes)} % free`;
}

/** Meter scale: -60 dBFS to 0 dBFS maps to 0..100 percent. */
export function dbToPercent(db) {
  return Math.max(0, Math.min(100, ((db + 60) / 60) * 100));
}

/** "off" at the bottom of the range, otherwise "-6 dB" or "+3 dB". */
export function formatVolume(value, min) {
  if (value <= min) return "off";
  return `${value > 0 ? "+" : ""}${Math.round(value)} dB`;
}

const UNIT_PATTERN = /^(dB|dBFS|dBm|ms|s|Hz|MHz|WPM|Hz, 0 = (off|none))$/;

/**
 * Split a schema label into name and unit:
 * "TX level (dB)" -> ["TX level", "dB"].
 * Labels without a known unit stay whole.
 */
export function splitLabelUnit(label) {
  const match = label.match(/^(.*?)\s*\(([^)]+)\)\s*$/);
  if (!match || !UNIT_PATTERN.test(match[2])) return [label, ""];
  return [match[1], match[2].replace(/, 0 = (off|none)/, "")];
}
