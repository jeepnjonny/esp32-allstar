import { api } from "../core/api.js";
import { state } from "../core/state.js";
import { showLoginPage } from "../core/commands.js";
import { renderDashboardLive } from "../pages/dashboard/live.js";
import { renderSetupLive, updateSetupLock } from "../pages/radio-setup.js";
import { listenRefused } from "./listen.js";
import { dispatchListenAudio, resendListenRequest } from "./listen-stream.js";

/** Indicator lights carried as bits in the compact meter message. */
const INDICATOR_FLAGS = [
  "cos", "ctcss", "vox", "rx", "timeout", "ptt", "ptt_sense", "ptt_fault",
  "forced_drop", "cos_locked",
];

let retryDelay = 1000;

/**
 * Live updates.
 * Loss shows the offline banner and retries with backoff (1 s to 10 s).
 * A reconnect logs in again if the session expired, and reloads if the
 * firmware changed.
 */
export function connectSocket() {
  let socket;
  try {
    socket = new WebSocket(`ws://${location.host}/ws`);
  } catch {
    setTimeout(connectSocket, retryDelay);
    return;
  }
  socket.binaryType = "arraybuffer";

  socket.onopen = async () => {
    const wasOffline = state.offline;
    resendListenRequest(socket);
    retryDelay = 1000;
    setOffline(false);
    if (!wasOffline) return;

    try {
      const session = await api("/api/session");
      if (state.session.authed && !session.authed) return showLoginPage();

      const status = await api("/api/status");
      if (state.status && status.version !== state.status.version) return location.reload();

      state.status = status;
      updateSetupLock();
      if (state.page === "dashboard") renderDashboardLive();
      else if (state.page === "radio") renderSetupLive();
    } catch {
      // The next close/reconnect cycle will try again.
    }
  };

  socket.onmessage = event => {
    if (typeof event.data !== "string") return dispatchListenAudio(event.data);   // Listen audio

    let message;
    try {
      message = JSON.parse(event.data);
    } catch {
      return;
    }

    if (message.t === "listen") return listenRefused();

    const isFullStatus = message.t === "status";
    if (isFullStatus) state.status = message;
    else if (state.status) unpackMeters(message);

    if (isFullStatus) updateSetupLock();
    if (state.page === "dashboard") renderDashboardLive(isFullStatus);
    else if (state.page === "radio") renderSetupLive();
  };

  socket.onclose = () => {
    if (state.socket !== socket) return;
    setOffline(true);
    setTimeout(connectSocket, retryDelay);
    retryDelay = Math.min(retryDelay * 2, 10000);
  };

  state.socket = socket;
}

function setOffline(offline) {
  state.offline = offline;
  document.body.classList.toggle("offline", offline);
}

/**
 * Meter messages (5 Hz) come compact: m = [rx, tx, mic, spk, rx2, tx2] in
 * dBFS and the indicator lights as bits in f (port 1 in bits 0-9, port 2 in
 * 10-19, mic PTT in bit 20). Everything else stays from the last full status.
 */
function unpackMeters(message) {
  const status = state.status;

  if (message.t !== "m") {
    status.meters = message.meters;
    status.ports = message.ports;
    status.mic_ptt = message.mic_ptt;
    return;
  }

  const [rx, tx, mic, spk, rx2, tx2] = message.m;
  status.meters = { rx, tx, mic, spk, rx2, tx2 };

  const ports = (status.ports = status.ports || [{}, {}]);
  ports.forEach((port, portIndex) => {
    INDICATOR_FLAGS.forEach((key, index) => {
      port[key] = !!(message.f >> (portIndex * 10 + index) & 1);
    });
  });
  status.mic_ptt = !!(message.f >> 20 & 1);
  // raw radio COS lines, before polarity (radio setup wizard)
  ports[0].cos_raw = !!(message.f >> 21 & 1);
  ports[1].cos_raw = !!(message.f >> 22 & 1);
}
