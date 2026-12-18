import { api, apiText } from "../../../core/api.js";
import { loadCatProfiles } from "../../../core/cat-profiles.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { showToast } from "../../../ui/toast.js";
import { clearDirty, markDirty } from "../dirty.js";

/**
 * Settings > CAT port: the "Radio to control" dropdown is filled from the
 * active profile list, and the Radio profiles card edits the override file.
 * The dropdown is a normal config setting and saves with the Save button;
 * the file saves through its own button or the section Save button.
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
  let rejected = [];
  let savedText = "";
  let loaded = false;

  const statusLine = h("div", { class: "muted", role: "status" });
  const errorBox = h("div");
  const textarea = h("textarea", {
    class: "profile-text",
    rows: 12,
    spellcheck: "false",
    autocomplete: "off",
    disabled: true,
    "aria-label": "Override file text",
    "data-non-field": true,
    placeholder: "# Plain text override, up to 4096 bytes.\n# profile myradio\n# name = My radio\n# proto = kenwood\n# caps = ssb, power\n# max_w = 100\n# band = 14-14.35",
  });
  const fileInput = h("input", { type: "file", accept: ".txt,text/plain", hidden: true, "data-non-field": true });
  const saveBtn = h("button", { class: "b", type: "button" }, "Save");
  const uploadBtn = h("button", { class: "b sec", type: "button" }, "Upload .txt");
  const downloadBtn = h("button", { class: "b sec", type: "button" }, "Download");
  const resetBtn = h("button", { class: "b sec", type: "button" }, "Reset to built-in");

  const setBusy = busy => {
    saveBtn.disabled = busy;
    uploadBtn.disabled = busy;
    downloadBtn.disabled = busy;
    resetBtn.disabled = busy;
    textarea.disabled = busy || !loaded;
  };

  const syncDirty = () => {
    if (!loaded) return;
    if (textarea.value === savedText) clearDirty("profiles");
    else markDirty("profiles");
  };

  const errorLine = error => h("div", { class: "err" },
    error.line ? `Line ${error.line}: ${error.message}` : error.message);

  const drawStatus = () => {
    errorBox.replaceChildren();
    statusLine.className = "muted";
    const view = rejected.length ? { state: "error", errors: rejected } : (override || {});
    if (view.state === "active") {
      statusLine.className = "okt";
      statusLine.textContent = `Override active: ${view.count} profile${view.count === 1 ? "" : "s"}`;
    } else if (view.state === "error") {
      statusLine.className = "err";
      statusLine.textContent = "Override rejected";
      errorBox.append(...(view.errors || []).map(errorLine));
    } else if (view.state === "not_ready") {
      statusLine.textContent = "Storage is not ready yet; built-in profiles are active.";
    } else {
      statusLine.textContent = "Built-in profiles";
    }
  };

  const fillSelect = () => {
    const chosen = select.value;
    select.replaceChildren(h("option", { value: "" }, "Off"));
    for (const profile of profiles) {
      const tag = profile.source === "file" ? " (file)" : "";
      select.append(h("option", { value: profile.id }, `${profile.label} (${profile.id})${tag}`));
    }
    if (chosen && !profiles.some(profile => profile.id === chosen)) {
      select.append(h("option", { value: chosen }, `${chosen} (saved profile is missing)`));
    }
    select.value = chosen;
  };

  const loadProfiles = async () => {
    try {
      const data = await loadCatProfiles(true);
      profiles = data.profiles;
      override = data.override;
      fillSelect();
      drawStatus();
      return true;
    } catch (error) {
      statusLine.className = "err";
      statusLine.textContent = "Could not load profiles: " + error.message;
      return false;
    }
  };

  const loadFile = async () => {
    try {
      textarea.value = await apiText("/api/cat/profiles/file");
      savedText = textarea.value;
      loaded = true;
    } catch (error) {
      // Stay unloaded: an empty editor must not be saved over a file we could not read.
      showToast("Could not read the profile file: " + error.message, true);
    }
  };

  const saveFile = async () => {
    if (!loaded) {
      showToast("The profile file has not loaded; reload the page", true);
      return false;
    }
    if (textarea.value === savedText) {
      clearDirty("profiles");
      return true;
    }
    setBusy(true);
    try {
      const result = await api("/api/cat/profiles/file", { text: textarea.value });
      savedText = textarea.value;
      rejected = [];
      clearDirty("profiles");
      showToast(`Saved: ${result.profiles} profile${result.profiles === 1 ? "" : "s"}`);
      await loadProfiles();
      return true;
    } catch (error) {
      const errors = error.data?.errors;
      if (Array.isArray(errors) && errors.length) {
        rejected = errors;
        drawStatus();
        showToast("Profile file rejected; check the line errors", true);
      } else {
        showToast(error.message, true);
      }
      return false;
    } finally {
      setBusy(false);
    }
  };

  saveBtn.addEventListener("click", () => saveFile());
  uploadBtn.addEventListener("click", () => fileInput.click());
  fileInput.addEventListener("change", async () => {
    const file = fileInput.files?.[0];
    fileInput.value = "";
    if (!file) return;
    if (file.size > 4096) {
      showToast("File is larger than 4096 bytes", true);
      return;
    }
    try {
      textarea.value = await file.text();
      rejected = [];
      drawStatus();
      syncDirty();
      showToast("File loaded. Choose Save to store it.");
    } catch (error) {
      showToast(error.message, true);
    }
  });

  downloadBtn.addEventListener("click", async () => {
    try {
      const text = await apiText("/api/cat/profiles/file");
      const url = URL.createObjectURL(new Blob([text], { type: "text/plain" }));
      const link = h("a", { href: url, download: "radio-profiles.txt" });
      document.body.append(link);
      link.click();
      link.remove();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    } catch (error) {
      showToast(error.message, true);
    }
  });

  resetBtn.addEventListener("click", async () => {
    if (!confirm("Delete the override file and return to the built-in profiles?")) return;
    setBusy(true);
    try {
      await api("/api/cat/profiles/clear", {});
      rejected = [];
      textarea.value = "";
      savedText = "";
      clearDirty("profiles");
      showToast("Using built-in profiles");
      await loadProfiles();
    } catch (error) {
      showToast(error.message, true);
    } finally {
      setBusy(false);
    }
  });

  textarea.addEventListener("input", () => {
    if (rejected.length) {
      rejected = [];
      drawStatus();
    }
    syncDirty();
  });

  const card = h("div", { class: "card", "data-saver": "profiles" },
    h("h2", {}, "Radio profiles"),
    h("p", { class: "muted" },
      "Choose the radio above from the active profile list, or add and replace profiles with an override file. "
      + "A rejected file keeps the old profiles active."),
    statusLine,
    errorBox,
    textarea,
    h("div", { class: "row profile-actions" }, saveBtn, uploadBtn, downloadBtn, resetBtn, fileInput),
    h("p", { class: "muted profile-note" },
      "Plain text, up to 4096 bytes. One profile block per radio; the format is in the radio control how-to guide."));

  card.save = saveFile;

  const serialCard = row.closest(".card");
  if (serialCard) serialCard.after(card);
  else body.append(card);

  setBusy(true);
  Promise.all([loadProfiles(), loadFile()]).finally(() => {
    setBusy(false);
    syncDirty();
  });
}
