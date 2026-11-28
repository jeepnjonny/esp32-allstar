// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>

void audio_start(void);
void audio_reload(void);            // re-read config (filters, tones, mux)
void audio_test_tone(int seconds);  // 1 kHz into TX for the PTT test
