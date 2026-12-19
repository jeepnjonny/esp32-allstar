import { api } from "../../../core/api.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { showToast } from "../../../ui/toast.js";
import { listEditor } from "../list-editor.js";

const SEGMENTS = [
  ["f1", "Tone 1 (Hz)", "int"],
  ["f2", "Tone 2 (Hz, 0 = none)", "int"],
  ["ms", "Length (ms)", "int"],
];
const BLANK_SEGMENT = { f1: 880, f2: 0, ms: 80 };

/** "880 Hz 80 ms, gap 40 ms, 660+880 Hz 80 ms" for a folded card's title line. */
export function describeTone(segments) {
  if (!segments?.length) return "None";
  return segments.map(({ f1, f2, ms }) => {
    if (!f1 && !f2) return `gap ${ms} ms`;
    return `${[f1, f2].filter(Boolean).join("+")} Hz ${ms} ms`;
  }).join(", ");
}

/** Courtesy tones: up to four segments for local, link and other-port users. */
export function pageTones(app) {
  const local = listEditor(
    "Courtesy tone: local user", state.config.ct_local, SEGMENTS, BLANK_SEGMENT,
    "Up to 4 segments. A segment with tone 0 is a gap.", "ct_local", { summary: describeTone });

  const link = listEditor(
    "Courtesy tone: link user", state.config.ct_link, SEGMENTS, BLANK_SEGMENT, "", "ct_link", { summary: describeTone });

  const port = listEditor(
    "Courtesy tone: talker on the other port", state.config.ct_port || [], SEGMENTS, BLANK_SEGMENT,
    "Used instead of the link tone after someone on the other radio port, when \"Separate courtesy tone for audio from the other port\" is on, above.", "ct_port",
    { summary: describeTone });

  // Plays the tone as edited (saved or not) on the front-panel speaker only;
  // it is never transmitted.
  const testTone = editor => {
    api("/api/ct_test", { segs: editor.read() })
      .then(() => showToast(state.status?.sys?.panel_spk === false
        ? "Playing. The panel speaker is off, so only a speaker mic will play it."
        : "Playing on the front-panel speaker"))
      .catch(error => showToast(error.message, true));
  };

  for (const editor of [local, link, port]) {
    editor.append(h("div", { class: "row", style: "margin-top:8px" },
      h("button", { class: "b sec", onclick: () => testTone(editor) }, "Test on speaker")));
  }

  app.append(local, link, port);
}
