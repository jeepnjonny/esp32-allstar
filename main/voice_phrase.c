// SPDX-License-Identifier: GPL-3.0-or-later
#include "voice_phrase.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void emitf(vp_emit_fn emit, void *ctx, const char *fmt, int v)
{
    char w[32];
    snprintf(w, sizeof(w), fmt, v);
    emit(ctx, w);
}

// Asterisk's ast_say_number_full_en
void vp_number(int n, vp_emit_fn emit, void *ctx)
{
    if (n < 0) {
        emit(ctx, "digits/minus");
        n = -n;
    }
    if (n == 0) {
        emit(ctx, "digits/0");
        return;
    }
    if (n >= 1000000) {
        vp_number(n / 1000000, emit, ctx);
        emit(ctx, "digits/million");
        n %= 1000000;
    }
    if (n >= 1000) {
        vp_number(n / 1000, emit, ctx);
        emit(ctx, "digits/thousand");
        n %= 1000;
    }
    if (n >= 100) {
        emitf(emit, ctx, "digits/%d", n / 100);
        emit(ctx, "digits/hundred");
        n %= 100;
    }
    if (n >= 20) {
        emitf(emit, ctx, "digits/%d", n / 10 * 10);
        n %= 10;
    }
    if (n > 0)
        emitf(emit, ctx, "digits/%d", n);
}

// Asterisk's ast_say_character_str (English)
void vp_chars(const char *s, vp_emit_fn emit, void *ctx)
{
    for (; *s; s++) {
        char c = (char)tolower((unsigned char)*s);
        char w[24];
        if (c >= '0' && c <= '9') {
            snprintf(w, sizeof(w), "digits/%c", c);
            emit(ctx, w);
        } else if (c >= 'a' && c <= 'z') {
            snprintf(w, sizeof(w), "letters/%c", c);
            emit(ctx, w);
        } else if (c == '.')
            emit(ctx, "letters/dot");
        else if (c == '-')
            emit(ctx, "letters/dash");
        else if (c == '/')
            emit(ctx, "letters/slash");
        else if (c == '*')
            emit(ctx, "digits/star");
        else if (c == '#')
            emit(ctx, "digits/pound");
        else if (c == '_')
            emit(ctx, "~0,250");  // a space, inside a C token
    }
}

// Asterisk's ast_say_phonetic_str: phonetic/a_p ... z_p, digits as digits
void vp_phonetic(const char *s, vp_emit_fn emit, void *ctx)
{
    for (; *s; s++) {
        char c = (char)tolower((unsigned char)*s);
        if (c >= 'a' && c <= 'z') {
            char w[24];
            snprintf(w, sizeof(w), "phonetic/%c_p", c);
            emit(ctx, w);
        } else {
            char one[2] = { c, 0 };
            vp_chars(one, emit, ctx);
        }
    }
}

// app_rpt rpt_say_time, then Asterisk's ast_say_time_en
void vp_time(int hour, int min, vp_emit_fn emit, void *ctx)
{
    emit(ctx, hour < 12 ? "rpt/goodmorning" : hour < 18 ? "rpt/goodafternoon" : "rpt/goodevening");
    emit(ctx, "rpt/thetimeis");
    bool pm = hour >= 12;
    int h = hour % 12;
    if (h == 0)
        h = 12;
    vp_number(h, emit, ctx);
    if (min > 9)
        vp_number(min, emit, ctx);
    else if (min > 0) {
        emit(ctx, "digits/oh");
        vp_number(min, emit, ctx);
    }
    emit(ctx, pm ? "digits/p-m" : "digits/a-m");
}

void vp_expand(const char *phrase, bool (*has_name)(const char *node), vp_emit_fn emit, void *ctx)
{
    const char *p = phrase;
    char tok[48];
    while (*p) {
        while (*p == ' ')
            p++;
        size_t n = strcspn(p, " ");
        if (!n)
            break;
        if (n >= sizeof(tok))
            n = sizeof(tok) - 1;
        memcpy(tok, p, n);
        tok[n] = 0;
        p += strcspn(p, " ");
        const char *a = tok + 1;
        if (strchr(tok, '/') && tok[0] != 'C' && tok[0] != 'P') {
            emit(ctx, tok);
            continue;
        }
        switch (tok[0]) {
        case 'N':
            if (!*a)
                break;
            if (has_name && has_name(a)) {
                char w[40];
                snprintf(w, sizeof(w), "nodenames/%s", a);
                emit(ctx, w);
            } else {
                emit(ctx, "rpt/node");
                vp_chars(a, emit, ctx);
            }
            break;
        case 'C':
            vp_chars(a, emit, ctx);
            break;
        case 'P':
            vp_phonetic(a, emit, ctx);
            break;
        case '#':
            vp_number(atoi(a), emit, ctx);
            break;
        case 'T':
            if (strlen(a) == 4)
                vp_time((a[0] - '0') * 10 + a[1] - '0', (a[2] - '0') * 10 + a[3] - '0', emit, ctx);
            break;
        case '~':
            emit(ctx, tok);
            break;
        default:
            break;
        }
    }
}
