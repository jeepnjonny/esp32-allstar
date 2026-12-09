import { api } from "../core/api.js";
import { state } from "../core/state.js";
import { showLoginPage } from "../core/commands.js";
import { renderDashboardLive } from "../pages/dashboard/live.js";
import { listenRefused, playListenAudio, resumeListening } from "./listen.js";

/** Indicator lights carried as bits in the compact meter message. */
const INDICATOR_FLAGS = [
  "cos", "ctcss", "vox", "rx", "timeout", "ptt", "ptt_sense", "ptt_fault",
  "forced_drop", "mic_ptt",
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
    resumeListening(socket);
    retryDelay = 1000;
    setOffline(false);
    if (!wasOffline) return;

    try {
      const session = await api("/api/session");
      if (state.session.authed && !session.authed) return showLoginPage();

      const status = await api("/api/status");
      if (state.status && status.version !== state.status.version) return location.reload();

      state.status = status;
      if (state.page === "dashboard") renderDashboardLive();
    } catch {
      // The next close/reconnect cycle will try again.
    }
  };

  socket.onmessage = event => {
    if (typeof event.data !== "string") return playListenAudio(event.data);   // Listen audio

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

    if (state.page === "dashboard") renderDashboardLive(isFullStatus);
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
 * Meter messages (5 Hz) come compact: m = [rx, tx, mic, spk] in dBFS and the
 * indicator lights as bits in f. Everything else stays from the last full
 * status.
 */
function unpackMeters(message) {
  const status = state.status;

  if (message.t !== "m") {
    status.meters = message.meters;
    status.port = message.port;
    return;
  }

  const [rx, tx, mic, spk] = message.m;
  status.meters = { rx, tx, mic, spk };

  const port = (status.port = status.port || {});
  INDICATOR_FLAGS.forEach((key, index) => {
    port[key] = !!(message.f >> index & 1);
  });
}
