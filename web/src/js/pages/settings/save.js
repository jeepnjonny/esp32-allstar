import { api } from "../../core/api.js";
import { state } from "../../core/state.js";
import { showToast } from "../../ui/toast.js";
import { showServerError } from "./fields.js";

/**
 * Save a config patch. The node answers whether a restart is needed.
 * On failure the message goes to the field it names, or to the toast.
 */
export async function saveConfig(patch, box) {
  try {
    const result = await api("/api/config", patch);
    state.config = await api("/api/config");
    showToast(result.reboot_needed
      ? "Saved. Restart the node (System page) to apply this change."
      : "Saved");
    return true;
  } catch (error) {
    if (box) showServerError(box, error.message);
    else showToast(error.message, true);
    return false;
  }
}
