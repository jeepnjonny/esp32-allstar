// SPDX-License-Identifier: GPL-3.0-or-later
// Collects DTMF digits into commands. A command starts with '*', ends on
// '#' or after 2 s with no new digit, and is handed to the callback.
#pragma once
#include <stdint.h>

typedef void (*dtmf_cmd_cb)(const char *cmd, void *ctx);
typedef struct {
    char buf[32];
    int  len;
    uint32_t last_ms;
    dtmf_cmd_cb cb;
    void *ctx;
} dtmf_cmd_t;

void dtmf_cmd_init(dtmf_cmd_t *c, dtmf_cmd_cb cb, void *ctx);
void dtmf_cmd_digit(dtmf_cmd_t *c, char d, uint32_t now_ms);
void dtmf_cmd_tick(dtmf_cmd_t *c, uint32_t now_ms);
