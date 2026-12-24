/** Host tests for the dashboard tile rules and tile helpers: node tools/test-dashboard.mjs */
import assert from "node:assert/strict";
import { state } from "../src/js/core/state.js";
import { dbToPercent } from "../src/js/core/format.js";
import {
  DEFAULT_LAYOUT, TILES, customizerTileIds, isTileAvailable, moveTile, setTileShown, tileLayout,
} from "../src/js/pages/dashboard/tiles.js";
import { connectionLabel, panelIndicators } from "../src/js/pages/dashboard/live.js";
import { controlOperatorFacts, controlOperatorRows } from "../src/js/pages/dashboard/control-operator.js";
import { formatFrequency, parseFrequency, powerChoices, profileAllowsFreq } from "../src/js/pages/dashboard/radio-control.js";
import { lossPercent } from "../src/js/pages/dashboard/link-quality-tile.js";
import { nodeLabel, peerName } from "../src/js/features/peer-names.js";

function test(name, fn) {
  fn();
  console.log("  ok", name);
}

test("tile registry is well formed", () => {
  const ids = TILES.map(tile => tile.id);
  assert.equal(new Set(ids).size, ids.length, "tile ids must be unique");

  for (const tile of TILES) {
    assert.ok(tile.title, `${tile.id} has a title`);
    assert.equal(typeof tile.build, "function", `${tile.id} has a builder`);
    assert.ok([2, 3, 6].includes(tile.width), `${tile.id} has a valid width`);
  }

  const expected = {
    connect: ["Connect", true],
    dtmf: ["Send DTMF", true],
    quick: ["Quick commands", true],
    links: ["Connected nodes", false],
    radio: ["Port 1", false],
    radio2: ["Port 2", false],
    panel: ["Front panel", false],
    node: ["Node", false],
    ctl: ["Control operator", false],
    log: ["Recent link activity", false],
    cat: ["Radio control", false],
    sched: ["Scheduler", true],
    spectrum: ["Audio spectrum", true],
    levels: ["Audio levels", false],
    linkq: ["Link quality", false],
    activity: ["Activity", false],
    health: ["Node health", false],
    dtmflog: ["DTMF log", true],
  };
  for (const [id, [title, login]] of Object.entries(expected)) {
    const tile = TILES.find(item => item.id === id);
    assert.ok(tile, `${id} tile exists`);
    assert.equal(tile.title, title);
    assert.equal(!!tile.requiresLogin, login, `${id} login requirement`);
  }

  const defaults = DEFAULT_LAYOUT.split(",");
  assert.deepEqual(defaults.filter(id => !ids.includes(id)), [], "default layout uses only known tiles");
  assert.ok(defaults.includes("panel"), "Front panel is in the default layout");
});

test("tile availability follows the session and login requirement", () => {
  state.session = { authed: true };
  for (const tile of TILES) assert.equal(isTileAvailable(tile.id), true, `${tile.id} is visible when logged in`);

  state.session = { authed: false };
  for (const tile of TILES) {
    assert.equal(isTileAvailable(tile.id), !tile.requiresLogin, `${tile.id} visibility matches requiresLogin`);
  }
  assert.equal(isTileAvailable("panel"), true);
  assert.equal(isTileAvailable("radio"), true);
  assert.equal(isTileAvailable("connect"), false);
  assert.equal(isTileAvailable("spectrum"), false);
  assert.equal(isTileAvailable("not-a-tile"), false);

  state.session = null;
  assert.equal(isTileAvailable("panel"), true);
  assert.equal(isTileAvailable("connect"), false);
});

test("tile layout keeps order, drops unknown ids and enforces login", () => {
  state.session = { authed: true };
  assert.deepEqual(tileLayout("radio,panel,unknown,radio2"), ["radio", "panel", "radio2"]);
  assert.deepEqual(tileLayout(""), [], "empty layout shows no tiles");
  assert.deepEqual(tileLayout(null), DEFAULT_LAYOUT.split(","));
  assert.deepEqual(tileLayout(undefined), DEFAULT_LAYOUT.split(","));

  state.session = { authed: false };
  assert.deepEqual(tileLayout("connect,panel,spectrum,node"), ["panel", "node"]);
  assert.deepEqual(tileLayout(DEFAULT_LAYOUT), ["links", "radio", "radio2", "panel", "node"]);
});

test("customizer show/hide keeps the list and appends newly shown tiles", () => {
  const original = ["connect", "panel", "node"];
  assert.deepEqual(setTileShown(original, "panel", false), ["connect", "node"]);
  assert.deepEqual(setTileShown(["connect", "node"], "panel", true), ["connect", "node", "panel"]);
  assert.deepEqual(setTileShown(original, "panel", true), original, "a shown tile is not added twice");
  assert.deepEqual(setTileShown(original, "missing", false), original);
  assert.deepEqual(original, ["connect", "panel", "node"], "input list is not changed");
});

test("customizer move swaps neighbours and ignores boundary moves", () => {
  const original = ["connect", "panel", "node"];
  assert.deepEqual(moveTile(original, 1, -1), ["panel", "connect", "node"]);
  assert.deepEqual(moveTile(original, 1, 1), ["connect", "node", "panel"]);
  assert.deepEqual(moveTile(original, 0, -1), original);
  assert.deepEqual(moveTile(original, 2, 1), original);
  assert.deepEqual(moveTile(original, -1, 1), original);
  assert.deepEqual(moveTile(original, 1, 0), original);
  assert.deepEqual(original, ["connect", "panel", "node"], "input list is not changed");
});

test("customizer lists selected tiles first, then the remaining available tiles", () => {
  state.session = { authed: true };
  const all = customizerTileIds(["panel", "node"]);
  assert.equal(all.length, TILES.length);
  assert.deepEqual(all.slice(0, 2), ["panel", "node"]);
  assert.equal(new Set(all).size, TILES.length, "no tile appears twice");
  for (const tile of TILES) assert.ok(all.includes(tile.id), `${tile.id} is listed`);

  state.session = { authed: false };
  const publicList = customizerTileIds(["radio", "panel"]);
  assert.deepEqual(publicList.slice(0, 2), ["radio", "panel"]);
  for (const id of ["connect", "dtmf", "quick", "sched", "spectrum", "dtmflog"]) {
    assert.ok(!publicList.includes(id), `${id} is hidden from a public session`);
  }
  assert.ok(publicList.includes("panel"));
});

test("Front panel indicators and meter scale", () => {
  assert.deepEqual(panelIndicators(false, { panel_spk: true }), [
    { label: "Mic PTT", on: false, variant: "tx" },
    { label: "Panel speaker on", on: true, variant: "on" },
  ]);
  assert.deepEqual(panelIndicators(true, { panel_spk: false }), [
    { label: "Mic PTT", on: true, variant: "tx" },
    { label: "Panel speaker off", on: false, variant: "on" },
  ]);
  assert.deepEqual(panelIndicators(1, null).map(item => item.label), ["Mic PTT", "Panel speaker off"]);
  assert.equal(panelIndicators(1, null)[0].on, true);

  assert.equal(dbToPercent(-70), 0);
  assert.equal(dbToPercent(-60), 0);
  assert.equal(dbToPercent(-30), 50);
  assert.equal(dbToPercent(0), 100);
});

test("radio control power choices follow the profile", () => {
  const labels = choices => choices.items.map(item => item[0]);
  assert.deepEqual(labels(powerChoices(null)), ["Low", "Med", "High"]);
  const levels = proto => ({ proto, max_w: 100, power: { kind: "levels", watts: [] } });
  assert.deepEqual(labels(powerChoices(levels("kenwood"))), ["Low 10 W", "Med 50 W", "High 100 W"]);
  assert.deepEqual(powerChoices(levels("kenwood_fm")).items.map(item => item[1]), [{ power: "low" }, { power: "med" }, { power: "high" }]);
  assert.deepEqual(labels(powerChoices(levels("kenwood_fm"))), ["Low", "Med", "High"]);
  assert.deepEqual(labels(powerChoices({ proto: "kenwood", max_w: 20, power: { kind: "levels", watts: [] } })), ["Low 5 W", "Med 10 W", "High 20 W"]);
  assert.deepEqual(labels(powerChoices({ proto: "civ", max_w: 20, power: { kind: "levels", watts: [] } })), ["Low 2 W", "Med 10 W", "High 20 W"]);
  const steps = powerChoices({ proto: "yaesu", max_w: 100, power: { kind: "steps", watts: [5, 100] } });
  assert.deepEqual(labels(steps), ["5 W", "100 W"]);
  assert.deepEqual(steps.items.map(item => item[1]), [{ power_w: 5 }, { power_w: 100 }]);
  assert.deepEqual(powerChoices({ proto: "civ", max_w: 20, power: { kind: "range", watts: [1, 20] } }), { kind: "range", min: 1, max: 20 });
});

test("radio control formats and parses frequencies", () => {
  assert.equal(formatFrequency(0), "---.---");
  assert.equal(formatFrequency(146520000), "146.520 000");
  assert.equal(formatFrequency(14074000), "14.074 000");
  assert.equal(formatFrequency(146520001), "146.520 001");

  assert.equal(parseFrequency("146.52"), 146520000);
  assert.equal(parseFrequency(" 146,52 "), 146520000);
  assert.equal(parseFrequency("0.1"), 100000);
  assert.equal(parseFrequency("0.05"), null);
  assert.equal(parseFrequency("3000"), null);
  assert.equal(parseFrequency("0"), null);
  assert.equal(parseFrequency("-5"), null);
  assert.equal(parseFrequency("abc"), null);
});

test("radio control step buttons stay inside the profile bands", () => {
  const hf = { bands: [{ low_hz: 14000000, high_hz: 14350000 }] };
  assert.equal(profileAllowsFreq(hf, 14074000 + 1000), true);
  assert.equal(profileAllowsFreq(hf, 14350000 + 1000), false);
  assert.equal(profileAllowsFreq(hf, 14074000 - 1e5), false);
  assert.equal(profileAllowsFreq({ any_band: true }, 1), true);
  assert.equal(profileAllowsFreq({ bands: [] }, 14074000), false);
  assert.equal(profileAllowsFreq(null, 14074000), false);
});

test("node tile connection labels follow network state", () => {
  state.config = { net_iface: 0 };
  assert.equal(connectionLabel({ up: true, via: "ethernet" }), "Ethernet");
  assert.equal(connectionLabel({ up: true, via: "wifi", rssi: -55 }), "WiFi, -55 dBm (good)");
  assert.equal(connectionLabel({ up: true, via: "wifi", rssi: -65 }), "WiFi, -65 dBm (fair)");
  assert.equal(connectionLabel({ up: true, via: "wifi", rssi: -71 }), "WiFi, -71 dBm (weak)");
  assert.equal(connectionLabel({ up: false }), "none");

  state.config = { net_iface: 1 };
  assert.equal(connectionLabel({ up: true, via: "ethernet" }), "Ethernet");
  assert.equal(connectionLabel({ up: true, via: "wifi", rssi: -58, eth_present: true }),
    "WiFi, -58 dBm (good), Ethernet cable unplugged");
  assert.equal(connectionLabel({ up: true, via: "wifi", rssi: -58, eth_present: false }),
    "WiFi, -58 dBm (good), no Ethernet module found");
  assert.equal(connectionLabel({ up: false, eth_present: true, eth_link: false }), "Ethernet cable unplugged");
  assert.equal(connectionLabel({ up: false, eth_present: true, eth_link: true }), "none");
  assert.equal(connectionLabel({ up: false, eth_present: false, eth_link: false }), "none");
});

test("control operator facts and node-tile rows", () => {
  const normal = {
    tx_disabled: false, link_disabled: false, user_disabled: false, tot_disabled: false,
    no_incoming: false, alt_hang: false, telem: 2, telem_setting: 2,
    login: null, login_left_s: -1, lat_left_s: -1, lat_enabled: false,
  };
  assert.deepEqual(controlOperatorFacts(normal).map(([name, value]) => [name, value]), [
    ["Transmitter", "on"],
    ["Linking commands", "on"],
    ["User commands", "on"],
    ["RX timeout timer", "on"],
    ["Incoming links", "accepted"],
    ["Hang time", "normal"],
    ["Announcements", "after commands"],
    ["DTMF login", "nobody"],
    ["Link activity timer", "off"],
  ]);

  const loggedIn = { ...normal, login: "N0CALL", login_left_s: 90, lat_left_s: 45 };
  const facts = controlOperatorFacts(loggedIn);
  assert.equal(facts[7][1], "N0CALL, 1m 30s left");
  assert.equal(facts[8][1], "45s left");
  assert.equal(controlOperatorFacts({ ...normal, lat_enabled: true })[8][1], "on, no link");

  assert.deepEqual(controlOperatorRows(normal), []);
  assert.deepEqual(controlOperatorRows(loggedIn), [
    ["DTMF login", "N0CALL, 1m 30s left"],
    ["Link activity timer", "45s left"],
  ]);
  assert.deepEqual(controlOperatorRows(null), []);
});

test("link loss percentage and peer names", () => {
  assert.equal(lossPercent({ lost: 0, played: 0 }, { lost: 2, played: 98 }), 2);
  assert.equal(lossPercent({ lost: 10, played: 100 }, { lost: 10, played: 100 }), 0);
  assert.equal(lossPercent({ lost: 0, played: 0 }, { lost: 1, played: 39 }), 2.5);

  state.config = { peers: [{ node: "2000", name: "Club hub" }, { node: "3000", name: "" }] };
  assert.equal(peerName("2000"), "Club hub");
  assert.equal(peerName("3000"), "");
  assert.equal(peerName("9999"), "");
  assert.equal(nodeLabel("2000"), "2000 · Club hub");
  assert.equal(nodeLabel("3000"), "3000");
  state.config = null;
  assert.equal(peerName("2000"), "");
  assert.equal(nodeLabel("2000"), "2000");
});

console.log("dashboard host tests passed");
