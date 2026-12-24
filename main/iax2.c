// SPDX-License-Identifier: GPL-3.0-or-later
// IAX2 endpoint for AllStar links and phone apps: one UDP socket for all
// calls, reliable full frames with retransmission, mini voice frames,
// call tokens, MD5 auth, app_rpt text messages and radio key signalling.
#include "iax2.h"
#include "iax2_proto.h"
#include "config.h"
#include "node_state.h"
#include "commands.h"
#include "control.h"
#include "authlimit.h"
#include "setup_mode.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_random.h"
#include "esp_rom_md5.h"
#include "mbedtls/md.h"
#include "freertos/task.h"

static const char *TAG = "iax2";
static int s_sock = -1;
static uint8_t s_token_key[16];

#define PING_MS         10000
#define LINKLIST_MS     10000
#define RX_TIMEOUT_MS   60000
#define CALL_TIMEOUT_MS 15000

static inline link_t *L(int i)
{
    return &g_links[i];
}

static uint32_t call_ts(link_t *l)
{
    uint32_t t = now_ms() - l->t0_ms;
    return t ? t : 1;
}

static void sendto_addr(const struct sockaddr_in *a, const uint8_t *b, size_t n)
{
    if (s_sock >= 0)
        sendto(s_sock, b, n, 0, (const struct sockaddr *)a, sizeof(*a));
}

static void retx_add(link_t *l, uint8_t oseq, const uint8_t *b, size_t n)
{
    for (int i = 0; i < RETX_SLOTS; i++) {
        retx_t *r = &l->retx[i];
        if (r->used)
            continue;
        if (n > sizeof(r->buf))
            return;
        r->used = true;
        r->oseq = oseq;
        r->tries = 0;
        r->len = n;
        r->next_ms = now_ms() + 400;
        memcpy(r->buf, b, n);
        return;
    }
    ESP_LOGW(TAG, "retransmit queue full for %s", l->node);
}

static void retx_ack_upto(link_t *l, uint8_t peer_iseq)
{
    // peer_iseq is the next sequence number the peer expects from us:
    // every frame with oseq before it has arrived.
    for (int i = 0; i < RETX_SLOTS; i++) {
        retx_t *r = &l->retx[i];
        if (r->used && (int8_t)(r->oseq - peer_iseq) < 0)
            r->used = false;
    }
}

static void send_full_ts(link_t *l, uint32_t ts, uint8_t type, uint32_t sub, const uint8_t *p, size_t n)
{
    uint8_t b[320];
    if (n > sizeof(b) - 12)
        return;
    bool counts = iax_frame_counts_seq(type, sub);
    size_t len = iax_build_full(b, l->lcall, l->rcall, ts, l->oseq, l->iseq, type, sub, p, n);
    sendto_addr(&l->addr, b, len);
    if (counts) {
        retx_add(l, l->oseq, b, len);
        l->oseq++;
    }
}

static void send_full(link_t *l, uint8_t type, uint32_t sub, const uint8_t *p, size_t n)
{
    send_full_ts(l, call_ts(l), type, sub, p, n);
}

static void send_ack(link_t *l, uint32_t ts)
{
    uint8_t b[12];
    size_t len = iax_build_full(b, l->lcall, l->rcall, ts, l->oseq, l->iseq, IAX_FT_IAX, IAX_ACK, NULL, 0);
    sendto_addr(&l->addr, b, len);
}

static void send_vnak(link_t *l)
{
    uint8_t b[12];
    size_t len = iax_build_full(b, l->lcall, l->rcall, call_ts(l), l->oseq, l->iseq, IAX_FT_IAX, IAX_VNAK, NULL, 0);
    sendto_addr(&l->addr, b, len);
}

// Reply outside any call (CALLTOKEN, PONG to POKE, INVAL, REJECT).
static void send_apathetic(const struct sockaddr_in *a,
                           uint16_t scall,
                           uint16_t dcall,
                           uint32_t ts,
                           uint8_t oseq,
                           uint8_t iseq,
                           uint32_t sub,
                           const uint8_t *p,
                           size_t n)
{
    uint8_t b[300];
    size_t len = iax_build_full(b, scall, dcall, ts, oseq, iseq, IAX_FT_IAX, sub, p, n);
    sendto_addr(a, b, len);
}

static uint16_t new_callno(void)
{
    for (;;) {
        uint16_t c = 1 + (esp_random() % 32766);
        bool used = false;
        for (int i = 0; i < MAX_LINKS_HARD; i++)
            if (g_links[i].state != LS_FREE && g_links[i].lcall == c)
                used = true;
        if (!used)
            return c;
    }
}

static void md5_hex(const char *a, const char *b, char out[33])
{
    md5_context_t ctx;
    uint8_t d[16];
    esp_rom_md5_init(&ctx);
    esp_rom_md5_update(&ctx, a, strlen(a));
    esp_rom_md5_update(&ctx, b, strlen(b));
    esp_rom_md5_final(d, &ctx);
    for (int i = 0; i < 16; i++)
        sprintf(out + 2 * i, "%02x", d[i]);
}

// ---- call tokens -----------------------------------------------------------

static void token_make(const struct sockaddr_in *a, uint32_t t, char *out, size_t cap)
{
    uint8_t mac[32];
    uint8_t msg[10];
    memcpy(msg, &a->sin_addr.s_addr, 4);
    memcpy(msg + 4, &a->sin_port, 2);
    memcpy(msg + 6, &t, 4);
    mbedtls_md_hmac(
        mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), s_token_key, sizeof(s_token_key), msg, sizeof(msg), mac);
    snprintf(out,
             cap,
             "%lu?%02x%02x%02x%02x%02x%02x%02x%02x",
             (unsigned long)t,
             mac[0],
             mac[1],
             mac[2],
             mac[3],
             mac[4],
             mac[5],
             mac[6],
             mac[7]);
}

static bool token_check(const struct sockaddr_in *a, const uint8_t *tok, size_t n)
{
    char s[64], want[64];
    if (n == 0 || n >= sizeof(s))
        return false;
    memcpy(s, tok, n);
    s[n] = 0;
    uint32_t t = strtoul(s, NULL, 10);
    uint32_t now = uptime_s();
    if (now - t > 60)
        return false;
    token_make(a, t, want, sizeof(want));
    return strcmp(s, want) == 0;
}

// ---- outbound --------------------------------------------------------------

static void send_new(link_t *l)
{
    uint8_t ies[300];
    iax_ies_t w;
    iax_ies_init(&w, ies, sizeof(ies));
    iax_ie_u16(&w, IAX_IE_VERSION, IAX_PROTO_VERSION);
    iax_ie_str(&w, IAX_IE_CALLED_NUMBER, l->node);
    iax_ie_str(&w, IAX_IE_CALLING_NUMBER, g_cfg.node);
    iax_ie_str(&w, IAX_IE_CALLING_NAME, g_cfg.callsign[0] ? g_cfg.callsign : g_cfg.node);
    iax_ie_str(&w, IAX_IE_USERNAME, "radio");
    iax_ie_u32(&w, IAX_IE_CAPABILITY, IAX_FMT_ULAW);
    iax_ie_u32(&w, IAX_IE_FORMAT, IAX_FMT_ULAW);
    iax_ie_raw(&w, IAX_IE_CALLTOKEN, l->token, l->token_len);
    l->oseq = 0;
    l->iseq = 0;
    l->rcall = 0;
    memset(l->retx, 0, sizeof(l->retx));
    send_full(l, IAX_FT_IAX, IAX_NEW, ies, w.len);
}

void iax2_place_call(int idx)
{
    link_t *l = L(idx);
    l->lcall = new_callno();
    l->rcall = 0;
    l->t0_ms = now_ms();
    l->token_len = 0;
    l->state = LS_CALLING;
    l->created_ms = now_ms();
    l->last_rx_ms = now_ms();
    ESP_LOGI(TAG, "calling %s at %s:%d", l->node, IP_STR(l->addr.sin_addr), ntohs(l->addr.sin_port));
    send_new(l);
}

// ---- common call control ---------------------------------------------------

// a complete DTMF command from a phone app or a linked node (iax2 task,
// links lock held)
static void on_link_cmd(const char *cmd, void *ctx)
{
    link_t *l = ctx;
    if (l->kind == LK_PHONE) {
        if (!g_cfg.dtmf_phone) {
            ESP_LOGW(TAG, "command %s from phone %s ignored (phone commands are off)", cmd, l->node);
            return;
        }
        ESP_LOGI(TAG, "command from phone %s", l->node);
        commands_submit(cmd, CMD_SRC_PHONE);
    } else {
        if (!g_cfg.dtmf_link) {
            ESP_LOGW(TAG, "command %s from node %s ignored (commands from linked nodes are off)", cmd, l->node);
            return;
        }
        ESP_LOGI(TAG, "command from node %s", l->node);
        commands_submit(cmd, CMD_SRC_LINK);
    }
}

static void link_up(link_t *l)
{
    l->state = LS_UP;
    l->up_ms = now_ms();
    l->last_rx_ms = now_ms();
    l->last_ping_ms = now_ms();
    l->last_ll_ms = 0;  // send a link list right away
    ESP_LOGI(TAG,
             "link %s up (%s, %s)",
             l->node,
             l->outbound ? "out" : "in",
             l->kind == LK_PHONE ? "phone" : link_mode_name(l->mode));
    link_event(l->node,
               true,
               "connected (%s, %s)",
               l->outbound ? "outbound" : "inbound",
               l->kind == LK_PHONE ? "phone" : link_mode_name(l->mode));
    // app_rpt announces CONNECTED when its own call is answered; an incoming
    // node link is announced only when it drops
    if (l->kind == LK_NODE && l->outbound) {
        char t[24], v[112];
        snprintf(t, sizeof(t), "%s CON", l->node);
        snprintf(v, sizeof(v), "N%s rpt/connected-to N%s", l->node, g_cfg.node);  // app_rpt CONNECTED
        telem_say(t, v);
    }
    dtmf_cmd_init(&l->dcmd, on_link_cmd, l);
    if (l->kind == LK_NODE && !l->sent_newkey) {
        static const char nk[] = "!NEWKEY!";
        send_full(l, IAX_FT_TEXT, 0, (const uint8_t *)nk, sizeof(nk));
        l->sent_newkey = true;
    }
}

static void drop(int idx, const char *why)
{
    link_t *l = L(idx);
    ESP_LOGI(TAG, "link %s closed: %s", l->node, why);
    link_event(l->node, false, "%s %s", l->state == LS_UP ? "closed:" : "failed:", why);
    bool perm = l->permanent, was_up = l->state == LS_UP;
    bool announce = l->kind == LK_NODE && !l->silent_drop;
    bool outbound = l->outbound;
    char node[12];
    strcpy(node, l->node);
    links_free(idx);
    // app_rpt telemetry: REMDISC for a link that was up (unless another call
    // to the same node is still there), CONNFAIL for a call that never came
    // up. A permanent link retrying quietly is not announced each time.
    if (announce && was_up && links_find_node(node) < 0) {
        char t[24], v[40];
        snprintf(t, sizeof(t), "%s DIS", node);
        snprintf(v, sizeof(v), "N%s rpt/remote_disc", node);
        telem_say(t, v);
    } else if (announce && !was_up && outbound && !perm) {
        char t[24], v[40];
        snprintf(t, sizeof(t), "%s FAIL", node);
        snprintf(v, sizeof(v), "N%s rpt/connection_failed", node);
        telem_say(t, v);
    }
    linkmgr_link_dropped(node, perm);
}

void iax2_hangup(int idx, const char *cause)
{
    link_t *l = L(idx);
    if (l->state == LS_FREE)
        return;
    // app_rpt tells a linked node the drop is on purpose, so its
    // permanent-link retries stop (DISCSTR)
    if (l->state == LS_UP && l->kind == LK_NODE)
        iax2_send_text(idx, "!!DISCONNECT!!");
    if (l->state != LS_LOOKUP && l->rcall) {
        uint8_t ies[80];
        iax_ies_t w;
        iax_ies_init(&w, ies, sizeof(ies));
        iax_ie_str(&w, IAX_IE_CAUSE, cause);
        iax_ie_u8(&w, IAX_IE_CAUSECODE, 16);
        send_full(l, IAX_FT_IAX, IAX_HANGUP, ies, w.len);
    }
    drop(idx, cause);
}

void iax2_reject(int idx, const char *cause)
{
    link_t *l = L(idx);
    uint8_t ies[96];
    iax_ies_t w;
    iax_ies_init(&w, ies, sizeof(ies));
    iax_ie_str(&w, IAX_IE_CAUSE, cause);
    iax_ie_u8(&w, IAX_IE_CAUSECODE, 21);  // call rejected
    send_full(l, IAX_FT_IAX, IAX_REJECT, ies, w.len);
    l->permanent = false;
    drop(idx, cause);
}

void iax2_accept(int idx)
{
    link_t *l = L(idx);
    uint8_t ies[16];
    iax_ies_t w;
    iax_ies_init(&w, ies, sizeof(ies));
    iax_ie_u32(&w, IAX_IE_FORMAT, IAX_FMT_ULAW);
    send_full(l, IAX_FT_IAX, IAX_ACCEPT, ies, w.len);
    send_full(l, IAX_FT_CONTROL, IAX_CTL_ANSWER, NULL, 0);
    // the node checked out: an older link to it (from its old address) is stale
    for (int i = 0; i < MAX_LINKS_HARD; i++)
        if (i != idx && L(i)->state != LS_FREE && L(i)->kind != LK_PHONE && strcmp(L(i)->node, l->node) == 0)
            drop(i, "replaced by new call");
    link_up(l);
}

void iax2_send_text(int idx, const char *text)
{
    link_t *l = L(idx);
    if (l->state != LS_UP)
        return;
    send_full(l, IAX_FT_TEXT, 0, (const uint8_t *)text, strlen(text) + 1);
}

// One DTMF digit for a linked node's command parser, the way app_rpt sends
// it ("D <dest> <src> <seq> <digit>" as a text frame).
void iax2_send_link_dtmf(int idx, char digit)
{
    static unsigned seq;
    link_t *l = L(idx);
    if (l->state != LS_UP || l->kind != LK_NODE)
        return;
    char t[64];
    snprintf(t, sizeof(t), "D %.11s %.11s %u %c", l->node, g_cfg.node[0] ? g_cfg.node : "0", ++seq, digit);
    iax2_send_text(idx, t);
}

void iax2_send_dtmf(int idx, char digit)
{
    link_t *l = L(idx);
    if (l->state != LS_UP)
        return;
    send_full(l, IAX_FT_DTMF_END, (uint8_t)digit, NULL, 0);
}

// ---- inbound NEW -----------------------------------------------------------

static const cfg_phone_t *find_phone(const char *user)
{
    if (!user[0])
        return NULL;
    for (int i = 0; i < CFG_MAX_PHONES; i++)
        if (g_cfg.phones[i].enabled && strcmp(g_cfg.phones[i].user, user) == 0)
            return &g_cfg.phones[i];
    return NULL;
}

// Rejections and junk come from the internet, so they are logged at most
// once every 2 s each: a flood must not fill the log or the console.
static uint32_t s_last_ignored;
static bool log_ok(uint32_t *last)
{
    uint32_t t = now_ms();
    if (*last && t - *last < 2000)
        return false;
    *last = t ? t : 1;
    return true;
}

static void reject_new(const struct sockaddr_in *a, const iax_frame_t *f, const char *cause)
{
    uint8_t ies[96];
    iax_ies_t w;
    iax_ies_init(&w, ies, sizeof(ies));
    iax_ie_str(&w, IAX_IE_CAUSE, cause);
    iax_ie_u8(&w, IAX_IE_CAUSECODE, 21);
    send_apathetic(a, 1, f->scall, f->ts, 0, 1, IAX_REJECT, ies, w.len);
    static uint32_t last;
    if (log_ok(&last))
        ESP_LOGW(TAG, "rejected call from %s:%u: %s", IP_STR(a->sin_addr), ntohs(a->sin_port), cause);
}

// ---- phone registration ------------------------------------------------------
// Phone apps (DVSwitch Mobile, Zoiper) register before they call, and an app
// that gets no REGACK never places the call. The node has no use for the
// registration itself (phones call in; the node never calls them), so it is
// stateless: the MD5 challenge is an HMAC of the phone's address and a 30 s
// time slot, and the second REGREQ is checked against the current and the
// previous slot.

static void reg_reply(const struct sockaddr_in *a, const iax_frame_t *f, uint32_t sub, const uint8_t *ies, size_t n)
{
    send_apathetic(a, 1, f->scall, f->ts, f->iseq, f->oseq + 1, sub, ies, n);
}

static void reg_reject(const struct sockaddr_in *a, const iax_frame_t *f, const char *user, const char *cause)
{
    uint8_t ies[96];
    iax_ies_t w;
    iax_ies_init(&w, ies, sizeof(ies));
    iax_ie_str(&w, IAX_IE_CAUSE, cause);
    iax_ie_u8(&w, IAX_IE_CAUSECODE, 29);
    reg_reply(a, f, IAX_REGREJ, ies, w.len);
    static uint32_t last_reg;
    if (log_ok(&last_reg))
        ESP_LOGW(TAG, "registration from %s user '%s' refused: %s", IP_STR(a->sin_addr), user, cause);
}

static void handle_regreq(const struct sockaddr_in *a, const iax_frame_t *f)
{
    iax_ies_parsed_t ie;
    if (!iax_parse_ies(f->payload, f->plen, &ie))
        return;
    if (ie.has_calltoken && ie.calltoken_len == 0) {
        char tok[48];
        token_make(a, uptime_s(), tok, sizeof(tok));
        uint8_t ies[64];
        iax_ies_t w;
        iax_ies_init(&w, ies, sizeof(ies));
        iax_ie_str(&w, IAX_IE_CALLTOKEN, tok);
        send_apathetic(a, 1, f->scall, f->ts, f->iseq, f->oseq + 1, IAX_CALLTOKEN, ies, w.len);
        return;
    }
    if (ie.has_calltoken ? !token_check(a, ie.calltoken, ie.calltoken_len) : g_cfg.require_token) {
        reg_reject(a, f, ie.username, ie.has_calltoken ? "Invalid call token" : "Call token required");
        return;
    }
    const cfg_phone_t *ph = find_phone(ie.username);
    if (!ph) {
        reg_reject(a, f, ie.username, "Unknown or disabled user");
        return;
    }
    // Both steps check the lock: the challenge stays valid for a minute, so a
    // lock that only stopped step 1 would still allow unlimited guesses.
    if (authlimit_blocked(a->sin_addr.s_addr)) {
        reg_reject(a, f, ph->user, "Too many attempts, wait 5 minutes");
        return;
    }
    char key[PHONE_KEY_MAX], pw[64];
    phone_secret_key(ph->user, key);
    if (!secret_get(key, pw, sizeof(pw)) || !pw[0]) {
        reg_reject(a, f, ph->user, "No password set");
        return;
    }

    uint32_t slot = uptime_s() / 30;
    char ch[48];
    uint8_t ies[128];
    iax_ies_t w;
    iax_ies_init(&w, ies, sizeof(ies));
    if (!ie.md5_result[0]) {
        token_make(a, slot, ch, sizeof(ch));
        iax_ie_u16(&w, IAX_IE_AUTHMETHODS, IAX_AUTH_MD5);
        iax_ie_str(&w, IAX_IE_CHALLENGE, ch);
        iax_ie_str(&w, IAX_IE_USERNAME, ph->user);
        reg_reply(a, f, IAX_REGAUTH, ies, w.len);
        return;
    }
    bool ok = false;
    for (int k = 0; k < 2 && !ok; k++) {
        char h[33];
        token_make(a, slot - k, ch, sizeof(ch));
        md5_hex(ch, pw, h);
        ok = strcasecmp(h, ie.md5_result) == 0;
    }
    if (!ok) {
        authlimit_fail(a->sin_addr.s_addr);
        reg_reject(a, f, ph->user, "Wrong password");
        return;
    }
    authlimit_ok(a->sin_addr.s_addr);

    uint16_t refresh = ie.refresh < 60 ? 60 : ie.refresh > 3600 ? 3600 : ie.refresh;
    iax_ie_str(&w, IAX_IE_USERNAME, ph->user);
    iax_ie_u16(&w, IAX_IE_REFRESH, refresh);
    time_t now = time(NULL);
    struct tm tm;
    if (gmtime_r(&now, &tm) && tm.tm_year >= 120) {  // clock set by SNTP
        uint32_t dt = (uint32_t)(tm.tm_sec / 2) | (uint32_t)tm.tm_min << 5 | (uint32_t)tm.tm_hour << 11 |
                      (uint32_t)tm.tm_mday << 16 | (uint32_t)(tm.tm_mon + 1) << 21 | (uint32_t)(tm.tm_year - 100) << 25;
        iax_ie_u32(&w, IAX_IE_DATETIME, dt);
    }
    reg_reply(a, f, IAX_REGACK, ies, w.len);
    ESP_LOGI(TAG,
             "phone user '%s' %s from %s:%u",
             ph->user,
             f->subclass == IAX_REGREL ? "unregistered" : "registered",
             IP_STR(a->sin_addr),
             ntohs(a->sin_port));
}

static void handle_new(const struct sockaddr_in *a, const iax_frame_t *f)
{
    // retransmitted NEW for a call we already have: re-ACK it
    for (int i = 0; i < MAX_LINKS_HARD; i++) {
        link_t *l = L(i);
        if (l->state != LS_FREE && !l->outbound && l->rcall == f->scall &&
            l->addr.sin_addr.s_addr == a->sin_addr.s_addr && l->addr.sin_port == a->sin_port) {
            send_ack(l, f->ts);
            return;
        }
    }
    iax_ies_parsed_t ie;
    if (!iax_parse_ies(f->payload, f->plen, &ie))
        return;

    if (ie.has_calltoken && ie.calltoken_len == 0) {
        char tok[48];
        token_make(a, uptime_s(), tok, sizeof(tok));
        uint8_t ies[64];
        iax_ies_t w;
        iax_ies_init(&w, ies, sizeof(ies));
        iax_ie_str(&w, IAX_IE_CALLTOKEN, tok);
        send_apathetic(a, 1, f->scall, f->ts, f->iseq, f->oseq + 1, IAX_CALLTOKEN, ies, w.len);
        return;
    }
    if (ie.has_calltoken) {
        if (!token_check(a, ie.calltoken, ie.calltoken_len)) {
            reject_new(a, f, "Invalid call token");
            return;
        }
    } else if (g_cfg.require_token) {
        reject_new(a, f, "Call token required");
        return;
    }
    if (ie.has_capability && !(ie.capability & IAX_FMT_ULAW) && !(ie.has_format && ie.format == IAX_FMT_ULAW)) {
        reject_new(a, f, "No compatible codec (ulaw required)");
        return;
    }
    if (ie.called_number[0] && g_cfg.node[0] && strcmp(ie.called_number, g_cfg.node) != 0) {
        reject_new(a, f, "No such node");
        return;
    }

    if (setup_mode_active()) {
        reject_new(a, f, "Node is in radio setup");
        return;
    }
    const cfg_phone_t *ph = find_phone(ie.username);
    if (ph && authlimit_blocked(a->sin_addr.s_addr)) {
        reject_new(a, f, "Too many attempts, wait 5 minutes");
        return;
    }
    if (!ph && !ie.calling_number[0]) {
        reject_new(a, f, "Calling node number missing");
        return;
    }
    // app_rpt cop,49 (and cop,3, transmitter off) refuse incoming node links
    if (!ph && (g_ctl.no_incoming || g_ctl.tx_disabled)) {
        reject_new(a, f, "Node is not accepting connections");
        return;
    }

    const char *who = ph ? ph->user : ie.calling_number;
    int dup = links_find_node(who);
    if (dup >= 0 && !ph && L(dup)->addr.sin_addr.s_addr == a->sin_addr.s_addr) {
        // the same node at the same address is reconnecting: drop the stale call.
        // A call from a different address waits for the address check, and
        // replaces the old link in iax2_accept() only if that check passes;
        // otherwise anyone could knock a link off by claiming its number.
        drop(dup, "replaced by new call");
    }
    int idx = links_alloc();
    if (idx < 0) {
        reject_new(a, f, "Too many links");
        return;
    }
    link_t *l = L(idx);
    l->addr = *a;
    l->lcall = new_callno();
    l->rcall = f->scall;
    l->iseq = 1;  // consumed their NEW (oseq 0)
    l->oseq = 0;
    l->t0_ms = now_ms();
    l->last_rx_ms = now_ms();
    l->outbound = false;
    l->mode = LM_TRANSCEIVE;
    strlcpy(l->node, who, sizeof(l->node));
    send_ack(l, f->ts);

    if (ph) {
        l->kind = LK_PHONE;
        strlcpy(l->name, ph->callsign[0] ? ph->callsign : ph->user, sizeof(l->name));
        snprintf(l->challenge, sizeof(l->challenge), "%09lu", (unsigned long)(esp_random() % 1000000000u));
        uint8_t ies[96];
        iax_ies_t w;
        iax_ies_init(&w, ies, sizeof(ies));
        iax_ie_u16(&w, IAX_IE_AUTHMETHODS, IAX_AUTH_MD5);
        iax_ie_str(&w, IAX_IE_CHALLENGE, l->challenge);
        iax_ie_str(&w, IAX_IE_USERNAME, ph->user);
        send_full(l, IAX_FT_IAX, IAX_AUTHREQ, ies, w.len);
        l->state = LS_AUTH_PENDING;
        ESP_LOGI(TAG, "phone login from %s user %s", IP_STR(a->sin_addr), ph->user);
    } else {
        l->kind = LK_NODE;
        l->state = LS_AUTH_PENDING;
        ESP_LOGI(TAG, "inbound link from node %s at %s", who, IP_STR(a->sin_addr));
        linkmgr_inbound_check(idx);
    }
}

// ---- per-call frames -------------------------------------------------------

// DTMF from a linked node: "D <dest> <src> <seq> <digit>". Digits for this
// node (or for "0", any node) go to this link's command collector; digits
// for a node linked here are passed on to it, like app_rpt does.
static void link_dtmf_text(int idx, const char *t)
{
    link_t *l = L(idx);
    char dest[12], src[12], d;
    if (l->kind != LK_NODE || l->state != LS_UP)
        return;
    if (!dtmf_link_parse(t, dest, sizeof(dest), src, sizeof(src), &d)) {
        ESP_LOGD(TAG, "bad DTMF text from %s: %s", l->node, t);
        return;
    }
    if (g_cfg.node[0] && strcmp(src, g_cfg.node) == 0)
        return;  // our own, come back round
    if (strcmp(dest, "0") == 0 || (g_cfg.node[0] && strcmp(dest, g_cfg.node) == 0)) {
        ESP_LOGD(TAG, "DTMF %c from node %s (via %s)", d, src, l->node);
        dtmf_cmd_digit(&l->dcmd, d, now_ms());
        return;
    }
    // for another node: to that node if it's linked here, otherwise to every
    // other linked node (app_rpt distribute_to_all_links)
    int j = links_find_node(dest);
    if (j >= 0 && j != idx && L(j)->kind == LK_NODE) {
        iax2_send_text(j, t);
        return;
    }
    for (int k = 0; k < MAX_LINKS_HARD; k++)
        if (k != idx && L(k)->kind == LK_NODE && L(k)->state == LS_UP && strcmp(L(k)->node, src) != 0)
            iax2_send_text(k, t);
}

static void handle_text(int idx, const char *t)
{
    link_t *l = L(idx);
    // app_rpt announces key/unkey signalling at link-up: older nodes with
    // !NEWKEY!, ASL3 nodes with !NEWKEY1!. Missing the second form left a
    // streaming node (a parrot, say) shown as RX until its first RADIO_KEY.
    if (strncmp(t, "!NEWKEY!", 8) == 0 || strncmp(t, "!NEWKEY1!", 9) == 0) {
        l->newkey = true;
        l->uses_key_ctl = true;  // keying comes from RADIO_KEY/UNKEY, not from audio
        if (!l->sent_newkey) {
            iax2_send_text(idx, "!NEWKEY!");
            l->sent_newkey = true;
        }
    } else if (strcmp(t, "!!DISCONNECT!!") == 0) {
        // the other end is dropping this link on purpose: don't redial it
        ESP_LOGI(TAG, "node %s is disconnecting", l->node);
        l->permanent = false;
        linkmgr_stop_retry(l->node);
    } else if (t[0] == 'L' && (t[1] == ' ' || t[1] == 0)) {
        strlcpy(l->linklist, t[1] ? t + 2 : "", sizeof(l->linklist));
    } else if (t[0] == 'D' && t[1] == ' ') {
        link_dtmf_text(idx, t);
    } else if (strncmp(t, "!DISCONNECT!", 12) == 0) {
        iax2_hangup(idx, "Remote disconnect");
    } else {
        ESP_LOGD(TAG, "text from %s: %s", l->node, t);
    }
}

static void rx_voice(link_t *l, uint32_t ts, const uint8_t *p, size_t n)
{
    if (l->state != LS_UP)
        return;
    l->rx_voice_ms = now_ms();  // last_keyed_ms is set by the gate in links.c
    l->rx_frames++;
    taskENTER_CRITICAL(LINK_MUX(l));
    jb_arrival(l->jb, ts, now_ms());  // per packet, for the Link quality tile
    for (size_t off = 0; off + JB_FRAME <= n; off += JB_FRAME, ts += 20)
        jb_put(l->jb, ts, p + off);
    taskEXIT_CRITICAL(LINK_MUX(l));
}

// IAX-class subframes: call setup, auth, pings and hangup.
static void handle_iax_ies(int idx, const iax_frame_t *f)
{
    link_t *l = L(idx);
    iax_ies_parsed_t ie;
    iax_parse_ies(f->payload, f->plen, &ie);
    switch (f->subclass) {
    case IAX_PING:
        send_full_ts(l, f->ts, IAX_FT_IAX, IAX_PONG, NULL, 0);
        break;
    case IAX_LAGRQ:
        send_full_ts(l, f->ts, IAX_FT_IAX, IAX_LAGRP, NULL, 0);
        break;
    case IAX_PONG:
    case IAX_LAGRP:
        send_ack(l, f->ts);
        l->rtt_ms = call_ts(l) - f->ts;
        break;
    case IAX_ACCEPT:
        send_ack(l, f->ts);
        if (l->state == LS_CALLING) {
            if (ie.has_format && ie.format != IAX_FMT_ULAW) {
                iax2_hangup(idx, "Codec not supported");
                return;
            }
            link_up(l);
        }
        break;
    case IAX_AUTHREQ: {
        send_ack(l, f->ts);
        // Only a call we placed may ask for our password. Answering on an inbound
        // link would hand node_pass (the AllStarLink registration password) to
        // any caller, and never in plain text: MD5 only.
        if (!l->outbound || l->state != LS_CALLING)
            break;
        if (!(ie.authmethods & IAX_AUTH_MD5)) {
            iax2_hangup(idx, "Unsupported auth method");
            return;
        }
        char pw[64], h[33];
        secret_get("node_pass", pw, sizeof(pw));
        uint8_t ies[96];
        iax_ies_t w;
        iax_ies_init(&w, ies, sizeof(ies));
        md5_hex(ie.challenge, pw, h);
        memset(pw, 0, sizeof(pw));
        iax_ie_str(&w, IAX_IE_MD5_RESULT, h);
        send_full(l, IAX_FT_IAX, IAX_AUTHREP, ies, w.len);
        break;
    }
    case IAX_AUTHREP: {
        send_ack(l, f->ts);
        if (l->state != LS_AUTH_PENDING || l->kind != LK_PHONE)
            break;
        char key[PHONE_KEY_MAX], secret[64], h[33];
        phone_secret_key(l->node, key);
        if (!secret_get(key, secret, sizeof(secret)) || !secret[0]) {
            iax2_reject(idx, "No password set");
            return;
        }
        md5_hex(l->challenge, secret, h);
        if (strcasecmp(h, ie.md5_result) != 0) {
            authlimit_fail(l->addr.sin_addr.s_addr);
            ESP_LOGW(TAG, "phone user %s: bad password", l->node);
            iax2_reject(idx, "Authentication failed");
            return;
        }
        authlimit_ok(l->addr.sin_addr.s_addr);
        iax2_accept(idx);
        break;
    }
    case IAX_HANGUP:
    case IAX_REJECT:
        send_ack(l, f->ts);
        ESP_LOGI(TAG, "%s from %s: %s", f->subclass == IAX_HANGUP ? "hangup" : "reject", l->node, ie.cause);
        drop(idx, f->subclass == IAX_HANGUP ? "remote hangup" : "rejected");
        return;
    default:
        send_ack(l, f->ts);
        break;
    }
}

// Control subframes: radio key/unkey, answer and hangup.
static void handle_control_frame(int idx, const iax_frame_t *f)
{
    link_t *l = L(idx);
    send_ack(l, f->ts);
    if (f->subclass == IAX_CTL_RADIO_KEY) {
        if (!l->uses_key_ctl)
            ESP_LOGI(TAG, "%s %s signals keying with key/unkey", l->kind == LK_PHONE ? "phone" : "node", l->node);
        l->uses_key_ctl = true;
        l->rx_key_ctl = true;
        l->last_keyed_ms = now_ms();
    } else if (f->subclass == IAX_CTL_RADIO_UNKEY)
        l->rx_key_ctl = false;
    else if (f->subclass == IAX_CTL_HANGUP)
        drop(idx, "remote hangup");
    else if (f->subclass == IAX_CTL_ANSWER && l->state == LS_CALLING)
        link_up(l);
}

static void handle_full(int idx, const iax_frame_t *f)
{
    link_t *l = L(idx);
    l->last_rx_ms = now_ms();
    retx_ack_upto(l, f->iseq);

    if (f->type == IAX_FT_IAX && f->subclass == IAX_ACK)
        return;
    if (f->type == IAX_FT_IAX && f->subclass == IAX_CALLTOKEN) {
        // our NEW needs a token: resend it with the one supplied
        iax_ies_parsed_t ie;
        if (l->state == LS_CALLING && iax_parse_ies(f->payload, f->plen, &ie) && ie.has_calltoken) {
            l->token_len = ie.calltoken_len < sizeof(l->token) ? ie.calltoken_len : sizeof(l->token);
            memcpy(l->token, ie.calltoken, l->token_len);
            send_new(l);
        }
        return;
    }
    if (f->type == IAX_FT_IAX && f->subclass == IAX_VNAK) {
        for (int i = 0; i < RETX_SLOTS; i++)
            if (l->retx[i].used)
                l->retx[i].next_ms = 0;
        return;
    }
    if (f->type == IAX_FT_IAX && f->subclass == IAX_INVAL) {
        drop(idx, "INVAL from peer");
        return;
    }

    if (iax_frame_counts_seq(f->type, f->subclass)) {
        int8_t d = (int8_t)(f->oseq - l->iseq);
        if (d < 0) {
            send_ack(l, f->ts);
            return;
        }  // duplicate
        if (d > 0) {
            send_vnak(l);
            return;
        }  // gap: ask for resend
        l->iseq++;
    }

    switch (f->type) {
    case IAX_FT_IAX:
        handle_iax_ies(idx, f);
        break;
    case IAX_FT_CONTROL:
        handle_control_frame(idx, f);
        break;
    case IAX_FT_VOICE:
        send_ack(l, f->ts);
        if (f->subclass != IAX_FMT_ULAW)
            break;
        l->rx_ts_full = f->ts;
        rx_voice(l, f->ts, f->payload, f->plen);
        break;
    case IAX_FT_TEXT: {
        send_ack(l, f->ts);
        char t[200];
        size_t n = f->plen < sizeof(t) - 1 ? f->plen : sizeof(t) - 1;
        memcpy(t, f->payload, n);
        t[n] = 0;
        handle_text(idx, t);
        break;
    }
    case IAX_FT_DTMF_END: {
        send_ack(l, f->ts);
        char d = (char)f->subclass;
        // phones key commands this way; linked AllStar nodes send DTMF as
        // "D" text frames instead (link_dtmf_text), so these are only logged
        if (l->kind == LK_PHONE) {
            ESP_LOGD(TAG, "DTMF %c from phone %s", d, l->node);
            if (l->state == LS_UP)
                dtmf_cmd_digit(&l->dcmd, d, now_ms());
        } else {
            ESP_LOGI(TAG, "DTMF frame %c from node %s ignored (nodes send DTMF as text)", d, l->node);
        }
        break;
    }
    default:
        send_ack(l, f->ts);
        break;
    }
}

static void handle_mini(int idx, const iax_frame_t *f)
{
    link_t *l = L(idx);
    l->last_rx_ms = now_ms();
    // rebuild the 32-bit timestamp from the last full voice frame
    uint32_t ts = (l->rx_ts_full & 0xFFFF0000u) | f->ts;
    if ((int32_t)(ts - l->rx_ts_full) < -0x8000)
        ts += 0x10000;
    rx_voice(l, ts, f->payload, f->plen);
}

static void handle_packet(const struct sockaddr_in *a, const uint8_t *b, size_t n)
{
    iax_frame_t f;
    if (!iax_parse(b, n, &f))
        return;
    links_lock();
    if (!f.full) {
        for (int i = 0; i < MAX_LINKS_HARD; i++) {
            link_t *l = L(i);
            if (l->state == LS_UP && l->rcall == f.scall && l->addr.sin_addr.s_addr == a->sin_addr.s_addr) {
                handle_mini(i, &f);
                break;
            }
        }
    } else if (f.type == IAX_FT_IAX && (f.subclass == IAX_REGREQ || f.subclass == IAX_REGREL)) {
        // a release (app closing) is authenticated and acknowledged the same way
        handle_regreq(a, &f);
    } else if (f.dcall == 0 || (f.type == IAX_FT_IAX && f.subclass == IAX_NEW)) {
        if (f.type == IAX_FT_IAX && f.subclass == IAX_NEW)
            handle_new(a, &f);
        else if (f.type == IAX_FT_IAX && f.subclass == IAX_POKE)
            send_apathetic(a, 1, f.scall, f.ts, 0, 1, IAX_PONG, NULL, 0);
        else if (log_ok(&s_last_ignored))
            ESP_LOGW(TAG,
                     "ignored frame type %u subclass %lu from %s:%u",
                     f.type,
                     (unsigned long)f.subclass,
                     IP_STR(a->sin_addr),
                     ntohs(a->sin_port));
    } else {
        int found = -1;
        for (int i = 0; i < MAX_LINKS_HARD; i++) {
            link_t *l = L(i);
            if (l->state != LS_FREE && l->state != LS_LOOKUP && l->lcall == f.dcall &&
                l->addr.sin_addr.s_addr == a->sin_addr.s_addr) {
                found = i;
                break;
            }
        }
        if (found >= 0) {
            link_t *l = L(found);
            // first real reply to our NEW gives us the peer's call number
            // (a CALLTOKEN reply comes from a placeholder call number)
            if (l->rcall == 0 && !(f.type == IAX_FT_IAX && f.subclass == IAX_CALLTOKEN))
                l->rcall = f.scall;
            handle_full(found, &f);
        } else if (!(f.type == IAX_FT_IAX && (f.subclass == IAX_ACK || f.subclass == IAX_INVAL ||
                                              f.subclass == IAX_HANGUP || f.subclass == IAX_REJECT))) {
            send_apathetic(a, f.dcall, f.scall, f.ts, f.iseq, f.oseq, IAX_INVAL, NULL, 0);
        }
    }
    links_unlock();
}

// ---- periodic work ---------------------------------------------------------

static void send_voice(link_t *l, const uint8_t *data)
{
    uint32_t t = call_ts(l);
    t -= t % 20;
    if (!l->voice_started || (int32_t)(t - l->voice_ts) > 100)
        l->voice_ts = t;  // new talk spurt
    uint32_t ts = l->voice_ts;
    if (!l->voice_started || (ts & 0xFFFF0000u) != (l->last_tx_full_ts & 0xFFFF0000u)) {
        send_full_ts(l, ts, IAX_FT_VOICE, IAX_FMT_ULAW, data, JB_FRAME);
        l->last_tx_full_ts = ts;
        l->voice_started = true;
    } else {
        uint8_t b[4 + JB_FRAME];
        size_t len = iax_build_mini(b, l->lcall, ts & 0xFFFF, data, JB_FRAME);
        sendto_addr(&l->addr, b, len);
    }
    l->voice_ts += 20;
    l->tx_frames++;
}

// Audio from the mixer to the links. Runs in its own task, woken by the
// audio task as soon as a frame is queued (iax2_kick), so link audio goes
// out with no polling delay and nothing wakes up while the links are quiet.
static TaskHandle_t s_tx_task;

void iax2_kick(void)
{
    if (s_tx_task)
        xTaskNotifyGive(s_tx_task);
}

static void tx_task(void *arg)
{
    esp_task_wdt_add(NULL);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));  // a frame, or a watchdog tick
        esp_task_wdt_reset();
        links_lock();
        for (int i = 0; i < MAX_LINKS_HARD; i++) {
            link_t *l = L(i);
            if (l->state == LS_FREE)
                continue;
            link_txf_t fr;
            while (xQueueReceive(l->txq, &fr, 0) == pdTRUE) {
                if (l->state != LS_UP || s_sock < 0)
                    continue;
                if (fr.kind == 0) {
                    if (!l->tx_keyed) {
                        send_full(l, IAX_FT_CONTROL, IAX_CTL_RADIO_KEY, NULL, 0);
                        l->tx_keyed = true;
                    }
                    send_voice(l, fr.data);
                } else if (l->tx_keyed) {
                    send_full(l, IAX_FT_CONTROL, IAX_CTL_RADIO_UNKEY, NULL, 0);
                    l->tx_keyed = false;
                }
            }
        }
        links_unlock();
    }
}

// Timers: retransmits, call setup and link timeouts, pings, link lists.
// All run on 100 ms or slower time scales, so every 20 ms is plenty.
static void service_links(void)
{
    uint32_t t = now_ms();
    links_lock();
    for (int i = 0; i < MAX_LINKS_HARD; i++) {
        link_t *l = L(i);
        if (l->state == LS_FREE)
            continue;
        // a phone or link command also ends 2 s after its last digit
        if (l->state == LS_UP)
            dtmf_cmd_tick(&l->dcmd, t);

        // retransmissions
        for (int k = 0; k < RETX_SLOTS; k++) {
            retx_t *r = &l->retx[k];
            if (!r->used || (int32_t)(t - r->next_ms) < 0)
                continue;
            if (++r->tries > 8) {
                r->used = false;
                drop(i, "no response (retransmits exhausted)");
                goto next;
            }
            iax_set_retrans(r->buf);
            sendto_addr(&l->addr, r->buf, r->len);
            r->next_ms = t + 400 * r->tries;
        }

        switch (l->state) {
        case LS_CALLING:
        case LS_AUTH_PENDING:
            if (t - l->created_ms > CALL_TIMEOUT_MS) {
                if (l->state == LS_AUTH_PENDING)
                    iax2_reject(i, "Timed out");
                else
                    drop(i, "call setup timed out");
            }
            break;
        case LS_UP:
            if (t - l->last_rx_ms > RX_TIMEOUT_MS) {
                iax2_hangup(i, "Link timed out");
                break;
            }
            if (t - l->last_ping_ms > PING_MS) {
                l->last_ping_ms = t;
                send_full(l, IAX_FT_IAX, IAX_PING, NULL, 0);
            }
            if (l->kind == LK_NODE && (l->last_ll_ms == 0 || t - l->last_ll_ms > LINKLIST_MS)) {
                l->last_ll_ms = t ? t : 1;
                char ll[200];
                links_build_linklist(i, ll, sizeof(ll));
                iax2_send_text(i, ll);
            }
            break;
        default:
            break;
        }
    next:;
    }
    links_unlock();
}

static void iax_task(void *arg)
{
    static uint8_t buf[1500];  // one receive buffer, kept off this task's stack
    esp_task_wdt_add(NULL);    // a hung network task reboots the node (DNS runs elsewhere)
    for (;;) {
        esp_task_wdt_reset();
        if (s_sock < 0) {
            s_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            struct sockaddr_in a = { .sin_family = AF_INET,
                                     .sin_port = htons(g_cfg.iax_port),
                                     .sin_addr.s_addr = htonl(INADDR_ANY) };
            if (s_sock < 0 || bind(s_sock, (struct sockaddr *)&a, sizeof(a)) < 0) {
                ESP_LOGE(TAG, "cannot bind UDP %d", g_cfg.iax_port);
                if (s_sock >= 0)
                    close(s_sock);
                s_sock = -1;
                for (int w = 0; w < 4; w++) {
                    vTaskDelay(pdMS_TO_TICKS(500));
                    esp_task_wdt_reset();
                }
                continue;
            }
            int tos = 0xB8;  // DSCP EF: WMM voice queue on the access point
            setsockopt(s_sock, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
            ESP_LOGI(TAG, "listening on UDP %d", g_cfg.iax_port);
        }
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(s_sock, &rf);
        struct timeval tv = { .tv_sec = 0, .tv_usec = 20000 };  // packets wake it at once
        if (select(s_sock + 1, &rf, NULL, NULL, &tv) > 0) {
            for (int k = 0; k < 16; k++) {
                struct sockaddr_in from;
                socklen_t fl = sizeof(from);
                int n = recvfrom(s_sock, buf, sizeof(buf), MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
                if (n <= 0)
                    break;
                handle_packet(&from, buf, n);
            }
        }
        service_links();
    }
}

void iax2_start(void)
{
    esp_fill_random(s_token_key, sizeof(s_token_key));
    xTaskCreatePinnedToCore(iax_task, "iax2_net", 8192, NULL, 17, NULL, 0);
    xTaskCreatePinnedToCore(tx_task, "iax2_tx", 4096, NULL, 18, &s_tx_task, 0);
}
