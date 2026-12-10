import { api } from "../../../core/api.js";
import { renderApp } from "../../../core/commands.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { showToast } from "../../../ui/toast.js";
import { confirmLeave } from "../dirty.js";

/**
 * Detect radio: the node probes the DB9 and the 3.5 mm jack at the usual
 * speeds (Icom CI-V, Kenwood, Yaesu, Xiegu) and saves the radio, speed and
 * connection it finds. Goes in the CAT port card, under "Radio to control".
 */
export function addCatDetect(body) {
  const modelRow = body.querySelector('[data-row="cat_model"]');
  if (!modelRow) return;

  const result = h("span", { class: "muted", role: "status" });
  const button = h("button", { class: "b sec", type: "button" }, "Detect radio");

  const poll = async () => {
    for (;;) {
      await new Promise(resolve => setTimeout(resolve, 700));
      const detect = await api("/api/cat/detect");
      result.textContent = detect.running ? detect.msg + "…" : detect.msg;
      result.className = detect.running ? "muted" : detect.found ? "okt" : "err";
      if (!detect.running) return detect;
    }
  };

  button.addEventListener("click", async () => {
    // a find saves new settings and redraws the page
    if (!confirmLeave()) return;
    button.disabled = true;
    result.className = "muted";
    result.textContent = "Starting…";
    try {
      await api("/api/cat/detect", {});
      const detect = await poll();
      if (detect.found) {
        state.config = await api("/api/config");
        renderApp();
        showToast(detect.msg);
        return;
      }
    } catch (error) {
      result.className = "err";
      result.textContent = error.message;
    }
    button.disabled = false;
  });

  modelRow.after(h("div", { class: "field" },
    h("div", { class: "lbl" },
      h("span", {}, "Find the radio"),
      h("span", { class: "hint" },
        "Tries both jacks at the usual speeds and saves what it finds. Takes up to 15 seconds. "
        + "Turn the radio on and set its CAT or CI-V port first, and have it on a dummy load or a quiet "
        + "frequency: an FT-817-family radio can mistake probes for other radios as commands.")),
    h("div", { class: "row" }, button, result)));
}
