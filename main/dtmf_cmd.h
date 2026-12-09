// SPDX-License-Identifier: GPL-3.0-or-later
// Collects DTMF digits into commands. A command starts with '*', ends on
// '#' or after 2 s with no new digit, and is handed to the callback.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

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
// '*' normally starts a new command. A command whose argument holds '*'
// (radio frequency 146*52*3, tone 100*0) keeps it when this hook, given the
// digits so far, says so. One hook for every collector.
void dtmf_cmd_set_star_hook(bool (*hook)(const char *partial));

// Linked AllStar nodes pass DTMF to each other as IAX2 text frames, one digit
// per frame: "D <dest> <src> <seq> <digit>" (app_rpt send_link_dtmf). dest "0"
// means any node. Returns false for anything else.
bool dtmf_link_parse(const char *text, char *dest, size_t dl, char *src, size_t sl, char *digit);
bool dtmf_link_digit_ok(char d);   // 0-9, A-D, * and #
