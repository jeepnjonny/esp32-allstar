import { api } from "./api.js";
import { state } from "./state.js";

let inflight = null;
let lastFail = 0;
let lastError = null;
let overrideCache = { state: "none", count: 0, errors: [] };

/**
 * Fetch /api/cat/profiles and keep the shared cache for Settings and the
 * Radio control tile. Without force, a cached list is reused and a failed
 * request waits 5 seconds before it tries again.
 */
export function loadCatProfiles(force = false) {
  if (!force && state.catProfiles) {
    return Promise.resolve({ profiles: state.catProfiles, override: overrideCache });
  }
  if (inflight) return inflight;
  if (!force && lastFail && Date.now() - lastFail < 5000) {
    return Promise.reject(lastError || new Error("profile list unavailable"));
  }
  inflight = api("/api/cat/profiles")
    .then(data => {
      state.catProfiles = Array.isArray(data.profiles) ? data.profiles : [];
      overrideCache = data.override || { state: "none", count: 0, errors: [] };
      lastFail = 0;
      lastError = null;
      return { profiles: state.catProfiles, override: overrideCache };
    })
    .catch(error => {
      lastFail = Date.now();
      lastError = error;
      throw error;
    })
    .finally(() => {
      inflight = null;
    });
  return inflight;
}

/** The active profile for the selected setting, or by label when config is absent. */
export function currentCatProfile(cat) {
  const list = state.catProfiles || [];
  const id = state.config?.cat_profile;
  if (id) return list.find(profile => profile.id === id) || null;
  return cat ? list.find(profile => profile.label === cat.radio) || null : null;
}

function mhzText(hz) {
  return String(Number((hz / 1e6).toFixed(6)));
}

/** One-line TX band hint for the Radio control tile. */
export function catBandHint(profile) {
  if (!profile) return "";
  if (profile.any_band) return "Allowed TX bands: any";
  const bands = (profile.bands || []).map(band => `${mhzText(band.low_hz)}-${mhzText(band.high_hz)} MHz`);
  return bands.length ? "Allowed TX bands: " + bands.join(", ") : "";
}
