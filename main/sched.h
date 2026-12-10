// SPDX-License-Identifier: GPL-3.0-or-later
// Scheduler: up to SCHED_MAX entries that run DTMF commands or macros, speak
// a voice phrase or send CW at set times (sched_core.c holds the rules, this
// file runs them on the node). Entries are kept in NVS key "sched" as JSON,
// apart from the main settings. Everything here is safe to call from any
// task; the run loop is its own low-priority task, so audio never waits on it.
#pragma once
#include <stdbool.h>
#include <time.h>
#include "cJSON.h"
#include "sched_core.h"

// ---- the clock -------------------------------------------------------------
// Where the time of day came from, least to most trusted. NTP always wins;
// the AllStarLink server's Date header beats a browser; neither replaces NTP.
typedef enum { SCHED_CLK_NONE, SCHED_CLK_KEPT, SCHED_CLK_BROWSER, SCHED_CLK_HTTP, SCHED_CLK_NTP } sched_clk_t;

sched_clk_t sched_clock_src(void);
const char *sched_clock_name(void);          // "none" | "kept" | "browser" | "http" | "ntp"
bool        sched_clock_valid(void);         // the time of day is known
void        sched_clock_ntp(void);           // SNTP has set the clock (wifi.c)
// The web page's time. False (clock untouched) when NTP already set it or t is not a sane date.
bool        sched_clock_set_browser(time_t t);
// The time from a server's HTTP Date header (asl_http.c). Replaces none, kept,
// browser and older http times, never NTP; a clock already within 2 s is not stepped.
bool        sched_clock_set_http(time_t t);
void        sched_clock_restart(void);       // the time zone changed: forget what ran, recompute next runs

// ---- control ---------------------------------------------------------------
void sched_init(void);                       // after config_init() and control_init(); starts the task
bool sched_running(void);                    // sched_enable setting and not switched off by DTMF
// The master switch (the sched_enable setting, saved). Switching on also
// clears a DTMF "scheduler off".
bool sched_set_enable(bool on, char *err, int el);
// Run entry i (0-based) now, whatever its on flag and the master switch.
bool sched_run_now(int i, char *err, int el);

// ---- entries as JSON (see the API in the user guide) ------------------------
// Check an array of entries without changing anything / replace all entries
// and save them. err names the first bad entry ("entry 3: ...", counted from 1).
bool   sched_check_json(const cJSON *arr, char *err, int el);
bool   sched_set_json(const cJSON *arr, char *err, int el);
cJSON *sched_entries_json(void);             // the entries only: settings export and the NVS copy
cJSON *sched_api_json(void);                 // GET /api/sched
cJSON *sched_status_json(void);              // the "sched" object of the status
cJSON *sched_preview_json(const cJSON *entry);   // next 3 runs of an unsaved entry, or {"error"}
