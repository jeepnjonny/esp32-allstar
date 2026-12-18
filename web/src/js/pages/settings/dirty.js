import { $ } from "../../core/dom.js";
import { state } from "../../core/state.js";

// Editors that save through their own API can mark and clear their own source,
// so saving one does not hide unsaved changes from the config form or another
// editor. Callers with no source share "settings".
const dirtySources = new Set();

function syncDirty() {
  state.dirty = dirtySources.size > 0;
  const bar = $("#savebar");
  if (bar) bar.hidden = !state.dirty;
}

/** Any edit in a settings section shows the save bar. */
export function markDirty(source = "settings") {
  dirtySources.add(typeof source === "string" ? source : "settings");
  syncDirty();
}

export function clearDirty(source) {
  if (typeof source === "string") dirtySources.delete(source);
  else dirtySources.clear();
  syncDirty();
}

/** Leaving with unsaved edits asks first. */
export function confirmLeave() {
  if (state.dirty && !confirm("You have unsaved changes. Leave without saving?")) return false;
  clearDirty();
  return true;
}

/** Closing or reloading the tab with unsaved edits asks first. */
export function installUnloadGuard() {
  window.addEventListener("beforeunload", event => {
    if (!state.dirty) return;
    event.preventDefault();
    event.returnValue = "";
  });
}
