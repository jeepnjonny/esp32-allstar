// SPDX-License-Identifier: GPL-3.0-or-later
// Feeds the optional dashboard tiles (Activity, DTMF log, Node health, CPU):
// samples node state from the web push task and keeps the logs in RAM.
// The logic lives in dash_core.c; this file adds the ESP-IDF parts and locking.
#pragma once
#include <stdint.h>
#include "cJSON.h"
#include "commands.h"

void dash_stats_init(void);
// Every 100 ms from the web push task: follows who is keyed, measures CPU
// once a second and records a health sample every 30 s.
void dash_poll(void);
int  dash_cpu(int core);                 // percent busy over the last second

// DTMF log. begin/result bracket one top-level command on the command task.
void dash_dtmf_begin(cmd_src_t src, const char *digits);
void dash_dtmf_mask(int keep);           // hide the digits after the first keep (login codes)
void dash_dtmf_result(bool ok, const char *what);

// Change counters, so the page only refetches a log when it changed.
void dash_seqs(uint32_t *act, uint32_t *dtmf, uint32_t *hl);
// k = "act", "dtmf" or "health" (caller frees); NULL for an unknown kind.
cJSON *dash_json(const char *kind);
