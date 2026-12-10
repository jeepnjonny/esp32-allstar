import { h } from "../core/dom.js";
import { showToast } from "../ui/toast.js";
import { ULAW_TO_FLOAT } from "./audio-ulaw.js";
import { onListenAudio, wantListening, wantSpectrum } from "./listen-stream.js";

/**
 * Listen: hear what the node's speaker plays, in this browser.
 * The node sends 8 kHz mu-law over the WebSocket as binary messages of about
 * 100 ms; listen-stream.js asks for it ("L1" / "L0") and hands the pieces to
 * playListenAudio. While the spectrum tile runs, the stream carries the
 * spectrum's source instead, and that is what plays. Each piece is
 * scheduled right after the previous one, 150 ms ahead of now, to ride out
 * network jitter. Web Audio playback works on plain HTTP (only the
 * microphone needs HTTPS), so this is listen-only.
 */
const listen = { on: false, context: null, nextTime: 0 };

/** The header button; render() redraws it, so it reads the current state. */
export function listenButton() {
  return h("button", {
    id: "listen",
    "aria-pressed": String(listen.on),
    title: "Hear the node's speaker audio in this browser (plays the spectrum's source while the spectrum runs)",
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

  wantListening(on);
}

/** The node refused: three browsers are already listening. */
export function listenRefused() {
  setListening(false);
  wantSpectrum(0);
  showToast("Three browsers are already listening. Try again later.", true);
}

/** One binary WebSocket message of mu-law audio. */
export function playListenAudio(data) {
  const context = listen.context;
  if (!listen.on || !context) return;

  const bytes = new Uint8Array(data);
  const buffer = context.createBuffer(1, bytes.length, 8000);
  const samples = buffer.getChannelData(0);
  for (let i = 0; i < bytes.length; i++) samples[i] = ULAW_TO_FLOAT[bytes[i]];

  // Restart the schedule if it fell behind (a gap) or ran too far ahead.
  const now = context.currentTime;
  if (listen.nextTime < now + 0.03 || listen.nextTime > now + 0.6) listen.nextTime = now + 0.15;

  const source = context.createBufferSource();
  source.buffer = buffer;
  source.connect(context.destination);
  source.start(listen.nextTime);
  listen.nextTime += buffer.duration;
}

onListenAudio(playListenAudio);
