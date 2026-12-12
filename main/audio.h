// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>

void audio_start(void);
void audio_reload(void);                      // re-read config (filters, tones)
void audio_test_tone(int port, int seconds);  // 1 kHz into a port's TX for the PTT test
void audio_link_tone(int seconds);            // 1 kHz sent to every transceive link, for testing links with no radio
bool audio_pair2_ok(void);                    // codec pair 2 delivered its last frame
#include <stddef.h>
#include <stdint.h>
// Web Listen: while on, each 20 ms frame of what the speaker plays (before
// the volume control, plus the front-panel mic while it talks) is queued as
// 8 kHz mu-law, up to 400 ms. The web server drains it with audio_listen_read.
void audio_listen(bool on);
size_t audio_listen_read(uint8_t *buf, size_t cap);
// What Listen plays: 0 the speaker mix, 1 or 2 that port's RX after gain and
// de-emphasis but before the 300 Hz high-pass (CTCSS and hum stay visible).
// One source for all listeners; the last request wins.
void audio_listen_source(int src);

#include "sdkconfig.h"
#if CONFIG_ALLSTAR_AUDIO_DIAG
#include <stdint.h>
// Raw ADC statistics for one channel over the last 20 ms frame, taken from
// the I2S words before any DSP (24-bit data, left-justified in 32 bits).
typedef struct {
    int32_t min, max;            // raw 32-bit words
    float dc_dbfs;               // level of the mean (DC offset)
    float ac_dbfs;               // RMS with the mean removed
    int nonzero;                 // samples that were not exactly 0 (of 320)
    uint32_t bits_or, bits_and;  // every bit seen set / always set: stuck lines show here
    int32_t first[4];            // first raw words of the frame
} audio_diag_ch_t;
typedef struct {
    uint32_t frames;                        // frames analysed since boot
    uint32_t zero_frames_l, zero_frames_r;  // frames with every sample exactly 0
    audio_diag_ch_t l, r;
} audio_diag_t;
void audio_diag_get(audio_diag_t *out);
// Tone generator at the codec rate, replacing the selected output channels:
// ch bit 0 = left (radio TX), bit 1 = right (speaker); 0 = off. No PTT.
void audio_diag_tone(int ch, float hz, float dbfs);
void audio_diag_tone_get(int *ch, float *hz, float *dbfs);
#endif
