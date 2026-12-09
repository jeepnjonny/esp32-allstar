/**
 * Presentation data for the settings page: which section a setting belongs
 * to, the hint under its name, when it is shown, and the time zone list.
 * The settings themselves come from /api/schema.
 */

/** Sections in sidebar order. */
export const SETTINGS_SECTIONS = [
  ["allstar", "AllStar node"],
  ["network", "Network"],
  ["radio", "Radio port"],
  ["repeater", "Repeater and ID"],
  ["voice", "Announcements and voice"],
  ["tones", "Courtesy tones"],
  ["panel", "Front panel"],
  ["dtmf", "DTMF commands"],
  ["access", "Peers and access"],
];

/** Most settings follow their schema group; these groups move together. */
export const GROUP_SECTIONS = {
  AllStar: "allstar",
  Network: "network",
  "Radio port": "radio",
  "Radio module": "radio",
  Repeater: "repeater",
  Announcements: "voice",
  "Front panel audio": "panel",
  DTMF: "dtmf",
  System: "panel",
  Dashboard: "",
};

/** Single settings that live in a different section than their group. */
export const KEY_SECTIONS = {
  ct_delay_ms: "tones",
  status_led: "panel",
  public_dash: "access",
  allow_list: "access",
  deny_list: "access",
  require_token: "access",
};

export const GROUP_TITLES = {
  "Radio module": "Built-in radio module (SA818 / DRA818)",
};

/** Rarely changed settings: folded under Advanced at the bottom of a card. */
export const ADVANCED_KEYS = [
  "iax_port", "max_links", "require_token", "wifi_tx_dbm", "hostname", "ntp",
  "ctcss_enc_pin", "rx_deemph", "tx_preemph", "id_ctcss", "id_idle_ctcss",
  "id_polite_s", "cw_wpm", "cw_pitch", "cw_db", "alt_hang_ms", "telem_holdoff",
  "telem_duck_db", "kmic_ptt_style", "module_filters",
];

/** Short explanations shown under a setting's name. */
export const HINTS = {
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
  tz: "POSIX time zone string. The default is US Mountain time.",
  rx_sel: "Which radio audio pin feeds the node. Firmware CTCSS decode needs flat audio.",
  cos_src: "How the node knows the radio is receiving a signal. Choose VOX to see the VOX threshold and hang time, or a CTCSS option to set the tone.",
  dtmf_phone: "Commands keyed on a connected phone app's keypad (DVSwitch Mobile, IAXRpt).",
  dtmf_link: "Commands a linked node's user sends to this node, the way AllStar nodes pass DTMF between them.",
  cos_active_high: "On if the radio's COS line goes high when it hears a signal.",
  ctcss_tx_hz: "Sub-audible tone mixed into transmit audio. 0 for none.",
  rx_gain_db: "Adjust until a normal voice peaks around -12 dBFS on the RX meter.",
  tx_gain_db: "Set with the 10 s PTT test and a deviation meter.",
  kmic_enable: "Choose None when nothing is plugged into the mic jack. The panel speaker still plays.",
  kmic_ptt_style: "Most speaker mics ground the sleeve. Leave on automatic unless PTT misbehaves.",
  spk_gain_db: "Sets both the panel speaker and a speaker mic's speaker, and takes effect as you move it. Also on the dashboard. A plugged-in speaker mic always plays.",
  panel_spk: "Also DTMF *01 (off) and *02 (on).",
  alt_hang_ms: "Used instead of the hang time after DTMF *919, until *920 or a restart.",
  lnkact_enable: "If nobody keys up on the radio for this long after a link connects, the node runs the command below (like AllStarLink's link activity timer). It sends LAT 30 in CW 30 seconds before.",
  lnkact_macro: "A command or macro code. *806 disconnects all links.",
  telem_mode: "Link connects and drops, status replies and command replies, spoken or in CW (Announce in, below). AllStarLink's usual setting is only after a command.",
  telem_holdoff: "Holds announcements until nobody is talking on the radio or a link.",
  telem_duck_db: "How much quieter an announcement is when it goes out over someone talking.",
  duplex: "Mode 2 is a normal repeater. Mode 0 is a simplex node.",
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
  module_enable: "Turn on if an SA818 or DRA818 module is soldered on the board. Also set RX audio source to Built-in radio module and Carrier detect source to COS on mini-DIN.",
  module_rx_mhz: "Must suit the module: 134-174 MHz for VHF, 400-480 MHz for UHF.",
  module_squelch: "Higher needs a stronger signal to open. 0 leaves the squelch open.",
  module_volume: "The module's own audio output level. Fine-tune with RX gain.",
  module_high_power: "1 W only with the DC input connected. On USB power the module stays at 0.5 W.",
  module_filters: "Leave off: the node's own audio filters already do this.",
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
  cos_active_high: config => config.cos_src == 1 || config.cos_src == 2,
  ctcss_and_cos: config => config.cos_src == 1 || config.cos_src == 2,
  ctcss_rx_hz: config => config.cos_src == 5 || config.ctcss_and_cos,
  vox_db: config => config.cos_src == 3,
  vox_hang_ms: config => config.cos_src == 3,
  ctcss_tx_db: config => config.ctcss_tx_hz > 0,
  lnkact_s: config => !!config.lnkact_enable,
  lnkact_macro: config => !!config.lnkact_enable,
  telem_holdoff: config => config.telem_mode > 0,
  telem_duck_db: config => config.telem_mode > 0,
  kmic_ptt_style: config => config.kmic_enable == 1,
  mic_gain_db: config => config.kmic_enable == 1,
  dtmf_mic: config => config.kmic_enable == 1,
};

for (const key of [
  "module_rx_mhz", "module_tx_mhz", "module_rx_tone", "module_tx_tone",
  "module_squelch", "module_bw", "module_volume", "module_high_power",
  "module_filters",
]) {
  VISIBILITY[key] = config => !!config.module_enable;
}

/** Which section a schema field is shown in. */
export function sectionOf(field) {
  return KEY_SECTIONS[field.key] ?? GROUP_SECTIONS[field.group] ?? "other";
}
