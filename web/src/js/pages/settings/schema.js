/**
 * Presentation data for the settings page: which section a setting belongs
 * to, the hint under its name, when it is shown, and the time zone list.
 * The settings themselves come from /api/schema.
 */

/** Sections in sidebar order. */
export const SETTINGS_SECTIONS = [
  ["allstar", "AllStar node"],
  ["network", "Network"],
  ["port1", "Port 1"],
  ["port2", "Port 2"],
  ["repeater", "ID"],
  ["voice", "Announcements and voice"],
  ["tones", "Courtesy tones"],
  ["panel", "Front panel"],
  ["dtmf", "DTMF commands"],
  ["sched", "Scheduler"],
  ["access", "Peers and access"],
  ["serial", "CAT port"],
];

/** Most settings follow their schema group; these groups move together. */
export const GROUP_SECTIONS = {
  AllStar: "allstar",
  Network: "network",
  "Port 1": "port1",
  "Port 2": "port2",
  Repeater: "repeater",
  Announcements: "voice",
  "Front panel audio": "panel",
  DTMF: "dtmf",
  Scheduler: "sched",
  System: "panel",
  Serial: "serial",
  Dashboard: "",
};

/** Single settings that live in a different section than their group. */
export const KEY_SECTIONS = {
  ct_delay_ms: "tones",
  ct_port_on: "tones",
  status_led: "panel",
  public_dash: "access",
  allow_list: "access",
  deny_list: "access",
  require_token: "access",
};

export const GROUP_TITLES = {};

/** Rarely changed settings: folded under Advanced at the bottom of a card. */
export const ADVANCED_KEYS = [
  "iax_port", "max_links", "require_token", "wifi_tx_dbm", "hostname", "ntp",
  "rx_deemph", "tx_preemph", "id_ctcss", "id_idle_ctcss",
  "id_polite_s", "cw_wpm", "cw_pitch", "cw_db", "alt_hang_ms", "telem_holdoff",
  "telem_duck_db", "kmic_ptt_style", "stuck_cos_min", "ctcss_tx_db",
  "p2_rx_deemph", "p2_tx_preemph", "p2_stuck_cos_min", "p2_ctcss_tx_db", "p2_net_audio",
  "cat_poll_ms",
];

/** Short explanations shown under a setting's name. */
export const HINTS = {
  ser_enable: "Lets CAT software on another computer use the radio through this node (a raw TCP serial port). Radio control pauses while it is connected.",
  ser_line: "How the radio is wired to the 3.5 mm jack. Detect radio sets this; cables are in Help.",
  cat_profile: "The radio on the CAT jack. Off turns radio control off. The profile below shows its bands, power and controls.",
  cat_civ_addr: "Icom and Xiegu only. Blank uses the profile's address.",
  ser_allow: "The socket has no password. Keep it to the local network unless the node is behind a VPN.",
  telem_voice: "Spoken the way AllStarLink does it: \"node 2345 connected to node 1999\". Needs the word pack, below; until it is loaded, announcements are in CW.",
  voice_db: "Level of the voice words and recordings on the air and on the panel speaker.",
  id_voice: "Plays the recording below instead of the CW ID. When someone is talking at ID time the CW ID goes instead, as AllStarLink does.",
  node: "Your node number from the AllStarLink portal.",
  iax_port: "Forward this UDP port to the node for inbound links and phone apps.",
  reg_enable: "Tells AllStarLink where to find this node. Off in AREDN mode.",
  autoconnect: "Linked when the node starts, and relinked if it drops. Blank for none.",
  allow_list: "Comma-separated node numbers. Leave blank to allow everyone.",
  require_token: "Blocks spoofed calls. Turn off only for very old clients.",
  net_mode: "AREDN mode turns off registration and links only to the static peer table.",
  net_iface: "Ethernet needs the plug-in Ethernet module. With WiFi as backup, the node switches to WiFi when the cable is unplugged. Restart to apply.",
  static_ip: "Most home networks use automatic. Use static with a DHCP reservation if you forward ports. With Ethernet, the static address is used on Ethernet.",
  tz: "Pick your zone. It sets the local time for the scheduler and the time announcements. Choose Custom to type a POSIX time zone string.",
  sched_enable: "Turns every scheduled entry on or off. A DTMF command can also switch it off until the node restarts.",
  p1_label: "A short name such as \"2 m repeater\", shown on the dashboard.",
  p2_label: "A short name such as \"Link to Mt. Ord\", shown on the dashboard and in the links list.",
  p1_role: "Off ignores the port and never keys its radio.",
  cos_src: "How the node knows the radio is receiving a signal: the mini-DIN COS pin (6), VOX, or a CTCSS tone decoded from the audio. CTCSS decode needs the port's RX jumper on pin 4 (flat audio).",
  p2_cos_src: "How the node knows the radio is receiving a signal: the mini-DIN COS pin (6), VOX, or a CTCSS tone decoded from the audio. CTCSS decode needs the port's RX jumper on pin 4 (flat audio).",
  p2_role: "Link radio: a simplex radio to another site. It waits for a clear channel before keying and never repeats its own receive audio. Hotspot or repeater: a second local radio, set up like port 1.",
  p2_node: "Port 2 acts as a node linked to this one, as a second node on an AllStarLink server would. Use a private number (1000-1999): *3 and this number links it, *2 monitors it, *1 drops it.",
  p2_connect: "Monitor: port 1 and the network hear port 2, but port 2 hears nothing from here.",
  p2_net_audio: "Off: port 2 carries port 1's local traffic only, not audio from linked nodes.",
  p2_clear_wait_s: "Before keying the link radio, wait while the far end is still talking, up to this long. Keeps both ends of a simplex link from doubling.",
  p2_dtmf: "Used while port 2 is on. Link and status only lets the far site connect and drop nodes and ask for status, but not change control-operator settings.",
  id_mode: "Choose \"The radio or repeater IDs itself\" when the repeater on this port has its own controller doing the ID. The FCC wants every transmitter identified.",
  p2_id_mode: "A link radio is its own transmitter and needs its own ID: the node IDs it on its own timer, only when it has transmitted.",
  stuck_cos_min: "A carrier held longer than this is ignored until it drops, so a radio left with its squelch open can't hold the repeater and the network.",
  p2_stuck_cos_min: "A carrier held longer than this is ignored until it drops.",
  ct_port_on: "Lets users tell a talker on the other port from a talker on a linked node. Off: they get the link tone.",
  telem_ports: "Where connect and drop announcements and command replies are sent. Each port's own ID and time-out messages always go on that port.",
  con_mic_to: "The front-panel mic always talks to linked nodes; this picks which radio ports transmit it too.",
  dtmf_phone: "Commands keyed on a connected phone app's keypad (DVSwitch Mobile, IAXRpt).",
  dtmf_link: "Commands a linked node's user sends to this node, the way AllStar nodes pass DTMF between them.",
  cos_active_high: "On if the radio's COS line goes high when it hears a signal.",
  ctcss_tx_hz: "Sub-audible tone mixed into transmit audio. 0 for none.",
  rx_gain_db: "Adjust until a normal voice peaks around -12 dBFS on the RX meter.",
  tx_gain_db: "Set with the 10 s PTT test and a deviation meter.",
  kmic_enable: "On when a hand mic or speaker mic is plugged in. Off ignores the mic jack; the panel speaker still plays.",
  con_hear: "What the panel speaker and a speaker mic's speaker play.",
  kmic_ptt_style: "Most speaker mics ground the sleeve. Leave on automatic unless PTT misbehaves.",
  panel_spk: "Also DTMF *01 (off) and *02 (on). The volume knob sets both the panel speaker and a speaker mic's speaker.",
  alt_hang_ms: "Used instead of the hang time after DTMF *919, until *920 or a restart.",
  lnkact_enable: "If nobody keys up on the radio for this long after a link connects, the node runs the command below (like AllStarLink's link activity timer). It sends LAT 30 in CW 30 seconds before.",
  lnkact_macro: "A command or macro code. *806 disconnects all links.",
  telem_mode: "Link connects and drops, status replies and command replies, spoken or in CW (Announce in, below). AllStarLink's usual setting is only after a command.",
  telem_holdoff: "Holds announcements until nobody is talking on the radio or a link.",
  telem_duck_db: "How much quieter an announcement is when it goes out over someone talking.",
  duplex: "Mode 2 is a normal repeater. Mode 3 is for a repeater that repeats by itself (its own controller). Mode 0 or 1 is a simplex node.",
  p2_duplex: "A simplex link radio or hotspot uses 0 (no tones) or 1 (courtesy tones).",
  tot_s: "Stops repeating a user who talks longer than this.",
  tx_max_s: "The transmit time-out. After this long keyed without a break, the node stops transmitting until the input has been quiet for 1 second, then sends TOT in CW.",
  id_interval_s: "FCC rules require an ID at least every 10 minutes while in use.",
  id_idle_s: "Also IDs after this long with nothing on the air. 0 turns it off.",
  id_ctcss: "Off: listeners with tone squelch won't hear the ID, unless it lands on traffic.",
  id_idle_ctcss: "Off: listeners with tone squelch won't hear the idle ID.",
  cw_id: "Uses the callsign when blank.",
  dtmf_mute: "Keeps command tones off the air and off the links.",
  public_dash: "Anyone on your network can see the dashboard without logging in.",
  status_led: "The green status and red TX lights on the front panel. Turn them off for a dark room or to save a little power.",
  wifi_tx_dbm: "Lower power means less RF getting into the radio audio. 17 dBm suits a node in the same room as the access point; raise it if the signal is weak.",
};

/** Common POSIX time zones; "Other" lets the user type any string. */
export const TIME_ZONES = [
  ["US Eastern", "EST5EDT,M3.2.0,M11.1.0"],
  ["US Central", "CST6CDT,M3.2.0,M11.1.0"],
  ["US Mountain", "MST7MDT,M3.2.0,M11.1.0"],
  ["US Mountain, Arizona (no DST)", "MST7"],
  ["US Pacific", "PST8PDT,M3.2.0,M11.1.0"],
  ["US Alaska", "AKST9AKDT,M3.2.0,M11.1.0"],
  ["US Hawaii", "HST10"],
  ["Canada Atlantic", "AST4ADT,M3.2.0,M11.1.0"],
  ["Canada Newfoundland", "NST3:30NDT,M3.2.0,M11.1.0"],
  ["UTC", "UTC0"],
  ["UK and Ireland", "GMT0BST,M3.5.0/1,M10.5.0"],
  ["Central Europe", "CET-1CEST,M3.5.0,M10.5.0/3"],
  ["Eastern Europe", "EET-2EEST,M3.5.0/3,M10.5.0/4"],
  ["Australia Eastern (Sydney)", "AEST-10AEDT,M10.1.0,M4.1.0/3"],
  ["Australia Eastern (Brisbane)", "AEST-10"],
  ["New Zealand", "NZST-12NZDT,M9.5.0,M4.1.0/3"],
  ["Japan", "JST-9"],
];

/** Settings that only matter for some choices of another setting. */
export const VISIBILITY = {
  voice_db: config => config.telem_voice == 1 || !!config.id_voice,
  ip: config => config.static_ip == 1,
  netmask: config => config.static_ip == 1,
  gateway: config => config.static_ip == 1,
  dns: config => config.static_ip == 1,
  autoconnect_mon: config => !!config.autoconnect,
  id_idle_ctcss: config => config.id_idle_s > 0,
  reg_enable: config => config.net_mode == 0,
  stats_enable: config => config.net_mode == 0,
  // carrier detect: 0 none, 1 COS pin, 2 VOX, 3 CTCSS (firmware decode)
  cos_active_high: config => config.cos_src == 1,
  ctcss_and_cos: config => config.cos_src == 1,
  ctcss_rx_hz: config => config.cos_src == 3 || config.ctcss_and_cos,
  vox_db: config => config.cos_src == 2,
  vox_hang_ms: config => config.cos_src == 2,
  ctcss_tx_db: config => config.ctcss_tx_hz > 0,
  p2_cos_active_high: config => config.p2_role > 0 && config.p2_cos_src == 1,
  p2_ctcss_and_cos: config => config.p2_role > 0 && config.p2_cos_src == 1,
  p2_ctcss_rx_hz: config => config.p2_role > 0 && (config.p2_cos_src == 3 || config.p2_ctcss_and_cos),
  p2_vox_db: config => config.p2_role > 0 && config.p2_cos_src == 2,
  p2_vox_hang_ms: config => config.p2_role > 0 && config.p2_cos_src == 2,
  p2_ctcss_tx_db: config => config.p2_role > 0 && config.p2_ctcss_tx_hz > 0,
  p2_clear_wait_s: config => config.p2_role == 1,
  lnkact_s: config => !!config.lnkact_enable,
  lnkact_macro: config => !!config.lnkact_enable,
  telem_holdoff: config => config.telem_mode > 0,
  telem_duck_db: config => config.telem_mode > 0,
  kmic_ptt_style: config => config.kmic_enable == 1,
  mic_gain_db: config => config.kmic_enable == 1,
  dtmf_mic: config => config.kmic_enable == 1,
};

// Serial port settings show only while the pass-through or radio control is on.
for (const key of ["ser_tcp_port", "ser_allow"]) {
  VISIBILITY[key] = config => !!config.ser_enable;
}
for (const key of ["ser_baud", "ser_line", "ser_format"]) {
  VISIBILITY[key] = config => !!config.ser_enable || !!config.cat_profile;
}
VISIBILITY.cat_civ_addr = config => !!config.cat_profile;
VISIBILITY.cat_poll_ms = config => !!config.cat_profile;

// Port 2's other settings show only while port 2 is on.
for (const key of [
  "p2_label", "p2_node", "p2_connect", "p2_net_audio", "p2_cos_src", "p2_ctcss_tx_hz",
  "p2_rx_gain_db", "p2_tx_gain_db", "p2_rx_deemph", "p2_tx_preemph", "p2_duplex",
  "p2_hang_ms", "p2_tot_s", "p2_tx_max_s", "p2_id_mode", "p2_stuck_cos_min",
]) {
  VISIBILITY[key] = config => config.p2_role > 0;
}

/** Two-choice lists shown as an on/off switch: off is choice 0, on is choice 1. */
export const SWITCH_KEYS = ["kmic_enable"];

/**
 * On/off settings shown together as one list. The node still stores each
 * key; a choice sets them all ([network, port 1, port 2] here).
 */
export const COMBINED = {
  con_hear: {
    label: "Speaker plays",
    keys: ["con_hear_net", "con_hear_p1", "con_hear_p2"],
    choices: [
      ["The network and both ports", [1, 1, 1]],
      ["The network only", [1, 0, 0]],
      ["The network and port 1", [1, 1, 0]],
      ["The network and port 2", [1, 0, 1]],
      ["Both ports, not the network", [0, 1, 1]],
      ["Port 1 only", [0, 1, 0]],
      ["Port 2 only", [0, 0, 1]],
      ["Nothing", [0, 0, 0]],
    ],
  },
};

/** The choice that matches the stored keys of a combined setting. */
export function combinedChoice(key, config) {
  const { keys, choices } = COMBINED[key];
  const bits = keys.map(member => (config[member] ? 1 : 0)).join();
  return Math.max(0, choices.findIndex(([, set]) => set.join() === bits));
}

/** The stored keys for one choice of a combined setting. */
export function combinedValues(key, choice) {
  const { keys, choices } = COMBINED[key];
  const set = (choices[choice] || choices[0])[1];
  return Object.fromEntries(keys.map((member, index) => [member, !!set[index]]));
}

/**
 * The settings as the page lists them: the keys of a combined setting
 * become one "combined" field, where the first of them is in the schema.
 */
export function displayFields(schema) {
  const fields = [];
  for (const field of schema) {
    const name = Object.keys(COMBINED).find(key => COMBINED[key].keys.includes(field.key));
    if (!name) fields.push(field);
    else if (!fields.some(item => item.key === name)) {
      fields.push({ key: name, type: "combined", group: field.group, label: COMBINED[name].label });
    }
  }
  return fields;
}

/** Which section a schema field is shown in. */
export function sectionOf(field) {
  return KEY_SECTIONS[field.key] ?? GROUP_SECTIONS[field.group] ?? "other";
}
