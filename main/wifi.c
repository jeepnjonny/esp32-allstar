// SPDX-License-Identifier: GPL-3.0-or-later
// WiFi station with power save off and no background scans, plus a SoftAP
// setup portal ("ASL-<node>") with a catch-all DNS so phones open the
// setup page. The portal comes up when no network is configured, when the
// network has been down for 3 minutes, or when the button is held.
// Also tracks which interface (WiFi or the Ethernet add-on) is up.
#include "wifi.h"
#include "config.h"
#include "node_state.h"
#include "logbuf.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_sntp.h"
#include "sched.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "wifi";
static esp_netif_t *s_sta, *s_ap;
static bool s_have_creds, s_portal;
static volatile bool s_scanning;  // hold off STA reconnects while a scan runs
static uint32_t s_down_since;
static char s_if_ip[2][16];

void net_iface_ip(int iface, const char *ip)
{
    if (iface < 0 || iface > 1)
        return;
    bool was_up = g_state.net_up;
    if (ip && ip[0])
        strlcpy(s_if_ip[iface], ip, sizeof(s_if_ip[iface]));
    else
        s_if_ip[iface][0] = 0;
    g_state.sta_up = s_if_ip[NET_IF_WIFI][0] != 0;
    g_state.eth_up = s_if_ip[NET_IF_ETH][0] != 0;
    const char *use = g_state.eth_up ? s_if_ip[NET_IF_ETH] : s_if_ip[NET_IF_WIFI];
    strlcpy(g_state.ip, use, sizeof(g_state.ip));
    g_state.net_up = use[0] != 0;
    if (was_up && !g_state.net_up)
        s_down_since = now_ms();
    if (ip && ip[0])
        ESP_LOGI(TAG, "%s up, IP %s", iface == NET_IF_ETH ? "Ethernet" : "WiFi", ip);
}

const char *net_iface_get_ip(int iface)
{
    return (iface == NET_IF_WIFI || iface == NET_IF_ETH) ? s_if_ip[iface] : "";
}

void net_apply_static(esp_netif_t *n)
{
    if (!g_cfg.static_ip || !g_cfg.ip[0])
        return;
    esp_netif_dhcpc_stop(n);
    esp_netif_ip_info_t ii = { 0 };
    ii.ip.addr = ipaddr_addr(g_cfg.ip);
    ii.netmask.addr = ipaddr_addr(g_cfg.netmask);
    ii.gw.addr = ipaddr_addr(g_cfg.gateway);
    esp_netif_set_ip_info(n, &ii);
    if (g_cfg.dns[0]) {
        esp_netif_dns_info_t d = { .ip.type = ESP_IPADDR_TYPE_V4 };
        d.ip.u_addr.ip4.addr = ipaddr_addr(g_cfg.dns);
        esp_netif_set_dns_info(n, ESP_NETIF_DNS_MAIN, &d);
    }
}

// the station joins WiFi unless the node is set to Ethernet only
static bool sta_wanted(void)
{
    return s_have_creds && g_cfg.net_iface != IFACE_ETH;
}

static void dns_task(void *arg)
{
    // answer every A query with our AP address (192.168.4.1)
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
        ESP_LOGE(TAG, "dns bind failed");
        vTaskDelete(NULL);
    }
    uint8_t b[512];
    for (;;) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(s, b, sizeof(b) - 16, 0, (struct sockaddr *)&from, &fl);
        if (n < 12 || !s_portal)
            continue;
        int q = 12;
        while (q < n && b[q])
            q += b[q] + 1;
        q += 5;  // zero byte + type + class
        if (q > n)
            continue;
        b[2] = 0x81;
        b[3] = 0x80;  // response, RD+RA
        b[6] = 0;
        b[7] = 1;  // one answer
        b[8] = b[9] = b[10] = b[11] = 0;
        uint8_t ans[16] = { 0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1 };
        memcpy(b + q, ans, sizeof(ans));
        sendto(s, b, q + sizeof(ans), 0, (struct sockaddr *)&from, fl);
    }
}

void wifi_start_portal(void)
{
    if (s_portal)
        return;
    s_portal = true;
    g_state.ap_mode = true;
    char ssid[32];
    if (g_cfg.node[0])
        snprintf(ssid, sizeof(ssid), "ASL-%.20s", g_cfg.node);
    else {
        uint8_t mac[6];
        esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
        snprintf(ssid, sizeof(ssid), "ASL-%02X%02X", mac[4], mac[5]);
    }
    wifi_config_t ap = { 0 };
    strncpy((char *)ap.ap.ssid, ssid, sizeof(ap.ap.ssid));
    ap.ap.ssid_len = strlen(ssid);
    ap.ap.channel = 6;
    ap.ap.max_connection = 2;
    ap.ap.authmode = WIFI_AUTH_OPEN;  // setup only; the admin password is set on the first page
    // APSTA even without credentials: scans need the station interface,
    // and the setup page scans for networks. The idle STA does not connect.
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_AP, &ap);
    ESP_LOGW(TAG, "setup portal up: SSID %s, http://192.168.4.1/", ssid);
    static bool dns_started;
    if (!dns_started) {
        dns_started = true;
        xTaskCreatePinnedToCore(dns_task, "cap_dns", 3072, NULL, 4, NULL, 0);
    }
}

static void stop_portal(void)
{
    if (!s_portal)
        return;
    s_portal = false;
    g_state.ap_mode = false;
    esp_wifi_set_mode(WIFI_MODE_STA);
    ESP_LOGI(TAG, "setup portal closed");
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START && sta_wanted()) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        net_iface_ip(NET_IF_WIFI, NULL);
        if (sta_wanted() && !s_scanning)
            esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        char ip[16];
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&e->ip_info.ip));
        esp_wifi_set_ps(WIFI_PS_NONE);
        net_iface_ip(NET_IF_WIFI, ip);
        // leave the portal up for a minute so a phone in setup sees success
    }
}

bool wifi_set_credentials(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0] || strlen(ssid) > 31 || (pass && strlen(pass) > 63))
        return false;
    secret_set("wifi_ssid", ssid);
    secret_set("wifi_pass", pass ? pass : "");
    wifi_config_t sta = { 0 };
    memcpy(sta.sta.ssid, ssid, strnlen(ssid, sizeof(sta.sta.ssid)));
    if (pass)
        memcpy(sta.sta.password, pass, strnlen(pass, sizeof(sta.sta.password)));
    sta.sta.scan_method = WIFI_FAST_SCAN;
    sta.sta.threshold.authmode = pass && pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    s_have_creds = true;
    esp_wifi_set_mode(s_portal ? WIFI_MODE_APSTA : WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &sta);
    esp_wifi_disconnect();
    if (sta_wanted())
        esp_wifi_connect();
    return true;
}

cJSON *wifi_scan_json(void)
{
    cJSON *a = cJSON_CreateArray();
    wifi_scan_config_t sc = { .show_hidden = false };
    s_scanning = true;
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    bool paused = false;
    if (err == ESP_ERR_WIFI_STATE) {
        // the station is mid-connect (e.g. retrying a lost network): pause it
        paused = true;
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(100));
        err = esp_wifi_scan_start(&sc, true);
    }
    s_scanning = false;
    if (paused && sta_wanted())
        esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
        return a;
    }
    // records come back strongest first; keep the first of each SSID
    uint16_t n = 32;
    wifi_ap_record_t *recs = calloc(n, sizeof(*recs));
    if (!recs) {
        esp_wifi_clear_ap_list();
        return a;
    }
    if (esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK) {
        int out = 0;
        for (int i = 0; i < n && out < 20; i++) {
            if (!recs[i].ssid[0])
                continue;
            bool dup = false;
            for (int j = 0; j < i && !dup; j++)
                dup = !strcmp((char *)recs[i].ssid, (char *)recs[j].ssid);
            if (dup)
                continue;
            out++;
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "ssid", (char *)recs[i].ssid);
            cJSON_AddNumberToObject(o, "rssi", recs[i].rssi);
            cJSON_AddBoolToObject(o, "secure", recs[i].authmode != WIFI_AUTH_OPEN);
            cJSON_AddItemToArray(a, o);
        }
    }
    free(recs);
    return a;
}

static void on_time_sync(struct timeval *tv)
{
    (void)tv;
    bool first = false;
    static bool done;
    if (!done) {
        done = first = true;
    }
    logbuf_clock_ok();
    sched_clock_ntp();
    if (first)
        ESP_LOGI(TAG, "clock set by NTP");
}

// WiFi transmit power cap. Lower power means smaller current spikes on
// the supply and less RF getting into the radio audio; 17 dBm is plenty
// for a node near its access point. The driver takes 0.25 dBm steps.
static void apply_tx_power(void)
{
    static int applied = -1;
    if (applied == g_cfg.wifi_tx_dbm)
        return;
    if (esp_wifi_set_max_tx_power(g_cfg.wifi_tx_dbm * 4) == ESP_OK)
        applied = g_cfg.wifi_tx_dbm;
}

static void wifi_monitor(void *arg)
{
    uint32_t portal_close_at = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        apply_tx_power();  // picks up a changed setting within a second
        if (g_state.net_up) {
            wifi_ap_record_t ap;
            if (g_state.sta_up && esp_wifi_sta_get_ap_info(&ap) == ESP_OK)
                g_state.rssi = ap.rssi;
            if (s_portal && (s_have_creds || g_state.eth_up)) {
                if (!portal_close_at)
                    portal_close_at = now_ms() + 60000;
                else if ((int32_t)(now_ms() - portal_close_at) > 0) {
                    stop_portal();
                    portal_close_at = 0;
                }
            }
        } else {
            portal_close_at = 0;
            // WiFi only and nothing configured: right away. Ethernet gets
            // 30 s to come up first. Otherwise after 3 minutes down.
            uint32_t wait = sta_wanted() ? 180000 : g_cfg.net_iface == IFACE_WIFI ? 0 : 30000;
            if (!s_portal && now_ms() - s_down_since > wait)
                wifi_start_portal();
        }
    }
}

void wifi_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_sta = esp_netif_create_default_wifi_sta();
    s_ap = esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(s_sta, g_cfg.hostname[0] ? g_cfg.hostname : "allstar-node");
    // the static address belongs to the main interface: WiFi in WiFi mode,
    // Ethernet otherwise (eth.c applies it there; backup WiFi uses DHCP)
    if (g_cfg.net_iface == IFACE_WIFI)
        net_apply_static(s_sta);
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);

    char ssid[33], pass[65];
    s_have_creds = secret_get("wifi_ssid", ssid, sizeof(ssid)) && ssid[0];
    secret_get("wifi_pass", pass, sizeof(pass));
    esp_wifi_set_mode(WIFI_MODE_STA);
    if (s_have_creds) {
        wifi_config_t sta = { 0 };
        memcpy(sta.sta.ssid, ssid, strnlen(ssid, sizeof(sta.sta.ssid)));
        memcpy(sta.sta.password, pass, strnlen(pass, sizeof(sta.sta.password)));
        sta.sta.scan_method = WIFI_FAST_SCAN;
        esp_wifi_set_config(WIFI_IF_STA, &sta);
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_ps(WIFI_PS_NONE);
    s_down_since = now_ms();
    if (!s_have_creds && g_cfg.net_iface == IFACE_WIFI)
        wifi_start_portal();

    setenv("TZ", g_cfg.tz, 1);
    tzset();
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, g_cfg.ntp[0] ? g_cfg.ntp : "pool.ntp.org");
    esp_sntp_set_time_sync_notification_cb(on_time_sync);
    esp_sntp_init();
    xTaskCreatePinnedToCore(wifi_monitor, "wifi_mon", 3072, NULL, 4, NULL, 0);
}
