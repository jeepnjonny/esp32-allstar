// SPDX-License-Identifier: GPL-3.0-or-later
#include "dash_stats.h"
#include "dash_core.h"
#include "config.h"
#include "node_state.h"
#include "links.h"
#include <string.h>
#include <stdio.h>
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CPU_EVERY_MS    1000
#define HEALTH_EVERY_MS 30000

// One spinlock for all three logs: writers are the web push task (activity,
// health) and the command task (DTMF); readers are the web server task.
// Every critical section is a short copy; JSON is built outside it.
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static act_log_t s_act;
static dlog_t s_dlog;
static hl_t s_hl;
static uint32_t s_hl_ms;      // when the newest health sample was taken
static int s_dtmf_slot = -1;  // the command being run, for its result
static volatile int s_cpu[2];

// CPU load per core: the share of the last second the idle task did not run
static uint32_t s_cpu_us, s_cpu_idle[2], s_cpu_ms, s_hl_next_ms;

void dash_stats_init(void)
{
    act_init(&s_act);
    dlog_init(&s_dlog);
    hl_init(&s_hl);
    s_cpu_us = (uint32_t)esp_timer_get_time();
    for (int c = 0; c < 2; c++)
        s_cpu_idle[c] = (uint32_t)ulTaskGetIdleRunTimeCounterForCore(c);
    s_cpu_ms = now_ms();
    s_hl_next_ms = s_cpu_ms + CPU_EVERY_MS;  // first sample once there is a CPU reading
}

int dash_cpu(int core)
{
    return core >= 0 && core < 2 ? s_cpu[core] : 0;
}

static void measure_cpu(uint32_t t)
{
    uint32_t us = (uint32_t)esp_timer_get_time();
    uint32_t wall = us - s_cpu_us;  // unsigned: survives the 32-bit counters wrapping
    s_cpu_us = us;
    for (int c = 0; c < 2; c++) {
        uint32_t idle = (uint32_t)ulTaskGetIdleRunTimeCounterForCore(c);
        uint32_t d = idle - s_cpu_idle[c];
        s_cpu_idle[c] = idle;
        int busy = wall ? 100 - (int)((uint64_t)d * 100 / wall) : 0;
        s_cpu[c] = busy < 0 ? 0 : busy > 100 ? 100 : busy;
    }
    s_cpu_ms = t;
}

static void sample_health(uint32_t t)
{
    int rssi = g_state.sta_up ? g_state.rssi : -128;
    int mv = g_state.vin_mv > 0 ? g_state.vin_mv * 122 / 22 : 0;  // same divider as status
    int cpu = s_cpu[0] > s_cpu[1] ? s_cpu[0] : s_cpu[1];
    uint32_t heap_kb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
    uint32_t psram_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024;
    portENTER_CRITICAL(&s_mux);
    hl_add(&s_hl, (uint16_t)mv, rssi, heap_kb, psram_kb, cpu);
    s_hl_ms = t;
    portEXIT_CRITICAL(&s_mux);
}

void dash_poll(void)
{
    uint32_t t = now_ms();

    // Who is keyed now: the names are copied first so the links lock is held only briefly.
    char who[3 + MAX_LINKS_HARD][12];
    int n = 0;
    if (g_state.port[0].rx_active)
        strcpy(who[n++], "Port 1");
    if (g_cfg.p2_role != P2_OFF && g_state.port[1].rx_active)
        strcpy(who[n++], "Port 2");
    if (g_cfg.kmic_enable && g_state.mic_ptt)
        strcpy(who[n++], "Mic");
    links_lock();
    for (int i = 0; i < MAX_LINKS_HARD; i++) {
        const link_t *l = &g_links[i];
        if (l->state != LS_UP)
            continue;
        bool recent = l->rx_voice_ms && t - l->rx_voice_ms < 200;  // same test as status_json
        if (l->uses_key_ctl ? l->rx_key_ctl : recent && l->rx_heard)
            snprintf(who[n++], sizeof(who[0]), "%s", l->node);
    }
    links_unlock();
    portENTER_CRITICAL(&s_mux);
    for (int i = 0; i < n; i++)
        act_seen(&s_act, who[i], t);
    act_poll_end(&s_act, t);
    portEXIT_CRITICAL(&s_mux);

    if (t - s_cpu_ms >= CPU_EVERY_MS)
        measure_cpu(t);
    if ((int32_t)(t - s_hl_next_ms) >= 0) {
        sample_health(t);
        s_hl_next_ms = t + HEALTH_EVERY_MS;
    }
}

// ---- DTMF log (command task) -------------------------------------------------------

void dash_dtmf_begin(cmd_src_t src, const char *digits)
{
    portENTER_CRITICAL(&s_mux);
    s_dtmf_slot = dlog_add(&s_dlog, now_ms(), src, digits);
    portEXIT_CRITICAL(&s_mux);
}

void dash_dtmf_mask(int keep)
{
    portENTER_CRITICAL(&s_mux);
    dlog_mask(&s_dlog, s_dtmf_slot, keep);
    portEXIT_CRITICAL(&s_mux);
}

void dash_dtmf_result(bool ok, const char *what)
{
    portENTER_CRITICAL(&s_mux);
    dlog_result(&s_dlog, s_dtmf_slot, ok, what);
    s_dtmf_slot = -1;
    portEXIT_CRITICAL(&s_mux);
}

// ---- JSON for GET /api/dash ---------------------------------------------------------

void dash_seqs(uint32_t *act, uint32_t *dtmf, uint32_t *hl)
{
    // single-word reads: no lock needed
    *act = s_act.seq;
    *dtmf = s_dlog.seq;
    *hl = s_hl.seq;
}

static const char *src_name(int src)
{
    switch (src) {
    case CMD_SRC_RF:
        return "radio";
    case CMD_SRC_RF2:
        return "radio2";
    case CMD_SRC_WEB:
        return "web";
    case CMD_SRC_PHONE:
        return "phone";
    case CMD_SRC_LINK:
        return "link";
    case CMD_SRC_INTERNAL:
        return "internal";
    case CMD_SRC_SCHED:
        return "sched";
    default:
        return "?";
    }
}

static cJSON *json_act(void)
{
    act_entry_t e[ACT_N];
    portENTER_CRITICAL(&s_mux);
    uint32_t seq = s_act.seq;
    int n = act_get(&s_act, e, ACT_N);
    portEXIT_CRITICAL(&s_mux);
    uint32_t t = now_ms();
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "seq", seq);
    cJSON *items = cJSON_AddArrayToObject(j, "items");
    for (int i = 0; i < n; i++) {
        cJSON *row = cJSON_CreateArray();
        uint32_t end = e[i].end_ms ? e[i].end_ms : t;
        cJSON_AddItemToArray(row, cJSON_CreateString(e[i].who));
        cJSON_AddItemToArray(row, cJSON_CreateNumber((t - e[i].start_ms) / 1000));
        cJSON_AddItemToArray(row, cJSON_CreateNumber((end - e[i].start_ms) / 100 / 10.0));  // seconds, one decimal
        cJSON_AddItemToArray(row, cJSON_CreateNumber(e[i].end_ms ? 0 : 1));
        cJSON_AddItemToArray(items, row);
    }
    return j;
}

static cJSON *json_dtmf(void)
{
    dlog_entry_t e[DLOG_N];
    portENTER_CRITICAL(&s_mux);
    uint32_t seq = s_dlog.seq;
    int n = dlog_get(&s_dlog, e, DLOG_N);
    portEXIT_CRITICAL(&s_mux);
    uint32_t t = now_ms();
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "seq", seq);
    cJSON *items = cJSON_AddArrayToObject(j, "items");
    for (int i = 0; i < n; i++) {
        cJSON *row = cJSON_CreateArray();
        cJSON_AddItemToArray(row, cJSON_CreateNumber((t - e[i].ms) / 1000));
        cJSON_AddItemToArray(row, cJSON_CreateString(src_name(e[i].src)));
        cJSON_AddItemToArray(row, cJSON_CreateString(e[i].digits));
        cJSON_AddItemToArray(row, cJSON_CreateBool(e[i].ok));
        cJSON_AddItemToArray(row, cJSON_CreateString(e[i].result));
        cJSON_AddItemToArray(items, row);
    }
    return j;
}

static cJSON *json_health(void)
{
    hl_sample_t s[HL_N];
    portENTER_CRITICAL(&s_mux);
    uint32_t seq = s_hl.seq, taken = s_hl_ms;
    int n = hl_get(&s_hl, s, HL_N);
    portEXIT_CRITICAL(&s_mux);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "seq", seq);
    cJSON_AddNumberToObject(j, "every_s", HEALTH_EVERY_MS / 1000);
    cJSON_AddNumberToObject(j, "age_s", n ? (now_ms() - taken) / 1000 : 0);
    cJSON *v = cJSON_AddArrayToObject(j, "v"), *r = cJSON_AddArrayToObject(j, "rssi");
    cJSON *h = cJSON_AddArrayToObject(j, "heap"), *c = cJSON_AddArrayToObject(j, "cpu");
    cJSON *ps = cJSON_AddArrayToObject(j, "psram");
    for (int i = 0; i < n; i++) {
        cJSON_AddItemToArray(v, cJSON_CreateNumber(s[i].supply_mv));
        cJSON_AddItemToArray(r, s[i].rssi == -128 ? cJSON_CreateNull() : cJSON_CreateNumber(s[i].rssi));
        cJSON_AddItemToArray(h, cJSON_CreateNumber(s[i].heap_kb));
        cJSON_AddItemToArray(ps, cJSON_CreateNumber(s[i].psram_kb));
        cJSON_AddItemToArray(c, cJSON_CreateNumber(s[i].cpu));
    }
    return j;
}

cJSON *dash_json(const char *kind)
{
    if (strcmp(kind, "act") == 0)
        return json_act();
    if (strcmp(kind, "dtmf") == 0)
        return json_dtmf();
    if (strcmp(kind, "health") == 0)
        return json_health();
    return NULL;
}
