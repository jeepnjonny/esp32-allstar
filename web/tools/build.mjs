/**
 * Build web/dist/index.html: one self-contained file for the ESP32, with the
 * stylesheets and the module graph inlined and minified.
 *
 * The firmware serves exactly one file, so the source stays modular and the
 * build does the packing. Run: npm run build
 */
import { build } from "esbuild";
import { gzipSync } from "node:zlib";
import { mkdir, readFile, writeFile } from "node:fs/promises";
import path from "node:path";

const webRoot = path.resolve(import.meta.dirname, "..");
const srcDir = path.join(webRoot, "src");
const outDir = path.join(webRoot, "dist");

const html = await readFile(path.join(srcDir, "index.html"), "utf8");

// Stylesheets, in the order the page links them.
const stylesheets = [...html.matchAll(/<link rel="stylesheet" href="([^"]+)">/g)];
const cssSource = (await Promise.all(
  stylesheets.map(match => readFile(path.join(srcDir, match[1]), "utf8")),
)).join("\n");

const cssResult = await build({
  stdin: { contents: cssSource, loader: "css", resolveDir: srcDir },
  minify: true,
  write: false,
});
const css = cssResult.outputFiles[0].text.trim();

// The module graph, bundled into one script.
const jsResult = await build({
  entryPoints: [path.join(srcDir, "js/main.js")],
  bundle: true,
  format: "iife",
  target: ["es2020"],
  minify: true,
  write: false,
  legalComments: "none",
});
const js = jsResult.outputFiles[0].text.trim();

const output = html
  .replace(/<link rel="stylesheet" href="[^"]+">\n?/g, "")
  .replace(/<script type="module" src="[^"]+"><\/script>/,
    () => `<script>${js}</script>`)
  .replace("</head>", () => `<style>${css}</style>\n</head>`);

await mkdir(outDir, { recursive: true });
const target = path.join(outDir, "index.html");
await writeFile(target, output);

const kb = bytes => (bytes / 1024).toFixed(1) + " KB";
const gzipped = gzipSync(output, { level: 9 }).length;

console.log(`Built ${path.relative(webRoot, target)}`);
console.log(`  file   ${kb(Buffer.byteLength(output))}`);
console.log(`  gzip   ${kb(gzipped)}`);
console.log(`  script ${kb(Buffer.byteLength(js))}`);
console.log(`  styles ${kb(Buffer.byteLength(css))}`);
