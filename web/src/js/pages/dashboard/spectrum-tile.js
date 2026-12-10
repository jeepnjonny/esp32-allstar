import { h } from "../../core/dom.js";
import { ULAW_TO_FLOAT } from "../../features/audio-ulaw.js";
import { createFft, findPeak } from "../../features/fft.js";
import { onListenAudio, spectrumWanted, wantSpectrum } from "../../features/listen-stream.js";
import { indicator } from "../../ui/indicator.js";
import { drawSpectrum, drawWaterfallRow, themeColors } from "./spectrum-draw.js";

const SAMPLE_RATE = 8000;          // the node's audio; the top of the plot is 4 kHz
const FFT_SIZE = 2048;             // 3.9 Hz per bin
const HOP = FFT_SIZE / 2;          // 50 % overlap
const BIN_HZ = SAMPLE_RATE / FFT_SIZE;
const CLIP_LEVEL = 0.97;
const CLIP_SHOWN_MS = 2000;
const QUIET_DB = -75;              // a peak below this is noise, not a signal
const LOWEST_PEAK_BIN = 3;         // skip the DC leakage of the window (under 12 Hz)

const VIEWS = {
  voice: { label: "0 to 4 kHz (voice)", maxHz: 4000, tickHz: 500 },
  hum: { label: "0 to 1 kHz (hum)", maxHz: 1000, tickHz: 100 },
  ctcss: { label: "0 to 300 Hz (CTCSS)", maxHz: 300, tickHz: 50 },
};

/** The n of the node's "L<n>" listen request. */
const SOURCES = [
  [1, "Speaker"],
  [2, "Port 1 RX before filters"],
  [3, "Port 2 RX before filters"],
];

/** Standard CTCSS tones in Hz (EIA plus the common extras). */
const CTCSS_TONES = [
  67.0, 69.3, 71.9, 74.4, 77.0, 79.7, 82.5, 85.4, 88.5, 91.5, 94.8, 97.4, 100.0, 103.5,
  107.2, 110.9, 114.8, 118.8, 123.0, 127.3, 131.8, 136.5, 141.3, 146.2, 151.4, 156.7,
  159.8, 162.2, 165.5, 167.9, 171.3, 173.8, 177.3, 179.9, 183.5, 186.2, 189.9, 192.8,
  196.6, 199.5, 203.5, 206.5, 210.7, 218.1, 225.7, 229.1, 233.6, 241.8, 250.3, 254.1,
];

const fft = createFft(FFT_SIZE);
const db = new Float32Array(FFT_SIZE / 2);

/**
 * Module state, so a running spectrum survives the page being redrawn: the
 * tile's elements are replaced, the analysis carries on.
 */
const spectrum = {
  running: false,
  source: 1,
  view: "voice",
  samples: new Float32Array(FFT_SIZE),   // the newest FFT_SIZE samples
  filled: 0,
  fresh: 0,                              // samples since the last transform
  clippedAt: 0,
  unsubscribe: null,
  ui: null,                              // the current tile's elements, null when not on the page
  colors: null,
};

/**
 * Audio spectrum tile: a live spectrum line and waterfall of the node's
 * audio, to check CTCSS tones, hum and clipping by eye. The node's audio is
 * 8 kHz mu-law, so the top of the plot is 4 kHz.
 */
export function buildSpectrum(card) {
  const ui = spectrum.ui = {
    toggle: h("button", { class: "b", onclick: () => (spectrum.running ? stop() : start()) }),
    source: h("select", { "aria-label": "Audio source", style: "width:auto", onchange: event => changeSource(Number(event.target.value)) },
      ...SOURCES.map(([n, label]) => h("option", { value: n }, label))),
    view: h("select", { "aria-label": "Frequency range", style: "width:auto", onchange: event => changeView(event.target.value) },
      ...Object.entries(VIEWS).map(([id, view]) => h("option", { value: id }, view.label))),
    readout: h("span", {}),
    badge: h("span", {}),
    line: h("canvas", { class: "spec-line", "aria-label": "Spectrum plot" }),
    waterfall: h("canvas", { class: "spec-fall", "aria-label": "Waterfall" }),
  };
  ui.source.value = spectrum.source;
  ui.view.value = spectrum.view;

  card.append(
    h("div", { class: "row" }, ui.toggle, ui.source, ui.view),
    h("div", { class: "row spec-read" }, ui.readout, ui.badge),
    ui.line,
    ui.waterfall,
    h("p", { class: "muted", style: "margin:6px 0 0" },
      "The node's audio is 8 kHz mu-law, so the plot ends at 4 kHz."));

  syncButton();
  requestAnimationFrame(() => draw(false));   // once the tile is in the page and has a size
}

/** Called with the live status: notice when the node stopped the stream, keep the button honest. */
export function renderSpectrum() {
  if (spectrum.running && !spectrumWanted()) stop();   // the node refused us (too many listeners)
}

function start() {
  spectrum.running = true;
  resetAnalysis();
  spectrum.unsubscribe = onListenAudio(receiveAudio);
  wantSpectrum(spectrum.source);
  syncButton();
  clearWaterfall();
  draw(false);
}

function stop() {
  spectrum.running = false;
  spectrum.unsubscribe?.();
  spectrum.unsubscribe = null;
  wantSpectrum(0);   // the stream stops unless the Listen button still wants it
  syncButton();
  draw(false);
}

function changeSource(source) {
  spectrum.source = source;
  if (!spectrum.running) return;
  resetAnalysis();
  wantSpectrum(source);
  clearWaterfall();
  draw(false);
}

function changeView(view) {
  spectrum.view = view;
  clearWaterfall();   // the old rows were drawn for another range
  draw(false);
}

function clearWaterfall() {
  const canvas = spectrum.ui?.waterfall;
  canvas?.getContext("2d").clearRect(0, 0, canvas.width, canvas.height);
}

function resetAnalysis() {
  spectrum.samples.fill(0);
  spectrum.filled = spectrum.fresh = 0;
}

function syncButton() {
  spectrum.ui?.toggle.replaceChildren(spectrum.running ? "Stop" : "Start");
}

/** One binary message: 8 kHz mu-law, about 100 ms. */
function receiveAudio(data) {
  const ui = spectrum.ui;
  if (!ui?.line.isConnected) return stop();   // the tile left the page

  const bytes = new Uint8Array(data);
  const count = Math.min(bytes.length, FFT_SIZE);
  spectrum.samples.copyWithin(0, count);
  for (let i = 0; i < count; i++) {
    const sample = ULAW_TO_FLOAT[bytes[bytes.length - count + i]];
    spectrum.samples[FFT_SIZE - count + i] = sample;
    if (Math.abs(sample) >= CLIP_LEVEL) spectrum.clippedAt = Date.now();
  }

  spectrum.filled = Math.min(FFT_SIZE, spectrum.filled + count);
  spectrum.fresh += count;
  if (spectrum.filled < FFT_SIZE || spectrum.fresh < HOP) return;

  spectrum.fresh -= HOP;
  fft.magnitudesDb(spectrum.samples, db);
  draw(true);
}

/** Draw the newest spectrum; addRow also adds it to the waterfall. */
function draw(addRow) {
  const ui = spectrum.ui;
  if (!ui?.line.isConnected) return;

  const view = VIEWS[spectrum.view];
  spectrum.colors ||= themeColors(ui.line);
  const peak = describePeak(view);

  drawSpectrum(ui.line, spectrum.colors, spectrum.filled >= FFT_SIZE ? db : null, BIN_HZ, view, peak.hz ? peak : null);
  if (addRow) drawWaterfallRow(ui.waterfall, spectrum.colors, db, BIN_HZ, view);

  ui.readout.textContent = peak.text;
  const clipping = Date.now() - spectrum.clippedAt < CLIP_SHOWN_MS;
  ui.badge.replaceChildren(clipping ? indicator("Clipping", true, "bad") : "");
}

/** "Peak 100.0 Hz, -32 dBFS" plus the nearest standard tone in the CTCSS view. */
function describePeak(view) {
  if (spectrum.filled < FFT_SIZE) return { hz: 0, text: spectrum.running ? "Listening…" : "Stopped" };

  const found = findPeak(db, LOWEST_PEAK_BIN, Math.floor(view.maxHz / BIN_HZ));
  if (found.db < QUIET_DB) return { hz: 0, text: "No signal" };

  const hz = found.bin * BIN_HZ;
  let text = `${spectrum.running ? "" : "Stopped. "}Peak ${hz.toFixed(1)} Hz, ${Math.round(found.db)} dBFS`;

  if (spectrum.view === "ctcss") {
    const tone = CTCSS_TONES.reduce((best, candidate) => Math.abs(candidate - hz) < Math.abs(best - hz) ? candidate : best);
    text += Math.abs(tone - hz) <= 3 ? `, nearest CTCSS tone ${tone.toFixed(1)} Hz` : ", no standard CTCSS tone";
  }
  return { hz, text };
}
