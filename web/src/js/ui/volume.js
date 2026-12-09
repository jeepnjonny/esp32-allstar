import { api } from "../core/api.js";
import { h } from "../core/dom.js";
import { formatVolume } from "../core/format.js";
import { state } from "../core/state.js";
import { showToast } from "./toast.js";

/**
 * Speaker volume.
 *
 * The PCM5102A DAC has no volume control, so the node scales speaker audio
 * digitally (spk_gain_db; the radio TX level is separate). The slider applies
 * as it moves: one request in flight, always the newest value. The node writes
 * it to flash once the slider has been still for 2 seconds.
 */
const VOLUME = { min: -40, max: 6, sending: false, next: null, lastInteraction: 0 };

/** The settings page takes the limits from the schema. */
export function setVolumeRange(min, max) {
  VOLUME.min = min;
  VOLUME.max = max;
}

export function volumeSlider(id) {
  const current = state.config
    ? state.config.spk_gain_db
    : state.status?.sys?.spk_gain_db ?? -6;

  const slider = h("input", {
    type: "range",
    id: "volume-" + id,
    class: "volume-slider",
    min: VOLUME.min,
    max: VOLUME.max,
    step: 1,
    value: Math.round(current),
    "aria-label": "Speaker volume",
  });
  const output = h("output", { for: slider.id }, formatVolume(current, VOLUME.min));

  slider.addEventListener("input", () => {
    VOLUME.lastInteraction = Date.now();
    showVolume(Number(slider.value), slider);
    sendVolume(Number(slider.value));
  });
  slider.addEventListener("change", event => event.stopPropagation());

  return h("div", { class: "vol" },
    h("span", { class: "muted", "aria-hidden": "true" }, "\u{1F508}\uFE0E"),
    slider,
    output);
}

/** Mirror a value onto every slider on the page, except the one being dragged. */
export function showVolume(value, from) {
  document.querySelectorAll("input.volume-slider").forEach(slider => {
    if (slider !== from) slider.value = Math.round(value);
    const output = slider.parentElement.querySelector("output");
    if (output) output.value = output.textContent = formatVolume(value, VOLUME.min);
  });
}

/** A change from another browser or a restore: ignore it while this page is dragging. */
export function syncVolume(value) {
  if (VOLUME.sending || Date.now() - VOLUME.lastInteraction < 3000) return;
  if (state.config) state.config.spk_gain_db = value;
  showVolume(value);
}

async function sendVolume(value) {
  VOLUME.next = value;
  if (VOLUME.sending) return;

  VOLUME.sending = true;
  while (VOLUME.next !== null) {
    const pending = VOLUME.next;
    VOLUME.next = null;
    try {
      const reply = await api("/api/volume", { spk_gain_db: pending });
      if (state.config) state.config.spk_gain_db = reply.spk_gain_db;
    } catch (error) {
      showToast("Volume not changed: " + error.message, true);
      VOLUME.next = null;
    }
  }
  VOLUME.sending = false;
}
