// SPDX-License-Identifier: GPL-3.0-or-later
#include "dtmf_cmd.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define CMD_TIMEOUT_MS 2000

static bool (*s_star_hook)(const char *partial);
void dtmf_cmd_set_star_hook(bool (*hook)(const char *partial))
{
    s_star_hook = hook;
}

void dtmf_cmd_init(dtmf_cmd_t *c, dtmf_cmd_cb cb, void *ctx)
{
    memset(c, 0, sizeof(*c));
    c->cb = cb;
    c->ctx = ctx;
}

static void finish(dtmf_cmd_t *c)
{
    if (c->len > 1) {
        c->buf[c->len] = 0;
        c->cb(c->buf, c->ctx);
    }
    c->len = 0;
}

void dtmf_cmd_digit(dtmf_cmd_t *c, char d, uint32_t now)
{
    c->last_ms = now;
    if (d == '*') {  // '*' starts a fresh command, unless the one being keyed takes it
        if (c->len > 1) {
            c->buf[c->len] = 0;
            if (s_star_hook && c->len < (int)sizeof(c->buf) - 1 && s_star_hook(c->buf)) {
                c->buf[c->len++] = '*';
                return;
            }
            finish(c);
        }
        c->buf[0] = '*';
        c->len = 1;
        return;
    }
    if (c->len == 0)
        return;  // stray digits outside a command
    if (d == '#') {
        finish(c);
        return;
    }
    if (c->len < (int)sizeof(c->buf) - 1)
        c->buf[c->len++] = d;
}

void dtmf_cmd_tick(dtmf_cmd_t *c, uint32_t now)
{
    if (c->len > 0 && now - c->last_ms >= CMD_TIMEOUT_MS)
        finish(c);
}

bool dtmf_link_digit_ok(char d)
{
    return (d >= '0' && d <= '9') || (d >= 'A' && d <= 'D') || d == '*' || d == '#';
}

static size_t word(const char **p, char *out, size_t cap)
{
    while (**p == ' ')
        (*p)++;
    size_t n = 0;
    while (**p && **p != ' ') {
        if (n + 1 < cap)
            out[n] = **p;
        n++;
        (*p)++;
    }
    if (cap)
        out[n < cap ? n : cap - 1] = 0;
    return n;
}

bool dtmf_link_parse(const char *t, char *dest, size_t dl, char *src, size_t sl, char *digit)
{
    char cmd[4], seq[12], d[4];
    const char *p = t;
    if (word(&p, cmd, sizeof(cmd)) != 1 || cmd[0] != 'D')
        return false;
    size_t n1 = word(&p, dest, dl), n2 = word(&p, src, sl);
    if (!n1 || n1 >= dl || !n2 || n2 >= sl)
        return false;
    size_t n3 = word(&p, seq, sizeof(seq));
    if (!n3 || n3 >= sizeof(seq))
        return false;
    for (const char *q = seq; *q; q++)
        if (*q < '0' || *q > '9')
            return false;
    if (word(&p, d, sizeof(d)) != 1 || !dtmf_link_digit_ok(d[0]))
        return false;
    *digit = d[0];
    return true;
}
