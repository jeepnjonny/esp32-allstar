import { api } from "../../../core/api.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { fileToMuLaw } from "../../../features/audio-ulaw.js";
import { showToast } from "../../../ui/toast.js";

const BYTES_PER_MB = 1048576;

/**
 * Announcements and voice:
 *  - the word pack that turns text into speech
 *  - the voice ID recording
 *  - short per-node names
 *
 * Recordings are converted in the browser to the node's own format.
 */
export function pageVoice(app) {
  const packCard = h("div", { class: "card" }, h("h2", {}, "Word pack"));
  const idCard = h("div", { class: "card" }, h("h2", {}, "Voice ID recording"));
  const namesCard = h("div", { class: "card" }, h("h2", {}, "Node names"));
  app.append(packCard, idCard, namesCard);

  const fail = error => showToast(error.message, true);
  const megabytes = bytes => (bytes / BYTES_PER_MB).toFixed(2) + " MB";
  const fileInput = accept => h("input", { type: "file", accept, "data-non-field": true });

  const test = (what, node) => api("/api/voice/test", { what, node })
    .then(() => showToast("Playing on the front-panel speaker"))
    .catch(fail);

  const remove = (what, question) => {
    if (!confirm(question)) return;
    api("/api/voice/delete", { what }).then(draw).catch(fail);
  };

  const upload = async (what, data, button) => {
    button.disabled = true;
    const label = button.textContent;
    button.textContent = "Uploading...";
    try {
      draw(await api("/api/voice/upload?what=" + encodeURIComponent(what), data, true));
      showToast("Saved");
    } catch (error) {
      fail(error);
    } finally {
      button.disabled = false;
      button.textContent = label;
    }
  };

  const draw = voice => {
    if (!voice.mounted) {
      const message = voice.formatting
        ? "The storage area is being prepared for first use. This takes a minute or two; reload the page then."
        : "The storage area is not available.";
      for (const card of [packCard, idCard, namesCard]) {
        card.replaceChildren(card.firstChild, h("p", { class: "muted" }, message));
      }
      return;
    }

    /* ----- word pack ----- */
    const pack = voice.pack;
    const packFile = fileInput(".pak");
    const packUpload = h("button", {
      class: "b sec",
      onclick: () => {
        const file = packFile.files[0];
        if (!file) return showToast("Choose words.pak first", true);
        file.arrayBuffer().then(buffer => upload("pack", buffer, packUpload));
      },
    }, "Upload");

    packCard.replaceChildren(packCard.firstChild,
      h("p", {}, pack
        ? `Loaded: ${pack.words} words, ${megabytes(pack.bytes)}. `
        : "No word pack yet, so announcements are in CW. ",
        state.config.telem_voice == 1 ? (pack ? "Announcements are spoken." : "") : "Announce in is set to CW above."),
      h("p", { class: "muted" },
        "Get words.pak from the latest release on ",
        h("a", { href: "https://github.com/jeepnjonny/esp32-allstar/releases/latest", target: "_blank", rel: "noopener" }, "GitHub"),
        ", or build it with tools/voice/build_word_pack.py. It holds Asterisk's and AllStarLink's own recordings, so the node sounds like any AllStarLink node."),
      h("div", { class: "row", "data-non-field": true },
        h("div", {}, packFile),
        packUpload,
        pack ? h("button", { class: "b sec", onclick: () => test("time") }, "Hear the time") : "",
        pack ? h("button", {
          class: "b sec",
          onclick: () => remove("pack", "Delete the word pack? Announcements go back to CW."),
        }, "Delete") : ""),
      pack && pack.credits
        ? h("details", { class: "adv" },
          h("summary", {}, "Credits and licenses"),
          h("pre", { style: "white-space:pre-wrap" }, pack.credits))
        : "",
      h("p", { class: "muted" }, `Storage: ${megabytes(voice.used)} of ${megabytes(voice.total)} used.`));

    /* ----- voice ID recording ----- */
    const idFile = fileInput("audio/*");
    const idUpload = h("button", {
      class: "b sec",
      onclick: () => {
        const file = idFile.files[0];
        if (!file) return showToast("Choose a recording first", true);
        fileToMuLaw(file, 30).then(bytes => upload("id", bytes, idUpload)).catch(fail);
      },
    }, "Upload");

    idCard.replaceChildren(idCard.firstChild,
      h("p", {}, voice.id_seconds ? `Recorded: ${voice.id_seconds} s. ` : "None yet. ",
        state.config.id_voice ? "Voice ID is on." : "Turn on Voice ID above to use it."),
      h("p", { class: "muted" }, "Any audio file (WAV, MP3, M4A...) up to 30 seconds, for example \"This is N0CALL repeater\". It must include your callsign."),
      h("div", { class: "row", "data-non-field": true },
        h("div", {}, idFile),
        idUpload,
        voice.id_seconds ? h("button", { class: "b sec", onclick: () => test("id") }, "Play on speaker") : "",
        voice.id_seconds ? h("button", {
          class: "b sec",
          onclick: () => remove("id", "Delete the voice ID recording? The ID goes back to CW."),
        }, "Delete") : ""));

    /* ----- node names ----- */
    const nodeInput = h("input", {
      type: "text",
      inputmode: "numeric",
      placeholder: "node number",
      "aria-label": "Node number",
      "data-non-field": true,
      size: 8,
    });
    const nameFile = fileInput("audio/*");
    const nameUpload = h("button", {
      class: "b sec",
      onclick: () => {
        const node = nodeInput.value.trim();
        const file = nameFile.files[0];
        if (!/^\d{1,7}$/.test(node)) return showToast("Enter a node number", true);
        if (!file) return showToast("Choose a recording", true);
        fileToMuLaw(file, 10)
          .then(bytes => upload("node/" + node, bytes, nameUpload))
          .catch(fail);
      },
    }, "Upload");

    namesCard.replaceChildren(namesCard.firstChild,
      h("p", { class: "muted" }, "Said instead of \"node\" and the digits, like AllStarLink's nodenames folder: for example \"the Denver hub\" for 2345. Up to 10 seconds each."),
      ...(voice.names && voice.names.length
        ? voice.names.map(node => h("div", {
          class: "row",
          "data-non-field": true,
          style: "align-items:center;margin-bottom:6px",
        },
        h("span", { style: "min-width:70px" }, node),
        h("button", { class: "b sec", onclick: () => test("node", node) }, "Play"),
        h("button", { class: "b sec", onclick: () => remove("node/" + node, `Delete the name for ${node}?`) }, "Delete")))
        : [h("p", {}, "None yet.")]),
      h("div", { class: "row", "data-non-field": true, style: "margin-top:8px" },
        h("div", {}, nodeInput), h("div", {}, nameFile), nameUpload));
  };

  api("/api/voice").then(draw).catch(error => packCard.append(h("p", { class: "err" }, error.message)));
}
