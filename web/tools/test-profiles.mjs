/** Host test for the radio profile text helpers: node tools/test-profiles.mjs */
import assert from "node:assert/strict";
import {
  copiedFrom, copyComment, countProfiles, freeProfileId, profileToText, profileVersion,
  replaceProfile, splitProfiles,
} from "../src/js/core/profile-text.js";

const g90 = {
  id: "g90", label: "Xiegu G90", source: "builtin", proto: "civ", civ: 0x88,
  caps: ["mem", "ssb", "power"], max_w: 20, any_band: false, power: { kind: "range", watts: [1, 20] },
  bands: [{ low_hz: 1800000, high_hz: 2000000 }, { low_hz: 5351500, high_hz: 5366500 }],
};
assert.equal(profileToText(g90), [
  "profile g90", "  name = Xiegu G90", "  proto = civ", "  civ = 0x88", "  caps = ssb, power, mem",
  "  max_w = 20", "  power = 1-20", "  band = 1.8-2", "  band = 5.3515-5.3665", "",
].join("\n"));
const other = { id: "ic_other", label: "Icom, other", proto: "civ", civ: 0, caps: ["ssb"], max_w: 0, any_band: true, bands: [] };
assert.equal(profileToText(other), "profile ic_other\n  name = Icom, other\n  proto = civ\n  caps = ssb\n  band = any\n");
console.log("  ok profile to text");

const copy = profileToText(g90, { id: "g90_2", label: "G90 bench", comment: copyComment(g90) });
assert.deepEqual(copiedFrom(copy), { id: "g90", version: profileVersion(g90) });
assert.notEqual(profileVersion(g90), profileVersion({ ...g90, max_w: 25 }));
assert.equal(copiedFrom("profile x\n  name = y\n"), null);
console.log("  ok copy version tag");

const file = "# my radios\nprofile a\n  name = A\n\nprofile b\n  name = B\n";
const split = splitProfiles(file);
assert.equal(split.head, "# my radios\n");
assert.deepEqual(split.blocks.map(block => [block.id, block.line]), [["a", 2], ["b", 5]]);
assert.equal(split.head + split.blocks.map(block => block.text).join(""), file);
assert.equal(countProfiles(file), 2);

const swapped = replaceProfile(file, "b", "profile b\n  name = Bee\n");
assert.equal(swapped.text, "# my radios\nprofile a\n  name = A\n\nprofile b\n  name = Bee\n");
assert.equal(swapped.line, 5);
const added = replaceProfile(file, null, "profile c\n  name = C\n");
assert.equal(added.line, 8);
assert.equal(splitProfiles(added.text).blocks.map(block => block.id).join(), "a,b,c");
assert.equal(replaceProfile(file, "a", "").text, "# my radios\nprofile b\n  name = B\n");
assert.equal(replaceProfile("profile a\n  name = A\n", "a", "").text, "");
assert.equal(replaceProfile("", null, "profile z\n  name = Z").text, "profile z\n  name = Z\n");
console.log("  ok split and replace");

assert.equal(freeProfileId("ic706mkiig", new Set(["ic706mkiig"])), "ic706mkii_2");
assert.equal(freeProfileId("g90", new Set(["g90_2"])), "g90_3");
console.log("  ok free id");
