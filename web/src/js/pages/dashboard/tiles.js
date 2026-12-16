import { api } from "../../core/api.js";
import { h } from "../../core/dom.js";
import { state } from "../../core/state.js";
import { connectNode } from "../../features/connect-node.js";
import { recentConnects, rememberConnect, forgetConnects } from "../../features/connect-recent.js";
import { nodeLabel } from "../../features/peer-names.js";
import { recentCommands, rememberCommand } from "../../features/dtmf-recent.js";
import { meter } from "../../ui/meter.js";
import { showToast } from "../../ui/toast.js";
import { buildRadioControl } from "./radio-control.js";
import { buildScheduler } from "./sched-tile.js";
import { buildActivity } from "./activity-tile.js";
import { buildDtmfLog } from "./dtmf-log-tile.js";
import { buildHealth } from "./health-tile.js";
import { buildLevels } from "./levels-tile.js";
import { buildLinkQuality } from "./link-quality-tile.js";
import { buildSpectrum } from "./spectrum-tile.js";

/* ---------- Connect ---------- */

const MODE_SUFFIX = { T: "", M: " (monitor)", P: " (permanent)" };

function buildConnect(card) {
  const statusBox = h("div", { class: "row", style: "margin-top:8px" });
  const nodeInput = h("input", {
    placeholder: "Node number",
    inputmode: "numeric",
    "aria-label": "Node number",
  });
  const modeSelect = h("select", { "aria-label": "Link mode" },
    h("option", { value: "T" }, "Transceive"),
    h("option", { value: "M" }, "Monitor only"),
    h("option", { value: "P" }, "Permanent (reconnects)"));

  // Recent connects (this browser) and static peers, by name. Picking one
  // fills the form; Connect still sends.
  const picker = h("select", { "aria-label": "Recent and saved nodes", style: "margin-bottom:8px" });

  const fillPicker = () => {
    const recent = recentConnects();
    const peers = (state.config?.peers || []).filter(peer => peer.node);
    picker.hidden = !recent.length && !peers.length;
    picker.replaceChildren(
      h("option", { value: "" }, "Recent and saved nodes…"),
      recent.length ? h("optgroup", { label: "Recent" }, ...recent.map((entry, index) =>
        h("option", { value: "r" + index }, nodeLabel(entry.n) + (MODE_SUFFIX[entry.m] || "")))) : "",
      peers.length ? h("optgroup", { label: "Static peers" }, ...peers.map(peer =>
        h("option", { value: "p" + peer.node }, nodeLabel(peer.node)))) : "",
      recent.length ? h("option", { value: "x" }, "Clear recent") : "");
  };

  picker.onchange = () => {
    const value = picker.value;
    picker.value = "";
    if (value === "x") {
      forgetConnects();
      fillPicker();
    } else if (value[0] === "r") {
      const entry = recentConnects()[Number(value.slice(1))];
      if (entry) { nodeInput.value = entry.n; modeSelect.value = entry.m; }
    } else if (value) {
      nodeInput.value = value.slice(1);
      modeSelect.value = "T";
    }
    nodeInput.focus();
  };

  const connect = () => {
    const node = nodeInput.value.trim(), mode = modeSelect.value;
    if (!node) return;
    connectNode(node, mode, statusBox, () => { rememberConnect({ n: node, m: mode }); fillPicker(); });
  };
  nodeInput.addEventListener("keydown", event => {
    if (event.key === "Enter") connect();
  });
  fillPicker();

  card.append(
    picker,
    h("div", { class: "dtrow" },
      nodeInput,
      modeSelect,
      h("button", { class: "b", onclick: connect }, "Connect"),
      h("button", {
        class: "b red",
        onclick: () => api("/api/disconnect", { node: "all" })
          .then(() => showToast("Disconnecting all"))
          .catch(error => showToast(error.message, true)),
      }, "Disconnect all")),
    statusBox);
}

/* ---------- Send DTMF ---------- */

function buildDtmf(card) {
  const target = h("select", { id: "dtmf-target", "aria-label": "Send to" },
    h("option", { value: "" }, "This node"));
  const digits = h("input", {
    placeholder: "*355553",
    inputmode: "tel",
    autocomplete: "off",
    "aria-label": "DTMF digits",
    style: "font-family:monospace",
  });
  const history = h("div", { class: "row chips" });

  const linkNote = h("p", { class: "muted", hidden: true },
    "Digits go to the connected node, and its own command table runs them, as if keyed on its radio. On most AllStar nodes *3<node> connects, *1<node> disconnects and *70 reads its status. The node's owner decides which commands it accepts from links.");

  const help = h("pre");
  const helpDetails = h("details", {},
    h("summary", { class: "muted" }, "Commands on this node"), help);

  helpDetails.ontoggle = () => {
    if (!helpDetails.open || help.textContent) return;
    fetch("/api/help")
      .then(response => response.text())
      .then(text => { help.textContent = text; })
      .catch(error => showToast(error.message, true));
  };

  const showHistory = () => {
    history.replaceChildren(...recentCommands().map(entry =>
      h("button", {
        class: "chip",
        title: entry.n ? "Send to " + entry.n : "Run on this node",
        onclick: () => send(entry.n, entry.d),
      }, entry.d + (entry.n ? " → " + entry.n : ""))));
  };

  const send = (node, code) => {
    if (!code) return;
    const request = node
      ? api("/api/link_dtmf", { node, digits: code })
      : api("/api/dtmf", { cmd: code });

    request.then(() => {
      showToast(node ? `Sent ${code} to ${node}` : `Sent ${code}`);
      rememberCommand({ n: node, d: code });
      showHistory();
    }).catch(error => showToast(error.message, true));
  };

  const submit = () => {
    const code = digits.value.trim().toUpperCase();
    if (!code) return;
    send(target.value, code);
    digits.value = "";
  };

  target.onchange = () => {
    linkNote.hidden = !target.value;
    helpDetails.hidden = !!target.value;
  };
  digits.addEventListener("keydown", event => {
    if (event.key === "Enter") submit();
  });

  card.append(
    h("div", { class: "dtrow" },
      target,
      digits,
      h("button", { class: "b", onclick: submit }, "Send")),
    history,
    linkNote,
    helpDetails);

  showHistory();
}

/* ---------- Quick commands ---------- */

function buildQuick(card) {
  const buttons = state.config?.quick || [];

  card.append(
    buttons.length
      ? h("div", { class: "row" }, ...buttons.map(button =>
        h("button", {
          class: "b sec",
          title: button.cmd,
          onclick: () => api("/api/dtmf", { cmd: button.cmd })
            .then(() => showToast("Sent: " + button.label))
            .catch(error => showToast(error.message, true)),
        }, button.label)))
      : h("p", { class: "muted" }, "No buttons yet."),
    h("p", { class: "muted", style: "margin:8px 0 0" }, "Edit the buttons in Settings, DTMF commands."));
}

/* ---------- Read-only tiles ---------- */

function buildRadio(card) {
  card.append(
    h("div", { class: "muted", id: "port-name-0" }),
    h("div", { id: "radio-indicators" }),
    ...meter("RX", "rx"),
    ...meter("TX", "tx"));
}

function buildRadio2(card) {
  card.append(
    h("div", { class: "muted", id: "port-name-1" }),
    h("div", { id: "radio-indicators-2" }),
    ...meter("RX", "rx2"),
    ...meter("TX", "tx2"));
}

function buildPanel(card) {
  card.append(
    h("div", { id: "panel-indicators" }),
    ...meter("Mic", "mic"),
    ...meter("Speaker", "spk"));
}

function buildNode(card) {
  card.append(h("div", { class: "kv", id: "node-facts" }));
}

function buildControlOperator(card) {
  card.append(h("div", { class: "kv", id: "ctl-facts" }));
}

function buildLinks(card) {
  card.append(h("div", { id: "links" }));
}

function buildEventLog(card) {
  card.append(h("div", { id: "event-log" }));
}

/* ---------- Registry ---------- */

/** width: sixths of the row, 6 full, 3 half, 2 third. Phones stack them all. */
export const TILES = [
  { id: "connect", title: "Connect", build: buildConnect, requiresLogin: true, width: 3 },
  { id: "dtmf", title: "Send DTMF", build: buildDtmf, requiresLogin: true, width: 3 },
  { id: "quick", title: "Quick commands", build: buildQuick, requiresLogin: true, width: 3 },
  { id: "links", title: "Connected nodes", build: buildLinks, width: 6 },
  { id: "radio", title: "Port 1", build: buildRadio, width: 2 },
  { id: "radio2", title: "Port 2", build: buildRadio2, width: 2 },
  { id: "panel", title: "Front panel", build: buildPanel, width: 2 },
  { id: "node", title: "Node", build: buildNode, width: 2 },
  { id: "ctl", title: "Control operator", build: buildControlOperator, width: 3 },
  { id: "log", title: "Recent link activity", build: buildEventLog, width: 3 },
  { id: "cat", title: "Radio control", build: buildRadioControl, width: 3 },
  { id: "sched", title: "Scheduler", build: buildScheduler, requiresLogin: true, width: 2 },
  // Optional diagnostics, off by default. Hidden, they fetch and compute nothing.
  { id: "spectrum", title: "Audio spectrum", build: buildSpectrum, requiresLogin: true, width: 6 },
  { id: "levels", title: "Audio levels", build: buildLevels, width: 3 },
  { id: "linkq", title: "Link quality", build: buildLinkQuality, width: 3 },
  { id: "activity", title: "Activity", build: buildActivity, width: 3 },
  { id: "health", title: "Node health", build: buildHealth, width: 3 },
  { id: "dtmflog", title: "DTMF log", build: buildDtmfLog, requiresLogin: true, width: 3 },
];

/** Default layout, used until the node has a saved one. */
export const DEFAULT_LAYOUT = "connect,dtmf,links,radio,radio2,panel,node";

/** A tile is visible when the session may use it (or it needs no login). */
export function isTileAvailable(id, session = state.session) {
  const tile = TILES.find(item => item.id === id);
  return !!tile && !!(session?.authed || !tile.requiresLogin);
}

/** The tile ids to show, in order: unknown and unavailable ids are dropped. */
export function tileLayout(raw, canUse = isTileAvailable) {
  return (raw ?? DEFAULT_LAYOUT).split(",").filter(id => canUse(id));
}

/** Show or hide a tile in a customizer list; a newly shown tile goes last. */
export function setTileShown(selected, id, shown) {
  if (!shown) return selected.filter(item => item !== id);
  return selected.includes(id) ? [...selected] : [...selected, id];
}

/** Move a tile one place up or down; boundary moves return an unchanged copy. */
export function moveTile(selected, index, delta) {
  const target = index + delta;
  if (index < 0 || index >= selected.length || target < 0 || target >= selected.length) return [...selected];
  const list = [...selected];
  [list[index], list[target]] = [list[target], list[index]];
  return list;
}

/** All tiles in the customizer: the shown ones first, then the rest. */
export function customizerTileIds(selected, canUse = isTileAvailable) {
  return [
    ...selected,
    ...TILES.map(tile => tile.id).filter(id => !selected.includes(id) && canUse(id)),
  ];
}
