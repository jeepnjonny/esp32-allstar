import { $ } from "../../core/dom.js";
import { state } from "../../core/state.js";

/** Any edit in a settings section shows the save bar. */
export function markDirty() {
  state.dirty = true;
  const bar = $("#savebar");
  if (bar) bar.hidden = false;
}

export function clearDirty() {
  state.dirty = false;
}

/** Leaving with unsaved edits asks first. */
export function confirmLeave() {
  if (state.dirty && !confirm("You have unsaved changes. Leave without saving?")) return false;
  state.dirty = false;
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
