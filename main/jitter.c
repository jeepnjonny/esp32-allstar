// SPDX-License-Identifier: GPL-3.0-or-later
#include "jitter.h"
#include <string.h>
#include "ulaw.h"

#define SLOT(ts) (((ts) / 20) % JB_SLOTS)

void jb_init(jbuf_t *j)
{
    memset(j, 0, sizeof(*j));
    j->target_ms = JB_MIN_MS;
    memset(j->last, 0xFF, JB_FRAME);  // mu-law silence
}

static int newest_ts(const jbuf_t *j, uint32_t *out)
{
    int n = 0;
    for (int i = 0; i < JB_SLOTS; i++) {
        if (j->full[i]) {
            if (!n || (int32_t)(j->ts[i] - *out) > 0)
                *out = j->ts[i];
            n++;
        }
    }
    return n;
}

int jb_depth_ms(const jbuf_t *j)
{
    uint32_t nt;
    if (!j->playing || !newest_ts(j, &nt))
        return 0;
    int d = (int32_t)(nt - j->play_ts) + 20;
    return d < 0 ? 0 : d;
}

void jb_arrival(jbuf_t *j, uint32_t ts_ms, uint32_t arrival_ms)
{
    if (j->arr_have) {
        // D = how much later (or earlier) this packet came than its timestamp says
        int32_t d = (int32_t)(arrival_ms - j->arr_last_ms) - (int32_t)(ts_ms - j->arr_last_ts);
        float ad = d < 0 ? (float)-d : (float)d;
        j->jitter_ms += (ad - j->jitter_ms) / 16.0f;
    }
    j->arr_last_ms = arrival_ms;
    j->arr_last_ts = ts_ms;
    j->arr_have = true;
}

void jb_put(jbuf_t *j, uint32_t ts, const uint8_t *frame)
{
    ts -= ts % 20;
    if (j->playing) {
        int32_t ahead = (int32_t)(ts - j->play_ts);
        if (ahead < 0) {
            j->late++;
            j->quiet_frames = 0;
            if (j->target_ms < JB_MAX_MS)
                j->target_ms += 20;
            return;
        }
        if (ahead >= JB_SLOTS * 20) {
            // far ahead: the sender restarted or we drifted badly; resync
            j->overflows++;
            memset(j->full, 0, sizeof(j->full));
            j->playing = false;
        }
    }
    int s = SLOT(ts);
    memcpy(j->data[s], frame, JB_FRAME);
    j->ts[s] = ts;
    j->full[s] = true;

    if (!j->playing) {
        // start once we hold target_ms of audio from the oldest frame
        uint32_t oldest = ts;
        for (int i = 0; i < JB_SLOTS; i++)
            if (j->full[i] && (int32_t)(j->ts[i] - oldest) < 0)
                oldest = j->ts[i];
        if ((int32_t)(ts - oldest) + 20 >= j->target_ms) {
            j->playing = true;
            j->play_ts = oldest;
            j->plc_run = 0;
        }
    }
}

bool jb_get(jbuf_t *j, uint8_t *out)
{
    if (!j->playing)
        return false;
    int s = SLOT(j->play_ts);
    if (j->full[s] && j->ts[s] == j->play_ts) {
        memcpy(out, j->data[s], JB_FRAME);
        memcpy(j->last, out, JB_FRAME);
        j->full[s] = false;
        j->plc_run = 0;
        j->played++;
    } else {
        // missing: conceal with the previous frame for up to 60 ms, then
        // stop the stream (talker unkeyed or the link is dropping).
        j->lost++;
        if (++j->plc_run > 3) {
            j->playing = false;
            j->underruns++;
            if (j->target_ms < JB_MAX_MS)
                j->target_ms += 20;
            memset(j->full, 0, sizeof(j->full));
            return false;
        }
        // repeat the previous frame 6 dB quieter each time
        for (int i = 0; i < JB_FRAME; i++)
            out[i] = ulaw_encode(ulaw_decode(j->last[i]) / 2);
        j->quiet_frames = 0;
        memcpy(j->last, out, JB_FRAME);
    }
    j->play_ts += 20;

    // drift control: if far deeper than target, drop one frame;
    // slowly shrink the target after long clean runs.
    int depth = jb_depth_ms(j);
    if (depth > j->target_ms + 60) {
        int s2 = SLOT(j->play_ts);
        j->full[s2] = false;
        j->play_ts += 20;
    }
    if (++j->quiet_frames >= 500) {  // 10 s without trouble
        j->quiet_frames = 0;
        if (j->target_ms > JB_MIN_MS)
            j->target_ms -= 20;
    }
    return true;
}
