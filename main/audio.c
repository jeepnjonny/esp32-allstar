// SPDX-License-Identifier: GPL-3.0-or-later
// Real-time audio: I2S at 16 kHz (PCM1808 in, PCM5102A out), processed at
// 8 kHz in 20 ms frames. Left = radio port, right = speaker mic.
#include "audio.h"
#include "board.h"
#include "board_pins.h"
#include "config.h"
#include "node_state.h"
#include "dsp.h"
#include "dtmf.h"
#include "dtmf_cmd.h"
#include "ctcss.h"
#include "links.h"
#include "iax2.h"
#include "repeater.h"
#include "commands.h"
#include "ulaw.h"
#include <string.h>
#include <stdlib.h>
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"

static const char *TAG = "audio";

#define N16 (FRAME_N * 2)
static i2s_chan_handle_t s_tx, s_rx;
static int32_t s_inbuf[N16 * 2], s_outbuf[N16 * 2];

static struct {
    resamp_t dec_l, dec_r, int_l, int_r;
    hpf6_t   hpf_rx, hpf_mic;
    emph_t   deemph, preemph;
    ctcss_det_t ctcss;
    vox_t    vox;
    dtmf_det_t dtmf_rx, dtmf_mic;
    dtmf_cmd_t cmd;
    tone_t   ctcss_enc;
    tone_t   test;
    int      test_frames;
    float    rx_delay[3][FRAME_N];   // repeat-path delay for DTMF muting
    int      dtmf_hold;              // frames left to mute
    bool     link_sending[MAX_LINKS_HARD];
    bool     links_were_sending;     // last frame had link audio: kick once more for the unkey
    int      link_idle[MAX_LINKS_HARD];
    uint32_t cfg_gen;
    int      mic_hold;               // frames of mic audio still ignored after its PTT
    bool     mic_ptt_prev;
    bool     filters_ready;          // fixed filters set up (once)
    float    ctcss_rx_hz, vox_db, ctcss_tx_hz, ctcss_tx_db;   // settings the detectors were built with
    int      vox_hang_ms;
} A;

static volatile bool s_reload;

// Web Listen queue: 20 frames (400 ms) of mu-law in PSRAM, allocated on
// first use. One writer (this task) moves s_lw, one reader (the web
// server's task) moves s_lr; each frame is FRAME_N bytes.
#define LISTEN_FRAMES 20
static uint8_t *s_listen;
static volatile uint32_t s_lw, s_lr;
static volatile bool s_listen_on;

void audio_listen(bool on)
{
    if (on && !s_listen) {
        s_listen = heap_caps_malloc(LISTEN_FRAMES * FRAME_N, MALLOC_CAP_SPIRAM);
        if (!s_listen) s_listen = malloc(LISTEN_FRAMES * FRAME_N);
    }
    if (on && !s_listen_on) s_lr = s_lw;      // start fresh: drop what an earlier listener left
    s_listen_on = on && s_listen;
}

size_t audio_listen_read(uint8_t *buf, size_t cap)
{
    size_t n = 0;
    while (s_listen && s_lr != s_lw && n + FRAME_N <= cap) {
        memcpy(buf + n, s_listen + (s_lr % LISTEN_FRAMES) * FRAME_N, FRAME_N);
        __sync_synchronize();
        s_lr++;
        n += FRAME_N;
    }
    return n;
}

#if CONFIG_ALLSTAR_AUDIO_DIAG
#include <math.h>
static portMUX_TYPE s_diag_mux = portMUX_INITIALIZER_UNLOCKED;
static audio_diag_t s_diag;
static volatile int   s_gen_ch;
static volatile float s_gen_hz = 1000, s_gen_dbfs = -10;
static float s_gen_ph;

static void diag_channel(const int32_t *buf, audio_diag_ch_t *c)
{
    int32_t mn = INT32_MAX, mx = INT32_MIN;
    uint32_t bor = 0, band = 0xFFFFFFFFu;
    double sum = 0, sq = 0;
    int nz = 0;
    for (int i = 0; i < N16; i++) {
        int32_t v = buf[2 * i];
        if (v < mn) mn = v;
        if (v > mx) mx = v;
        bor |= (uint32_t)v;
        band &= (uint32_t)v;
        nz += v != 0;
        double f = v * (1.0 / 2147483648.0);
        sum += f;
        sq += f * f;
    }
    double mean = sum / N16, var = sq / N16 - mean * mean;
    c->min = mn; c->max = mx; c->nonzero = nz;
    c->bits_or = bor; c->bits_and = band;
    c->dc_dbfs = fabs(mean) > 1e-7 ? 20.0f * log10f(fabsf((float)mean)) : -140.0f;
    c->ac_dbfs = var > 1e-14 ? 10.0f * log10f((float)var) : -140.0f;
    for (int i = 0; i < 4; i++) c->first[i] = buf[2 * i];
}

static void diag_input(const int32_t *in)
{
    audio_diag_ch_t l, r;
    diag_channel(in, &l);
    diag_channel(in + 1, &r);
    taskENTER_CRITICAL(&s_diag_mux);
    s_diag.frames++;
    s_diag.zero_frames_l += l.nonzero == 0;
    s_diag.zero_frames_r += r.nonzero == 0;
    s_diag.l = l;
    s_diag.r = r;
    taskEXIT_CRITICAL(&s_diag_mux);
}

static void diag_output(int32_t *out)
{
    int ch = s_gen_ch;
    if (!ch) return;
    float amp = powf(10.0f, s_gen_dbfs / 20.0f), step = 2.0f * (float)M_PI * s_gen_hz / DSP_FS_CODEC;
    for (int i = 0; i < N16; i++) {
        int32_t v = (int32_t)(amp * sinf(s_gen_ph) * 2147483647.0f) & ~0xFF;
        s_gen_ph += step;
        if (s_gen_ph > 2.0f * (float)M_PI) s_gen_ph -= 2.0f * (float)M_PI;
        if (ch & 1) out[2 * i] = v;
        if (ch & 2) out[2 * i + 1] = v;
    }
}

void audio_diag_get(audio_diag_t *out)
{
    taskENTER_CRITICAL(&s_diag_mux);
    *out = s_diag;
    taskEXIT_CRITICAL(&s_diag_mux);
}

void audio_diag_tone(int ch, float hz, float dbfs)
{
    if (hz < 20) hz = 20;
    if (hz > 7000) hz = 7000;
    if (dbfs > 0) dbfs = 0;
    if (dbfs < -90) dbfs = -90;
    s_gen_hz = hz;
    s_gen_dbfs = dbfs;
    s_gen_ch = ch & 3;
}

void audio_diag_tone_get(int *ch, float *hz, float *dbfs) { *ch = s_gen_ch; *hz = s_gen_hz; *dbfs = s_gen_dbfs; }
#endif

void audio_reload(void) { s_reload = true; }

void audio_test_tone(int seconds)
{
    A.test_frames = seconds * 50;
}

// Called at start and after every settings change (including *90/*91 and
// mic on/off by DTMF). Detectors are rebuilt only when their own settings
// changed: resetting the CTCSS or VOX detector mid-transmission would drop
// COS for a moment and send a courtesy tone.
static void apply_config(void)
{
    if (!A.filters_ready) {               // fixed filters: set up once
        hpf6_init(&A.hpf_rx, DSP_FS, 300);    // 300 Hz voice high-pass, keeps CTCSS out
        hpf6_init(&A.hpf_mic, DSP_FS, 300);
        deemph_init(&A.deemph, DSP_FS);
        preemph_init(&A.preemph, DSP_FS);
        tone_set(&A.test, DSP_FS, 1000, 0, db_to_lin(-10));
        A.ctcss_rx_hz = A.ctcss_tx_hz = -1;   // force the first build of everything below
        A.vox_hang_ms = -1;
        A.filters_ready = true;
    }
    if (g_cfg.ctcss_rx_hz != A.ctcss_rx_hz) {
        ctcss_init(&A.ctcss, g_cfg.ctcss_rx_hz);
        A.ctcss_rx_hz = g_cfg.ctcss_rx_hz;
    }
    if (g_cfg.vox_db != A.vox_db || g_cfg.vox_hang_ms != A.vox_hang_ms) {
        vox_init(&A.vox, g_cfg.vox_db, g_cfg.vox_hang_ms);
        A.vox_db = g_cfg.vox_db;
        A.vox_hang_ms = g_cfg.vox_hang_ms;
    }
    if (g_cfg.ctcss_tx_hz != A.ctcss_tx_hz || g_cfg.ctcss_tx_db != A.ctcss_tx_db) {
        tone_set(&A.ctcss_enc, DSP_FS, g_cfg.ctcss_tx_hz, 0, db_to_lin(g_cfg.ctcss_tx_db));
        tone_key(&A.ctcss_enc, false);
        A.ctcss_tx_hz = g_cfg.ctcss_tx_hz;
        A.ctcss_tx_db = g_cfg.ctcss_tx_db;
    }
    board_set_rx_sel(g_cfg.rx_sel);
    board_set_panel_spk(g_cfg.panel_spk);
    A.cfg_gen = config_generation();
}

static void on_command(const char *cmd, void *ctx) { (void)ctx; commands_submit(cmd, CMD_SRC_RF); }

static void i2s_setup(void)
{
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    cc.dma_desc_num = 6;
    cc.dma_frame_num = N16;              // one 20 ms frame per DMA buffer
    cc.auto_clear = true;                // send silence on underrun
    ESP_ERROR_CHECK(i2s_new_channel(&cc, &s_tx, &s_rx));
    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(DSP_FS_CODEC),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = PIN_I2S_MCLK, .bclk = PIN_I2S_BCLK, .ws = PIN_I2S_WS,
            .dout = PIN_I2S_DOUT, .din = PIN_I2S_DIN,
        },
    };
    sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;   // 4.096 MHz for PCM1808
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_tx, &sc));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_rx, &sc));
    // preload TX with silence so read and write stay one frame apart
    size_t w;
    memset(s_outbuf, 0, sizeof(s_outbuf));
    for (int i = 0; i < 2; i++) i2s_channel_preload_data(s_tx, s_outbuf, sizeof(s_outbuf), &w);
    ESP_ERROR_CHECK(i2s_channel_enable(s_tx));
    ESP_ERROR_CHECK(i2s_channel_enable(s_rx));
}

static bool cos_input(float *rx8k_raw, float *rx8k_hpf)
{
    bool ctcss_fw = false;
    if (g_cfg.cos_src == COS_CTCSS_FW || g_cfg.ctcss_and_cos) ctcss_fw = ctcss_process(&A.ctcss, rx8k_raw, FRAME_N);
    bool vox = vox_run(&A.vox, rx8k_hpf, FRAME_N);
    bool line_hi = false, cos = false;
    switch (g_cfg.cos_src) {
    case COS_DB9:      line_hi = board_cos_db9(); cos = line_hi == g_cfg.cos_active_high; break;
    case COS_DIN:      line_hi = board_cos_din(); cos = line_hi == g_cfg.cos_active_high; break;
    case COS_VOX:      cos = vox; break;
    case COS_CTCSS_HW: cos = board_ctcss_det(); break;
    case COS_CTCSS_FW: cos = ctcss_fw; break;
    default:           cos = false; break;
    }
    if (g_cfg.ctcss_and_cos && (g_cfg.cos_src == COS_DB9 || g_cfg.cos_src == COS_DIN)) cos = cos && ctcss_fw;
    // Debounce: the carrier state only changes after 2 frames (40 ms) in a
    // row agree, so a noise burst or a pin glitch can't key the repeater.
    static bool cos_db, cos_last;
    if (cos == cos_last) cos_db = cos;
    cos_last = cos;
    g_state.rx_cos = cos_db;
    g_state.rx_ctcss = ctcss_fw || board_ctcss_det();
    g_state.rx_vox = vox;
    return cos_db;
}

static void audio_task(void *arg)
{
    static float l16[N16], r16[N16], rx[FRAME_N], rx_raw[FRAME_N], mic[FRAME_N];
    static float net[MAX_LINKS_HARD][FRAME_N];
    static bool  net_ok[MAX_LINKS_HARD];
    static float tx[FRAME_N], spk[FRAME_N], tones[FRAME_N], mix[FRAME_N], o16l[N16], o16r[N16];

    esp_task_wdt_add(NULL);
    resamp_init_tables();
    apply_config();
    dtmf_init(&A.dtmf_rx);
    dtmf_init(&A.dtmf_mic);
    dtmf_cmd_init(&A.cmd, on_command, NULL);
    board_set_dac_mute(false);            // the LM386 is always powered; XSMT is the mute

    for (;;) {
        size_t got = 0;
        if (i2s_channel_read(s_rx, s_inbuf, sizeof(s_inbuf), &got, pdMS_TO_TICKS(100)) != ESP_OK || got != sizeof(s_inbuf)) {
            g_state.audio_overruns++;
            continue;
        }
        esp_task_wdt_reset();
#if CONFIG_ALLSTAR_AUDIO_DIAG
        diag_input(s_inbuf);
#endif
        if (s_reload || A.cfg_gen != config_generation()) { s_reload = false; apply_config(); }

        // --- input: deinterleave, 24-bit in 32-bit slots, decimate to 8 kHz
        for (int i = 0; i < N16; i++) {
            l16[i] = s_inbuf[2 * i] * (1.0f / 2147483648.0f);
            r16[i] = s_inbuf[2 * i + 1] * (1.0f / 2147483648.0f);
        }
        decim2_run(&A.dec_l, l16, rx_raw, FRAME_N);
        decim2_run(&A.dec_r, r16, mic, FRAME_N);

        // --- radio RX chain
        float rxg = db_to_lin(g_cfg.rx_gain_db);
        for (int i = 0; i < FRAME_N; i++) rx_raw[i] *= rxg;
        if (g_cfg.rx_deemph) deemph_run(&A.deemph, rx_raw, FRAME_N);
        memcpy(rx, rx_raw, sizeof(rx));
        hpf6_run(&A.hpf_rx, rx, FRAME_N);
        bool cos = cos_input(rx_raw, rx);
        g_state.rx_dbfs = block_dbfs(rx, FRAME_N);

        // --- speaker mic chain
        bool mic_ptt = g_cfg.kmic_enable && g_state.mic_ptt;
        float micg = db_to_lin(g_cfg.mic_gain_db);
        for (int i = 0; i < FRAME_N; i++) mic[i] *= micg;
        hpf6_run(&A.hpf_mic, mic, FRAME_N);
        // The PTT switch shares the mic's sleeve/line, so pressing it puts a
        // click on the audio: ignore the mic for 260 ms (13 frames) after PTT.
        if (mic_ptt && !A.mic_ptt_prev) A.mic_hold = 13;
        A.mic_ptt_prev = mic_ptt;
        if (A.mic_hold > 0) { A.mic_hold--; memset(mic, 0, sizeof(mic)); }
        g_state.mic_dbfs = block_dbfs(mic, FRAME_N);

        // --- DTMF (commands and muting)
        bool tone_rx = false, tone_mic = false;
        uint32_t t = now_ms();
        if (cos) {
            char d = dtmf_process(&A.dtmf_rx, rx, FRAME_N, &tone_rx);
            if (d && g_cfg.dtmf_rf) dtmf_cmd_digit(&A.cmd, d, t);
        }
        if (mic_ptt) {
            char d = dtmf_process(&A.dtmf_mic, mic, FRAME_N, &tone_mic);
            if (d && g_cfg.dtmf_mic) dtmf_cmd_digit(&A.cmd, d, t);
        }
        dtmf_cmd_tick(&A.cmd, t);
        if (g_cfg.dtmf_mute && (tone_rx || tone_mic)) A.dtmf_hold = 4;
        // two-frame delay on the repeat path so the first DTMF frame is caught
        memmove(A.rx_delay[1], A.rx_delay[0], sizeof(A.rx_delay[0]) * 2);
        memcpy(A.rx_delay[0], rx, sizeof(rx));
        memcpy(rx, A.rx_delay[2], sizeof(rx));
        if (A.dtmf_hold > 0) {
            A.dtmf_hold--;
            memset(rx, 0, sizeof(rx));
            if (tone_mic) memset(mic, 0, sizeof(mic));
        }

        // --- network audio
        bool any_net = false;
        for (int i = 0; i < MAX_LINKS_HARD; i++) {
            net_ok[i] = link_audio_pull(i, net[i]);
            any_net |= net_ok[i];
        }

        // --- repeater logic
        rpt_in_t ri = { .rx_active = cos, .mic_ptt = mic_ptt, .net_rx = any_net };
        rpt_out_t ro;
        memset(tones, 0, sizeof(tones));
        repeater_frame(&ri, &ro, tones);
        g_state.rx_active = ro.rx_valid;
        g_state.rx_timed_out = ro.timed_out;

        // --- mix radio TX
        memset(tx, 0, sizeof(tx));
        if (ro.repeat_rx) for (int i = 0; i < FRAME_N; i++) tx[i] += rx[i];
        if (mic_ptt) for (int i = 0; i < FRAME_N; i++) tx[i] += mic[i];
        for (int k = 0; k < MAX_LINKS_HARD; k++)
            if (net_ok[k]) for (int i = 0; i < FRAME_N; i++) tx[i] += net[k][i];
        g_state.tx_audio = ro.repeat_rx || mic_ptt || any_net;
        if (A.test_frames > 0) {
            A.test_frames--;
            tone_key(&A.test, true);
        } else tone_key(&A.test, false);
        tone_mix(&A.test, tx, FRAME_N);
        for (int i = 0; i < FRAME_N; i++) tx[i] += tones[i];
        if (g_cfg.tx_preemph) preemph_run(&A.preemph, tx, FRAME_N);
        float txg = db_to_lin(g_cfg.tx_gain_db);
        for (int i = 0; i < FRAME_N; i++) tx[i] *= txg;
        soft_limit(tx, FRAME_N);
        bool keyed = g_state.ptt_out;
        bool pl = keyed && !ro.ctcss_mute;
        tone_key(&A.ctcss_enc, pl && g_cfg.ctcss_tx_hz > 0);
        tone_mix(&A.ctcss_enc, tx, FRAME_N);            // after HPF/limiter: sub-audible
        board_set_ctcss_enc(pl && g_cfg.ctcss_enc_pin);
        g_state.ptt_want = ro.ptt || A.test_frames > 0;
        g_state.tx_dbfs = block_dbfs(tx, FRAME_N);

        // --- speaker: what is on the channel; muted while the mic talks
        memset(spk, 0, sizeof(spk));
        if (!mic_ptt) {
            if (ro.rx_valid) for (int i = 0; i < FRAME_N; i++) spk[i] += rx[i];
            for (int k = 0; k < MAX_LINKS_HARD; k++)
                if (net_ok[k]) for (int i = 0; i < FRAME_N; i++) spk[i] += net[k][i];
            for (int i = 0; i < FRAME_N; i++) spk[i] += tones[i];
        }
        repeater_preview_mix(spk);                      // courtesy tone test, speaker only
        if (s_listen_on && s_lw - s_lr < LISTEN_FRAMES) {   // web Listen, before the volume control (full: frame dropped)
            uint8_t *u = s_listen + (s_lw % LISTEN_FRAMES) * FRAME_N;
            for (int i = 0; i < FRAME_N; i++) {
                float v = spk[i] + (mic_ptt ? mic[i] : 0.0f);
                if (v > 0.999f) v = 0.999f;
                if (v < -0.999f) v = -0.999f;
                u[i] = ulaw_encode((int16_t)(v * 32767.0f));
            }
            __sync_synchronize();                       // the frame is written before the reader sees it
            s_lw++;
        }
        // Volume: the PCM5102A has no volume register, so this digital gain is
        // the volume control. The bottom of the slider (-40 dB) is off.
        float sg = g_cfg.spk_gain_db <= -40.0f ? 0.0f : db_to_lin(g_cfg.spk_gain_db);
        for (int i = 0; i < FRAME_N; i++) spk[i] *= sg;
        soft_limit(spk, FRAME_N);
        g_state.spk_dbfs = block_dbfs(spk, FRAME_N);

        // --- links: everything except the link's own audio
        for (int k = 0; k < MAX_LINKS_HARD; k++) {
            link_t *l = &g_links[k];
            bool send = false;
            if (l->state == LS_UP && l->mode == LM_TRANSCEIVE) {
                memset(mix, 0, sizeof(mix));
                if (ro.rx_valid) { send = true; for (int i = 0; i < FRAME_N; i++) mix[i] += rx[i]; }
                if (mic_ptt)     { send = true; for (int i = 0; i < FRAME_N; i++) mix[i] += mic[i]; }
                for (int j = 0; j < MAX_LINKS_HARD; j++) {
                    // a local monitor link is heard here only (app_rpt MODE_LOCAL_MONITOR)
                    if (j == k || !net_ok[j] || g_links[j].mode == LM_LOCAL_MONITOR) continue;
                    send = true;
                    for (int i = 0; i < FRAME_N; i++) mix[i] += net[j][i];
                }
                if (send) {
                    soft_limit(mix, FRAME_N);
                    link_audio_push(k, mix);
                    A.link_sending[k] = true;
                    A.link_idle[k] = 0;
                }
            }
            if (!send && A.link_sending[k] && ++A.link_idle[k] >= 3) {   // 60 ms gap = unkey
                link_audio_unkey(k);
                A.link_sending[k] = false;
            }
        }
        // wake the IAX sender if any link has audio (or an unkey) waiting
        bool queued = false;
        for (int k = 0; k < MAX_LINKS_HARD; k++) queued |= A.link_sending[k];
        if (queued || A.links_were_sending) iax2_kick();
        A.links_were_sending = queued;

        // --- output: interpolate, interleave, write
        interp2_run(&A.int_l, tx, o16l, FRAME_N);
        interp2_run(&A.int_r, spk, o16r, FRAME_N);
        for (int i = 0; i < N16; i++) {
            float a = o16l[i], b = o16r[i];
            if (a > 0.999f) a = 0.999f;
            if (a < -0.999f) a = -0.999f;
            if (b > 0.999f) b = 0.999f;
            if (b < -0.999f) b = -0.999f;
            s_outbuf[2 * i] = (int32_t)(a * 2147483647.0f) & ~0xFF;
            s_outbuf[2 * i + 1] = (int32_t)(b * 2147483647.0f) & ~0xFF;
        }
#if CONFIG_ALLSTAR_AUDIO_DIAG
        diag_output(s_outbuf);
#endif
        size_t w;
        i2s_channel_write(s_tx, s_outbuf, sizeof(s_outbuf), &w, pdMS_TO_TICKS(40));
        // PTT heartbeat: one edge per 20 ms frame while the safety task has
        // PTT_REQ up. The hardware gate needs an edge at least every ~300 ms,
        // so if this loop stalls for any reason the radio unkeys by itself.
        // The safety task runs the only TX time-out, so the heartbeat also
        // stops if that task hasn't ticked for 100 ms: a hung safety task
        // can't leave the radio keyed with no time-out watching it.
        uint32_t now = now_ms();
        if (g_state.ptt_out && (int32_t)(now - g_state.safety_last_ms) < 100) board_toggle_hb();
        g_state.audio_frames++;
        g_state.audio_last_ms = now;
    }
}

void audio_start(void)
{
    i2s_setup();
    xTaskCreatePinnedToCore(audio_task, "audio_rt", 8192, NULL, 22, NULL, 1);
    ESP_LOGI(TAG, "audio running: %d Hz codec, %d Hz DSP", DSP_FS_CODEC, DSP_FS);
}
