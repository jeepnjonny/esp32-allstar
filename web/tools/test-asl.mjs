/** Checks the rpt.conf import and export: node tools/test-asl.mjs */
import assert from "node:assert/strict";
import { formatAsl, parseAsl } from "../src/js/pages/settings/sections/scheduler-asl.js";

const sample = `[macro]
1 = *81
2 = *32000*81 ; connect hub and say time
3 = *71
[schedule]
1 = 00 07 * * *
2 = 00 06 * * 1
3 = 30 * * * *
1 = 00 12 15 * *
2 = 00 08 * 12 *
`;

const { entries, skipped } = parseAsl(sample);
assert.equal(entries.length, 3);
assert.equal(skipped.length, 2);
assert.deepEqual(entries.map(e => [e.type, e.at, e.days, e.mday, e.action]), [
  ["daily", "07:00", 127, 1, "*81"],
  ["daily", "06:00", 2, 1, "*32000*81"],
  ["monthly", "12:00", 127, 15, "*81"],
]);
assert.match(skipped[0].reason, /minute 0/);
assert.match(skipped[1].reason, /month/);

const hourly = parseAsl("[macro]\n1 = *71\n[schedule]\n1 = 0 * * * *\n").entries[0];
assert.deepEqual([hourly.type, hourly.every, hourly.from, hourly.to], ["interval", 60, "00:00", "00:00"]);

assert.match(parseAsl("[schedule]\n1 = 0 1 * * *\n").skipped[0].reason, /no \[macro\]/);
assert.match(parseAsl("[macro]\n0 = *1\n[schedule]\n0 = 0 1 * * *\n").skipped[0].reason, /macro 0/);
assert.match(parseAsl("[macro]\n1 = " + "1".repeat(48) + "\n[schedule]\n1 = 0 1 * * *\n").skipped[0].reason, /longer/);
assert.match(parseAsl("[macro]\n1 = *1\n[schedule]\n1 = 0 1 5 * 2\n").skipped[0].reason, /together/);
assert.equal(parseAsl(sample, 1).entries.length, 1);

/* Round trip: export, import again, same entries. */
const text = formatAsl(entries);
const again = parseAsl(text);
assert.deepEqual(again.skipped, []);
assert.deepEqual(again.entries.map(e => e.action), entries.map(e => e.action));
assert.deepEqual(again.entries.map(e => [e.type, e.at, e.days, e.mday]), entries.map(e => [e.type, e.at, e.days, e.mday]));
assert.equal((text.match(/^1 = \*81$/gm) || []).length, 1, "same commands share one macro");

/* Space-separated words are joined, other entries are listed as comments. */
const out = formatAsl([
  { ...entries[0], action: "*32000 *81" },
  { ...entries[0], name: "Say it", act: "say", action: "T" },
  { ...entries[0], name: "Boot", type: "startup" },
]);
assert.match(out, /\[macro\]\n1 = \*32000\*81\n/);
assert.match(out, /; not exported: Say it \(only Run commands/);
assert.match(out, /; not exported: Boot \(this kind/);

console.log("asl tests passed");
