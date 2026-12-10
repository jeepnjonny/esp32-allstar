// SPDX-License-Identifier: GPL-3.0-or-later
// Voice announcements, the way app_rpt makes them: recorded words played
// back to back. The words come from a word pack (words.pak, built by
// tools/voice/build_word_pack.py from Asterisk's and AllStarLink's
// recordings) kept in the "storage" flash partition (SPIFFS), along with
// recordings uploaded from the web page: a voice ID and node names.
//
// A phrase (see voice_phrase.h) is rendered to 8 kHz mu-law in PSRAM by the
// voice task, then handed to the repeater, which plays it like a CW message.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "cJSON.h"

#define VOICE_MAX_S   30            // longest announcement or recording
#define VOICE_MAX_NAMES 32          // node name recordings

void voice_start(void);             // mounts the storage partition in the background
bool voice_ready(void);             // a word pack is loaded

// Queue a phrase. air: transmit as telemetry (held/ducked like CW
// telemetry); else play on the front-panel speaker only. False if there is
// no word pack or the queue is full.
bool voice_say(const char *phrase, bool air);

// The voice ID recording, for the repeater (audio task). voice_id_get()
// returns false when there is none; every true return needs a
// voice_id_put() when playback is done.
bool voice_id_get(const uint8_t **p, int *len);
void voice_id_put(void);

// Web: state, and recordings in and out. Names: "id", "node/<number>" or "msg/1".."msg/8" (custom messages for the scheduler).
cJSON *voice_info_json(void);
typedef struct voice_up voice_up_t;
voice_up_t *voice_up_begin(const char *what, int size, char *err, int cap);  // what: "pack" or a name
bool voice_up_write(voice_up_t *u, const uint8_t *d, int n, char *err, int cap);
bool voice_up_finish(voice_up_t *u, char *err, int cap);                     // frees u
void voice_up_abort(voice_up_t *u);
bool voice_delete(const char *what, char *err, int cap);                     // "pack", "id", "node/<n>", "msg/<1-8>"
