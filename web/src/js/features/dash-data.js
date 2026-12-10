import { api } from "../core/api.js";
import { state } from "../core/state.js";

/**
 * Data for the optional dashboard tiles that the status message is too small
 * to carry (activity, DTMF log, health history), from GET /api/dash?k=<kind>.
 *
 * The status message holds a counter per kind (status.dash). A tile asks for
 * its data on every redraw; this module fetches only when the counter has
 * changed since the last fetch, and otherwise hands back the cached copy.
 * Tiles that are not on the page never ask, so they cost nothing.
 */
const cache = new Map();   // kind -> { seq, data, at (ms, when it arrived), busy, failedAt }
const RETRY_MS = 5000;

/**
 * The newest data for a kind, or null before the first reply.
 * @param {string} kind     "act", "dtmf" or "health"
 * @param {Function} redraw called after fresh data arrives
 * @returns {{ data: object, at: number } | null}
 */
export function dashData(kind, redraw) {
  const seq = currentSeq(kind);
  let entry = cache.get(kind);
  if (!entry) cache.set(kind, entry = { seq: null, data: null, at: 0, busy: false, failedAt: 0 });

  if (seq !== entry.seq && !entry.busy && Date.now() - entry.failedAt > RETRY_MS) {
    entry.busy = true;
    api("/api/dash?k=" + kind)
      .then(data => {
        Object.assign(entry, { seq, data, at: Date.now() });
        redraw();
      })
      .catch(() => { entry.failedAt = Date.now(); })
      .finally(() => { entry.busy = false; });
  }

  return entry.data ? { data: entry.data, at: entry.at } : null;
}

/** The change counter for a kind; a node without counters is polled every 10 s. */
function currentSeq(kind) {
  const counters = state.status?.dash;
  const key = kind === "health" ? "hl" : kind;
  return counters ? counters[key] : Math.floor(Date.now() / 10000);
}
