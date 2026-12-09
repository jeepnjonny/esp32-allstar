/** The last five DTMF sends, kept in this browser. */
const STORAGE_KEY = "dtmfRecent";
const KEEP = 5;

/** Entries look like { n: targetNodeOrEmpty, d: digits }. */
export function recentCommands() {
  try {
    return JSON.parse(localStorage.getItem(STORAGE_KEY)) || [];
  } catch {
    return [];
  }
}

/** Move one entry to the front and save the list. */
export function rememberCommand(entry) {
  const list = [
    entry,
    ...recentCommands().filter(item => item.n !== entry.n || item.d !== entry.d),
  ].slice(0, KEEP);

  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(list));
  } catch {
    // Private mode or full storage: history is optional.
  }
  return list;
}
