// SPDX-License-Identifier: GPL-3.0-or-later
// Radio profiles: per-model TX band limits, maximum power and capability
// flags. The built-in table lives in flash; a plain text override file adds
// or replaces profiles in RAM. The parser and checks are pure C (no ESP-IDF
// calls) so the host tests run them. See docs/radio-profiles-plan.md.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cat_proto.h"

#define RP_MAX_BANDS      16    // full HF + 6m + 2m + 70cm + 23cm
#define RP_MAX_OVERRIDE   8     // profiles added or replaced by the file
#define RP_LINE_MAX       96    // characters per line, not counting CR/LF
#define RP_FILE_MAX       4096  // bytes of override text
#define RP_ID_MAX         11    // profile ID characters; id[12] holds the NUL
#define RP_LABEL_MAX      63    // name characters
#define RP_MSG_MAX        64    // error message including the NUL

typedef struct {
    uint32_t low_hz;
    uint32_t high_hz;
} rp_band_t;                    // inclusive TX range

typedef struct radio_profile {
    char        id[RP_ID_MAX + 1];  // stable ID: a-z, 0-9, _ and -
    const char *label;              // name shown in Settings
    const rp_band_t *bands;         // flash array, or RAM pool for an override
    uint8_t     nbands;             // 0 = no band limit (only ic_other and "any")
    uint8_t     proto;              // cat_proto_t
    uint8_t     civ;                // default CI-V address
    uint8_t     caps;               // CATCAP_* flags
    uint16_t    max_w;              // full power in watts, 0 = no power control
    bool        builtin;            // true for a built-in profile
} radio_profile_t;

#define RP_BUILTIN_COUNT 23
#define RP_MAX_PROFILES  (RP_BUILTIN_COUNT + RP_MAX_OVERRIDE)

typedef struct {
    int  line;                      // 1-based line number; 0 = the whole file
    char message[RP_MSG_MAX];
} rp_error_t;

// Replace the active set with the built-ins and no override. Generation
// goes back to 0.
void radio_profiles_init(void);

// Active set: built-ins in table order (an overridden built-in shows the
// override in its place), then new profiles from the file in file order.
int  radio_profiles_count(void);
const radio_profile_t *radio_profiles_get(int idx);              // NULL when out of range
const radio_profile_t *radio_profiles_find_id(const char *id);   // NULL if none

// Index (for radio_profiles_get) of the profile to suggest for a CI-V
// address, -1 if none. Built-ins come first, so 0x88 suggests ic7100, not g90.
int  radio_profiles_find_civ(uint8_t civ);

// Checks. A profile with nbands = 0 ("any") takes every frequency.
bool radio_profile_freq_ok(const radio_profile_t *p, uint32_t hz);
bool radio_profile_mode_ok(const radio_profile_t *p, int mode);  // cat_mode_t

// Effective CATCAP_* flags: CATCAP_POWER needs max_w > 0.
uint8_t radio_profile_caps(const radio_profile_t *p);
// Xiegu CI-V radios need the mode filter byte.
bool radio_profile_civ_filter(const radio_profile_t *p);

// Parse and validate an override file. On success the active override is
// replaced (an empty file clears it), *count gets the number of profiles in
// the file, and true is returned. On any error the active set stays unchanged,
// false is returned, up to max_errors errors are stored (line and message),
// and *count gets the total number of errors found. count and errors may be
// NULL.
bool radio_profiles_apply_file(const char *text, int len, rp_error_t *errors,
                               int max_errors, int *count);

// Drop the active override and its text. Returns true.
bool radio_profiles_clear(void);

// Copy the active override text into out (NUL-terminated, cut to cap - 1) and
// return its full length. Empty when there is no override.
int  radio_profiles_text(char *out, int cap);

// Changes on every successful apply_file and every clear that removed an
// override.
unsigned radio_profiles_generation(void);
