// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

typedef enum { OTA_IDLE, OTA_DOWNLOADING, OTA_WRITING, OTA_DONE, OTA_ERROR } ota_state_t;

void   ota_init(void);                 // at boot, after NVS: report the last update's outcome
void   ota_health_tick(void);          // every 250 ms: keep or roll back a new image

// Upload path (web.c feeds the request body). begin drops links and waits
// for PTT; write checks the image header before anything goes to flash;
// finish verifies, selects the new image and reboots.
typedef struct ota_up ota_up_t;
ota_up_t *ota_up_begin(size_t total, char *err, size_t n);
bool   ota_up_write(ota_up_t *u, const uint8_t *data, size_t len, char *err, size_t n);
bool   ota_up_finish(ota_up_t *u, char *err, size_t n);   // frees u
void   ota_up_abort(ota_up_t *u, const char *why);         // frees u

cJSON *ota_check_json(void);           // ask GitHub for the latest release
bool   ota_install_latest(char *err, size_t n);   // download it in the background
bool   ota_switch_other(char *err, size_t n);     // boot the other slot's version
bool   ota_prepare(char *err, size_t n);
cJSON *ota_info_json(void);            // versions, last result, progress
