import { h } from "../core/dom.js";

const SVG_NS = "http://www.w3.org/2000/svg";

/**
 * A tiny trend line as inline SVG. Null values leave a gap (e.g. no WiFi).
 * With showRange a "min-max" label sits beside it, so the line needs no axis.
 *
 * @param {(number|null)[]} values  oldest first
 * @param {{ width?: number, height?: number, unit?: string, digits?: number, showRange?: boolean }} options
 */
export function sparkline(values, { width = 120, height = 26, unit = "", digits = 0, showRange = true } = {}) {
  const real = values.filter(value => value != null);
  if (real.length < 2) return h("span", { class: "spark muted" }, "collecting…");

  const low = Math.min(...real), high = Math.max(...real);
  const span = high - low || 1;
  const x = index => (index / (values.length - 1)) * width;
  const y = value => high === low ? height / 2 : height - 2 - ((value - low) / span) * (height - 4);

  // One polyline per run of real values.
  const runs = [];
  let run = [];
  values.forEach((value, index) => {
    if (value == null) {
      if (run.length) runs.push(run);
      run = [];
    } else {
      run.push(`${x(index).toFixed(1)},${y(value).toFixed(1)}`);
    }
  });
  if (run.length) runs.push(run);

  const svg = document.createElementNS(SVG_NS, "svg");
  svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
  svg.setAttribute("preserveAspectRatio", "none");
  svg.setAttribute("aria-hidden", "true");
  for (const points of runs) {
    const line = document.createElementNS(SVG_NS, "polyline");
    line.setAttribute("points", points.join(" "));
    svg.append(line);
  }

  const range = `${low.toFixed(digits)}–${high.toFixed(digits)}${unit}`;
  return h("span", { class: "spark", title: range }, svg, showRange ? h("small", {}, range) : "");
}
