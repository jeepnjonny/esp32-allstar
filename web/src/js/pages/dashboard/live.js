import { h } from "../../core/dom.js";
import { formatDuration, formatMemory } from "../../core/format.js";
import { state } from "../../core/state.js";
import { controlOperatorFacts, controlOperatorRows } from "./control-operator.js";
import { indicator } from "../../ui/indicator.js";
import { setMeter } from "../../ui/meter.js";
import { api } from "../../core/api.js";
import { showToast } from "../../ui/toast.js";
import { nodeLabel, peerName } from "../../features/peer-names.js";
import { renderRadioControl } from "./radio-control.js";
import { renderScheduler } from "./sched-tile.js";
import { renderActivity } from "./activity-tile.js";
import { renderDtmfLog } from "./dtmf-log-tile.js";
import { renderHealth } from "./health-tile.js";
import { renderLevels } from "./levels-tile.js";
import { renderLinkQuality } from "./link-quality-tile.js";
import { renderSpectrum } from "./spectrum-tile.js";

const MODE_NAMES = { T: "Transceive", M: "Monitor" };
const DIRECTION_NAMES = { IN: "inbound", OUT: "outbound" };

/**
 * Update the dashboard in place.
 *
 * isFullStatus false (the 5 Hz meter message) touches only meters and lights;
 * the other tiles are rebuilt on full status (1 Hz), so their buttons stay
 * clickable while a user is typing.
 */
export function renderDashboardLive(isFullStatus = true) {
  const status = state.status;
  if (!status) return;

  const byId = id => document.getElementById(id);
  const ports = status.ports || [{}, {}];
  const meters = status.meters || {};

  renderRadioIndicators(byId("radio-indicators"), ports[0]);
  renderRadioIndicators(byId("radio-indicators-2"), ports[1]);
  ports.forEach((port, index) => renderPortName(byId("port-name-" + index), port, index));
  renderPanelIndicators(byId("panel-indicators"), status.mic_ptt, status.sys);

  for (const key of ["rx", "tx", "mic", "spk", "rx2", "tx2"]) setMeter(key, meters[key]);
  renderLevels(byId("levels"), status);
  renderSpectrum();

  if (!isFullStatus || !status.net) return;

  renderNodeFacts(byId("node-facts"), status);
  renderControlOperatorFacts(byId("ctl-facts"), status.ctl);
  renderLinks(byId("links"), status.links || []);
  renderEventLog(byId("event-log"), status.events || []);
  renderRadioControl(status.cat);
  renderScheduler(byId("sched-facts"), status.sched);
  renderLinkQuality(byId("linkq"), status.links || []);
  renderActivity(byId("activity"), status);
  renderHealth(byId("health"), status);
  renderDtmfLog(byId("dtmf-log"));
  syncDtmfTargets(status.links || []);
}

/** The port's name and, for port 2, its link to this node. */
function renderPortName(element, port, index) {
  if (!element || !port) return;
  const name = port.label || `Port ${index + 1}`;
  let text = port.on === false ? `${name}: off` : name;
  if (index === 1 && port.on) text += port.link ? ` · node ${port.node}, ${port.link}` : ` · node ${port.node}, not linked`;
  if (index === 1 && port.on && port.codec_ok === false) text += " · no audio from codec 2";
  if (element.textContent !== text) element.textContent = text;
}

function renderRadioIndicators(element, port) {
  if (!element || !port) return;

  // carrier detect: 0 none, 1 COS pin, 2 VOX, 3 CTCSS (firmware decode)
  const source = port.cos_src;
  const useCos = source === 1;
  const useVox = source === 2;
  const useCtcss = source === 3 || port.ctcss_and_cos;

  element.replaceChildren(
    useCos ? indicator("COS", port.cos) : "",
    useCtcss ? indicator("CTCSS", port.ctcss) : "",
    useVox ? indicator("VOX", port.vox) : "",
    indicator("RX", port.rx),
    indicator("PTT", port.ptt, "tx"),
    port.timeout ? indicator("TIMEOUT", true, "bad") : "",
    port.ptt_fault ? indicator("PTT FAULT", true, "bad") : "",
    port.forced_drop ? indicator("TX TIME-OUT", true, "bad") : "",
    port.cos_locked ? indicator("STUCK COS", true, "bad") : "");
}

/** The Front panel tile's two status pills. */
export function panelIndicators(micPtt, system) {
  const speakerOn = !!system?.panel_spk;
  return [
    { label: "Mic PTT", on: !!micPtt, variant: "tx" },
    { label: speakerOn ? "Panel speaker on" : "Panel speaker off", on: speakerOn, variant: "on" },
  ];
}

function renderPanelIndicators(element, micPtt, system) {
  if (!element) return;
  element.replaceChildren(
    ...panelIndicators(micPtt, system).map(item => indicator(item.label, item.on, item.variant)));
}

function renderNodeFacts(element, status) {
  if (!element) return;

  const network = status.net;
  const registration = status.reg || {};
  const system = status.sys || {};

  const rows = [
    ["Uptime", formatDuration(status.uptime)],
    ["Firmware", status.version],
    ["IP address", network.up ? network.ip + (network.wifi_ip ? `, WiFi ${network.wifi_ip}` : "") : network.ap ? "setup portal (192.168.4.1)" : "not connected"],
    ["Connection", connectionLabel(network)],
    ["Mode", network.mode === "aredn" ? "AREDN mesh" : "Internet"],
    ["Registration", !registration.enabled
      ? "off"
      : h("span", { class: registration.ok ? "okt" : "err" }, registration.msg || "pending")],
    // The full control list has its own tile; without it, show only changes.
    ...(document.getElementById("ctl-facts") ? [] : controlOperatorRows(status.ctl)),
    ["Internal RAM", formatMemory(system.heap_int, system.heap_int_total)],
    ["PSRAM", formatMemory(system.heap_psram, system.heap_psram_total)],
    ...(system.supply_low
      ? [["Supply", h("span", { class: "err" }, `${(system.supply_mv / 1000).toFixed(1)} V, too low`)]]
      : []),
  ];

  element.replaceChildren(...factElements(rows));
}

export function connectionLabel(network) {
  if (network.up && network.via === "ethernet") return "Ethernet";

  if (network.up && network.via === "wifi") {
    const quality = network.rssi >= -60 ? "good" : network.rssi >= -70 ? "fair" : "weak";
    const cableNote = state.config?.net_iface > 0
      ? network.eth_present ? ", Ethernet cable unplugged" : ", no Ethernet module found"
      : "";
    return `WiFi, ${network.rssi} dBm (${quality})${cableNote}`;
  }

  if (state.config?.net_iface > 0 && network.eth_present && !network.eth_link) {
    return "Ethernet cable unplugged";
  }
  return "none";
}

function renderControlOperatorFacts(element, control) {
  if (!element) return;

  element.replaceChildren(...(control
    ? factElements(controlOperatorFacts(control))
    : [h("span", { class: "muted" }, "Not reported")]));
}

function renderLinks(element, links) {
  if (!element) return;

  if (!links.length) {
    element.replaceChildren(h("p", { class: "muted" }, "No links."));
    return;
  }

  element.replaceChildren(...links.map(link => {
    const details = link.kind === "port" ? `radio port 2 · ${link.mode}` : (link.kind === "phone" ? "phone · " : "")
      + (link.state === "up" ? MODE_NAMES[link.mode] || link.mode : link.state + "…")
      + ` · ${DIRECTION_NAMES[link.dir] || link.dir}`
      + (link.permanent ? ", permanent" : "")
      + ` · ${formatDuration(link.up_s)}`;

    return h("div", { class: "lk" },
      h("div", { class: "lk1" },
        h("b", {}, link.node),
        link.name || peerName(link.node) ? h("span", {}, link.name || peerName(link.node)) : "",
        h("span", { class: "muted" }, details),
        indicator("RX", link.rx),
        indicator("TX", link.tx, "tx"),
        state.session.authed
          ? h("button", {
            class: "b sec",
            onclick: () => api("/api/disconnect", { node: link.node })
              .then(() => showToast("Disconnecting " + link.node))
              .catch(error => showToast(error.message, true)),
          }, "Disconnect")
          : ""),
      link.kind === "port" ? "" : h("div", { class: "muted lk2" },
        `Last keyed ${formatDuration(link.last_keyed_s)} · ${link.rtt} ms, buffer ${link.jb_ms} ms, lost ${link.lost}`
        + (link.linked ? ` · links: ${link.linked}` : "")));
  }));
}

function renderEventLog(element, events) {
  if (!element) return;

  const newestFirst = [...events].reverse();
  if (!newestFirst.length) {
    element.replaceChildren(h("p", { class: "muted" }, "Nothing since the last restart."));
    return;
  }

  element.replaceChildren(h("div", { class: "kv" },
    ...newestFirst.flatMap(event => [
      h("span", {}, formatDuration(event.age_s) + " ago"),
      h("span", { class: event.ok ? "" : "err" }, h("b", {}, event.node), " ", event.msg),
    ])));
}

/**
 * Send DTMF: keep the target list in step with the links, without disturbing
 * a choice the user already made.
 */
function syncDtmfTargets(links) {
  const target = document.getElementById("dtmf-target");
  if (!target) return;

  const nodes = links.filter(link => link.kind === "node" && link.state === "up").map(link => link.node);
  const key = nodes.join();
  if (target.dataset.links === key) return;

  const previous = target.value;
  target.dataset.links = key;
  target.replaceChildren(
    h("option", { value: "" }, "This node"),
    ...nodes.map(node => h("option", { value: node }, "Connected node " + nodeLabel(node))));
  target.value = nodes.includes(previous) ? previous : "";
  target.onchange?.();
}

/** Flatten label/value pairs into grid children. */
function factElements(rows) {
  return rows.flat().map(value => typeof value === "string" ? h("span", {}, value) : value);
}
