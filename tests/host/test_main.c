// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "dsp.h"
#include "dtmf.h"
#include "ctcss.h"
#include "cw.h"
#include "totp.h"
#include "ulaw.h"
#include "jitter.h"
#include "iax2_proto.h"
#include "dtmf_cmd.h"
#include "cmd_table.h"
#include "ota_ver.h"
#include "voice_phrase.h"
#include "cat_proto.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static float frand(void) { return (float)rand() / RAND_MAX * 2 - 1; }

static void gen(float *x, int n, float f1, float f2, float a, int *ph)
{
    for (int i = 0; i < n; i++, (*ph)++) {
        float t = (float)*ph / DSP_FS;
        x[i] = a * sinf(2 * M_PI * f1 * t) + (f2 > 0 ? a * sinf(2 * M_PI * f2 * t) : 0);
    }
}

static void test_ulaw(void)
{
    int worst = 0;
    for (int v = -32000; v <= 32000; v += 7) {
        int d = ulaw_decode(ulaw_encode(v));
        int err = abs(d - v);
        int tol = abs(v) / 16 + 8;
        if (err > tol) worst++;
    }
    CHECK(worst == 0);
    CHECK(ulaw_encode(0) == 0xFF);
}

static void test_dtmf(void)
{
    const char *digits = "123A456B789C*0#D";
    static const float rf[4] = { 697, 770, 852, 941 }, cf[4] = { 1209, 1336, 1477, 1633 };
    char got[32] = { 0 };
    int ng = 0, ph = 0;
    dtmf_det_t d; dtmf_init(&d);
    float x[FRAME_N];
    for (int k = 0; k < 16; k++) {
        for (int f = 0; f < 4; f++) {          // 80 ms on
            gen(x, FRAME_N, rf[k / 4], cf[k % 4], 0.2f, &ph);
            for (int i = 0; i < FRAME_N; i++) x[i] += 0.01f * frand();
            char c = dtmf_process(&d, x, FRAME_N, NULL);
            if (c) got[ng++] = c;
        }
        for (int f = 0; f < 3; f++) {          // 60 ms off
            for (int i = 0; i < FRAME_N; i++) x[i] = 0.01f * frand();
            char c = dtmf_process(&d, x, FRAME_N, NULL);
            if (c) got[ng++] = c;
        }
    }
    got[ng] = 0;
    printf("  dtmf decoded: %s\n", got);
    CHECK(strcmp(got, digits) == 0);

    // speech-like: harmonics of 150 Hz plus noise must not trigger
    int falses = 0;
    for (int f = 0; f < 500; f++) {
        for (int i = 0; i < FRAME_N; i++, ph++) {
            float t = (float)ph / DSP_FS, v = 0;
            for (int h = 1; h < 20; h++) v += 0.05f / h * sinf(2 * M_PI * 150 * h * t + h);
            x[i] = v + 0.05f * frand();
        }
        if (dtmf_process(&d, x, FRAME_N, NULL)) falses++;
    }
    CHECK(falses == 0);
}

static void test_ctcss(void)
{
    ctcss_det_t c; ctcss_init(&c, 100.0f);
    float x[FRAME_N];
    int ph = 0, on = 0;
    for (int f = 0; f < 50; f++) {             // 1 s tone at -26 dBFS plus voice
        gen(x, FRAME_N, 100.0f, 1000.0f, 0.05f, &ph);
        if (ctcss_process(&c, x, FRAME_N)) on++;
    }
    CHECK(on > 35);
    ctcss_det_t w; ctcss_init(&w, 110.9f);     // neighbouring tone must not match
    ph = 0; on = 0;
    for (int f = 0; f < 50; f++) {
        gen(x, FRAME_N, 100.0f, 0, 0.05f, &ph);
        if (ctcss_process(&w, x, FRAME_N)) on++;
    }
    CHECK(on == 0);    // Loud voice-band tones that would fold onto 100 Hz after the 4:1
    // decimation (1900 and 2100 Hz) must not trigger the decoder.
    ctcss_det_t v; ctcss_init(&v, 100.0f);
    ph = 0; on = 0;
    for (int f = 0; f < 50; f++) {
        gen(x, FRAME_N, 1900.0f, 2100.0f, 0.3f, &ph);
        if (ctcss_process(&v, x, FRAME_N)) on++;
    }
    CHECK(on == 0);
}

static void test_cw(void)
{
    cw_t c;
    cw_start(&c, "PARIS ", 20, 800, 0.3f);
    printf("  PARIS at 20 wpm: %d ms\n", cw_duration_ms(&c));
    CHECK(cw_duration_ms(&c) == 3000);
    float x[FRAME_N];
    int frames = 0;
    while (cw_active(&c) && frames < 1000) { memset(x, 0, sizeof(x)); cw_mix(&c, x, FRAME_N); frames++; }
    CHECK(frames >= 150 && frames <= 152);
}

static void test_resamp(void)
{
    resamp_init_tables();
    resamp_t d = { 0 }, u = { 0 };
    float in[320], mid[160], out[320];
    float in_e = 0, out_e = 0;
    for (int f = 0; f < 20; f++) {
        for (int i = 0; i < 320; i++) in[i] = 0.5f * sinf(2 * M_PI * 1000 * (f * 320 + i) / 16000.0f);
        decim2_run(&d, in, mid, 160);
        interp2_run(&u, mid, out, 160);
        if (f > 5) for (int i = 0; i < 320; i++) { in_e += in[i] * in[i]; out_e += out[i] * out[i]; }
    }
    float g = 10 * log10f(out_e / in_e);
    printf("  resampler 1 kHz round trip: %.2f dB\n", g);
    CHECK(fabsf(g) < 0.5f);
    // 6 kHz must be strongly rejected by the decimator
    resamp_t d2 = { 0 };
    float e6 = 0;
    for (int f = 0; f < 20; f++) {
        for (int i = 0; i < 320; i++) in[i] = 0.5f * sinf(2 * M_PI * 6000 * (f * 320 + i) / 16000.0f);
        decim2_run(&d2, in, mid, 160);
        if (f > 5) for (int i = 0; i < 160; i++) e6 += mid[i] * mid[i];
    }
    CHECK(10 * log10f(e6 / (in_e / 2) + 1e-12f) < -40);
}

static void test_hpf(void)
{
    hpf6_t h; hpf6_init(&h, DSP_FS, 300);
    float x[FRAME_N]; int ph = 0; float e = 0;
    for (int f = 0; f < 40; f++) { gen(x, FRAME_N, 100, 0, 0.5f, &ph); hpf6_run(&h, x, FRAME_N); if (f > 10) e += block_dbfs(x, FRAME_N); }
    printf("  300 Hz HPF at 100 Hz: %.1f dBFS (input -9)\n", e / 29);
    CHECK(e / 29 < -60);
}

static void test_emph(void)
{
    emph_t a, b; deemph_init(&a, DSP_FS); preemph_init(&b, DSP_FS);
    float x[FRAME_N], y[FRAME_N]; int ph = 0;
    for (int f = 0; f < 10; f++) {
        gen(x, FRAME_N, 2000, 0, 0.3f, &ph);
        memcpy(y, x, sizeof(x));
        preemph_run(&b, y, FRAME_N);
        deemph_run(&a, y, FRAME_N);
    }
    float err = 0;
    for (int i = 0; i < FRAME_N; i++) err += fabsf(x[i] - y[i]);
    CHECK(err / FRAME_N < 1e-3f);
}

static void test_jitter(void)
{
    jbuf_t j; jb_init(&j);
    uint8_t fr[160], out[160];
    int got = 0;
    // frames arrive with jitter: swap every pair, then a long gap
    uint32_t order[] = { 0, 20, 60, 40, 80, 120, 100, 140, 160, 200, 180, 220 };
    for (int k = 0; k < 12; k++) {
        memset(fr, (uint8_t)(order[k] / 20), 160);
        jb_put(&j, order[k] + 1000, fr);
        if (k >= 3 && jb_get(&j, out)) { CHECK(out[0] == got); got++; }
    }
    while (jb_get(&j, out)) { if (got < 12) CHECK(out[0] == got); got++; }
    CHECK(got >= 12 && got <= 15);    // 12 real + up to 3 concealed
    CHECK(!j.playing);
}

static void test_iax(void)
{
    uint8_t buf[256], ies[128];
    iax_ies_t w; iax_ies_init(&w, ies, sizeof(ies));
    iax_ie_u16(&w, IAX_IE_VERSION, 2);
    iax_ie_str(&w, IAX_IE_CALLED_NUMBER, "55553");
    iax_ie_str(&w, IAX_IE_CALLING_NUMBER, "612345");
    iax_ie_u32(&w, IAX_IE_FORMAT, IAX_FMT_ULAW);
    iax_ie_raw(&w, IAX_IE_CALLTOKEN, NULL, 0);
    size_t n = iax_build_full(buf, 1234, 0, 0x01020304, 3, 7, IAX_FT_IAX, IAX_NEW, ies, w.len);
    iax_frame_t f;
    CHECK(iax_parse(buf, n, &f));
    CHECK(f.full && f.scall == 1234 && f.dcall == 0 && f.ts == 0x01020304);
    CHECK(f.oseq == 3 && f.iseq == 7 && f.type == IAX_FT_IAX && f.subclass == IAX_NEW);
    iax_ies_parsed_t p;
    CHECK(iax_parse_ies(f.payload, f.plen, &p));
    CHECK(strcmp(p.called_number, "55553") == 0 && strcmp(p.calling_number, "612345") == 0);
    CHECK(p.format == IAX_FMT_ULAW && p.version == 2 && p.has_calltoken && p.calltoken_len == 0);
    // power-of-two subclass encodes with the C bit
    n = iax_build_full(buf, 1, 2, 0, 0, 0, IAX_FT_VOICE, IAX_FMT_SLINEAR16, NULL, 0);
    CHECK(buf[11] == (0x80 | 15));
    CHECK(iax_parse(buf, n, &f) && f.subclass == IAX_FMT_SLINEAR16);
    uint8_t v[160]; memset(v, 0x55, 160);
    n = iax_build_mini(buf, 99, 0xBEEF, v, 160);
    CHECK(iax_parse(buf, n, &f) && !f.full && f.scall == 99 && f.ts == 0xBEEF && f.plen == 160);
}

static int cmd_calls;
static char cmd_last[64];
static void on_cmd(const char *cmd, void *ctx) { (void)ctx; cmd_calls++; strncpy(cmd_last, cmd, 63); }
static const cfg_cmd_t *star_table;
static bool star_hook(const char *partial) { return cmd_star_continues(star_table, partial); }

static void test_cmd(void)
{
    dtmf_cmd_t c; dtmf_cmd_init(&c, on_cmd, NULL);
    const char *seq = "*355553";
    for (const char *p = seq; *p; p++) dtmf_cmd_digit(&c, *p, 1000);
    dtmf_cmd_tick(&c, 1500);
    CHECK(cmd_calls == 0);
    dtmf_cmd_tick(&c, 3100);          // 2 s idle timeout ends the command
    CHECK(cmd_calls == 1 && strcmp(cmd_last, "*355553") == 0);
    for (const char *p = "*71#"; *p; p++) dtmf_cmd_digit(&c, *p, 5000);
    CHECK(cmd_calls == 2 && strcmp(cmd_last, "*71") == 0);
    dtmf_cmd_digit(&c, '5', 6000);    // digits not starting with * are ignored
    dtmf_cmd_tick(&c, 9000);
    CHECK(cmd_calls == 2);
}

static void test_link_dtmf(void)
{
    char dest[12], src[12], d = 0;
    CHECK(dtmf_link_parse("D 2000 1999 17 *", dest, sizeof(dest), src, sizeof(src), &d));
    CHECK(strcmp(dest, "2000") == 0 && strcmp(src, "1999") == 0 && d == '*');
    CHECK(dtmf_link_parse("D 0 1999 1 5", dest, sizeof(dest), src, sizeof(src), &d) && d == '5' && strcmp(dest, "0") == 0);
    CHECK(!dtmf_link_parse("D 2000 1999 x 5", dest, sizeof(dest), src, sizeof(src), &d));   // seq not a number
    CHECK(!dtmf_link_parse("D 2000 1999 3 E", dest, sizeof(dest), src, sizeof(src), &d));   // not a DTMF digit
    CHECK(!dtmf_link_parse("D 2000 1999 3", dest, sizeof(dest), src, sizeof(src), &d));
    CHECK(!dtmf_link_parse("D 123456789012345 1999 3 1", dest, sizeof(dest), src, sizeof(src), &d)); // too long
    CHECK(!dtmf_link_parse("L 2000", dest, sizeof(dest), src, sizeof(src), &d));
    CHECK(dtmf_link_digit_ok('#') && dtmf_link_digit_ok('D') && !dtmf_link_digit_ok('E'));
}

static void test_cmd_table(void)
{
    cfg_cmd_t t[CFG_MAX_CMDS];
    cmd_table_defaults(t);
    char err[96];
    CHECK(cmd_table_valid(t, err, sizeof(err)));
    const char *arg;
    // AllStarLink rpt.conf layout
    CHECK(cmd_match(t, "*32000", &arg) == ACT_CONNECT && strcmp(arg, "2000") == 0);
    CHECK(cmd_match(t, "*12000", &arg) == ACT_DISCONNECT && strcmp(arg, "2000") == 0);
    CHECK(cmd_match(t, "*22000", &arg) == ACT_MONITOR);
    CHECK(cmd_match(t, "*3", &arg) == ACT_NONE);              // node action needs a node
    CHECK(cmd_match(t, "*70", &arg) == ACT_STATUS);
    CHECK(cmd_match(t, "*711", &arg) == ACT_ID && cmd_match(t, "*721", &arg) == ACT_ID);
    CHECK(cmd_match(t, "*722", &arg) == ACT_TIME && cmd_match(t, "*723", &arg) == ACT_VERSION);
    CHECK(cmd_match(t, "*806", &arg) == ACT_DISCONNECT_ALL && cmd_match(t, "*816", &arg) == ACT_RECONNECT);
    CHECK(cmd_match(t, "*8132000", &arg) == ACT_CONNECT_PERM && strcmp(arg, "2000") == 0);
    CHECK(cmd_match(t, "*8112000", &arg) == ACT_DISCONNECT_PERM);
    CHECK(cmd_match(t, "*8082000", &arg) == ACT_LOCAL_MONITOR);
    CHECK(cmd_match(t, "*42000", &arg) == ACT_NONE);           // *4 is ASL's command mode: left free
    CHECK(cmd_match(t, "*715", &arg) == ACT_NONE);             // no-arg action needs exact match
    CHECK(cmd_match(t, "*903", &arg) == ACT_SYS_DISABLE && t[cmd_find(t, "*903", NULL)].login);
    CHECK(!t[cmd_find(t, "*32000", NULL)].login);
    CHECK(cmd_match(t, "*A11234123456", &arg) == ACT_LOGIN && strcmp(arg, "1234123456") == 0);
    CHECK(cmd_match(t, "*A3", &arg) == ACT_LOGOUT);
    CHECK(cmd_match(t, "*02", &arg) == ACT_PANEL_ON);
    CHECK(cmd_match(t, "*55", &arg) == ACT_NONE);
    CHECK(!cmd_table_is_old_default(t));
    // the table older firmware shipped moves to the new layout; an edited one doesn't
    memset(t, 0, sizeof(t));
    const char *oc[] = { "*1", "*2", "*3", "*4", "*70", "*71", "*80", "*81", "*90", "*91" };
    const int oa[] = { ACT_DISCONNECT, ACT_MONITOR, ACT_CONNECT, ACT_CONNECT_PERM, ACT_STATUS, ACT_DISCONNECT_ALL,
                       ACT_ID, ACT_SAY_IP, ACT_PANEL_OFF, ACT_PANEL_ON };
    for (int i = 0; i < 10; i++) { strcpy(t[i].code, oc[i]); t[i].action = oa[i]; }
    CHECK(cmd_table_is_old_default(t));
    strcpy(t[9].code, "*92");
    CHECK(!cmd_table_is_old_default(t));
    // remap: connect moves to *6, and *61 is a separate exact command
    memset(t, 0, sizeof(t));
    strcpy(t[0].code, "*6");  t[0].action = ACT_CONNECT;
    strcpy(t[1].code, "*61"); t[1].action = ACT_DISCONNECT_ALL;
    CHECK(cmd_table_valid(t, err, sizeof(err)));
    CHECK(cmd_match(t, "*61", &arg) == ACT_DISCONNECT_ALL);
    CHECK(cmd_match(t, "*612345", &arg) == ACT_CONNECT && strcmp(arg, "12345") == 0);
    strcpy(t[2].code, "*6"); t[2].action = ACT_ID;
    CHECK(!cmd_table_valid(t, err, sizeof(err)));              // duplicate code
    t[2].code[0] = 0;
    strcpy(t[3].code, "*1#"); t[3].action = ACT_ID;
    CHECK(!cmd_table_valid(t, err, sizeof(err)));              // '#' ends commands, not allowed in codes
    CHECK(cmd_action_by_name("connect_perm") == ACT_CONNECT_PERM && cmd_action_by_name("bogus") == ACT_NONE);
    for (int i = 1; i < ACT_COUNT; i++) CHECK(CMD_ACTIONS[i].name && cmd_action_by_name(CMD_ACTIONS[i].name) == i);
}

static void test_totp(void)
{
    uint8_t h[20];
    totp_sha1((const uint8_t *)"abc", 3, h);
    CHECK(h[0] == 0xa9 && h[1] == 0x99 && h[19] == 0x9d);      // FIPS 180 "abc"
    const char *m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    totp_sha1((const uint8_t *)m, strlen(m), h);
    CHECK(h[0] == 0x84 && h[1] == 0x98 && h[19] == 0xf1);      // two-block message
    // RFC 6238 appendix B (SHA1 key "12345678901234567890"), last 6 digits
    uint8_t key[32];
    int n = totp_base32_decode("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", key, sizeof(key));
    CHECK(n == 20 && memcmp(key, "12345678901234567890", 20) == 0);
    CHECK(totp_base32_decode("gezd gnbv====", key, sizeof(key)) == 5);   // case, spaces, padding
    CHECK(totp_base32_decode("GEZ1", key, sizeof(key)) < 0);
    CHECK(totp_code(key, 20, 59 / 30) == 287082);
    n = totp_base32_decode("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", key, sizeof(key));
    CHECK(totp_code(key, 20, 1111111109 / 30) == 81804);
    CHECK(totp_code(key, 20, 1234567890 / 30) == 5924);
    CHECK(totp_code(key, 20, 2000000000ULL / 30) == 279037);
}

static void test_ver(void)
{
    CHECK(ver_cmp("0.2.0", "0.1.0") > 0);
    CHECK(ver_cmp("v0.2.0", "0.2.0") == 0);
    CHECK(ver_cmp("0.10.0", "0.9.9") > 0);
    CHECK(ver_cmp("1.0", "1.0.0") == 0);
    CHECK(ver_cmp("0.2.0-rc1", "0.2.0") < 0);
    CHECK(ver_cmp("0.2.0", "0.2.0-rc2") > 0);
    CHECK(ver_cmp("0.2.0-rc1", "0.2.0-rc2") < 0);
    CHECK(ver_cmp("0.1.0-5-gabc-dirty", "0.1.0") < 0);
    CHECK(ver_cmp("0.1.1", "0.1.0-5-gabc") > 0);
}

static void cat_word(void *ctx, const char *w) { char *b = ctx; if (*b) strcat(b, " "); strcat(b, w); }
static bool name_2345(const char *n) { return strcmp(n, "2345") == 0; }
static void test_voice_phrase(void)
{
    char b[600];
#define VP(ph, want) do { b[0] = 0; vp_expand(ph, name_2345, cat_word, b); \
        if (strcmp(b, want)) { printf("  got \"%s\"\n", b); } CHECK(strcmp(b, want) == 0); } while (0)
    VP("N1999 rpt/connected-to N2345", "rpt/node digits/1 digits/9 digits/9 digits/9 rpt/connected-to nodenames/2345");
    VP("#0", "digits/0");
    VP("#15", "digits/15");
    VP("#40", "digits/40");
    VP("#123", "digits/1 digits/hundred digits/20 digits/3");
    VP("#2005", "digits/2 digits/thousand digits/5");
    VP("T0000", "rpt/goodmorning rpt/thetimeis digits/12 digits/a-m");
    VP("T1205", "rpt/goodafternoon rpt/thetimeis digits/12 digits/oh digits/5 digits/p-m");
    VP("T2114", "rpt/goodevening rpt/thetimeis digits/9 digits/14 digits/p-m");
    VP("C10.0.0.1", "digits/1 digits/0 letters/dot digits/0 letters/dot digits/0 letters/dot digits/1");
    VP("CTOTENA", "letters/t letters/o letters/t letters/e letters/n letters/a");
    VP("PKG7 rpt/remote_already", "phonetic/k_p phonetic/g_p digits/7 rpt/remote_already");
    VP("  ~1000,100 ~0,100  ", "~1000,100 ~0,100");
#undef VP
}

static int enc(const cat_ctx_t *c, int op, uint32_t v, int part, uint8_t *o) { return cat_encode(c, op, v, part, o, 96); }
#define BYTES(o, n, ...) (n == (int)sizeof((uint8_t[]){__VA_ARGS__}) && memcmp(o, (uint8_t[]){__VA_ARGS__}, n) == 0)
#define STR(o, n, s) (n == (int)strlen(s) && memcmp(o, s, n) == 0)

static void test_cat(void)
{
    uint8_t o[96];
    int n;
    cat_ctx_t c;
    cat_reading_t r;
    CHECK(cat_ctcss_index(670) == 0 && cat_ctcss_index(885) == 8 && cat_ctcss_index(2541) == 49 && cat_ctcss_index(886) < 0);
    for (int i = 1; i < 50; i++) CHECK(CAT_CTCSS[i] > CAT_CTCSS[i - 1]);

    // Kenwood TS
    cat_ctx_init(&c, 1, 0);
    n = enc(&c, CATOP_FREQ, 14074000, 0, o); CHECK(STR(o, n, "FA00014074000;"));
    CHECK(enc(&c, CATOP_FREQ, 14074000, 1, o) == 0);
    n = enc(&c, CATOP_MODE, CAT_USB, 0, o); CHECK(STR(o, n, "MD2;"));
    n = enc(&c, CATOP_POWER, CAT_PWR_LOW, 0, o); CHECK(STR(o, n, "PC010;"));
    CHECK(enc(&c, CATOP_SHIFT, CAT_SHIFT_PLUS, 0, o) == -1 && enc(&c, CATOP_MODE, CAT_DIG, 0, o) == -1);
    n = cat_poll_query(&c, 0, o, sizeof(o)); CHECK(STR(o, n, "FA;"));
    CHECK(cat_poll_query(&c, 2, o, sizeof(o)) == 0);
    memset(&r, 0, sizeof(r));
    CHECK(cat_parse(&c, (const uint8_t *)"FA00007200000;", 14, &r) && r.freq_hz == 7200000);
    CHECK(cat_parse(&c, (const uint8_t *)"MD1;", 4, &r) && r.mode == CAT_LSB);
    CHECK(!cat_reply_done(&c, (const uint8_t *)"FA0001", 6) && cat_reply_done(&c, (const uint8_t *)"MD1;", 4));

    // Yaesu ASCII (FT-991A)
    cat_ctx_init(&c, 3, 0);
    n = enc(&c, CATOP_FREQ, 146520000, 0, o); CHECK(STR(o, n, "FA146520000;"));
    n = enc(&c, CATOP_MODE, CAT_FM, 0, o); CHECK(STR(o, n, "MD04;"));
    n = enc(&c, CATOP_MODE, CAT_DIG, 0, o); CHECK(STR(o, n, "MD0C;"));
    n = enc(&c, CATOP_SHIFT, CAT_SHIFT_MINUS, 0, o); CHECK(STR(o, n, "OS02;"));
    n = enc(&c, CATOP_TONE_MODE, CAT_TONE_ENC, 0, o); CHECK(STR(o, n, "CT02;"));
    n = enc(&c, CATOP_TONE_HZ, 885, 0, o); CHECK(STR(o, n, "CN0008;"));
    CHECK(enc(&c, CATOP_TONE_HZ, 886, 0, o) == -1);
    n = enc(&c, CATOP_MEM, 5, 0, o); CHECK(STR(o, n, "MC005;"));
    n = enc(&c, CATOP_POWER, CAT_PWR_HIGH, 0, o); CHECK(STR(o, n, "PC100;"));
    memset(&r, 0, sizeof(r));
    CHECK(cat_parse(&c, (const uint8_t *)"FA445000000;MD0B;", 17, &r) && r.freq_hz == 445000000 && r.mode == CAT_FM);

    // Yaesu 5-byte (FT-857)
    cat_ctx_init(&c, 4, 0);
    n = enc(&c, CATOP_FREQ, 439700000, 0, o); CHECK(BYTES(o, n, 0x43, 0x97, 0x00, 0x00, 0x01));
    n = enc(&c, CATOP_MODE, CAT_FM, 0, o); CHECK(BYTES(o, n, 0x08, 0, 0, 0, 0x07));
    n = enc(&c, CATOP_SHIFT, CAT_SHIFT_PLUS, 0, o); CHECK(BYTES(o, n, 0x49, 0, 0, 0, 0x09));
    n = enc(&c, CATOP_TONE_MODE, CAT_TONE_OFF, 0, o); CHECK(BYTES(o, n, 0x8A, 0, 0, 0, 0x0A));
    n = enc(&c, CATOP_TONE_HZ, 885, 0, o); CHECK(BYTES(o, n, 0x08, 0x85, 0x08, 0x85, 0x0B));
    CHECK(enc(&c, CATOP_POWER, CAT_PWR_LOW, 0, o) == -1);
    n = cat_poll_query(&c, 0, o, sizeof(o)); CHECK(BYTES(o, n, 0, 0, 0, 0, 0x03));
    memset(&r, 0, sizeof(r));
    CHECK(cat_parse(&c, (const uint8_t[]){ 0x01, 0x42, 0x34, 0x56, 0x01 }, 5, &r) && r.freq_hz == 14234560 && r.mode == CAT_USB);
    CHECK(!cat_parse(&c, (const uint8_t[]){ 0x01, 0x4A, 0x34, 0x56, 0x01 }, 5, &r));   // not BCD

    // Icom CI-V (IC-7300 at 94h)
    cat_ctx_init(&c, 5, 0);
    CHECK(c.civ == 0x94);
    n = enc(&c, CATOP_FREQ, 14074000, 0, o);
    CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x05, 0x00, 0x40, 0x07, 0x14, 0x00, 0xFD));
    n = enc(&c, CATOP_MODE, CAT_FM, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x06, 0x05, 0xFD));
    n = enc(&c, CATOP_TONE_HZ, 885, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x1B, 0x00, 0x00, 0x08, 0x85, 0xFD));
    n = enc(&c, CATOP_TONE_HZ, 885, 1, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x1B, 0x01, 0x00, 0x08, 0x85, 0xFD));
    CHECK(enc(&c, CATOP_TONE_HZ, 885, 2, o) == 0);
    n = enc(&c, CATOP_TONE_MODE, CAT_TONE_TSQL, 1, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x16, 0x43, 0x01, 0xFD));
    n = enc(&c, CATOP_POWER, CAT_PWR_MED, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x14, 0x0A, 0x01, 0x28, 0xFD));
    n = enc(&c, CATOP_MEM, 12, 1, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x08, 0x00, 0x12, 0xFD));
    // echo of our own query, then the radio's answer
    const uint8_t rep[] = { 0xFE, 0xFE, 0x94, 0xE0, 0x03, 0xFD,
                            0xFE, 0xFE, 0xE0, 0x94, 0x03, 0x00, 0x20, 0x52, 0x46, 0x01, 0xFD };
    CHECK(!cat_reply_done(&c, rep, 6) && !cat_reply_done(&c, rep, 16) && cat_reply_done(&c, rep, sizeof(rep)));
    memset(&r, 0, sizeof(r));
    CHECK(cat_parse(&c, rep, sizeof(rep), &r) && r.freq_hz == 146522000);
    const uint8_t mrep[] = { 0xFE, 0xFE, 0xE0, 0x94, 0x04, 0x05, 0x01, 0xFD };
    CHECK(cat_parse(&c, mrep, sizeof(mrep), &r) && r.mode == CAT_FM);
    const uint8_t ack[] = { 0xFE, 0xFE, 0x94, 0xE0, 0x06, 0x05, 0xFD, 0xFE, 0xFE, 0xE0, 0x94, 0xFB, 0xFD };
    const uint8_t nak[] = { 0xFE, 0xFE, 0xE0, 0x94, 0xFA, 0xFD };
    CHECK(cat_set_ok(&c, ack, sizeof(ack)) && !cat_set_ok(&c, nak, sizeof(nak)));
    cat_ctx_init(&c, 10, 0);                     // "other": no address, nothing sent
    CHECK(enc(&c, CATOP_FREQ, 14074000, 0, o) == -1 && cat_poll_query(&c, 0, o, sizeof(o)) == 0);
    cat_ctx_init(&c, 10, 0x76);
    n = enc(&c, CATOP_MODE, CAT_USB, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x76, 0xE0, 0x06, 0x01, 0xFD));

    // Kenwood TM-D710: read the FO line, then send it back changed
    cat_ctx_init(&c, 2, 0);
    CHECK(enc(&c, CATOP_FREQ, 146520000, 0, o) == -1);     // nothing read yet
    const char *fo = "FO 0,0146520000,0,0,0,0,0,0,08,08,000,00600000,0\r";
    memset(&r, 0, sizeof(r));
    CHECK(cat_reply_done(&c, (const uint8_t *)fo, strlen(fo)));
    CHECK(cat_parse(&c, (const uint8_t *)fo, strlen(fo), &r) && r.freq_hz == 146520000 && r.mode == CAT_FM);
    n = enc(&c, CATOP_FREQ, 147000000, 0, o); CHECK(STR(o, n, "FO 0,0147000000,0,0,0,0,0,0,08,08,000,00600000,0\r"));
    n = enc(&c, CATOP_SHIFT, CAT_SHIFT_PLUS, 0, o); CHECK(STR(o, n, "FO 0,0146520000,0,1,0,0,0,0,08,08,000,00600000,0\r"));
    n = enc(&c, CATOP_TONE_MODE, CAT_TONE_TSQL, 0, o); CHECK(STR(o, n, "FO 0,0146520000,0,0,0,0,1,0,08,08,000,00600000,0\r"));
    n = enc(&c, CATOP_TONE_HZ, 1000, 0, o); CHECK(STR(o, n, "FO 0,0146520000,0,0,0,0,0,0,12,12,000,00600000,0\r"));
    n = enc(&c, CATOP_TONE_HZ, 2035, 0, o); CHECK(STR(o, n, "FO 0,0146520000,0,0,0,0,0,0,32,32,000,00600000,0\r"));
    CHECK(enc(&c, CATOP_TONE_HZ, 1598, 0, o) == -1);       // not in Kenwood's list
    n = enc(&c, CATOP_POWER, CAT_PWR_LOW, 0, o); CHECK(STR(o, n, "PC 0,2\r"));
    CHECK(enc(&c, CATOP_MODE, CAT_USB, 0, o) == -1);
    CHECK(!cat_parse(&c, (const uint8_t *)"N\r", 2, &r));

    // app_rpt remote base DTMF arguments
    uint32_t hz, t;
    int sh;
    CHECK(cat_parse_dtmf_freq("146*52*3", &hz, &sh) && hz == 146520000 && sh == CAT_SHIFT_PLUS);
    CHECK(cat_parse_dtmf_freq("446*0", &hz, &sh) && hz == 446000000 && sh == -1);
    CHECK(cat_parse_dtmf_freq("14*2075*2", &hz, &sh) && hz == 14207500 && sh == CAT_SHIFT_SIMPLEX);
    CHECK(!cat_parse_dtmf_freq("146", &hz, &sh) && !cat_parse_dtmf_freq("146*52*4", &hz, &sh) && !cat_parse_dtmf_freq("146*", &hz, &sh));
    CHECK(cat_parse_dtmf_tone("100*0", &t) && t == 1000);
    CHECK(cat_parse_dtmf_tone("88*5", &t) && t == 885);
    CHECK(cat_parse_dtmf_tone("885", &t) && t == 885);
    CHECK(cat_parse_dtmf_tone("100", &t) && t == 1000);
    CHECK(cat_parse_dtmf_tone("0670", &t) && t == 670);
    CHECK(!cat_parse_dtmf_tone("88*6", &t) && !cat_parse_dtmf_tone("12", &t));
    CHECK(cat_dtmf_mode("1") == CAT_FM && cat_dtmf_mode("3") == CAT_LSB && cat_dtmf_mode("7") == CAT_MODE_NONE);
    CHECK(cat_mode_by_name("USB") == CAT_USB && cat_mode_by_name("XX") == CAT_MODE_NONE);

    // the Settings list (config.h cat_model) names the models in this order
    FILE *f = fopen("../../main/config.h", "r");
    CHECK(f != NULL);
    char line[1024];
    bool found = false;
    while (f && fgets(line, sizeof(line), f)) {
        if (!strstr(line, "X(cat_model,")) continue;
        char *e = strrchr(line, '"');
        if (e) *e = 0;
        char *o = e ? strrchr(line, '"') : NULL;
        char want[1024] = "";
        for (int i = 0; i < CAT_MODEL_COUNT; i++) { if (i) strcat(want, "|"); strcat(want, CAT_MODELS[i].label); }
        found = o && strcmp(o + 1, want) == 0;
    }
    if (f) fclose(f);
    CHECK(found);
}

static void test_cat_dtmf(void)
{
    static cfg_cmd_t t[CFG_MAX_CMDS];
    cmd_table_defaults(t);
    const char *arg;
    CHECK(cmd_match(t, "*61146*52*3", &arg) == ACT_CAT_FREQ && strcmp(arg, "146*52*3") == 0);
    CHECK(cmd_match(t, "*61146*52*3*", &arg) == ACT_NONE);       // only two '*'
    CHECK(cmd_match(t, "*62100*0", &arg) == ACT_CAT_TX_TONE);
    CHECK(cmd_match(t, "*62100*0*1", &arg) == ACT_NONE);
    CHECK(cmd_match(t, "*6012", &arg) == ACT_CAT_MEM && strcmp(arg, "12") == 0);
    CHECK(cmd_match(t, "*601*2", &arg) == ACT_NONE);
    CHECK(cmd_match(t, "*661", &arg) == ACT_CAT_MODE && cmd_match(t, "*65", &arg) == ACT_CAT_STATUS);
    CHECK(cmd_match(t, "*646", &arg) == ACT_CAT_PWR_HIGH && cmd_match(t, "*640", &arg) == ACT_CAT_RX_PL_OFF);
    CHECK(cmd_star_continues(t, "*61146") && cmd_star_continues(t, "*61146*52"));
    CHECK(!cmd_star_continues(t, "*61146*52*3") && !cmd_star_continues(t, "*61") && !cmd_star_continues(t, "*32000"));
    CHECK(cmd_star_continues(t, "*62100") && !cmd_star_continues(t, "*62100*0"));
    CHECK(strcmp(cmd_action_arg(ACT_CAT_FREQ), "MMM*kkk*o") == 0 && strcmp(cmd_action_arg(ACT_CONNECT), "<node>") == 0);

    // the table before radio control, never edited, moves to the new default
    static cfg_cmd_t prev[CFG_MAX_CMDS];
    memset(prev, 0, sizeof(prev));
    for (int i = 0, k = 0; i < CFG_MAX_CMDS; i++)
        if (t[i].code[0] && t[i].action < ACT_CAT_MEM) prev[k++] = t[i];
    CHECK(cmd_table_is_old_default(prev));
    prev[0].login = !prev[0].login;
    CHECK(!cmd_table_is_old_default(prev));

    // the collector keeps '*' inside a frequency, through the hook
    dtmf_cmd_set_star_hook(NULL);
    cmd_calls = 0;
    dtmf_cmd_t c; dtmf_cmd_init(&c, on_cmd, NULL);
    for (const char *p = "*61146*52*3#"; *p; p++) dtmf_cmd_digit(&c, *p, 1000);
    CHECK(cmd_calls == 3 && strcmp(cmd_last, "*3") == 0);        // without the hook: split up
    star_table = t;
    dtmf_cmd_set_star_hook(star_hook);
    cmd_calls = 0;
    for (const char *p = "*61146*52*3#"; *p; p++) dtmf_cmd_digit(&c, *p, 2000);
    CHECK(cmd_calls == 1 && strcmp(cmd_last, "*61146*52*3") == 0);
    for (const char *p = "*70*32000#"; *p; p++) dtmf_cmd_digit(&c, *p, 3000);
    CHECK(cmd_calls == 3 && strcmp(cmd_last, "*32000") == 0);    // other commands still split on '*'
    dtmf_cmd_set_star_hook(NULL);
}

int main(void)
{
    srand(1);
    test_ulaw(); test_link_dtmf(); test_dtmf(); test_ctcss(); test_cw(); test_resamp();
    test_hpf(); test_emph(); test_jitter(); test_iax(); test_cmd(); test_cmd_table(); test_totp(); test_ver();
    test_voice_phrase(); test_cat(); test_cat_dtmf();
    printf(fails ? "%d FAILED\n" : "all host tests passed\n", fails);
    return fails ? 1 : 0;
}
