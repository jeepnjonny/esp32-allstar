// SPDX-License-Identifier: GPL-3.0-or-later
// Adaptive jitter buffer for 20 ms mu-law frames, indexed by IAX timestamp.
// Writer (network task) and reader (audio task) are on different cores, so
// callers wrap put/get in a spinlock; both calls are O(1) and short.
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define JB_SLOTS     32            // 640 ms of storage
#define JB_FRAME     160
#define JB_MIN_MS    60
#define JB_MAX_MS    300

typedef struct {
    uint8_t  data[JB_SLOTS][JB_FRAME];
    uint32_t ts[JB_SLOTS];         // timestamp (ms) of each stored frame
    bool     full[JB_SLOTS];
    bool     playing;
    uint32_t play_ts;              // timestamp of the next frame to play
    int      target_ms;            // current target depth
    int      underruns, late, lost, overflows, played;
    int      plc_run;              // consecutive concealed frames
    int      quiet_frames;         // frames since last good audio, for shrink
    uint8_t  last[JB_FRAME];
    // RFC 3550 interarrival jitter, for the dashboard (does not steer the buffer)
    uint32_t arr_last_ms, arr_last_ts;
    bool     arr_have;
    float    jitter_ms;
} jbuf_t;

void jb_init(jbuf_t *j);
void jb_put(jbuf_t *j, uint32_t ts_ms, const uint8_t *frame);
// Returns true and fills out with a frame (real or concealed) while the
// stream is active; false when the stream is idle (no audio).
bool jb_get(jbuf_t *j, uint8_t *out);
int  jb_depth_ms(const jbuf_t *j);
// Call once per received packet: updates jitter_ms from the packet's IAX
// timestamp and the local time it arrived.
void jb_arrival(jbuf_t *j, uint32_t ts_ms, uint32_t arrival_ms);
