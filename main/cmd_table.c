// SPDX-License-Identifier: GPL-3.0-or-later
#include "cmd_table.h"
#include <string.h>
#include <stdio.h>

const cmd_action_info_t CMD_ACTIONS[ACT_COUNT] = {
    [ACT_NONE]           = { "none",           "Does nothing",                          false },
    [ACT_DISCONNECT]     = { "disconnect",     "Disconnect a node",                     true },
    [ACT_MONITOR]        = { "monitor",        "Connect a node, monitor only",          true },
    [ACT_CONNECT]        = { "connect",        "Connect a node, transceive",            true },
    [ACT_CONNECT_PERM]   = { "connect_perm",   "Connect a node permanently",            true },
    [ACT_STATUS]         = { "status",         "Number of links in CW",                 false },
    [ACT_DISCONNECT_ALL] = { "disconnect_all", "Disconnect all links",                  false },
    [ACT_ID]             = { "id",             "Send ID now",                           false },
    [ACT_SAY_IP]         = { "say_ip",         "Send the node's IP address in CW",      false },
    [ACT_PANEL_OFF]      = { "panel_off",      "Panel speaker off",                     false },
    [ACT_PANEL_ON]       = { "panel_on",       "Panel speaker on",                      false },
    [ACT_MIC_OFF]        = { "mic_off",        "Front-panel microphone off",            false },
    [ACT_MIC_ON]         = { "mic_on",         "Front-panel microphone on",             false },
};

int cmd_action_by_name(const char *name)
{
    for (int i = 1; i < ACT_COUNT; i++)
        if (strcmp(CMD_ACTIONS[i].name, name) == 0) return i;
    return ACT_NONE;
}

void cmd_table_defaults(cfg_cmd_t *t)
{
    static const cfg_cmd_t def[] = {
        { "*1", ACT_DISCONNECT }, { "*2", ACT_MONITOR }, { "*3", ACT_CONNECT },
        { "*4", ACT_CONNECT_PERM }, { "*70", ACT_STATUS }, { "*71", ACT_DISCONNECT_ALL },
        { "*80", ACT_ID }, { "*81", ACT_SAY_IP }, { "*90", ACT_PANEL_OFF }, { "*91", ACT_PANEL_ON },
    };
    memset(t, 0, sizeof(cfg_cmd_t) * CFG_MAX_CMDS);
    memcpy(t, def, sizeof(def));
}

static bool all_digits(const char *s)
{
    for (; *s; s++) if (*s < '0' || *s > '9') return false;
    return true;
}

int cmd_match(const cfg_cmd_t *t, const char *cmd, const char **arg)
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
    if (best < 0) { if (arg) *arg = ""; return ACT_NONE; }
    if (arg) *arg = cmd + best_len;
    return t[best].action;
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
