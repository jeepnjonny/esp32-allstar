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

bool cmd_table_is_old_default(const cfg_cmd_t *t)
{
    size_t n = sizeof(OLD_DEFAULTS) / sizeof(OLD_DEFAULTS[0]), k = 0;
    for (int i = 0; i < CFG_MAX_CMDS; i++) {
        if (!t[i].code[0]) continue;
        if (k >= n || strcmp(t[i].code, OLD_DEFAULTS[k].code) != 0 || t[i].action != OLD_DEFAULTS[k].action || t[i].login)
            return false;
        k++;
    }
    return k == n;
}

static bool all_digits(const char *s)
{
    for (; *s; s++) if (*s < '0' || *s > '9') return false;
    return true;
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
        bool ok = CMD_ACTIONS[e->action].takes_node ? (*rest && all_digits(rest)) : (*rest == 0);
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
