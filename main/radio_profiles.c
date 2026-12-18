// SPDX-License-Identifier: GPL-3.0-or-later
#include "radio_profiles.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------- built-in table ---------- */

#define B(lo, hi)  { (uint32_t)(lo), (uint32_t)(hi) }
#define NB(a)      ((uint8_t)(sizeof(a) / sizeof((a)[0])))

// ITU region 2 HF segments (160 m to 10 m), without 60 m
#define HF_US_LOW  B(1800000, 2000000), B(3500000, 4000000)
#define HF_US_HIGH B(7000000, 7300000), B(10100000, 10150000), B(14000000, 14350000),  \
                   B(18068000, 18168000), B(21000000, 21450000), B(24890000, 24990000), \
                   B(28000000, 29700000)
#define M60_R2     B(5351500, 5366500)

#define CAPS_KFM  (CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER)
#define CAPS_KHF  (CATCAP_SSB | CATCAP_POWER)
#define CAPS_YA   (CATCAP_SSB | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER | CATCAP_MEM | CATCAP_DIG)
#define CAPS_Y5   (CATCAP_SSB | CATCAP_SHIFT | CATCAP_TONE | CATCAP_DIG)
#define CAPS_CIV  (CATCAP_SSB | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER | CATCAP_MEM)
#define CAPS_XG   (CATCAP_SSB | CATCAP_MEM)

static const rp_band_t B_KW_TS[] = {
    HF_US_LOW, B(5250000, 5450000), HF_US_HIGH, B(50000000, 52000000),
};
static const rp_band_t B_HF_6_2_70[] = {
    HF_US_LOW, HF_US_HIGH, B(50000000, 54000000), B(144000000, 148000000), B(430000000, 450000000),
};
static const rp_band_t B_TM[] = {
    B(144000000, 148000000), B(430000000, 450000000),
};
static const rp_band_t B_FT_818[] = {
    HF_US_LOW, M60_R2, HF_US_HIGH, B(50000000, 54000000), B(144000000, 148000000), B(430000000, 450000000),
};
static const rp_band_t B_HF_6[] = {
    HF_US_LOW, HF_US_HIGH, B(50000000, 54000000),
};
static const rp_band_t B_FT_710[] = {
    HF_US_LOW, HF_US_HIGH, B(50000000, 54000000), B(70000000, 70500000),
};
static const rp_band_t B_IC_7300[] = {
    HF_US_LOW, M60_R2, HF_US_HIGH, B(50000000, 54000000),
};
static const rp_band_t B_IC_705[] = {
    HF_US_LOW, B(5255000, 5405000), HF_US_HIGH, B(50000000, 54000000), B(144000000, 148000000),
    B(430000000, 450000000),
};
static const rp_band_t B_IC_7100[] = {
    HF_US_LOW, B(5255000, 5405000), HF_US_HIGH, B(50000000, 54000000), B(144000000, 148000000),
    B(430000000, 450000000), B(1240000000, 1320000000),
};
static const rp_band_t B_IC_9700[] = {
    B(144000000, 148000000), B(430000000, 450000000), B(1240000000, 1300000000),
};
static const rp_band_t B_G90[] = {
    HF_US_LOW, M60_R2, HF_US_HIGH,
};

// Bands follow docs/radio-profiles-plan.md section 6.2. 60 m on the FT-991A
// waits for a bench check (plan note), so it is not in the built-in table.
static const radio_profile_t RP_BUILTINS[RP_BUILTIN_COUNT] = {
    { "ts480", "Kenwood TS-480", B_KW_TS, NB(B_KW_TS), CATP_KENWOOD, 0x00, CAPS_KHF, 100, true },
    { "ts590", "Kenwood TS-590S/SG", B_KW_TS, NB(B_KW_TS), CATP_KENWOOD, 0x00, CAPS_KHF, 100, true },
    { "ts890", "Kenwood TS-890S", B_KW_TS, NB(B_KW_TS), CATP_KENWOOD, 0x00, CAPS_KHF, 100, true },
    { "ts2000", "Kenwood TS-2000", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_KENWOOD, 0x00, CAPS_KHF, 100, true },
    { "tmd710", "Kenwood TM-D710", B_TM, NB(B_TM), CATP_KENWOOD_FM, 0x00, CAPS_KFM, 50, true },
    { "tmv71", "Kenwood TM-V71", B_TM, NB(B_TM), CATP_KENWOOD_FM, 0x00, CAPS_KFM, 50, true },
    { "ft991a", "Yaesu FT-991A", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU, 0x00, CAPS_YA, 100, true },
    { "ft891", "Yaesu FT-891", B_HF_6, NB(B_HF_6), CATP_YAESU, 0x00, CAPS_YA, 100, true },
    { "ft710", "Yaesu FT-710", B_FT_710, NB(B_FT_710), CATP_YAESU, 0x00, CAPS_YA, 100, true },
    { "ftdx10", "Yaesu FTDX10", B_FT_710, NB(B_FT_710), CATP_YAESU, 0x00, CAPS_YA, 100, true },
    { "ft817", "Yaesu FT-817", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU5, 0x00, CAPS_Y5, 5, true },
    { "ft818", "Yaesu FT-818", B_FT_818, NB(B_FT_818), CATP_YAESU5, 0x00, CAPS_Y5, 5, true },
    { "ft857", "Yaesu FT-857", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU5, 0x00, CAPS_Y5, 100, true },
    { "ft897", "Yaesu FT-897", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU5, 0x00, CAPS_Y5, 100, true },
    { "ic7300", "Icom IC-7300", B_IC_7300, NB(B_IC_7300), CATP_CIV, 0x94, CAPS_CIV, 100, true },
    { "ic705", "Icom IC-705", B_IC_705, NB(B_IC_705), CATP_CIV, 0xA4, CAPS_CIV, 10, true },
    { "ic7100", "Icom IC-7100", B_IC_7100, NB(B_IC_7100), CATP_CIV, 0x88, CAPS_CIV, 100, true },
    { "ic9700", "Icom IC-9700", B_IC_9700, NB(B_IC_9700), CATP_CIV, 0xA2, CAPS_CIV, 100, true },
    { "ic706mkiig", "Icom IC-706MKIIG", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_CIV, 0x58, CAPS_CIV, 100, true },
    { "ic_other", "Icom, other", NULL, 0, CATP_CIV, 0x00, CAPS_CIV & ~CATCAP_POWER, 0, true },
    { "g90", "Xiegu G90", B_G90, NB(B_G90), CATP_CIV, 0x88, CAPS_XG, 20, true },
    { "x6100", "Xiegu X6100", B_HF_6, NB(B_HF_6), CATP_CIV, 0x88, CAPS_XG, 10, true },
    { "x108g", "Xiegu X108G", B_HF_6, NB(B_HF_6), CATP_CIV, 0x88, CAPS_XG, 20, true },
};

#undef B
#undef NB
#undef HF_US_LOW
#undef HF_US_HIGH
#undef M60_R2
#undef CAPS_KFM
#undef CAPS_KHF
#undef CAPS_YA
#undef CAPS_Y5
#undef CAPS_CIV
#undef CAPS_XG

/* ---------- active state ---------- */

typedef struct {
    radio_profile_t p[RP_MAX_OVERRIDE];
    rp_band_t bands[RP_MAX_OVERRIDE][RP_MAX_BANDS];
    char labels[RP_MAX_OVERRIDE][RP_LABEL_MAX + 1];
    int count;
} rp_override_t;

static rp_override_t s_ov[2];
static rp_override_t *s_active = &s_ov[0];
static rp_override_t *s_spare = &s_ov[1];
static char s_text[RP_FILE_MAX + 1];
static int s_text_len;
static unsigned s_gen;

void radio_profiles_init(void)
{
    memset(s_ov, 0, sizeof(s_ov));
    s_active = &s_ov[0];
    s_spare = &s_ov[1];
    s_text[0] = 0;
    s_text_len = 0;
    s_gen = 0;
}

static const radio_profile_t *override_find(const char *id)
{
    for (int i = 0; i < s_active->count; i++)
        if (strcmp(s_active->p[i].id, id) == 0)
            return &s_active->p[i];
    return NULL;
}

static bool builtin_id(const char *id)
{
    for (int i = 0; i < RP_BUILTIN_COUNT; i++)
        if (strcmp(RP_BUILTINS[i].id, id) == 0)
            return true;
    return false;
}

int radio_profiles_count(void)
{
    int n = RP_BUILTIN_COUNT;
    for (int i = 0; i < s_active->count; i++)
        if (!builtin_id(s_active->p[i].id))
            n++;
    return n;
}

const radio_profile_t *radio_profiles_get(int idx)
{
    if (idx < 0)
        return NULL;
    if (idx < RP_BUILTIN_COUNT) {
        const radio_profile_t *b = &RP_BUILTINS[idx];
        const radio_profile_t *o = override_find(b->id);
        return o ? o : b;
    }
    int k = idx - RP_BUILTIN_COUNT;
    for (int i = 0; i < s_active->count; i++) {
        if (builtin_id(s_active->p[i].id))
            continue;
        if (k-- == 0)
            return &s_active->p[i];
    }
    return NULL;
}

const radio_profile_t *radio_profiles_find_id(const char *id)
{
    if (!id)
        return NULL;
    const radio_profile_t *o = override_find(id);
    if (o)
        return o;
    for (int i = 0; i < RP_BUILTIN_COUNT; i++)
        if (strcmp(RP_BUILTINS[i].id, id) == 0)
            return &RP_BUILTINS[i];
    return NULL;
}

int radio_profiles_find_civ(uint8_t civ)
{
    if (!civ)
        return -1;
    int n = radio_profiles_count();
    for (int i = 0; i < n; i++) {
        const radio_profile_t *p = radio_profiles_get(i);
        if (p && p->proto == CATP_CIV && p->civ == civ)
            return i;
    }
    return -1;
}

bool radio_profile_freq_ok(const radio_profile_t *p, uint32_t hz)
{
    if (!p)
        return false;
    if (p->nbands == 0)
        return true;
    for (int i = 0; i < p->nbands; i++)
        if (hz >= p->bands[i].low_hz && hz <= p->bands[i].high_hz)
            return true;
    return false;
}

bool radio_profile_mode_ok(const radio_profile_t *p, int mode)
{
    if (!p)
        return false;
    switch (mode) {
    case CAT_LSB:
    case CAT_USB:
    case CAT_CW:
        return (p->caps & CATCAP_SSB) != 0;
    case CAT_DIG:
        return (p->caps & CATCAP_DIG) != 0;
    case CAT_FM:
    case CAT_AM:
        return true;
    default:
        return false;
    }
}

uint8_t radio_profile_caps(const radio_profile_t *p)
{
    if (!p)
        return 0;
    return p->max_w == 0 ? (uint8_t)(p->caps & ~CATCAP_POWER) : p->caps;
}

bool radio_profile_civ_filter(const radio_profile_t *p)
{
    if (!p)
        return false;
    return strcmp(p->id, "g90") == 0 || strcmp(p->id, "x6100") == 0 || strcmp(p->id, "x108g") == 0 ||
           (p->label && strncmp(p->label, "Xiegu", 5) == 0);
}

unsigned radio_profiles_generation(void)
{
    return s_gen;
}

int radio_profiles_text(char *out, int cap)
{
    if (out && cap > 0) {
        int n = s_text_len < cap - 1 ? s_text_len : cap - 1;
        memcpy(out, s_text, (size_t)n);
        out[n] = 0;
    }
    return s_text_len;
}

bool radio_profiles_clear(void)
{
    if (s_active->count > 0 || s_text_len > 0) {
        memset(s_active, 0, sizeof(*s_active));
        s_text[0] = 0;
        s_text_len = 0;
        s_gen++;
    }
    return true;
}

/* ---------- override file parser ---------- */

typedef struct {
    const char *s;
    int n;
} rp_span_t;

typedef struct {
    rp_error_t *errors;
    int max;
    int n;
} rp_errs_t;

static void add_error(rp_errs_t *e, int line, const char *fmt, ...)
{
    if (e->errors && e->n < e->max) {
        rp_error_t *er = &e->errors[e->n];
        er->line = line;
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(er->message, sizeof(er->message), fmt, ap);
        va_end(ap);
    }
    e->n++;
}

static void rp_trim(rp_span_t *sp)
{
    while (sp->n > 0 && (sp->s[0] == ' ' || sp->s[0] == '\t')) {
        sp->s++;
        sp->n--;
    }
    while (sp->n > 0 && (sp->s[sp->n - 1] == ' ' || sp->s[sp->n - 1] == '\t'))
        sp->n--;
}

static bool rp_eq(rp_span_t sp, const char *s)
{
    int n = (int)strlen(s);
    return sp.n == n && memcmp(sp.s, s, (size_t)n) == 0;
}

// True when sp starts with the word w followed by a space, a tab, or nothing.
static bool rp_starts_word(rp_span_t sp, const char *w, rp_span_t *rest)
{
    int n = (int)strlen(w);
    if (sp.n < n || memcmp(sp.s, w, (size_t)n) != 0)
        return false;
    if (sp.n > n && sp.s[n] != ' ' && sp.s[n] != '\t')
        return false;
    rest->s = sp.s + n;
    rest->n = sp.n - n;
    rp_trim(rest);
    return true;
}

static void rp_copy_span(char *dst, int cap, rp_span_t sp)
{
    int n = sp.n < cap - 1 ? sp.n : cap - 1;
    if (n > 0)
        memcpy(dst, sp.s, (size_t)n);
    dst[n] = 0;
}

// Digits only, value <= max.
static bool rp_uint(rp_span_t sp, uint32_t max, uint32_t *out)
{
    if (sp.n == 0)
        return false;
    uint32_t v = 0;
    for (int i = 0; i < sp.n; i++) {
        if (sp.s[i] < '0' || sp.s[i] > '9')
            return false;
        uint32_t d = (uint32_t)(sp.s[i] - '0');
        if (v > max / 10 || (v == max / 10 && d > max % 10))
            return false;
        v = v * 10 + d;
    }
    *out = v;
    return true;
}

static bool rp_civ_value(rp_span_t sp, uint8_t *out)
{
    uint32_t v = 0;
    bool hex = false;
    if (sp.n >= 2 && sp.s[0] == '0' && (sp.s[1] == 'x' || sp.s[1] == 'X')) {
        hex = true;
        sp.s += 2;
        sp.n -= 2;
    } else if (sp.n >= 2 && (sp.s[sp.n - 1] == 'h' || sp.s[sp.n - 1] == 'H')) {
        hex = true;  // 88h, the same form as the Settings field
        sp.n--;
    }
    if (hex) {
        if (sp.n == 0)
            return false;
        for (int i = 0; i < sp.n; i++) {
            char c = sp.s[i];
            uint32_t d;
            if (c >= '0' && c <= '9')
                d = (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f')
                d = (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                d = (uint32_t)(c - 'A' + 10);
            else
                return false;
            if (v > (0xDFu - d) / 16)
                return false;
            v = v * 16 + d;
        }
    } else if (!rp_uint(sp, 0xDF, &v)) {
        return false;
    }
    if (v < 1 || v > 0xDF)
        return false;
    *out = (uint8_t)v;
    return true;
}

// MHz with up to 6 decimals, 0.1 to 2000 MHz. Integer arithmetic only.
static bool rp_mhz(rp_span_t sp, uint32_t *out)
{
    if (sp.n == 0)
        return false;
    int i = 0;
    uint64_t ip = 0;
    while (i < sp.n && sp.s[i] >= '0' && sp.s[i] <= '9') {
        ip = ip * 10 + (uint64_t)(sp.s[i] - '0');
        if (ip > 2000)
            return false;
        i++;
    }
    if (i == 0)
        return false;
    uint64_t frac = 0;
    int fd = 0;
    if (i < sp.n) {
        if (sp.s[i] != '.')
            return false;
        i++;
        while (i < sp.n && sp.s[i] >= '0' && sp.s[i] <= '9') {
            if (fd >= 6)
                return false;
            frac = frac * 10 + (uint64_t)(sp.s[i] - '0');
            fd++;
            i++;
        }
        if (fd == 0)
            return false;
    }
    if (i != sp.n)
        return false;
    while (fd < 6) {
        frac *= 10;
        fd++;
    }
    uint64_t hz = ip * 1000000u + frac;
    if (hz < 100000u || hz > 2000000000u)
        return false;
    *out = (uint32_t)hz;
    return true;
}

typedef struct {
    bool active;
    bool seen_name, seen_proto, seen_civ, seen_caps, seen_max_w;
    bool proto_valid, civ_valid;
    bool band_seen, band_any;
    int header_line, civ_line;
    int nb_lines;
    int idx;
} rp_block_t;

static void finish_block(rp_override_t *out, rp_block_t *b, rp_errs_t *e)
{
    if (!b->active)
        return;
    const radio_profile_t *p = &out->p[b->idx];
    if (!b->seen_name)
        add_error(e, b->header_line, "profile %s: missing name", p->id);
    if (!b->seen_proto)
        add_error(e, b->header_line, "profile %s: missing proto", p->id);
    else if (b->civ_valid && b->proto_valid && p->proto != CATP_CIV)
        add_error(e, b->civ_line, "civ is only for CI-V profiles");
    if (!b->band_seen)
        add_error(e, b->header_line, "profile %s: missing band", p->id);
    b->active = false;
}

bool radio_profiles_apply_file(const char *text, int len, rp_error_t *errors, int max_errors, int *count)
{
    rp_errs_t e = { errors, max_errors, 0 };
    if (count)
        *count = 0;
    if (len < 0 || (!text && len > 0)) {
        add_error(&e, 0, "no text");
        if (count)
            *count = e.n;
        return false;
    }
    if (len > RP_FILE_MAX) {
        add_error(&e, 0, "file is larger than %d bytes", RP_FILE_MAX);
        if (count)
            *count = e.n;
        return false;
    }

    rp_override_t *out = s_spare;
    memset(out, 0, sizeof(*out));
    rp_block_t b;
    memset(&b, 0, sizeof(b));
    bool skipping = false;
    int pos = 0, line_no = 0;
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        pos = 3;  // one UTF-8 BOM at the start

    while (pos < len) {
        line_no++;
        int start = pos;
        while (pos < len && text[pos] != '\n')
            pos++;
        int end = pos;
        if (pos < len)
            pos++;
        if (end > start && text[end - 1] == '\r')
            end--;
        if (end - start > RP_LINE_MAX) {
            add_error(&e, line_no, "line is longer than %d chars", RP_LINE_MAX);
            continue;
        }
        bool bad_char = false;
        for (int i = start; i < end; i++) {
            unsigned char c = (unsigned char)text[i];
            if ((c < 0x20 && c != '\t') || c == 0x7F) {
                bad_char = true;
                break;
            }
        }
        if (bad_char) {
            add_error(&e, line_no, "invalid character");
            continue;
        }
        rp_span_t ln = { text + start, end - start };
        rp_trim(&ln);
        if (ln.n == 0 || ln.s[0] == '#' || ln.s[0] == ';')
            continue;

        rp_span_t rest;
        if (rp_starts_word(ln, "profile", &rest)) {
            finish_block(out, &b, &e);
            skipping = false;
            if (rest.n == 0) {
                add_error(&e, line_no, "missing profile id");
                skipping = true;
                continue;
            }
            bool okid = rest.n <= RP_ID_MAX;
            for (int i = 0; okid && i < rest.n; i++) {
                char c = rest.s[i];
                if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
                    okid = false;
            }
            if (!okid) {
                char t[25];
                rp_copy_span(t, sizeof(t), rest);
                add_error(&e, line_no, "bad profile id '%s'", t);
                skipping = true;
                continue;
            }
            char idbuf[RP_ID_MAX + 1];
            memcpy(idbuf, rest.s, (size_t)rest.n);
            idbuf[rest.n] = 0;
            bool dup = false;
            for (int i = 0; i < out->count; i++)
                if (strcmp(out->p[i].id, idbuf) == 0)
                    dup = true;
            if (dup) {
                add_error(&e, line_no, "duplicate profile id '%s'", idbuf);
                skipping = true;
                continue;
            }
            if (out->count >= RP_MAX_OVERRIDE) {
                add_error(&e, line_no, "more than %d override profiles", RP_MAX_OVERRIDE);
                skipping = true;
                continue;
            }
            int idx = out->count++;
            radio_profile_t *p = &out->p[idx];
            memset(p, 0, sizeof(*p));
            memcpy(p->id, idbuf, (size_t)rest.n + 1);
            p->label = out->labels[idx];
            out->labels[idx][0] = 0;
            p->bands = out->bands[idx];
            p->builtin = false;
            memset(&b, 0, sizeof(b));
            b.active = true;
            b.header_line = line_no;
            b.idx = idx;
            continue;
        }
        if (skipping)
            continue;
        if (!b.active) {
            add_error(&e, line_no, "key outside a profile block");
            continue;
        }
        const char *eq = memchr(ln.s, '=', (size_t)ln.n);
        if (!eq) {
            add_error(&e, line_no, "expected key = value");
            continue;
        }
        rp_span_t key = { ln.s, (int)(eq - ln.s) };
        rp_span_t val = { eq + 1, (int)(ln.s + ln.n - (eq + 1)) };
        rp_trim(&key);
        rp_trim(&val);
        if (key.n == 0) {
            add_error(&e, line_no, "missing key");
            continue;
        }
        radio_profile_t *p = &out->p[b.idx];

        if (rp_eq(key, "name")) {
            if (b.seen_name) {
                add_error(&e, line_no, "duplicate key 'name'");
                continue;
            }
            b.seen_name = true;
            if (val.n == 0) {
                add_error(&e, line_no, "name is empty");
                continue;
            }
            if (val.n > RP_LABEL_MAX) {
                add_error(&e, line_no, "name is longer than %d chars", RP_LABEL_MAX);
                continue;
            }
            memcpy(out->labels[b.idx], val.s, (size_t)val.n);
            out->labels[b.idx][val.n] = 0;
        } else if (rp_eq(key, "proto")) {
            if (b.seen_proto) {
                add_error(&e, line_no, "duplicate key 'proto'");
                continue;
            }
            b.seen_proto = true;
            int pr = CATP_NONE;
            if (rp_eq(val, "kenwood"))
                pr = CATP_KENWOOD;
            else if (rp_eq(val, "kenwood_fm"))
                pr = CATP_KENWOOD_FM;
            else if (rp_eq(val, "yaesu"))
                pr = CATP_YAESU;
            else if (rp_eq(val, "yaesu5"))
                pr = CATP_YAESU5;
            else if (rp_eq(val, "civ"))
                pr = CATP_CIV;
            if (pr == CATP_NONE) {
                char t[17];
                rp_copy_span(t, sizeof(t), val);
                add_error(&e, line_no, "bad proto '%s'", t);
                continue;
            }
            p->proto = (uint8_t)pr;
            b.proto_valid = true;
        } else if (rp_eq(key, "civ")) {
            if (b.seen_civ) {
                add_error(&e, line_no, "duplicate key 'civ'");
                continue;
            }
            b.seen_civ = true;
            b.civ_line = line_no;
            uint8_t addr;
            if (!rp_civ_value(val, &addr)) {
                add_error(&e, line_no, "civ must be 0x01 to 0xDF");
                continue;
            }
            p->civ = addr;
            b.civ_valid = true;
        } else if (rp_eq(key, "caps")) {
            if (b.seen_caps) {
                add_error(&e, line_no, "duplicate key 'caps'");
                continue;
            }
            b.seen_caps = true;
            uint8_t caps = 0;
            bool bad = false;
            int i = 0;
            while (val.n > 0 && i <= val.n) {
                int s0 = i;
                while (i < val.n && val.s[i] != ',')
                    i++;
                rp_span_t tok = { val.s + s0, i - s0 };
                rp_trim(&tok);
                if (tok.n == 0) {
                    add_error(&e, line_no, "empty cap in list");
                    bad = true;
                    break;
                }
                if (rp_eq(tok, "ssb"))
                    caps |= CATCAP_SSB;
                else if (rp_eq(tok, "shift"))
                    caps |= CATCAP_SHIFT;
                else if (rp_eq(tok, "tone"))
                    caps |= CATCAP_TONE;
                else if (rp_eq(tok, "power"))
                    caps |= CATCAP_POWER;
                else if (rp_eq(tok, "mem"))
                    caps |= CATCAP_MEM;
                else if (rp_eq(tok, "dig"))
                    caps |= CATCAP_DIG;
                else {
                    char t[17];
                    rp_copy_span(t, sizeof(t), tok);
                    add_error(&e, line_no, "bad cap '%s'", t);
                    bad = true;
                    break;
                }
                if (i == val.n)
                    break;
                i++;  // skip the comma
            }
            if (!bad)
                p->caps = caps;
        } else if (rp_eq(key, "max_w")) {
            if (b.seen_max_w) {
                add_error(&e, line_no, "duplicate key 'max_w'");
                continue;
            }
            b.seen_max_w = true;
            uint32_t w;
            if (!rp_uint(val, 65535, &w)) {
                add_error(&e, line_no, "max_w must be 0 to 65535");
                continue;
            }
            p->max_w = (uint16_t)w;
        } else if (rp_eq(key, "band")) {
            b.band_seen = true;
            if (rp_eq(val, "any")) {
                if (b.band_any) {
                    add_error(&e, line_no, "duplicate band = any");
                    continue;
                }
                if (p->nbands > 0) {
                    add_error(&e, line_no, "band = any cannot be combined with ranges");
                    continue;
                }
                b.band_any = true;
                continue;
            }
            if (b.band_any) {
                add_error(&e, line_no, "band = any cannot be combined with ranges");
                continue;
            }
            if (b.nb_lines >= RP_MAX_BANDS) {
                add_error(&e, line_no, "more than %d bands", RP_MAX_BANDS);
                continue;
            }
            b.nb_lines++;
            int dash = -1;
            for (int i = 0; i < val.n; i++)
                if (val.s[i] == '-') {
                    dash = i;
                    break;
                }
            if (dash < 0) {
                add_error(&e, line_no, "bad band range");
                continue;
            }
            rp_span_t lo = { val.s, dash };
            rp_span_t hi = { val.s + dash + 1, val.n - dash - 1 };
            rp_trim(&lo);
            rp_trim(&hi);
            uint32_t lo_hz, hi_hz;
            if (!rp_mhz(lo, &lo_hz) || !rp_mhz(hi, &hi_hz)) {
                add_error(&e, line_no, "bad band range");
                continue;
            }
            if (lo_hz >= hi_hz) {
                add_error(&e, line_no, "band low must be below high");
                continue;
            }
            out->bands[b.idx][p->nbands].low_hz = lo_hz;
            out->bands[b.idx][p->nbands].high_hz = hi_hz;
            p->nbands++;
        } else {
            char k[25];
            rp_copy_span(k, sizeof(k), key);
            add_error(&e, line_no, "unknown key '%s'", k);
        }
    }
    finish_block(out, &b, &e);

    if (e.n > 0) {
        if (count)
            *count = e.n;
        return false;
    }

    rp_override_t *old = s_active;
    s_active = out;
    s_spare = old;
    if (len > 0)
        memcpy(s_text, text, (size_t)len);
    s_text[len] = 0;
    s_text_len = len;
    s_gen++;
    if (count)
        *count = s_active->count;
    return true;
}
