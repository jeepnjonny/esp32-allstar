/** Build web/dist/help.html from docs/user-guide.md. The firmware serves it at /help, after login only. */
import { readFile, writeFile } from "node:fs/promises";
import { gzipSync } from "node:zlib";
import path from "node:path";
import { render, CSS } from "./help-render.mjs";

const webRoot = path.resolve(import.meta.dirname, "..");
const md = await readFile(path.join(webRoot, "..", "docs", "user-guide.md"), "utf8");
const tokens = await readFile(path.join(webRoot, "src", "styles", "tokens.css"), "utf8");
const page = `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Node help</title><style>${tokens}${CSS}</style></head>
<body><header><a href="/">&larr; Back to the node</a></header><main>
${render(md)}
</main></body></html>
`;
await writeFile(path.join(webRoot, "dist", "help.html"), page);
console.log(`Built dist/help.html: ${(Buffer.byteLength(page) / 1024).toFixed(1)} KB, gzip ${(gzipSync(page, { level: 9 }).length / 1024).toFixed(1)} KB`);
