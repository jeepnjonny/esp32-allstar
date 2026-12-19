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
#include "radio_profiles.h"
#include "sched_core.h"
#include "dash_core.h"
#include "http_date.h"
#include <time.h>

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
    radio_profiles_init();
    CHECK(cat_ctcss_index(670) == 0 && cat_ctcss_index(885) == 8 && cat_ctcss_index(2541) == 49 && cat_ctcss_index(886) < 0);
    for (int i = 1; i < 50; i++) CHECK(CAT_CTCSS[i] > CAT_CTCSS[i - 1]);

    // Kenwood TS
    cat_ctx_init(&c, radio_profiles_find_id("ts480"), 0);
    n = enc(&c, CATOP_FREQ, 14074000, 0, o); CHECK(STR(o, n, "FA00014074000;"));
    CHECK(enc(&c, CATOP_FREQ, 14074000, 1, o) == 0);
    n = enc(&c, CATOP_MODE, CAT_USB, 0, o); CHECK(STR(o, n, "MD2;"));
    n = enc(&c, CATOP_POWER, CAT_PWR_LOW, 0, o); CHECK(STR(o, n, "PC010;"));
    {   // a 2 W radio: the 5 W floor must not go above the profile maximum
        const char *qrp = "profile qrp2w\nname = QRP\nproto = kenwood\ncaps = ssb, power\nmax_w = 2\nband = 14-14.35\n";
        CHECK(radio_profiles_apply_file(qrp, (int)strlen(qrp), NULL, 0, NULL));
        cat_ctx_t q;
        cat_ctx_init(&q, radio_profiles_find_id("qrp2w"), 0);
        n = enc(&q, CATOP_POWER, CAT_PWR_HIGH, 0, o); CHECK(STR(o, n, "PC002;"));
        n = enc(&q, CATOP_POWER, CAT_PWR_LOW, 0, o); CHECK(STR(o, n, "PC002;"));
        radio_profiles_clear();
        cat_ctx_init(&c, radio_profiles_find_id("ts480"), 0);
    }
    {   // a file block with a built-in ID replaces it; the built-in stays reachable
        const char *rep = "profile ts480\nname = TS-480 (EU)\nproto = kenwood\ncaps = ssb\nband = 14-14.35\n";
        CHECK(radio_profiles_apply_file(rep, (int)strlen(rep), NULL, 0, NULL));
        const radio_profile_t *act = radio_profiles_find_id("ts480");
        const radio_profile_t *base = radio_profiles_builtin("ts480");
        CHECK(act && !act->builtin && act->nbands == 1);
        CHECK(base && base->builtin && base->max_w == 100 && base->nbands > 1);
        CHECK(radio_profiles_builtin("qrp2w") == NULL && radio_profiles_builtin(NULL) == NULL);
        radio_profiles_clear();
    }
    CHECK(enc(&c, CATOP_SHIFT, CAT_SHIFT_PLUS, 0, o) == -1 && enc(&c, CATOP_MODE, CAT_DIG, 0, o) == -1);
    n = cat_poll_query(&c, 0, o, sizeof(o)); CHECK(STR(o, n, "FA;"));
    CHECK(cat_poll_query(&c, 2, o, sizeof(o)) == 0);
    memset(&r, 0, sizeof(r));
    CHECK(cat_parse(&c, (const uint8_t *)"FA00007200000;", 14, &r) && r.freq_hz == 7200000);
    CHECK(cat_parse(&c, (const uint8_t *)"MD1;", 4, &r) && r.mode == CAT_LSB);
    CHECK(!cat_reply_done(&c, (const uint8_t *)"FA0001", 6) && cat_reply_done(&c, (const uint8_t *)"MD1;", 4));

    // Yaesu ASCII (FT-991A)
    cat_ctx_init(&c, radio_profiles_find_id("ft991a"), 0);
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
    cat_ctx_init(&c, radio_profiles_find_id("ft857"), 0);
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
    cat_ctx_init(&c, radio_profiles_find_id("ic7300"), 0);
    CHECK(c.civ == 0x94);
    n = enc(&c, CATOP_FREQ, 14074000, 0, o);
    CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x05, 0x00, 0x40, 0x07, 0x14, 0x00, 0xFD));
    n = enc(&c, CATOP_MODE, CAT_FM, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x94, 0xE0, 0x06, 0x05, 0xFD));
    CHECK(enc(&c, CATOP_MODE, CAT_DIG, 0, o) == -1);  // the profile has no DIG cap
    cat_ctx_init(&c, radio_profiles_find_id("g90"), 0);    // Xiegu G90: the mode command needs the filter byte
    n = enc(&c, CATOP_MODE, CAT_LSB, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x88, 0xE0, 0x06, 0x00, 0x01, 0xFD));
    CHECK(enc(&c, CATOP_SHIFT, CAT_SHIFT_PLUS, 0, o) == -1);
    n = enc(&c, CATOP_POWER, CAT_PWR_HIGH, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x88, 0xE0, 0x14, 0x0A, 0x02, 0x55, 0xFD));
    CHECK(enc(&c, CATOP_MODE, CAT_DIG, 0, o) == -1 && enc(&c, CATOP_MODE, CAT_FM, 0, o) == -1);  // no FM on a G90
    n = enc(&c, CATOP_MODE, CAT_AM, 0, o); CHECK(n > 0);
    cat_ctx_init(&c, radio_profiles_find_id("ic7300"), 0);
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
    cat_ctx_init(&c, radio_profiles_find_id("ic_other"), 0);  // "other": no address, nothing sent
    CHECK(enc(&c, CATOP_FREQ, 14074000, 0, o) == -1 && cat_poll_query(&c, 0, o, sizeof(o)) == 0);
    // power read back (14 0A): asked for a profile with power control, 0 to 255 turned into watts
    cat_ctx_init(&c, radio_profiles_find_id("g90"), 0);
    n = cat_poll_query(&c, 2, o, sizeof(o)); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x88, 0xE0, 0x14, 0x0A, 0xFD));
    n = cat_poll_query(&c, 3, o, sizeof(o)); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x88, 0xE0, 0x1C, 0x01, 0xFD));  // tuner state
    CHECK(cat_poll_query(&c, 4, o, sizeof(o)) == 0);
    // tuner: on, off and tune; the reply (00 off, 01 on, 02 tuning) reads back as 1, 2, 3
    n = enc(&c, CATOP_TUNER, 1, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x88, 0xE0, 0x1C, 0x01, 0x01, 0xFD));
    n = enc(&c, CATOP_TUNER, 0, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x88, 0xE0, 0x1C, 0x01, 0x00, 0xFD));
    n = enc(&c, CATOP_TUNE, 0, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x88, 0xE0, 0x1C, 0x01, 0x02, 0xFD));
    CHECK(enc(&c, CATOP_TUNE, 0, 1, o) == 0);  // one frame, then done
    for (uint8_t st = 0; st <= 2; st++) {
        const uint8_t tr[] = { 0xFE, 0xFE, 0xE0, 0x88, 0x1C, 0x01, st, 0xFD };
        memset(&r, 0, sizeof(r));
        CHECK(cat_parse(&c, tr, sizeof(tr), &r) && r.tuner == st + 1);
    }
    cat_ctx_init(&c, radio_profiles_find_id("ic9700"), 0);  // no built-in tuner: no cap, nothing sent
    CHECK(enc(&c, CATOP_TUNER, 1, 0, o) == -1 && enc(&c, CATOP_TUNE, 0, 0, o) == -1);
    CHECK(cat_poll_query(&c, 3, o, sizeof(o)) == 0);
    cat_ctx_init(&c, radio_profiles_find_id("ft991a"), 0);
    CHECK(enc(&c, CATOP_TUNER, 1, 0, o) == -1);
    cat_ctx_init(&c, radio_profiles_find_id("g90"), 0);
    memset(&r, 0, sizeof(r));
    const uint8_t pw255[] = { 0xFE, 0xFE, 0xE0, 0x88, 0x14, 0x0A, 0x02, 0x55, 0xFD };
    CHECK(cat_parse(&c, pw255, sizeof(pw255), &r) && r.power_w == 20);
    // a real G90 (seen on the wire): 0 to 255 is 1 to 20 W, the radio drops the fraction, and it
    // answers a value under 100 with one byte (5 W is "14 0A 53", 13 W is "14 0A 01 61")
    for (int floor_it = 0; floor_it <= 1; floor_it++)
        for (uint32_t w = 1; w <= 20; w++) {
            n = enc(&c, CATOP_POWER_W, w, 0, o);
            uint32_t raw = ((o[6] >> 4) * 10 + (o[6] & 15)) * 100 + (o[7] >> 4) * 10 + (o[7] & 15);
            uint32_t rw = floor_it ? 1 + raw * 19 / 255 : 1 + (raw * 19 + 127) / 255;  // what the radio sets
            uint32_t back_raw = ((rw - 1) * 255 + 9) / 19;                               // what it answers
            uint8_t lo = (uint8_t)(((back_raw % 100) / 10) << 4 | (back_raw % 10)), hi = (uint8_t)(back_raw / 100);
            uint8_t fr[12] = { 0xFE, 0xFE, 0xE0, 0x88, 0x14, 0x0A };
            int fl = 6;
            if (hi)
                fr[fl++] = hi;
            fr[fl++] = lo;
            fr[fl++] = 0xFD;
            CHECK(n == 9 && rw == w && cat_parse(&c, fr, fl, &r) && r.power_w == w);
        }
    const uint8_t pw0[] = { 0xFE, 0xFE, 0xE0, 0x88, 0x14, 0x0A, 0x00, 0x00, 0xFD };
    CHECK(cat_parse(&c, pw0, sizeof(pw0), &r) && r.power_w == 1);  // the bottom of the range
    const uint8_t pw5[] = { 0xFE, 0xFE, 0xE0, 0x88, 0x14, 0x0A, 0x53, 0xFD };
    CHECK(cat_parse(&c, pw5, sizeof(pw5), &r) && r.power_w == 5);  // one data byte, as the G90 sends it
    cat_ctx_init(&c, radio_profiles_find_id("ic7300"), 0);  // an Icom's 0 to 255 is 0 to max_w
    const uint8_t ic[] = { 0xFE, 0xFE, 0xE0, 0x94, 0x14, 0x0A, 0x01, 0x28, 0xFD };
    CHECK(cat_parse(&c, ic, sizeof(ic), &r) && r.power_w == 50);
    cat_ctx_init(&c, radio_profiles_find_id("g90"), 0);
    cat_ctx_init(&c, radio_profiles_find_id("ic_other"), 0x94);
    CHECK(cat_poll_query(&c, 2, o, sizeof(o)) == 0);  // no max_w: no power control, not asked
    CHECK(enc(&c, CATOP_POWER, CAT_PWR_HIGH, 0, o) == -1);  // max_w 0: no power control
    cat_ctx_init(&c, radio_profiles_find_id("ic_other"), 0x76);
    n = enc(&c, CATOP_MODE, CAT_USB, 0, o); CHECK(BYTES(o, n, 0xFE, 0xFE, 0x76, 0xE0, 0x06, 0x01, 0xFD));

    // Kenwood TM-D710: read the FO line, then send it back changed
    cat_ctx_init(&c, radio_profiles_find_id("tmd710"), 0);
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

    // the old numeric radio setting is gone; the profile ID setting is there
    FILE *f = fopen("../../main/config.h", "r");
    CHECK(f != NULL);
    char line[1024];
    bool has_profile = false, has_model = false;
    while (f && fgets(line, sizeof(line), f)) {
        if (strstr(line, "X(cat_profile,")) has_profile = true;
        if (strstr(line, "X(cat_model,")) has_model = true;
    }
    if (f) fclose(f);
    CHECK(has_profile && !has_model);
}

static void test_cat_probe(void)
{
    uint8_t o[16], civ = 0;
    radio_profiles_init();
    char pid[RP_ID_MAX + 1] = "";
    // every probe but the two FT-817 family ones is safe for that radio
    for (int p = CATPR_ID; p <= CATPR_CIV; p++) {
        int n = cat_probe_frame(p, 0x94, o, sizeof(o));
        CHECK(n > 0 && cat_probe_yaesu_safe(o, n));
    }
    CHECK(cat_probe_frame(CATPR_Y5, 0, o, sizeof(o)) == 5 && o[4] == 0x03 && !cat_probe_yaesu_safe(o, 5));
    CHECK(cat_probe_frame(CATPR_Y5_PTT_OFF, 0, o, sizeof(o)) == 5 && o[4] == 0x88);
    CHECK(!cat_probe_yaesu_safe((const uint8_t *)";;ID", 4));
    int n = cat_probe_frame(CATPR_CIV, 0xA2, o, sizeof(o));
    CHECK(n == 10 && o[2] == 0xA2 && o[3] == 0xE0 && o[4] == 0x19 && o[6] == 0xFD);

    // Kenwood HF, Yaesu, TM-D710 (with "?;" from the padding)
    CHECK(cat_probe_match(CATPR_ID, (const uint8_t *)"?;?;ID020;", 10, NULL, pid, sizeof(pid)) == CATP_KENWOOD && strcmp(pid, "ts480") == 0);
    CHECK(cat_probe_match(CATPR_ID, (const uint8_t *)"?;ID0670;", 9, NULL, pid, sizeof(pid)) == CATP_YAESU && strcmp(pid, "ft991a") == 0);
    strcpy(pid, "stale");
    CHECK(cat_probe_match(CATPR_ID, (const uint8_t *)"?;", 2, NULL, pid, sizeof(pid)) == CATP_NONE && pid[0] == 0);
    CHECK(cat_probe_match(CATPR_ID, (const uint8_t *)"ID02", 4, NULL, pid, sizeof(pid)) == CATP_NONE);
    CHECK(cat_probe_match(CATPR_ID_CR, (const uint8_t *)"?\r?\rID TM-D710\r", 16, NULL, pid, sizeof(pid)) == CATP_KENWOOD_FM && strcmp(pid, "tmd710") == 0);
    CHECK(cat_probe_match(CATPR_ID_CR, (const uint8_t *)"ID TH-D72\r", 10, NULL, pid, sizeof(pid)) == CATP_NONE);

    // FT-817 family: 146.520 MHz FM
    const uint8_t y5[] = { 0x14, 0x65, 0x20, 0x00, 0x08 };
    CHECK(cat_probe_match(CATPR_Y5, y5, 5, NULL, pid, sizeof(pid)) == CATP_YAESU5 && strcmp(pid, "ft817") == 0);
    const uint8_t y5bad[] = { 0x14, 0x6A, 0x20, 0x00, 0x08 };
    CHECK(cat_probe_match(CATPR_Y5, y5bad, 5, NULL, NULL, 0) == CATP_NONE);
    CHECK(cat_probe_match(CATPR_Y5, (const uint8_t *)"?;", 2, NULL, NULL, 0) == CATP_NONE);

    // CI-V on the tip: our echo, then the IC-7300's answer
    const uint8_t ic[] = { 0xFE, 0xFE, 0x94, 0xE0, 0x19, 0x00, 0xFD, 0xFD, 0xFD, 0xFD,
                           0xFE, 0xFE, 0xE0, 0x94, 0x19, 0x00, 0x94, 0xFD };
    CHECK(cat_probe_match(CATPR_CIV, ic, sizeof(ic), &civ, pid, sizeof(pid)) == CATP_CIV && civ == 0x94 && strcmp(pid, "ic7300") == 0);
    CHECK(cat_probe_match(CATPR_CIV, ic, 10, &civ, pid, sizeof(pid)) == CATP_NONE);  // echo only
    // address 0x88 is the IC-7100, never guessed as a Xiegu G90
    const uint8_t g90[] = { 0xFE, 0xFE, 0xE0, 0x88, 0x19, 0x00, 0x88, 0xFD };
    CHECK(cat_probe_match(CATPR_CIV, g90, sizeof(g90), &civ, pid, sizeof(pid)) == CATP_CIV && civ == 0x88 && strcmp(pid, "ic7100") == 0);
    // an older Icom says "not supported" (FA) from its address
    const uint8_t old[] = { 0xFE, 0xFE, 0xE0, 0x58, 0xFA, 0xFD };
    CHECK(cat_probe_match(CATPR_CIV, old, sizeof(old), &civ, pid, sizeof(pid)) == CATP_CIV && civ == 0x58 && strcmp(pid, "ic706mkiig") == 0);
    const uint8_t other[] = { 0xFE, 0xFE, 0xE0, 0x6E, 0x19, 0x00, 0x6E, 0xFD };
    CHECK(cat_probe_match(CATPR_CIV, other, sizeof(other), &civ, pid, sizeof(pid)) == CATP_CIV && civ == 0x6E && strcmp(pid, "ic_other") == 0);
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

// ---- scheduler rules ----

// Local wall-clock time to UTC under the current TZ.
static time_t L(int y, int mo, int d, int h, int mi)
{
    struct tm t = { .tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi, .tm_isdst = -1 };
    return mktime(&t);
}

static void set_tz(const char *tz) { setenv("TZ", tz, 1); tzset(); }

static bool matches_at(const sched_entry_t *e, int y, int mo, int d, int h, int mi)
{
    time_t t = L(y, mo, d, h, mi);
    struct tm lt;
    localtime_r(&t, &lt);
    return sched_matches(e, &lt);
}

static sched_entry_t mk(int type, const char *action)
{
    sched_entry_t e;
    memset(&e, 0, sizeof e);
    e.on = true; e.type = (uint8_t)type; e.act = SCHED_ACT_SAY;
    e.days = SCHED_DAYS_ALL;
    snprintf(e.action, sizeof e.action, "%s", action);
    return e;
}

static sched_entry_t daily(int h, int m)
{
    sched_entry_t e = mk(SCHED_DAILY, "x");
    e.hh = (uint8_t)h; e.mm = (uint8_t)m;
    return e;
}

// Step one entry minute by minute (UTC) from..to; returns runs, records the times.
static int walk(const sched_entry_t *e, time_t from, time_t to, time_t *when, int maxw)
{
    sched_clock_t c; sched_clock_reset(&c);
    int32_t last = INT32_MIN;
    uint8_t due[4];
    int runs = 0;
    for (time_t t = from; t <= to; t += 60) {
        int n = sched_step(&c, e, 1, &last, t, due, 4);
        if (n && runs < maxw) when[runs] = t;
        runs += n;
    }
    return runs;
}

static void test_sched(void)
{
    char *old = getenv("TZ");
    char saved[128] = "";
    if (old) snprintf(saved, sizeof saved, "%s", old);
    set_tz("UTC0");
    time_t w[8];
    char err[80];

    // key arithmetic: epoch, a leap day, and strictly increasing
    struct tm lt = { .tm_year = 70, .tm_mon = 0, .tm_mday = 1 };
    CHECK(sched_key(&lt) == 0);
    lt = (struct tm){ .tm_year = 124, .tm_mon = 1, .tm_mday = 29, .tm_hour = 1, .tm_min = 2 };
    CHECK(sched_key(&lt) == 19782 * 1440 + 62);
    struct tm back;
    sched_key_tm(sched_key(&lt), &back);
    CHECK(back.tm_year == 124 && back.tm_mon == 1 && back.tm_mday == 29 && back.tm_hour == 1 && back.tm_min == 2 && back.tm_wday == 4);

    // daily + day mask (2026-12-09 is a Wednesday)
    sched_entry_t e = daily(18, 55);
    CHECK(matches_at(&e, 2026, 12, 9, 18, 55));
    CHECK(!matches_at(&e, 2026, 12, 9, 18, 54));
    e.days = 1 << 3;                                   // Wednesdays only
    CHECK(matches_at(&e, 2026, 12, 9, 18, 55) && !matches_at(&e, 2026, 12, 10, 18, 55));
    e.days = (1 << 0) | (1 << 6);                      // weekends
    CHECK(!matches_at(&e, 2026, 12, 9, 18, 55) && matches_at(&e, 2026, 12, 12, 18, 55) && matches_at(&e, 2026, 12, 13, 18, 55));
    e.on = false; e.days = SCHED_DAYS_ALL;
    {   // sched_step skips entries that are off, and startup entries are never due
        sched_entry_t list[2] = { e, mk(SCHED_STARTUP, "x") };
        sched_clock_t c; sched_clock_reset(&c);
        int32_t last[2] = { INT32_MIN, INT32_MIN };
        uint8_t due[4];
        time_t t0 = L(2026, 12, 9, 18, 54);
        sched_step(&c, list, 2, last, t0, due, 4);
        CHECK(sched_step(&c, list, 2, last, t0 + 60, due, 4) == 0);
        list[0].on = true;
        sched_clock_reset(&c);
        sched_step(&c, list, 2, last, t0, due, 4);
        CHECK(sched_step(&c, list, 2, last, t0 + 60, due, 4) == 1 && due[0] == 0);
    }

    // interval, with a window that crosses midnight
    sched_entry_t iv = mk(SCHED_INTERVAL, "x");
    iv.every_min = 30;
    CHECK(matches_at(&iv, 2026, 12, 9, 0, 0) && matches_at(&iv, 2026, 12, 9, 13, 30) && !matches_at(&iv, 2026, 12, 9, 13, 15));
    iv.win_start = 7 * 60; iv.win_end = 22 * 60;
    CHECK(matches_at(&iv, 2026, 12, 9, 7, 0) && !matches_at(&iv, 2026, 12, 9, 6, 30));
    CHECK(matches_at(&iv, 2026, 12, 9, 21, 30) && !matches_at(&iv, 2026, 12, 9, 22, 0));
    iv.win_start = 22 * 60; iv.win_end = 6 * 60;
    CHECK(matches_at(&iv, 2026, 12, 9, 22, 0) && matches_at(&iv, 2026, 12, 9, 23, 30) && matches_at(&iv, 2026, 12, 10, 0, 30));
    CHECK(matches_at(&iv, 2026, 12, 10, 5, 30) && !matches_at(&iv, 2026, 12, 10, 6, 0) && !matches_at(&iv, 2026, 12, 10, 12, 0));
    CHECK(sched_next(&iv, L(2026, 12, 9, 12, 0)) == L(2026, 12, 9, 22, 0));
    CHECK(sched_next(&iv, L(2026, 12, 9, 23, 45)) == L(2026, 12, 10, 0, 0));
    CHECK(sched_next(&iv, L(2026, 12, 10, 5, 30)) == L(2026, 12, 10, 22, 0));
    iv.win_start = iv.win_end = 0; iv.every_min = 60;
    CHECK(sched_next(&iv, L(2026, 12, 9, 10, 0) + 30) == L(2026, 12, 9, 11, 0));
    CHECK(sched_next(&iv, L(2026, 12, 9, 23, 0)) == L(2026, 12, 10, 0, 0));
    iv.days = 1 << 1;                                  // Mondays: next is 2026-12-14
    CHECK(sched_next(&iv, L(2026, 12, 9, 10, 0)) == L(2026, 12, 14, 0, 0));
    iv.days = SCHED_DAYS_ALL; iv.every_min = 30; iv.win_start = 7 * 60; iv.win_end = 22 * 60;
    CHECK(sched_next(&iv, L(2026, 12, 9, 21, 45)) == L(2026, 12, 10, 7, 0));
    CHECK(sched_next(&iv, L(2026, 12, 9, 21, 15)) == L(2026, 12, 9, 21, 30));

    // monthly by day: Feb 31 is skipped, leap day works
    sched_entry_t mo = mk(SCHED_MONTHLY, "x");
    mo.hh = 12; mo.mm = 0; mo.mday = 31;
    CHECK(matches_at(&mo, 2027, 1, 31, 12, 0) && !matches_at(&mo, 2027, 2, 28, 12, 0) && !matches_at(&mo, 2027, 4, 30, 12, 0));
    CHECK(sched_next(&mo, L(2027, 1, 31, 12, 0)) == L(2027, 3, 31, 12, 0));
    mo.mday = 29;
    CHECK(sched_next(&mo, L(2027, 2, 1, 0, 0)) == L(2027, 3, 29, 12, 0));
    CHECK(sched_next(&mo, L(2028, 2, 1, 0, 0)) == L(2028, 2, 29, 12, 0));
    CHECK(matches_at(&mo, 2028, 2, 29, 12, 0));

    // monthly by weekday: 2nd Tuesday, 4th Thursday, last Friday (Dec 2026)
    mo.mday = 0; mo.nth = 2; mo.wday = 2;
    CHECK(matches_at(&mo, 2026, 12, 8, 12, 0) && !matches_at(&mo, 2026, 12, 1, 12, 0) && !matches_at(&mo, 2026, 12, 15, 12, 0));
    mo.nth = 4; mo.wday = 4;
    CHECK(matches_at(&mo, 2026, 11, 26, 12, 0) && !matches_at(&mo, 2026, 11, 19, 12, 0));
    mo.nth = SCHED_NTH_LAST; mo.wday = 5;
    CHECK(matches_at(&mo, 2026, 12, 25, 12, 0) && !matches_at(&mo, 2026, 12, 18, 12, 0));
    CHECK(sched_next(&mo, L(2026, 12, 9, 0, 0)) == L(2026, 12, 25, 12, 0));
    CHECK(sched_next(&mo, L(2026, 12, 25, 12, 0)) == L(2027, 1, 29, 12, 0));   // last Friday of Jan 2027

    // once: exact date; next only while in the future; prev within 7 days
    sched_entry_t on = mk(SCHED_ONCE, "x");
    on.hh = 6; on.mm = 30; on.year = 2027; on.month = 1; on.mday = 15;
    CHECK(matches_at(&on, 2027, 1, 15, 6, 30) && !matches_at(&on, 2027, 1, 16, 6, 30) && !matches_at(&on, 2026, 1, 15, 6, 30));
    CHECK(sched_next(&on, L(2026, 12, 9, 0, 0)) == L(2027, 1, 15, 6, 30));
    CHECK(sched_next(&on, L(2027, 1, 15, 6, 30)) == 0);
    CHECK(sched_prev(&on, L(2027, 1, 15, 6, 30)) == L(2027, 1, 15, 6, 30));
    CHECK(sched_prev(&on, L(2027, 1, 20, 6, 30)) == L(2027, 1, 15, 6, 30));
    CHECK(sched_prev(&on, L(2027, 1, 22, 6, 31)) == 0);
    CHECK(sched_prev(&on, L(2027, 1, 15, 6, 29)) == 0);

    // startup is never due and has no next/prev
    sched_entry_t su = mk(SCHED_STARTUP, "x");
    CHECK(!matches_at(&su, 2026, 12, 9, 0, 0) && sched_next(&su, 1000) == 0 && sched_prev(&su, 1000) == 0);

    // sched_next / sched_prev for daily
    e = daily(18, 55);
    CHECK(sched_next(&e, L(2026, 12, 9, 18, 54)) == L(2026, 12, 9, 18, 55));
    CHECK(sched_next(&e, L(2026, 12, 9, 18, 55)) == L(2026, 12, 10, 18, 55));
    e.days = 1 << 1;
    CHECK(sched_next(&e, L(2026, 12, 9, 12, 0)) == L(2026, 12, 14, 18, 55));
    e.days = SCHED_DAYS_ALL;
    CHECK(sched_prev(&e, L(2026, 12, 9, 12, 0)) == L(2026, 12, 8, 18, 55));
    CHECK(sched_prev(&e, L(2026, 12, 9, 18, 55)) == L(2026, 12, 9, 18, 55));
    e.days = 1 << 1;
    CHECK(sched_prev(&e, L(2026, 12, 9, 12, 0)) == L(2026, 12, 7, 18, 55));
    e.days = 1 << 2;
    CHECK(sched_prev(&e, L(2026, 12, 9, 12, 0)) == L(2026, 12, 8, 18, 55));
    e.days = 1 << 3;                                   // Wednesdays: only the one 7 days back is left
    CHECK(sched_prev(&e, L(2026, 12, 9, 12, 0)) == L(2026, 12, 2, 18, 55));
    iv.win_start = iv.win_end = 0; iv.every_min = 60;
    CHECK(sched_prev(&iv, L(2026, 12, 9, 10, 20)) == L(2026, 12, 9, 10, 0));
    CHECK(sched_prev(&iv, L(2026, 12, 9, 0, 20)) == L(2026, 12, 9, 0, 0));

    // clock walking: no back-fill, no double run
    e = daily(12, 0);
    {
        sched_clock_t c; sched_clock_reset(&c);
        int32_t last = INT32_MIN;
        uint8_t due[4];
        time_t noon = L(2026, 12, 9, 12, 0);
        CHECK(sched_step(&c, &e, 1, &last, noon, due, 4) == 0);            // first call: nothing, even if due
        CHECK(sched_step(&c, &e, 1, &last, noon + 20, due, 4) == 0);       // same minute
        CHECK(sched_step(&c, &e, 1, &last, noon + 60 + 5, due, 4) == 0);   // 12:01
        CHECK(sched_step(&c, &e, 1, &last, noon + 86400 - 60, due, 4) == 0);  // jump of a day: no back-fill
        CHECK(sched_step(&c, &e, 1, &last, noon + 86400, due, 4) == 1);    // then normal again
        CHECK(sched_step(&c, &e, 1, &last, noon + 86400 - 60, due, 4) == 0);  // back one minute
        CHECK(sched_step(&c, &e, 1, &last, noon + 86400, due, 4) == 0);    // does not run twice
        CHECK(sched_step(&c, &e, 1, &last, noon + 86400 + 60, due, 4) == 0);
        // set back by 2 hours then forward past noon again: runs once more only via a new key
        CHECK(sched_step(&c, &e, 1, &last, noon + 86400 - 7200, due, 4) == 0);
        CHECK(sched_step(&c, &e, 1, &last, noon + 86400 - 7200 + 60, due, 4) == 0);
        // jump of 3 h across 13:00: nothing back-filled
        sched_entry_t e13 = daily(13, 0);
        sched_clock_reset(&c); last = INT32_MIN;
        time_t t0 = L(2026, 12, 9, 11, 0);
        sched_step(&c, &e13, 1, &last, t0, due, 4);
        CHECK(sched_step(&c, &e13, 1, &last, t0 + 3 * 3600, due, 4) == 0);
        // a stall of up to 90 s still catches the minute in between
        sched_entry_t e1201 = daily(12, 1);
        sched_clock_reset(&c); last = INT32_MIN;
        sched_step(&c, &e1201, 1, &last, noon, due, 4);
        CHECK(sched_step(&c, &e1201, 1, &last, noon + 60 + 80, due, 4) == 1);
    }
    {   // list order and the due cap
        sched_entry_t list[3] = { daily(9, 0), daily(8, 0), daily(9, 0) };
        int32_t last[3] = { INT32_MIN, INT32_MIN, INT32_MIN };
        uint8_t due[4];
        sched_clock_t c; sched_clock_reset(&c);
        time_t t0 = L(2026, 12, 9, 8, 59);
        sched_step(&c, list, 3, last, t0, due, 4);
        CHECK(sched_step(&c, list, 3, last, t0 + 60, due, 4) == 2 && due[0] == 0 && due[1] == 2);
        last[0] = last[2] = INT32_MIN;
        sched_clock_reset(&c);
        sched_step(&c, list, 3, last, t0, due, 1);
        CHECK(sched_step(&c, list, 3, last, t0 + 60, due, 1) == 1 && due[0] == 0);
    }

    // DST start, US Mountain: 2026-03-08 02:00 -> 03:00
    set_tz("MST7MDT,M3.2.0,M11.1.0");
    e = daily(2, 30);
    CHECK(walk(&e, L(2026, 3, 7, 23, 0), L(2026, 3, 8, 5, 0), w, 8) == 1 && w[0] == L(2026, 3, 8, 3, 0));
    CHECK(walk(&e, L(2026, 3, 8, 23, 0), L(2026, 3, 9, 5, 0), w, 8) == 1 && w[0] == L(2026, 3, 9, 2, 30));
    CHECK(sched_next(&e, L(2026, 3, 7, 12, 0)) == L(2026, 3, 8, 3, 0));
    CHECK(sched_next(&e, L(2026, 3, 8, 3, 0)) == L(2026, 3, 9, 2, 30));
    CHECK(sched_prev(&e, L(2026, 3, 8, 12, 0)) == L(2026, 3, 8, 3, 0));
    e = daily(3, 0);                                   // an entry at the first minute after the gap runs once
    CHECK(walk(&e, L(2026, 3, 7, 23, 0), L(2026, 3, 8, 5, 0), w, 8) == 1);
    e = daily(2, 0);
    CHECK(walk(&e, L(2026, 3, 7, 23, 0), L(2026, 3, 8, 5, 0), w, 8) == 1 && w[0] == L(2026, 3, 8, 3, 0));
    iv.every_min = 30; iv.win_start = iv.win_end = 0;  // an interval entry runs once in the skipped hour's catch-up
    CHECK(walk(&iv, L(2026, 3, 8, 1, 0), L(2026, 3, 8, 4, 0), w, 8) == 4);   // 01:30, 03:00 (the skipped 02:00-02:30 collapse into it), 03:30, 04:00
    // DST end: 2026-11-01 02:00 MDT -> 01:00 MST
    e = daily(1, 30);
    CHECK(walk(&e, L(2026, 10, 31, 23, 0), L(2026, 11, 1, 6, 0) + 3600, w, 8) == 1);
    CHECK(sched_next(&e, L(2026, 10, 31, 12, 0)) == w[0]);                  // the first of the two passes
    e = daily(2, 30);
    CHECK(walk(&e, L(2026, 10, 31, 23, 0), L(2026, 11, 1, 6, 0) + 3600, w, 8) == 1);
    e = daily(1, 0);
    CHECK(walk(&e, L(2026, 10, 31, 23, 0), L(2026, 11, 1, 6, 0) + 3600, w, 8) == 1);
    // the day the clocks change is 23 / 25 hours long: monthly entries still fire once
    mo.mday = 8; mo.hh = 2; mo.mm = 30;
    CHECK(walk(&mo, L(2026, 3, 8, 0, 0) - 3600, L(2026, 3, 8, 6, 0), w, 8) == 1);
    CHECK(sched_next(&mo, L(2026, 3, 1, 0, 0)) == L(2026, 3, 8, 3, 0));

    // Central Europe: 2026-03-29 02:00 -> 03:00, 2026-10-25 03:00 -> 02:00
    set_tz("CET-1CEST,M3.5.0,M10.5.0/3");
    e = daily(2, 30);
    CHECK(walk(&e, L(2026, 3, 28, 23, 0), L(2026, 3, 29, 5, 0), w, 8) == 1 && w[0] == L(2026, 3, 29, 3, 0));
    CHECK(walk(&e, L(2026, 10, 24, 23, 0), L(2026, 10, 25, 6, 0) + 3600, w, 8) == 1);
    CHECK(sched_next(&e, L(2026, 3, 28, 12, 0)) == L(2026, 3, 29, 3, 0));

    // No DST: nothing special
    set_tz("MST7");
    e = daily(2, 30);
    CHECK(walk(&e, L(2026, 3, 7, 23, 0), L(2026, 3, 8, 5, 0), w, 8) == 1 && w[0] == L(2026, 3, 8, 2, 30));
    CHECK(walk(&e, L(2026, 10, 31, 23, 0), L(2026, 11, 1, 6, 0), w, 8) == 1);
    CHECK(sched_next(&e, L(2026, 3, 8, 2, 30)) == L(2026, 3, 9, 2, 30));

    // validation
    set_tz("UTC0");
    e = daily(7, 0); e.act = SCHED_ACT_SAY;
    CHECK(sched_entry_valid(&e, err, sizeof err));
    sched_entry_t b = e; b.hh = 24;  CHECK(!sched_entry_valid(&b, err, sizeof err) && err[0]);
    b = e; b.mm = 60;                CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = e; b.days = 0;               CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = e; b.action[0] = 0;          CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = e; b.act = SCHED_ACT_COUNT;  CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = e; b.type = SCHED_TYPE_COUNT; CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = e; memset(b.name, 'a', sizeof b.name); CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = e; memset(b.action, 'a', sizeof b.action); CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = mk(SCHED_INTERVAL, "x"); b.every_min = 30;
    CHECK(sched_entry_valid(&b, err, sizeof err));
    b.every_min = 4;                 CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.every_min = 1441;              CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.every_min = 5;                 CHECK(sched_entry_valid(&b, err, sizeof err));
    b.every_min = 1440;              CHECK(sched_entry_valid(&b, err, sizeof err));
    b.win_end = 1440;                CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.win_end = 0; b.days = 0;       CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = mk(SCHED_STARTUP, "x"); b.delay_s = 600;
    CHECK(sched_entry_valid(&b, err, sizeof err));
    b.delay_s = 601;                 CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = mk(SCHED_MONTHLY, "x"); b.mday = 31;
    CHECK(sched_entry_valid(&b, err, sizeof err));
    b.mday = 32;                     CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.mday = 0; b.nth = 0;           CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.nth = 6;                       CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.nth = 5; b.wday = 7;           CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.wday = 6;                      CHECK(sched_entry_valid(&b, err, sizeof err));
    b = mk(SCHED_ONCE, "x"); b.year = 2028; b.month = 2; b.mday = 29;
    CHECK(sched_entry_valid(&b, err, sizeof err));
    b.year = 2027;                   CHECK(!sched_entry_valid(&b, err, sizeof err));   // no Feb 29
    b.month = 4; b.mday = 31;        CHECK(!sched_entry_valid(&b, err, sizeof err));
    b.month = 13; b.mday = 1;        CHECK(!sched_entry_valid(&b, err, sizeof err));
    b = mk(SCHED_DAILY, "*7 *8 123"); b.act = SCHED_ACT_CMD;
    CHECK(sched_entry_valid(&b, err, sizeof err));
    strcpy(b.action, "*1 *2 *3 *4");   CHECK(!sched_entry_valid(&b, err, sizeof err));
    strcpy(b.action, "*1 hello");      CHECK(!sched_entry_valid(&b, err, sizeof err));
    strcpy(b.action, "   ");           CHECK(!sched_entry_valid(&b, err, sizeof err));
    strcpy(b.action, "*12345678901234567890123456789012"); CHECK(!sched_entry_valid(&b, err, sizeof err));
    strcpy(b.action, "hello"); b.act = SCHED_ACT_SAY;  CHECK(sched_entry_valid(&b, err, sizeof err));

    // names and splitting
    CHECK(strcmp(sched_type_name(SCHED_MONTHLY), "monthly") == 0 && strcmp(sched_act_name(SCHED_ACT_CW), "cw") == 0);
    CHECK(sched_type_by_name("once") == SCHED_ONCE && sched_type_by_name("x") == -1 && sched_act_by_name("say") == SCHED_ACT_SAY);
    CHECK(sched_act_by_name("nope") == -1 && sched_type_by_name(NULL) == -1);
    {
        char o[3][32];
        CHECK(sched_split_cmds("*71 *2 3", o, 3) == 3 && strcmp(o[0], "*71") == 0 && strcmp(o[2], "3") == 0);
        CHECK(sched_split_cmds("  *71   ", o, 3) == 1 && strcmp(o[0], "*71") == 0);
        CHECK(sched_split_cmds("", o, 3) == 0);
        CHECK(sched_split_cmds("1 2 3 4", o, 3) == -1);
        CHECK(sched_split_cmds("1234567890123456789012345678901", o, 3) == 1);     // 31 chars fits
        CHECK(sched_split_cmds("12345678901234567890123456789012", o, 3) == -1);   // 32 does not
    }

    if (old) set_tz(saved); else { unsetenv("TZ"); tzset(); }
}

static void test_sched_say(void)
{
    struct tm lt = { .tm_hour = 9, .tm_min = 5 };
    char out[48];
    CHECK(sched_say_expand("T", &lt, out, sizeof(out)) && strcmp(out, "T0905") == 0);
    CHECK(sched_say_expand("rpt/goodmorning T N2000", &lt, out, sizeof(out)) && strcmp(out, "rpt/goodmorning T0905 N2000") == 0);
    CHECK(sched_say_expand("T1200 Txyz", &lt, out, sizeof(out)) && strcmp(out, "T1200 Txyz") == 0);
    CHECK(!sched_say_expand("T T T", &lt, out, 8));
}

static void test_jb_arrival(void)
{
    jbuf_t j; jb_init(&j);
    CHECK(!j.arr_have && j.jitter_ms == 0);
    jb_arrival(&j, 0, 5000);
    CHECK(j.arr_have && j.jitter_ms == 0);          // the first packet only sets the reference
    for (int k = 1; k <= 50; k++) jb_arrival(&j, k * 20, 5000 + k * 20);
    CHECK(j.jitter_ms == 0);                         // perfectly even arrival: no jitter
    // every other packet 10 ms late: D alternates +10 / -10, so J settles near 10
    for (int k = 51; k <= 400; k++) jb_arrival(&j, k * 20, 5000 + k * 20 + (k % 2 ? 10 : 0));
    CHECK(j.jitter_ms > 9.0f && j.jitter_ms < 11.0f);
    // one RFC 3550 step: J += (|D| - J) / 16
    jbuf_t k1; jb_init(&k1);
    jb_arrival(&k1, 100, 1000);
    jb_arrival(&k1, 120, 1032);                      // D = 32 - 20 = 12
    CHECK(fabsf(k1.jitter_ms - 12.0f / 16) < 1e-4f);
    // the 32-bit millisecond clock wrapping is not a jump
    jbuf_t w; jb_init(&w);
    jb_arrival(&w, 0xFFFFFFF0u, 0xFFFFFFF0u);
    jb_arrival(&w, 0x00000004u, 0x00000004u);
    CHECK(w.jitter_ms == 0);
    jb_init(&w);
    CHECK(!w.arr_have && w.jitter_ms == 0);          // init clears it
}

static void test_dash_act(void)
{
    act_log_t a; act_init(&a);
    act_entry_t o[ACT_N];
    CHECK(act_get(&a, o, ACT_N) == 0 && a.seq == 0);
    // a key-up opens when first seen
    act_seen(&a, "Port 1", 1000);
    CHECK(act_get(&a, o, ACT_N) == 1 && o[0].end_ms == 0 && o[0].start_ms == 1000 && strcmp(o[0].who, "Port 1") == 0);
    uint32_t s1 = a.seq;
    CHECK(s1 == 1);
    // seen again: no change to the list
    for (uint32_t t = 1100; t <= 2000; t += 100) { act_seen(&a, "Port 1", t); act_poll_end(&a, t); }
    CHECK(a.seq == s1 && act_get(&a, o, ACT_N) == 1 && o[0].end_ms == 0);
    // a gap shorter than 500 ms is bridged
    act_poll_end(&a, 2300); act_poll_end(&a, 2450);
    CHECK(act_get(&a, o, ACT_N) == 1 && o[0].end_ms == 0);
    act_seen(&a, "Port 1", 2500); act_poll_end(&a, 2500);
    CHECK(act_get(&a, o, ACT_N) == 1 && o[0].end_ms == 0 && a.seq == s1);
    // 500 ms without being seen closes it at the last time it was seen
    act_poll_end(&a, 2900);
    CHECK(o[0].end_ms == 0 && act_get(&a, o, ACT_N) == 1 && o[0].end_ms == 0);
    act_poll_end(&a, 3000);
    CHECK(act_get(&a, o, ACT_N) == 1 && o[0].start_ms == 1000 && o[0].end_ms == 2500 && a.seq == s1 + 1);
    // the same source keys again: a second entry, newest first
    act_seen(&a, "Port 1", 4000); act_poll_end(&a, 4000);
    CHECK(act_get(&a, o, ACT_N) == 2 && o[0].start_ms == 4000 && o[0].end_ms == 0 && o[1].start_ms == 1000);
    // a short blip (< 300 ms) is dropped when it closes, and counts as a change
    uint32_t s2 = a.seq;
    act_seen(&a, "Port 1", 4100); act_seen(&a, "Port 1", 4200);   // 200 ms
    act_poll_end(&a, 4800);
    CHECK(act_get(&a, o, ACT_N) == 1 && o[0].start_ms == 1000 && a.seq > s2);
    // exactly 300 ms is kept
    act_seen(&a, "Mic", 6000); act_seen(&a, "Mic", 6300); act_poll_end(&a, 6900);
    CHECK(act_get(&a, o, ACT_N) == 2 && strcmp(o[0].who, "Mic") == 0 && o[0].end_ms == 6300);
    // two sources at once close independently; a drop in the middle leaves the others
    act_init(&a);
    act_seen(&a, "A", 100); act_seen(&a, "B", 100); act_seen(&a, "C", 100);
    act_seen(&a, "A", 1000); act_seen(&a, "C", 1000); act_poll_end(&a, 1000);
    act_poll_end(&a, 1600);                          // B (zero length) dropped, A and C closed
    CHECK(act_get(&a, o, ACT_N) == 2 && o[0].end_ms == 1000 && o[1].end_ms == 1000);
    // ring wrap: the oldest entries fall off, order stays newest first
    act_init(&a);
    for (int k = 0; k < ACT_N + 5; k++) {
        uint32_t t = 1000 + (uint32_t)k * 2000;
        act_seen(&a, "Port 1", t); act_seen(&a, "Port 1", t + 400); act_poll_end(&a, t + 400 + 600);
    }
    int n = act_get(&a, o, ACT_N);
    CHECK(n == ACT_N);
    CHECK(o[0].start_ms == 1000 + (ACT_N + 4) * 2000 && o[ACT_N - 1].start_ms == 1000 + 5 * 2000);
    CHECK(act_get(&a, o, 3) == 3);
    // more sources than slots: extra ones are ignored, nothing breaks
    act_init(&a);
    char nm[12];
    for (int k = 0; k < ACT_SRC + 3; k++) { snprintf(nm, sizeof(nm), "L%d", k); act_seen(&a, nm, 100); }
    CHECK(act_get(&a, o, ACT_N) == ACT_SRC);
}

static void test_dash_dlog(void)
{
    dlog_t d; dlog_init(&d);
    dlog_entry_t o[DLOG_N];
    CHECK(dlog_get(&d, o, DLOG_N) == 0);
    int s = dlog_add(&d, 1000, 2, "*32000");
    dlog_result(&d, s, true, "connect 2000");
    int s2 = dlog_add(&d, 2000, 0, "*A1234567");
    dlog_mask(&d, s2, 3);
    dlog_result(&d, s2, false, "login");
    CHECK(dlog_get(&d, o, DLOG_N) == 2);
    CHECK(o[0].ms == 2000 && strcmp(o[0].digits, "*A1xxxxxx") == 0 && !o[0].ok && strcmp(o[0].result, "login") == 0);
    CHECK(o[1].ms == 1000 && o[1].src == 2 && o[1].ok && strcmp(o[1].digits, "*32000") == 0 && strcmp(o[1].result, "connect 2000") == 0);
    // keep longer than the digits: unchanged
    int s3 = dlog_add(&d, 3000, 1, "*A1");
    dlog_mask(&d, s3, 8);
    dlog_get(&d, o, 1);
    CHECK(strcmp(o[0].digits, "*A1") == 0);
    // seq moves on every add, result and mask
    uint32_t q = d.seq;
    dlog_result(&d, s3, true, "ok");
    CHECK(d.seq == q + 1);
    // long text is cut, never overruns
    int s4 = dlog_add(&d, 4000, 3, "123456789012345678901234567890");
    dlog_result(&d, s4, true, "a very long result text that does not fit in the field");
    dlog_get(&d, o, 1);
    CHECK(strlen(o[0].digits) == 23 && strlen(o[0].result) == 31);
    // ring: only the newest DLOG_N remain
    for (int k = 0; k < 20; k++) { char dg[8]; snprintf(dg, sizeof(dg), "*%d", k); dlog_add(&d, 5000 + (uint32_t)k, 0, dg); }
    CHECK(dlog_get(&d, o, DLOG_N) == DLOG_N);
    CHECK(o[0].ms == 5019 && o[DLOG_N - 1].ms == 5004);
    // a bad slot is ignored
    dlog_result(&d, -1, true, "x"); dlog_mask(&d, 99, 1);
}

static void test_dash_health(void)
{
    hl_t h; hl_init(&h);
    hl_sample_t o[HL_N];
    CHECK(hl_get(&h, o, HL_N) == 0);
    hl_add(&h, 13800, -55, 120, 3100, 30);
    hl_add(&h, 13700, -128, 118, 3000, 99);
    CHECK(h.seq == 2 && hl_get(&h, o, HL_N) == 2);
    CHECK(o[0].supply_mv == 13800 && o[0].rssi == -55 && o[0].heap_kb == 120 && o[0].psram_kb == 3100 && o[0].cpu == 30);
    CHECK(o[1].rssi == -128 && o[1].cpu == 99);
    // values are clamped to the field sizes
    hl_add(&h, 1, -300, 100000, 100000, 250);
    hl_get(&h, o, HL_N);
    CHECK(o[2].rssi == -128 && o[2].heap_kb == 65535 && o[2].psram_kb == 65535 && o[2].cpu == 100);
    // wrap: HL_N samples, oldest first
    for (int k = 0; k < HL_N + 10; k++) hl_add(&h, (uint16_t)k, -60, 100, 3000, 1);
    CHECK(hl_get(&h, o, HL_N) == HL_N);
    CHECK(o[0].supply_mv == 10 && o[HL_N - 1].supply_mv == HL_N + 9);
    CHECK(hl_get(&h, o, 5) == 5 && o[0].supply_mv == 10);
}

static void test_macro_split(void)
{
    cfg_cmd_t t[CFG_MAX_CMDS];
    char o[8][32];
    cmd_table_defaults(t);
    CHECK(cmd_split_macro(t, "*32000*81", o, 8) == 2 && strcmp(o[0], "*32000") == 0 && strcmp(o[1], "*81") == 0);
    CHECK(cmd_split_macro(t, "*32000 *81", o, 8) == 2 && strcmp(o[1], "*81") == 0);
    CHECK(cmd_split_macro(t, "  *81  ", o, 8) == 1 && strcmp(o[0], "*81") == 0);
    CHECK(cmd_split_macro(t, "", o, 8) == 0);
    // a frequency keeps its own stars: *6 1146*520*0 is one command, then another follows
    CHECK(cmd_split_macro(t, "*61146*520*0*81", o, 8) == 2 && strcmp(o[0], "*61146*520*0") == 0 && strcmp(o[1], "*81") == 0);
    CHECK(cmd_split_macro(t, "*61146*520*0 *81", o, 8) == 2);
    CHECK(cmd_split_macro(t, "*1*2*3*4", o, 3) == -1);                      // too many
    CHECK(cmd_split_macro(t, "*1*2*3", o, 3) == 3);
    CHECK(cmd_split_macro(t, "*12345678901234567890123456789012", o, 8) == -1);   // piece too long
}

static void test_http_date(void)
{
    time_t t = 0;
    CHECK(http_date_parse("Tue, 09 Dec 2026 23:41:56 GMT", &t) && t == 1796859716);
    CHECK(http_date_parse("Thu, 01 Jan 1970 00:00:00 GMT", &t) && t == 0);
    CHECK(http_date_parse("Sat, 29 Feb 2028 12:00:00 GMT", &t) && t == 1835438400);
    CHECK(!http_date_parse("Tue, 09 Dec 2026 23:41:56 UTC", &t));
    CHECK(!http_date_parse("Tue, 09 Xyz 2026 23:41:56 GMT", &t));
    CHECK(!http_date_parse("Tue, 09 Dec 2026 24:41:56 GMT", &t));
    CHECK(!http_date_parse("Tuesday, 09-Dec-26 23:41:56 GMT", &t));
    CHECK(!http_date_parse("", &t) && !http_date_parse(NULL, &t));
}

static void rp_bad(const char *text, int line)
{
    rp_error_t er[8];
    int n = 0;
    unsigned g = radio_profiles_generation();
    CHECK(!radio_profiles_apply_file(text, (int)strlen(text), er, 8, &n));
    CHECK(n >= 1 && er[0].line == line);
    CHECK(radio_profiles_generation() == g);
}

static void test_radio_profiles(void)
{
    static const char *good =
        "# override for the bench\n"
        "profile g90\n"
        "  name = Xiegu G90 (bench)\n"
        "  proto = civ\n"
        "  civ = 0x88\n"
        "  caps = ssb, mem\n"
        "  max_w = 20\n"
        "  band = 1.8-2\n"
        "  band = 3.5-4\n"
        "  band = 5.3515-5.3665\n"
        "  band = 7-7.3\n"
        "  band = 10.1-10.15\n"
        "  band = 14-14.35\n"
        "  band = 18.068-18.168\n"
        "  band = 21-21.45\n"
        "  band = 24.89-24.99\n"
        "  band = 28-29.7\n"
        "\n"
        "; second profile, new ID\n"
        "profile benchvhf\n"
        "  name = Bench VHF radio\n"
        "  proto = kenwood_fm\n"
        "  caps = shift, tone, power\n"
        "  max_w = 50\n"
        "  band = 144-148\n"
        "  band = 430-450\n";
    rp_error_t er[8];
    int n = -1;
    const uint8_t all_caps = CATCAP_SSB | CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER | CATCAP_MEM | CATCAP_DIG | CATCAP_TUNER;

    radio_profiles_init();
    CHECK(RP_BUILTIN_COUNT == 23 && radio_profiles_count() == RP_BUILTIN_COUNT);
    CHECK(radio_profiles_generation() == 0);
    CHECK(radio_profiles_get(-1) == NULL && radio_profiles_get(RP_BUILTIN_COUNT) == NULL);
    CHECK(radio_profiles_find_id("nope") == NULL && radio_profiles_find_id(NULL) == NULL);

    // built-in table: unique valid IDs, valid fields, sorted non-overlapping bands
    for (int i = 0; i < RP_BUILTIN_COUNT; i++) {
        const radio_profile_t *p = radio_profiles_get(i);
        CHECK(p != NULL && p->builtin);
        CHECK(p->label != NULL && strlen(p->label) > 0 && strlen(p->label) <= RP_LABEL_MAX);
        CHECK(strlen(p->id) >= 1 && strlen(p->id) <= RP_ID_MAX);
        for (const char *c = p->id; *c; c++)
            CHECK((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-');
        for (int j = 0; j < i; j++) CHECK(strcmp(p->id, radio_profiles_get(j)->id) != 0);
        CHECK(p->proto >= CATP_KENWOOD && p->proto <= CATP_CIV);
        CHECK((p->caps & ~all_caps) == 0);
        if (p->proto == CATP_CIV) CHECK(p->civ <= 0xDF);
        else CHECK(p->civ == 0);
        CHECK(p->nbands <= RP_MAX_BANDS);
        if (p->nbands == 0) CHECK(strcmp(p->id, "ic_other") == 0 && p->bands == NULL);
        else CHECK(p->bands != NULL);
        for (int b = 0; b < p->nbands; b++) {
            CHECK(p->bands[b].low_hz < p->bands[b].high_hz);
            CHECK(p->bands[b].low_hz >= 100000u && p->bands[b].high_hz <= 2000000000u);
            if (b) CHECK(p->bands[b - 1].high_hz < p->bands[b].low_hz);
        }
    }

    const radio_profile_t *p;
    p = radio_profiles_find_id("g90");
    CHECK(p != NULL && p->builtin && p->max_w == 20 && p->caps == (CATCAP_SSB | CATCAP_POWER | CATCAP_TUNER));
    CHECK(p->power_kind == RP_PWR_RANGE && p->power_n == 2 && p->power_w[0] == 1 && p->power_w[1] == 20);
    CHECK(p->proto == CATP_CIV && p->civ == 0x88 && p->nbands == 10);
    CHECK(radio_profile_freq_ok(p, 14074000) && radio_profile_freq_ok(p, 14000000) && radio_profile_freq_ok(p, 14350000));
    CHECK(!radio_profile_freq_ok(p, 13999999) && !radio_profile_freq_ok(p, 14350001));
    CHECK(!radio_profile_freq_ok(p, 146520000) && !radio_profile_freq_ok(p, 5000000));
    CHECK(radio_profile_freq_ok(p, 5351500) && radio_profile_freq_ok(p, 5366500) && !radio_profile_freq_ok(p, 5351499));
    CHECK(radio_profile_mode_ok(p, CAT_LSB) && radio_profile_mode_ok(p, CAT_USB) && radio_profile_mode_ok(p, CAT_CW));
    CHECK(!radio_profile_mode_ok(p, CAT_FM) && radio_profile_mode_ok(p, CAT_AM));  // the G90 has AM, not FM
    CHECK(!radio_profile_mode_ok(p, CAT_DIG) && !radio_profile_mode_ok(p, CAT_MODE_NONE) && !radio_profile_mode_ok(NULL, CAT_FM));
    CHECK(radio_profile_civ_filter(p) && !radio_profile_civ_filter(radio_profiles_find_id("ic7300")) && !radio_profile_civ_filter(NULL));
    {   // the filter byte follows the name, not the ID
        const char *xf = "profile myx\nname = Xiegu bench\nproto = civ\nciv = 0x70\nband = any\n"
                         "profile g90\nname = G90 renamed\nproto = civ\nband = 14-14.35\n";
        CHECK(radio_profiles_apply_file(xf, (int)strlen(xf), NULL, 0, NULL));
        CHECK(radio_profile_civ_filter(radio_profiles_find_id("myx")) && !radio_profile_civ_filter(radio_profiles_find_id("g90")));
        radio_profiles_init();  // back to a fresh state: later checks count generations
        p = radio_profiles_find_id("g90");
    }

    {   // power model: steps, range, levels; errors
        const char *pw = "profile two\nname = Two level\nproto = yaesu\ncaps = ssb, power\nmax_w = 100\npower = 5, 100\nband = any\n"
                         "profile three\nname = Three step\nproto = kenwood\ncaps = power\nmax_w = 100\npower = 5, 25, 100\nband = any\n"
                         "profile slide\nname = Slider\nproto = civ\ncaps = power, fm\nmax_w = 20\npower = 1-20\nband = any\n";
        rp_error_t pe[8];
        int pn = -1;
        radio_profiles_init();
        CHECK(radio_profiles_apply_file(pw, (int)strlen(pw), pe, 8, &pn) && pn == 3);
        const radio_profile_t *two = radio_profiles_find_id("two"), *three = radio_profiles_find_id("three");
        const radio_profile_t *slide = radio_profiles_find_id("slide");
        CHECK(two && two->power_kind == RP_PWR_STEPS && two->power_n == 2 && two->power_w[1] == 100);
        CHECK(radio_profile_power_w_ok(two, 5) && radio_profile_power_w_ok(two, 100) && !radio_profile_power_w_ok(two, 50));
        CHECK(radio_profile_step_for_level(two, CAT_PWR_LOW) == 5 && radio_profile_step_for_level(two, CAT_PWR_HIGH) == 100);
        CHECK(radio_profile_step_for_level(two, CAT_PWR_MED) == 0 && radio_profile_step_for_level(three, CAT_PWR_MED) == 25);
        CHECK(slide && slide->power_kind == RP_PWR_RANGE && radio_profile_power_w_ok(slide, 1) && radio_profile_power_w_ok(slide, 20));
        CHECK(!radio_profile_power_w_ok(slide, 0) && !radio_profile_power_w_ok(slide, 21) && radio_profile_step_for_level(slide, CAT_PWR_LOW) == 0);
        CHECK(radio_profile_power_w_ok(radio_profiles_find_id("ts480"), 100) && !radio_profile_power_w_ok(radio_profiles_find_id("ts480"), 101));
        CHECK(!radio_profile_power_w_ok(radio_profiles_find_id("tmd710"), 10) && !radio_profile_power_w_ok(NULL, 10));
        CHECK(!radio_profile_mode_ok(two, CAT_FM) && radio_profile_mode_ok(slide, CAT_FM));
        rp_profile_copy_t pc;
        CHECK(radio_profiles_copy_id("slide", &pc) && pc.p.power_kind == RP_PWR_RANGE && pc.p.power_w[1] == 20);
        uint8_t po[96];
        cat_ctx_t pctx;
        cat_ctx_init(&pctx, slide, 0x88);
        int pl = cat_encode(&pctx, CATOP_POWER_W, 20, 0, po, sizeof(po));
        CHECK(BYTES(po, pl, 0xFE, 0xFE, 0x88, 0xE0, 0x14, 0x0A, 0x02, 0x55, 0xFD));  // full scale
        pl = cat_encode(&pctx, CATOP_POWER_W, 10, 0, po, sizeof(po));
        CHECK(BYTES(po, pl, 0xFE, 0xFE, 0x88, 0xE0, 0x14, 0x0A, 0x01, 0x21, 0xFD));  // 10 W of a 1 to 20 W range: 0 is 1 W
        CHECK(cat_encode(&pctx, CATOP_POWER_W, 21, 0, po, sizeof(po)) == -1);
        CHECK(cat_encode(&pctx, CATOP_POWER_W, 20, 1, po, sizeof(po)) == 0);  // one frame, then done (not an error)
        cat_ctx_init(&pctx, two, 0);
        pl = cat_encode(&pctx, CATOP_POWER_W, 5, 0, po, sizeof(po));
        CHECK(pl == 6 && memcmp(po, "PC005;", 6) == 0);
        cat_ctx_init(&pctx, radio_profiles_find_id("tmd710"), 0);
        CHECK(cat_encode(&pctx, CATOP_POWER_W, 10, 0, po, sizeof(po)) == -1);

        const char *bad[] = {
            "profile b1\nname = x\nproto = yaesu\ncaps = power\nmax_w = 100\npower = 5\nband = any\n",
            "profile b2\nname = x\nproto = yaesu\ncaps = power\nmax_w = 100\npower = 50, 5\nband = any\n",
            "profile b3\nname = x\nproto = yaesu\ncaps = power\nmax_w = 100\npower = 1, 2, 3, 4, 5\nband = any\n",
            "profile b4\nname = x\nproto = yaesu\ncaps = power\nmax_w = 100\npower = 20-5\nband = any\n",
            "profile b5\nname = x\nproto = yaesu\ncaps = power\nmax_w = 100\npower = 5, 200\nband = any\n",
            "profile b6\nname = x\nproto = yaesu\ncaps = ssb\nmax_w = 100\npower = 5, 50\nband = any\n",
            "profile b7\nname = x\nproto = yaesu\ncaps = power\nmax_w = 0\npower = 5, 50\nband = any\n",
            "profile b8\nname = x\nproto = kenwood_fm\ncaps = power\nmax_w = 50\npower = 5, 50\nband = any\n",
            "profile b9\nname = x\nproto = yaesu\ncaps = power\nmax_w = 100\npower = 5, 50\npower = 5, 60\nband = any\n",
            "profile b10\nname = x\nproto = yaesu\ncaps = power\nmax_w = 100\npower = 5, x\nband = any\n",
        };
        for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            pn = 0;
            CHECK(!radio_profiles_apply_file(bad[i], (int)strlen(bad[i]), pe, 8, &pn) && pn > 0);
        }
        radio_profiles_init();
        p = radio_profiles_find_id("ic9700");
    }

    p = radio_profiles_find_id("ic9700");
    CHECK(p != NULL && !radio_profile_freq_ok(p, 14074000) && radio_profile_freq_ok(p, 144100000) && radio_profile_freq_ok(p, 1296000000));
    CHECK(!radio_profile_freq_ok(p, 1300000001u) && radio_profile_mode_ok(p, CAT_USB) && !radio_profile_mode_ok(p, CAT_DIG));
    p = radio_profiles_find_id("ic_other");
    CHECK(p != NULL && p->nbands == 0 && radio_profile_freq_ok(p, 14074000) && radio_profile_freq_ok(p, 123456));
    CHECK((p->caps & CATCAP_POWER) == 0 && (radio_profile_caps(p) & CATCAP_POWER) == 0);
    p = radio_profiles_find_id("ts480");
    CHECK(p != NULL && p->max_w == 100 && p->caps == (CATCAP_SSB | CATCAP_FM | CATCAP_POWER));
    CHECK(radio_profile_freq_ok(p, 51500000) && !radio_profile_freq_ok(p, 53000000));  // 6m stops at 52
    CHECK(radio_profile_mode_ok(p, CAT_USB) && !radio_profile_mode_ok(p, CAT_DIG));
    p = radio_profiles_find_id("tmd710");
    CHECK(p != NULL && p->max_w == 50 && p->caps == (CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER));
    CHECK(radio_profile_mode_ok(p, CAT_FM) && radio_profile_mode_ok(p, CAT_AM) && !radio_profile_mode_ok(p, CAT_USB));
    CHECK(radio_profile_freq_ok(p, 146520000) && !radio_profile_freq_ok(p, 14074000));
    p = radio_profiles_find_id("ft991a");
    CHECK(p != NULL && p->max_w == 100 && p->caps == (all_caps & ~CATCAP_TUNER) && !radio_profile_freq_ok(p, 5351500));
    CHECK(radio_profile_freq_ok(p, 50100000));  // 60 m waits for a bench check
    p = radio_profiles_find_id("ft818");
    CHECK(p != NULL && p->max_w == 5 && radio_profile_freq_ok(p, 5351500) && !radio_profile_freq_ok(p, 70500000));
    p = radio_profiles_find_id("ft817");
    CHECK(p != NULL && p->max_w == 5 && p->caps == (CATCAP_SSB | CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_DIG));
    CHECK(!radio_profile_freq_ok(p, 5351500) && radio_profile_freq_ok(p, 144100000));
    p = radio_profiles_find_id("ft710");
    CHECK(p != NULL && radio_profile_freq_ok(p, 70000000) && radio_profile_freq_ok(p, 70500000) && !radio_profile_freq_ok(p, 70500001));
    p = radio_profiles_find_id("ic705");
    CHECK(p != NULL && p->max_w == 10 && p->caps == (CATCAP_SSB | CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER | CATCAP_MEM | CATCAP_TUNER));
    CHECK(radio_profile_freq_ok(p, 5255000) && !radio_profile_freq_ok(p, 5254999) && !radio_profile_freq_ok(p, 5405001));
    p = radio_profiles_find_id("x6100");
    CHECK(p != NULL && p->max_w == 10 && p->caps == (CATCAP_SSB | CATCAP_FM | CATCAP_MEM) && !radio_profile_freq_ok(p, 5351500));

    // CI-V address suggestion; 0x88 is the IC-7100 before the G90
    int ci = radio_profiles_find_civ(0x94);
    CHECK(ci >= 0 && strcmp(radio_profiles_get(ci)->id, "ic7300") == 0);
    ci = radio_profiles_find_civ(0x88);
    CHECK(ci >= 0 && strcmp(radio_profiles_get(ci)->id, "ic7100") == 0);
    ci = radio_profiles_find_civ(0xA2);
    CHECK(ci >= 0 && strcmp(radio_profiles_get(ci)->id, "ic9700") == 0);
    CHECK(radio_profiles_find_civ(0x77) == -1 && radio_profiles_find_civ(0x00) == -1);

    // valid override: replaces g90 and adds benchvhf
    CHECK(radio_profiles_apply_file(good, (int)strlen(good), er, 8, &n));
    CHECK(n == 2 && radio_profiles_generation() == 1);
    CHECK(radio_profiles_count() == RP_BUILTIN_COUNT + 1);
    const radio_profile_t *og = radio_profiles_find_id("g90");
    CHECK(og != NULL && !og->builtin && strcmp(og->label, "Xiegu G90 (bench)") == 0);
    CHECK(og->proto == CATP_CIV && og->civ == 0x88 && og->max_w == 20);
    CHECK(og->caps == (CATCAP_SSB | CATCAP_MEM) && og->nbands == 10);
    CHECK(og->bands[0].low_hz == 1800000u && og->bands[0].high_hz == 2000000u);
    CHECK(og->bands[2].low_hz == 5351500u && og->bands[2].high_hz == 5366500u);
    CHECK(og->bands[9].low_hz == 28000000u && og->bands[9].high_hz == 29700000u);
    const radio_profile_t *ov = radio_profiles_find_id("benchvhf");
    CHECK(ov != NULL && !ov->builtin && strcmp(ov->label, "Bench VHF radio") == 0);
    CHECK(ov->proto == CATP_KENWOOD_FM && ov->civ == 0 && ov->max_w == 50);
    CHECK(ov->caps == (CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER) && ov->nbands == 2);
    CHECK(ov->bands[0].low_hz == 144000000u && ov->bands[0].high_hz == 148000000u);
    CHECK(ov->bands[1].low_hz == 430000000u && ov->bands[1].high_hz == 450000000u);
    CHECK(radio_profile_freq_ok(ov, 146520000) && !radio_profile_freq_ok(ov, 14074000));
    int g90pos = -1;
    bool tail = false;
    for (int i = 0; i < radio_profiles_count(); i++) {
        const radio_profile_t *q = radio_profiles_get(i);
        CHECK(q != NULL);
        if (strcmp(q->id, "g90") == 0) g90pos = i;
        if (i == RP_BUILTIN_COUNT) tail = q != NULL && strcmp(q->id, "benchvhf") == 0;
    }
    CHECK(g90pos >= 0 && g90pos < RP_BUILTIN_COUNT && tail);
    CHECK(radio_profiles_get(RP_BUILTIN_COUNT + 1) == NULL);
    char text[RP_FILE_MAX + 1];
    CHECK(radio_profiles_text(text, sizeof(text)) == (int)strlen(good) && strcmp(text, good) == 0);
    char small[16];
    CHECK(radio_profiles_text(small, sizeof(small)) == (int)strlen(good) && strlen(small) == 15);
    ci = radio_profiles_find_civ(0x88);
    CHECK(ci >= 0 && strcmp(radio_profiles_get(ci)->id, "ic7100") == 0);

    // BOM, CRLF, comments, blank lines, tabs around =, empty caps, band = any
    const char *bom =
        "\xEF\xBB\xBF" "# comment\r\n"
        "\r\n"
        "  ; another comment\r\n"
        "profile allband\r\n"
        "  name   =   Any band rig   \r\n"
        "  proto\t=\tciv\r\n"
        "  caps =\r\n"
        "  band = any\r\n";
    CHECK(radio_profiles_apply_file(bom, (int)strlen(bom), er, 8, &n));
    CHECK(n == 1 && radio_profiles_generation() == 2 && radio_profiles_count() == RP_BUILTIN_COUNT + 1);
    CHECK(radio_profiles_find_id("g90")->builtin && radio_profiles_find_id("benchvhf") == NULL);
    const radio_profile_t *any = radio_profiles_find_id("allband");
    CHECK(any != NULL && !any->builtin && strcmp(any->label, "Any band rig") == 0);
    CHECK(any->proto == CATP_CIV && any->civ == 0 && any->caps == 0 && any->max_w == 0 && any->nbands == 0);
    CHECK(radio_profile_freq_ok(any, 1) && radio_profile_freq_ok(any, 2000000000u));
    CHECK(radio_profiles_text(text, sizeof(text)) == (int)strlen(bom) && strcmp(text, bom) == 0);

    // CI-V address forms: 0x88, 88h and decimal 136
    const char *hexciv = "profile hexciv\nname = Hex\nproto = civ\nciv = 88h\nband = 14-14.35\n";
    CHECK(radio_profiles_apply_file(hexciv, (int)strlen(hexciv), er, 8, &n));
    CHECK(n == 1 && radio_profiles_find_id("hexciv") != NULL && radio_profiles_find_id("hexciv")->civ == 0x88);
    const char *decciv = "profile decciv\nname = Dec\nproto = civ\nciv = 136\nband = 14-14.35\n";
    CHECK(radio_profiles_apply_file(decciv, (int)strlen(decciv), er, 8, &n));
    CHECK(n == 1 && radio_profiles_find_id("decciv") != NULL && radio_profiles_find_id("decciv")->civ == 0x88);

    // MHz to Hz without floating point, at the limits
    const char *bands =
        "profile edges\n"
        "  name = Edge Radio\n"
        "  proto = kenwood\n"
        "  band = 0.1-0.100001\n"
        "  band = 1999.999999-2000\n"
        "  band = 14.074-14.074001\n";
    CHECK(radio_profiles_apply_file(bands, (int)strlen(bands), er, 8, &n));
    const radio_profile_t *edge = radio_profiles_find_id("edges");
    CHECK(edge != NULL && edge->nbands == 3 && edge->proto == CATP_KENWOOD);
    CHECK(edge->bands[0].low_hz == 100000u && edge->bands[0].high_hz == 100001u);
    CHECK(edge->bands[1].low_hz == 1999999999u && edge->bands[1].high_hz == 2000000000u);
    CHECK(edge->bands[2].low_hz == 14074000u && edge->bands[2].high_hz == 14074001u);
    CHECK(radio_profile_freq_ok(edge, 100000u) && radio_profile_freq_ok(edge, 2000000000u));
    CHECK(!radio_profile_freq_ok(edge, 99999u) && !radio_profile_freq_ok(edge, 2000000001u));
    unsigned g = radio_profiles_generation();

    // no trailing newline on the last line
    const char *bare = "profile bare\nname = Bare\nproto = kenwood\nband = 14-14.35";
    CHECK(radio_profiles_apply_file(bare, (int)strlen(bare), er, 8, &n));
    CHECK(n == 1 && radio_profiles_find_id("bare") != NULL && radio_profiles_generation() == g + 1);

    // bad files are rejected whole; the previous state and generation stay
    radio_profiles_init();
    CHECK(radio_profiles_apply_file(bands, (int)strlen(bands), er, 8, &n));

    rp_bad("profile x\n name = X\n proto = civ\n speed = 5\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = icom\n band = 14-14.35\n", 3);
    rp_bad("profile x\n name = X\n proto = civ\n caps = ssb, wif\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n caps = ssb,\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n civ = 0x00\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n civ = 0xE0\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n civ = 0xZZ\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = kenwood\n civ = 0x88\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n max_w = 65536\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n max_w = -1\n band = 14-14.35\n", 4);
    rp_bad("profile x\n name =\n proto = civ\n band = 14-14.35\n", 2);
    rp_bad("profile x\n name = X\n name = Y\n proto = civ\n band = 14-14.35\n", 3);
    rp_bad("profile x\n name = X\n proto = civ\n band = 14-14\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = 14-15-16\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = 14\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = 15-14\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = 0.09-1\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = 1-2000.001\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = 14.0000001-15\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = abc-def\n", 4);
    rp_bad("profile x\n name = X\n proto = civ\n band = any\n band = 14-14.35\n", 5);
    rp_bad("profile x\n name = X\n proto = civ\n band = 14-14.35\n band = any\n", 5);
    rp_bad("profile x\n name = X\n proto = civ\n band = any\n band = any\n", 5);
    rp_bad("profile x\n name = X\n proto = civ\n garbage\n band = 14-14.35\n", 4);
    rp_bad("name = X\nprofile x\n name = X\n proto = civ\n band = 14-14.35\n", 1);
    rp_bad("profile g90\n name = G90\n proto = civ\n", 1);      // replacement needs its own bands
    rp_bad("profile G90\n name = X\n proto = civ\n band = 14-14.35\n", 1);
    rp_bad("profile abcdefghijkl\n name = X\n proto = civ\n band = 14-14.35\n", 1);
    rp_bad("profile x\n name = X\n proto = civ\n band = 14-14.35\nprofile x\n name = Y\n proto = civ\n band = 14-14.35\n", 5);

    char longname[80];
    memset(longname, 'x', 64);
    longname[64] = 0;
    char lf[512];
    snprintf(lf, sizeof(lf), "profile x\n name = %s\n proto = civ\n band = 14-14.35\n", longname);
    rp_bad(lf, 2);
    char longline[100];
    memset(longline, 'x', 90);
    longline[90] = 0;
    snprintf(lf, sizeof(lf), "profile x\n name = X\n proto = civ\n band = %s\n", longline);
    rp_bad(lf, 4);

    char many[1024] = "";
    for (int i = 0; i < 9; i++) {
        char blk[96];
        snprintf(blk, sizeof(blk), "profile p%d\nname = P%d\nproto = kenwood\nband = 14-14.35\n", i, i);
        strcat(many, blk);
    }
    rp_bad(many, 33);

    char nb[1024] = "profile b\nname = B\nproto = kenwood\n";
    for (int i = 0; i < 17; i++) strcat(nb, "band = 14-14.35\n");
    rp_bad(nb, 20);

    // file over the size limit
    char big[RP_FILE_MAX + 2];
    memset(big, '#', sizeof(big));
    CHECK(!radio_profiles_apply_file(big, RP_FILE_MAX + 1, er, 8, &n));
    CHECK(n == 1 && er[0].line == 0);

    // error list capped at max_errors; *count still gives the total
    rp_error_t one[1];
    int total = 0;
    const char *twobad = "profile x\nband = 14-14.35\n";
    CHECK(!radio_profiles_apply_file(twobad, (int)strlen(twobad), one, 1, &total));
    CHECK(total == 2 && one[0].line == 1 && strstr(one[0].message, "missing name") != NULL);
    CHECK(!radio_profiles_apply_file(twobad, (int)strlen(twobad), NULL, 0, NULL));

    // previous override is still active after all the rejected files
    const radio_profile_t *still = radio_profiles_find_id("edges");
    CHECK(still != NULL && still->nbands == 3 && radio_profiles_generation() == 1);
    CHECK(radio_profiles_text(text, sizeof(text)) == (int)strlen(bands) && strcmp(text, bands) == 0);

    // empty and comment-only files are valid: no overrides
    CHECK(radio_profiles_apply_file("", 0, er, 8, &n));
    CHECK(n == 0 && radio_profiles_count() == RP_BUILTIN_COUNT && radio_profiles_find_id("edges") == NULL);
    CHECK(radio_profiles_generation() == 2 && radio_profiles_text(text, sizeof(text)) == 0 && text[0] == 0);
    CHECK(radio_profiles_apply_file("# only a comment\n", 17, er, 8, &n));
    CHECK(n == 0 && radio_profiles_generation() == 3);
    CHECK(radio_profiles_text(text, sizeof(text)) == 17 && strcmp(text, "# only a comment\n") == 0);
    CHECK(radio_profiles_clear() && radio_profiles_generation() == 4 && radio_profiles_text(text, sizeof(text)) == 0);
    CHECK(radio_profiles_clear() && radio_profiles_generation() == 4);   // nothing to remove

    // accepted limits: 8 profiles, 16 bands, 96-char line, 4096-byte file
    CHECK(RP_MAX_PROFILES == RP_BUILTIN_COUNT + RP_MAX_OVERRIDE);
    char eight[1024] = "";
    for (int i = 0; i < 8; i++) {
        char blk[96];
        snprintf(blk, sizeof(blk), "profile q%d\nname = Q%d\nproto = kenwood\nband = 14-14.35\n", i, i);
        strcat(eight, blk);
    }
    CHECK(radio_profiles_apply_file(eight, (int)strlen(eight), er, 8, &n));
    CHECK(n == 8 && radio_profiles_count() == RP_BUILTIN_COUNT + 8);

    char s16[1024] = "profile sixteen\nname = Sixteen\nproto = kenwood\n";
    for (int i = 0; i < 16; i++) strcat(s16, "band = 14-14.35\n");
    CHECK(radio_profiles_apply_file(s16, (int)strlen(s16), er, 8, &n));
    CHECK(n == 1 && radio_profiles_find_id("sixteen") != NULL && radio_profiles_find_id("sixteen")->nbands == 16);

    char l96[200];
    l96[0] = '#';
    memset(l96 + 1, 'x', 95);
    l96[96] = '\n';
    l96[97] = 0;
    char f96[512];
    snprintf(f96, sizeof(f96), "%sprofile lineok\nname = Line ok\nproto = kenwood\nband = 14-14.35\n", l96);
    CHECK(radio_profiles_apply_file(f96, (int)strlen(f96), er, 8, &n));
    CHECK(n == 1 && radio_profiles_find_id("lineok") != NULL);

    char l97[200];
    l97[0] = '#';
    memset(l97 + 1, 'x', 96);
    l97[97] = '\n';
    l97[98] = 0;
    char f97[512];
    snprintf(f97, sizeof(f97), "%sprofile linebad\nname = Line bad\nproto = kenwood\nband = 14-14.35\n", l97);
    rp_bad(f97, 1);

    static char exact[RP_FILE_MAX];
    memset(exact, '\n', sizeof(exact));
    CHECK(radio_profiles_apply_file(exact, RP_FILE_MAX, er, 8, &n));
    CHECK(n == 0 && radio_profiles_count() == RP_BUILTIN_COUNT);

    // text copy with small caps
    CHECK(radio_profiles_apply_file("# ab\n", 5, er, 8, &n));
    char t1[2] = { 'z', 'z' };
    CHECK(radio_profiles_text(t1, 1) == 5 && t1[0] == 0);
    CHECK(radio_profiles_text(NULL, 0) == 5 && radio_profiles_text(small, 0) == 5);

    // effective caps: power needs max_w > 0, even when the file has the flag
    const char *pow0 = "profile nopower\nname = No power\nproto = kenwood\ncaps = power, ssb\nmax_w = 0\nband = 14-14.35\n";
    CHECK(radio_profiles_apply_file(pow0, (int)strlen(pow0), er, 8, &n));
    const radio_profile_t *np = radio_profiles_find_id("nopower");
    CHECK(np != NULL && (np->caps & CATCAP_POWER) && !(radio_profile_caps(np) & CATCAP_POWER));
    CHECK(radio_profile_caps(NULL) == 0);

    radio_profiles_init();
    CHECK(radio_profiles_count() == RP_BUILTIN_COUNT && radio_profiles_generation() == 0);

    // storage starts not ready; save and clear report it without changing RAM
    rp_override_status_t st;
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_NOT_READY && st.count == 0 && st.nerrors == 0);
    const char *save_txt = "profile x\nname = X\nproto = kenwood\nband = 14-14.35\n";
    char serr[64] = "";
    int scount = -1;
    CHECK(!radio_profiles_save_file(save_txt, (int)strlen(save_txt), NULL, 0, &scount, serr, sizeof(serr)));
    CHECK(scount == 0 && strstr(serr, "storage is not ready") != NULL);
    CHECK(!radio_profiles_clear_file(serr, sizeof(serr)) && strstr(serr, "storage is not ready") != NULL);
    CHECK(radio_profiles_find_id("x") == NULL && radio_profiles_generation() == 0);

    // owned copies keep their own data when the active table changes
    radio_profiles_init();
    const radio_profile_t *orig = radio_profiles_find_id("g90");
    char old_label[RP_LABEL_MAX + 1];
    snprintf(old_label, sizeof(old_label), "%s", orig->label);
    int old_bands = orig->nbands;
    uint32_t old_low = orig->bands[0].low_hz;
    rp_profile_copy_t cp;
    CHECK(radio_profiles_copy_id("g90", &cp));
    CHECK(strcmp(cp.p.id, "g90") == 0 && strcmp(cp.p.label, old_label) == 0);
    CHECK(cp.p.label == cp.label && cp.p.bands == cp.bands && cp.p.nbands == old_bands);
    CHECK(cp.p.bands[0].low_hz == old_low && cp.p.builtin == true);
    unsigned cg = 99;
    CHECK(radio_profiles_copy_id_gen("g90", &cp, &cg) && cg == radio_profiles_generation());
    CHECK(!radio_profiles_copy_id_gen("nope", &cp, &cg) && cg == radio_profiles_generation());
    CHECK(radio_profiles_apply_file(good, (int)strlen(good), er, 8, &n));
    CHECK(strcmp(cp.p.label, old_label) == 0 && cp.p.nbands == old_bands && cp.p.bands[0].low_hz == old_low);
    CHECK(strcmp(radio_profiles_find_id("g90")->label, "Xiegu G90 (bench)") == 0);
    rp_profile_copy_t cp2;
    CHECK(!radio_profiles_copy_idx(-1, &cp2) && !radio_profiles_copy_idx(radio_profiles_count(), &cp2));
    CHECK(!radio_profiles_copy_id(NULL, &cp2) && !radio_profiles_copy_id("g90", NULL));
    CHECK(radio_profiles_copy_idx(0, &cp2) && strcmp(cp2.p.id, radio_profiles_get(0)->id) == 0);
}

int main(void)
{
    srand(1);
    test_ulaw(); test_link_dtmf(); test_dtmf(); test_ctcss(); test_cw(); test_resamp();
    test_hpf(); test_emph(); test_jitter(); test_iax(); test_cmd(); test_cmd_table(); test_totp(); test_ver();
    test_voice_phrase(); test_cat(); test_radio_profiles(); test_cat_probe(); test_cat_dtmf(); test_sched(); test_sched_say(); test_macro_split(); test_http_date();
    test_jb_arrival(); test_dash_act(); test_dash_dlog(); test_dash_health();
    printf(fails ? "%d FAILED\n" : "all host tests passed\n", fails);
    return fails ? 1 : 0;
}
