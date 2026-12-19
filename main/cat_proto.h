// SPDX-License-Identifier: GPL-3.0-or-later
// CAT (computer aided transceiver) protocols for the radios the node can
// control through the rear CAT port (the 3.5 mm logic-level jack). Four protocol families cover the
// supported models:
//   Kenwood ASCII  "FA00014074000;"           TS-480, TS-590, TS-890, TS-2000
//   Kenwood FM     "FO 0,0146520000,...\r"    TM-D710, TM-V71
//   Yaesu ASCII    "FA146520000;"             FT-991A, FT-891, FT-710, FTDX10
//   Yaesu 5-byte   01 46 52 00 01 (binary)    FT-817, FT-818, FT-857, FT-897
//   Icom CI-V      FE FE 94 E0 05 ... FD      IC-7300, IC-705, IC-7100, IC-9700, IC-706MKIIG, Xiegu
// Written from the makers' published CAT references; CHIRP's kenwood_live
// (GPLv3) was the reference for the TM-D710 FO field layout.
//
// Pure functions: they build the bytes to send and read the bytes that come
// back. No I/O, so the host tests run them. cat.c does the serial work.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { CATP_NONE, CATP_KENWOOD, CATP_KENWOOD_FM, CATP_YAESU, CATP_YAESU5, CATP_CIV } cat_proto_t;

// Modes, as the web page and DTMF commands name them
typedef enum { CAT_MODE_NONE, CAT_LSB, CAT_USB, CAT_CW, CAT_FM, CAT_AM, CAT_DIG, CAT_MODE_COUNT } cat_mode_t;
extern const char *const CAT_MODE_NAMES[CAT_MODE_COUNT];  // "", "LSB", "USB", ...
int cat_mode_by_name(const char *s);                      // CAT_MODE_NONE if unknown

typedef enum { CAT_SHIFT_SIMPLEX, CAT_SHIFT_MINUS, CAT_SHIFT_PLUS } cat_shift_t;
typedef enum { CAT_TONE_OFF, CAT_TONE_ENC, CAT_TONE_TSQL } cat_tone_t;  // TSQL: encode and decode
typedef enum { CAT_PWR_LOW, CAT_PWR_MED, CAT_PWR_HIGH } cat_power_t;

// What a model can do through CAT, beyond frequency and FM/AM mode
enum {
    CATCAP_SSB = 1 << 0,    // LSB, USB, CW modes
    CATCAP_SHIFT = 1 << 1,  // repeater shift direction
    CATCAP_TONE = 1 << 2,   // CTCSS tone and tone mode
    CATCAP_POWER = 1 << 3,  // power control (levels, steps or a range, see radio_profiles.h)
    CATCAP_MEM = 1 << 4,    // recall a memory channel
    CATCAP_DIG = 1 << 5,    // a data mode
    CATCAP_FM = 1 << 6,     // FM mode (AM is always offered)
    CATCAP_TUNER = 1 << 7,  // antenna tuner on/off and tune (CI-V radios with a built-in tuner)
};

struct radio_profile;  // radio_profiles.h defines the profile data

typedef enum {
    CATOP_FREQ,
    CATOP_MODE,
    CATOP_SHIFT,
    CATOP_TONE_MODE,
    CATOP_TONE_HZ,
    CATOP_POWER,
    CATOP_MEM,
    CATOP_POWER_W,  // output power in watts (profile power steps or range)
    CATOP_TUNER,    // antenna tuner in the signal path: 1 on, 0 off
    CATOP_TUNE,     // start a tuning cycle (the radio transmits a carrier while it tunes)
    CATOP_COUNT
} cat_op_t;
extern const uint8_t CATOP_CAP[CATOP_COUNT];  // the capability an operation needs (0: all models)

// What the radio reported. freq_hz 0 = not known yet.
typedef struct {
    uint32_t freq_hz;
    uint8_t mode;  // cat_mode_t
    uint16_t power_w;  // output power setting in watts, 0 = not read (CI-V only)
    uint8_t tuner;     // 0 not read, 1 off, 2 on, 3 tuning (CI-V only)
} cat_reading_t;

// Per-connection state. The TM-D710 sets its VFO by sending back the whole
// FO line with fields changed, so the last one read is kept here.
#define CAT_FO_FIELDS 13
typedef struct {
    const struct radio_profile *p;  // active profile
    uint8_t civ;  // CI-V address in use
    bool fo_valid;
    char fo[CAT_FO_FIELDS][12];
} cat_ctx_t;

void cat_ctx_init(cat_ctx_t *c, const struct radio_profile *p, int civ_addr);  // civ_addr 0: profile default

// Poll queries, sent one after the other: fills out, returns its length,
// or 0 once step is past the last one.
int cat_poll_query(const cat_ctx_t *c, int step, uint8_t *out, int cap);
// Whether buf holds a whole reply yet (to a query or to a set that answers).
bool cat_reply_done(const cat_ctx_t *c, const uint8_t *buf, int n);
// Read a reply into r (only the fields it carries). False if it is not one.
bool cat_parse(cat_ctx_t *c, const uint8_t *buf, int n, cat_reading_t *r);

// The bytes for one operation. Some take more than one frame: call with
// part 0, 1, ... until it returns 0. Returns -1 when the value or the
// operation is not supported by this model (only on part 0).
// Values: FREQ Hz; MODE cat_mode_t; SHIFT cat_shift_t; TONE_MODE cat_tone_t;
// TONE_HZ tenths of a hertz (885 = 88.5 Hz); POWER cat_power_t; MEM channel.
int cat_encode(const cat_ctx_t *c, int op, uint32_t val, int part, uint8_t *out, int cap);
// Whether a set answers (CI-V acks with FB / FA, the TM-D710 echoes its line).
bool cat_set_replies(const cat_ctx_t *c);
// For a reply to a set: true for an ack, false for a refusal (CI-V FA, Kenwood "?").
bool cat_set_ok(const cat_ctx_t *c, const uint8_t *buf, int n);

// The 50 standard CTCSS tones, in tenths of a hertz; index of a tone or -1
extern const uint16_t CAT_CTCSS[50];
int cat_ctcss_index(uint32_t tenths);

// DTMF arguments, the way app_rpt's remote base reads them:
//   frequency "MMM*kkk*o": 146*52*3 = 146.520 MHz, plus shift (1 minus, 2 simplex,
//   3 plus; the offset digit is optional, *shift is -1 without it)
//   tone "ttt*t": 100*0 = 100.0 Hz, 88*5 = 88.5 Hz. Without the "*", any
//   standard tone written as whole hertz (100) or tenths (885, 0670)
bool cat_parse_dtmf_freq(const char *s, uint32_t *hz, int *shift);
bool cat_parse_dtmf_tone(const char *s, uint32_t *tenths);
// app_rpt remote mode digits: 1 FM, 2 USB, 3 LSB, 4 AM (5 CW and 6 data: this node's extras)
int cat_dtmf_mode(const char *s);  // CAT_MODE_NONE if not one of them

// Radio detection (Settings > Detect radio). Probes are sent one at a time
// at each speed; a reply that matches names the model.
typedef enum { CATPR_Y5, CATPR_ID, CATPR_ID_CR, CATPR_CIV, CATPR_Y5_PTT_OFF } cat_probe_t;
// The bytes of one probe (civ: the CI-V address to ask). All but the two
// FT-817 family probes are 5-byte frames that radio ignores
// (cat_probe_yaesu_safe), so they can't key it or write its memory.
int cat_probe_frame(int probe, uint8_t civ, uint8_t *out, int cap);
// The protocol family a reply to probe shows (CATP_NONE if none). Writes a
// suggested profile ID from the active list into profile_id (empty when none;
// profile_id may be NULL). For CI-V, *civ gets the radio's address.
int cat_probe_match(int probe, const uint8_t *buf, int n, uint8_t *civ, char *profile_id, int profile_cap);
// n is whole 5-byte frames, none of them ending in an FT-817 family command.
bool cat_probe_yaesu_safe(const uint8_t *b, int n);
