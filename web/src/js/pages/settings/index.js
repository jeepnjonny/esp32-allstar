import { h } from "../../core/dom.js";
import { renderApp } from "../../core/commands.js";
import { state } from "../../core/state.js";
import { showToast } from "../../ui/toast.js";
import { applyVisibility, fieldRow, readInputs, validateCard } from "./fields.js";
import { clearDirty, confirmLeave, markDirty } from "./dirty.js";
import { saveConfig } from "./save.js";
import { saveSecret, secretRow } from "./secrets.js";
import {
  ADVANCED_KEYS, GROUP_TITLES, HINTS, KEY_SECTIONS, SETTINGS_SECTIONS,
  displayFields, sectionOf, VISIBILITY,
} from "./schema.js";
import { addCatDetect } from "./sections/cat-detect.js";
import { addRadioProfiles } from "./sections/radio-profiles.js";
import { pagePeers } from "./sections/peers.js";
import { pageTones } from "./sections/tones.js";
import { pageVoice } from "./sections/voice.js";
import { pageDtmf } from "./sections/commands.js";
import { pageScheduler } from "./sections/scheduler.js";

const isNarrow = () => matchMedia("(max-width:600px)").matches;

/**
 * Settings, built from /api/schema.
 *
 * Desktop shows a section list beside the open section; a phone shows the
 * list first and then one section, with a back link. Search matches every
 * section at once.
 */
export function pageSettings(app) {
  const sections = sectionList();
  const search = h("input", {
    type: "search",
    placeholder: "Search settings",
    "aria-label": "Search settings",
    value: state.query || "",
  });

  if (!state.section && !isNarrow()) state.section = sections[0][0];

  const body = h("div", { class: "secbody" });
  const saveBar = h("div", { class: "savebar", id: "savebar", hidden: !state.dirty },
    h("span", {}, "Unsaved changes"),
    h("button", { class: "b sec", onclick: () => { clearDirty(); show(); } }, "Discard"),
    h("button", { class: "b", onclick: () => saveSection(body) }, "Save"));

  const sidebar = h("div", { class: "side", role: "navigation", "aria-label": "Settings sections" },
    search,
    ...sections.map(([id, label]) => h("button", {
      "data-section": id,
      onclick: () => {
        if (!confirmLeave()) return;
        state.section = id;
        state.query = "";
        search.value = "";
        show();
        scrollTo(0, 0);
      },
    }, label)));

  const layout = h("div", { class: "setwrap" }, sidebar, h("div", {}, body, saveBar));

  const show = () => {
    const query = (state.query || "").toLowerCase();
    body.replaceChildren();
    saveBar.hidden = !state.dirty;

    // Phones hide the list once a section or a search is open.
    layout.classList.toggle("in", !!(state.section || query));
    layout.classList.toggle("q", !!query);

    sidebar.querySelectorAll("[data-section]").forEach(button => {
      const isOn = !query && button.dataset.section === state.section;
      button.classList.toggle("on", isOn);
      if (isOn) button.setAttribute("aria-current", "page");
      else button.removeAttribute("aria-current");
    });

    if (query) showSearchResults(body, query, sections);
    else if (state.section) showSection(body, sections, show);

    applyVisibility();
  };

  search.oninput = () => {
    if (!confirmLeave()) {
      search.value = state.query || "";
      return;
    }
    state.query = search.value.trim();
    show();
  };

  // Any edit in a section shows the save bar. File inputs and the small
  // extras below the cards keep their own handling.
  const onEdit = event => {
    if (event.target.closest("[data-non-field]")) return;
    markDirty();
    applyVisibility();
  };
  body.addEventListener("input", onEdit);
  body.addEventListener("change", onEdit);

  app.append(layout);
  show();
}

/** Open Settings at one section, used by the dashboard's "Edit buttons" link. */
export function openSettings(section) {
  if (!confirmLeave()) return;
  state.page = "settings";
  state.section = section;
  state.query = "";
  renderApp();
}

/** Every section a schema field can land in, plus Other when needed. */
function sectionList() {
  const hasOther = state.schema.some(field => sectionOf(field) === "other");
  return hasOther ? [...SETTINGS_SECTIONS, ["other", "Other"]] : SETTINGS_SECTIONS;
}

function showSearchResults(body, query, sections) {
  const hits = displayFields(state.schema).filter(field =>
    sectionOf(field)
    && (field.label + " " + (HINTS[field.key] || "")).toLowerCase().includes(query)
    // Leave out settings hidden by another choice.
    && !(VISIBILITY[field.key] && !VISIBILITY[field.key](state.config)));

  const card = h("div", { class: "card" },
    h("h2", {}, hits.length ? `${hits.length} matching settings` : "No settings match"));

  let lastSection;
  for (const field of hits) {
    const sectionName = sections.find(([id]) => id === sectionOf(field))[1];
    if (sectionName !== lastSection) card.append(h("div", { class: "sub-h" }, sectionName));
    lastSection = sectionName;
    card.append(fieldRow(field, state.config[field.key]));
  }

  body.append(card);
}

function showSection(body, sections, show) {
  const [id, title] = sections.find(([sectionId]) => sectionId === state.section) || sections[0];

  if (isNarrow()) {
    body.append(h("button", {
      class: "crumb",
      onclick: () => {
        if (!confirmLeave()) return;
        state.section = null;
        show();
      },
    }, "‹ All settings"));
  }

  if (state.config.net_mode === 1 && (id === "allstar" || id === "access")) {
    body.append(h("div", { class: "card" },
      h("b", {}, "AREDN mode: "),
      "registration and DNS lookups are off. Nodes connect only through the static peer table in Peers and access."));
  }

  const cards = sectionCards(id, title);
  body.append(...cards);

  // The node password lives beside the node number, though it is not in the schema.
  if (id === "allstar" && cards[0]) {
    const nodeRow = cards[0].querySelector('[data-row="node"]');
    cards[0].insertBefore(
      secretRow("Node password", "node_pass", state.config.secrets_set.node_pass,
        "From the AllStarLink portal. Used for registration."),
      nodeRow ? nodeRow.nextSibling : null);
  }

  if (id === "tones") pageTones(body);
  if (id === "voice") pageVoice(body);
  if (id === "dtmf") pageDtmf(body);
  if (id === "sched") pageScheduler(body);
  if (id === "access") pagePeers(body);
  if (id === "serial") {
    addCatDetect(body);
    addRadioProfiles(body);
  }
}

/**
 * One card per schema group in the section. Settings that were moved into
 * this section from another group join the first card.
 */
function sectionCards(section, title) {
  const byGroup = new Map([["", []]]);

  for (const field of displayFields(state.schema)) {
    if (sectionOf(field) !== section) continue;
    const group = KEY_SECTIONS[field.key] ? "" : field.group;
    if (!byGroup.has(group)) byGroup.set(group, []);
    byGroup.get(group).push(field);
  }

  const groups = [...byGroup.keys()].filter(group => group);
  const cards = [];

  if (!groups.length && byGroup.get("").length) cards.push(fieldCard(title, byGroup.get("")));

  groups.forEach((group, index) => cards.push(fieldCard(
    index ? GROUP_TITLES[group] || group : title,
    index ? byGroup.get(group) : [...byGroup.get(group), ...byGroup.get("")],
  )));

  return cards;
}

function fieldCard(title, fields) {
  const advanced = fields.filter(field => ADVANCED_KEYS.includes(field.key));

  return h("div", { class: "card" },
    h("h2", {}, title),
    ...fields
      .filter(field => !ADVANCED_KEYS.includes(field.key))
      .map(field => fieldRow(field, state.config[field.key])),
    advanced.length
      ? h("details", { class: "adv" },
        h("summary"),
        ...advanced.map(field => fieldRow(field, state.config[field.key])))
      : "");
}

/**
 * Lists that are not part of the config (the scheduler) save themselves
 * through their own API. True when all saved.
 */
async function saveLists(body) {
  for (const editor of body.querySelectorAll("[data-saver]")) {
    if (!await editor.save()) return false;
  }
  return true;
}

/**
 * Save the open section: its settings, any list it holds, and any password
 * typed in it.
 */
async function saveSection(body) {
  if (!validateCard(body)) return;

  try {
    for (const input of body.querySelectorAll("input[data-secret]")) await saveSecret(input);
  } catch (error) {
    showToast(error.message, true);
    return;
  }

  const patch = readInputs(body);
  body.querySelectorAll("[data-list]").forEach(editor => {
    patch[editor.dataset.list] = editor.read();
  });

  if (await saveConfig(patch, body) && await saveLists(body)) {
    clearDirty();
    renderApp();
  }
}
