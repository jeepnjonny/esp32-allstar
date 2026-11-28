// SPDX-License-Identifier: GPL-3.0-or-later
// Editable DTMF command table: each entry maps a code (like "*3") to an
// action. Actions that take a node number read the digits after the code.
// Portable C, host-tested.
#pragma once
#include <stdbool.h>

#define CFG_MAX_CMDS 16

typedef enum {
    ACT_NONE = 0,
    ACT_DISCONNECT,       // <node>
    ACT_MONITOR,          // <node>
    ACT_CONNECT,          // <node>
    ACT_CONNECT_PERM,     // <node>
    ACT_STATUS,
    ACT_DISCONNECT_ALL,
    ACT_ID,
    ACT_SAY_IP,
    ACT_PANEL_OFF,
    ACT_PANEL_ON,
    ACT_MIC_OFF,
    ACT_MIC_ON,
    ACT_COUNT
} cmd_action_t;

typedef struct { char code[8]; int action; } cfg_cmd_t;

typedef struct { const char *name; const char *label; bool takes_node; } cmd_action_info_t;
extern const cmd_action_info_t CMD_ACTIONS[ACT_COUNT];

int  cmd_action_by_name(const char *name);          // ACT_NONE if unknown
void cmd_table_defaults(cfg_cmd_t *t);
// Find the entry for a full command string such as "*32000". Node actions
// need at least one digit after the code; others need an exact match. The
// longest matching code wins. Returns the action and sets *arg to the
// digits after the code ("" for none), or ACT_NONE.
int  cmd_match(const cfg_cmd_t *t, const char *cmd, const char **arg);
// Check a table: codes start with '*', are 2-7 DTMF digits, are unique,
// and actions are valid. Fills err on failure.
bool cmd_table_valid(const cfg_cmd_t *t, char *err, int errlen);
