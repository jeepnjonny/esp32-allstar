// SPDX-License-Identifier: GPL-3.0-or-later
#include "cat_proto.h"
#include "radio_profiles.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

const char *const CAT_MODE_NAMES[CAT_MODE_COUNT] = { "", "LSB", "USB", "CW", "FM", "AM", "DIG" };

static const radio_profile_t OFF_PROFILE = { .label = "Off", .proto = CATP_NONE, .builtin = true };
const uint8_t CATOP_CAP[CATOP_COUNT] = {
    [CATOP_FREQ] = 0,
    [CATOP_MODE] = 0,
    [CATOP_SHIFT] = CATCAP_SHIFT,
    [CATOP_TONE_MODE] = CATCAP_TONE,
    [CATOP_TONE_HZ] = CATCAP_TONE,
    [CATOP_POWER] = CATCAP_POWER,
    [CATOP_MEM] = CATCAP_MEM,
    [CATOP_POWER_W] = CATCAP_POWER,
    [CATOP_TUNER] = CATCAP_TUNER,
    [CATOP_TUNE] = CATCAP_TUNER,
};

const uint16_t CAT_CTCSS[50] = {
    670,  693,  719,  744,  770,  797,  825,  854,  885,  915,  948,  974,  1000, 1035, 1072, 1109, 1148,
    1188, 1230, 1273, 1318, 1365, 1413, 1462, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799,
    1835, 1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541,
};

int cat_ctcss_index(uint32_t t)
{
    for (int i = 0; i < 50; i++)
        if (CAT_CTCSS[i] == t)
            return i;
    return -1;
}

// Kenwood FM radios leave 8 of the 50 tones out of their list
static int kenwood_tone_index(uint32_t t)
{
    static const uint16_t skip[] = { 1598, 1655, 1713, 1773, 1835, 1899, 1966, 1995 };
    int k = 0;
    for (int i = 0; i < 50; i++) {
        bool skipped = false;
        for (size_t s = 0; s < sizeof(skip) / sizeof(skip[0]); s++)
            if (CAT_CTCSS[i] == skip[s])
                skipped = true;
        if (skipped) {
            if (CAT_CTCSS[i] == t)
                return -1;
            continue;
        }
        if (CAT_CTCSS[i] == t)
            return k;
        k++;
    }
    return -1;
}

int cat_mode_by_name(const char *s)
{
    if (!s)
        return CAT_MODE_NONE;
    for (int i = 1; i < CAT_MODE_COUNT; i++)
        if (strcmp(CAT_MODE_NAMES[i], s) == 0)
            return i;
    return CAT_MODE_NONE;
}

void cat_ctx_init(cat_ctx_t *c, const struct radio_profile *p, int civ_addr)
{
    memset(c, 0, sizeof(*c));
    c->p = p ? p : &OFF_PROFILE;
    c->civ = civ_addr > 0 && civ_addr < 0xE0 ? (uint8_t)civ_addr : c->p->civ;
}

/* ---------- helpers ---------- */

static int put_str(uint8_t *out, int cap, const char *s)
{
    int n = (int)strlen(s);
    if (n > cap)
        return 0;
    memcpy(out, s, n);
    return n;
}

// big-endian BCD: digits of v, nbytes * 2 of them (Yaesu)
static void bcd_be(uint32_t v, uint8_t *out, int nbytes)
{
    for (int i = nbytes - 1; i >= 0; i--) {
        uint8_t lo = v % 10;
        v /= 10;
        uint8_t hi = v % 10;
        v /= 10;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
}

// little-endian BCD, least significant pair first (Icom frequencies)
static void bcd_le(uint32_t v, uint8_t *out, int nbytes)
{
    for (int i = 0; i < nbytes; i++) {
        uint8_t lo = v % 10;
        v /= 10;
        uint8_t hi = v % 10;
        v /= 10;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
}

static bool bcd_ok(uint8_t b)
{
    return (b >> 4) < 10 && (b & 15) < 10;
}

static bool from_bcd_be(const uint8_t *b, int n, uint32_t *v)
{
    uint32_t r = 0;
    for (int i = 0; i < n; i++) {
        if (!bcd_ok(b[i]))
            return false;
        r = r * 100 + (b[i] >> 4) * 10 + (b[i] & 15);
    }
    *v = r;
    return true;
}

static bool from_bcd_le(const uint8_t *b, int n, uint32_t *v)
{
    uint64_t r = 0;
    for (int i = n - 1; i >= 0; i--) {
        if (!bcd_ok(b[i]))
            return false;
        r = r * 100 + (b[i] >> 4) * 10 + (b[i] & 15);
    }
    if (r > 0xFFFFFFFFu)
        return false;
    *v = (uint32_t)r;
    return true;
}

static bool all_digits_n(const char *s, int n)
{
    for (int i = 0; i < n; i++)
        if (s[i] < '0' || s[i] > '9')
            return false;
    return true;
}

static int power_pct(int p)
{
    return p == CAT_PWR_LOW ? 10 : p == CAT_PWR_MED ? 50 : 100;
}

static int power_watts(const cat_ctx_t *c, int p)
{
    int w = c->p->max_w * power_pct(p) / 100;
    if (w >= 5)
        return w;
    return c->p->max_w < 5 ? c->p->max_w : 5;  // radios take 5 W at least; never above the profile's maximum
}

/* ---------- Icom CI-V ---------- */

#define CIV_CTRL 0xE0  // this controller's address

static int civ_frame(const cat_ctx_t *c, uint8_t *out, int cap, const uint8_t *body, int n)
{
    if (n + 5 > cap)
        return 0;
    out[0] = 0xFE;
    out[1] = 0xFE;
    out[2] = c->civ;
    out[3] = CIV_CTRL;
    memcpy(out + 4, body, n);
    out[4 + n] = 0xFD;
    return n + 5;
}

// Next whole frame at or after *pos. CI-V is one shared wire: our own
// frames come back as echo, and with "CI-V transceive" on the radio also
// sends changes to address 00 unasked.
static bool civ_next(const uint8_t *b, int n, int *pos, int *start, int *len)
{
    for (int i = *pos; i + 4 < n; i++) {
        if (b[i] != 0xFE || b[i + 1] != 0xFE)
            continue;
        int s = i;
        while (s + 1 < n && b[s + 1] == 0xFE && s + 2 < n && b[s + 2] == 0xFE)
            s++;  // extra preamble
        for (int j = s + 2; j < n; j++) {
            if (b[j] == 0xFD) {
                *start = s;
                *len = j - s + 1;
                *pos = j + 1;
                return true;
            }
            if (b[j] == 0xFE)
                break;  // a collision: start over at the next preamble
        }
    }
    return false;
}

// a frame from the radio to us (or broadcast)
static bool civ_from_radio(const cat_ctx_t *c, const uint8_t *f, int len)
{
    return len >= 6 && (f[2] == CIV_CTRL || f[2] == 0x00) && f[3] == c->civ;
}

static int civ_mode_code(int m)
{
    switch (m) {
    case CAT_LSB:
        return 0x00;
    case CAT_USB:
        return 0x01;
    case CAT_AM:
        return 0x02;
    case CAT_CW:
        return 0x03;
    case CAT_FM:
        return 0x05;
    default:
        return -1;
    }
}

static int civ_mode_from(uint8_t b)
{
    switch (b) {
    case 0x00:
        return CAT_LSB;
    case 0x01:
        return CAT_USB;
    case 0x02:
        return CAT_AM;
    case 0x03:
    case 0x07:
        return CAT_CW;
    case 0x04:
    case 0x08:
        return CAT_DIG;
    case 0x05:
    case 0x06:
        return CAT_FM;
    default:
        return CAT_MODE_NONE;
    }
}

// CI-V power on the radio's 0 to 255 scale. A power range (the G90: 255 steps from 1 to 20 W)
// puts its two ends at 0 and 255; every other profile scales 0 to max_w. The range rounds up,
// because the radio drops the fraction: 4.99 W would otherwise come back as 4 W.
static uint32_t power_raw(const struct radio_profile *p, uint32_t w)
{
    if (p->power_kind == RP_PWR_RANGE && p->power_n == 2 && p->power_w[1] > p->power_w[0]) {
        uint32_t lo = p->power_w[0], span = p->power_w[1] - lo;
        return w <= lo ? 0 : ((w - lo) * 255 + span - 1) / span;
    }
    return (w * 255 + p->max_w / 2) / p->max_w;
}

static uint32_t power_watts_from_raw(const struct radio_profile *p, uint32_t raw)
{
    if (p->power_kind == RP_PWR_RANGE && p->power_n == 2 && p->power_w[1] > p->power_w[0]) {
        uint32_t lo = p->power_w[0];
        return lo + (raw * (p->power_w[1] - lo) + 127) / 255;
    }
    uint32_t w = (raw * p->max_w + 127) / 255;
    return w ? w : 1;
}

static int civ_encode(const cat_ctx_t *c, int op, uint32_t v, int part, uint8_t *out, int cap)
{
    uint8_t b[8];
    switch (op) {
    case CATOP_FREQ:
        if (part)
            return 0;
        b[0] = 0x05;
        bcd_le(v, b + 1, 5);
        return civ_frame(c, out, cap, b, 6);
    case CATOP_MODE: {
        int m = civ_mode_code((int)v);
        if (m < 0)
            return -1;
        if (part)
            return 0;
        b[0] = 0x06;
        b[1] = (uint8_t)m;
        b[2] = 0x01;    // Xiegu NAKs a mode without the filter byte (checked on a G90)
        return civ_frame(c, out, cap, b, radio_profile_civ_filter(c->p) ? 3 : 2);
    }
    case CATOP_SHIFT:
        if (part)
            return 0;
        b[0] = 0x0F;
        b[1] = v == CAT_SHIFT_MINUS ? 0x11 : v == CAT_SHIFT_PLUS ? 0x12 : 0x10;
        return civ_frame(c, out, cap, b, 2);
    case CATOP_TONE_MODE:  // 16 42 repeater tone, 16 43 tone squelch
        if (part > 1)
            return 0;
        b[0] = 0x16;
        b[1] = part ? 0x43 : 0x42;
        b[2] = part ? v == CAT_TONE_TSQL : v == CAT_TONE_ENC;
        return civ_frame(c, out, cap, b, 3);
    case CATOP_TONE_HZ:  // 1B 00 repeater tone, 1B 01 tone squelch frequency
        if (cat_ctcss_index(v) < 0)
            return -1;
        if (part > 1)
            return 0;
        b[0] = 0x1B;
        b[1] = (uint8_t)part;
        bcd_be(v, b + 2, 3);
        return civ_frame(c, out, cap, b, 5);
    case CATOP_POWER:  // 14 0A: 0000 to 0255
        if (part)
            return 0;
        b[0] = 0x14;
        b[1] = 0x0A;
        bcd_be(v == CAT_PWR_LOW ? 25 : v == CAT_PWR_MED ? 128 : 255, b + 2, 2);
        return civ_frame(c, out, cap, b, 4);
    case CATOP_POWER_W:  // watts on the radio's 0 to 255 scale
        if (part)  // one frame; a second call must say "done", not "unsupported"
            return 0;
        if (!c->p->max_w || v < 1 || v > c->p->max_w)
            return -1;
        b[0] = 0x14;
        b[1] = 0x0A;
        bcd_be(power_raw(c->p, v), b + 2, 2);
        return civ_frame(c, out, cap, b, 4);
    case CATOP_TUNER:  // 1C 01 00 off, 01 on
    case CATOP_TUNE:   // 1C 01 02 start tuning
        if (part)
            return 0;
        b[0] = 0x1C;
        b[1] = 0x01;
        b[2] = op == CATOP_TUNE ? 0x02 : v ? 0x01 : 0x00;
        return civ_frame(c, out, cap, b, 3);
    case CATOP_MEM:  // 08 memory mode, then 08 nnnn the channel
        if (v > 9999)
            return -1;
        if (part > 1)
            return 0;
        b[0] = 0x08;
        if (!part)
            return civ_frame(c, out, cap, b, 1);
        bcd_be(v, b + 1, 2);
        return civ_frame(c, out, cap, b, 3);
    }
    return -1;
}

/* ---------- Kenwood ASCII (TS) ---------- */

static int kw_mode_code(int m)
{
    switch (m) {
    case CAT_LSB:
        return 1;
    case CAT_USB:
        return 2;
    case CAT_CW:
        return 3;
    case CAT_FM:
        return 4;
    case CAT_AM:
        return 5;
    default:
        return -1;
    }
}

static int kw_mode_from(char d)
{
    switch (d) {
    case '1':
        return CAT_LSB;
    case '2':
        return CAT_USB;
    case '3':
    case '7':
        return CAT_CW;
    case '4':
        return CAT_FM;
    case '5':
        return CAT_AM;
    case '6':
    case '9':
        return CAT_DIG;
    default:
        return CAT_MODE_NONE;
    }
}

static int kw_encode(const cat_ctx_t *c, int op, uint32_t v, int part, uint8_t *out, int cap)
{
    char s[24];
    switch (op) {
    case CATOP_FREQ:
        snprintf(s, sizeof(s), "FA%011lu;", (unsigned long)v);
        break;
    case CATOP_MODE: {
        int m = kw_mode_code((int)v);
        if (m < 0)
            return -1;
        snprintf(s, sizeof(s), "MD%d;", m);
        break;
    }
    case CATOP_POWER:
        snprintf(s, sizeof(s), "PC%03d;", power_watts(c, (int)v));
        break;
    case CATOP_POWER_W:
        if (v < 1 || v > 999)
            return -1;
        snprintf(s, sizeof(s), "PC%03lu;", (unsigned long)v);
        break;
    default:
        return -1;
    }
    return part ? 0 : put_str(out, cap, s);
}

/* ---------- Yaesu ASCII (FT-991A family) ---------- */

static char ya_mode_code(int m)
{
    switch (m) {
    case CAT_LSB:
        return '1';
    case CAT_USB:
        return '2';
    case CAT_CW:
        return '3';
    case CAT_FM:
        return '4';
    case CAT_AM:
        return '5';
    case CAT_DIG:
        return 'C';
    default:
        return 0;
    }
}

static int ya_mode_from(char d)
{
    switch (d) {
    case '1':
        return CAT_LSB;
    case '2':
        return CAT_USB;
    case '3':
    case '7':
        return CAT_CW;
    case '4':
    case 'B':
    case 'E':
        return CAT_FM;
    case '5':
    case 'D':
        return CAT_AM;
    case '6':
    case '8':
    case '9':
    case 'A':
    case 'C':
        return CAT_DIG;
    default:
        return CAT_MODE_NONE;
    }
}

static int ya_encode(const cat_ctx_t *c, int op, uint32_t v, int part, uint8_t *out, int cap)
{
    char s[24];
    switch (op) {
    case CATOP_FREQ:
        if (v > 999999999u)
            return -1;
        snprintf(s, sizeof(s), "FA%09lu;", (unsigned long)v);
        break;
    case CATOP_MODE: {
        char m = ya_mode_code((int)v);
        if (!m)
            return -1;
        snprintf(s, sizeof(s), "MD0%c;", m);
        break;
    }
    case CATOP_SHIFT:
        snprintf(s, sizeof(s), "OS0%d;", v == CAT_SHIFT_PLUS ? 1 : v == CAT_SHIFT_MINUS ? 2 : 0);
        break;
    case CATOP_TONE_MODE:
        snprintf(s, sizeof(s), "CT0%d;", v == CAT_TONE_TSQL ? 1 : v == CAT_TONE_ENC ? 2 : 0);
        break;
    case CATOP_TONE_HZ: {
        int i = cat_ctcss_index(v);
        if (i < 0)
            return -1;
        snprintf(s, sizeof(s), "CN0%03d;", i);
        break;
    }
    case CATOP_POWER:
        snprintf(s, sizeof(s), "PC%03d;", power_watts(c, (int)v));
        break;
    case CATOP_POWER_W:
        if (v < 1 || v > 999)
            return -1;
        snprintf(s, sizeof(s), "PC%03lu;", (unsigned long)v);
        break;
    case CATOP_MEM:
        if (v < 1 || v > 999)
            return -1;
        snprintf(s, sizeof(s), "MC%03lu;", (unsigned long)v);
        break;
    default:
        return -1;
    }
    return part ? 0 : put_str(out, cap, s);
}

/* ---------- Yaesu 5-byte (FT-817 / 857 / 897) ---------- */

static int y5_mode_code(int m)
{
    switch (m) {
    case CAT_LSB:
        return 0x00;
    case CAT_USB:
        return 0x01;
    case CAT_CW:
        return 0x02;
    case CAT_AM:
        return 0x04;
    case CAT_FM:
        return 0x08;
    case CAT_DIG:
        return 0x0A;
    default:
        return -1;
    }
}

static int y5_mode_from(uint8_t b)
{
    switch (b) {
    case 0x00:
        return CAT_LSB;
    case 0x01:
        return CAT_USB;
    case 0x02:
    case 0x03:
        return CAT_CW;
    case 0x04:
        return CAT_AM;
    case 0x06:
    case 0x08:
    case 0x88:
        return CAT_FM;
    case 0x0A:
    case 0x0C:
        return CAT_DIG;
    default:
        return CAT_MODE_NONE;
    }
}

static int y5_encode(const cat_ctx_t *c, int op, uint32_t v, int part, uint8_t *out, int cap)
{
    (void)c;
    uint8_t b[5] = { 0 };
    switch (op) {
    case CATOP_FREQ:
        if (v / 10 > 99999999u)
            return -1;
        bcd_be(v / 10, b, 4);
        b[4] = 0x01;  // 10 Hz steps
        break;
    case CATOP_MODE: {
        int m = y5_mode_code((int)v);
        if (m < 0)
            return -1;
        b[0] = (uint8_t)m;
        b[4] = 0x07;
        break;
    }
    case CATOP_SHIFT:
        b[0] = v == CAT_SHIFT_MINUS ? 0x09 : v == CAT_SHIFT_PLUS ? 0x49 : 0x89;
        b[4] = 0x09;
        break;
    case CATOP_TONE_MODE:
        b[0] = v == CAT_TONE_TSQL ? 0x2A : v == CAT_TONE_ENC ? 0x4A : 0x8A;
        b[4] = 0x0A;
        break;
    case CATOP_TONE_HZ:  // TX tone, then the same for RX, each 4 BCD digits in 0.1 Hz
        if (cat_ctcss_index(v) < 0)
            return -1;
        bcd_be(v, b, 2);
        bcd_be(v, b + 2, 2);
        b[4] = 0x0B;
        break;
    default:
        return -1;
    }
    if (part)
        return 0;
    if (cap < 5)
        return 0;
    memcpy(out, b, 5);
    return 5;
}

/* ---------- Kenwood FM (TM-D710 / TM-V71) ---------- */
// FO band,freq(10),step,shift,reverse,tone,ctcss,dcs,tone#,ctcss#,dcs#,offset(8),mode
enum {
    FO_BAND,
    FO_FREQ,
    FO_STEP,
    FO_SHIFT,
    FO_REV,
    FO_TONE,
    FO_CTCSS,
    FO_DCS,
    FO_TONE_N,
    FO_CTCSS_N,
    FO_DCS_N,
    FO_OFFSET,
    FO_MODE
};

static int kfm_line(const cat_ctx_t *c, char fo[CAT_FO_FIELDS][12], uint8_t *out, int cap)
{
    char s[96];
    int n = snprintf(s, sizeof(s), "FO ");
    for (int i = 0; i < CAT_FO_FIELDS; i++)
        n += snprintf(s + n, sizeof(s) - n, "%s%s", i ? "," : "", fo[i]);
    snprintf(s + n, sizeof(s) - n, "\r");
    (void)c;
    return put_str(out, cap, s);
}

static int kfm_encode(const cat_ctx_t *c, int op, uint32_t v, int part, uint8_t *out, int cap)
{
    char s[24];
    if (op == CATOP_POWER) {  // PC band,0 high / 1 medium / 2 low
        if (part)
            return 0;
        snprintf(s,
                 sizeof(s),
                 "PC %s,%d\r",
                 c->fo_valid ? c->fo[FO_BAND] : "0",
                 v == CAT_PWR_HIGH  ? 0
                 : v == CAT_PWR_MED ? 1
                                    : 2);
        return put_str(out, cap, s);
    }
    if (!c->fo_valid)
        return -1;  // cat.c polls first
    char fo[CAT_FO_FIELDS][12];
    memcpy(fo, c->fo, sizeof(fo));
    switch (op) {
    case CATOP_FREQ:
        snprintf(fo[FO_FREQ], 12, "%010lu", (unsigned long)v);
        break;
    case CATOP_MODE:
        if (v != CAT_FM && v != CAT_AM)
            return -1;
        snprintf(fo[FO_MODE], 12, "%d", v == CAT_AM ? 2 : 0);
        break;
    case CATOP_SHIFT:
        snprintf(fo[FO_SHIFT], 12, "%d", v == CAT_SHIFT_PLUS ? 1 : v == CAT_SHIFT_MINUS ? 2 : 0);
        break;
    case CATOP_TONE_MODE:
        strcpy(fo[FO_TONE], v == CAT_TONE_ENC ? "1" : "0");
        strcpy(fo[FO_CTCSS], v == CAT_TONE_TSQL ? "1" : "0");
        strcpy(fo[FO_DCS], "0");
        break;
    case CATOP_TONE_HZ: {
        int i = kenwood_tone_index(v);
        if (i < 0)
            return -1;
        snprintf(fo[FO_TONE_N], 12, "%02d", i);
        snprintf(fo[FO_CTCSS_N], 12, "%02d", i);
        break;
    }
    default:
        return -1;
    }
    return part ? 0 : kfm_line(c, fo, out, cap);
}

/* ---------- dispatch ---------- */

int cat_encode(const cat_ctx_t *c, int op, uint32_t val, int part, uint8_t *out, int cap)
{
    if (!c || !c->p || op < 0 || op >= CATOP_COUNT)
        return -1;
    if (CATOP_CAP[op] && !(radio_profile_caps(c->p) & CATOP_CAP[op]))
        return -1;
    if (op == CATOP_MODE && !radio_profile_mode_ok(c->p, (int)val))
        return -1;
    if (op == CATOP_FREQ && (val < 100000 || val > 2000000000u))
        return -1;
    switch (c->p->proto) {
    case CATP_KENWOOD:
        return kw_encode(c, op, val, part, out, cap);
    case CATP_KENWOOD_FM:
        return kfm_encode(c, op, val, part, out, cap);
    case CATP_YAESU:
        return ya_encode(c, op, val, part, out, cap);
    case CATP_YAESU5:
        return y5_encode(c, op, val, part, out, cap);
    case CATP_CIV:
        return c->civ ? civ_encode(c, op, val, part, out, cap) : -1;
    default:
        return -1;
    }
}

int cat_poll_query(const cat_ctx_t *c, int step, uint8_t *out, int cap)
{
    switch (c->p->proto) {
    case CATP_KENWOOD:
        return step == 0 ? put_str(out, cap, "FA;") : step == 1 ? put_str(out, cap, "MD;") : 0;
    case CATP_YAESU:
        return step == 0 ? put_str(out, cap, "FA;") : step == 1 ? put_str(out, cap, "MD0;") : 0;
    case CATP_KENWOOD_FM:
        return step == 0 ? put_str(out, cap, "FO 0\r") : 0;
    case CATP_YAESU5: {
        static const uint8_t q[5] = { 0, 0, 0, 0, 0x03 };
        if (step || cap < 5)
            return 0;
        memcpy(out, q, 5);
        return 5;
    }
    case CATP_CIV: {
        // frequency, mode, then the power setting and the tuner state where the profile has them
        static const struct { uint8_t b[2]; uint8_t n, cap; } Q[] = {
            { { 0x03 }, 1, 0 }, { { 0x04 }, 1, 0 },
            { { 0x14, 0x0A }, 2, CATCAP_POWER }, { { 0x1C, 0x01 }, 2, CATCAP_TUNER },
        };
        if (!c->civ)
            return 0;
        for (size_t i = 0; i < sizeof(Q) / sizeof(Q[0]); i++)
            if ((!Q[i].cap || (radio_profile_caps(c->p) & Q[i].cap)) && step-- == 0)
                return civ_frame(c, out, cap, Q[i].b, Q[i].n);
        return 0;
    }
    default:
        return 0;
    }
}

bool cat_reply_done(const cat_ctx_t *c, const uint8_t *b, int n)
{
    if (n <= 0)
        return false;
    switch (c->p->proto) {
    case CATP_KENWOOD:
    case CATP_YAESU:
        return b[n - 1] == ';';
    case CATP_KENWOOD_FM:
        return b[n - 1] == '\r';
    case CATP_YAESU5:
        return n >= 5;
    case CATP_CIV: {
        int pos = 0, s, l;
        while (civ_next(b, n, &pos, &s, &l))
            if (civ_from_radio(c, b + s, l) && b[s + 2] == CIV_CTRL)
                return true;
        return false;
    }
    default:
        return true;
    }
}

bool cat_set_replies(const cat_ctx_t *c)
{
    return c->p->proto == CATP_CIV || c->p->proto == CATP_KENWOOD_FM;
}

bool cat_set_ok(const cat_ctx_t *c, const uint8_t *b, int n)
{
    switch (c->p->proto) {
    case CATP_CIV: {
        int pos = 0, s, l;
        while (civ_next(b, n, &pos, &s, &l))
            if (civ_from_radio(c, b + s, l) && b[s + 2] == CIV_CTRL)
                return l == 6 && b[s + 4] == 0xFB;
        return false;
    }
    case CATP_KENWOOD_FM:
        return n >= 2 && b[0] != '?' && b[0] != 'N';
    default:
        return true;
    }
}

static bool kfm_parse(cat_ctx_t *c, const char *s, int n, cat_reading_t *r)
{
    if (n < 4 || memcmp(s, "FO ", 3) != 0)
        return false;
    char fo[CAT_FO_FIELDS][12];
    int f = 0, k = 0;
    for (int i = 3; i < n && s[i] != '\r'; i++) {
        if (s[i] == ',') {
            fo[f][k] = 0;
            if (++f >= CAT_FO_FIELDS)
                return false;
            k = 0;
        } else {
            if (k >= 11)
                return false;
            fo[f][k++] = s[i];
        }
    }
    fo[f][k] = 0;
    if (f != CAT_FO_FIELDS - 1 || strlen(fo[FO_FREQ]) != 10 || !all_digits_n(fo[FO_FREQ], 10))
        return false;
    memcpy(c->fo, fo, sizeof(fo));
    c->fo_valid = true;
    r->freq_hz = (uint32_t)strtoul(fo[FO_FREQ], NULL, 10);
    r->mode = fo[FO_MODE][0] == '2' ? CAT_AM : CAT_FM;
    return true;
}

bool cat_parse(cat_ctx_t *c, const uint8_t *b, int n, cat_reading_t *r)
{
    bool got = false;
    switch (c->p->proto) {
    case CATP_KENWOOD:
    case CATP_YAESU: {
        int fdig = c->p->proto == CATP_KENWOOD ? 11 : 9;
        const char *s = (const char *)b;
        for (int i = 0; i < n;) {
            int e = i;
            while (e < n && s[e] != ';')
                e++;
            if (e >= n)
                break;
            int len = e - i;
            if (len == 2 + fdig && s[i] == 'F' && s[i + 1] == 'A' && all_digits_n(s + i + 2, fdig)) {
                char t[12];
                memcpy(t, s + i + 2, fdig);
                t[fdig] = 0;
                r->freq_hz = (uint32_t)strtoul(t, NULL, 10);
                got = true;
            } else if (c->p->proto == CATP_KENWOOD && len == 3 && s[i] == 'M' && s[i + 1] == 'D') {
                r->mode = kw_mode_from(s[i + 2]);
                got = true;
            } else if (c->p->proto == CATP_YAESU && len == 4 && s[i] == 'M' && s[i + 1] == 'D' && s[i + 2] == '0') {
                r->mode = ya_mode_from(s[i + 3]);
                got = true;
            }
            i = e + 1;
        }
        return got;
    }
    case CATP_KENWOOD_FM:
        return kfm_parse(c, (const char *)b, n, r);
    case CATP_YAESU5: {
        uint32_t v;
        if (n < 5 || !from_bcd_be(b, 4, &v))
            return false;
        r->freq_hz = v * 10;
        r->mode = y5_mode_from(b[4]);
        return true;
    }
    case CATP_CIV: {
        int pos = 0, s, l;
        while (civ_next(b, n, &pos, &s, &l)) {
            const uint8_t *f = b + s;
            if (!civ_from_radio(c, f, l))
                continue;
            uint8_t cmd = f[4];
            int dn = l - 6;  // data bytes after the command
            uint32_t v;
            if ((cmd == 0x03 || cmd == 0x00) && (dn == 4 || dn == 5) && from_bcd_le(f + 5, dn, &v)) {
                r->freq_hz = v;
                got = true;
            } else if ((cmd == 0x04 || cmd == 0x01) && dn >= 1) {
                r->mode = civ_mode_from(f[5]);
                got = true;
            } else if (cmd == 0x14 && (dn == 2 || dn == 3) && f[5] == 0x0A && c->p->max_w &&
                       from_bcd_be(f + 6, dn - 1, &v) && v <= 255) {
                // the G90 sends a value under 100 as one byte (53, not 00 53)
                r->power_w = (uint16_t)power_watts_from_raw(c->p, v);
                got = true;
            } else if (cmd == 0x1C && dn == 2 && f[5] == 0x01 && f[6] <= 2) {
                r->tuner = (uint8_t)(f[6] + 1);  // 00 off, 01 on, 02 tuning
                got = true;
            }
        }
        return got;
    }
    default:
        return false;
    }
}

/* ---------- DTMF arguments ---------- */

bool cat_parse_dtmf_freq(const char *s, uint32_t *hz, int *shift)
{
    char mhz[6], frac[8];
    int a = 0, b = 0;
    *shift = -1;
    while (*s >= '0' && *s <= '9') {
        if (a >= 4)
            return false;
        mhz[a++] = *s++;
    }
    mhz[a] = 0;
    if (!a || *s != '*')
        return false;
    s++;
    while (*s >= '0' && *s <= '9') {
        if (b >= 6)
            return false;
        frac[b++] = *s++;
    }
    if (!b)
        return false;
    while (b < 6)
        frac[b++] = '0';
    frac[6] = 0;
    if (*s == '*') {
        s++;
        if (*s < '1' || *s > '3' || s[1])
            return false;
        *shift = *s == '1' ? CAT_SHIFT_MINUS : *s == '2' ? CAT_SHIFT_SIMPLEX : CAT_SHIFT_PLUS;
    } else if (*s) {
        return false;
    }
    uint32_t v = (uint32_t)atoi(mhz) * 1000000u + (uint32_t)atoi(frac);
    if (v < 100000)
        return false;
    *hz = v;
    return true;
}

bool cat_parse_dtmf_tone(const char *s, uint32_t *tenths)
{
    const char *star = strchr(s, '*');
    for (const char *p = s; *p; p++)
        if ((*p < '0' || *p > '9') && p != star)
            return false;
    if (!*s)
        return false;
    uint32_t t;
    if (star) {
        if (star == s || !star[1] || star[2] || strchr(star + 1, '*'))
            return false;
        t = (uint32_t)atoi(s) * 10 + (uint32_t)(star[1] - '0');
    } else {
        uint32_t v = (uint32_t)atoi(s);
        t = cat_ctcss_index(v * 10) >= 0 ? v * 10 : v;
    }
    if (cat_ctcss_index(t) < 0)
        return false;
    *tenths = t;
    return true;
}

int cat_dtmf_mode(const char *s)
{
    if (!s[0] || s[1])
        return CAT_MODE_NONE;
    switch (s[0]) {
    case '1':
        return CAT_FM;
    case '2':
        return CAT_USB;
    case '3':
        return CAT_LSB;
    case '4':
        return CAT_AM;
    case '5':
        return CAT_CW;
    case '6':
        return CAT_DIG;
    default:
        return CAT_MODE_NONE;
    }
}

/* ---------- radio detection probes ---------- */

// The FT-817 family reads any 5 bytes as a command, so every probe is sent
// as 5-byte frames whose last byte is none of these.
static const uint8_t Y5_OPS[] = {
    0x00, 0x01, 0x02, 0x03, 0x05, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0F, 0x10, 0x80, 0x81,
    0x82, 0x85, 0x88, 0x8F, 0xA7, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xE7, 0xF5, 0xF7, 0xF9,
};

bool cat_probe_yaesu_safe(const uint8_t *b, int n)
{
    if (n <= 0 || n % 5)
        return false;
    for (int i = 4; i < n; i += 5)
        for (size_t k = 0; k < sizeof(Y5_OPS); k++)
            if (b[i] == Y5_OPS[k])
                return false;
    return true;
}

static int put_bytes(uint8_t *out, int cap, const uint8_t *b, int n)
{
    if (n > cap)
        return 0;
    memcpy(out, b, n);
    return n;
}

int cat_probe_frame(int probe, uint8_t civ, uint8_t *out, int cap)
{
    switch (probe) {
    case CATPR_Y5: {  // read frequency and mode
        static const uint8_t q[5] = { 0, 0, 0, 0, 0x03 };
        return put_bytes(out, cap, q, 5);
    }
    case CATPR_Y5_PTT_OFF: {
        static const uint8_t q[5] = { 0, 0, 0, 0, 0x88 };
        return put_bytes(out, cap, q, 5);
    }
    case CATPR_ID:  // Kenwood HF and newer Yaesu; the empty ";" commands pad it
        return put_str(out, cap, ";;ID;");
    case CATPR_ID_CR:  // Kenwood TM-D710 / TM-V71
        return put_str(out, cap, "\r\rID\r");
    case CATPR_CIV: {  // read transceiver ID, padded with spare end-of-message bytes
        const uint8_t q[10] = { 0xFE, 0xFE, civ, CIV_CTRL, 0x19, 0x00, 0xFD, 0xFD, 0xFD, 0xFD };
        return put_bytes(out, cap, q, 10);
    }
    default:
        return 0;
    }
}

static void copy_id_out(const char *id, char *out, int cap)
{
    if (!out || cap <= 0)
        return;
    if (!id) {
        out[0] = 0;
        return;
    }
    size_t n = strlen(id);
    if (n > (size_t)cap - 1)
        n = (size_t)cap - 1;
    memcpy(out, id, n);
    out[n] = 0;
}

// First active profile with this protocol family, as a Detect suggestion.
static void suggest_profile(uint8_t proto, char *out, int cap)
{
    if (out && cap > 0)
        out[0] = 0;
    if (!out || cap <= 0)
        return;
    int n = radio_profiles_count();
    for (int i = 0; i < n; i++) {
        rp_profile_copy_t c;
        if (!radio_profiles_copy_idx(i, &c))
            continue;
        if (c.p.proto == proto) {
            copy_id_out(c.p.id, out, cap);
            return;
        }
    }
}

// Profile for a CI-V address: the Icom with that default address. A Xiegu
// answers as the Icom it imitates (G90 = IC-7100); it is never guessed.
static void suggest_civ(uint8_t a, char *out, int cap)
{
    if (out && cap > 0)
        out[0] = 0;
    if (!out || cap <= 0)
        return;
    int n = radio_profiles_count();
    for (int i = 0; i < n; i++) {
        rp_profile_copy_t c;
        if (!radio_profiles_copy_idx(i, &c))
            continue;
        if (c.p.proto == CATP_CIV && c.p.civ == a) {
            copy_id_out(c.p.id, out, cap);
            return;
        }
    }
    rp_profile_copy_t c;
    if (radio_profiles_copy_id("ic_other", &c))
        copy_id_out(c.p.id, out, cap);
}

// "ID" followed by digits up to ';': the number of digits, or 0
static int id_digits(const uint8_t *b, int n, char *num, int numcap)
{
    for (int i = 0; i + 2 < n; i++) {
        if (b[i] != 'I' || b[i + 1] != 'D')
            continue;
        int j = i + 2, d = 0;
        while (j < n && b[j] >= '0' && b[j] <= '9') {
            if (d + 1 < numcap)
                num[d] = (char)b[j];
            d++;
            j++;
        }
        if (d >= 3 && j < n && b[j] == ';') {
            num[d < numcap ? d : numcap - 1] = 0;
            return d;
        }
    }
    return 0;
}

static bool has_text(const uint8_t *b, int n, const char *t)
{
    int k = (int)strlen(t);
    for (int i = 0; i + k <= n; i++)
        if (memcmp(b + i, t, k) == 0)
            return true;
    return false;
}

int cat_probe_match(int probe, const uint8_t *b, int n, uint8_t *civ, char *profile_id, int profile_cap)
{
    if (profile_id && profile_cap > 0)
        profile_id[0] = 0;
    char num[8];
    switch (probe) {
    case CATPR_Y5: {
        if (n < 5)
            return CATP_NONE;
        // a 5-byte FT-817 family answer: 8 BCD digits of 10 Hz, then the mode
        static const uint8_t modes[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x06, 0x08, 0x0A, 0x0C, 0x82, 0x88, 0x8A };
        uint32_t f;
        if (!from_bcd_be(b, 4, &f) || f < 10000 || f > 50000000)
            return CATP_NONE;  // 100 kHz to 500 MHz
        for (size_t i = 0; i < sizeof(modes); i++)
            if (b[4] == modes[i]) {
                if (profile_id && profile_cap > 0)
                    suggest_profile(CATP_YAESU5, profile_id, profile_cap);
                return CATP_YAESU5;
            }
        return CATP_NONE;
    }
    case CATPR_ID: {
        int d = id_digits(b, n, num, sizeof(num));
        if (d == 3) {  // Kenwood HF: ID019 TS-2000, ID020 TS-480, ID021/023 TS-590, ID024 TS-890
            if (profile_id && profile_cap > 0)
                suggest_profile(CATP_KENWOOD, profile_id, profile_cap);
            return CATP_KENWOOD;
        }
        if (d == 4) {  // Yaesu: ID0670 FT-991A, ID0761 FTDX10, ID0650 FT-891, ID0800 FT-710
            if (profile_id && profile_cap > 0)
                suggest_profile(CATP_YAESU, profile_id, profile_cap);
            return CATP_YAESU;
        }
        return CATP_NONE;
    }
    case CATPR_ID_CR:
        if (has_text(b, n, "TM-D710") || has_text(b, n, "TM-V71")) {
            if (profile_id && profile_cap > 0)
                suggest_profile(CATP_KENWOOD_FM, profile_id, profile_cap);
            return CATP_KENWOOD_FM;
        }
        return CATP_NONE;
    case CATPR_CIV: {
        int pos = 0, st, len;
        while (civ_next(b, n, &pos, &st, &len)) {
            const uint8_t *f = b + st;
            if (len < 6 || f[2] != CIV_CTRL)
                continue;                        // our own echo, or to someone else
            if (f[4] == 0x19 || f[4] == 0xFA) {  // its ID, or "not supported" from an older radio
                uint8_t a = (f[4] == 0x19 && len >= 8) ? f[6] : f[3];
                if (civ)
                    *civ = f[3];
                if (profile_id && profile_cap > 0)
                    suggest_civ(a, profile_id, profile_cap);
                return CATP_CIV;
            }
        }
        return CATP_NONE;
    }
    default:
        return CATP_NONE;
    }
}
