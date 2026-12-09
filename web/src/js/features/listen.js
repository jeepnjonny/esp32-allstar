import { h } from "../core/dom.js";
import { state } from "../core/state.js";
import { showToast } from "../ui/toast.js";

/**
 * Listen: hear what the node's speaker plays, in this browser.
 * The node sends 8 kHz mu-law over the WebSocket as binary messages of about
 * 100 ms; "L1" / "L0" text messages start and stop it. Each piece is
 * scheduled right after the previous one, 150 ms ahead of now, to ride out
 * network jitter. Web Audio playback works on plain HTTP (only the
 * microphone needs HTTPS), so this is listen-only.
 */
const listen = { on: false, context: null, nextTime: 0 };

/** mu-law byte -> sample in -1..1 (G.711, same table as the node's ulaw_decode). */
const ULAW = new Float32Array(256).map((_, code) => {
  const u = ~code & 0xff;
  const exponent = (u >> 4) & 7;
  const value = ((((u & 0x0f) << 3) + 132) << exponent) - 132;
  return (u & 0x80 ? -value : value) / 32768;
});

/** The header button; render() redraws it, so it reads the current state. */
export function listenButton() {
  return h("button", {
    id: "listen",
    "aria-pressed": String(listen.on),
    title: "Hear the node's speaker audio in this browser",
    onclick: () => setListening(!listen.on),
  }, "Listen");
}

export function setListening(on) {
  listen.on = on;
  document.getElementById("listen")?.setAttribute("aria-pressed", String(on));

  if (on) {
    // Created inside the click, so the browser lets it play.
    if (!listen.context) listen.context = new (window.AudioContext || window.webkitAudioContext)();
    listen.context.resume();
    listen.nextTime = 0;
  } else if (listen.context) {
    listen.context.suspend();
  }

  if (state.socket?.readyState === WebSocket.OPEN) state.socket.send(on ? "L1" : "L0");
}

/** After a reconnect, ask again. */
export function resumeListening(socket) {
  if (listen.on) socket.send("L1");
}

/** The node refused: three browsers are already listening. */
export function listenRefused() {
  setListening(false);
  showToast("Three browsers are already listening. Try again later.", true);
}

/** One binary WebSocket message of mu-law audio. */
export function playListenAudio(data) {
  const context = listen.context;
  if (!listen.on || !context) return;

  const bytes = new Uint8Array(data);
  const buffer = context.createBuffer(1, bytes.length, 8000);
  const samples = buffer.getChannelData(0);
  for (let i = 0; i < bytes.length; i++) samples[i] = ULAW[bytes[i]];

  // Restart the schedule if it fell behind (a gap) or ran too far ahead.
  const now = context.currentTime;
  if (listen.nextTime < now + 0.03 || listen.nextTime > now + 0.6) listen.nextTime = now + 0.15;

  const source = context.createBufferSource();
  source.buffer = buffer;
  source.connect(context.destination);
  source.start(listen.nextTime);
  listen.nextTime += buffer.duration;
}
