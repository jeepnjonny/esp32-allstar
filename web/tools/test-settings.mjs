/** Checks the settings page helpers and the scheduler preview line: node tools/test-settings.mjs */
import assert from "node:assert/strict";
import {
  combinedChoice, combinedValues, displayFields, SETTINGS_SECTIONS, sectionOf,
} from "../src/js/pages/settings/schema.js";
import { previewText } from "../src/js/pages/settings/sections/scheduler-words.js";
import { describeTone } from "../src/js/pages/settings/sections/tones.js";

/* ----- scheduler: Add entry used to throw on {"error"} or a missing list ----- */

assert.deepEqual(previewText({ next: [1], local: ["Mon 01 Jan 12:00"], clock: true }),
  { text: "Next runs: Mon 01 Jan 12:00" });
assert.deepEqual(previewText({ next: [], local: [], clock: true }), { text: "Next runs: none" });
assert.match(previewText({ next: [], local: [], clock: false }).text, /clock is set/);
// Older firmware: HTTP 200 with only an error, the cause of
// "Cannot read properties of undefined (reading 'length')".
assert.deepEqual(previewText({ error: "the clock is not set" }), { problem: "the clock is not set" });
assert.deepEqual(previewText({}), { text: "Next runs: none" });
assert.deepEqual(previewText(null), { text: "Next runs: none" });

/* ----- Speaker plays: three stored switches shown as one list ----- */

const all = { con_hear_net: true, con_hear_p1: true, con_hear_p2: true };
assert.equal(combinedChoice("con_hear", all), 0);
assert.equal(combinedChoice("con_hear", { con_hear_net: true, con_hear_p1: false, con_hear_p2: false }), 1);
assert.equal(combinedChoice("con_hear", { con_hear_net: false, con_hear_p1: false, con_hear_p2: false }), 7);
// Every stored combination has a choice, and each choice round-trips.
for (let bits = 0; bits < 8; bits++) {
  const config = { con_hear_net: !!(bits & 1), con_hear_p1: !!(bits & 2), con_hear_p2: !!(bits & 4) };
  assert.deepEqual(combinedValues("con_hear", combinedChoice("con_hear", config)), config);
}

const schema = [
  { key: "con_mic_to", type: "enum", group: "Front panel audio", label: "Mic talks on" },
  { key: "con_hear_p1", type: "bool", group: "Front panel audio", label: "Speaker plays port 1" },
  { key: "con_hear_p2", type: "bool", group: "Front panel audio", label: "Speaker plays port 2" },
  { key: "con_hear_net", type: "bool", group: "Front panel audio", label: "Speaker plays the network" },
  { key: "dtmf_rf", type: "bool", group: "DTMF", label: "Accept commands from port 1" },
  { key: "p2_dtmf", type: "enum", group: "DTMF", label: "Accept commands from port 2" },
];
const shown = displayFields(schema);
assert.deepEqual(shown.map(field => field.key), ["con_mic_to", "con_hear", "dtmf_rf", "p2_dtmf"]);
assert.equal(sectionOf(shown[1]), "panel");
assert.equal(sectionOf(shown[3]), "dtmf");

/* ----- section names ----- */

assert.equal(SETTINGS_SECTIONS.find(([id]) => id === "repeater")[1], "ID");

/* ----- courtesy tone summary on a folded card ----- */

assert.equal(describeTone([{ f1: 880, f2: 0, ms: 80 }, { f1: 0, f2: 0, ms: 40 }, { f1: 660, f2: 880, ms: 60 }]),
  "880 Hz 80 ms, gap 40 ms, 660+880 Hz 60 ms");
assert.equal(describeTone([]), "None");

console.log("settings tests passed");
