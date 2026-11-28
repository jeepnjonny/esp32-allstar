// SPDX-License-Identifier: GPL-3.0-or-later
// DTMF command execution (ASL-style). Commands arrive from RF, the speaker
// mic or the web UI and run in their own task, so the audio path never
// blocks on them.
#pragma once

typedef enum { CMD_SRC_RF, CMD_SRC_WEB } cmd_src_t;

void commands_start(void);
void commands_submit(const char *cmd, cmd_src_t src);
// For the web UI help page.
const char *commands_help(void);
