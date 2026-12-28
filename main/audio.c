// SPDX-License-Identifier: GPL-3.0-or-later
// Real-time audio: two codec pairs at 16 kHz, processed at 8 kHz in 20 ms
// frames. Pair 1 (I2S0, master): left = port 1, right = speaker mic in and
// speaker out. Pair 2 (I2S1, slave on pair 1's clocks): left = port 2,
// right = spare.
//
// Routing follows app_rpt with port 2 as a second node linked to this one
// (portlink.h): port 1 hears port 2 while it is linked in any mode; port 2
// hears port 1 and the network only while it is linked in transceive. The
// network hears port 2 unless the link is a local monitor.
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
#include "portlink.h"
#include "iax2.h"
#include "repeater.h"
#include "commands.h"
#include "ulaw.h"
#include "setup_mode.h"
#include <string.h>
#include <stdlib.h>
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"

static const char *TAG = "audio";

#define N16 (FRAME_N * 2)
static i2s_chan_handle_t s_tx, s_rx, s_tx2, s_rx2;
static int32_t s_inbuf[N16 * 2], s_outbuf[N16 * 2];
static int32_t s_inbuf2[N16 * 2], s_outbuf2[N16 * 2];
static bool s_pair2_ok;  // pair 2 delivered its last frame

// One radio port's signal chain
typedef struct {
    resamp_t dec, intp;
    hpf6_t hpf;
    emph_t deemph, preemph;
    ctcss_det_t ctcss;
    vox_t vox;
    dtmf_det_t dtmf;
    dtmf_cmd_t cmd;
    tone_t ctcss_enc;
    tone_t test;
    int test_frames;
    float rx_delay[3][FRAME_N];                           // repeat-path delay for DTMF muting
    int dtmf_hold;                                        // frames left to mute
    bool cos_db, cos_last;                                // debounce
    uint32_t cos_since;                                   // when the (debounced) COS came up, for the stuck-COS lockout
    bool locked;                                          // stuck-COS lockout
    float ctcss_rx_hz, vox_db, ctcss_tx_hz, ctcss_tx_db;  // settings the detectors were built with
    int vox_hang_ms;
} port_dsp_t;

static struct {
    port_dsp_t p[NPORTS];
    resamp_t dec_mic, int_spk;
    hpf6_t hpf_mic;
    dtmf_det_t dtmf_mic;
    bool link_sending[MAX_LINKS_HARD];
    bool links_were_sending;  // last frame had link audio: kick once more for the unkey
    int link_idle[MAX_LINKS_HARD];
    uint32_t cfg_gen;
    int mic_hold;  // frames of mic audio still ignored after its PTT
    bool mic_ptt_prev;
    bool filters_ready;  // fixed filters set up (once)
} A;

static volatile bool s_reload;

// Web Listen queue: 20 frames (400 ms) of mu-law in PSRAM, allocated on
// first use. One writer (this task) moves s_lw, one reader (the web
// server's task) moves s_lr; each frame is FRAME_N bytes.
#define LISTEN_FRAMES 20
static uint8_t *s_listen;
static volatile uint32_t s_lw, s_lr;
static volatile bool s_listen_on;
static volatile int s_listen_src;  // 0 speaker, 1 port 1 RX, 2 port 2 RX

void audio_listen_source(int src)
{
    s_listen_src = src >= 0 && src <= NPORTS ? src : 0;
}

void audio_listen(bool on)
{
    if (on && !s_listen) {
        s_listen = heap_caps_malloc(LISTEN_FRAMES * FRAME_N, MALLOC_CAP_SPIRAM);
        if (!s_listen)
            s_listen = malloc(LISTEN_FRAMES * FRAME_N);
    }
    if (on && !s_listen_on)
        s_lr = s_lw;  // start fresh: drop what an earlier listener left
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
static volatile int s_gen_ch;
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
        if (v < mn)
            mn = v;
        if (v > mx)
            mx = v;
        bor |= (uint32_t)v;
        band &= (uint32_t)v;
        nz += v != 0;
        double f = v * (1.0 / 2147483648.0);
        sum += f;
        sq += f * f;
    }
    double mean = sum / N16, var = sq / N16 - mean * mean;
    c->min = mn;
    c->max = mx;
    c->nonzero = nz;
    c->bits_or = bor;
    c->bits_and = band;
    c->dc_dbfs = fabs(mean) > 1e-7 ? 20.0f * log10f(fabsf((float)mean)) : -140.0f;
    c->ac_dbfs = var > 1e-14 ? 10.0f * log10f((float)var) : -140.0f;
    for (int i = 0; i < 4; i++)
        c->first[i] = buf[2 * i];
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
    if (!ch)
        return;
    float amp = powf(10.0f, s_gen_dbfs / 20.0f), step = 2.0f * (float)M_PI * s_gen_hz / DSP_FS_CODEC;
    for (int i = 0; i < N16; i++) {
        int32_t v = (int32_t)(amp * sinf(s_gen_ph) * 2147483647.0f) & ~0xFF;
        s_gen_ph += step;
        if (s_gen_ph > 2.0f * (float)M_PI)
            s_gen_ph -= 2.0f * (float)M_PI;
        if (ch & 1)
            out[2 * i] = v;
        if (ch & 2)
            out[2 * i + 1] = v;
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
    if (hz < 20)
        hz = 20;
    if (hz > 7000)
        hz = 7000;
    if (dbfs > 0)
        dbfs = 0;
    if (dbfs < -90)
        dbfs = -90;
    s_gen_hz = hz;
    s_gen_dbfs = dbfs;
    s_gen_ch = ch & 3;
}

void audio_diag_tone_get(int *ch, float *hz, float *dbfs)
{
    *ch = s_gen_ch;
    *hz = s_gen_hz;
    *dbfs = s_gen_dbfs;
}
#endif

void audio_reload(void)
{
    s_reload = true;
}

static volatile int s_link_tone;  // frames of test tone still to send to links
void audio_link_tone(int seconds)
{
    s_link_tone = seconds * 50;
}

void audio_test_tone(int port, int seconds)
{
    if (port >= 0 && port < NPORTS)
        __atomic_store_n(&A.p[port].test_frames, seconds * 50, __ATOMIC_RELAXED);
}

// Called at start and after every settings change (including *90/*91 and
// mic on/off by DTMF). Detectors are rebuilt only when their own settings
// changed: resetting the CTCSS or VOX detector mid-transmission would drop
// COS for a moment and send a courtesy tone.
static void apply_port(int p)
{
    port_dsp_t *d = &A.p[p];
    port_cfg_t pc;
    port_cfg_get(p, &pc);
    if (pc.ctcss_rx_hz != d->ctcss_rx_hz) {
        ctcss_init(&d->ctcss, pc.ctcss_rx_hz);
        d->ctcss_rx_hz = pc.ctcss_rx_hz;
    }
    if (pc.vox_db != d->vox_db || pc.vox_hang_ms != d->vox_hang_ms) {
        vox_init(&d->vox, pc.vox_db, pc.vox_hang_ms);
        d->vox_db = pc.vox_db;
        d->vox_hang_ms = pc.vox_hang_ms;
    }
    if (pc.ctcss_tx_hz != d->ctcss_tx_hz || pc.ctcss_tx_db != d->ctcss_tx_db) {
        tone_set(&d->ctcss_enc, DSP_FS, pc.ctcss_tx_hz, 0, db_to_lin(pc.ctcss_tx_db));
        tone_key(&d->ctcss_enc, false);
        d->ctcss_tx_hz = pc.ctcss_tx_hz;
        d->ctcss_tx_db = pc.ctcss_tx_db;
    }
}

static void apply_config(void)
{
    if (!A.filters_ready) {  // fixed filters: set up once
        for (int p = 0; p < NPORTS; p++) {
            port_dsp_t *d = &A.p[p];
            hpf6_init(&d->hpf, DSP_FS, 300);  // 300 Hz voice high-pass, keeps CTCSS out
            deemph_init(&d->deemph, DSP_FS);
            preemph_init(&d->preemph, DSP_FS);
            tone_set(&d->test, DSP_FS, 1000, 0, db_to_lin(-10));
            d->ctcss_rx_hz = d->ctcss_tx_hz = -1;  // force the first build of everything in apply_port
            d->vox_hang_ms = -1;
        }
        hpf6_init(&A.hpf_mic, DSP_FS, 300);
        A.filters_ready = true;
    }
    for (int p = 0; p < NPORTS; p++)
        apply_port(p);
    board_set_panel_spk(g_cfg.panel_spk);
    A.cfg_gen = config_generation();
}

static void on_command(const char *cmd, void *ctx)
{
    int port = (int)(intptr_t)ctx;
    if (port == 1 && g_cfg.p2_dtmf == P2_DTMF_OFF)
        return;
    commands_submit(cmd, port == 1 ? CMD_SRC_RF2 : CMD_SRC_RF);
}

// Weaker pin drive slows the clock and data edges, which is where the radio
// noise from these long lines comes from. Set after the driver has claimed
// the pins; it does not touch the drive strength itself.
static void i2s_pin_drive(void)
{
    static const int8_t pins[] = {
        PIN_I2S_MCLK, PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S1_DOUT,
#if CONFIG_ALLSTAR_I2S1_OWN_CLOCKS
        PIN_I2S1_BCLK, PIN_I2S1_WS,
#endif
    };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++)
        ESP_ERROR_CHECK(gpio_set_drive_capability(pins[i], (gpio_drive_cap_t)CONFIG_ALLSTAR_I2S_DRIVE));
}

static void i2s_setup(void)
{
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    cc.dma_desc_num = 4;
    cc.dma_frame_num = N16;  // one 20 ms frame per DMA buffer
    cc.auto_clear = true;    // send silence on underrun
    ESP_ERROR_CHECK(i2s_new_channel(&cc, &s_tx, &s_rx));
    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(DSP_FS_CODEC),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = PIN_I2S_MCLK, .bclk = PIN_I2S_BCLK, .ws = PIN_I2S_WS,
            .dout = PIN_I2S_DOUT, .din = PIN_I2S_DIN,
        },
    };
    sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;  // 4.096 MHz for both PCM1808s
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_tx, &sc));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_rx, &sc));

    // Pair 2. Normally I2S1 is a slave on pair 1's BCLK and WS: the driver
    // only adds an input connection to those pins, so I2S0 keeps driving
    // them and both pairs run on the same clock edges.
#if CONFIG_ALLSTAR_I2S1_OWN_CLOCKS
    i2s_chan_config_t cc2 = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
#else
    i2s_chan_config_t cc2 = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_SLAVE);
#endif
    cc2.dma_desc_num = 4;
    cc2.dma_frame_num = N16;
    cc2.auto_clear = true;
    ESP_ERROR_CHECK(i2s_new_channel(&cc2, &s_tx2, &s_rx2));
    i2s_std_config_t sc2 = sc;
    sc2.gpio_cfg.mclk = I2S_GPIO_UNUSED;  // pair 2's PCM1808 takes MCLK from GPIO16 too
#if CONFIG_ALLSTAR_I2S1_OWN_CLOCKS
    sc2.gpio_cfg.bclk = PIN_I2S1_BCLK;
    sc2.gpio_cfg.ws = PIN_I2S1_WS;
#endif
    sc2.gpio_cfg.dout = PIN_I2S1_DOUT;
    sc2.gpio_cfg.din = PIN_I2S1_DIN;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_tx2, &sc2));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_rx2, &sc2));
    i2s_pin_drive();

    // preload TX with silence so read and write stay one frame apart
    size_t w;
    memset(s_outbuf, 0, sizeof(s_outbuf));
    memset(s_outbuf2, 0, sizeof(s_outbuf2));
    for (int i = 0; i < 2; i++) {
        i2s_channel_preload_data(s_tx, s_outbuf, sizeof(s_outbuf), &w);
        i2s_channel_preload_data(s_tx2, s_outbuf2, sizeof(s_outbuf2), &w);
    }
    // the slave first, so it is listening when the master's clocks start
    ESP_ERROR_CHECK(i2s_channel_enable(s_tx2));
    ESP_ERROR_CHECK(i2s_channel_enable(s_rx2));
    ESP_ERROR_CHECK(i2s_channel_enable(s_tx));
    ESP_ERROR_CHECK(i2s_channel_enable(s_rx));
}

// Carrier detect for one port, with a 40 ms debounce and the stuck-COS
// lockout: a carrier held longer than stuck_cos_min minutes is ignored
// until it drops, so a radio left with its squelch open can't hold the
// repeater and the network forever.
static bool cos_input(int p, const port_cfg_t *pc, float *rx8k_raw, float *rx8k_hpf)
{
    port_dsp_t *d = &A.p[p];
    port_state_t *ps = &g_state.port[p];
    bool ctcss_fw = false;
    if (pc->cos_src == COS_CTCSS || pc->ctcss_and_cos)
        ctcss_fw = ctcss_process(&d->ctcss, rx8k_raw, FRAME_N);
    bool vox = vox_run(&d->vox, rx8k_hpf, FRAME_N);
    bool cos = false;
    bool pin = board_cos(p);  // raw radio COS line, before polarity: setup wizard shows it
    ps->cos_raw = pin;
    switch (pc->cos_src) {
    case COS_PIN:
        cos = pin == pc->cos_active_high;
        break;
    case COS_VOX:
        cos = vox;
        break;
    case COS_CTCSS:
        cos = ctcss_fw;
        break;
    default:
        cos = false;
        break;
    }
    if (pc->ctcss_and_cos && pc->cos_src == COS_PIN)
        cos = cos && ctcss_fw;
    if (!pc->on)
        cos = false;
    // Debounce: the carrier state only changes after 2 frames (40 ms) in a
    // row agree, so a noise burst or a pin glitch can't key the repeater.
    if (cos == d->cos_last)
        d->cos_db = cos;
    d->cos_last = cos;
    ps->cos = d->cos_db;
    ps->ctcss = ctcss_fw;
    ps->vox = vox;

    uint32_t t = now_ms();
    if (!d->cos_db) {
        d->cos_since = 0;
        d->locked = false;
    } else if (!d->cos_since)
        d->cos_since = t ? t : 1;
    else if (pc->stuck_cos_min > 0 && !d->locked && t - d->cos_since > (uint32_t)pc->stuck_cos_min * 60000u) {
        d->locked = true;
        g_state.timeouts++;  // counted with the RX time-outs; logged by the main loop
    }
    ps->cos_locked = d->locked;
    return d->cos_db && !d->locked;
}

// RX chain for one port: gain, de-emphasis, high-pass, carrier detect,
// DTMF (commands and muting) and the two-frame repeat delay.
static bool port_rx(int p, const port_cfg_t *pc, float *rx_raw, float *rx, uint32_t t)
{
    port_dsp_t *d = &A.p[p];
    float rxg = db_to_lin(pc->rx_gain_db);
    for (int i = 0; i < FRAME_N; i++)
        rx_raw[i] *= rxg;
    if (pc->rx_deemph)
        deemph_run(&d->deemph, rx_raw, FRAME_N);
    memcpy(rx, rx_raw, sizeof(float) * FRAME_N);
    hpf6_run(&d->hpf, rx, FRAME_N);
    bool cos = cos_input(p, pc, rx_raw, rx);
    g_state.port[p].rx_dbfs = block_dbfs(rx, FRAME_N);

    bool tone = false;
    if (cos && !setup_mode_active()) {
        char dg = dtmf_process(&d->dtmf, rx, FRAME_N, &tone);
        bool accept = p == 0 ? g_cfg.dtmf_rf : g_cfg.p2_dtmf != P2_DTMF_OFF;
        if (dg && accept)
            dtmf_cmd_digit(&d->cmd, dg, t);
    }
    dtmf_cmd_tick(&d->cmd, t);
    if (g_cfg.dtmf_mute && tone)
        d->dtmf_hold = 4;
    // two-frame delay on the repeat path so the first DTMF frame is caught
    memmove(d->rx_delay[1], d->rx_delay[0], sizeof(d->rx_delay[0]) * 2);
    memcpy(d->rx_delay[0], rx, sizeof(float) * FRAME_N);
    memcpy(rx, d->rx_delay[2], sizeof(float) * FRAME_N);
    if (d->dtmf_hold > 0) {
        d->dtmf_hold--;
        memset(rx, 0, sizeof(float) * FRAME_N);
    }
    return cos;
}

// TX chain for one port: test tone, controller tones, emphasis, gain,
// limiter, CTCSS encode.
static void port_tx(int p, const port_cfg_t *pc, float *tx, const float *tones, const rpt_out_t *ro)
{
    port_dsp_t *d = &A.p[p];
    bool test_on = false;
    if (__atomic_load_n(&d->test_frames, __ATOMIC_RELAXED) > 0) {
        int left = __atomic_sub_fetch(&d->test_frames, 1, __ATOMIC_RELAXED);
        test_on = left >= 0 && pc->on;  // a concurrent stop sets 0 and wins; an off port never keys
        tone_key(&d->test, test_on);
        if (test_on)
            repeater_note_test_tx(p);  // a test transmission owes the station ID too
    } else
        tone_key(&d->test, false);
    tone_mix(&d->test, tx, FRAME_N);
    for (int i = 0; i < FRAME_N; i++)
        tx[i] += tones[i];
    if (pc->tx_preemph)
        preemph_run(&d->preemph, tx, FRAME_N);
    float txg = db_to_lin(pc->tx_gain_db);
    for (int i = 0; i < FRAME_N; i++)
        tx[i] *= txg;
    soft_limit(tx, FRAME_N);
    bool pl = g_state.port[p].ptt_out && !ro->ctcss_mute;
    tone_key(&d->ctcss_enc, pl && pc->ctcss_tx_hz > 0);
    tone_mix(&d->ctcss_enc, tx, FRAME_N);  // after HPF/limiter: sub-audible
    g_state.port[p].ptt_want = ro->ptt || test_on;
    g_state.port[p].tx_dbfs = block_dbfs(tx, FRAME_N);
    if (!pc->on)
        memset(tx, 0, sizeof(float) * FRAME_N);
}

static inline void add(float *dst, const float *src)
{
    for (int i = 0; i < FRAME_N; i++)
        dst[i] += src[i];
}

static void to_codec(const float *l16, const float *r16, int32_t *out)
{
    for (int i = 0; i < N16; i++) {
        float a = l16[i], b = r16[i];
        if (a > 0.999f)
            a = 0.999f;
        if (a < -0.999f)
            a = -0.999f;
        if (b > 0.999f)
            b = 0.999f;
        if (b < -0.999f)
            b = -0.999f;
        out[2 * i] = (int32_t)(a * 2147483647.0f) & ~0xFF;
        out[2 * i + 1] = (int32_t)(b * 2147483647.0f) & ~0xFF;
    }
}

static void audio_task(void *arg)
{
    static float l16[N16], r16[N16], mic[FRAME_N], zero16[N16];
    static float rx_raw[NPORTS][FRAME_N], rx[NPORTS][FRAME_N], tx[NPORTS][FRAME_N], tones[NPORTS][FRAME_N];
    static float net[MAX_LINKS_HARD][FRAME_N];
    static bool net_ok[MAX_LINKS_HARD];
    static float netsum[FRAME_N], spk[FRAME_N], mix[FRAME_N], o16l[N16], o16r[N16];
    static bool rx_valid_prev[NPORTS];

    esp_task_wdt_add(NULL);
    resamp_init_tables();
    apply_config();
    for (int p = 0; p < NPORTS; p++) {
        dtmf_init(&A.p[p].dtmf);
        dtmf_cmd_init(&A.p[p].cmd, on_command, (void *)(intptr_t)p);
    }
    dtmf_init(&A.dtmf_mic);
    board_set_dac_mute(false);  // the LM386 is always powered; XSMT is the mute

    for (;;) {
        size_t got = 0;
        if (i2s_channel_read(s_rx, s_inbuf, sizeof(s_inbuf), &got, pdMS_TO_TICKS(100)) != ESP_OK ||
            got != sizeof(s_inbuf)) {
            g_state.audio_overruns++;
            continue;
        }
        esp_task_wdt_reset();
        // Pair 2 runs on the same clock, so its frame is ready (or nearly).
        // If it is missing, port 2 hears silence this frame and port 1 goes on.
        size_t got2 = 0;
        s_pair2_ok = i2s_channel_read(s_rx2, s_inbuf2, sizeof(s_inbuf2), &got2, pdMS_TO_TICKS(25)) == ESP_OK &&
                     got2 == sizeof(s_inbuf2);
        if (!s_pair2_ok)
            memset(s_inbuf2, 0, sizeof(s_inbuf2));
#if CONFIG_ALLSTAR_AUDIO_DIAG
        diag_input(s_inbuf);
#endif
        if (s_reload || A.cfg_gen != config_generation()) {
            s_reload = false;
            apply_config();
        }
        repeater_reset_apply();  // radio setup mode clears old timers and queues
        bool setup = setup_mode_active();
        uint32_t t = now_ms();
        port_cfg_t pc[NPORTS];
        for (int p = 0; p < NPORTS; p++)
            port_cfg_get(p, &pc[p]);

        // --- input: deinterleave, 24-bit in 32-bit slots, decimate to 8 kHz
        for (int i = 0; i < N16; i++) {
            l16[i] = s_inbuf[2 * i] * (1.0f / 2147483648.0f);
            r16[i] = s_inbuf[2 * i + 1] * (1.0f / 2147483648.0f);
        }
        decim2_run(&A.p[0].dec, l16, rx_raw[0], FRAME_N);
        decim2_run(&A.dec_mic, r16, mic, FRAME_N);
        for (int i = 0; i < N16; i++)
            l16[i] = s_inbuf2[2 * i] * (1.0f / 2147483648.0f);
        decim2_run(&A.p[1].dec, l16, rx_raw[1], FRAME_N);

        // --- radio RX chains (DTMF commands run from here)
        bool cos[NPORTS];
        for (int p = 0; p < NPORTS; p++)
            cos[p] = port_rx(p, &pc[p], rx_raw[p], rx[p], t);

        // --- speaker mic chain
        bool mic_ptt = g_cfg.kmic_enable && g_state.mic_ptt;
        float micg = db_to_lin(g_cfg.mic_gain_db);
        for (int i = 0; i < FRAME_N; i++)
            mic[i] *= micg;
        hpf6_run(&A.hpf_mic, mic, FRAME_N);
        // The PTT switch shares the mic's sleeve/line, so pressing it puts a
        // click on the audio: ignore the mic for 260 ms (13 frames) after PTT.
        if (mic_ptt && !A.mic_ptt_prev)
            A.mic_hold = 13;
        A.mic_ptt_prev = mic_ptt;
        if (A.mic_hold > 0) {
            A.mic_hold--;
            memset(mic, 0, sizeof(mic));
        }
        g_state.mic_dbfs = block_dbfs(mic, FRAME_N);
        if (mic_ptt && !setup_mode_active()) {
            bool tone_mic = false;
            char dg = dtmf_process(&A.dtmf_mic, mic, FRAME_N, &tone_mic);
            if (dg && g_cfg.dtmf_mic)
                dtmf_cmd_digit(&A.p[0].cmd, dg, t);
            if (g_cfg.dtmf_mute && tone_mic)
                memset(mic, 0, sizeof(mic));
        }
        bool mic_p[NPORTS] = {
            mic_ptt && !setup && (g_cfg.con_mic_to == MIC_ALL || g_cfg.con_mic_to == MIC_NET_P1),
            mic_ptt && !setup && (g_cfg.con_mic_to == MIC_ALL || g_cfg.con_mic_to == MIC_NET_P2),
        };

        // --- network audio
        bool any_net = false;
        memset(netsum, 0, sizeof(netsum));
        for (int i = 0; i < MAX_LINKS_HARD; i++) {
            net_ok[i] = link_audio_pull(i, net[i]);
            if (net_ok[i]) {
                any_net = true;
                add(netsum, net[i]);
            }
        }

        // --- port 2's link (portlink.h): who hears whom
        bool p2_on = pc[1].on;
        bool p2_up = p2_on && g_portlink.up;
        link_mode_t p2_mode = g_portlink.mode;
        bool p1_hears_p2 = p2_up;                                  // every mode: we hear them
        bool p2_hears_node = p2_up && p2_mode == LM_TRANSCEIVE;    // they hear us only in transceive
        bool net_hears_p2 = p2_up && p2_mode != LM_LOCAL_MONITOR;  // a local monitor stays here
        bool p2_net = p2_hears_node && g_cfg.p2_net_audio;

        // --- repeater logic, per port. The other port's audio counts if it
        // was valid last frame (20 ms late, so neither waits on the other).
        rpt_out_t ro[NPORTS];
        for (int p = 0; p < NPORTS; p++) {
            bool other = p == 0 ? p1_hears_p2 && rx_valid_prev[1] : p2_hears_node && rx_valid_prev[0];
            rpt_in_t ri = {
                .rx_active = cos[p],
                .mic_ptt = mic_p[p],
                .net_rx = any_net && (p == 0 || p2_net),
                .other_rx = other,
            };
            memset(tones[p], 0, sizeof(tones[p]));
            if (setup) {  // radio setup: no repeat, tones, ID or time-outs; carrier shows on RX
                ro[p] = (rpt_out_t){ .ptt = false, .repeat_rx = false, .rx_valid = cos[p], .timed_out = false };
            } else {
                repeater_frame(p, &ri, &ro[p], tones[p]);
            }
            g_state.port[p].rx_active = ro[p].rx_valid;
            g_state.port[p].rx_timed_out = ro[p].timed_out;
        }
        bool other_ok[NPORTS] = { p1_hears_p2 && rx_valid_prev[1], p2_hears_node && rx_valid_prev[0] };
        for (int p = 0; p < NPORTS; p++)
            rx_valid_prev[p] = ro[p].rx_valid;

        // --- mix each port's TX
        for (int p = 0; p < NPORTS; p++) {
            int o = 1 - p;
            memset(tx[p], 0, sizeof(tx[p]));
            if (ro[p].repeat_rx)
                add(tx[p], rx[p]);
            if (!setup && other_ok[p])
                add(tx[p], rx[o]);
            if (mic_p[p])
                add(tx[p], mic);
            if (!setup && any_net && (p == 0 || p2_net))
                add(tx[p], netsum);
            g_state.port[p].tx_audio = !setup && (ro[p].repeat_rx || other_ok[p] || mic_p[p] || (any_net && (p == 0 || p2_net)));
            port_tx(p, &pc[p], tx[p], tones[p], &ro[p]);
        }

        // --- speaker: what is on the air here; muted while the mic talks
        memset(spk, 0, sizeof(spk));
        if (!mic_ptt) {
            if (g_cfg.con_hear_p1 && ro[0].rx_valid)
                add(spk, rx[0]);
            if (g_cfg.con_hear_p2 && p2_on && ro[1].rx_valid)
                add(spk, rx[1]);
            if (g_cfg.con_hear_net && any_net)
                add(spk, netsum);
            add(spk, g_cfg.p1_role ? tones[0] : tones[1]);  // the main port's tones and announcements
        }
        repeater_preview_mix(spk);                         // courtesy tone test, speaker only
        if (s_listen_on && s_lw - s_lr < LISTEN_FRAMES) {  // web Listen (full: frame dropped)
            uint8_t *u = s_listen + (s_lw % LISTEN_FRAMES) * FRAME_N;
            int src = s_listen_src;  // read once: the web task may change it
            for (int i = 0; i < FRAME_N; i++) {
                float v = src ? rx_raw[src - 1][i] : spk[i] + (mic_ptt ? mic[i] : 0.0f);
                if (v > 0.999f)
                    v = 0.999f;
                if (v < -0.999f)
                    v = -0.999f;
                u[i] = ulaw_encode((int16_t)(v * 32767.0f));
            }
            __sync_synchronize();  // the frame is written before the reader sees it
            s_lw++;
        }
        // Volume is the front-panel knob in front of the LM386.
        soft_limit(spk, FRAME_N);
        g_state.spk_dbfs = block_dbfs(spk, FRAME_N);

        // --- links: everything except the link's own audio
        bool p2_to_net = net_hears_p2 && ro[1].rx_valid;
        static float link_tone[FRAME_N], tone_ph;
        bool tone_on = s_link_tone > 0;
        if (tone_on) {
            for (int i = 0; i < FRAME_N; i++) {
                link_tone[i] = 0.3f * sinf(tone_ph);
                tone_ph += 6.2831853f * 1000.0f / 8000.0f;
            }
            if (tone_ph > 6.2831853f)
                tone_ph -= 6.2831853f * (int)(tone_ph / 6.2831853f);
            s_link_tone--;
        }
        for (int k = 0; k < MAX_LINKS_HARD; k++) {
            link_t *l = &g_links[k];
            bool send = false;
            if (l->state == LS_UP && l->mode == LM_TRANSCEIVE && !setup) {
                memset(mix, 0, sizeof(mix));
                if (ro[0].rx_valid) {
                    send = true;
                    add(mix, rx[0]);
                }
                if (p2_to_net) {
                    send = true;
                    add(mix, rx[1]);
                }
                if (mic_ptt) {
                    send = true;
                    add(mix, mic);
                }
                if (tone_on) {
                    send = true;
                    add(mix, link_tone);
                }
                for (int j = 0; j < MAX_LINKS_HARD; j++) {
                    // a local monitor link is heard here only (app_rpt MODE_LOCAL_MONITOR)
                    if (j == k || !net_ok[j] || g_links[j].mode == LM_LOCAL_MONITOR)
                        continue;
                    send = true;
                    add(mix, net[j]);
                }
                if (send) {
                    soft_limit(mix, FRAME_N);
                    link_audio_push(k, mix);
                    A.link_sending[k] = true;
                    A.link_idle[k] = 0;
                }
            }
            if (!send && A.link_sending[k] && ++A.link_idle[k] >= 3) {  // 60 ms gap = unkey
                link_audio_unkey(k);
                A.link_sending[k] = false;
            }
        }
        // wake the IAX sender if any link has audio (or an unkey) waiting
        bool queued = false;
        for (int k = 0; k < MAX_LINKS_HARD; k++)
            queued |= A.link_sending[k];
        if (queued || A.links_were_sending)
            iax2_kick();
        A.links_were_sending = queued;

        // --- output: interpolate, interleave, write
        interp2_run(&A.p[0].intp, tx[0], o16l, FRAME_N);
        interp2_run(&A.int_spk, spk, o16r, FRAME_N);
        to_codec(o16l, o16r, s_outbuf);
#if CONFIG_ALLSTAR_AUDIO_DIAG
        diag_output(s_outbuf);
#endif
        interp2_run(&A.p[1].intp, tx[1], o16l, FRAME_N);
        to_codec(o16l, zero16, s_outbuf2);
        size_t w;
        i2s_channel_write(s_tx, s_outbuf, sizeof(s_outbuf), &w, pdMS_TO_TICKS(40));
        i2s_channel_write(s_tx2, s_outbuf2, sizeof(s_outbuf2), &w, pdMS_TO_TICKS(20));
        // PTT heartbeat: one edge per 20 ms frame while the safety task has
        // either port's PTT request up. The hardware gates need an edge at
        // least every ~300 ms, so if this loop stalls for any reason both
        // radios unkey by themselves. The safety task runs the only TX
        // time-outs, so the heartbeat also stops if that task hasn't ticked
        // for 100 ms: a hung safety task can't leave a radio keyed with no
        // time-out watching it.
        uint32_t now = now_ms();
        if (g_state.ptt_out && (int32_t)(now - g_state.safety_last_ms) < 100)
            board_toggle_hb();
        g_state.audio_frames++;
        g_state.audio_last_ms = now;
    }
}

bool audio_pair2_ok(void)
{
    return s_pair2_ok;
}

void audio_start(void)
{
    i2s_setup();
    xTaskCreatePinnedToCore(audio_task, "audio_rt", 8192, NULL, 22, NULL, 1);
    ESP_LOGI(TAG, "audio running: %d Hz codecs, %d Hz DSP", DSP_FS_CODEC, DSP_FS);
}
