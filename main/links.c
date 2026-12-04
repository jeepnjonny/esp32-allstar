// SPDX-License-Identifier: GPL-3.0-or-later
#include "links.h"
#include "iax2.h"
#include "config.h"
#include "node_state.h"
#include "node_lookup.h"
#include "ulaw.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "links";

EXT_RAM_BSS_ATTR link_t g_links[MAX_LINKS_HARD];   // ~40 KB, kept out of internal RAM
portMUX_TYPE g_link_mux[MAX_LINKS_HARD];
static SemaphoreHandle_t s_lock;
static QueueHandle_t s_req;

void links_lock(void)   { xSemaphoreTakeRecursive(s_lock, portMAX_DELAY); }
void links_unlock(void) { xSemaphoreGiveRecursive(s_lock); }

void links_init(void)
{
    s_lock = xSemaphoreCreateRecursiveMutex();
    for (int i = 0; i < MAX_LINKS_HARD; i++) {
        link_t *l = &g_links[i];
        memset(l, 0, sizeof(*l));
        l->jb = heap_caps_malloc(sizeof(jbuf_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!l->jb) l->jb = malloc(sizeof(jbuf_t));
        jb_init(l->jb);
        portMUX_INITIALIZE(&g_link_mux[i]);
        l->txq = xQueueCreate(6, sizeof(link_txf_t));
    }
}

int links_count_up(void)
{
    int n = 0;
    for (int i = 0; i < MAX_LINKS_HARD; i++) if (g_links[i].state == LS_UP) n++;
    return n;
}

int links_find_node(const char *node)
{
    for (int i = 0; i < MAX_LINKS_HARD; i++)
        if (g_links[i].state != LS_FREE && strcmp(g_links[i].node, node) == 0) return i;
    return -1;
}

int links_alloc(void)
{
    int active = 0;
    for (int i = 0; i < MAX_LINKS_HARD; i++) if (g_links[i].state != LS_FREE) active++;
    if (active >= g_cfg.max_links) return -1;
    for (int i = 0; i < MAX_LINKS_HARD; i++) {
        link_t *l = &g_links[i];
        if (l->state != LS_FREE) continue;
        jbuf_t *jb = l->jb;
        QueueHandle_t q = l->txq;
        memset(l, 0, sizeof(*l));
        l->jb = jb; l->txq = q;
        taskENTER_CRITICAL(LINK_MUX(l));
        jb_init(l->jb);
        taskEXIT_CRITICAL(LINK_MUX(l));
        xQueueReset(l->txq);
        l->created_ms = now_ms();
        return i;
    }
    return -1;
}

void links_free(int i)
{
    link_t *l = &g_links[i];
    l->state = LS_FREE;
    taskENTER_CRITICAL(LINK_MUX(l));
    jb_init(l->jb);
    taskEXIT_CRITICAL(LINK_MUX(l));
    xQueueReset(l->txq);
}

void links_build_linklist(int except, char *out, size_t cap)
{
    // Format used by app_rpt: "L " then comma-separated entries, each a
    // mode letter (T transceive, R receive-only, C connecting) and a node.
    size_t n = snprintf(out, cap, "L ");
    bool first = true;
    for (int i = 0; i < MAX_LINKS_HARD && n < cap; i++) {
        link_t *l = &g_links[i];
        if (i == except || l->state == LS_FREE || l->kind != LK_NODE) continue;
        char m = l->state != LS_UP ? 'C' : (l->mode == LM_MONITOR ? 'R' : 'T');
        n += snprintf(out + n, cap - n, "%s%c%s", first ? "" : ",", m, l->node);
        first = false;
    }
}

// ---- audio side ----------------------------------------------------------

// Audio can arrive while the remote is not talking: app_rpt nodes stream link
// audio continuously and signal keying with RADIO_KEY/UNKEY (announced with
// !NEWKEY!), and phone apps may stream silence for the whole call. A link that
// signals keying is heard only while keyed. Otherwise a node is heard whenever
// audio arrives (old nodes send audio only while keyed), and a phone only while
// there is sound (VOX, 400 ms hang). Treating idle audio as talk held the
// repeater and every other link keyed, and a parrot never heard an unkey.
static bool rx_gate(link_t *l, float peak, uint32_t t)
{
    if (l->uses_key_ctl) return l->rx_key_ctl;
    if (l->kind != LK_PHONE) return true;
    if (peak > 0.004f) l->vox_until_ms = t + 400;          // about -48 dBFS
    return (int32_t)(l->vox_until_ms - t) > 0;
}

bool link_audio_pull(int i, float *out)
{
    link_t *l = &g_links[i];
    if (l->state != LS_UP) return false;
    uint8_t f[JB_FRAME];
    taskENTER_CRITICAL(LINK_MUX(l));
    bool ok = jb_get(l->jb, f);
    taskEXIT_CRITICAL(LINK_MUX(l));
    if (!ok) { l->rx_heard = false; return false; }
    float peak = 0;
    for (int k = 0; k < JB_FRAME; k++) {
        out[k] = ulaw_decode(f[k]) * (1.0f / 32768.0f);
        peak = fmaxf(peak, fabsf(out[k]));
    }
    uint32_t t = now_ms();
    l->rx_heard = rx_gate(l, peak, t);
    if (l->rx_heard) l->last_keyed_ms = t;
    return l->rx_heard;
}

void link_audio_push(int i, const float *in)
{
    link_t *l = &g_links[i];
    if (l->state != LS_UP) return;
    link_txf_t f = { .kind = 0 };
    for (int k = 0; k < JB_FRAME; k++) {
        float v = in[k] * 32767.0f;
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        f.data[k] = ulaw_encode((int16_t)v);
    }
    xQueueSend(l->txq, &f, 0);
}

void link_audio_unkey(int i)
{
    link_t *l = &g_links[i];
    if (l->state != LS_UP) return;
    link_txf_t f = { .kind = 1 };
    xQueueSend(l->txq, &f, 0);
}

// ---- recent link events --------------------------------------------------

#define EV_N 8
static link_event_t s_ev[EV_N];
static uint32_t s_ev_id;
static portMUX_TYPE s_ev_mux = portMUX_INITIALIZER_UNLOCKED;

void link_event(const char *node, bool ok, const char *fmt, ...)
{
    link_event_t e = { .ok = ok, .ms = now_ms() };
    strlcpy(e.node, node, sizeof(e.node));
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e.msg, sizeof(e.msg), fmt, ap);
    va_end(ap);
    taskENTER_CRITICAL(&s_ev_mux);
    e.id = ++s_ev_id;
    s_ev[e.id % EV_N] = e;
    taskEXIT_CRITICAL(&s_ev_mux);
}

int link_events_get(link_event_t *out, int max)
{
    int n = 0;
    taskENTER_CRITICAL(&s_ev_mux);
    uint32_t last = s_ev_id, first = last >= EV_N ? last - EV_N + 1 : 1;
    if (max < EV_N && last - first + 1 > (uint32_t)max) first = last - max + 1;
    for (uint32_t id = first; id <= last && id; id++) out[n++] = s_ev[id % EV_N];
    taskEXIT_CRITICAL(&s_ev_mux);
    return n;
}

// ---- link manager --------------------------------------------------------

typedef enum { RQ_CONNECT, RQ_DISCONNECT, RQ_DISCONNECT_ALL, RQ_INBOUND, RQ_DROPPED } rq_kind_t;
typedef struct {
    rq_kind_t kind;
    char node[12];
    link_mode_t mode;
    bool permanent;
    int idx;
} rq_t;

#define MAX_PERM 4
static struct { char node[12]; link_mode_t mode; uint32_t retry_ms; int backoff_s; } s_perm[MAX_PERM];

static void perm_set(const char *node, link_mode_t mode, bool on)
{
    for (int i = 0; i < MAX_PERM; i++) {
        if (strcmp(s_perm[i].node, node) == 0) {
            if (!on) s_perm[i].node[0] = 0;
            else s_perm[i].mode = mode;
            return;
        }
    }
    if (!on) return;
    for (int i = 0; i < MAX_PERM; i++) {
        if (!s_perm[i].node[0]) {
            strcpy(s_perm[i].node, node);
            s_perm[i].mode = mode;
            s_perm[i].retry_ms = 0;
            s_perm[i].backoff_s = 5;
            return;
        }
    }
}

static bool in_list(const char *list, const char *node)
{
    size_t n = strlen(node);
    const char *p = list;
    while (*p) {
        while (*p == ',' || *p == ' ') p++;
        const char *e = p;
        while (*e && *e != ',' && *e != ' ') e++;
        if ((size_t)(e - p) == n && strncmp(p, node, n) == 0) return true;
        p = e;
    }
    return false;
}

bool node_allowed(const char *node)
{
    if (g_cfg.deny_list[0] && in_list(g_cfg.deny_list, node)) return false;
    if (g_cfg.allow_list[0] && !in_list(g_cfg.allow_list, node)) return false;
    return true;
}

static void do_connect(const char *node, link_mode_t mode, bool permanent)
{
    if (strcmp(node, g_cfg.node) == 0) {
        ESP_LOGW(TAG, "refusing to link to ourselves");
        link_event(node, false, "that is this node's own number");
        return;
    }
    if (!node_allowed(node)) {
        ESP_LOGW(TAG, "node %s blocked by allow/deny list", node);
        link_event(node, false, "blocked by the allow/deny list");
        return;
    }
    links_lock();
    int i = links_find_node(node);
    if (i >= 0) {
        // already linked: a connect changes the mode (ASL behaviour)
        g_links[i].mode = mode;
        g_links[i].permanent = permanent;
        links_unlock();
        link_event(node, true, "already linked, now %s%s", mode == LM_MONITOR ? "monitor" : "transceive",
                   permanent ? ", permanent" : "");
        if (permanent) perm_set(node, mode, true);
        return;
    }
    i = links_alloc();
    if (i < 0) {
        links_unlock();
        ESP_LOGW(TAG, "no free link for %s", node);
        link_event(node, false, "no free link (limit is %d)", g_cfg.max_links);
        return;
    }
    link_t *l = &g_links[i];
    strncpy(l->node, node, sizeof(l->node) - 1);
    l->kind = LK_NODE;
    l->mode = mode;
    l->outbound = true;
    l->permanent = permanent;
    l->state = LS_LOOKUP;
    links_unlock();
    if (permanent) perm_set(node, mode, true);

    struct sockaddr_in a;
    bool ok = node_lookup(node, &a);
    links_lock();
    if (l->state == LS_LOOKUP && strcmp(l->node, node) == 0) {
        if (!ok) {
            ESP_LOGW(TAG, "lookup failed for %s", node);
            link_event(node, false, "lookup failed: node unknown or not registered");
            links_free(i);
        }
        else { l->addr = a; iax2_place_call(i); }
    }
    links_unlock();
}

static void do_inbound(int idx)
{
    links_lock();
    link_t *l = &g_links[idx];
    if (l->state != LS_AUTH_PENDING) { links_unlock(); return; }
    char node[12];
    strcpy(node, l->node);
    struct sockaddr_in from = l->addr;
    links_unlock();

    bool ok = node_allowed(node);
    struct sockaddr_in a;
    if (ok) ok = node_lookup(node, &a) && a.sin_addr.s_addr == from.sin_addr.s_addr;
    if (!ok) {
        ESP_LOGW(TAG, "inbound %s from %s rejected (address check)", node, inet_ntoa(from.sin_addr));
        link_event(node, false, "inbound call refused (address check)");
    }

    links_lock();
    if (l->state == LS_AUTH_PENDING && strcmp(l->node, node) == 0) {
        if (ok) iax2_accept(idx);
        else iax2_reject(idx, "Address does not match node registration");
    }
    links_unlock();
}

static void linkmgr_task(void *arg)
{
    // Auto-connect after the network has had a moment to come up.
    uint32_t boot_connect_at = now_ms() + 8000;
    bool boot_done = false;
    rq_t r;
    for (;;) {
        if (xQueueReceive(s_req, &r, pdMS_TO_TICKS(500)) == pdTRUE) {
            switch (r.kind) {
            case RQ_CONNECT:  do_connect(r.node, r.mode, r.permanent); break;
            case RQ_INBOUND:  do_inbound(r.idx); break;
            case RQ_DISCONNECT:
                perm_set(r.node, 0, false);
                links_lock();
                { int i = links_find_node(r.node); if (i >= 0) iax2_hangup(i, "Disconnected"); }
                links_unlock();
                break;
            case RQ_DISCONNECT_ALL:
                for (int i = 0; i < MAX_PERM; i++) s_perm[i].node[0] = 0;
                links_lock();
                for (int i = 0; i < MAX_LINKS_HARD; i++)
                    if (g_links[i].state != LS_FREE) iax2_hangup(i, "Disconnected");
                links_unlock();
                break;
            case RQ_DROPPED:
                for (int i = 0; i < MAX_PERM; i++)
                    if (strcmp(s_perm[i].node, r.node) == 0) {
                        s_perm[i].retry_ms = now_ms() + s_perm[i].backoff_s * 1000;
                        if (s_perm[i].backoff_s < 120) s_perm[i].backoff_s *= 2;
                    }
                break;
            }
        }
        uint32_t t = now_ms();
        if (!boot_done && (int32_t)(t - boot_connect_at) >= 0 && (g_state.net_up)) {
            boot_done = true;
            if (g_cfg.autoconnect[0]) {
                ESP_LOGI(TAG, "auto-connecting %s", g_cfg.autoconnect);
                do_connect(g_cfg.autoconnect, g_cfg.autoconnect_mon ? LM_MONITOR : LM_TRANSCEIVE, true);
            }
        }
        // permanent links: reconnect when dropped
        for (int i = 0; i < MAX_PERM; i++) {
            if (!s_perm[i].node[0] || !g_state.net_up) continue;
            links_lock();
            bool present = links_find_node(s_perm[i].node) >= 0;
            links_unlock();
            if (present) { s_perm[i].backoff_s = 5; continue; }
            if (s_perm[i].retry_ms == 0) s_perm[i].retry_ms = t + 5000;
            if ((int32_t)(t - s_perm[i].retry_ms) >= 0) {
                s_perm[i].retry_ms = t + s_perm[i].backoff_s * 1000;
                if (s_perm[i].backoff_s < 120) s_perm[i].backoff_s *= 2;
                char node[12]; strcpy(node, s_perm[i].node);
                do_connect(node, s_perm[i].mode, true);
            }
        }
    }
}

void linkmgr_start(void)
{
    s_req = xQueueCreate(16, sizeof(rq_t));
    xTaskCreatePinnedToCore(linkmgr_task, "link_mgr", 6144, NULL, 8, NULL, 0);
}

static void post(rq_t *r) { if (s_req) xQueueSend(s_req, r, pdMS_TO_TICKS(50)); }

void linkmgr_connect(const char *node, link_mode_t mode, bool permanent)
{
    rq_t r = { .kind = RQ_CONNECT, .mode = mode, .permanent = permanent };
    strncpy(r.node, node, sizeof(r.node) - 1);
    post(&r);
}

void linkmgr_disconnect(const char *node)
{
    rq_t r = { .kind = RQ_DISCONNECT };
    strncpy(r.node, node, sizeof(r.node) - 1);
    post(&r);
}

void linkmgr_disconnect_all(void) { rq_t r = { .kind = RQ_DISCONNECT_ALL }; post(&r); }
void linkmgr_inbound_check(int idx) { rq_t r = { .kind = RQ_INBOUND, .idx = idx }; post(&r); }

void linkmgr_link_dropped(const char *node, bool was_permanent)
{
    if (!was_permanent) return;
    rq_t r = { .kind = RQ_DROPPED };
    strncpy(r.node, node, sizeof(r.node) - 1);
    post(&r);
}
