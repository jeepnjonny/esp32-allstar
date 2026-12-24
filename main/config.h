// SPDX-License-Identifier: GPL-3.0-or-later
// Node configuration. Plain settings live in one versioned JSON blob in NVS
// (NVS writes are atomic). Secrets live in a separate NVS namespace and are
// never included in exports unless asked.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "cJSON.h"
#include "cmd_table.h"

#define CFG_MAX_PEERS      16
#define CFG_MAX_PHONES     8
#define CFG_MAX_MACROS     10
#define CFG_MACRO_CMDS     8  // commands one macro may run
#define CFG_CT_SEGS        4
#define CFG_MAX_DTMF_USERS 8
#define CFG_MAX_QUICK      6
#define CFG_CAT_PROFILE_MAX 15  // cat_profile ID characters

typedef struct {
    char node[12];
    char name[24];
    char host[64];
    uint16_t port;
} cfg_peer_t;  // name: optional label
typedef struct {
    char user[24];
    char callsign[16];
    bool enabled;
} cfg_phone_t;
typedef struct {
    char code[8];
    char cmd[48];
} cfg_macro_t;  // cmd: up to CFG_MACRO_CMDS commands, like "*32000*81"
typedef struct {
    uint16_t f1, f2, ms;
} cfg_ct_seg_t;
typedef struct {
    char id[5];
    char name[16];
} cfg_dtmf_user_t;  // DTMF login: 4-digit ID, its key is a secret
typedef struct {
    char label[16];
    char cmd[32];
} cfg_quick_t;  // dashboard Quick commands button

enum { COS_NONE, COS_PIN, COS_VOX, COS_CTCSS };
enum { ID_CONTROLLER, ID_RADIO, ID_OFF };
enum { P2_OFF, P2_LINK, P2_HOTSPOT };
enum { P2_DTMF_OFF, P2_DTMF_ALL, P2_DTMF_LINK };
enum { MIC_ALL, MIC_NET, MIC_NET_P1, MIC_NET_P2 };
enum { TELEM_BOTH, TELEM_P1, TELEM_P2 };
enum { NET_INTERNET, NET_AREDN };
enum { IFACE_WIFI, IFACE_ETH, IFACE_ETH_WIFI };
enum { KMIC_AUTO, KMIC_SLEEVE, KMIC_MICLINE };

// clang-format off
// X(key, type, member, default, min, max, group, label, options)
//   type: S string, B bool, I int, F float, E enum (int with options "a|b|c")
#define CONFIG_FIELDS(X) \
    X(node,            S, node,            "",       0, 0,    "AllStar",  "Node number", "") \
    X(callsign,        S, callsign,        "",       0, 0,    "AllStar",  "Callsign", "") \
    X(iax_port,        I, iax_port,        4569,     1024, 65535, "AllStar", "IAX2 UDP port", "") \
    X(reg_enable,      B, reg_enable,      1,        0, 1,    "AllStar",  "Register with AllStarLink", "") \
    X(stats_enable,    B, stats_enable,    1,        0, 1,    "AllStar",  "Post stats to stats.allstarlink.org", "") \
    X(autoconnect,     S, autoconnect,     "",       0, 0,    "AllStar",  "Auto-connect node at boot", "") \
    X(autoconnect_mon, B, autoconnect_mon, 0,        0, 1,    "AllStar",  "Auto-connect as monitor only", "") \
    X(max_links,       I, max_links,       6,        1, 10,   "AllStar",  "Maximum links", "") \
    X(allow_list,      S, allow_list,      "",       0, 0,    "AllStar",  "Allow only these nodes (comma list, empty = all)", "") \
    X(deny_list,       S, deny_list,       "",       0, 0,    "AllStar",  "Deny these nodes (comma list)", "") \
    X(lnkact_enable,   B, lnkact_enable,   0,        0, 1,    "AllStar",  "Link activity timer", "") \
    X(lnkact_s,        I, lnkact_s,        1800,     60, 86400, "AllStar", "Link activity time (s)", "") \
    X(lnkact_macro,    S, lnkact_macro,    "*806",   0, 0,    "AllStar",  "Command to run when it runs out", "") \
    X(require_token,   B, require_token,   1,        0, 1,    "AllStar",  "Require IAX2 call tokens on inbound calls", "") \
    X(net_mode,        E, net_mode,        0,        0, 1,    "Network",  "Network mode", "Internet (ASL registration)|AREDN mesh (static peers, no registration)") \
    X(net_iface,       E, net_iface,       0,        0, 2,    "Network",  "Connection", "WiFi|Ethernet add-on|Ethernet, with WiFi as backup") \
    X(wifi_tx_dbm,     I, wifi_tx_dbm,     17,       8, 20,   "Network",  "WiFi transmit power (dBm)", "") \
    X(hostname,        S, hostname,        "allstar-node", 0, 0, "Network", "Hostname", "") \
    X(static_ip,       E, static_ip,       0,        0, 1,    "Network",  "IP address", "Automatic (DHCP)|Static") \
    X(ip,              S, ip,              "",       0, 0,    "Network",  "Static IP address", "") \
    X(netmask,         S, netmask,         "255.255.255.0", 0, 0, "Network", "Netmask", "") \
    X(gateway,         S, gateway,         "",       0, 0,    "Network",  "Gateway", "") \
    X(dns,             S, dns,             "",       0, 0,    "Network",  "DNS server", "") \
    X(ntp,             S, ntp,             "pool.ntp.org", 0, 0, "Network", "NTP server", "") \
    X(tz,              S, tz,              "MST7MDT,M3.2.0,M11.1.0", 0, 0, "Network", "Time zone (POSIX TZ)", "") \
    X(p1_label,        S, p1_label,        "Port 1", 0, 0,  "Port 1", "Name shown on the dashboard", "") \
    X(p1_role,         E, p1_role,         1,        0, 1,    "Port 1", "Port 1", "Off|Repeater or hotspot") \
    X(cos_src,         E, cos_src,         1,        0, 3,    "Port 1", "Carrier detect", "None|COS pin|VOX|CTCSS (firmware decode)") \
    X(cos_active_high, B, cos_active_high, 1,        0, 1,    "Port 1", "COS active high", "") \
    X(ctcss_and_cos,   B, ctcss_and_cos,   0,        0, 1,    "Port 1", "Also require CTCSS with COS", "") \
    X(ctcss_rx_hz,     F, ctcss_rx_hz,     100.0,    0, 260,  "Port 1", "CTCSS decode tone (Hz)", "") \
    X(ctcss_tx_hz,     F, ctcss_tx_hz,     0,        0, 260,  "Port 1", "CTCSS encode tone into TX audio (Hz, 0 = off)", "") \
    X(ctcss_tx_db,     F, ctcss_tx_db,     -20,      -40, 0,  "Port 1", "CTCSS encode level (dBFS)", "") \
    X(vox_db,          F, vox_db,          -35,      -60, -5, "Port 1", "VOX threshold (dBFS)", "") \
    X(vox_hang_ms,     I, vox_hang_ms,     800,      100, 5000, "Port 1", "VOX hang (ms)", "") \
    X(rx_gain_db,      F, rx_gain_db,      0,        -20, 20, "Port 1", "RX gain (dB)", "") \
    X(tx_gain_db,      F, tx_gain_db,      -6,       -40, 6,  "Port 1", "TX gain (dB)", "") \
    X(rx_deemph,       B, rx_deemph,       0,        0, 1,    "Port 1", "De-emphasize RX audio", "") \
    X(tx_preemph,      B, tx_preemph,      0,        0, 1,    "Port 1", "Pre-emphasize TX audio", "") \
    X(kmic_enable,     E, kmic_enable,     1,        0, 1,    "Front panel audio", "Microphone", "None (ignore the mic jack)|Hand mic or speaker mic") \
    X(kmic_ptt_style,  E, kmic_ptt_style,  0,        0, 2,    "Front panel audio", "Mic PTT wiring", "Detect automatically|PTT grounds the sleeve|PTT pulls down the mic line") \
    X(mic_gain_db,     F, mic_gain_db,     0,        -20, 20, "Front panel audio", "Mic gain (dB)", "") \
    X(panel_spk,       B, panel_spk,       1,        0, 1,    "Front panel audio", "Panel speaker", "") \
    X(con_mic_to,      E, con_mic_to,      0,        0, 3,    "Front panel audio", "Mic talks on", "The network and both ports|The network only|The network and port 1|The network and port 2") \
    X(con_hear_p1,     B, con_hear_p1,     1,        0, 1,    "Front panel audio", "Speaker plays port 1", "") \
    X(con_hear_p2,     B, con_hear_p2,     1,        0, 1,    "Front panel audio", "Speaker plays port 2", "") \
    X(con_hear_net,    B, con_hear_net,    1,        0, 1,    "Front panel audio", "Speaker plays the network", "") \
    X(duplex,          E, duplex,          2,        0, 4,    "Port 1", "Duplex mode", "0 Half duplex node (no tones)|1 Half duplex with tones|2 Full duplex repeater|3 Full duplex, no local repeat|4 Full duplex, courtesy tone only") \
    X(hang_ms,         I, hang_ms,         1500,     0, 10000, "Port 1", "Hang time (ms)", "") \
    X(alt_hang_ms,     I, alt_hang_ms,     4000,     0, 10000, "Port 1", "Alternate hang time (ms)", "") \
    X(tot_s,           I, tot_s,           120,      10, 170, "Port 1", "RX timeout timer (s)", "") \
    X(tx_max_s,        I, tx_max_s,        120,      30, 600, "Port 1", "TX time-out (s)", "") \
    X(id_mode,         E, id_mode,         0,        0, 2,    "Port 1", "Station ID", "This controller IDs|The radio or repeater IDs itself|Off") \
    X(stuck_cos_min,   I, stuck_cos_min,   10,       0, 120,  "Port 1", "Stuck COS lockout (min, 0 = off)", "") \
    X(p2_label,        S, p2_label,        "Port 2", 0, 0,  "Port 2", "Name shown on the dashboard", "") \
    X(p2_role,         E, p2_role,         0,        0, 2,    "Port 2", "Port 2", "Off|Link radio (simplex RF link)|Hotspot or repeater") \
    X(p2_node,         S, p2_node,         "1999",   0, 0,    "Port 2", "Private node number", "") \
    X(p2_connect,      E, p2_connect,      1,        0, 2,    "Port 2", "At start-up", "Stay disconnected|Connect (transceive)|Connect (monitor)") \
    X(p2_net_audio,    B, p2_net_audio,    1,        0, 1,    "Port 2", "Send network audio to this port", "") \
    X(p2_clear_wait_s, I, p2_clear_wait_s, 3,        0, 10,   "Port 2", "Clear-channel wait before keying (s, 0 = off)", "") \
    X(p2_cos_src,      E, p2_cos_src,      1,        0, 3,    "Port 2", "Carrier detect", "None|COS pin|VOX|CTCSS (firmware decode)") \
    X(p2_cos_active_high, B, p2_cos_active_high, 1,  0, 1,    "Port 2", "COS active high", "") \
    X(p2_ctcss_and_cos, B, p2_ctcss_and_cos, 0,      0, 1,    "Port 2", "Also require CTCSS with COS", "") \
    X(p2_ctcss_rx_hz,  F, p2_ctcss_rx_hz,  100.0,    0, 260,  "Port 2", "CTCSS decode tone (Hz)", "") \
    X(p2_ctcss_tx_hz,  F, p2_ctcss_tx_hz,  0,        0, 260,  "Port 2", "CTCSS encode tone into TX audio (Hz, 0 = off)", "") \
    X(p2_ctcss_tx_db,  F, p2_ctcss_tx_db,  -20,      -40, 0,  "Port 2", "CTCSS encode level (dBFS)", "") \
    X(p2_vox_db,       F, p2_vox_db,       -35,      -60, -5, "Port 2", "VOX threshold (dBFS)", "") \
    X(p2_vox_hang_ms,  I, p2_vox_hang_ms,  800,      100, 5000, "Port 2", "VOX hang (ms)", "") \
    X(p2_rx_gain_db,   F, p2_rx_gain_db,   0,        -20, 20, "Port 2", "RX gain (dB)", "") \
    X(p2_tx_gain_db,   F, p2_tx_gain_db,   -6,       -40, 6,  "Port 2", "TX gain (dB)", "") \
    X(p2_rx_deemph,    B, p2_rx_deemph,    0,        0, 1,    "Port 2", "De-emphasize RX audio", "") \
    X(p2_tx_preemph,   B, p2_tx_preemph,   0,        0, 1,    "Port 2", "Pre-emphasize TX audio", "") \
    X(p2_duplex,       E, p2_duplex,       0,        0, 4,    "Port 2", "Duplex mode", "0 Half duplex node (no tones)|1 Half duplex with tones|2 Full duplex repeater|3 Full duplex, no local repeat|4 Full duplex, courtesy tone only") \
    X(p2_hang_ms,      I, p2_hang_ms,      500,      0, 10000, "Port 2", "Hang time (ms)", "") \
    X(p2_tot_s,        I, p2_tot_s,        120,      10, 170, "Port 2", "RX timeout timer (s)", "") \
    X(p2_tx_max_s,     I, p2_tx_max_s,     120,      30, 600, "Port 2", "TX time-out (s)", "") \
    X(p2_id_mode,      E, p2_id_mode,      0,        0, 2,    "Port 2", "Station ID", "This controller IDs|The radio or repeater IDs itself|Off") \
    X(p2_stuck_cos_min, I, p2_stuck_cos_min, 10,     0, 120,  "Port 2", "Stuck COS lockout (min, 0 = off)", "") \
    X(id_interval_s,   I, id_interval_s,   570,      60, 600, "Repeater", "In-Use ID interval (s)", "") \
    X(id_ctcss,        B, id_ctcss,        1,        0, 1,    "Repeater", "Send CTCSS with the in-use ID", "") \
    X(id_idle_s,       I, id_idle_s,       0,        0, 86400, "Repeater", "Idle ID interval (0 = off) (s)", "") \
    X(id_idle_ctcss,   B, id_idle_ctcss,   0,        0, 1,    "Repeater", "Send CTCSS with the idle ID", "") \
    X(id_polite_s,     I, id_polite_s,     30,       0, 30,  "Repeater", "Wait for a gap before ID (s)", "") \
    X(cw_id,           S, cw_id,           "",       0, 0,    "Repeater", "CW ID text", "") \
    X(cw_wpm,          I, cw_wpm,          20,       5, 40,   "Repeater", "CW speed (WPM)", "") \
    X(cw_pitch,        I, cw_pitch,        800,      300, 1500, "Repeater", "CW pitch (Hz)", "") \
    X(cw_db,           F, cw_db,           -18,      -40, 0,  "Repeater", "CW / tone level (dBFS)", "") \
    X(ct_delay_ms,     I, ct_delay_ms,     300,      0, 2000, "Repeater", "Courtesy tone delay (ms)", "") \
    X(ct_port_on,      B, ct_port_on,      0,        0, 1,    "Repeater", "Separate courtesy tone for audio from the other port", "") \
    X(telem_mode,      E, telem_mode,      2,        0, 2,    "Announcements", "Announcements", "Off|On|Only after a command, for 2 minutes") \
    X(telem_ports,     E, telem_ports,     1,        0, 2,    "Announcements", "Announce on", "Both ports|Port 1 only|Port 2 only") \
    X(telem_holdoff,   B, telem_holdoff,   0,        0, 1,    "Announcements", "Wait until nobody is talking", "") \
    X(telem_duck_db,   F, telem_duck_db,   -15,      -40, 0,  "Announcements", "Level over a talker (dB)", "") \
    X(telem_voice,     E, telem_voice,     1,        0, 1,    "Announcements", "Announce in", "CW|Voice") \
    X(voice_db,        F, voice_db,        -6,       -30, 6,  "Announcements", "Voice level (dB)", "") \
    X(id_voice,        B, id_voice,        0,        0, 1,    "Announcements", "Voice ID", "") \
    X(dtmf_rf,         B, dtmf_rf,         1,        0, 1,    "DTMF", "Accept commands from port 1", "") \
    X(p2_dtmf,         E, p2_dtmf,         2,        0, 2,    "DTMF", "Accept commands from port 2", "No|All commands|Link and status commands only") \
    X(dtmf_mic,        B, dtmf_mic,        1,        0, 1,    "DTMF", "Accept commands from the front-panel mic", "") \
    X(dtmf_phone,      B, dtmf_phone,      1,        0, 1,    "DTMF", "Accept commands from phone apps", "") \
    X(dtmf_link,       B, dtmf_link,       1,        0, 1,    "DTMF", "Accept commands from linked nodes", "") \
    X(dtmf_mute,       B, dtmf_mute,       1,        0, 1,    "DTMF", "Mute DTMF tones in repeat and link audio", "") \
    X(public_dash,     B, public_dash,     0,        0, 1,    "System", "Read-only dashboard without login", "") \
    X(status_led,      B, status_led,      1,        0, 1,    "System", "Front-panel lights", "") \
    X(cat_profile,     S, cat_profile,     "",       0, CFG_CAT_PROFILE_MAX, "Serial",  "Radio to control", "") \
    X(cat_civ_addr,    S, cat_civ_addr,    "",       0, 0,    "Serial",  "CI-V address (hex, blank = the radio's default)", "") \
    X(cat_poll_ms,     I, cat_poll_ms,     1000,     250, 10000, "Serial","Read the radio every (ms)", "") \
    X(ser_enable,      B, ser_enable,      0,        0, 1,    "Serial",  "TCP to serial pass-through", "") \
    X(ser_tcp_port,    I, ser_tcp_port,    4001,     1024, 65535, "Serial", "TCP port", "") \
    X(ser_baud,        E, ser_baud,        3,        0, 7,    "Serial",  "Baud rate", "1200|2400|4800|9600|19200|38400|57600|115200") \
    X(ser_line,        E, ser_line,        0,        0, 2,    "Serial",  "Radio connection", "3.5 mm (TX and RX)|3.5 mm, Icom CI-V (one wire)|3.5 mm (TX and RX), inverted") \
    X(ser_format,      E, ser_format,      0,        0, 2,    "Serial",  "Data format", "8N1|8N2|8E1") \
    X(ser_allow,       E, ser_allow,       0,        0, 1,    "Serial",  "Accept connections from", "Local network only|Any address") \
    X(sched_enable,    B, sched_enable,    1,        0, 1,    "Scheduler", "Scheduler on at start-up", "") \
    X(dash_tiles,      L, dash_tiles,      "connect,dtmf,links,radio,radio2,panel,node", 0, 0, "Dashboard", "Dashboard tiles, in order", "")
// clang-format on

typedef struct {
#define X_S(m)                           char m[64];
#define X_L(m)                           char m[128];  // long: the tile list can pass 64
#define X_B(m)                           bool m;
#define X_I(m)                           int m;
#define X_F(m)                           float m;
#define X_E(m)                           int m;
#define X(key, t, m, d, mn, mx, g, l, o) X_##t(m)
    CONFIG_FIELDS(X)
#undef X
    cfg_peer_t peers[CFG_MAX_PEERS];
    cfg_phone_t phones[CFG_MAX_PHONES];
    cfg_macro_t macros[CFG_MAX_MACROS];
    cfg_cmd_t cmds[CFG_MAX_CMDS];
    cfg_dtmf_user_t dtmf_users[CFG_MAX_DTMF_USERS];
    cfg_quick_t quick[CFG_MAX_QUICK];
    cfg_ct_seg_t ct_local[CFG_CT_SEGS];
    cfg_ct_seg_t ct_link[CFG_CT_SEGS];
    cfg_ct_seg_t ct_port[CFG_CT_SEGS];  // audio from the other port (ct_port on)
} node_config_t;

// Settings are double-buffered: tasks read the live copy through g_cfg
// while a change is built in the spare copy, then one pointer write swaps
// them. A task reading a text setting (callsign, node number) mid-save sees
// all of the old value or all of the new one, never a mix.
extern node_config_t *volatile g_cfg_p;
#define g_cfg (*g_cfg_p)

void config_init(void);       // load or defaults
bool config_save(void);       // write current g_cfg (deferred while transmitting)
void config_tick(void);       // main loop: finish a deferred save
void config_save_soon(void);  // save once g_cfg has been still for 2 s
void config_defaults(node_config_t *c);
cJSON *config_to_json(const node_config_t *c);
// Apply fields present in j onto c (partial updates allowed). Returns false
// and fills err on validation failure; c is untouched in that case.
bool config_from_json(node_config_t *c, const cJSON *j, char *err, int errlen);
// Apply a partial update to the live settings (through the spare buffer).
bool config_apply_json(const cJSON *j, char *err, int errlen);
bool config_check_keys(const cJSON *j, char *err, int errlen);                        // API edits only
bool config_ct_from_json(const cJSON *a, cfg_ct_seg_t *segs, char *err, int errlen);  // CFG_CT_SEGS
cJSON *config_schema_json(void);
cJSON *config_actions_json(void);  // command actions for the UI
uint32_t config_generation(void);  // bumps on every change
void config_mark_changed(void);

// One radio port's settings, gathered from the flat setting list (port 1
// keeps the original setting names, port 2's start with p2_).
typedef struct {
    bool on;
    int cos_src;
    bool cos_active_high, ctcss_and_cos, rx_deemph, tx_preemph;
    float ctcss_rx_hz, ctcss_tx_hz, ctcss_tx_db, vox_db, rx_gain_db, tx_gain_db;
    int vox_hang_ms, duplex, hang_ms, alt_hang_ms, tot_s, tx_max_s, id_mode, stuck_cos_min;
    int clear_wait_s;  // 0 unless port 2 is a link radio
} port_cfg_t;
void port_cfg_get(int port, port_cfg_t *pc);

// Secrets (NVS namespace "secrets")
bool secret_get(const char *key, char *out, size_t cap);
bool secret_set(const char *key, const char *val);
bool secret_erase(const char *key);

// NVS key of a phone user's password. NVS keys hold 15 characters at most, so
// "ph_<user>" is used up to 12 characters (as before, stored passwords keep
// working) and a longer name gets "pk" and 8 hex digits of its hash.
#define PHONE_KEY_MAX 16
void phone_secret_key(const char *user, char key[PHONE_KEY_MAX]);
void config_factory_reset(void);
