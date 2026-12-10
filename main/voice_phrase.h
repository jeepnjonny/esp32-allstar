// SPDX-License-Identifier: GPL-3.0-or-later
// Voice telemetry phrases, the way app_rpt builds them from Asterisk's
// sound files. A phrase is a space-separated list of tokens:
//   rpt/connected-to   a sound file by name (anything with a '/')
//   N2345              a node: its uploaded name recording, or "node" and its digits (saynode)
//   C<text>            each character: digits, letters, . - * # (saycharstr)
//   P<text>            the phonetic alphabet (sayphoneticstr)
//   #123               a number, "one hundred twenty three" (saynumber)
//   T2114              the time: "good evening, the time is nine fourteen p m"
//   ~1000,100          a tone (Hz, ms); ~0,100 is silence
//   custom/id          the uploaded voice ID recording
//   custom/msg1 ... custom/msg8   the uploaded custom messages (scheduler)
// vp_expand() turns a phrase into the sound files and tones to play, in
// order. No I/O: the host tests run it.
#pragma once
#include <stdbool.h>

// word: a sound file name ("digits/5", "nodenames/2345") or a tone "~f,ms"
typedef void (*vp_emit_fn)(void *ctx, const char *word);
// has_name: true if a node name recording was uploaded for this node (may be NULL)
void vp_expand(const char *phrase, bool (*has_name)(const char *node), vp_emit_fn emit, void *ctx);

void vp_number(int n, vp_emit_fn emit, void *ctx);
void vp_chars(const char *s, vp_emit_fn emit, void *ctx);
void vp_phonetic(const char *s, vp_emit_fn emit, void *ctx);
void vp_time(int hour, int min, vp_emit_fn emit, void *ctx);
