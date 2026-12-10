import { api } from "../../core/api.js";
import { h } from "../../core/dom.js";
import { formatDuration } from "../../core/format.js";
import { state } from "../../core/state.js";
import { showToast } from "../../ui/toast.js";

const CLOCK_NOTES = {
  none: "Clock not set: timed entries wait. Set it in Settings, Scheduler.",
  browser: "Clock set from a browser until the internet time arrives.",
  http: "Clock set from the AllStarLink server's time until the internet time arrives.",
};

/**
 * Scheduler tile: the on/off switch, the next three runs with a countdown
 * and Run now, the last run, and a note when the clock is not from the
 * internet. The content is filled by renderScheduler from the status.
 */
export function buildScheduler(card) {
  card.append(h("div", { id: "sched-facts" }));
}

/** Redraw the tile from status.sched. A node without a scheduler shows nothing. */
export function renderScheduler(element, sched) {
  if (!element) return;

  if (!sched) {
    element.replaceChildren(h("span", { class: "muted" }, "Not reported"));
    return;
  }

  element.replaceChildren(
    switchRow(sched),
    sched.dtmf_off ? h("p", { class: "err" }, "Off by DTMF until restart") : "",
    nextRuns(sched.next || []),
    lastRun(sched.last),
    CLOCK_NOTES[sched.clock] ? h("p", { class: sched.clock === "none" ? "err" : "muted" }, CLOCK_NOTES[sched.clock]) : "");
}

function switchRow(sched) {
  const toggle = h("input", { type: "checkbox", class: "toggle", role: "switch", id: "sched-switch" });
  toggle.checked = sched.enable;
  toggle.onchange = () => {
    api("/api/sched", { enable: toggle.checked })
      .then(() => {
        sched.enable = toggle.checked;
        if (state.config) state.config.sched_enable = toggle.checked ? 1 : 0;
      })
      .catch(error => {
        toggle.checked = sched.enable;
        showToast(error.message, true);
      });
  };

  return h("div", { class: "row", style: "justify-content:space-between;margin-bottom:6px" },
    h("label", { for: "sched-switch" }, "Run scheduled entries"),
    toggle);
}

function nextRuns(runs) {
  if (!runs.length) return h("p", { class: "muted" }, "Nothing coming up.");

  const now = Date.now() / 1000;
  return h("div", {}, ...runs.map(([index, epoch, name, local]) =>
    h("div", { class: "row", style: "justify-content:space-between;padding:3px 0" },
      h("span", {}, h("b", {}, name), h("span", { class: "muted" }, ` ${local}, in ${formatDuration(Math.max(0, Math.round(epoch - now)))}`)),
      h("button", {
        class: "b sec",
        onclick: () => api("/api/sched/run", { i: index })
          .then(() => showToast("Running " + name))
          .catch(error => showToast(error.message, true)),
      }, "Run now"))));
}

function lastRun(last) {
  if (!last) return "";

  const [, epoch, name, result, why] = last;
  const ago = formatDuration(Math.max(0, Math.round(Date.now() / 1000 - epoch)));
  const bad = result !== "ok";
  return h("p", { class: "muted", style: "margin:6px 0 0" },
    `Last: ${name}, ${ago} ago, `,
    h("span", { class: bad ? "err" : "" }, result + (why ? ` (${why})` : "")));
}
