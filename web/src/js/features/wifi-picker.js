import { api } from "../core/api.js";
import { h } from "../core/dom.js";

/**
 * WiFi picker: scan, then tap a network to fill the SSID and focus the
 * password. The SSID input stays editable for hidden networks.
 *
 * @param {HTMLInputElement} ssidInput
 * @param {HTMLInputElement} passwordInput
 * @param {boolean} scanOnOpen  scan as soon as the picker is built
 * @param {string} [note]       appended to the "Scanning..." text
 */
export function wifiPicker(ssidInput, passwordInput, scanOnOpen, note) {
  const list = h("div", { class: "nets" });
  const status = h("span", { class: "muted" });
  const scanButton = h("button", { class: "b sec", type: "button" }, "Scan for networks");

  const bars = rssi => rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : 1;

  const markSelection = () => {
    for (const network of list.children) {
      network.classList.toggle("on", network.dataset.ssid === ssidInput.value);
    }
  };

  const choose = network => {
    ssidInput.value = network.ssid;
    markSelection();
    passwordInput.disabled = !network.secure;
    passwordInput.placeholder = network.secure ? "password" : "open network, no password";
    if (network.secure) passwordInput.focus();
    else passwordInput.value = "";
  };

  const scan = async () => {
    scanButton.disabled = true;
    status.textContent = "Scanning…" + (note ? " " + note : "");
    try {
      const seen = new Set();
      const networks = (await api("/api/wifi/scan"))
        .filter(network => network.ssid && !seen.has(network.ssid) && seen.add(network.ssid))
        .sort((a, b) => b.rssi - a.rssi);

      list.replaceChildren(...networks.map(network => {
        const button = h("button", { type: "button", class: "net", onclick: () => choose(network) },
          h("span", { class: `sig s${bars(network.rssi)}`, title: `${network.rssi} dBm` },
            h("i"), h("i"), h("i"), h("i")),
          h("span", { class: "nm" }, network.ssid),
          h("span", { class: "sec" }, network.secure ? "secured" : "open"));
        button.dataset.ssid = network.ssid;
        return button;
      }));

      markSelection();
      status.textContent = networks.length
        ? `${networks.length} network${networks.length > 1 ? "s" : ""} found. Tap one to choose it.`
        : "No networks found. Scan again, or type the network name below.";
    } catch (error) {
      status.textContent = "Scan failed: " + error.message + ". You can type the network name below.";
    }
    scanButton.disabled = false;
  };

  scanButton.addEventListener("click", scan);

  ssidInput.addEventListener("input", () => {
    passwordInput.disabled = false;
    passwordInput.placeholder = "password";
    markSelection();
  });

  if (scanOnOpen) scan();
  return h("div", {}, h("div", { class: "row" }, scanButton, status), list);
}
