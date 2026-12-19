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

// How the power control works (the `power` key). Levels: low, medium and high,
// 10, 50 and 100 % of max_w. Steps: 2 to 4 fixed watt values (a radio with
// only low and high). Range: any whole watt from power_w[0] to power_w[1].
#define RP_MAX_POWER_STEPS 4
enum { RP_PWR_LEVELS, RP_PWR_STEPS, RP_PWR_RANGE };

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
    uint8_t     power_kind;         // RP_PWR_*
    uint8_t     power_n;            // used entries of power_w
    uint16_t    power_w[RP_MAX_POWER_STEPS];  // steps, or {low, high} for a range
} radio_profile_t;

#define RP_BUILTIN_COUNT 23
#define RP_MAX_PROFILES  (RP_BUILTIN_COUNT + RP_MAX_OVERRIDE)

// Owned copy of a profile for callers that keep it or use it in another task.
// Use &out->p after the copy: p.bands and p.label point inside out. Do not copy
// this struct itself after a copy, or the pointers break.
typedef struct {
    radio_profile_t p;
    rp_band_t bands[RP_MAX_BANDS];
    char label[RP_LABEL_MAX + 1];
} rp_profile_copy_t;

typedef struct {
    int  line;                      // 1-based line number; 0 = the whole file
    char message[RP_MSG_MAX];
} rp_error_t;

// State of the override file, for the API.
typedef enum {
    RP_OVERRIDE_NOT_READY,  // storage has not mounted yet
    RP_OVERRIDE_NONE,       // no override file (built-ins active)
    RP_OVERRIDE_ACTIVE,     // override file loaded and active
    RP_OVERRIDE_ERROR,      // override file rejected; built-ins active
} rp_override_state_t;

#define RP_MAX_ERRORS 8

typedef struct {
    rp_override_state_t state;
    int count;                      // override profiles in the active file
    int nerrors;                    // errors stored below
    rp_error_t errors[RP_MAX_ERRORS];
} rp_override_status_t;

// Replace the active set with the built-ins and no override. Generation
// goes back to 0, and storage becomes not ready until storage_ready().
void radio_profiles_init(void);

// Load /v/radio-profiles.txt after the SPIFFS partition mounts. A missing
// file means no override. A bad file keeps the built-ins active and records
// its line errors in the status. Safe to call more than once.
void radio_profiles_storage_ready(void);
void radio_profiles_status(rp_override_status_t *st);

// Active set: built-ins in table order (an overridden built-in shows the
// override in its place), then new profiles from the file in file order.
int  radio_profiles_count(void);
// These pointers point into the active RAM table and stay valid only until
// the next save, load, apply or clear. Use the copy functions across tasks.
const radio_profile_t *radio_profiles_get(int idx);              // NULL when out of range
const radio_profile_t *radio_profiles_find_id(const char *id);   // NULL if none
// Copy a full profile (id, label, bands and fields) into caller storage.
bool radio_profiles_copy_idx(int idx, rp_profile_copy_t *out);
bool radio_profiles_copy_id(const char *id, rp_profile_copy_t *out);
// Copy by ID and read the profile generation under the same lock.
// generation is always set; returns false if the ID is empty or not found.
bool radio_profiles_copy_id_gen(const char *id, rp_profile_copy_t *out, unsigned *generation);
// The built-in profile with this ID, even when the override file replaces it.
// Points into the flash table, so it stays valid and needs no lock. NULL if
// no built-in has the ID.
const radio_profile_t *radio_profiles_builtin(const char *id);

// Index (for radio_profiles_get) of the profile to suggest for a CI-V
// address, -1 if none. Built-ins come first, so 0x88 suggests ic7100, not g90.
int  radio_profiles_find_civ(uint8_t civ);

// Checks. A profile with nbands = 0 ("any") takes every frequency.
bool radio_profile_freq_ok(const radio_profile_t *p, uint32_t hz);
bool radio_profile_mode_ok(const radio_profile_t *p, int mode);  // cat_mode_t
// Power in watts that this profile accepts (steps: one of them; range: inside
// it; levels: 1 to max_w). False for a protocol with fixed levels only.
bool radio_profile_power_w_ok(const radio_profile_t *p, uint32_t watts);
// Watts for a low/medium/high request on a steps profile: the first step, the
// middle one (3 or 4 steps), or the last. 0 when the profile has no such level.
uint16_t radio_profile_step_for_level(const radio_profile_t *p, int level);  // cat_power_t

// Effective CATCAP_* flags: CATCAP_POWER needs max_w > 0.
uint8_t radio_profile_caps(const radio_profile_t *p);
// Xiegu CI-V radios need the mode filter byte. A profile gets it when its
// name starts with "Xiegu" (case matters), whatever its ID.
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

// Copy the current override text into out (NUL-terminated, cut to cap - 1) and
// return its full length. Empty when there is no override; in an error state
// this returns the rejected file text (when it could be read).
int  radio_profiles_text(char *out, int cap);

// Validate, save to storage, and activate an override file. The temp file is
// checked before it replaces the old file. On a bad file returns false with
// *count > 0 and line errors; on a storage error returns false with *count = 0
// and err set. The active set and old file stay on any error.
bool radio_profiles_save_file(const char *text, int len, rp_error_t *errors, int max_errors,
                              int *count, char *err, int err_cap);

// Delete the override file and return to the built-ins. err gets a storage
// error. The active set stays if the file cannot be deleted.
bool radio_profiles_clear_file(char *err, int err_cap);

// Factory reset: clear the override and delete its storage files. Returns
// true when the files are gone; on failure the state reports an error.
bool radio_profiles_factory_reset(void);

// Changes on every successful apply_file, storage save/load, and every clear
// that removed an override.
unsigned radio_profiles_generation(void);
