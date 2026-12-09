// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "cJSON.h"
#include "esp_netif.h"

enum { NET_IF_WIFI, NET_IF_ETH };

void  wifi_start(void);
void  wifi_start_portal(void);           // bring up the setup access point
bool  wifi_set_credentials(const char *ssid, const char *pass);
cJSON *wifi_scan_json(void);
// An interface got an address (ip) or lost it (NULL). Updates net_up and
// the node's reported IP (Ethernet wins when both are up).
void  net_iface_ip(int iface, const char *ip);
const char *net_iface_get_ip(int iface);   // "" while that interface has no address
// Apply the static IP settings to this netif (no-op when set to DHCP).
void  net_apply_static(esp_netif_t *n);
