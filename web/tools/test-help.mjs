/** Host test for the help page renderer: node tools/test-help.mjs */
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import path from "node:path";
import { render, slug } from "./help-render.mjs";

const html = render([
  "## 1. What it does", "", "text **bold** `a<b` [x](#1-what-it-does) [y](docs/x.md) ![i](a.png)", "",
  "- one", "  wrapped", "  - nested", "- two", "", "1. a", "2. b", "",
  "| h1 | h2 |", "|---|---|", "| c1 | c2 |", "", "```", "<raw>", "```", "", "> note",
].join("\n"));
const flat = html.replace(/\s*\n\s*/g, "");
assert.match(flat, /<h2 id="1-what-it-does">1\. What it does<\/h2>/);
assert.match(flat, /<strong>bold<\/strong> <code>a&lt;b<\/code> <a href="#1-what-it-does">x<\/a> y <em>\[figure: i\]<\/em>/);
assert.match(flat, /<ul><li>one\s*wrapped<ul><li>nested<\/li><\/ul><\/li><li>two<\/li><\/ul><ol><li>a<\/li><li>b<\/li><\/ol>/);
assert.match(flat, /<th>h1<\/th><th>h2<\/th>.*<td>c1<\/td><td>c2<\/td>/);
assert.match(flat, /<pre><code>&lt;raw&gt;<\/code><\/pre><blockquote>note<\/blockquote>/);
assert.equal(slug("5. The web interface"), "5-the-web-interface");

// every contents link of the real guide must reach a heading or anchor
const guide = render(await readFile(path.resolve(import.meta.dirname, "../../docs/user-guide.md"), "utf8"));
const ids = new Set([...guide.matchAll(/ id="([^"]+)"/g)].map(m => m[1]));
const dead = [...guide.matchAll(/href="#([^"]+)"/g)].map(m => m[1]).filter(id => !ids.has(id));
assert.deepEqual(dead, [], "dead in-page links");
assert.ok(!/<script|<img/i.test(guide), "no script or image in the help page");
console.log("  ok help page renderer");
assert.equal(render("key **\\*05** now \\*811 and \\*812"), "<p>key <strong>*05</strong> now *811 and *812</p>");
console.log("  ok escapes");
