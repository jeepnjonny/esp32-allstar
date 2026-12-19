import { api, apiText } from "../../../core/api.js";
import { loadCatProfiles } from "../../../core/cat-profiles.js";
import { h } from "../../../core/dom.js";
import {
  PROFILE_FILE_MAX, PROFILE_ID_RE, PROFILE_MAX_CUSTOM,
  byteLength, copiedFrom, copyComment, countProfiles, freeProfileId,
  profileToText, profileVersion, replaceProfile, splitProfiles,
} from "../../../core/profile-text.js";
import { state } from "../../../core/state.js";
import { showToast } from "../../../ui/toast.js";
import { clearDirty, markDirty } from "../dirty.js";

/**
 * Settings > CAT port: the "Radio to control" dropdown, and the Radio profile
 * card under it. The card shows every value of the chosen profile. Built-in
 * profiles are read-only; "Copy" makes a custom profile from one. Custom
 * profiles are blocks of the override file on the node, edited here one at a
 * time, or all at once under "Profile file".
 */
export function addRadioProfiles(body) {
  const row = body.querySelector('[data-row="cat_profile"]');
  if (!row) return;

  const oldInput = row.querySelector('[data-key="cat_profile"]');
  const select = h("select", {
    id: oldInput?.id || "setting-cat_profile",
    "data-key": "cat_profile",
    "data-type": "string",
    "aria-label": "Radio to control",
  });
  const saved = state.config?.cat_profile || "";
  select.append(h("option", { value: "" }, "Off"));
  if (saved) select.append(h("option", { value: saved }, saved));
  select.value = saved;
  if (oldInput) oldInput.replaceWith(select);
  else row.append(select);

  let profiles = [];
  let override = { state: "not_ready", count: 0, errors: [] };
  let fileText = "";        // override text as saved on the node
  let fileLoaded = false;
  let blockSaved = "";      // the shown profile's text before edits
  let shownId = null;
  let busy = false;

  /* ---------- elements ---------- */

  const title = h("div", { class: "profile-title" });
  const note = h("div", { class: "profile-notes" });
  const errorBox = h("div", { role: "alert" });
  const editor = h("textarea", {
    class: "profile-text",
    rows: 14,
    spellcheck: "false",
    autocomplete: "off",
    "aria-label": "Profile settings",
  });
  const baseView = h("pre", { class: "profile-base", hidden: true });

  const copyBtn = h("button", { class: "b sec", type: "button" }, "Copy to a new profile");
  const saveBtn = h("button", { class: "b", type: "button" }, "Save profile");
  const discardBtn = h("button", { class: "b sec", type: "button" }, "Discard edits");
  const deleteBtn = h("button", { class: "b sec", type: "button" }, "Delete profile");
  const baseBtn = h("button", { class: "b sec", type: "button" }, "Show built-in");
  const actions = h("div", { class: "row profile-actions" }, copyBtn, saveBtn, discardBtn, deleteBtn, baseBtn);

  const copyId = h("input", { type: "text", maxlength: 11, "aria-label": "New profile ID", autocomplete: "off" });
  const copyName = h("input", { type: "text", maxlength: 63, "aria-label": "New profile name", autocomplete: "off" });
  const copyOk = h("button", { class: "b", type: "button" }, "Create copy");
  const copyCancel = h("button", { class: "b sec", type: "button" }, "Cancel");
  const copyForm = h("div", { class: "profile-copy", hidden: true },
    h("label", {}, h("span", { class: "muted" }, "ID (a-z, 0-9, _ and -)"), copyId),
    h("label", {}, h("span", { class: "muted" }, "Name"), copyName),
    h("div", { class: "row" }, copyOk, copyCancel));

  const usage = h("div", { class: "muted profile-usage" });

  // the whole file: import, export and hand editing of every custom profile
  const fileStatus = h("div", { class: "muted", role: "status" });
  const fileErrors = h("div");
  const fileArea = h("textarea", {
    class: "profile-text",
    rows: 12,
    spellcheck: "false",
    autocomplete: "off",
    "aria-label": "Profile file text",
    placeholder: "# No custom profiles yet. Copy a built-in profile above, or paste profile blocks here.",
  });
  const fileInput = h("input", { type: "file", accept: ".txt,text/plain", hidden: true });
  const fileSave = h("button", { class: "b", type: "button" }, "Save file");
  const fileUpload = h("button", { class: "b sec", type: "button" }, "Upload .txt");
  const fileDownload = h("button", { class: "b sec", type: "button" }, "Download");
  const fileReset = h("button", { class: "b sec", type: "button" }, "Delete all custom profiles");
  const fileFold = h("details", { class: "profile-file" },
    h("summary", {}, "Profile file (all custom profiles: import, export, edit by hand)"),
    fileStatus, fileErrors, fileArea,
    h("div", { class: "row profile-actions" }, fileSave, fileUpload, fileDownload, fileReset, fileInput));

  /* ---------- helpers ---------- */

  const byId = id => profiles.find(profile => profile.id === id) || null;
  const blockOf = id => splitProfiles(fileText).blocks.find(block => block.id === id) || null;
  const customCount = () => countProfiles(fileText);
  const blockDirty = () => !editor.readOnly && editor.value !== blockSaved;
  const fileDirty = () => fileLoaded && fileArea.value !== fileText;
  const storageReady = () => override.state !== "not_ready" && fileLoaded;

  /** The built-in a custom profile replaces or was copied from. */
  const builtinFor = (profile, block) => {
    if (profile.base) return profile.base;
    const from = copiedFrom(block?.text);
    if (!from) return null;
    const source = byId(from.id);
    return source?.source === "builtin" ? source : source?.base || null;
  };

  const errorLine = (error, offset = 0, lines = 0) => {
    let where = "";
    if (error.line && offset && error.line >= offset && error.line < offset + lines) where = `Line ${error.line - offset + 1}: `;
    else if (error.line) where = `File line ${error.line}: `;
    return h("div", { class: "err" }, where + error.message);
  };

  const syncDirty = () => {
    if (blockDirty() || fileDirty()) markDirty("profiles");
    else clearDirty("profiles");
  };

  const drawUsage = () => {
    const bytes = byteLength(fileText);
    usage.replaceChildren(
      `Custom profiles: ${customCount()} of ${PROFILE_MAX_CUSTOM}, ${bytes} of ${PROFILE_FILE_MAX} bytes. `,
      h("a", { href: "/help#build-a-radio-profile", target: "_blank", rel: "noopener" }, "How to build a profile"));
  };

  const drawFileStatus = (rejected = null) => {
    fileErrors.replaceChildren();
    const view = rejected ? { state: "error", errors: rejected } : override;
    fileStatus.className = view.state === "error" ? "err" : view.state === "active" ? "okt" : "muted";
    if (view.state === "error") {
      fileStatus.textContent = rejected ? "Not saved: fix these lines" : "The file was rejected at startup; built-in profiles are active";
      fileErrors.append(...(view.errors || []).map(error => errorLine(error)));
    } else if (view.state === "active") {
      fileStatus.textContent = `Active: ${view.count} custom profile${view.count === 1 ? "" : "s"}`;
    } else if (view.state === "not_ready") {
      fileStatus.textContent = "Storage is not ready yet (first boot can take a minute or two).";
    } else {
      fileStatus.textContent = "No custom profiles.";
    }
  };

  const setBusy = value => {
    busy = value;
    draw();
  };

  /* ---------- the profile shown for the dropdown ---------- */

  function draw() {
    const id = select.value;
    const profile = byId(id);
    const block = profile?.source === "file" ? blockOf(id) : null;
    const custom = !!block;
    const fileEditing = fileDirty();

    if (id !== shownId) {
      shownId = id;
      errorBox.replaceChildren();
      baseView.hidden = true;
      copyForm.hidden = true;
      editor.value = !profile ? "" : custom ? block.text.replace(/\s*$/, "\n") : profileToText(profile);
      blockSaved = editor.value;
    }

    title.replaceChildren();
    note.replaceChildren();
    const noteLine = (cls, ...text) => note.append(h("div", { class: cls }, ...text));

    if (!id) {
      title.append(h("span", { class: "muted" }, "Radio control is off. Choose a radio above to see its profile."));
    } else if (!profile) {
      title.append(h("span", { class: "err" }, `Profile "${id}" is missing. Choose another radio, or add it in the profile file.`));
    } else {
      title.append(h("b", {}, profile.label), " ",
        h("span", { class: "ind" }, profile.id),
        h("span", { class: custom ? (profile.base ? "ind warn" : "ind on") : "ind" },
          custom ? (profile.base ? "Custom, replaces built-in" : "Custom") : "Built-in, read-only"));
    }

    const base = profile && custom ? builtinFor(profile, block) : null;
    if (base) {
      const from = copiedFrom(block.text);
      if (from && from.version !== profileVersion(base)) {
        noteLine("warnt", `The built-in ${base.label} profile changed in a firmware update after this copy was made. `
          + "Compare it with Show built-in and copy any fixes you want.");
      }
      if (profile.base) noteLine("muted", "Delete this profile to go back to the built-in one.");
      baseView.textContent = profileToText(base);
    }
    if (profile && !custom && profile.source === "file") {
      noteLine("muted", "This profile comes from the profile file below.");
    }
    if (override.state === "error") noteLine("err", "The profile file was rejected at startup; see Profile file below.");
    if (profile && /xiegu/i.test(profile.label) && !profile.label.startsWith("Xiegu")) {
      noteLine("warnt", "Start a Xiegu profile's name with \"Xiegu\" (capital X) or mode changes fail.");
    }

    editor.hidden = !profile;
    editor.readOnly = !custom || fileEditing || busy;
    actions.hidden = !profile;
    copyBtn.hidden = !profile || custom;
    copyBtn.disabled = busy || !storageReady();
    saveBtn.hidden = discardBtn.hidden = deleteBtn.hidden = !custom;
    saveBtn.disabled = busy || fileEditing || !blockDirty();
    discardBtn.disabled = busy || !blockDirty();
    deleteBtn.disabled = busy || fileEditing;
    baseBtn.hidden = !base;
    baseBtn.textContent = baseView.hidden ? "Show built-in" : "Hide built-in";
    if (!base) baseView.hidden = true;
    if (custom && fileEditing) noteLine("muted", "Save or undo the profile file edits below before you edit here.");

    fileArea.readOnly = busy || !fileLoaded || blockDirty();
    fileSave.disabled = busy || !fileDirty();
    for (const button of [fileUpload, fileReset]) button.disabled = busy || !storageReady() || blockDirty();
    fileDownload.disabled = busy || !fileLoaded;
    drawUsage();
  }

  /* ---------- loading ---------- */

  const fillSelect = () => {
    const chosen = select.value;
    select.replaceChildren(h("option", { value: "" }, "Off"));
    const builtins = profiles.filter(profile => profile.source === "builtin");
    const custom = profiles.filter(profile => profile.source === "file");
    const option = profile => h("option", { value: profile.id }, profile.label);
    if (custom.length) select.append(h("optgroup", { label: "Custom" }, ...custom.map(option)));
    select.append(h("optgroup", { label: "Built-in" }, ...builtins.map(option)));
    if (chosen && !byId(chosen)) select.append(h("option", { value: chosen }, `${chosen} (missing)`));
    select.value = chosen;
  };

  const loadProfiles = async () => {
    try {
      const data = await loadCatProfiles(true);
      profiles = data.profiles;
      override = data.override || override;
      fillSelect();
      drawFileStatus();
      return true;
    } catch (error) {
      title.replaceChildren(h("span", { class: "err" }, "Could not load the profiles: " + error.message));
      return false;
    }
  };

  const loadFile = async () => {
    try {
      fileText = await apiText("/api/cat/profiles/file");
      fileArea.value = fileText;
      fileLoaded = true;
    } catch (error) {
      // Stay unloaded: an empty editor must not be saved over a file we could not read.
      showToast("Could not read the profile file: " + error.message, true);
    }
  };

  /* ---------- saving ---------- */

  /** Send the whole file. On line errors, show them and return them. */
  const sendFile = async (text, { offset = 0, lines = 0, box = errorBox } = {}) => {
    if (byteLength(text) > PROFILE_FILE_MAX) {
      box.replaceChildren(h("div", { class: "err" }, `The profile file would be ${byteLength(text)} bytes; the limit is ${PROFILE_FILE_MAX}.`));
      return false;
    }
    try {
      if (text.trim()) await api("/api/cat/profiles/file", { text });
      else await api("/api/cat/profiles/clear", {});
      fileText = text.trim() ? text : "";
      fileArea.value = fileText;
      box.replaceChildren();
      await loadProfiles();
      return true;
    } catch (error) {
      const errors = error.data?.errors;
      if (Array.isArray(errors) && errors.length) {
        box.replaceChildren(...errors.map(item => errorLine(item, offset, lines)));
        showToast("Not saved: see the line errors", true);
      } else {
        box.replaceChildren(h("div", { class: "err" }, error.message));
        showToast(error.message, true);
      }
      return false;
    }
  };

  /** Point the dropdown at another profile and show the settings save bar. */
  const chooseProfile = id => {
    select.value = id;
    select.dispatchEvent(new Event("change", { bubbles: true }));
  };

  const saveBlock = async () => {
    const id = shownId;
    const text = editor.value;
    const inside = splitProfiles(text);
    if (inside.blocks.length !== 1 || inside.head.trim()) {
      errorBox.replaceChildren(h("div", { class: "err" }, "Keep exactly one profile here, starting with its \"profile <id>\" line. Use the profile file below for more."));
      return false;
    }
    const newId = inside.blocks[0].id;
    if (newId !== id && blockOf(newId)) {
      errorBox.replaceChildren(h("div", { class: "err" }, `Another custom profile already uses the ID ${newId}.`));
      return false;
    }
    const next = replaceProfile(fileText, id, text);
    setBusy(true);
    const ok = await sendFile(next.text, { offset: next.line, lines: text.split("\n").length });
    if (ok) {
      blockSaved = text;
      shownId = null;  // reload the editor from the saved file
      if (newId !== id) {
        chooseProfile(newId);
        showToast(`Saved as ${newId}. Save the settings to keep it as the radio.`);
      } else {
        showToast("Profile saved");
      }
    }
    setBusy(false);
    syncDirty();
    return ok;
  };

  const saveWholeFile = async () => {
    setBusy(true);
    const ok = await sendFile(fileArea.value, { box: fileErrors });
    if (ok) {
      shownId = null;
      showToast("Profile file saved");
      drawFileStatus();
    } else if (!fileErrors.childElementCount) {
      drawFileStatus();
    } else {
      fileStatus.className = "err";
      fileStatus.textContent = "Not saved: fix these lines";
    }
    setBusy(false);
    syncDirty();
    return ok;
  };

  /* ---------- events ---------- */

  select.addEventListener("change", () => {
    if (blockDirty() && !confirm("Discard your edits to this profile?")) {
      select.value = shownId || "";
      return;
    }
    draw();
    syncDirty();
  });

  editor.addEventListener("input", () => {
    errorBox.replaceChildren();
    draw();
    syncDirty();
  });

  copyBtn.addEventListener("click", () => {
    const profile = byId(shownId);
    if (!profile) return;
    const taken = new Set(profiles.map(item => item.id));
    copyId.value = freeProfileId(profile.id, taken);
    copyName.value = `${profile.label} (custom)`.slice(0, 63);
    copyForm.hidden = false;
    copyId.focus();
  });
  copyCancel.addEventListener("click", () => { copyForm.hidden = true; });

  copyOk.addEventListener("click", async () => {
    const source = byId(shownId);
    const id = copyId.value.trim();
    const label = copyName.value.trim();
    const fail = message => errorBox.replaceChildren(h("div", { class: "err" }, message));
    if (!source) return;
    if (!PROFILE_ID_RE.test(id)) return fail("The ID is 1 to 11 characters: a-z, 0-9, _ and -.");
    if (blockOf(id)) return fail(`A custom profile already uses the ID ${id}.`);
    if (!label) return fail("Give the copy a name.");
    if (customCount() >= PROFILE_MAX_CUSTOM) return fail(`The node holds up to ${PROFILE_MAX_CUSTOM} custom profiles. Delete one first.`);
    const base = source.source === "builtin" ? source : source.base;
    const block = profileToText(source, { id, label, comment: base ? copyComment(base) : "" });
    setBusy(true);
    const ok = await sendFile(replaceProfile(fileText, null, block).text);
    setBusy(false);
    if (ok) {
      copyForm.hidden = true;
      chooseProfile(id);
      showToast(`Copy saved as ${id}. Edit it below; save the settings to use it for the radio.`);
    }
  });

  saveBtn.addEventListener("click", () => saveBlock());
  discardBtn.addEventListener("click", () => {
    editor.value = blockSaved;
    errorBox.replaceChildren();
    draw();
    syncDirty();
  });

  deleteBtn.addEventListener("click", async () => {
    const profile = byId(shownId);
    if (!profile) return;
    const inUse = (state.config?.cat_profile || "") === profile.id;
    const back = profile.base ? " The built-in profile with this ID comes back." : "";
    const warn = inUse && !profile.base ? " It is the saved radio, so radio control stops until you choose another." : "";
    if (!confirm(`Delete the custom profile ${profile.label} (${profile.id})?${back}${warn}`)) return;
    setBusy(true);
    const ok = await sendFile(replaceProfile(fileText, profile.id, "").text);
    if (ok) {
      shownId = null;
      showToast("Profile deleted");
    }
    setBusy(false);
    syncDirty();
  });

  baseBtn.addEventListener("click", () => {
    baseView.hidden = !baseView.hidden;
    draw();
  });

  fileArea.addEventListener("input", () => {
    drawFileStatus();
    draw();
    syncDirty();
  });
  fileSave.addEventListener("click", () => saveWholeFile());
  fileUpload.addEventListener("click", () => fileInput.click());
  fileInput.addEventListener("change", async () => {
    const file = fileInput.files?.[0];
    fileInput.value = "";
    if (!file) return;
    if (file.size > PROFILE_FILE_MAX) {
      showToast(`File is larger than ${PROFILE_FILE_MAX} bytes`, true);
      return;
    }
    try {
      fileArea.value = await file.text();
      fileFold.open = true;
      drawFileStatus();
      draw();
      syncDirty();
      showToast("File loaded. Choose Save file to store it.");
    } catch (error) {
      showToast(error.message, true);
    }
  });

  fileDownload.addEventListener("click", () => {
    const url = URL.createObjectURL(new Blob([fileText], { type: "text/plain" }));
    const link = h("a", { href: url, download: "radio-profiles.txt" });
    document.body.append(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });

  fileReset.addEventListener("click", async () => {
    if (!confirm("Delete every custom profile and use only the built-in profiles?")) return;
    setBusy(true);
    const ok = await sendFile("", { box: fileErrors });
    if (ok) {
      shownId = null;
      showToast("Using the built-in profiles");
    }
    setBusy(false);
    syncDirty();
  });

  /* ---------- the card ---------- */

  // data-non-field: edits here are not config settings; the card saves itself.
  const card = h("div", { class: "card", "data-saver": "profiles", "data-non-field": true },
    h("h2", {}, "Radio profile"),
    title, note, editor, baseView, errorBox, actions, copyForm, usage, fileFold);

  card.save = async () => {
    if (blockDirty()) return saveBlock();
    if (fileDirty()) return saveWholeFile();
    return true;
  };

  const serialCard = row.closest(".card");
  if (serialCard) serialCard.after(card);
  else body.append(card);

  busy = true;
  draw();
  Promise.all([loadProfiles(), loadFile()]).finally(() => {
    busy = false;
    shownId = null;
    draw();
    syncDirty();
  });
}
