// SPDX-License-Identifier: GPL-3.0-or-later
// ASL3 HTTP registration and stats posting (internet mode only).
// Registration: HTTPS JSON POST to register.allstarlink.org about every
// 180 s; the server answers 200 even on failure, so the body is parsed,
// and more than one attempt per 120 s returns 429.
// The request/response format follows ASL3's res_rpt_http_registrations
// and must be confirmed with a packet capture in Phase 0.
#include "asl_http.h"
#include "config.h"
#include "node_state.h"
#include "links.h"
#include "http_date.h"
#include "sched.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <time.h>
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_app_desc.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "asl";
#define REG_URL        "https://register.allstarlink.org/"
#define STATS_URL      "http://stats.allstarlink.org/uhandler.php"
#define REG_PERIOD_S   180
#define REG_MIN_GAP_S  125  // between requests the server saw: it rate-limits (429)
#define REG_RETRY_S    15   // after a request that never connected (no route yet, DNS)
#define STATS_PERIOD_S 300

static volatile bool s_kick;
void asl_http_kick(void)
{
    s_kick = true;
}

typedef struct {
    char *buf;
    int len, cap;
    char date[40];
} body_t;  // date: the reply's Date header

static esp_err_t on_evt(esp_http_client_event_t *e)
{
    body_t *b = e->user_data;
    if (e->event_id == HTTP_EVENT_ON_HEADER && b && strcasecmp(e->header_key, "Date") == 0)
        strlcpy(b->date, e->header_value, sizeof(b->date));
    if (e->event_id == HTTP_EVENT_ON_DATA && b && b->len + e->data_len < b->cap) {
        memcpy(b->buf + b->len, e->data, e->data_len);
        b->len += e->data_len;
        b->buf[b->len] = 0;
    }
    return ESP_OK;
}

// Returns false only when the request never connected, so the server did not
// see it and a quick retry cannot be rate-limited. At boot the first attempt
// often comes before the route is ready (Ethernet gets its address a few
// seconds after WiFi), and waiting the full gap left the node unregistered
// for two minutes.
static bool do_register(void)
{
    char pw[64];
    if (!g_cfg.node[0] || !secret_get("node_pass", pw, sizeof(pw)) || !pw[0]) {
        snprintf(g_state.reg_msg, sizeof(g_state.reg_msg), "Node number or password not set");
        g_state.reg_ok = false;
        return true;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "port", g_cfg.iax_port);
    cJSON *data = cJSON_AddObjectToObject(root, "data");
    cJSON *nodes = cJSON_AddObjectToObject(data, "nodes");
    cJSON *n = cJSON_AddObjectToObject(nodes, g_cfg.node);
    cJSON_AddStringToObject(n, "node", g_cfg.node);
    cJSON_AddStringToObject(n, "passwd", pw);
    cJSON_AddNumberToObject(n, "remote", 0);
    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    memset(pw, 0, sizeof(pw));
    if (!json) {
        snprintf(g_state.reg_msg, sizeof(g_state.reg_msg), "Out of memory");
        g_state.reg_ok = false;
        return true;
    }

    char resp[512] = { 0 };
    body_t b = { resp, 0, sizeof(resp) };
    esp_http_client_config_t hc = {
        .url = REG_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 10000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_evt,
        .user_data = &b,
    };
    esp_http_client_handle_t c = esp_http_client_init(&hc);
    if (!c) {
        free(json);
        snprintf(g_state.reg_msg, sizeof(g_state.reg_msg), "Out of memory");
        g_state.reg_ok = false;
        return true;
    }
    esp_http_client_set_header(c, "Content-Type", "application/json");
    esp_http_client_set_post_field(c, json, strlen(json));
    esp_err_t err = esp_http_client_perform(c);
    int status = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    free(json);

    // Any real HTTP answer carries the server's time. Used only when NTP has not set the clock.
    time_t server_time;
    if (err == ESP_OK && status >= 200 && status < 500 && http_date_parse(b.date, &server_time))
        sched_clock_set_http(server_time);

    g_state.reg_last_s = uptime_s();
    if (err != ESP_OK) {
        g_state.reg_ok = false;
        snprintf(g_state.reg_msg, sizeof(g_state.reg_msg), "Request failed: %s", esp_err_to_name(err));
    } else if (status == 429) {
        g_state.reg_ok = false;
        snprintf(g_state.reg_msg, sizeof(g_state.reg_msg), "Rate limited (429), will retry");
    } else {
        // success text: "<node> successfully registered @<ip>:<port>."
        bool ok = strstr(resp, "successfully registered") != NULL;
        g_state.reg_ok = ok;
        cJSON *r = cJSON_Parse(resp);
        const cJSON *d = r ? cJSON_GetObjectItem(r, "data") : NULL;
        const char *msg = NULL;
        if (cJSON_IsArray(d) && cJSON_GetArraySize(d) > 0)
            msg = cJSON_GetStringValue(cJSON_GetArrayItem(d, 0));
        snprintf(
            g_state.reg_msg, sizeof(g_state.reg_msg), "%s", msg ? msg : (ok ? "Registered" : "Registration refused"));
        cJSON_Delete(r);
    }
    ESP_LOGI(TAG, "registration: %s", g_state.reg_msg);
    return err != ESP_ERR_HTTP_CONNECT;
}

static void do_stats(uint32_t seq)
{
    // app_rpt statpost: GET with the node's counters in the query string
    char nodes[160] = "";
    links_lock();
    size_t o = 0;
    for (int i = 0; i < MAX_LINKS_HARD && o < sizeof(nodes) - 16; i++) {
        link_t *l = &g_links[i];
        if (l->state != LS_UP || l->kind != LK_NODE)
            continue;
        o += snprintf(nodes + o, sizeof(nodes) - o, "%s%c%s", o ? "," : "", l->mode == LM_MONITOR ? 'R' : 'T', l->node);
    }
    links_unlock();
    const esp_app_desc_t *app = esp_app_get_description();
    char url[512];
    snprintf(url,
             sizeof(url),
             STATS_URL "?node=%s&time=%lu&seqno=%lu&nodes=%s&apprptvers=esp32-allstar-%s&apprptuptime=%lu"
                       "&totalkerchunks=0&totalkeyups=%lu&totaltxtime=%lu&timeouts=%lu&totalexecdcommands=%lu"
                       "&keyed=%d&keytime=0",
             g_cfg.node,
             (unsigned long)time(NULL),
             (unsigned long)seq,
             nodes,
             app->version,
             (unsigned long)uptime_s(),
             (unsigned long)g_state.keyups,
             (unsigned long)(g_state.tx_ms_total / 1000),
             (unsigned long)g_state.timeouts,
             (unsigned long)g_state.cmds,
             g_state.ptt_out ? 1 : 0);
    esp_http_client_config_t hc = { .url = url, .timeout_ms = 8000 };
    esp_http_client_handle_t c = esp_http_client_init(&hc);
    esp_err_t err = esp_http_client_perform(c);
    int status = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    // Say so when the post fails: the stats page says "not reporting" and nothing on the node did. One warning
    // at the first failure, then at most one an hour; one line when it works again.
    static bool failing;
    static uint32_t last_warn_s;
    uint32_t now = uptime_s();
    if (err != ESP_OK || status != 200) {
        if (!failing || now - last_warn_s >= 3600) {
            ESP_LOGW(TAG, "stats post failed: %s, HTTP %d (stats.allstarlink.org will show this node as not reporting)",
                     esp_err_to_name(err), status);
            last_warn_s = now;
        }
        failing = true;
    } else if (failing) {
        ESP_LOGI(TAG, "stats post works again");
        failing = false;
    }
}

static void asl_task(void *arg)
{
    uint32_t last_reg = 0, last_stats = 0, seq = 0;
    bool reg_once = false, retry_soon = false;  // retry_soon: the last request never connected
    char last_ip[16] = "";
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (!g_state.net_up || g_cfg.net_mode != NET_INTERNET)
            continue;
        uint32_t t = uptime_s();
        if (strcmp(last_ip, g_state.ip) != 0) {
            strcpy(last_ip, g_state.ip);
            s_kick = true;
        }
        bool due = !reg_once || t - last_reg >= REG_PERIOD_S || s_kick || retry_soon;
        uint32_t gap = retry_soon ? REG_RETRY_S : REG_MIN_GAP_S;
        if (g_cfg.reg_enable && due && (!reg_once || t - last_reg >= gap)) {
            s_kick = false;
            retry_soon = !do_register();
            last_reg = t;
            reg_once = true;
        }
        if (g_cfg.stats_enable && g_cfg.node[0] && t - last_stats >= STATS_PERIOD_S && reg_once) {
            do_stats(++seq);
            last_stats = t;
        }
    }
}

void asl_http_start(void)
{
    // TLS needs the bigger stack; buffers come from PSRAM (MBEDTLS_EXTERNAL_MEM_ALLOC)
    // priority 0 = same as IDLE, so the idle task is time-sliced in and the task watchdog stays fed while a CPU-bound TLS handshake runs
    xTaskCreatePinnedToCore(asl_task, "reg_stats", 8192, NULL, 0, NULL, 1);
}
