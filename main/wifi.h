// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "cJSON.h"

void  wifi_start(void);
void  wifi_start_portal(void);           // bring up the setup access point
bool  wifi_set_credentials(const char *ssid, const char *pass);
cJSON *wifi_scan_json(void);
