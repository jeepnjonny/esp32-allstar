// SPDX-License-Identifier: GPL-3.0-or-later
// DTMF command execution (ASL-style). Commands arrive from RF, the speaker
// mic, the web UI, phone apps or linked nodes and run in their own task, so the audio path never
// blocks on them.
#pragma once
#include <stdbool.h>

typedef enum { CMD_SRC_RF, CMD_SRC_WEB, CMD_SRC_PHONE, CMD_SRC_LINK } cmd_src_t;

void commands_start(void);
void commands_submit(const char *cmd, cmd_src_t src);
bool commands_known(const char *cmd);   // matches a macro or the command table
// For the web UI help page.
const char *commands_help(void);
