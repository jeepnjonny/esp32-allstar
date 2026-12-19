// SPDX-License-Identifier: GPL-3.0-or-later
#include "radio_profiles.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifndef RP_FILE_PATH
#define RP_FILE_PATH "/v/radio-profiles.txt"
#endif
#ifndef RP_TMP_PATH
#define RP_TMP_PATH "/v/radio-profiles.new"
#endif
#ifndef RP_BAK_PATH
#define RP_BAK_PATH "/v/radio-profiles.bak"
#endif

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
// s_lock protects RAM state and is held only for short sections. s_io_lock
// serializes storage operations and the spare parse buffer, never the state.
static StaticSemaphore_t s_lock_buf, s_io_lock_buf;
static SemaphoreHandle_t s_lock, s_io_lock;
static void rp_mutex_init(void)
{
    if (!s_lock)
        s_lock = xSemaphoreCreateRecursiveMutexStatic(&s_lock_buf);
    if (!s_io_lock)
        s_io_lock = xSemaphoreCreateMutexStatic(&s_io_lock_buf);
}
static void rp_lock(void)
{
    rp_mutex_init();
    if (s_lock)
        xSemaphoreTakeRecursive(s_lock, portMAX_DELAY);
}
static void rp_unlock(void)
{
    if (s_lock)
        xSemaphoreGiveRecursive(s_lock);
}
static void rp_io_lock(void)
{
    rp_mutex_init();
    if (s_io_lock)
        xSemaphoreTake(s_io_lock, portMAX_DELAY);
}
static void rp_io_unlock(void)
{
    if (s_io_lock)
        xSemaphoreGive(s_io_lock);
}
#else
#define rp_lock()     do { } while (0)
#define rp_unlock()   do { } while (0)
#define rp_io_lock()  do { } while (0)
#define rp_io_unlock() do { } while (0)
#endif

static void set_err(char *err, int err_cap, const char *msg)
{
    if (err && err_cap > 0)
        snprintf(err, err_cap, "%s", msg);
}

/* ---------- built-in table ---------- */

#define B(lo, hi)  { (uint32_t)(lo), (uint32_t)(hi) }
#define NB(a)      ((uint8_t)(sizeof(a) / sizeof((a)[0])))

// ITU region 2 HF segments (160 m to 10 m), without 60 m
#define HF_US_LOW  B(1800000, 2000000), B(3500000, 4000000)
#define HF_US_HIGH B(7000000, 7300000), B(10100000, 10150000), B(14000000, 14350000),  \
                   B(18068000, 18168000), B(21000000, 21450000), B(24890000, 24990000), \
                   B(28000000, 29700000)
#define M60_R2     B(5351500, 5366500)

#define CAPS_KFM  (CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER)
#define CAPS_KHF  (CATCAP_SSB | CATCAP_FM | CATCAP_POWER)
#define CAPS_YA   (CATCAP_SSB | CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER | CATCAP_MEM | CATCAP_DIG)
#define CAPS_Y5   (CATCAP_SSB | CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_DIG)
#define CAPS_CIV  (CATCAP_SSB | CATCAP_FM | CATCAP_SHIFT | CATCAP_TONE | CATCAP_POWER | CATCAP_MEM)
#define CAPS_XG   (CATCAP_SSB | CATCAP_POWER | CATCAP_TUNER)  // the G90 has AM but no FM, and no CAT memory recall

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
    { "ts480", "Kenwood TS-480", B_KW_TS, NB(B_KW_TS), CATP_KENWOOD, 0x00, CAPS_KHF, 100, .builtin = true },
    { "ts590", "Kenwood TS-590S/SG", B_KW_TS, NB(B_KW_TS), CATP_KENWOOD, 0x00, CAPS_KHF, 100, .builtin = true },
    { "ts890", "Kenwood TS-890S", B_KW_TS, NB(B_KW_TS), CATP_KENWOOD, 0x00, CAPS_KHF, 100, .builtin = true },
    { "ts2000", "Kenwood TS-2000", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_KENWOOD, 0x00, CAPS_KHF, 100, .builtin = true },
    { "tmd710", "Kenwood TM-D710", B_TM, NB(B_TM), CATP_KENWOOD_FM, 0x00, CAPS_KFM, 50, .builtin = true },
    { "tmv71", "Kenwood TM-V71", B_TM, NB(B_TM), CATP_KENWOOD_FM, 0x00, CAPS_KFM, 50, .builtin = true },
    { "ft991a", "Yaesu FT-991A", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU, 0x00, CAPS_YA, 100, .builtin = true },
    { "ft891", "Yaesu FT-891", B_HF_6, NB(B_HF_6), CATP_YAESU, 0x00, CAPS_YA, 100, .builtin = true },
    { "ft710", "Yaesu FT-710", B_FT_710, NB(B_FT_710), CATP_YAESU, 0x00, CAPS_YA, 100, .builtin = true },
    { "ftdx10", "Yaesu FTDX10", B_FT_710, NB(B_FT_710), CATP_YAESU, 0x00, CAPS_YA, 100, .builtin = true },
    { "ft817", "Yaesu FT-817", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU5, 0x00, CAPS_Y5, 5, .builtin = true },
    { "ft818", "Yaesu FT-818", B_FT_818, NB(B_FT_818), CATP_YAESU5, 0x00, CAPS_Y5, 5, .builtin = true },
    { "ft857", "Yaesu FT-857", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU5, 0x00, CAPS_Y5, 100, .builtin = true },
    { "ft897", "Yaesu FT-897", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_YAESU5, 0x00, CAPS_Y5, 100, .builtin = true },
    { "ic7300", "Icom IC-7300", B_IC_7300, NB(B_IC_7300), CATP_CIV, 0x94, CAPS_CIV | CATCAP_TUNER, 100, .builtin = true },
    { "ic705", "Icom IC-705", B_IC_705, NB(B_IC_705), CATP_CIV, 0xA4, CAPS_CIV | CATCAP_TUNER, 10, .builtin = true },
    { "ic7100", "Icom IC-7100", B_IC_7100, NB(B_IC_7100), CATP_CIV, 0x88, CAPS_CIV | CATCAP_TUNER, 100, .builtin = true },
    { "ic9700", "Icom IC-9700", B_IC_9700, NB(B_IC_9700), CATP_CIV, 0xA2, CAPS_CIV, 100, .builtin = true },
    { "ic706mkiig", "Icom IC-706MKIIG", B_HF_6_2_70, NB(B_HF_6_2_70), CATP_CIV, 0x58, CAPS_CIV, 100, .builtin = true },
    { "ic_other", "Icom, other", NULL, 0, CATP_CIV, 0x00, CAPS_CIV & ~CATCAP_POWER, 0, .builtin = true },
    { "g90", "Xiegu G90", B_G90, NB(B_G90), CATP_CIV, 0x88, CAPS_XG, 20, .builtin = true, .power_kind = RP_PWR_RANGE, .power_n = 2, .power_w = { 1, 20 } },
    { "x6100", "Xiegu X6100", B_HF_6, NB(B_HF_6), CATP_CIV, 0x88, CATCAP_SSB | CATCAP_FM | CATCAP_MEM, 10, .builtin = true },
    { "x108g", "Xiegu X108G", B_HF_6, NB(B_HF_6), CATP_CIV, 0x88, CATCAP_SSB | CATCAP_FM | CATCAP_MEM, 20, .builtin = true },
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
static bool s_storage_ready;
static rp_override_state_t s_state = RP_OVERRIDE_NOT_READY;
static rp_error_t s_errors[RP_MAX_ERRORS];
static int s_nerrors;
// Storage read buffer, protected by s_io_lock only so file read/write does not
// hold the state lock that cat and the web page need.
static char s_io_text[RP_FILE_MAX + 1];

static void clear_locked(void)
{
    if (s_active->count > 0 || s_text_len > 0) {
        memset(s_active, 0, sizeof(*s_active));
        s_text[0] = 0;
        s_text_len = 0;
        s_gen++;
    }
}

static void clear_errors_locked(void)
{
    memset(s_errors, 0, sizeof(s_errors));
    s_nerrors = 0;
}

void radio_profiles_init(void)
{
    rp_io_lock();
    rp_lock();
    memset(s_ov, 0, sizeof(s_ov));
    s_active = &s_ov[0];
    s_spare = &s_ov[1];
    s_text[0] = 0;
    s_text_len = 0;
    s_gen = 0;
    s_storage_ready = false;
    s_state = RP_OVERRIDE_NOT_READY;
    clear_errors_locked();
    rp_unlock();
    rp_io_unlock();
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

// lock held
static int count_locked(void)
{
    int n = RP_BUILTIN_COUNT;
    for (int i = 0; i < s_active->count; i++)
        if (!builtin_id(s_active->p[i].id))
            n++;
    return n;
}

// lock held; idx < 0 returns NULL
static const radio_profile_t *get_locked(int idx)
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

// lock held
static const radio_profile_t *find_locked(const char *id)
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

static void fill_copy(const radio_profile_t *src, rp_profile_copy_t *out)
{
    memset(out, 0, sizeof(*out));
    memcpy(out->p.id, src->id, sizeof(out->p.id));
    if (src->label) {
        size_t n = strlen(src->label);
        if (n > RP_LABEL_MAX)
            n = RP_LABEL_MAX;
        memcpy(out->label, src->label, n);
    }
    out->p.label = out->label;
    int nb = src->nbands > RP_MAX_BANDS ? RP_MAX_BANDS : src->nbands;
    if (src->bands && nb > 0)
        memcpy(out->bands, src->bands, sizeof(rp_band_t) * (size_t)nb);
    out->p.bands = nb > 0 ? out->bands : NULL;
    out->p.nbands = (uint8_t)nb;
    out->p.proto = src->proto;
    out->p.civ = src->civ;
    out->p.caps = src->caps;
    out->p.max_w = src->max_w;
    out->p.builtin = src->builtin;
    out->p.power_kind = src->power_kind;
    out->p.power_n = src->power_n > RP_MAX_POWER_STEPS ? RP_MAX_POWER_STEPS : src->power_n;
    memcpy(out->p.power_w, src->power_w, sizeof(out->p.power_w));
}

int radio_profiles_count(void)
{
    rp_lock();
    int n = count_locked();
    rp_unlock();
    return n;
}

const radio_profile_t *radio_profiles_get(int idx)
{
    rp_lock();
    const radio_profile_t *res = get_locked(idx);
    rp_unlock();
    return res;
}

const radio_profile_t *radio_profiles_find_id(const char *id)
{
    rp_lock();
    const radio_profile_t *res = find_locked(id);
    rp_unlock();
    return res;
}

bool radio_profiles_copy_idx(int idx, rp_profile_copy_t *out)
{
    if (!out)
        return false;
    rp_lock();
    const radio_profile_t *p = get_locked(idx);
    bool found = p != NULL;
    if (found)
        fill_copy(p, out);
    rp_unlock();
    return found;
}

bool radio_profiles_copy_id(const char *id, rp_profile_copy_t *out)
{
    if (!id || !out)
        return false;
    rp_lock();
    const radio_profile_t *p = find_locked(id);
    bool found = p != NULL;
    if (found)
        fill_copy(p, out);
    rp_unlock();
    return found;
}

const radio_profile_t *radio_profiles_builtin(const char *id)
{
    if (!id)
        return NULL;
    for (int i = 0; i < RP_BUILTIN_COUNT; i++)
        if (strcmp(RP_BUILTINS[i].id, id) == 0)
            return &RP_BUILTINS[i];
    return NULL;
}

bool radio_profiles_copy_id_gen(const char *id, rp_profile_copy_t *out, unsigned *generation)
{
    rp_lock();
    if (generation)
        *generation = s_gen;
    const radio_profile_t *p = (id && id[0] && out) ? find_locked(id) : NULL;
    bool found = p != NULL;
    if (found)
        fill_copy(p, out);
    rp_unlock();
    return found;
}

int radio_profiles_find_civ(uint8_t civ)
{
    if (!civ)
        return -1;
    rp_lock();
    int res = -1;
    int n = count_locked();
    for (int i = 0; i < n; i++) {
        const radio_profile_t *p = get_locked(i);
        if (p && p->proto == CATP_CIV && p->civ == civ) {
            res = i;
            break;
        }
    }
    rp_unlock();
    return res;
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
        return (p->caps & CATCAP_FM) != 0;
    case CAT_AM:
        return true;
    default:
        return false;
    }
}

bool radio_profile_power_w_ok(const radio_profile_t *p, uint32_t watts)
{
    if (!p || p->proto == CATP_KENWOOD_FM || watts < 1)
        return false;
    switch (p->power_kind) {
    case RP_PWR_STEPS:
        for (int i = 0; i < p->power_n && i < RP_MAX_POWER_STEPS; i++)
            if (p->power_w[i] == watts)
                return true;
        return false;
    case RP_PWR_RANGE:
        return p->power_n == 2 && watts >= p->power_w[0] && watts <= p->power_w[1];
    default:
        return watts <= p->max_w;
    }
}

uint16_t radio_profile_step_for_level(const radio_profile_t *p, int level)
{
    if (!p || p->power_kind != RP_PWR_STEPS || p->power_n < 2 || p->power_n > RP_MAX_POWER_STEPS)
        return 0;
    if (level == CAT_PWR_LOW)
        return p->power_w[0];
    if (level == CAT_PWR_HIGH)
        return p->power_w[p->power_n - 1];
    return p->power_n >= 3 ? p->power_w[(p->power_n - 1) / 2] : 0;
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
    return p->label && strncmp(p->label, "Xiegu", 5) == 0;
}

unsigned radio_profiles_generation(void)
{
    rp_lock();
    unsigned gen = s_gen;
    rp_unlock();
    return gen;
}

int radio_profiles_text(char *out, int cap)
{
    rp_lock();
    if (out && cap > 0) {
        int n = s_text_len < cap - 1 ? s_text_len : cap - 1;
        memcpy(out, s_text, (size_t)n);
        out[n] = 0;
    }
    int len = s_text_len;
    rp_unlock();
    return len;
}

bool radio_profiles_clear(void)
{
    rp_io_lock();
    rp_lock();
    clear_locked();
    rp_unlock();
    rp_io_unlock();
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

// Watts: 2 to 4 rising values "5, 100", or a range "1-20". Whole watts, 1 to 65535.
static bool rp_power(rp_span_t sp, radio_profile_t *p)
{
    uint32_t w[RP_MAX_POWER_STEPS];
    int n = 0, dash = -1;
    for (int i = 0; i < sp.n; i++)
        if (sp.s[i] == '-') {
            dash = i;
            break;
        }
    if (dash >= 0) {
        rp_span_t lo = { sp.s, dash }, hi = { sp.s + dash + 1, sp.n - dash - 1 };
        rp_trim(&lo);
        rp_trim(&hi);
        if (!rp_uint(lo, 65535, &w[0]) || !rp_uint(hi, 65535, &w[1]) || w[0] < 1 || w[0] >= w[1])
            return false;
        p->power_kind = RP_PWR_RANGE;
        n = 2;
    } else {
        int i = 0;
        while (sp.n > 0 && i <= sp.n) {
            int s0 = i;
            while (i < sp.n && sp.s[i] != ',')
                i++;
            rp_span_t tok = { sp.s + s0, i - s0 };
            rp_trim(&tok);
            if (n >= RP_MAX_POWER_STEPS || !rp_uint(tok, 65535, &w[n]) || w[n] < 1 || (n && w[n] <= w[n - 1]))
                return false;
            n++;
            if (i == sp.n)
                break;
            i++;
        }
        if (n < 2)
            return false;
        p->power_kind = RP_PWR_STEPS;
    }
    p->power_n = (uint8_t)n;
    for (int i = 0; i < n; i++)
        p->power_w[i] = (uint16_t)w[i];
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
    bool seen_name, seen_proto, seen_civ, seen_caps, seen_max_w, seen_power;
    bool proto_valid, civ_valid;
    bool band_seen, band_any;
    int header_line, civ_line, power_line;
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
    if ((p->caps & CATCAP_TUNER) && p->proto != CATP_CIV)
        add_error(e, b->header_line, "profile %s: tuner needs proto = civ", p->id);
    if (p->power_kind != RP_PWR_LEVELS) {
        int hi = p->power_kind == RP_PWR_RANGE ? p->power_w[1] : p->power_w[p->power_n - 1];
        if (p->proto == CATP_KENWOOD_FM)
            add_error(e, b->power_line, "power steps and ranges do not fit kenwood_fm");
        else if (!(p->caps & CATCAP_POWER) || p->max_w == 0)
            add_error(e, b->power_line, "power needs caps = power and max_w");
        else if (hi > p->max_w)
            add_error(e, b->power_line, "power is above max_w");
    }
    b->active = false;
}

static bool rp_parse(const char *text, int len, rp_override_t *out, rp_error_t *errors, int max_errors,
                     int *count)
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
                else if (rp_eq(tok, "fm"))
                    caps |= CATCAP_FM;
                else if (rp_eq(tok, "tuner"))
                    caps |= CATCAP_TUNER;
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
        } else if (rp_eq(key, "power")) {
            if (b.seen_power) {
                add_error(&e, line_no, "duplicate key 'power'");
                continue;
            }
            b.seen_power = true;
            b.power_line = line_no;
            if (!rp_power(val, p))
                add_error(&e, line_no, "power: 2 to 4 rising watts, or lo-hi");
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

    if (count)
        *count = out->count;
    return true;
}

static void commit_override(const char *text, int len)
{
    rp_override_t *old = s_active;
    s_active = s_spare;
    s_spare = old;
    if (text != s_text) {
        if (len > 0)
            memcpy(s_text, text, (size_t)len);
        s_text[len] = 0;
    }
    s_text_len = len;
    s_gen++;
}

bool radio_profiles_apply_file(const char *text, int len, rp_error_t *errors, int max_errors, int *count)
{
    rp_io_lock();
    rp_lock();
    bool ok = rp_parse(text, len, s_spare, errors, max_errors, count);
    if (ok)
        commit_override(text, len);
    rp_unlock();
    rp_io_unlock();
    return ok;
}

static void set_single_error_locked(int line, const char *msg)
{
    memset(s_errors, 0, sizeof(s_errors));
    s_errors[0].line = line;
    snprintf(s_errors[0].message, sizeof(s_errors[0].message), "%s", msg);
    s_nerrors = 1;
}

void radio_profiles_storage_ready(void)
{
    rp_io_lock();
    rp_lock();
    if (s_storage_ready) {
        rp_unlock();
        rp_io_unlock();
        return;
    }
    s_storage_ready = true;
    s_state = RP_OVERRIDE_NONE;
    clear_errors_locked();
    rp_unlock();

    remove(RP_TMP_PATH);  // stale temp from an interrupted save
    errno = 0;
    FILE *f = fopen(RP_FILE_PATH, "rb");
    int open_err = f ? 0 : errno;
    if (!f && open_err == ENOENT) {
        // finish a save interrupted between old -> .bak and temp -> old
        errno = 0;
        FILE *bf = fopen(RP_BAK_PATH, "rb");
        if (bf) {
            fclose(bf);
            if (rename(RP_BAK_PATH, RP_FILE_PATH) == 0) {
                errno = 0;
                f = fopen(RP_FILE_PATH, "rb");
                open_err = f ? 0 : errno;
            } else {
                open_err = errno;
            }
        }
    }
    if (!f) {
        rp_lock();
        clear_locked();
        clear_errors_locked();
        if (open_err == ENOENT) {
            s_state = RP_OVERRIDE_NONE;
        } else {
            set_single_error_locked(0, "can't read the override file");
            s_state = RP_OVERRIDE_ERROR;
        }
        rp_unlock();
        rp_io_unlock();
        return;
    }
    remove(RP_BAK_PATH);  // stale backup after a finished save
    size_t n = fread(s_io_text, 1, RP_FILE_MAX + 1, f);
    bool read_err = ferror(f) != 0;
    fclose(f);
    if (read_err || n > RP_FILE_MAX) {
        rp_lock();
        clear_locked();
        clear_errors_locked();
        set_single_error_locked(0, read_err ? "can't read the override file"
                                            : "file is larger than 4096 bytes");
        s_state = RP_OVERRIDE_ERROR;
        rp_unlock();
        rp_io_unlock();
        return;
    }
    s_io_text[n] = 0;
    int total = 0;
    rp_lock();
    clear_locked();
    clear_errors_locked();
    if (!rp_parse(s_io_text, (int)n, s_spare, s_errors, RP_MAX_ERRORS, &total)) {
        s_nerrors = total < RP_MAX_ERRORS ? total : RP_MAX_ERRORS;
        if (n > 0)
            memcpy(s_text, s_io_text, n);
        s_text[n] = 0;
        s_text_len = (int)n;
        s_state = RP_OVERRIDE_ERROR;
    } else {
        commit_override(s_io_text, (int)n);
        s_state = s_active->count > 0 ? RP_OVERRIDE_ACTIVE : RP_OVERRIDE_NONE;
    }
    rp_unlock();
    rp_io_unlock();
}

// The temp file must hold exactly the text that passed validation.
static bool temp_matches(const char *text, int len)
{
    FILE *f = fopen(RP_TMP_PATH, "rb");
    if (!f)
        return false;
    char buf[128];
    int pos = 0;
    bool ok = true;
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n == 0)
            break;
        if (pos + (int)n > len || memcmp(buf, text + pos, n) != 0) {
            ok = false;
            break;
        }
        pos += (int)n;
    }
    if (ferror(f))
        ok = false;
    fclose(f);
    return ok && pos == len;
}

static bool write_temp_verified(const char *text, int len, char *err, int err_cap)
{
    FILE *tf = fopen(RP_TMP_PATH, "wb");
    if (!tf) {
        set_err(err, err_cap, "storage is not ready");
        return false;
    }
    size_t w = len > 0 ? fwrite(text, 1, (size_t)len, tf) : 0;
    int ce = fclose(tf);
    if (w != (size_t)len || ce != 0) {
        remove(RP_TMP_PATH);
        set_err(err, err_cap, "can't write to storage");
        return false;
    }
    if (!temp_matches(text, len)) {
        remove(RP_TMP_PATH);
        set_err(err, err_cap, "can't verify the override file");
        return false;
    }
    return true;
}

// Replace the old file with the verified temp file. The old file moves to
// .bak first and returns if the temp install fails, so no error loses it.
static bool install_temp(char *err, int err_cap)
{
    if (remove(RP_BAK_PATH) != 0 && errno != ENOENT) {
        remove(RP_TMP_PATH);
        set_err(err, err_cap, "can't replace the override file");
        return false;
    }
    bool had_old = false;
    if (rename(RP_FILE_PATH, RP_BAK_PATH) == 0) {
        had_old = true;
    } else if (errno != ENOENT) {
        remove(RP_TMP_PATH);
        set_err(err, err_cap, "can't replace the override file");
        return false;
    }
    if (rename(RP_TMP_PATH, RP_FILE_PATH) != 0) {
        if (had_old)
            rename(RP_BAK_PATH, RP_FILE_PATH);  // boot recovery retries if this fails
        remove(RP_TMP_PATH);
        set_err(err, err_cap, "can't save the override file");
        return false;
    }
    remove(RP_BAK_PATH);
    return true;
}

bool radio_profiles_save_file(const char *text, int len, rp_error_t *errors, int max_errors,
                              int *count, char *err, int err_cap)
{
    if (err && err_cap > 0)
        err[0] = 0;
    if (count)
        *count = 0;
    rp_io_lock();
    rp_lock();
    if (!s_storage_ready) {
        rp_unlock();
        set_err(err, err_cap, "storage is not ready");
        rp_io_unlock();
        return false;
    }
    int n = 0;
    bool ok = rp_parse(text, len, s_spare, errors, max_errors, &n);
    rp_unlock();
    if (!ok) {
        if (count)
            *count = n;
        rp_io_unlock();
        return false;
    }
    if (!write_temp_verified(text, len, err, err_cap) || !install_temp(err, err_cap)) {
        rp_io_unlock();
        return false;
    }
    rp_lock();
    commit_override(text, len);
    clear_errors_locked();
    s_state = s_active->count > 0 ? RP_OVERRIDE_ACTIVE : RP_OVERRIDE_NONE;
    if (count)
        *count = s_active->count;
    rp_unlock();
    rp_io_unlock();
    return true;
}

bool radio_profiles_clear_file(char *err, int err_cap)
{
    if (err && err_cap > 0)
        err[0] = 0;
    rp_io_lock();
    rp_lock();
    if (!s_storage_ready) {
        rp_unlock();
        set_err(err, err_cap, "storage is not ready");
        rp_io_unlock();
        return false;
    }
    rp_unlock();
    if (remove(RP_FILE_PATH) != 0 && errno != ENOENT) {
        set_err(err, err_cap, "can't delete the override file");
        rp_io_unlock();
        return false;
    }
    remove(RP_TMP_PATH);
    remove(RP_BAK_PATH);
    rp_lock();
    clear_locked();
    clear_errors_locked();
    s_state = RP_OVERRIDE_NONE;
    rp_unlock();
    rp_io_unlock();
    return true;
}

bool radio_profiles_factory_reset(void)
{
    rp_io_lock();
    bool ok = true;
    if (remove(RP_FILE_PATH) != 0 && errno != ENOENT)
        ok = false;
    if (remove(RP_TMP_PATH) != 0 && errno != ENOENT)
        ok = false;
    if (remove(RP_BAK_PATH) != 0 && errno != ENOENT)
        ok = false;
    rp_lock();
    if (ok) {
        clear_locked();
        clear_errors_locked();
        s_state = s_storage_ready ? RP_OVERRIDE_NONE : RP_OVERRIDE_NOT_READY;
    } else {
        clear_errors_locked();
        set_single_error_locked(0, "can't delete the override file");
        s_state = RP_OVERRIDE_ERROR;
    }
    rp_unlock();
    rp_io_unlock();
    return ok;
}

void radio_profiles_status(rp_override_status_t *st)
{
    if (!st)
        return;
    rp_lock();
    memset(st, 0, sizeof(*st));
    st->state = s_state;
    st->count = s_state == RP_OVERRIDE_ACTIVE ? s_active->count : 0;
    st->nerrors = s_nerrors;
    if (s_nerrors > 0)
        memcpy(st->errors, s_errors, sizeof(st->errors[0]) * (size_t)s_nerrors);
    rp_unlock();
}
