/** The last eight connect requests, kept in this browser. */
const STORAGE_KEY = "connRecent";
const KEEP = 8;

/** Entries look like { n: nodeNumber, m: "T" | "M" | "P" }. */
export function recentConnects() {
  try {
    return JSON.parse(localStorage.getItem(STORAGE_KEY)) || [];
  } catch {
    return [];
  }
}

/** Move one node to the front (with its latest mode) and save the list. */
export function rememberConnect(entry) {
  const list = [entry, ...recentConnects().filter(item => item.n !== entry.n)].slice(0, KEEP);
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(list));
  } catch {
    // Private mode or full storage: history is optional.
  }
}

export function forgetConnects() {
  try {
    localStorage.removeItem(STORAGE_KEY);
  } catch {
    // nothing to clear
  }
}
