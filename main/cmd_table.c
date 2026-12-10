// SPDX-License-Identifier: GPL-3.0-or-later
#include "cmd_table.h"
#include <string.h>
#include <stdio.h>

#define L CMDK_LINK
#define U CMDK_USER
#define O CMDK_OTHER
const cmd_action_info_t CMD_ACTIONS[ACT_COUNT] = {
    [ACT_NONE]           = { "none",           "Does nothing",                                false, O },
    [ACT_DISCONNECT]     = { "disconnect",     "Disconnect a node (not a permanent link)",    true,  L },
    [ACT_MONITOR]        = { "monitor",        "Connect a node, monitor only",                true,  L },
    [ACT_CONNECT]        = { "connect",        "Connect a node, transceive",                  true,  L },
    [ACT_CONNECT_PERM]   = { "connect_perm",   "Connect a node permanently, transceive",      true,  L },
    [ACT_STATUS]         = { "status",         "Link status",                                 false, L },
    [ACT_DISCONNECT_ALL] = { "disconnect_all", "Disconnect all links, permanent ones too",    false, L },
    [ACT_ID]             = { "id",             "Send ID now",                                 false, U },
    [ACT_SAY_IP]         = { "say_ip",         "Send the node's IP address in CW",            false, O },
    [ACT_PANEL_OFF]      = { "panel_off",      "Panel speaker off",                           false, O },
    [ACT_PANEL_ON]       = { "panel_on",       "Panel speaker on",                            false, O },
    [ACT_MIC_OFF]        = { "mic_off",        "Front-panel microphone off",                  false, O },
    [ACT_MIC_ON]         = { "mic_on",         "Front-panel microphone on",                   false, O },
    [ACT_LAST_KEYED]     = { "last_keyed",     "Last node to key up",                         false, L },
    [ACT_LOCAL_MONITOR]  = { "local_monitor",  "Connect a node, local monitor (not passed to other links)", true, L },
    [ACT_DISCONNECT_PERM]= { "disconnect_perm","Disconnect a node, permanent links too",      true,  L },
    [ACT_MONITOR_PERM]   = { "monitor_perm",   "Connect a node permanently, monitor only",    true,  L },
    [ACT_FULL_STATUS]    = { "full_status",    "Full status (all nodes, linked ones too)",    false, L },
    [ACT_RECONNECT]      = { "reconnect",      "Reconnect what Disconnect all dropped",       false, L },
    [ACT_LOCAL_MONITOR_PERM] = { "local_monitor_perm", "Connect a node permanently, local monitor", true, L },
    [ACT_TIME]           = { "time",           "Time of day",                                 false, U },
    [ACT_VERSION]        = { "version",        "Firmware version",                            false, U },
    [ACT_LAST_USER]      = { "last_user",      "Last DTMF login",                             false, U },
    [ACT_SYS_ENABLE]     = { "sys_enable",     "Transmitter enable",                          false, O },
    [ACT_SYS_DISABLE]    = { "sys_disable",    "Transmitter disable (also blocks linking)",   false, O },
    [ACT_TOT_ENABLE]     = { "tot_enable",     "RX timeout timer on",                         false, O },
    [ACT_TOT_DISABLE]    = { "tot_disable",    "RX timeout timer off",                        false, O },
    [ACT_LINK_ENABLE]    = { "link_enable",    "Linking commands on",                         false, O },
    [ACT_LINK_DISABLE]   = { "link_disable",   "Linking commands off",                        false, O },
    [ACT_USER_ENABLE]    = { "user_enable",    "User commands (ID, time, version) on",        false, O },
    [ACT_USER_DISABLE]   = { "user_disable",   "User commands (ID, time, version) off",       false, O },
    [ACT_ALT_HANG_ON]    = { "alt_hang_on",    "Use the alternate hang time",                 false, O },
    [ACT_ALT_HANG_OFF]   = { "alt_hang_off",   "Use the normal hang time",                    false, O },
    [ACT_TELEM_ON]       = { "telem_on",       "Announcements on",                            false, O },
    [ACT_TELEM_OFF]      = { "telem_off",      "Announcements off",                           false, O },
    [ACT_TELEM_TIMED]    = { "telem_timed",    "Announcements only after a command",          false, O },
    [ACT_LAT_ENABLE]     = { "lat_enable",     "Link activity timer on",                      false, O },
    [ACT_LAT_DISABLE]    = { "lat_disable",    "Link activity timer off",                     false, O },
    [ACT_INCOMING_OFF]   = { "incoming_off",   "Refuse incoming links",                       false, O },
    [ACT_INCOMING_ON]    = { "incoming_on",    "Accept incoming links",                       false, O },
    [ACT_LOGIN]          = { "login",          "DTMF login: 4-digit ID, then 6-digit code",   true,  O },
    [ACT_LOGIN_STATUS]   = { "login_status",   "DTMF login check",                            false, O },
    [ACT_LOGOUT]         = { "logout",         "DTMF logout",                                 false, O },
    [ACT_CAT_MEM]        = { "cat_mem",        "Radio: recall memory channel",                true,  O },
    [ACT_CAT_FREQ]       = { "cat_freq",       "Radio: set frequency, MHz*kHz*shift (1 minus, 2 simplex, 3 plus)", true, O },
    [ACT_CAT_TX_TONE]    = { "cat_tx_tone",    "Radio: set CTCSS tone, Hz*tenths (100*0)",    true,  O },
    [ACT_CAT_RX_TONE]    = { "cat_rx_tone",    "Radio: set CTCSS tone, Hz*tenths (same tone as TX)", true, O },
    [ACT_CAT_STATUS]     = { "cat_status",     "Radio: say frequency and mode",               false, U },
    [ACT_CAT_MODE]       = { "cat_mode",       "Radio: mode 1 FM, 2 USB, 3 LSB, 4 AM, 5 CW, 6 data", true, O },
    [ACT_CAT_RX_PL_OFF]  = { "cat_rx_pl_off",  "Radio: tone squelch off",                     false, O },
    [ACT_CAT_RX_PL_ON]   = { "cat_rx_pl_on",   "Radio: tone squelch on",                      false, O },
    [ACT_CAT_TX_PL_OFF]  = { "cat_tx_pl_off",  "Radio: CTCSS encode off",                     false, O },
    [ACT_CAT_TX_PL_ON]   = { "cat_tx_pl_on",   "Radio: CTCSS encode on",                      false, O },
    [ACT_CAT_PWR_LOW]    = { "cat_pwr_low",    "Radio: low power",                            false, O },
    [ACT_CAT_PWR_MED]    = { "cat_pwr_med",    "Radio: medium power",                         false, O },
    [ACT_CAT_PWR_HIGH]   = { "cat_pwr_high",   "Radio: high power",                           false, O },
    [ACT_SCHED_ENABLE]   = { "sched_enable",   "Scheduler on",                                false, O },
    [ACT_SCHED_DISABLE]  = { "sched_disable",  "Scheduler off",                               false, O },
};
#undef L
#undef U
#undef O

int cmd_action_by_name(const char *name)
{
    for (int i = 1; i < ACT_COUNT; i++)
        if (strcmp(CMD_ACTIONS[i].name, name) == 0) return i;
    return ACT_NONE;
}

const char *cmd_action_arg(int act)
{
    switch (act) {
    case ACT_LOGIN:       return "<id><code>";
    case ACT_CAT_MEM:     return "<channel>";
    case ACT_CAT_FREQ:    return "MMM*kkk*o";
    case ACT_CAT_TX_TONE:
    case ACT_CAT_RX_TONE: return "ttt*t";
    case ACT_CAT_MODE:    return "<mode>";
    default: return act > ACT_NONE && act < ACT_COUNT && CMD_ACTIONS[act].takes_node ? "<node>" : "";
    }
}

int cmd_action_stars(int act)
{
    return act == ACT_CAT_FREQ ? 2 : (act == ACT_CAT_TX_TONE || act == ACT_CAT_RX_TONE) ? 1 : 0;
}

// app_rpt rpt.conf: mandatory *1 to *4 and *70, the status (*7xx), ilink
// (*8xx) and control operator (*9xx) examples, and the TOTP login codes.
// *4 is command mode on a link in ASL; it is left free here. This node's own
// extras sit on *0x, which ASL leaves to the owner. Control operator codes
// need a DTMF login once logins are set up.
typedef struct { const char *code; uint8_t action; bool login; } def_t;
static const def_t DEFAULTS[] = {
    { "*1", ACT_DISCONNECT, false }, { "*2", ACT_MONITOR, false }, { "*3", ACT_CONNECT, false }, { "*70", ACT_STATUS, false },
    { "*711", ACT_ID, false }, { "*712", ACT_TIME, false }, { "*713", ACT_STATUS, false }, { "*714", ACT_FULL_STATUS, false },
    { "*721", ACT_ID, false }, { "*722", ACT_TIME, false }, { "*723", ACT_VERSION, false }, { "*725", ACT_LAST_USER, false },
    { "*806", ACT_DISCONNECT_ALL, false }, { "*807", ACT_LAST_KEYED, false }, { "*808", ACT_LOCAL_MONITOR, false },
    { "*811", ACT_DISCONNECT_PERM, false }, { "*812", ACT_MONITOR_PERM, false }, { "*813", ACT_CONNECT_PERM, false },
    { "*815", ACT_FULL_STATUS, false }, { "*816", ACT_RECONNECT, false }, { "*818", ACT_LOCAL_MONITOR_PERM, false },
    { "*902", ACT_SYS_ENABLE, true }, { "*903", ACT_SYS_DISABLE, true },
    { "*907", ACT_TOT_ENABLE, true }, { "*908", ACT_TOT_DISABLE, true },
    { "*911", ACT_LINK_ENABLE, true }, { "*912", ACT_LINK_DISABLE, true },
    { "*917", ACT_USER_ENABLE, true }, { "*918", ACT_USER_DISABLE, true },
    { "*919", ACT_ALT_HANG_ON, true }, { "*920", ACT_ALT_HANG_OFF, true },
    { "*933", ACT_TELEM_ON, true }, { "*934", ACT_TELEM_OFF, true }, { "*935", ACT_TELEM_TIMED, true },
    { "*945", ACT_LAT_ENABLE, true }, { "*946", ACT_LAT_DISABLE, true },
    { "*949", ACT_INCOMING_OFF, true }, { "*950", ACT_INCOMING_ON, true },
    { "*A1", ACT_LOGIN, false }, { "*A2", ACT_LOGIN_STATUS, false }, { "*A3", ACT_LOGOUT, false },
    { "*01", ACT_PANEL_OFF, false }, { "*02", ACT_PANEL_ON, false }, { "*03", ACT_MIC_OFF, false }, { "*04", ACT_MIC_ON, false },
    { "*05", ACT_SAY_IP, false },
    // Radio control (RS232 CAT): *6 plus app_rpt's remote base codes
    // (functions_remote 0-6, 40-46). ASL's *6 is the autopatch, which this
    // node doesn't have.
    { "*60", ACT_CAT_MEM, true }, { "*61", ACT_CAT_FREQ, true }, { "*62", ACT_CAT_TX_TONE, true },
    { "*63", ACT_CAT_RX_TONE, true }, { "*65", ACT_CAT_STATUS, false }, { "*66", ACT_CAT_MODE, true },
    { "*640", ACT_CAT_RX_PL_OFF, true }, { "*641", ACT_CAT_RX_PL_ON, true },
    { "*642", ACT_CAT_TX_PL_OFF, true }, { "*643", ACT_CAT_TX_PL_ON, true },
    { "*644", ACT_CAT_PWR_LOW, true }, { "*645", ACT_CAT_PWR_MED, true }, { "*646", ACT_CAT_PWR_HIGH, true },
};

// what firmware before 0.4 shipped (codes and actions, in this order)
static const def_t OLD_DEFAULTS[] = {
    { "*1", ACT_DISCONNECT, false }, { "*2", ACT_MONITOR, false }, { "*3", ACT_CONNECT, false },
    { "*4", ACT_CONNECT_PERM, false }, { "*70", ACT_STATUS, false }, { "*71", ACT_DISCONNECT_ALL, false },
    { "*80", ACT_ID, false }, { "*81", ACT_SAY_IP, false }, { "*90", ACT_PANEL_OFF, false }, { "*91", ACT_PANEL_ON, false },
};

_Static_assert(sizeof(DEFAULTS) / sizeof(DEFAULTS[0]) <= CFG_MAX_CMDS, "default table too big");

void cmd_table_defaults(cfg_cmd_t *t)
{
    memset(t, 0, sizeof(cfg_cmd_t) * CFG_MAX_CMDS);
    for (size_t i = 0; i < sizeof(DEFAULTS) / sizeof(DEFAULTS[0]); i++) {
        strcpy(t[i].code, DEFAULTS[i].code);
        t[i].action = DEFAULTS[i].action;
        t[i].login = DEFAULTS[i].login;
    }
}

static bool same_as(const cfg_cmd_t *t, const def_t *d, size_t n, int below_action)
{
    size_t k = 0;
    for (int i = 0; i < CFG_MAX_CMDS; i++) {
        if (!t[i].code[0]) continue;
        while (k < n && d[k].action >= below_action) k++;
        if (k >= n || strcmp(t[i].code, d[k].code) != 0 || t[i].action != d[k].action || t[i].login != d[k].login)
            return false;
        k++;
    }
    while (k < n && d[k].action >= below_action) k++;
    return k == n;
}

bool cmd_table_is_old_default(const cfg_cmd_t *t)
{
    // what firmware before 0.4 shipped, and the table before radio control
    return same_as(t, OLD_DEFAULTS, sizeof(OLD_DEFAULTS) / sizeof(OLD_DEFAULTS[0]), ACT_COUNT) ||
           same_as(t, DEFAULTS, sizeof(DEFAULTS) / sizeof(DEFAULTS[0]), ACT_CAT_MEM);
}

// digits, with up to max_stars '*' between them
static bool arg_ok(const char *s, int max_stars)
{
    if (*s < '0' || *s > '9') return false;
    int stars = 0;
    for (; *s; s++) {
        if (*s == '*') { if (++stars > max_stars) return false; }
        else if (*s < '0' || *s > '9') return false;
    }
    return true;
}

bool cmd_star_continues(const cfg_cmd_t *t, const char *partial)
{
    for (int i = 0; i < CFG_MAX_CMDS; i++) {
        const cfg_cmd_t *e = &t[i];
        if (!e->code[0] || e->action <= ACT_NONE || e->action >= ACT_COUNT) continue;
        int max = cmd_action_stars(e->action);
        size_t n = strlen(e->code);
        if (!max || strncmp(partial, e->code, n) != 0) continue;
        const char *rest = partial + n;
        int stars = 0;
        for (const char *p = rest; *p; p++) if (*p == '*') stars++;
        // the argument has begun, ends in a digit, and has room for one more '*'
        if (*rest && arg_ok(rest, max) && rest[strlen(rest) - 1] != '*' && stars < max) return true;
    }
    return false;
}

int cmd_split_macro(const cfg_cmd_t *t, const char *s, char out[][32], int max)
{
    int n = 0;
    size_t len = 0;               // length of the command being collected
    char cur[32];
    for (const char *p = s;; p++) {
        // a space or the end closes the command; so does a '*' that starts the next one
        bool close = *p == 0 || *p == ' ' || *p == '\t';
        if (!close && *p == '*' && len) {
            cur[len] = 0;
            close = !cmd_star_continues(t, cur);
        }
        if (close && len) {
            if (n >= max) return -1;
            memcpy(out[n], cur, len);
            out[n][len] = 0;
            n++;
            len = 0;
        }
        if (!*p) break;
        if (*p == ' ' || *p == '\t') continue;
        if (len >= 31) return -1;
        cur[len++] = *p;
    }
    return n;
}

int cmd_find(const cfg_cmd_t *t, const char *cmd, const char **arg)
{
    int best = -1;
    size_t best_len = 0;
    for (int i = 0; i < CFG_MAX_CMDS; i++) {
        const cfg_cmd_t *e = &t[i];
        if (!e->code[0] || e->action <= ACT_NONE || e->action >= ACT_COUNT) continue;
        size_t n = strlen(e->code);
        if (strncmp(cmd, e->code, n) != 0) continue;
        const char *rest = cmd + n;
        bool ok = CMD_ACTIONS[e->action].takes_node ? (*rest && arg_ok(rest, cmd_action_stars(e->action))) : (*rest == 0);
        if (ok && n > best_len) { best = i; best_len = n; }
    }
    if (arg) *arg = best < 0 ? "" : cmd + best_len;
    return best;
}

int cmd_match(const cfg_cmd_t *t, const char *cmd, const char **arg)
{
    int i = cmd_find(t, cmd, arg);
    return i < 0 ? ACT_NONE : t[i].action;
}

static bool dtmf_digit(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'D') || c == '*';
}

bool cmd_table_valid(const cfg_cmd_t *t, char *err, int el)
{
    for (int i = 0; i < CFG_MAX_CMDS; i++) {
        const char *c = t[i].code;
        if (!c[0]) continue;
        size_t n = strlen(c);
        if (c[0] != '*' || n < 2 || n > 7) { snprintf(err, el, "command %s: codes are * plus 1 to 6 digits", c); return false; }
        for (size_t k = 1; k < n; k++)
            if (!dtmf_digit(c[k]) || c[k] == '*') { snprintf(err, el, "command %s: only digits 0-9 and A-D after the *", c); return false; }
        if (t[i].action <= ACT_NONE || t[i].action >= ACT_COUNT) { snprintf(err, el, "command %s has no action", c); return false; }
        for (int j = 0; j < i; j++)
            if (strcmp(t[j].code, c) == 0) { snprintf(err, el, "command %s is listed twice", c); return false; }
    }
    return true;
}
