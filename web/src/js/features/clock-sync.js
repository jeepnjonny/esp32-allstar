import { api } from "../core/api.js";
import { state } from "../core/state.js";

/**
 * Setting the node's clock from this browser. The node ignores it once the
 * internet time (NTP) has set the clock.
 */
export function setClockFromBrowser() {
  return api("/api/time", { t: Math.floor(Date.now() / 1000) });
}

/** After an admin login: set the clock when the node has none. Quiet on failure. */
export async function autoSetClock() {
  if (!state.session?.authed || state.status?.sched?.clock !== "none") return;

  try {
    await setClockFromBrowser();
    state.status = await api("/api/status");
  } catch {
    // The Scheduler settings page offers the same button.
  }
}
