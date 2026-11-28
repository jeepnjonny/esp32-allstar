// SPDX-License-Identifier: GPL-3.0-or-later
#include "dtmf_cmd.h"
#include <string.h>

#define CMD_TIMEOUT_MS 2000

void dtmf_cmd_init(dtmf_cmd_t *c, dtmf_cmd_cb cb, void *ctx)
{
    memset(c, 0, sizeof(*c));
    c->cb = cb; c->ctx = ctx;
}

static void finish(dtmf_cmd_t *c)
{
    if (c->len > 1) { c->buf[c->len] = 0; c->cb(c->buf, c->ctx); }
    c->len = 0;
}

void dtmf_cmd_digit(dtmf_cmd_t *c, char d, uint32_t now)
{
    c->last_ms = now;
    if (d == '*') {               // '*' always starts a fresh command
        if (c->len > 1) finish(c);
        c->buf[0] = '*'; c->len = 1;
        return;
    }
    if (c->len == 0) return;      // stray digits outside a command
    if (d == '#') { finish(c); return; }
    if (c->len < (int)sizeof(c->buf) - 1) c->buf[c->len++] = d;
}

void dtmf_cmd_tick(dtmf_cmd_t *c, uint32_t now)
{
    if (c->len > 0 && now - c->last_ms >= CMD_TIMEOUT_MS) finish(c);
}
