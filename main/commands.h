// SPDX-License-Identifier: GPL-3.0-or-later
// DTMF command execution (ASL-style). Commands arrive from RF, the speaker
// mic, the web UI, phone apps or linked nodes and run in their own task, so the audio path never
// blocks on them.
#pragma once
#include <stdbool.h>

// INTERNAL: the node's own timers (link activity timer), trusted like the web page
// SCHED: the scheduler, trusted the same way (cop gating still applies)
// RF: port 1 (and the speaker mic); RF2: port 2, limited by p2_dtmf
typedef enum {
    CMD_SRC_RF,
    CMD_SRC_WEB,
    CMD_SRC_PHONE,
    CMD_SRC_LINK,
    CMD_SRC_INTERNAL,
    CMD_SRC_RF2,
    CMD_SRC_SCHED
} cmd_src_t;

void commands_start(void);
void commands_submit(const char *cmd, cmd_src_t src);
bool commands_known(const char *cmd);  // matches a macro or the command table
// For the web UI help page.
const char *commands_help(void);
