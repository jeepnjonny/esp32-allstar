import { state } from "../core/state.js";

/**
 * The node's listen stream: one source at a time, shared by whoever wants it.
 *
 * Two parts of the page can want audio: the Listen button (plays it) and the
 * spectrum tile (draws it). The node has one stream per browser and the last
 * "L<n>" request wins, so this module owns the requests and works out the one
 * to send:
 *   L0  nobody wants it
 *   L1  speaker mix (the Listen button, or a spectrum set to Speaker)
 *   L2  port 1 RX before the filters   (spectrum only)
 *   L3  port 2 RX before the filters   (spectrum only)
 * The spectrum's choice wins while it runs, so Listen then plays that source.
 */
const wants = { listen: false, spectrum: 0 };   // spectrum: 0 off, else 1, 2 or 3 (the n in "L<n>")
const subscribers = new Set();
let sent = "L0";   // what the node was last asked for

function currentRequest() {
  return "L" + (wants.spectrum || (wants.listen ? 1 : 0));
}

function sendIfChanged() {
  const request = currentRequest();
  if (request === sent || state.socket?.readyState !== WebSocket.OPEN) return;
  state.socket.send(request);
  sent = request;
}

/** The Listen button wants audio (any source), or no longer does. */
export function wantListening(on) {
  wants.listen = on;
  sendIfChanged();
}

/** The spectrum wants source 1, 2 or 3, or 0 for none. */
export function wantSpectrum(source) {
  wants.spectrum = source;
  sendIfChanged();
}

/** True while the spectrum still wants audio (it is cleared when the node refuses). */
export function spectrumWanted() {
  return wants.spectrum !== 0;
}

/** After a reconnect the node has forgotten us: ask again. */
export function resendListenRequest(socket) {
  sent = currentRequest();
  if (sent !== "L0") socket.send(sent);
}

/** Subscribe to the binary audio messages. Returns the function that unsubscribes. */
export function onListenAudio(callback) {
  subscribers.add(callback);
  return () => subscribers.delete(callback);
}

/** socket.js hands every binary message here. */
export function dispatchListenAudio(data) {
  for (const callback of subscribers) callback(data);
}
