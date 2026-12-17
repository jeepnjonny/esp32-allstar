// SPDX-License-Identifier: GPL-3.0-or-later
#include "repeater.h"
#include "config.h"
#include "node_state.h"
#include "dsp.h"
#include "cw.h"
#include "control.h"
#include "voice.h"
#include "setup_mode.h"
#include "ulaw.h"
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define FRAME_MS 20

// voice playback: a rendered announcement (owned, freed at the end) or the
// voice ID recording (borrowed from voice.c)
typedef struct {
    const uint8_t *p;
    int len, pos;
    bool owned, is_id;
} vplay_t;

typedef struct {
    const cfg_ct_seg_t *segs;
    int idx, left_ms;
    bool active;
    tone_t tone;
} ct_player_t;

typedef struct {
    bool rx_prev, net_prev, other_prev, timed_out;
    uint32_t rx_start_ms, rx_valid_ms;
    uint32_t hang_until;
    int ct_wait_ms;  // >0: courtesy tone pending
    const cfg_ct_seg_t *ct_pending;
    ct_player_t ct;
    cw_t cw;
    vplay_t vp;
    bool cw_is_id, cw_is_telem;
    bool telem_held;  // a telemetry message waits for a quiet channel
    struct cwmsg_s {
        char text[REPEATER_CW_MAX];
        bool telem;
        uint8_t *voice;
        int vlen;
    } held;
    uint32_t last_id_ms;
    bool activity_since_id;
    uint32_t activity_ms;
    bool ever_id;
    bool force_id;
    bool no_pl;  // current transmission is an ID without CTCSS
    uint32_t tx_start_ms;
    bool tx_prev;
    bool cc_waiting;  // clear-channel wait before keying (link radio)
    uint32_t cc_start_ms;
    QueueHandle_t cwq;  // this port's CW / announcement queue
} rpt_t;

static rpt_t s_rpt[NPORTS];
typedef struct cwmsg_s cwmsg_t;

static float tone_amp(void)
{
    return db_to_lin(g_cfg.cw_db);
}

void repeater_init(void)
{
    memset(s_rpt, 0, sizeof(s_rpt));
    for (int p = 0; p < NPORTS; p++)
        s_rpt[p].cwq = xQueueCreate(8, sizeof(cwmsg_t));
}

// Which ports announcements go to (Settings > Announcements), skipping a
// port that is off.
static bool telem_to(int p)
{
    bool on = p ? g_cfg.p2_role != P2_OFF : g_cfg.p1_role != 0;
    if (!on)
        return false;
    return g_cfg.telem_ports == TELEM_BOTH || g_cfg.telem_ports == (p ? TELEM_P2 : TELEM_P1);
}

void repeater_reload(void)
{
}

static void queue_cw_port(int p, const char *text, bool telem)
{
    cwmsg_t m = { .telem = telem };
    strncpy(m.text, text, sizeof(m.text) - 1);
    if (s_rpt[p].cwq)
        xQueueSend(s_rpt[p].cwq, &m, 0);
}

// Ports whose time-out notice is due. The audio task only sets a bit: speaking it allocates, which that
// task must not do, so repeater_timeout_poll() (main loop) sends it.
static volatile uint32_t s_to_due;

// Spoken ("rpt/timeout", AllStarLink's word) when the word pack is loaded and Announce in is voice, else CW.
void repeater_timeout_poll(void)
{
    if (!s_to_due || setup_mode_active())
        return;
    uint32_t due = __atomic_exchange_n(&s_to_due, 0, __ATOMIC_ACQ_REL);
    bool said = false;
    for (int p = 0; p < NPORTS; p++) {
        if (!(due >> p & 1))
            continue;
        if (!said && telem_voice_on() && telem_to(p))
            said = voice_say("rpt/timeout", true);
        if (!(said && telem_to(p)))
            queue_cw_port(p, "TO", false);
    }
}

static void queue_cw(const char *text, bool telem)
{
    for (int p = 0; p < NPORTS; p++)
        if (telem_to(p))
            queue_cw_port(p, text, telem);
}

void repeater_port_cw(int port, const char *text)
{
    if (port >= 0 && port < NPORTS)
        queue_cw_port(port, text, false);
}

// Each port plays its own copy: the queue owns the buffer it is given.
void repeater_send_voice(uint8_t *ulaw, int len, bool telem)
{
    for (int p = 0; p < NPORTS && ulaw; p++) {
        if (!telem_to(p))
            continue;
        uint8_t *mine = ulaw;
        bool later = false;
        for (int q = p + 1; q < NPORTS; q++)
            later |= telem_to(q);
        if (later) {  // another port still wants it: give this one a copy
            mine = malloc(len);
            if (!mine)
                continue;
            memcpy(mine, ulaw, len);
        }
        cwmsg_t m = { .telem = telem, .voice = mine, .vlen = len };
        if (!s_rpt[p].cwq || xQueueSend(s_rpt[p].cwq, &m, 0) != pdTRUE)
            free(mine);
        if (!later)
            ulaw = NULL;
    }
    free(ulaw);
}

static float voice_gain(void)
{
    return db_to_lin(g_cfg.voice_db) / 32768.0f;
}

static void vp_stop(vplay_t *v)
{
    if (v->p) {
        if (v->owned)
            free((void *)v->p);
        else if (v->is_id)
            voice_id_put();
    }
    memset(v, 0, sizeof(*v));
}

static bool vp_active(const vplay_t *v)
{
    return v->p != NULL;
}

// Radio setup mode pauses the controller: clear the per-port timers, hang,
// pending tones, CW and queued announcements so nothing pops out on resume.
// The audio task applies it, since it owns s_rpt and the voice buffers.
static volatile bool s_reset_req;

void repeater_reset_request(void)
{
    s_reset_req = true;
}

void repeater_reset_apply(void)
{
    if (!s_reset_req)
        return;
    s_reset_req = false;
    for (int p = 0; p < NPORTS; p++) {
        rpt_t *R = &s_rpt[p];
        if (R->vp.p)
            vp_stop(&R->vp);
        if (R->telem_held && R->held.voice)
            free(R->held.voice);  // queued announcement not dispatched yet
        tone_key(&R->ct.tone, false);
        cwmsg_t m;
        while (R->cwq && xQueueReceive(R->cwq, &m, 0) == pdTRUE)
            free(m.voice);
        // Keep the station ID bookkeeping: an ID owed for traffic (or test
        // tones) before or during setup still goes out afterwards.
        QueueHandle_t q = R->cwq;
        uint32_t last_id = R->last_id_ms, act_ms = R->activity_ms;
        bool act = R->activity_since_id, ever = R->ever_id, force = R->force_id;
        memset(R, 0, sizeof(*R));
        R->cwq = q;
        R->last_id_ms = last_id;
        R->activity_ms = act_ms;
        R->activity_since_id = act;
        R->ever_id = ever;
        R->force_id = force;
    }
    __atomic_store_n(&s_to_due, 0, __ATOMIC_RELEASE);
}

// The audio task keyed this port for the PTT test tone: a transmission like
// any other, so the station ID is owed (FCC 97.119; ID at the end and every
// 10 minutes). Outside setup mode the controller sends it as usual; in setup
// mode it goes out once setup ends.
void repeater_note_test_tx(int port)
{
    if (port < 0 || port >= NPORTS)
        return;
    rpt_t *R = &s_rpt[port];
    if (!R->activity_since_id) {
        R->activity_since_id = true;
        R->activity_ms = now_ms();
    }
}

// adds one frame into out; ends (and frees) the message at its last sample
static void vp_mix(vplay_t *v, float *out, float g)
{
    if (!v->p)
        return;
    for (int i = 0; i < FRAME_N && v->pos < v->len; i++)
        out[i] += ulaw_decode(v->p[v->pos++]) * g;
    if (v->pos >= v->len)
        vp_stop(v);
}

void repeater_send_cw(const char *text)
{
    queue_cw(text, false);
}
void repeater_send_telem(const char *text)
{
    queue_cw(text, true);
}

int repeater_tot_left_s(int port)
{
    if (port < 0 || port >= NPORTS)
        return -1;
    const rpt_t *R = &s_rpt[port];
    if (!R->rx_prev || R->timed_out || g_ctl.tot_disabled)
        return -1;
    port_cfg_t pc;
    port_cfg_get(port, &pc);
    int32_t left = (int32_t)((uint32_t)pc.tot_s * 1000 - (now_ms() - R->rx_start_ms));
    return left > 0 ? (left + 999) / 1000 : 0;
}

void repeater_force_id(void)
{
    for (int p = 0; p < NPORTS; p++)
        s_rpt[p].force_id = true;
}

static void ct_start_p(ct_player_t *p, const cfg_ct_seg_t *segs)
{
    p->segs = segs;
    p->idx = -1;
    p->left_ms = 0;
    p->active = true;
}

static bool ct_run_p(ct_player_t *p, float *out)
{
    if (!p->active) {
        if (p->tone.env > 0)
            tone_mix(&p->tone, out, FRAME_N);
        return p->tone.env > 0;
    }
    if (p->left_ms <= 0) {
        p->idx++;
        if (p->idx >= CFG_CT_SEGS || p->segs[p->idx].ms == 0) {
            p->active = false;
            tone_key(&p->tone, false);
            tone_mix(&p->tone, out, FRAME_N);
            return true;
        }
        const cfg_ct_seg_t *s = &p->segs[p->idx];
        p->left_ms = s->ms;
        if (s->f1) {
            tone_set(&p->tone, DSP_FS, s->f1, s->f2, tone_amp());
            tone_key(&p->tone, true);
        } else
            tone_key(&p->tone, false);
    }
    tone_mix(&p->tone, out, FRAME_N);
    p->left_ms -= FRAME_MS;
    return true;
}

// ---- courtesy tone preview: front-panel speaker only, never transmitted ----

static ct_player_t s_prev;
static vplay_t s_prev_v;
static uint8_t *s_prev_v_stage;
static int s_prev_v_len;
static cfg_ct_seg_t s_prev_segs[CFG_CT_SEGS], s_prev_stage[CFG_CT_SEGS];
static bool s_prev_req;
static portMUX_TYPE s_prev_mux = portMUX_INITIALIZER_UNLOCKED;

void repeater_preview_ct(const cfg_ct_seg_t *segs)
{
    taskENTER_CRITICAL(&s_prev_mux);
    memcpy(s_prev_stage, segs, sizeof(s_prev_stage));
    s_prev_req = true;
    taskEXIT_CRITICAL(&s_prev_mux);
}

void repeater_preview_voice(uint8_t *ulaw, int len)
{
    taskENTER_CRITICAL(&s_prev_mux);
    uint8_t *old = s_prev_v_stage;  // one waiting and not started yet: replaced
    s_prev_v_stage = ulaw;
    s_prev_v_len = len;
    taskEXIT_CRITICAL(&s_prev_mux);
    free(old);
}

void repeater_preview_mix(float *spk)
{
    taskENTER_CRITICAL(&s_prev_mux);
    bool start = s_prev_req;
    if (start) {
        memcpy(s_prev_segs, s_prev_stage, sizeof(s_prev_segs));
        s_prev_req = false;
    }
    uint8_t *v = s_prev_v_stage;
    int vlen = s_prev_v_len;
    s_prev_v_stage = NULL;
    taskEXIT_CRITICAL(&s_prev_mux);
    if (start)
        ct_start_p(&s_prev, s_prev_segs);
    ct_run_p(&s_prev, spk);
    if (v) {
        vp_stop(&s_prev_v);
        s_prev_v = (vplay_t){ .p = v, .len = vlen, .owned = true };
    }
    vp_mix(&s_prev_v, spk, voice_gain());
}

static const char *id_text(void)
{
    return g_cfg.cw_id[0] ? g_cfg.cw_id : g_cfg.callsign;
}

// Local RX, RX time-out, and the courtesy-tone reschedules for the local,
// link and other-port talkers. Returns true while the local RX is valid.
static bool rx_edges(int port, rpt_t *R, const port_cfg_t *pc, const rpt_in_t *in, uint32_t t)
{
    bool tones_on = pc->duplex >= 1;

    // --- local RX and timeout timer
    if (in->rx_active && !R->rx_prev) {
        R->rx_start_ms = t;
        R->timed_out = false;
        g_state.keyups++;
        control_local_keyup();
    }
    if (in->rx_active && !R->timed_out && !g_ctl.tot_disabled && t - R->rx_start_ms > (uint32_t)pc->tot_s * 1000) {
        R->timed_out = true;
        g_state.timeouts++;  // logged by the main loop: no logging on the audio path
    }
    bool rx_ok = in->rx_active && !R->timed_out;
    if (rx_ok)
        R->rx_valid_ms = t;
    if (!in->rx_active && R->rx_prev) {
        if (R->timed_out) {
            __atomic_or_fetch(&s_to_due, 1u << port, __ATOMIC_RELEASE);
            R->timed_out = false;
        } else if (tones_on && t - R->rx_start_ms > 300) {
            R->ct_pending = g_cfg.ct_local;
            R->ct_wait_ms = g_cfg.ct_delay_ms > 0 ? g_cfg.ct_delay_ms : 1;
        }
    }
    R->rx_prev = in->rx_active;

    // --- network talker ended: link courtesy tone
    if (!in->net_rx && R->net_prev && tones_on && !rx_ok) {
        R->ct_pending = g_cfg.ct_link;
        R->ct_wait_ms = g_cfg.ct_delay_ms > 0 ? g_cfg.ct_delay_ms : 1;
    }
    R->net_prev = in->net_rx;
    // --- other port's talker ended: the other port is a node linked to
    // this one, so it gets the link courtesy tone, or its own if set
    if (!in->other_rx && R->other_prev && tones_on && !rx_ok && !in->net_rx) {
        R->ct_pending = g_cfg.ct_port_on ? g_cfg.ct_port : g_cfg.ct_link;
        R->ct_wait_ms = g_cfg.ct_delay_ms > 0 ? g_cfg.ct_delay_ms : 1;
    }
    R->other_prev = in->other_rx;
    return rx_ok;
}

// In-use and idle ID, and queued telemetry. Returns true while an ID or a
// message is playing.
static bool id_and_telem(rpt_t *R, const port_cfg_t *pc, uint32_t t, bool busy, bool tone_active, float *tones)
{
    // --- CW: queued messages, then ID.
    // In-use ID: when there has been activity and the interval is up (or no
    // ID yet), waiting for a quiet moment for at most id_polite_s, but never
    // past 10 minutes from the last ID.
    // Idle ID: optional, when nothing has been on the air for id_idle_s.
    if (!cw_active(&R->cw) && !vp_active(&R->vp)) {
        cwmsg_t m;
        bool need_id = false, idle_id = false;
        bool id_on = pc->id_mode == ID_CONTROLLER && id_text()[0];
        if (id_on && (R->force_id || R->activity_since_id)) {
            uint32_t ival = (uint32_t)g_cfg.id_interval_s * 1000;
            uint32_t polite = (uint32_t)g_cfg.id_polite_s * 1000;
            if (ival + polite > 600000)
                polite = ival < 600000 ? 600000 - ival : 0;
            uint32_t due_since;  // how long the ID has been due
            bool due;
            if (!R->ever_id) {
                due = true;
                due_since = t - R->activity_ms;
            } else {
                due = t - R->last_id_ms >= ival;
                due_since = t - R->last_id_ms - ival;
            }
            if (R->force_id)
                need_id = !busy || due_since >= polite;
            else if (due)
                need_id = !busy || due_since >= polite;
        } else if (id_on && g_cfg.id_idle_s > 0 && !busy && !tone_active && R->ct_wait_ms == 0 &&
                   t - R->last_id_ms >= (uint32_t)g_cfg.id_idle_s * 1000) {
            need_id = idle_id = true;
        }
        if (need_id) {
            // voice ID when the channel is clear; over a talker it is CW
            // (app_rpt's idtalkover)
            const uint8_t *idp;
            int idl;
            if (g_cfg.id_voice && !busy && voice_id_get(&idp, &idl))
                R->vp = (vplay_t){ .p = idp, .len = idl, .is_id = true };
            else
                cw_start(&R->cw, id_text(), g_cfg.cw_wpm, g_cfg.cw_pitch, tone_amp());
            R->cw_is_id = true;
            R->cw_is_telem = false;
            if (!(idle_id ? g_cfg.id_idle_ctcss : g_cfg.id_ctcss))
                R->no_pl = true;
            R->last_id_ms = t;
            R->ever_id = true;
            R->activity_since_id = false;
            R->force_id = false;
        } else {
            // holdofftelem: telemetry waits until nobody is talking (app_rpt
            // holds it while the receiver or a link is active)
            if (!R->telem_held && R->cwq && xQueueReceive(R->cwq, &m, 0) == pdTRUE) {
                R->held = m;
                R->telem_held = true;
            }
            if (R->telem_held && !(R->held.telem && g_cfg.telem_holdoff && busy)) {
                R->telem_held = false;
                if (R->held.voice)
                    R->vp = (vplay_t){ .p = R->held.voice, .len = R->held.vlen, .owned = true };
                else
                    cw_start(&R->cw, R->held.text, g_cfg.cw_wpm, g_cfg.cw_pitch, tone_amp());
                R->cw_is_id = false;
                R->cw_is_telem = R->held.telem;
            }
        }
    }
    bool cw_on = cw_active(&R->cw) || vp_active(&R->vp);
    if (cw_on) {
        // telemetry over a talker is ducked (telemduckdb); IDs are not
        float duck = R->cw_is_telem && busy ? db_to_lin(g_cfg.telem_duck_db) : 1.0f;
        if (cw_active(&R->cw)) {
            if (duck < 1.0f) {
                float tmp[FRAME_N] = { 0 };
                cw_mix(&R->cw, tmp, FRAME_N);
                for (int i = 0; i < FRAME_N; i++)
                    tones[i] += tmp[i] * duck;
            } else
                cw_mix(&R->cw, tones, FRAME_N);
        }
        vp_mix(&R->vp, tones, voice_gain() * duck);
    }
    return cw_on;
}

void repeater_frame(int port, const rpt_in_t *in, rpt_out_t *out, float *tones)
{
    rpt_t *R = &s_rpt[port];
    port_cfg_t pc;
    port_cfg_get(port, &pc);
    uint32_t t = now_ms();
    int duplex = pc.duplex;
    bool repeat_mode = duplex == 2;
    bool full = duplex >= 2;

    bool rx_ok = rx_edges(port, R, &pc, in, t);

    bool remote = in->net_rx || in->other_rx;  // audio from elsewhere to send
    bool busy = rx_ok || remote || in->mic_ptt;
    if (busy)
        R->ct_wait_ms = 0;  // someone keyed again: their unkey reschedules it

    // --- courtesy tone
    if (R->ct_wait_ms > 0 && !busy) {
        R->ct_wait_ms -= FRAME_MS;
        if (R->ct_wait_ms <= 0) {
            R->ct_wait_ms = 0;
            ct_start_p(&R->ct, R->ct_pending);
        }
    }
    bool tone_active = ct_run_p(&R->ct, tones);

    bool cw_on = id_and_telem(R, &pc, t, busy, tone_active, tones);

    // --- keying decision
    bool want = (repeat_mode && rx_ok) || remote || in->mic_ptt || tone_active || cw_on;
    if (full && R->ct_wait_ms > 0)
        want = true;  // keep carrier up for the courtesy tone
    // Clear-channel wait (link radio): before keying up from idle, wait while
    // the far end is talking (our COS is up), for at most clear_wait_s, so
    // both ends of a simplex link don't transmit over each other.
    if (want && !R->tx_prev && pc.clear_wait_s > 0 && in->rx_active) {
        if (!R->cc_waiting) {
            R->cc_waiting = true;
            R->cc_start_ms = t;
        }
        if (t - R->cc_start_ms < (uint32_t)pc.clear_wait_s * 1000)
            want = false;
    } else if (!want || R->tx_prev) {
        R->cc_waiting = false;
    }
    if (want && R->tx_prev)
        R->cc_waiting = false;
    if (full && want)
        R->hang_until = t + (g_ctl.alt_hang ? pc.alt_hang_ms : pc.hang_ms);
    bool hang = full && (int32_t)(R->hang_until - t) > 0;
    out->ptt = (want || hang) && !g_ctl.tx_disabled;  // cop,3: transmitter off
    out->repeat_rx = repeat_mode && rx_ok;
    out->rx_valid = rx_ok;
    out->timed_out = R->timed_out;

    // An ID set to go without CTCSS keeps the tone off for the rest of that
    // transmission (ID and hang tail), unless real traffic comes along.
    bool traffic = out->repeat_rx || remote || in->mic_ptt;
    if (!out->ptt || traffic)
        R->no_pl = false;
    out->ctcss_mute = R->no_pl;

    if (out->ptt) {
        if (!R->tx_prev)
            R->tx_start_ms = t;
        // real traffic on the air means an ID is owed (tails and the ID itself don't count)
        if (busy && (out->repeat_rx || remote || in->mic_ptt) && !R->activity_since_id) {
            R->activity_since_id = true;
            R->activity_ms = t;
        }
        if (port == 0)
            g_state.tx_ms_total += FRAME_MS;
    }
    R->tx_prev = out->ptt;
}
