/**
 * Canvas drawing for the spectrum tile: the spectrum line with its dB and
 * frequency axes, and the scrolling waterfall. Colours come from the CSS
 * custom properties in tokens.css, so a re-theme reaches the canvases too.
 */

export const FLOOR_DB = -90;   // the bottom of both plots; 0 dBFS is the top

/** Read the theme colours the plots use. */
export function themeColors(canvas) {
  const style = getComputedStyle(document.documentElement);
  const read = name => style.getPropertyValue(name).trim();
  const context = canvas.getContext("2d");

  // Waterfall pixels are written as numbers, so turn each colour into [r, g, b].
  const rgb = name => {
    context.fillStyle = read(name);
    const hex = context.fillStyle;   // "#rrggbb" for an opaque colour
    return [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16));
  };

  return {
    line: read("--acc"), grid: read("--line"), text: read("--dim"), peak: read("--warn"),
    ramp: [rgb("--bg"), rgb("--acc"), rgb("--warn"), rgb("--bad")],
  };
}

/**
 * Make the canvas as many device pixels as it is shown at, so lines stay
 * sharp on a high-density screen. Returns the 2D context and size in CSS
 * pixels; the second value says the canvas was cleared by a resize.
 */
export function fitCanvas(canvas) {
  const ratio = window.devicePixelRatio || 1;
  const width = canvas.clientWidth, height = canvas.clientHeight;
  const resized = canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio);
  if (resized) {
    canvas.width = Math.round(width * ratio);
    canvas.height = Math.round(height * ratio);
  }
  return { context: canvas.getContext("2d"), width, height, ratio, resized };
}

/** The level at a position across the view, interpolated between bins. */
function levelAt(db, fraction, maxBin) {
  const position = Math.min(fraction * maxBin, db.length - 1);
  const low = Math.floor(position);
  const high = Math.min(low + 1, db.length - 1);
  return db[low] + (db[high] - db[low]) * (position - low);
}

function formatHz(hz) {
  return hz >= 1000 ? hz / 1000 + "k" : String(hz);
}

/**
 * The spectrum line over a dB grid with frequency ticks.
 * @param view  { maxHz, tickHz }
 * @param peak  { hz } or null, drawn as a marker
 */
export function drawSpectrum(canvas, colors, db, binHz, view, peak) {
  const { context, width, height, ratio } = fitCanvas(canvas);
  context.setTransform(ratio, 0, 0, ratio, 0, 0);
  context.clearRect(0, 0, width, height);
  context.font = "10px system-ui, sans-serif";

  const plotHeight = height - 14;   // room for the frequency labels
  const maxBin = view.maxHz / binHz;
  const yOf = level => Math.min(plotHeight, Math.max(0, -level / -FLOOR_DB * plotHeight));

  context.lineWidth = 1;
  context.strokeStyle = colors.grid;
  context.fillStyle = colors.text;
  for (let level = -20; level > FLOOR_DB; level -= 20) {
    context.beginPath();
    context.moveTo(0, yOf(level) + .5);
    context.lineTo(width, yOf(level) + .5);
    context.stroke();
    context.fillText(String(level), 2, yOf(level) - 2);
  }

  for (let hz = 0; hz <= view.maxHz; hz += view.tickHz) {
    const x = Math.min(width - 1, hz / view.maxHz * width);
    context.beginPath();
    context.moveTo(x + .5, 0);
    context.lineTo(x + .5, plotHeight);
    context.stroke();
    context.textAlign = hz === 0 ? "left" : hz === view.maxHz ? "right" : "center";
    context.fillText(formatHz(hz), x, height - 2);
  }
  context.textAlign = "left";

  if (!db) return;

  context.beginPath();
  for (let x = 0; x < width; x++) {
    const y = yOf(levelAt(db, x / (width - 1), maxBin));
    if (x) context.lineTo(x, y); else context.moveTo(x, y);
  }
  context.strokeStyle = colors.line;
  context.lineWidth = 1.5;
  context.stroke();

  if (peak) {
    const x = peak.hz / view.maxHz * width;
    context.strokeStyle = colors.peak;
    context.setLineDash([3, 3]);
    context.beginPath();
    context.moveTo(x, 0);
    context.lineTo(x, plotHeight);
    context.stroke();
    context.setLineDash([]);
  }
}

/** Colour for a level: the ramp runs from the background through the accent and warning to red. */
function rampColor(ramp, level) {
  const t = Math.max(0, Math.min(1, (level - FLOOR_DB) / -FLOOR_DB)) * (ramp.length - 1);
  const index = Math.min(ramp.length - 2, Math.floor(t));
  const mix = t - index;
  return ramp[index].map((value, channel) => value + (ramp[index + 1][channel] - value) * mix);
}

/** Scroll the waterfall down by one row (one CSS pixel) and draw the newest spectrum on top. */
export function drawWaterfallRow(canvas, colors, db, binHz, view) {
  const { context, ratio } = fitCanvas(canvas);
  const { width, height } = canvas;   // device pixels from here on
  context.setTransform(1, 0, 0, 1, 0, 0);

  const rowHeight = Math.max(1, Math.round(ratio));
  context.drawImage(canvas, 0, 0, width, height - rowHeight, 0, rowHeight, width, height - rowHeight);

  const row = context.createImageData(width, 1);
  const maxBin = view.maxHz / binHz;
  for (let x = 0; x < width; x++) {
    const [red, green, blue] = rampColor(colors.ramp, levelAt(db, x / (width - 1), maxBin));
    row.data.set([red, green, blue, 255], x * 4);
  }
  for (let y = 0; y < rowHeight; y++) context.putImageData(row, 0, y);
}
