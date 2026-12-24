// SPDX-License-Identifier: GPL-3.0-or-later
// Web UI and JSON API on esp_http_server, plus one WebSocket that pushes
// status (1 Hz) and audio meters (5 Hz). The page is embedded in the
// firmware image (gzip-compressed at build time), so one OTA updates both.
#include "web.h"
#include "config.h"
#include "node_state.h"
#include "links.h"
#include "portlink.h"
#include "serial_bridge.h"
#include "cat.h"
#include "cat_proto.h"
#include "radio_profiles.h"
#include "wifi.h"
#include "audio.h"
#include "dsp.h"
#include "safety.h"
#include "commands.h"
#include "control.h"
#include "dtmf_auth.h"
#include "totp.h"
#include "board.h"
#include "logbuf.h"
#include "asl_http.h"
#include "repeater.h"
#include "dash_stats.h"
#include "iax2_proto.h"
#include "iax2.h"
#include "authlimit.h"
#include "lwip/sockets.h"
#include <strings.h>
#include <ctype.h>
#include "lwip/netdb.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_http_server.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "ota.h"
#include "esp_app_desc.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "sched.h"
#include "mbedtls/pkcs5.h"
#include "mbedtls/md.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "voice.h"
#include "setup_mode.h"
#include <time.h>

static const char *TAG = "web";
static httpd_handle_t s_srv;

extern const uint8_t index_gz_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_gz_end[] asm("_binary_index_html_gz_end");
extern const uint8_t help_gz_start[] asm("_binary_help_html_gz_start");
extern const uint8_t help_gz_end[] asm("_binary_help_html_gz_end");

// ---- auth --------------------------------------------------------------------

#define SESS_N     4
#define SESS_TTL_S (12 * 3600)
static struct {
    char tok[33];
    uint32_t exp;
} s_sess[SESS_N];

// The client's IPv4 address (0 if unknown), for the login attempt limit.
static uint32_t peer_ip(httpd_req_t *r)
{
    struct sockaddr_storage ss;
    socklen_t len = sizeof(ss);
    if (getpeername(httpd_req_to_sockfd(r), (struct sockaddr *)&ss, &len) != 0)
        return 0;
    if (ss.ss_family == AF_INET)
        return ((struct sockaddr_in *)&ss)->sin_addr.s_addr;
#if LWIP_IPV6
    if (ss.ss_family == AF_INET6) {  // IPv4 clients show up as ::ffff:a.b.c.d
        const uint32_t *w = ((struct sockaddr_in6 *)&ss)->sin6_addr.un.u32_addr;
        return w[3];
    }
#endif
    return 0;
}

// DNS-rebinding guard: a web page elsewhere can point its own domain name at
// the node's address and then talk to it from the owner's browser. The
// browser still sends that foreign name in the Host header, so only accept
// requests addressed to an IP literal or to the node's own name. Setup mode
// skips this: the captive portal has to answer any name.
static bool host_ok(httpd_req_t *r)
{
    if (g_state.ap_mode)
        return true;
    char h[96];
    if (httpd_req_get_hdr_value_str(r, "Host", h, sizeof(h)) != ESP_OK)
        return true;  // HTTP/1.0: no Host
    if (h[0] == '[')
        return true;  // IPv6 literal
    char *colon = strchr(h, ':');
    if (colon)
        *colon = 0;  // drop the port
    bool ip = h[0] != 0;
    for (const char *c = h; *c; c++)
        if (!isdigit((unsigned char)*c) && *c != '.')
            ip = false;
    if (ip)
        return true;
    // our own name, bare or with a local-network suffix: mDNS, AREDN, and
    // the names home routers hand out
    static const char *const sfx[] = { "",     ".local", ".local.mesh", ".mesh",
                                       ".lan", ".home",  ".home.arpa",  ".localdomain" };
    const char *me = g_cfg.hostname[0] ? g_cfg.hostname : "allstar-node";
    size_t n = strlen(me);
    if (strncasecmp(h, me, n) == 0)
        for (size_t i = 0; i < sizeof(sfx) / sizeof(sfx[0]); i++)
            if (strcasecmp(h + n, sfx[i]) == 0)
                return true;
    ESP_LOGW(TAG, "refused request for host '%s'", h);
    return false;
}

static void hex(const uint8_t *b, int n, char *out)
{
    for (int i = 0; i < n; i++)
        sprintf(out + 2 * i, "%02x", b[i]);
}

static void pw_hash(const char *pw, const uint8_t salt[16], int iter, uint8_t out[32])
{
    mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const uint8_t *)pw, strlen(pw), salt, 16, iter, 32, out);
}

static bool admin_set(void)
{
    char h[160];
    return secret_get("admin_hash", h, sizeof(h)) && h[0];
}

static bool set_admin_password(const char *pw)
{
    if (!pw || strlen(pw) < 8 || strlen(pw) > 64)
        return false;
    uint8_t salt[16], d[32];
    esp_fill_random(salt, sizeof(salt));
    pw_hash(pw, salt, 10000, d);
    char s[33], h[65], rec[128];
    hex(salt, 16, s);
    hex(d, 32, h);
    snprintf(rec, sizeof(rec), "pbkdf2$10000$%s$%s", s, h);
    return secret_set("admin_hash", rec);
}

static bool check_password(const char *pw)
{
    char rec[160];
    if (!secret_get("admin_hash", rec, sizeof(rec)))
        return false;
    int iter = 0;
    char salt_hex[40] = { 0 }, want[80] = { 0 };
    if (sscanf(rec, "pbkdf2$%d$%32[0-9a-f]$%64[0-9a-f]", &iter, salt_hex, want) != 3)
        return false;
    uint8_t salt[16], d[32];
    for (int i = 0; i < 16; i++) {
        unsigned v;
        sscanf(salt_hex + 2 * i, "%2x", &v);
        salt[i] = v;
    }
    pw_hash(pw, salt, iter, d);
    char got[65];
    hex(d, 32, got);
    int diff = 0;
    for (int i = 0; i < 64; i++)
        diff |= got[i] ^ want[i];
    return diff == 0;
}

// The request's session token (from the sid cookie), or "" if none. The
// header is read at its full length: cookies from other sites on the same
// address share it, and a cut-off header would hide ours. Only a cookie named
// exactly "sid" counts, not one that merely ends in it.
static void req_token(httpd_req_t *r, char tok[33])
{
    tok[0] = 0;
    size_t n = httpd_req_get_hdr_value_len(r, "Cookie");
    char *c = n ? malloc(n + 1) : NULL;
    if (!c)
        return;
    if (httpd_req_get_hdr_value_str(r, "Cookie", c, n + 1) == ESP_OK) {
        for (const char *p = c; p && *p;) {
            while (*p == ' ')
                p++;
            if (strncmp(p, "sid=", 4) == 0) {
                size_t len = strcspn(p + 4, ";");
                if (len > 32)
                    len = 32;
                memcpy(tok, p + 4, len);
                tok[len] = 0;
                break;
            }
            p = strchr(p, ';');
            if (p)
                p++;
        }
    }
    free(c);
}

static bool token_valid(const char *tok)
{
    if (!tok[0])
        return false;
    uint32_t t = uptime_s();
    for (int i = 0; i < SESS_N; i++)
        if (s_sess[i].tok[0] && t < s_sess[i].exp && strcmp(s_sess[i].tok, tok) == 0)
            return true;
    return false;
}

static bool authed(httpd_req_t *r)
{
    char tok[33];
    req_token(r, tok);
    return token_valid(tok);
}

// Start a session for this browser (replacing the oldest) and set its cookie.
static void new_session(httpd_req_t *r)
{
    int slot = 0;
    for (int i = 0; i < SESS_N; i++)
        if (s_sess[i].exp < s_sess[slot].exp)
            slot = i;
    uint8_t b[16];
    esp_fill_random(b, sizeof(b));
    hex(b, 16, s_sess[slot].tok);
    s_sess[slot].exp = uptime_s() + SESS_TTL_S;
    // httpd_resp_set_hdr() keeps the pointer, not a copy, and the headers go
    // out later in send_ok(): the value must outlive this function. Static is
    // safe because every handler runs on the one httpd task.
    static char ck[96];
    snprintf(ck, sizeof(ck), "sid=%s; Path=/; HttpOnly; SameSite=Strict", s_sess[slot].tok);
    httpd_resp_set_hdr(r, "Set-Cookie", ck);
}

static esp_err_t send_json(httpd_req_t *r, cJSON *j)
{
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(r, s ? s : "{}");
    free(s);
    return e;
}

static esp_err_t send_err(httpd_req_t *r, const char *status, const char *msg)
{
    httpd_resp_set_status(r, status);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "error", msg);
    return send_json(r, j);
}

static esp_err_t send_ok(httpd_req_t *r)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    return send_json(r, j);
}

// cJSON parses by recursion, so a body nested too deep overflows the web task
// stack. Reject it before the parse. Braces inside strings do not count.
#define JSON_MAX_DEPTH 16

static bool json_too_deep(const char *s)
{
    int depth = 0;
    bool in_str = false, esc = false;
    for (; *s; s++) {
        char c = *s;
        if (in_str) {
            if (esc)
                esc = false;
            else if (c == '\\')
                esc = true;
            else if (c == '"')
                in_str = false;
        } else if (c == '"') {
            in_str = true;
        } else if (c == '{' || c == '[') {
            if (++depth > JSON_MAX_DEPTH)
                return true;
        } else if ((c == '}' || c == ']') && depth > 0) {
            depth--;
        }
    }
    return false;
}

static cJSON *read_json(httpd_req_t *r)
{
    if (r->content_len <= 0 || r->content_len > 16384)
        return NULL;
    char *b = malloc(r->content_len + 1);
    if (!b)
        return NULL;
    int got = 0;
    while (got < (int)r->content_len) {
        int n = httpd_req_recv(r, b + got, r->content_len - got);
        if (n <= 0) {
            free(b);
            return NULL;
        }
        got += n;
    }
    b[got] = 0;
    if (json_too_deep(b)) {
        free(b);
        return NULL;
    }
    cJSON *j = cJSON_Parse(b);
    free(b);
    return j;
}

// While the radio setup wizard runs, only its session may change the node:
// every other session is read-only (GETs work) until setup mode ends.
static bool setup_blocks(httpd_req_t *r)
{
    if (r->method == HTTP_GET || !setup_mode_active() || strcmp(r->uri, "/api/radio_setup") == 0)
        return false;
    char tok[33];
    req_token(r, tok);
    return !setup_mode_session_ok(tok);
}

#define REQUIRE_AUTH(r)                                                                                                \
    do {                                                                                                               \
        if (!authed(r))                                                                                                \
            return send_err(r, "401 Unauthorized", "login required");                                                  \
        if (setup_blocks(r))                                                                                           \
            return send_err(r, "409 Conflict", "radio setup is running in another session");                          \
    } while (0)

// ---- status --------------------------------------------------------------------

static void add_ports_json(cJSON *j)
{
    cJSON *m = cJSON_AddObjectToObject(j, "meters");
    cJSON_AddNumberToObject(m, "rx", (int)g_state.port[0].rx_dbfs);
    cJSON_AddNumberToObject(m, "tx", (int)g_state.port[0].tx_dbfs);
    cJSON_AddNumberToObject(m, "rx2", (int)g_state.port[1].rx_dbfs);
    cJSON_AddNumberToObject(m, "tx2", (int)g_state.port[1].tx_dbfs);
    cJSON_AddNumberToObject(m, "mic", (int)g_state.mic_dbfs);
    cJSON_AddNumberToObject(m, "spk", (int)g_state.spk_dbfs);
    cJSON *pa = cJSON_AddArrayToObject(j, "ports");
    for (int i = 0; i < NPORTS; i++) {
        port_cfg_t pc;
        port_cfg_get(i, &pc);
        const port_state_t *ps = &g_state.port[i];
        cJSON *p = cJSON_CreateObject();
        cJSON_AddItemToArray(pa, p);
        cJSON_AddStringToObject(p, "label", i ? g_cfg.p2_label : g_cfg.p1_label);
        cJSON_AddBoolToObject(p, "on", pc.on);
        cJSON_AddBoolToObject(p, "cos", ps->cos);
        cJSON_AddBoolToObject(p, "cos_raw", ps->cos_raw);  // radio COS line before polarity (setup wizard)
        // VOX and CTCSS run on the RX audio all the time; report them only when they
        // are part of carrier detect, so input noise does not light them idle
        bool use_ctcss = pc.cos_src == COS_CTCSS || pc.ctcss_and_cos;
        cJSON_AddBoolToObject(p, "ctcss", use_ctcss && ps->ctcss);
        cJSON_AddBoolToObject(p, "vox", pc.cos_src == COS_VOX && ps->vox);
        cJSON_AddBoolToObject(p, "rx", ps->rx_active);
        // seconds left before the RX / TX time-out cuts in; -1 when that is not running
        cJSON_AddNumberToObject(p, "tot_left", repeater_tot_left_s(i));
        cJSON_AddNumberToObject(p, "tx_left", safety_tx_left_s(i));
        cJSON_AddBoolToObject(p, "timeout", ps->rx_timed_out);
        cJSON_AddBoolToObject(p, "cos_locked", ps->cos_locked);
        cJSON_AddBoolToObject(p, "ptt", ps->ptt_out);
        cJSON_AddBoolToObject(p, "ptt_sense", ps->ptt_sense);
        cJSON_AddBoolToObject(p, "ptt_fault", ps->ptt_fault);
        // which carrier-detect inputs are in use, so the dashboard shows only those
        cJSON_AddNumberToObject(p, "cos_src", pc.cos_src);
        cJSON_AddBoolToObject(p, "ctcss_and_cos", pc.ctcss_and_cos);
        cJSON_AddBoolToObject(p, "forced_drop", ps->ptt_forced_drop);
        cJSON_AddNumberToObject(p, "ptt_faults", ps->ptt_faults);
        if (i == 1) {
            cJSON_AddStringToObject(p, "node", g_cfg.p2_node);
            cJSON_AddStringToObject(p, "link", g_portlink.up ? link_mode_name(g_portlink.mode) : "");
            cJSON_AddBoolToObject(p, "codec_ok", audio_pair2_ok());
        }
    }
    // the audio path ignores mic PTT when the mic is set to None; so does the UI
    cJSON_AddBoolToObject(j, "mic_ptt", g_cfg.kmic_enable && g_state.mic_ptt);
}

static void add_node_json(cJSON *j)
{
    cJSON_AddStringToObject(j, "node", g_cfg.node);
    cJSON_AddStringToObject(j, "callsign", g_cfg.callsign);
    cJSON_AddStringToObject(j, "version", esp_app_get_description()->version);
    cJSON_AddNumberToObject(j, "uptime", uptime_s());
    // change counters: the optional tiles refetch their log only when one moves
    uint32_t act, dtmf, hl;
    dash_seqs(&act, &dtmf, &hl);
    cJSON *d = cJSON_AddObjectToObject(j, "dash");
    cJSON_AddNumberToObject(d, "act", act);
    cJSON_AddNumberToObject(d, "dtmf", dtmf);
    cJSON_AddNumberToObject(d, "hl", hl);
    cJSON *n = cJSON_AddObjectToObject(j, "net");
    cJSON_AddBoolToObject(n, "up", g_state.net_up);
    cJSON_AddBoolToObject(n, "ap", g_state.ap_mode);
    cJSON_AddNumberToObject(n, "rssi", g_state.rssi);
    cJSON_AddStringToObject(n, "ip", g_state.ip);
    cJSON_AddStringToObject(n, "mode", g_cfg.net_mode == NET_AREDN ? "aredn" : "internet");
    cJSON_AddStringToObject(n, "via", g_state.eth_up ? "ethernet" : g_state.sta_up ? "wifi" : "none");
    cJSON_AddBoolToObject(n, "eth_present", g_state.eth_present);
    cJSON_AddBoolToObject(n, "eth_link", g_state.eth_link);
    cJSON_AddBoolToObject(n, "wifi_up", g_state.sta_up);
    if (g_state.eth_up && g_state.sta_up)
        cJSON_AddStringToObject(n, "wifi_ip", net_iface_get_ip(NET_IF_WIFI));
    cJSON_AddItemToObject(j, "sched", sched_status_json());
    cJSON *rg = cJSON_AddObjectToObject(j, "reg");
    cJSON_AddBoolToObject(rg, "enabled", g_cfg.reg_enable && g_cfg.net_mode == NET_INTERNET);
    cJSON_AddBoolToObject(rg, "ok", g_state.reg_ok);
    cJSON_AddStringToObject(rg, "msg", g_state.reg_msg);
    cJSON_AddNumberToObject(rg, "age", g_state.reg_last_s ? uptime_s() - g_state.reg_last_s : -1);
}

static void add_sys_json(cJSON *j)
{
    cJSON *s = cJSON_AddObjectToObject(j, "sys");
    cJSON_AddNumberToObject(s, "heap_int", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(s, "heap_int_min", heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(s, "heap_int_largest", heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(
        s,
        "heap_dma_largest",
        heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));  // Ethernet needs ~1.6 KB
    cJSON_AddNumberToObject(s, "heap_psram", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    // totals, so the page can show free memory as "142 / 320 KB, 44 % free"
    cJSON_AddNumberToObject(s, "heap_int_total", heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(s, "heap_psram_total", heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(s, "audio_overruns", g_state.audio_overruns);
    cJSON *cpu = cJSON_AddArrayToObject(s, "cpu");  // percent busy, core 0 and core 1
    cJSON_AddItemToArray(cpu, cJSON_CreateNumber(dash_cpu(0)));
    cJSON_AddItemToArray(cpu, cJSON_CreateNumber(dash_cpu(1)));
    cJSON_AddNumberToObject(s, "vin_mv", g_state.vin_mv);
    cJSON_AddNumberToObject(s, "mic_sense_mv", g_state.mic_sense_mv);
    cJSON_AddNumberToObject(s, "ptt_sense_mv", g_state.ptt_sense_mv);
    cJSON_AddNumberToObject(s, "keyups", g_state.keyups);
    cJSON_AddNumberToObject(s, "tx_s", g_state.tx_ms_total / 1000);
    cJSON_AddNumberToObject(s, "timeouts", g_state.timeouts);
    cJSON_AddNumberToObject(s, "ptt_faults", g_state.port[0].ptt_faults + g_state.port[1].ptt_faults);
    // supply voltage: VIN_SENSE is VIN through a 100k / 12k divider
    cJSON_AddNumberToObject(s, "supply_mv", g_state.vin_mv > 0 ? g_state.vin_mv * 112 / 12 : 0);
    cJSON_AddBoolToObject(s, "supply_low", g_state.supply_low);
    cJSON_AddBoolToObject(s, "usb_only", g_state.usb_only);
    cJSON_AddStringToObject(s, "reset_reason", g_state.reset_reason ? g_state.reset_reason : "");
    cJSON_AddBoolToObject(s, "panel_spk", g_cfg.panel_spk);
    cJSON_AddBoolToObject(s, "setup_mode", g_state.setup_mode);
    struct in_addr ca = { .s_addr = serial_bridge_client() };
    char cip[16] = "";
    if (ca.s_addr)
        inet_ntoa_r(ca, cip, sizeof(cip));
    cJSON_AddStringToObject(s, "serial_client", cip);
    // Spare stack per task (bytes never used since boot). Under ~500 a
    // task is close to overflowing; shown on System > Diagnostics.
    static const char *const tasks[] = { "audio_rt", "safety",   "iax2_net", "link_mgr", "repeater_ctl", "reg_stats",
                                         "ws_push",  "wifi_mon", "httpd",    "main",     "mdns",         "iax2_tx" };
    cJSON *st = cJSON_AddObjectToObject(s, "stack_free");
    for (size_t i = 0; i < sizeof(tasks) / sizeof(tasks[0]); i++) {
        TaskHandle_t h = xTaskGetHandle(tasks[i]);
        if (h)
            cJSON_AddNumberToObject(st, tasks[i], uxTaskGetStackHighWaterMark(h));
    }
}

static void add_cat_json(cJSON *j)
{
    // radio control (CAT port), when a radio is chosen
    cat_status_t cs;
    cat_get(&cs);
    if (!cs.on && !cs.err[0])
        return;
    cJSON *k = cJSON_AddObjectToObject(j, "cat");
    cJSON_AddStringToObject(k, "radio", cs.label);
    cJSON_AddBoolToObject(k, "ok", cs.ok);
    cJSON_AddBoolToObject(k, "paused", cs.paused);
    cJSON_AddNumberToObject(k, "freq", cs.freq_hz);
    cJSON_AddStringToObject(k, "mode", CAT_MODE_NAMES[cs.mode < CAT_MODE_COUNT ? cs.mode : 0]);
    cJSON_AddNumberToObject(k, "caps", cs.caps);
    cJSON_AddNumberToObject(k, "tone", cs.tone / 10.0);
    cJSON_AddNumberToObject(k, "tone_mode", cs.tone_mode);
    if (cs.tuner)
        cJSON_AddNumberToObject(k, "tuner", cs.tuner - 1);  // 0 off, 1 on, 2 tuning (CI-V)
    if (cs.power_w)
        cJSON_AddNumberToObject(k, "power_w", cs.power_w);  // read from the radio (CI-V)
    cJSON_AddStringToObject(k, "err", cs.err);
}

static void add_ctl_json(cJSON *j)
{
    // control operator switches (DTMF cop commands; they last until a restart)
    cJSON *c = cJSON_AddObjectToObject(j, "ctl");
    cJSON_AddBoolToObject(c, "tx_disabled", g_ctl.tx_disabled);
    cJSON_AddBoolToObject(c, "tot_disabled", g_ctl.tot_disabled);
    cJSON_AddBoolToObject(c, "link_disabled", g_ctl.link_disabled);
    cJSON_AddBoolToObject(c, "user_disabled", g_ctl.user_disabled);
    cJSON_AddBoolToObject(c, "alt_hang", g_ctl.alt_hang);
    cJSON_AddBoolToObject(c, "no_incoming", g_ctl.no_incoming);
    cJSON_AddBoolToObject(c, "lat_enabled", g_ctl.lat_enabled);
    cJSON_AddNumberToObject(c, "lat_left_s", control_lat_left_s());
    cJSON_AddNumberToObject(c, "telem", g_ctl.telem);
    cJSON_AddNumberToObject(c, "telem_setting", g_cfg.telem_mode);
    char who[8];
    cJSON_AddStringToObject(c, "login", dtmf_auth_user(who, sizeof(who)) ? who : "");
    cJSON_AddNumberToObject(c, "login_left_s", dtmf_auth_left_s());
}

static void add_links_json(cJSON *j)
{
    cJSON *a = cJSON_AddArrayToObject(j, "links");
    uint32_t t = now_ms();
    if (g_portlink.up && g_cfg.p2_role != P2_OFF) {  // port 2, shown as a linked node
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "node", g_cfg.p2_node);
        cJSON_AddStringToObject(o, "name", g_cfg.p2_label);
        cJSON_AddStringToObject(o, "state", "up");
        cJSON_AddStringToObject(o, "kind", "port");
        cJSON_AddStringToObject(o, "mode", link_mode_name(g_portlink.mode));
        cJSON_AddStringToObject(o, "dir", "local");
        cJSON_AddBoolToObject(o, "permanent", false);
        cJSON_AddBoolToObject(o, "rx", g_state.port[1].rx_active);
        cJSON_AddBoolToObject(o, "tx", g_state.port[1].ptt_out);
        cJSON_AddItemToArray(a, o);
    }
    links_lock();
    for (int i = 0; i < MAX_LINKS_HARD; i++) {
        link_t *l = &g_links[i];
        if (l->state == LS_FREE)
            continue;
        cJSON *o = cJSON_CreateObject();
        static const char *st[] = { "free", "lookup", "calling", "auth", "up", "closing" };
        cJSON_AddStringToObject(o, "node", l->node);
        cJSON_AddStringToObject(o, "name", l->name);
        cJSON_AddStringToObject(o, "state", st[l->state]);
        cJSON_AddStringToObject(o, "kind", l->kind == LK_PHONE ? "phone" : "node");
        cJSON_AddStringToObject(o, "mode", link_mode_name(l->mode));
        cJSON_AddStringToObject(o, "dir", l->outbound ? "out" : "in");
        cJSON_AddBoolToObject(o, "permanent", l->permanent);
        cJSON_AddNumberToObject(o, "up_s", l->state == LS_UP ? (t - l->up_ms) / 1000 : 0);
        bool recent = l->rx_voice_ms && t - l->rx_voice_ms < 200;
        cJSON_AddBoolToObject(o, "rx", l->uses_key_ctl ? l->rx_key_ctl : recent && l->rx_heard);
        cJSON_AddBoolToObject(o, "tx", l->tx_keyed);
        // -1 = never; the cast keeps -1 from becoming 4294967295 in the unsigned expression
        cJSON_AddNumberToObject(o, "last_keyed_s", l->last_keyed_ms ? (double)((t - l->last_keyed_ms) / 1000) : -1.0);
        cJSON_AddNumberToObject(o, "rtt", l->rtt_ms);
        cJSON_AddNumberToObject(o, "jb_ms", l->jb->target_ms);
        cJSON_AddNumberToObject(o, "lost", l->jb->lost);
        cJSON_AddNumberToObject(o, "played", l->jb->played);
        cJSON_AddNumberToObject(o, "jit", (int)(l->jb->jitter_ms + 0.5f));
        cJSON_AddNumberToObject(o, "late", l->jb->late);
        cJSON_AddStringToObject(o, "ip", IP_STR(l->addr.sin_addr));
        cJSON_AddStringToObject(o, "linked", l->linklist);
        cJSON_AddItemToArray(a, o);
    }
    links_unlock();
    // recent link events, so the Connect page can report how a request ended
    link_event_t ev[8];
    int ne = link_events_get(ev, 8);
    cJSON *ea = cJSON_AddArrayToObject(j, "events");
    for (int i = 0; i < ne; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", ev[i].id);
        cJSON_AddStringToObject(o, "node", ev[i].node);
        cJSON_AddBoolToObject(o, "ok", ev[i].ok);
        cJSON_AddStringToObject(o, "msg", ev[i].msg);
        cJSON_AddNumberToObject(o, "age_s", (t - ev[i].ms) / 1000);
        cJSON_AddItemToArray(ea, o);
    }
}

static cJSON *status_json(bool meters_only)
{
    cJSON *j = cJSON_CreateObject();
    add_ports_json(j);
    if (meters_only)
        return j;
    add_node_json(j);
    add_sys_json(j);
    add_cat_json(j);
    add_ctl_json(j);
    add_links_json(j);
    return j;
}

// ---- handlers --------------------------------------------------------------------

// The page is served gzip-compressed (about a third of its size) with an
// ETag from the firmware build, so a browser that already has it gets a
// 304 and nothing is sent. Every browser in use accepts gzip.
static esp_err_t send_gz_page(httpd_req_t *r, const uint8_t *gz, size_t len)
{
    static char etag[20];
    if (!etag[0]) {
        char sha[17];
        esp_app_get_elf_sha256(sha, sizeof(sha));
        snprintf(etag, sizeof(etag), "\"%s\"", sha);
    }
    char inm[24];
    httpd_resp_set_hdr(r, "Cache-Control", "private, no-cache");  // always check, but reuse if unchanged
    httpd_resp_set_hdr(r, "ETag", etag);
    if (httpd_req_get_hdr_value_str(r, "If-None-Match", inm, sizeof(inm)) == ESP_OK && strcmp(inm, etag) == 0) {
        httpd_resp_set_status(r, "304 Not Modified");
        return httpd_resp_send(r, NULL, 0);
    }
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
    return httpd_resp_send(r, (const char *)gz, len);
}

static esp_err_t h_index(httpd_req_t *r)
{
    return send_gz_page(r, index_gz_start, index_gz_end - index_gz_start);
}

// The user guide, rendered at build time (web/tools/build-help.mjs). Only with a login: a browser
// without a session goes back to the sign-in page.
static esp_err_t h_help_page(httpd_req_t *r)
{
    if (!authed(r)) {
        httpd_resp_set_status(r, "302 Found");
        httpd_resp_set_hdr(r, "Location", "/");
        return httpd_resp_send(r, NULL, 0);
    }
    return send_gz_page(r, help_gz_start, help_gz_end - help_gz_start);
}

static esp_err_t h_captive(httpd_req_t *r, httpd_err_code_t e)
{
    // any unknown URL in portal mode goes to the setup page
    if (g_state.ap_mode) {
        httpd_resp_set_status(r, "302 Found");
        httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
        return httpd_resp_send(r, NULL, 0);
    }
    httpd_resp_send_err(r, HTTPD_404_NOT_FOUND, "not found");
    return ESP_FAIL;
}

static esp_err_t h_session(httpd_req_t *r)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "authed", authed(r));
    cJSON_AddBoolToObject(j, "needs_setup", !admin_set());
    cJSON_AddBoolToObject(j, "public_dash", g_cfg.public_dash);
    // tile order for the read-only dashboard, which has no config access
    if (g_cfg.public_dash)
        cJSON_AddStringToObject(j, "dash_tiles", g_cfg.dash_tiles);
    cJSON_AddBoolToObject(j, "ap_mode", g_state.ap_mode);
    cJSON_AddStringToObject(j, "node", g_cfg.node);
    return send_json(r, j);
}

static esp_err_t h_status(httpd_req_t *r)
{
    if (!g_cfg.public_dash)
        REQUIRE_AUTH(r);
    return send_json(r, status_json(false));
}

// Logs for the optional dashboard tiles: ?k=act, dtmf or health. The DTMF log
// shows what was keyed on the air, so it always needs a login.
static esp_err_t h_dash(httpd_req_t *r)
{
    char q[24], k[8];
    if (httpd_req_get_url_query_str(r, q, sizeof(q)) != ESP_OK || httpd_query_key_value(q, "k", k, sizeof(k)) != ESP_OK)
        return send_err(r, "400 Bad Request", "k=act|dtmf|health");
    if (strcmp(k, "dtmf") == 0 || !g_cfg.public_dash)
        REQUIRE_AUTH(r);
    cJSON *j = dash_json(k);
    if (!j)
        return send_err(r, "400 Bad Request", "k=act|dtmf|health");
    return send_json(r, j);
}

static esp_err_t h_login(httpd_req_t *r)
{
    uint32_t ip = peer_ip(r);
    if (authlimit_blocked(ip))
        return send_err(r, "429 Too Many Requests", "too many attempts, wait 5 minutes");
    cJSON *j = read_json(r);
    const char *pw = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "password")) : NULL;
    bool ok = pw && check_password(pw);
    cJSON_Delete(j);
    if (!ok) {
        authlimit_fail(ip);
        return send_err(r, "403 Forbidden", "wrong password");
    }
    authlimit_ok(ip);
    new_session(r);
    return send_ok(r);
}

static esp_err_t h_logout(httpd_req_t *r)
{
    char tok[33];
    req_token(r, tok);
    if (tok[0])
        for (int i = 0; i < SESS_N; i++)
            if (strcmp(s_sess[i].tok, tok) == 0)
                s_sess[i].tok[0] = 0;
    httpd_resp_set_hdr(r, "Set-Cookie", "sid=; Path=/; Max-Age=0");
    return send_ok(r);
}

static esp_err_t h_setup(httpd_req_t *r)
{
    // first boot only: set the admin password (and optionally WiFi)
    if (admin_set())
        return send_err(r, "403 Forbidden", "already set up");
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    const char *pw = cJSON_GetStringValue(cJSON_GetObjectItem(j, "admin_password"));
    if (!set_admin_password(pw)) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "password must be 8 to 64 characters");
    }
    const char *ssid = cJSON_GetStringValue(cJSON_GetObjectItem(j, "ssid"));
    const char *wp = cJSON_GetStringValue(cJSON_GetObjectItem(j, "wifi_pass"));
    if (ssid && ssid[0])
        wifi_set_credentials(ssid, wp);
    cJSON_Delete(j);
    return send_ok(r);
}

static esp_err_t h_config_get(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = config_to_json(&g_cfg);
    // tell the UI which secrets are set, never their values
    cJSON *s = cJSON_AddObjectToObject(j, "secrets_set");
    char tmp[80];
    cJSON_AddBoolToObject(s, "node_pass", secret_get("node_pass", tmp, sizeof(tmp)) && tmp[0]);
    cJSON_AddBoolToObject(s, "wifi", secret_get("wifi_ssid", tmp, sizeof(tmp)) && tmp[0]);
    cJSON_AddStringToObject(s, "wifi_ssid", tmp);
    cJSON *ph = cJSON_AddObjectToObject(s, "phones");
    for (int i = 0; i < CFG_MAX_PHONES; i++) {
        if (!g_cfg.phones[i].user[0])
            continue;
        char key[PHONE_KEY_MAX];
        phone_secret_key(g_cfg.phones[i].user, key);
        cJSON_AddBoolToObject(ph, g_cfg.phones[i].user, secret_get(key, tmp, sizeof(tmp)) && tmp[0]);
    }
    cJSON *ot = cJSON_AddObjectToObject(s, "otp");
    for (int i = 0; i < CFG_MAX_DTMF_USERS; i++) {
        if (!g_cfg.dtmf_users[i].id[0])
            continue;
        char key[16];
        snprintf(key, sizeof(key), "otp_%s", g_cfg.dtmf_users[i].id);
        cJSON_AddBoolToObject(ot, g_cfg.dtmf_users[i].id, secret_get(key, tmp, sizeof(tmp)) && tmp[0]);
    }
    memset(tmp, 0, sizeof(tmp));
    cJSON_AddItemToObject(j, "sched", sched_entries_json());  // in the backup, not in the main settings blob
    // the ASL-layout default command table, for "Restore defaults"
    EXT_RAM_BSS_ATTR static cfg_cmd_t def[CFG_MAX_CMDS];  // httpd task only; PSRAM
    cmd_table_defaults(def);
    cJSON *da = cJSON_AddArrayToObject(j, "commands_default");
    for (int i = 0; i < CFG_MAX_CMDS && def[i].code[0]; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "code", def[i].code);
        cJSON_AddStringToObject(o, "action", CMD_ACTIONS[def[i].action].name);
        if (def[i].login)
            cJSON_AddBoolToObject(o, "login", true);
        cJSON_AddItemToArray(da, o);
    }
    return send_json(r, j);
}

static esp_err_t h_config_post(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    char err[96];
    if (!config_check_keys(j, err, sizeof(err))) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", err);
    }
    // schedule entries come with a restore: check them first so a bad one changes nothing
    cJSON *sched = cJSON_DetachItemFromObject(j, "sched");
    if (sched && !sched_check_json(sched, err, sizeof(err))) {
        cJSON_Delete(sched);
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", err);
    }
    char old_node[64];
    strcpy(old_node, g_cfg.node);
    char old_tz[64];
    strcpy(old_tz, g_cfg.tz);
    int old_port = g_cfg.iax_port, old_mode = g_cfg.net_mode;
    int old_p2_role = g_cfg.p2_role, old_p2_connect = g_cfg.p2_connect;
    // network interface settings are applied at boot
    char old_net[512];
    snprintf(old_net,
             sizeof(old_net),
             "%d|%d|%s|%s|%s|%s|%s",
             g_cfg.net_iface,
             g_cfg.static_ip,
             g_cfg.ip,
             g_cfg.netmask,
             g_cfg.gateway,
             g_cfg.dns,
             g_cfg.hostname);
    bool ok = config_apply_json(j, err, sizeof(err));
    cJSON_Delete(j);
    if (!ok) {
        cJSON_Delete(sched);
        return send_err(r, "400 Bad Request", err);
    }
    if (sched) {
        sched_set_json(sched, err, sizeof(err));
        cJSON_Delete(sched);
    }
    if (strcmp(old_tz, g_cfg.tz) != 0) {  // takes effect now, not at the next boot
        setenv("TZ", g_cfg.tz, 1);
        tzset();
        sched_clock_restart();
    }
    bool saved = config_save();
    audio_reload();
    board_set_panel_spk(g_cfg.panel_spk);
    portlink_config_changed(old_p2_role, old_p2_connect);  // port 2 link follows its settings now
    if (strcmp(old_node, g_cfg.node) != 0 || old_mode != g_cfg.net_mode)
        asl_http_kick();
    if (!saved)  // the settings run now but would be gone after a reboot: say so
        return send_err(r, "500 Internal Server Error", "settings are active but could not be saved to flash");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    char new_net[512];
    snprintf(new_net,
             sizeof(new_net),
             "%d|%d|%s|%s|%s|%s|%s",
             g_cfg.net_iface,
             g_cfg.static_ip,
             g_cfg.ip,
             g_cfg.netmask,
             g_cfg.gateway,
             g_cfg.dns,
             g_cfg.hostname);
    cJSON_AddBoolToObject(o, "reboot_needed", old_port != g_cfg.iax_port || strcmp(old_net, new_net) != 0);
    return send_json(r, o);
}

static esp_err_t h_schema(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    return send_json(r, config_schema_json());
}

static esp_err_t h_actions(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    return send_json(r, config_actions_json());
}

static esp_err_t h_secrets(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    const char *v;
    if ((v = cJSON_GetStringValue(cJSON_GetObjectItem(j, "node_pass")))) {
        // the config page reads it back through an 80-byte buffer
        if (strlen(v) >= 80 || !secret_set("node_pass", v)) {
            cJSON_Delete(j);
            return send_err(r, "400 Bad Request", "could not store the node password");
        }
        asl_http_kick();
    }
    if ((v = cJSON_GetStringValue(cJSON_GetObjectItem(j, "admin_password")))) {
        if (!set_admin_password(v)) {
            cJSON_Delete(j);
            return send_err(r, "400 Bad Request", "admin password must be 8 to 64 characters");
        }
        // New password: sign out every other browser (their live status
        // connections close on the next push) and keep this one signed in.
        memset(s_sess, 0, sizeof(s_sess));
        new_session(r);
    }
    const char *ssid = cJSON_GetStringValue(cJSON_GetObjectItem(j, "wifi_ssid"));
    if (ssid && !wifi_set_credentials(ssid, cJSON_GetStringValue(cJSON_GetObjectItem(j, "wifi_pass")))) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "WiFi name must be 1 to 31 characters, password at most 63");
    }
    const cJSON *ph = cJSON_GetObjectItem(j, "phone");
    if (ph) {
        const char *u = cJSON_GetStringValue(cJSON_GetObjectItem(ph, "user"));
        const char *p = cJSON_GetStringValue(cJSON_GetObjectItem(ph, "pass"));
        bool known = false;
        for (int i = 0; u && i < CFG_MAX_PHONES && !known; i++)
            known = g_cfg.phones[i].user[0] && strcmp(g_cfg.phones[i].user, u) == 0;
        // iax2.c reads phone passwords into a 64-byte buffer
        const char *bad = !u || !known     ? "unknown phone user: add and save the user first"
                          : !p || !p[0]    ? "phone password is empty"
                          : strlen(p) > 63 ? "phone password must be at most 63 characters"
                                           : NULL;
        if (bad) {
            cJSON_Delete(j);
            return send_err(r, "400 Bad Request", bad);
        }
        {
            char key[PHONE_KEY_MAX];
            phone_secret_key(u, key);
            if (!secret_set(key, p)) {
                cJSON_Delete(j);
                return send_err(r, "500 Internal Server Error", "could not store the phone password");
            }
        }
    }
    const cJSON *otp = cJSON_GetObjectItem(j, "otp");
    if (otp) {
        // a DTMF login's authenticator key (base32, as in otpauth:// links)
        const char *id = cJSON_GetStringValue(cJSON_GetObjectItem(otp, "id"));
        const char *k = cJSON_GetStringValue(cJSON_GetObjectItem(otp, "secret"));
        bool known = false;
        for (int i = 0; id && i < CFG_MAX_DTMF_USERS && !known; i++)
            known = g_cfg.dtmf_users[i].id[0] && strcmp(g_cfg.dtmf_users[i].id, id) == 0;
        uint8_t raw[64];
        int n = k && strlen(k) < 80 ? totp_base32_decode(k, raw, sizeof(raw)) : -1;
        memset(raw, 0, sizeof(raw));
        const char *bad = !known   ? "unknown DTMF login: add and save it first"
                          : n < 10 ? "the key must be base32 (letters A-Z, digits 2-7), at least 16 characters"
                                   : NULL;
        if (bad) {
            cJSON_Delete(j);
            return send_err(r, "400 Bad Request", bad);
        }
        char key[16];
        snprintf(key, sizeof(key), "otp_%s", id);
        if (!secret_set(key, k)) {
            cJSON_Delete(j);
            return send_err(r, "500 Internal Server Error", "could not store the key");
        }
    }
    cJSON_Delete(j);
    return send_ok(r);
}

static esp_err_t h_connect(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    if (setup_mode_active())
        return send_err(r, "409 Conflict", "radio test mode is on (radio setup)");
    cJSON *j = read_json(r);
    const char *node = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "node")) : NULL;
    const char *mode = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "mode")) : NULL;
    if (!node || !node[0] || strlen(node) > 11 || strspn(node, "0123456789") != strlen(node)) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "node number must be digits");
    }
    bool mon = mode && mode[0] == 'M';
    bool perm = mode && mode[0] == 'P';
    telem_command_ran();  // like a command: its announcement is heard (timed telemetry)
    if (portlink_is_node(node))
        portlink_connect(mon ? LM_MONITOR : LM_TRANSCEIVE, false);  // port 2
    else
        linkmgr_connect(node, mon ? LM_MONITOR : LM_TRANSCEIVE, perm);
    cJSON_Delete(j);
    return send_ok(r);
}

static esp_err_t h_disconnect(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const char *node = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "node")) : NULL;
    // a missing or malformed body must not drop every link: "all" is explicit
    if (!node || !node[0] || strlen(node) > 11) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "node required");
    }
    telem_command_ran();
    if (strcmp(node, "all") == 0) {
        portlink_save_and_drop();
        linkmgr_disconnect_all();
    } else if (portlink_is_node(node))
        portlink_disconnect(false);
    else
        linkmgr_disconnect(node);
    cJSON_Delete(j);
    return send_ok(r);
}

// DTMF digits for a linked node's own command parser (its *3, *1, ... table).
static esp_err_t h_link_dtmf(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const char *node = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "node")) : NULL;
    const char *dg = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "digits")) : NULL;
    const char *err = NULL;
    if (!node || !node[0] || strlen(node) > 11)
        err = "node required";
    else if (!dg || !dg[0] || strlen(dg) > 32)
        err = "1 to 32 digits required";
    else
        for (const char *p = dg; *p; p++)
            if (!dtmf_link_digit_ok(*p)) {
                err = "digits must be 0-9, A-D, * or #";
                break;
            }
    if (err) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", err);
    }
    links_lock();
    int i = links_find_node(node);
    bool ok = i >= 0 && g_links[i].kind == LK_NODE && g_links[i].state == LS_UP;
    if (ok)
        for (const char *p = dg; *p; p++)
            iax2_send_link_dtmf(i, *p);
    links_unlock();
    cJSON_Delete(j);
    if (!ok)
        return send_err(r, "409 Conflict", "that node is not connected");
    return send_ok(r);
}

static esp_err_t h_dtmf(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    if (setup_mode_active())
        return send_err(r, "409 Conflict", "radio test mode is on (radio setup)");
    cJSON *j = read_json(r);
    const char *c = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "cmd")) : NULL;
    if (!c || c[0] != '*') {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "command must start with *");
    }
    if (!commands_known(c)) {
        char e[48];
        snprintf(e, sizeof(e), "unknown command %.20s", c);
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", e);
    }
    commands_submit(c, CMD_SRC_WEB);
    cJSON_Delete(j);
    return send_ok(r);
}

// Radio control. POST one of:
//   {"freq": 146520000}  {"mode": "FM"}  {"shift": "-"|"s"|"+"}
//   {"tone": 100.0}  {"tone_mode": "off"|"enc"|"tsql"}  {"power": "low"|"med"|"high"}  {"mem": 12}
//   {"power_w": 10}  (watts, for a profile with power steps or a range)
//   {"tuner": true|false}  (antenna tuner in or out)  {"tune": true}  (start a tuning cycle; the radio transmits)
static esp_err_t h_cat(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "JSON body required");
    int op = -1;
    uint32_t val = 0;
    const char *bad = NULL;
    const cJSON *v;
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "freq"))) {
        op = CATOP_FREQ;
        if (v->valuedouble < 100000 || v->valuedouble > 2000000000.0)
            bad = "frequency out of range";
        else
            val = (uint32_t)(v->valuedouble + 0.5);
    } else if ((v = cJSON_GetObjectItem(j, "mode"))) {
        op = CATOP_MODE;
        val = (uint32_t)cat_mode_by_name(cJSON_GetStringValue(v));
        if (!val)
            bad = "mode must be LSB, USB, CW, FM, AM or DIG";
    } else if ((v = cJSON_GetObjectItem(j, "shift"))) {
        const char *s = cJSON_GetStringValue(v);
        op = CATOP_SHIFT;
        if (s && strcmp(s, "-") == 0)
            val = CAT_SHIFT_MINUS;
        else if (s && strcmp(s, "+") == 0)
            val = CAT_SHIFT_PLUS;
        else if (s && strcmp(s, "s") == 0)
            val = CAT_SHIFT_SIMPLEX;
        else
            bad = "shift must be -, s or +";
    } else if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "tone"))) {
        op = CATOP_TONE_HZ;
        val = (uint32_t)(v->valuedouble * 10 + 0.5);
        if (cat_ctcss_index(val) < 0)
            bad = "not a standard CTCSS tone";
    } else if ((v = cJSON_GetObjectItem(j, "tone_mode"))) {
        const char *s = cJSON_GetStringValue(v);
        op = CATOP_TONE_MODE;
        if (s && strcmp(s, "off") == 0)
            val = CAT_TONE_OFF;
        else if (s && strcmp(s, "enc") == 0)
            val = CAT_TONE_ENC;
        else if (s && strcmp(s, "tsql") == 0)
            val = CAT_TONE_TSQL;
        else
            bad = "tone_mode must be off, enc or tsql";
    } else if ((v = cJSON_GetObjectItem(j, "power"))) {
        const char *s = cJSON_GetStringValue(v);
        op = CATOP_POWER;
        if (s && strcmp(s, "low") == 0)
            val = CAT_PWR_LOW;
        else if (s && strcmp(s, "med") == 0)
            val = CAT_PWR_MED;
        else if (s && strcmp(s, "high") == 0)
            val = CAT_PWR_HIGH;
        else
            bad = "power must be low, med or high";
    } else if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "power_w"))) {
        op = CATOP_POWER_W;
        if (v->valuedouble < 1 || v->valuedouble > 65535 || v->valuedouble != (double)(uint32_t)v->valuedouble)
            bad = "power_w must be whole watts";
        else
            val = (uint32_t)v->valuedouble;
    } else if (cJSON_IsBool(v = cJSON_GetObjectItem(j, "tuner"))) {
        op = CATOP_TUNER;
        val = cJSON_IsTrue(v);
    } else if (cJSON_IsTrue(cJSON_GetObjectItem(j, "tune"))) {
        op = CATOP_TUNE;
    } else if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "mem"))) {
        op = CATOP_MEM;
        if (v->valuedouble < 0 || v->valuedouble > 9999)
            bad = "memory channel out of range";
        else
            val = (uint32_t)v->valuedouble;
    }
    cJSON_Delete(j);
    if (op < 0)
        return send_err(r, "400 Bad Request", "nothing to set");
    if (bad)
        return send_err(r, "400 Bad Request", bad);
    const char *e = cat_set(op, val);
    if (e)
        return send_err(r, "409 Conflict", e);
    return send_ok(r);
}

static const char *profile_proto_name(uint8_t proto)
{
    switch (proto) {
    case CATP_KENWOOD:
        return "kenwood";
    case CATP_KENWOOD_FM:
        return "kenwood_fm";
    case CATP_YAESU:
        return "yaesu";
    case CATP_YAESU5:
        return "yaesu5";
    case CATP_CIV:
        return "civ";
    default:
        return "none";
    }
}

static const char *override_state_name(rp_override_state_t state)
{
    switch (state) {
    case RP_OVERRIDE_NONE:
        return "none";
    case RP_OVERRIDE_ACTIVE:
        return "active";
    case RP_OVERRIDE_ERROR:
        return "error";
    default:
        return "not_ready";
    }
}

static void add_profile_error_json(cJSON *a, int line, const char *message)
{
    cJSON *e = cJSON_CreateObject();
    cJSON_AddItemToArray(a, e);
    cJSON_AddNumberToObject(e, "line", line);
    cJSON_AddStringToObject(e, "message", message);
}

// One profile's fields, as GET /api/cat/profiles lists them.
static void add_profile_fields(cJSON *o, const radio_profile_t *p)
{
    cJSON_AddStringToObject(o, "id", p->id);
    cJSON_AddStringToObject(o, "label", p->label);
    cJSON_AddStringToObject(o, "source", p->builtin ? "builtin" : "file");
    cJSON_AddStringToObject(o, "proto", profile_proto_name(p->proto));
    cJSON_AddNumberToObject(o, "civ", p->civ);
    uint8_t caps = radio_profile_caps(p);
    cJSON *ca = cJSON_AddArrayToObject(o, "caps");
    if (caps & CATCAP_SSB)
        cJSON_AddItemToArray(ca, cJSON_CreateString("ssb"));
    if (caps & CATCAP_SHIFT)
        cJSON_AddItemToArray(ca, cJSON_CreateString("shift"));
    if (caps & CATCAP_TONE)
        cJSON_AddItemToArray(ca, cJSON_CreateString("tone"));
    if (caps & CATCAP_POWER)
        cJSON_AddItemToArray(ca, cJSON_CreateString("power"));
    if (caps & CATCAP_MEM)
        cJSON_AddItemToArray(ca, cJSON_CreateString("mem"));
    if (caps & CATCAP_TUNER)
        cJSON_AddItemToArray(ca, cJSON_CreateString("tuner"));
    if (caps & CATCAP_FM)
        cJSON_AddItemToArray(ca, cJSON_CreateString("fm"));
    if (caps & CATCAP_DIG)
        cJSON_AddItemToArray(ca, cJSON_CreateString("dig"));
    cJSON_AddNumberToObject(o, "max_w", p->max_w);
    cJSON *pw = cJSON_AddObjectToObject(o, "power");
    cJSON_AddStringToObject(pw, "kind",
                            p->power_kind == RP_PWR_STEPS ? "steps" : p->power_kind == RP_PWR_RANGE ? "range" : "levels");
    cJSON *pwa = cJSON_AddArrayToObject(pw, "watts");
    for (int w = 0; w < p->power_n && w < RP_MAX_POWER_STEPS; w++)
        cJSON_AddItemToArray(pwa, cJSON_CreateNumber(p->power_w[w]));
    cJSON_AddBoolToObject(o, "any_band", p->nbands == 0);
    cJSON *ba = cJSON_AddArrayToObject(o, "bands");
    for (int b = 0; b < p->nbands; b++) {
        cJSON *bo = cJSON_CreateObject();
        cJSON_AddItemToArray(ba, bo);
        cJSON_AddNumberToObject(bo, "low_hz", p->bands[b].low_hz);
        cJSON_AddNumberToObject(bo, "high_hz", p->bands[b].high_hz);
    }
}

// GET /api/cat/profiles: active profiles plus override file status.
static esp_err_t h_cat_profiles(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = cJSON_CreateObject();
    cJSON *pa = cJSON_AddArrayToObject(j, "profiles");
    int n = radio_profiles_count();
    for (int i = 0; i < n; i++) {
        rp_profile_copy_t cp;
        if (!radio_profiles_copy_idx(i, &cp))
            continue;
        const radio_profile_t *p = &cp.p;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddItemToArray(pa, o);
        add_profile_fields(o, p);
        // A file profile with a built-in ID replaces it: send the built-in too,
        // so the page can show it and spot a firmware change to it.
        const radio_profile_t *b = p->builtin ? NULL : radio_profiles_builtin(p->id);
        if (b)
            add_profile_fields(cJSON_AddObjectToObject(o, "base"), b);
    }
    rp_override_status_t st;
    radio_profiles_status(&st);
    cJSON *ov = cJSON_AddObjectToObject(j, "override");
    cJSON_AddStringToObject(ov, "state", override_state_name(st.state));
    cJSON_AddNumberToObject(ov, "count", st.count);
    cJSON *ea = cJSON_AddArrayToObject(ov, "errors");
    for (int i = 0; i < st.nerrors; i++)
        add_profile_error_json(ea, st.errors[i].line, st.errors[i].message);
    return send_json(r, j);
}

// GET /api/cat/profiles/file: current override text (empty when none).
static esp_err_t h_cat_profiles_file_get(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    char *buf = malloc(RP_FILE_MAX + 1);
    if (!buf)
        return send_err(r, "500 Internal Server Error", "no memory");
    buf[0] = '\0';
    int len = radio_profiles_text(buf, RP_FILE_MAX + 1);
    if (len > RP_FILE_MAX)
        len = RP_FILE_MAX;
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_send(r, buf, len);
    free(buf);
    return e;
}

// POST /api/cat/profiles/file {"text": "..."}: validate and save the override.
static esp_err_t h_cat_profiles_file_post(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    if (g_state.ptt_out)
        return send_err(r, "409 Conflict", "transmitting");
    if (r->content_len > 16384)
        return send_err(r, "413 Payload Too Large", "profile file is larger than 4096 bytes");
    if (r->content_len <= 0)
        return send_err(r, "400 Bad Request", "bad JSON");
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    const cJSON *v = cJSON_GetObjectItem(j, "text");
    if (!cJSON_IsString(v)) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "text is required");
    }
    rp_error_t errors[RP_MAX_ERRORS] = { 0 };
    int count = 0;
    char err[64] = "";
    bool ok = radio_profiles_save_file(
        v->valuestring, (int)strlen(v->valuestring), errors, RP_MAX_ERRORS, &count, err, sizeof(err));
    cJSON_Delete(j);
    if (ok) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "ok", true);
        cJSON_AddNumberToObject(o, "profiles", count);
        cJSON_AddItemToObject(o, "errors", cJSON_CreateArray());
        return send_json(r, o);
    }
    if (count > 0) {
        httpd_resp_set_status(r, "400 Bad Request");
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "error", "profile file rejected");
        cJSON *ea = cJSON_AddArrayToObject(o, "errors");
        int nerr = count < RP_MAX_ERRORS ? count : RP_MAX_ERRORS;
        for (int i = 0; i < nerr; i++)
            add_profile_error_json(ea, errors[i].line, errors[i].message);
        return send_json(r, o);
    }
    return send_err(r, "409 Conflict", err[0] ? err : "can't save the override file");
}

// POST /api/cat/profiles/clear {}: delete the override and use built-ins.
static esp_err_t h_cat_profiles_clear(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    if (g_state.ptt_out)
        return send_err(r, "409 Conflict", "transmitting");
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "JSON body required");
    cJSON_Delete(j);
    char err[64] = "";
    if (!radio_profiles_clear_file(err, sizeof(err)))
        return send_err(r, "409 Conflict", err[0] ? err : "can't delete the override file");
    return send_ok(r);
}

// POST: start Detect radio (a few seconds; poll GET for the result)
static esp_err_t h_cat_detect(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    const char *e = cat_detect_start();
    if (e)
        return send_err(r, "409 Conflict", e);
    return send_ok(r);
}

// GET: {"running":bool,"found":bool,"msg":"..."}
static esp_err_t h_cat_detect_get(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cat_detect_status_t d;
    cat_detect_get(&d);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "running", d.running);
    cJSON_AddBoolToObject(j, "found", d.found);
    cJSON_AddStringToObject(j, "msg", d.msg);
    return send_json(r, j);
}

// POST {"seconds":1..10} (default 2): send a 1 kHz tone to every transceive link, to test links with no radio
static esp_err_t h_link_test(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const cJSON *v = j ? cJSON_GetObjectItem(j, "seconds") : NULL;
    int sec = cJSON_IsNumber(v) ? (int)v->valuedouble : 2;
    cJSON_Delete(j);
    if (sec < 1 || sec > 10)
        return send_err(r, "400 Bad Request", "seconds must be 1 to 10");
    audio_link_tone(sec);
    return send_ok(r);
}

// POST {"port":1|2,"seconds":0..10} (default port 1, 10 s): key that port with a 1 kHz tone
static esp_err_t h_ptt_test(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    int port = 0, sec = 10;
    bool bad_sec = false;
    cJSON *j = read_json(r);
    if (j) {
        const cJSON *v = cJSON_GetObjectItem(j, "port");
        if (cJSON_IsNumber(v))
            port = (int)v->valuedouble - 1;
        const cJSON *s = cJSON_GetObjectItem(j, "seconds");
        if (s) {
            if (cJSON_IsNumber(s)) {
                sec = (int)s->valuedouble;
                bad_sec = sec < 0 || sec > 10;
            } else
                bad_sec = true;
        }
        cJSON_Delete(j);
    }
    if (port < 0 || port >= NPORTS)
        return send_err(r, "400 Bad Request", "port must be 1 or 2");
    if (bad_sec)
        return send_err(r, "400 Bad Request", "seconds must be 0 to 10");
    bool on = port ? g_cfg.p2_role != P2_OFF : g_cfg.p1_role != 0;
    if (!on && sec > 0)
        return send_err(r, "409 Conflict", "this port is off: choose what is connected first");
    safety_ptt_test(port, sec);
    return send_ok(r);
}

// POST {"id":"<page id>", "on": true|false} or {"id":..., "alive": true}: radio setup mode.
// Only the session and page that turned it on may keep it alive or end it.
// On: drop links and pause repeating. alive: keepalive, normal operation
// returns by itself 3 minutes after the last call.
static esp_err_t h_radio_setup(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    char tok[33];
    req_token(r, tok);
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItem(j, "id"));
    if (!id || !id[0] || strlen(id) > 32) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "id (the wizard page's id) is required");
    }
    bool ok;
    const cJSON *v = cJSON_GetObjectItem(j, "on");
    if (v) {
        if (!cJSON_IsBool(v)) {
            cJSON_Delete(j);
            return send_err(r, "400 Bad Request", "on must be true or false");
        }
        ok = cJSON_IsTrue(v) ? setup_mode_enter(tok, id) : setup_mode_leave(tok, id);
    } else if (cJSON_IsTrue(cJSON_GetObjectItem(j, "alive"))) {
        // not the owner (setup ended, or another window took it after a
        // timeout): reply on false so this page stops
        bool mine = setup_mode_touch(tok, id);
        cJSON_Delete(j);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "ok", true);
        cJSON_AddBoolToObject(o, "on", mine);
        return send_json(r, o);
    } else {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "expected {\"on\": true|false} or {\"alive\": true}");
    }
    cJSON_Delete(j);
    if (!ok)
        return send_err(r, "409 Conflict", "radio setup is open in another window or session");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON_AddBoolToObject(o, "on", setup_mode_active());
    return send_json(r, o);
}

#if CONFIG_ALLSTAR_AUDIO_DIAG
#include "board_pins.h"
#include "driver/gpio.h"
#include "soc/gpio_reg.h"
#include "soc/soc.h"

static cJSON *diag_ch_json(const audio_diag_ch_t *c)
{
    cJSON *o = cJSON_CreateObject();
    char b[16];
    cJSON_AddNumberToObject(o, "min", c->min);
    cJSON_AddNumberToObject(o, "max", c->max);
    cJSON_AddNumberToObject(o, "dc_dbfs", (int)(c->dc_dbfs * 10) / 10.0);
    cJSON_AddNumberToObject(o, "ac_dbfs", (int)(c->ac_dbfs * 10) / 10.0);
    cJSON_AddNumberToObject(o, "nonzero", c->nonzero);
    snprintf(b, sizeof(b), "%08lx", (unsigned long)c->bits_or);
    cJSON_AddStringToObject(o, "bits_or", b);
    snprintf(b, sizeof(b), "%08lx", (unsigned long)c->bits_and);
    cJSON_AddStringToObject(o, "bits_and", b);
    cJSON *f = cJSON_AddArrayToObject(o, "first");
    for (int i = 0; i < 4; i++) {
        snprintf(b, sizeof(b), "%08lx", (unsigned long)(uint32_t)c->first[i]);
        cJSON_AddItemToArray(f, cJSON_CreateString(b));
    }
    return o;
}

// Samples the I2S pins (and XSMT) straight from the GPIO input registers.
// Enabling the input buffer on a pin the I2S peripheral drives does not
// disturb its output. The loop runs far slower than MCLK and BCK, so the
// edge counts are aliased: they show a line toggles, not its frequency.
static void diag_pins(cJSON *j)
{
    static const struct {
        const char *name;
        int pin;
    } P[] = {
        { "mclk", PIN_I2S_MCLK },        { "bclk", PIN_I2S_BCLK },        { "lrck", PIN_I2S_WS },
        { "dout_to_dac", PIN_I2S_DOUT }, { "din_from_adc", PIN_I2S_DIN }, { "xsmt", PIN_DAC_XSMT },
    };
    enum { NP = sizeof(P) / sizeof(P[0]), NS = 20000 };
    static bool ie;
    if (!ie) {
        for (int k = 0; k < NP; k++)
            gpio_input_enable(P[k].pin);
        ie = true;
    }
    int hi[NP] = { 0 }, edges[NP] = { 0 }, prev[NP];
    for (int n = 0; n < NS; n++) {
        uint32_t lo = REG_READ(GPIO_IN_REG), up = REG_READ(GPIO_IN1_REG);
        for (int k = 0; k < NP; k++) {
            int p = P[k].pin;
            int v = p < 32 ? (lo >> p) & 1 : (up >> (p - 32)) & 1;
            hi[k] += v;
            if (n && v != prev[k])
                edges[k]++;
            prev[k] = v;
        }
    }
    cJSON *o = cJSON_AddObjectToObject(j, "pins");
    for (int k = 0; k < NP; k++) {
        cJSON *q = cJSON_AddObjectToObject(o, P[k].name);
        cJSON_AddNumberToObject(q, "gpio", P[k].pin);
        cJSON_AddNumberToObject(q, "high_pct", hi[k] * 100 / NS);
        cJSON_AddNumberToObject(q, "edges", edges[k]);
    }
}

// GET: raw ADC statistics, pin activity and generator state.
// POST {"ch":"off|l|r|both","hz":1000,"dbfs":-10}: DAC tone generator, no PTT.
static esp_err_t h_diag(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    if (r->method == HTTP_POST) {
        cJSON *j = read_json(r);
        if (!j)
            return send_err(r, "400 Bad Request", "bad JSON");
        const char *c = cJSON_GetStringValue(cJSON_GetObjectItem(j, "ch"));
        int ch;
        float hz, db;
        audio_diag_tone_get(&ch, &hz, &db);
        cJSON *v;
        if ((v = cJSON_GetObjectItem(j, "hz")) && cJSON_IsNumber(v))
            hz = v->valuedouble;
        if ((v = cJSON_GetObjectItem(j, "dbfs")) && cJSON_IsNumber(v))
            db = v->valuedouble;
        if (c)
            ch = !strcmp(c, "l") ? 1 : !strcmp(c, "r") ? 2 : !strcmp(c, "both") ? 3 : 0;
        cJSON_Delete(j);
        audio_diag_tone(ch, hz, db);
    }
    audio_diag_t d;
    audio_diag_get(&d);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "frames", d.frames);
    cJSON_AddNumberToObject(j, "zero_frames_l", d.zero_frames_l);
    cJSON_AddNumberToObject(j, "zero_frames_r", d.zero_frames_r);
    cJSON_AddItemToObject(j, "adc_l", diag_ch_json(&d.l));
    cJSON_AddItemToObject(j, "adc_r", diag_ch_json(&d.r));
    diag_pins(j);
    int ch;
    float hz, db;
    audio_diag_tone_get(&ch, &hz, &db);
    cJSON *g = cJSON_AddObjectToObject(j, "gen");
    cJSON_AddStringToObject(g, "ch", ch == 1 ? "l" : ch == 2 ? "r" : ch == 3 ? "both" : "off");
    cJSON_AddNumberToObject(g, "hz", hz);
    cJSON_AddNumberToObject(g, "dbfs", db);
    return send_json(r, j);
}
#endif

// Plays a courtesy tone on the front-panel speaker only (not transmitted),
// from the segments sent, so unsaved edits can be heard.
static esp_err_t h_ct_test(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    cfg_ct_seg_t segs[CFG_CT_SEGS];
    char err[96];
    bool ok = config_ct_from_json(cJSON_GetObjectItem(j, "segs"), segs, err, sizeof(err));
    cJSON_Delete(j);
    if (!ok)
        return send_err(r, "400 Bad Request", err);
    repeater_preview_ct(segs);
    return send_ok(r);
}

// Checks a static peer: resolves the host, then sends an IAX2 POKE from a
// temporary socket. A PONG means an IAX2 server (an AllStar node) answers
// at that address and port.
static esp_err_t h_peer_check(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const char *hv = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "host")) : NULL;
    const cJSON *pv = j ? cJSON_GetObjectItem(j, "port") : NULL;
    int port = cJSON_IsNumber(pv) ? pv->valueint : 4569;
    char host[64];
    if (!hv || !hv[0] || strlen(hv) >= sizeof(host) || port <= 0 || port > 65535) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "host and port required");
    }
    strcpy(host, hv);
    cJSON_Delete(j);

    cJSON *o = cJSON_CreateObject();
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM }, *res = NULL;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) {
        cJSON_AddBoolToObject(o, "reachable", false);
        cJSON_AddStringToObject(o, "error", "cannot resolve the host name");
        return send_json(r, o);
    }
    struct sockaddr_in a = *(struct sockaddr_in *)res->ai_addr;
    freeaddrinfo(res);
    a.sin_port = htons(port);
    cJSON_AddStringToObject(o, "ip", IP_STR(a.sin_addr));

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        cJSON_AddBoolToObject(o, "reachable", false);
        cJSON_AddStringToObject(o, "error", "no free socket, try again");
        return send_json(r, o);
    }
    struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    uint16_t call = 1 + esp_random() % 32766;
    uint8_t b[64], rb[256];
    size_t n = iax_build_full(b, call, 0, 0, 0, 0, IAX_FT_IAX, IAX_POKE, NULL, 0);
    int rtt = -1;
    for (int tries = 0; tries < 3 && rtt < 0; tries++) {
        int64_t t0 = esp_timer_get_time();
        sendto(s, b, n, 0, (struct sockaddr *)&a, sizeof(a));
        while (rtt < 0 && esp_timer_get_time() - t0 < 700000) {
            int len = recv(s, rb, sizeof(rb), 0);
            iax_frame_t f;
            if (len > 0 && iax_parse(rb, len, &f) && f.full && f.type == IAX_FT_IAX && f.subclass == IAX_PONG &&
                f.dcall == call) {
                rtt = (int)((esp_timer_get_time() - t0) / 1000);
                uint8_t ack[16];  // acknowledge the PONG so the peer stops resending it
                size_t an = iax_build_full(ack, call, f.scall, f.ts, 1, f.oseq + 1, IAX_FT_IAX, IAX_ACK, NULL, 0);
                sendto(s, ack, an, 0, (struct sockaddr *)&a, sizeof(a));
            }
        }
    }
    close(s);
    cJSON_AddBoolToObject(o, "reachable", rtt >= 0);
    if (rtt >= 0)
        cJSON_AddNumberToObject(o, "rtt_ms", rtt);
    else
        cJSON_AddStringToObject(o, "error", "no answer (wrong address or port, firewall, or node down)");
    return send_json(r, o);
}

static esp_err_t h_scan(httpd_req_t *r)
{
    if (admin_set())
        REQUIRE_AUTH(r);  // open during first-time setup
    return send_json(r, wifi_scan_json());
}

static esp_err_t h_logs(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    char *b = malloc(16384);
    if (!b)
        return send_err(r, "500 Internal Server Error", "no memory");
    logbuf_read(b, 16384);
    httpd_resp_set_type(r, "text/plain");
    esp_err_t e = httpd_resp_sendstr(r, b);
    free(b);
    return e;
}

static esp_err_t h_help(httpd_req_t *r)
{
    if (!g_cfg.public_dash)
        REQUIRE_AUTH(r);  // the command table shows which codes need no login
    httpd_resp_set_type(r, "text/plain");
    return httpd_resp_sendstr(r, commands_help());
}

static void reboot_later(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(800));
    esp_restart();
}

static esp_err_t h_reboot(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    send_ok(r);
    xTaskCreate(reboot_later, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t h_factory(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    config_factory_reset();
    send_ok(r);
    xTaskCreate(reboot_later, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t h_ota(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    char err[128];
    ota_up_t *u = ota_up_begin(r->content_len, err, sizeof(err));
    if (!u)
        return send_err(r, "409 Conflict", err);
    uint8_t *buf = malloc(4096);
    int left = r->content_len;
    bool ok = buf != NULL;
    if (!ok)
        snprintf(err, sizeof(err), "out of memory");
    int stalls = 0;
    while (ok && left > 0) {
        int n = httpd_req_recv(r, (char *)buf, left < 4096 ? left : 4096);
        // a stalled browser must not hold the (only) web server task forever
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++stalls <= 3)
            continue;
        if (n <= 0) {
            snprintf(err, sizeof(err), "upload interrupted");
            ok = false;
            break;
        }
        stalls = 0;
        ok = ota_up_write(u, buf, n, err, sizeof(err));
        left -= n;
    }
    free(buf);
    if (!ok) {
        ota_up_abort(u, err);
        return send_err(r, "400 Bad Request", err);
    }
    if (!ota_up_finish(u, err, sizeof(err)))
        return send_err(r, "400 Bad Request", err);
    return send_ok(r);  // ota.c reboots in a moment
}

static esp_err_t h_ota_info(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    return send_json(r, ota_info_json());
}

static esp_err_t h_ota_check(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    return send_json(r, ota_check_json());
}

static esp_err_t h_ota_install(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    char err[128];
    if (!ota_install_latest(err, sizeof(err)))
        return send_err(r, "409 Conflict", err);
    return send_ok(r);
}

static esp_err_t h_ota_switch(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    char err[128];
    if (!ota_switch_other(err, sizeof(err)))
        return send_err(r, "409 Conflict", err);
    return send_ok(r);
}

// ---- websocket ------------------------------------------------------------------

// WebSocket clients allowed to receive status pushes. Up to ESP-IDF 5.5.4
// the URI handler runs once for the handshake (method GET), after the 101
// is sent. From 5.5.5 it runs only for data frames, and the handshake goes
// through optional callbacks instead: the pre callback refuses a socket
// before the 101 (bad Host, or no session while the dashboard is private),
// the post callback lists it for pushes. Both IDF versions are in use (CI
// builds on 5.5.6), so the callbacks are used where the IDF has them.
#if CONFIG_HTTPD_WS_PRE_HANDSHAKE_CB_SUPPORT && CONFIG_HTTPD_WS_POST_HANDSHAKE_CB_SUPPORT
#define WS_HANDSHAKE_CB 1
#elif ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 5)
#error                                                                                                                 \
    "Enable CONFIG_HTTPD_WS_PRE_HANDSHAKE_CB_SUPPORT and CONFIG_HTTPD_WS_POST_HANDSHAKE_CB_SUPPORT: without them no dashboard socket gets status pushes"
#else
#define WS_HANDSHAKE_CB 0
#endif
// Two of the httpd sockets (max_open_sockets) stay free for normal requests: with a
// websocket on every socket, a browser with several dashboards open locked the web
// UI out, and the next request was reset.
#define WS_MAX 5
static int s_ws_fd[WS_MAX];
static char s_ws_tok[WS_MAX][33];  // the session each socket signed in with ("" = public dashboard)
static bool s_ws_listen[WS_MAX];   // socket asked for Listen audio
#define LISTEN_MAX 3               // browsers listening at once
static int s_ws_n;
static portMUX_TYPE s_ws_mux = portMUX_INITIALIZER_UNLOCKED;

static void ws_token(httpd_req_t *r, char tok[33])
{
    req_token(r, tok);
    if (!token_valid(tok))
        tok[0] = 0;
}

static esp_err_t ws_pre_handshake(httpd_req_t *r)
{
    char tok[33];
    ws_token(r, tok);
    portENTER_CRITICAL(&s_ws_mux);
    bool room = s_ws_n < WS_MAX;
    portEXIT_CRITICAL(&s_ws_mux);
    // ESP_FAIL closes the socket before the 101: a full dashboard list must not hold every socket
    return room && host_ok(r) && (g_cfg.public_dash || tok[0]) ? ESP_OK : ESP_FAIL;
}

static esp_err_t ws_post_handshake(httpd_req_t *r)
{
    char tok[33];
    ws_token(r, tok);
    int fd = httpd_req_to_sockfd(r);
    portENTER_CRITICAL(&s_ws_mux);
    if (s_ws_n < WS_MAX) {
        s_ws_fd[s_ws_n] = fd;
        memcpy(s_ws_tok[s_ws_n], tok, 33);
        s_ws_listen[s_ws_n] = false;
        s_ws_n++;
    }
    portEXIT_CRITICAL(&s_ws_mux);
    return ESP_OK;
}

// Data frames; before IDF 5.5.5 also the handshake, after its 101 is sent,
// where ESP_FAIL closes a refused socket.
static esp_err_t h_ws(httpd_req_t *r)
{
#if !WS_HANDSHAKE_CB
    if (r->method == HTTP_GET) {
        if (ws_pre_handshake(r) != ESP_OK)
            return ESP_FAIL;
        return ws_post_handshake(r);
    }
#endif
    httpd_ws_frame_t f = { 0 };
    uint8_t b[64];
    f.payload = b;
    esp_err_t e = httpd_ws_recv_frame(r, &f, sizeof(b) - 1);
    // Text "L1" / "L0": start or stop Listen audio on this socket. Signed-in
    // sockets only (not the public dashboard), at most LISTEN_MAX at once.
    // "L2" / "L3" listen too, to port 1 / port 2 RX before the filters (spectrum
    // tile). The source is shared by all listeners: the last request wins.
    if (e == ESP_OK && f.type == HTTPD_WS_TYPE_TEXT && f.len == 2 && b[0] == 'L') {
        int fd = httpd_req_to_sockfd(r), on = 0, src = -1;
        bool refused = false;
        portENTER_CRITICAL(&s_ws_mux);
        for (int i = 0; i < s_ws_n; i++)
            on += s_ws_listen[i];
        for (int i = 0; i < s_ws_n; i++) {
            if (s_ws_fd[i] != fd)
                continue;
            bool want = b[1] >= '1' && b[1] <= '3' && s_ws_tok[i][0];
            if (want && !s_ws_listen[i] && on >= LISTEN_MAX) {
                want = false;
                refused = true;
            }
            on += (int)want - (int)s_ws_listen[i];
            s_ws_listen[i] = want;
            if (want)
                src = b[1] - '1';  // L1 speaker, L2 port 1, L3 port 2
        }
        portEXIT_CRITICAL(&s_ws_mux);
        if (src >= 0)
            audio_listen_source(src);
        audio_listen(on > 0);
        if (refused) {
            static const char busy[] = "{\"t\":\"listen\",\"busy\":true}";
            httpd_ws_frame_t m = {
                .type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)busy, .len = sizeof(busy) - 1, .final = true
            };
            httpd_ws_send_frame(r, &m);
        }
    }
    return e;
}

typedef struct {
    int fd;
    size_t len;
    bool bin;
    char *msg;
} ws_job_t;

// One push in flight per socket. ws_task queues 5 to 10 pushes a second, and each runs on the single
// httpd task; a peer that stops reading holds that task for the send timeout, so without this the
// control queue fills with its backlog and drops the close of the dead socket and every other
// request (D1). A push for a socket that still has one queued or sending is dropped.
static int s_ws_pend[WS_MAX];  // fds with a push in flight (0 = free slot; a socket is never fd 0)

static bool ws_pend_take(int fd)
{
    bool ok = false;
    portENTER_CRITICAL(&s_ws_mux);
    int free_i = -1;
    for (int i = 0; i < WS_MAX; i++) {
        if (s_ws_pend[i] == fd) {
            free_i = -2;
            break;
        }
        if (!s_ws_pend[i] && free_i < 0)
            free_i = i;
    }
    if (free_i >= 0) {
        s_ws_pend[free_i] = fd;
        ok = true;
    }
    portEXIT_CRITICAL(&s_ws_mux);
    return ok;
}

static void ws_pend_done(int fd)
{
    portENTER_CRITICAL(&s_ws_mux);
    for (int i = 0; i < WS_MAX; i++)
        if (s_ws_pend[i] == fd)
            s_ws_pend[i] = 0;
    portEXIT_CRITICAL(&s_ws_mux);
}

static void ws_send_job(void *arg)
{
    ws_job_t *j = arg;
    httpd_ws_frame_t f = { .type = j->bin ? HTTPD_WS_TYPE_BINARY : HTTPD_WS_TYPE_TEXT,
                           .payload = (uint8_t *)j->msg,
                           .len = j->len,
                           .final = true };
    // This runs on the httpd task. The socket may have closed since the job was queued and its fd been
    // handed to a new HTTP connection: a frame written then lands in that connection's response.
    if (httpd_ws_get_fd_info(s_srv, j->fd) == HTTPD_WS_CLIENT_WEBSOCKET &&
        httpd_ws_send_frame_async(s_srv, j->fd, &f) != ESP_OK)
        httpd_sess_trigger_close(s_srv, j->fd);  // a peer that stopped reading: every push after this would block the httpd task for the send timeout
    ws_pend_done(j->fd);
    free(j->msg);
    free(j);
}

// Drop sockets that have closed (the fd is no longer a WebSocket), close
// sockets whose session has ended (logout, password change, expiry) unless
// the dashboard is public, and return how many listeners are left, with
// their fds copied to out.
static int ws_clients(int out[WS_MAX], bool lis[WS_MAX])
{
    static char tok[WS_MAX][33];
    int n = 0;
    portENTER_CRITICAL(&s_ws_mux);
    for (int i = 0; i < s_ws_n; i++) {
        out[i] = s_ws_fd[i];
        memcpy(tok[i], s_ws_tok[i], 33);
        lis[i] = s_ws_listen[i];
    }
    n = s_ws_n;
    portEXIT_CRITICAL(&s_ws_mux);
    int keep = 0;
    for (int i = 0; i < n; i++) {
        if (httpd_ws_get_fd_info(s_srv, out[i]) != HTTPD_WS_CLIENT_WEBSOCKET)
            continue;
        if (!g_cfg.public_dash && !token_valid(tok[i])) {
            httpd_sess_trigger_close(s_srv, out[i]);
            continue;
        }
        out[keep] = out[i];
        memcpy(tok[keep], tok[i], 33);
        keep++;
    }
    portENTER_CRITICAL(&s_ws_mux);
    // Listen flags as they are now (h_ws may have changed them), matched by fd
    for (int k = 0; k < keep; k++) {
        lis[k] = false;
        for (int i = 0; i < s_ws_n; i++)
            if (s_ws_fd[i] == out[k]) {
                lis[k] = s_ws_listen[i];
                break;
            }
    }
    // keep sockets that h_ws added while we were checking (they sit past n)
    for (int i = n; i < s_ws_n && keep < WS_MAX; i++) {
        out[keep] = s_ws_fd[i];
        memcpy(tok[keep], s_ws_tok[i], 33);
        lis[keep] = s_ws_listen[i];
        keep++;
    }
    memcpy(s_ws_fd, out, keep * sizeof(int));
    memcpy(s_ws_tok, tok, keep * 33);
    memcpy(s_ws_listen, lis, keep * sizeof(bool));
    s_ws_n = keep;
    portEXIT_CRITICAL(&s_ws_mux);
    return keep;
}

static void ws_send(const void *data, size_t len, bool bin, const int *fds, const bool *only, int n)
{
    for (int i = 0; i < n; i++) {
        if (only && !only[i])
            continue;
        if (!ws_pend_take(fds[i]))
            continue;  // the last push to this socket has not finished
        ws_job_t *j = malloc(sizeof(*j));
        if (!j) {
            ws_pend_done(fds[i]);
            continue;
        }
        j->fd = fds[i];
        j->len = len;
        j->bin = bin;
        j->msg = malloc(len ? len : 1);
        if (j->msg)
            memcpy(j->msg, data, len);
        if (!j->msg || httpd_queue_work(s_srv, ws_send_job, j) != ESP_OK) {
            ws_pend_done(j->fd);
            free(j->msg);
            free(j);
        }
    }
}

static void ws_broadcast(const char *msg, const int *fds, int n)
{
    ws_send(msg, strlen(msg), false, fds, NULL, n);
}

// Meter message, 5 times a second: four levels and the indicator lights as
// bits, about 60 bytes instead of ~400 for the JSON object form. The page
// keeps everything else from the last full status.
static unsigned port_bits(int i)
{
    port_cfg_t pc;
    port_cfg_get(i, &pc);
    const port_state_t *ps = &g_state.port[i];
    bool use_ctcss = pc.cos_src == COS_CTCSS || pc.ctcss_and_cos;
    return ps->cos << 0 | (use_ctcss && ps->ctcss) << 1 | (pc.cos_src == COS_VOX && ps->vox) << 2 | ps->rx_active << 3 |
           ps->rx_timed_out << 4 | ps->ptt_out << 5 | ps->ptt_sense << 6 | ps->ptt_fault << 7 |
           ps->ptt_forced_drop << 8 | ps->cos_locked << 9;
}

// Meter message, 5 times a second: six levels (port 1 RX, TX, mic,
// speaker, port 2 RX, TX) and the indicator lights as bits (port 1 in bits
// 0-9, port 2 in 10-19, mic PTT bit 20), about 80 bytes instead of ~700 for
// the JSON object form. The page keeps everything else from the last full status.
static void meters_msg(char *b, size_t n)
{
    unsigned f = port_bits(0) | port_bits(1) << 10 | (unsigned)(g_cfg.kmic_enable && g_state.mic_ptt) << 20 |
                 (unsigned)g_state.port[0].cos_raw << 21 | (unsigned)g_state.port[1].cos_raw << 22;
    snprintf(b,
             n,
             "{\"t\":\"m\",\"m\":[%d,%d,%d,%d,%d,%d],\"f\":%u}",
             (int)g_state.port[0].rx_dbfs,
             (int)g_state.port[0].tx_dbfs,
             (int)g_state.mic_dbfs,
             (int)g_state.spk_dbfs,
             (int)g_state.port[1].rx_dbfs,
             (int)g_state.port[1].tx_dbfs,
             f);
}

static void ws_task(void *arg)
{
    int tick = 0;
    int fds[WS_MAX];
    bool lis[WS_MAX];
    uint8_t *pcm = NULL;  // Listen audio, up to 200 ms per send (PSRAM)
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100));
        dash_poll();  // activity log and health samples run with nobody watching
        int n = ws_clients(fds, lis);
        // Listen: every 100 ms, the queued audio (normally 5 frames) as one binary message
        int nl = 0;
        for (int i = 0; i < n; i++)
            nl += lis[i];
        audio_listen(nl > 0);  // also stops it when a listener's socket closes
        if (nl && !pcm)
            pcm = heap_caps_malloc(FRAME_N * 10, MALLOC_CAP_SPIRAM);
        if (nl && pcm) {
            size_t got = audio_listen_read(pcm, FRAME_N * 10);
            if (got)
                ws_send(pcm, got, true, fds, lis, n);
        }
        if (tick++ % 2)
            continue;                     // status and meters every 200 ms
        bool full = (tick / 2 % 5) == 0;  // full status once a second
        if (n == 0) {
            tick = 0;
            continue;
        }  // nobody watching: build nothing
        if (!full) {
            char m[128];
            meters_msg(m, sizeof(m));
            ws_broadcast(m, fds, n);
            continue;
        }
        cJSON *j = status_json(false);
        cJSON_AddStringToObject(j, "t", "status");
        char *s = cJSON_PrintUnformatted(j);
        cJSON_Delete(j);
        if (s) {
            ws_broadcast(s, fds, n);
            free(s);
        }
    }
}

// ---- voice: word pack and recordings ----------------------------------------------

static esp_err_t h_voice_get(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = voice_info_json();
    cJSON_AddBoolToObject(j, "voice_on", telem_voice_on());
    return send_json(r, j);
}

// POST /api/voice/upload?what=pack | id | node/2345 | msg/1..8, the body the file:
// a word pack, or raw 8 kHz mu-law (the page converts recordings).
static esp_err_t h_voice_upload(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    char q[64] = "", what[32] = "", err[128];
    httpd_req_get_url_query_str(r, q, sizeof(q));
    if (httpd_query_key_value(q, "what", what, sizeof(what)) != ESP_OK)
        return send_err(r, "400 Bad Request", "what=?");
    for (char *p = what; *p; p++)
        if (p[0] == '%' && p[1] == '2' && (p[2] == 'F' || p[2] == 'f')) {
            *p = '/';
            memmove(p + 1, p + 3, strlen(p + 3) + 1);
        }
    voice_up_t *u = voice_up_begin(what, r->content_len, err, sizeof(err));
    if (!u)
        return send_err(r, "400 Bad Request", err);
    uint8_t *buf = malloc(4096);
    int left = r->content_len, stalls = 0;
    bool ok = buf != NULL;
    if (!ok)
        snprintf(err, sizeof(err), "out of memory");
    while (ok && left > 0) {
        int n = httpd_req_recv(r, (char *)buf, left < 4096 ? left : 4096);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++stalls <= 3)
            continue;
        if (n <= 0) {
            snprintf(err, sizeof(err), "upload interrupted");
            ok = false;
            break;
        }
        stalls = 0;
        ok = voice_up_write(u, buf, n, err, sizeof(err));
        left -= n;
    }
    free(buf);
    if (!ok) {
        voice_up_abort(u);
        return send_err(r, "400 Bad Request", err);
    }
    if (!voice_up_finish(u, err, sizeof(err)))
        return send_err(r, "400 Bad Request", err);
    return send_json(r, voice_info_json());
}

static esp_err_t h_voice_delete(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const char *what = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "what")) : NULL;
    char err[96];
    bool ok = what && voice_delete(what, err, sizeof(err));
    if (!what)
        snprintf(err, sizeof(err), "expected {\"what\": ...}");
    cJSON_Delete(j);
    if (!ok)
        return send_err(r, "400 Bad Request", err);
    return send_json(r, voice_info_json());
}

// Plays on the front-panel speaker only: {"what": "time" | "id" | "node", "node": "2345"}
static esp_err_t h_voice_test(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const char *what = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "what")) : NULL;
    const char *node = j ? cJSON_GetStringValue(cJSON_GetObjectItem(j, "node")) : NULL;
    char say[112] = "";
    if (what && strcmp(what, "id") == 0)
        snprintf(say, sizeof(say), "custom/id");
    else if (what && strcmp(what, "msg") == 0 && node && node[0] >= '1' && node[0] <= '8' && !node[1])
        snprintf(say, sizeof(say), "custom/msg%s", node);  // "node" holds the message number
    else if (what && strcmp(what, "node") == 0 && node && node[0] && strlen(node) < 8 &&
             strspn(node, "0123456789") == strlen(node))
        snprintf(say, sizeof(say), "N%s rpt/connected-to N%s", node, g_cfg.node[0] ? g_cfg.node : "0");
    else if (what && strcmp(what, "time") == 0) {
        time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        snprintf(say, sizeof(say), "T%02d%02d", tm.tm_hour, tm.tm_min);
    }
    cJSON_Delete(j);
    if (!say[0])
        return send_err(r, "400 Bad Request", "nothing to play");
    if (!voice_say(say, false))
        return send_err(r, "409 Conflict", "storage is not ready");
    return send_ok(r);
}

// ---- scheduler ----------------------------------------------------------------

static esp_err_t h_sched_get(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    return send_json(r, sched_api_json());
}

// {"enable": bool?, "entries": [...]?}: everything is checked before anything changes
static esp_err_t h_sched_post(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    char err[96] = "";
    const cJSON *en = cJSON_GetObjectItem(j, "enable"), *list = cJSON_GetObjectItem(j, "entries");
    bool ok = !(en && !cJSON_IsBool(en));
    if (!ok)
        snprintf(err, sizeof(err), "enable must be true or false");
    if (ok && list)
        ok = sched_set_json(list, err, sizeof(err));
    if (ok && en)
        ok = sched_set_enable(cJSON_IsTrue(en), err, sizeof(err));
    cJSON_Delete(j);
    if (!ok)
        return send_err(r, "400 Bad Request", err);
    return send_json(r, sched_api_json());
}

static esp_err_t h_sched_run(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const cJSON *i = j ? cJSON_GetObjectItem(j, "i") : NULL;
    char err[48];
    bool ok = cJSON_IsNumber(i) && sched_run_now((int)i->valuedouble, err, sizeof(err));
    if (!cJSON_IsNumber(i))
        snprintf(err, sizeof(err), "expected {\"i\": n}");
    cJSON_Delete(j);
    return ok ? send_ok(r) : send_err(r, "400 Bad Request", err);
}

static esp_err_t h_sched_preview(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    if (!j)
        return send_err(r, "400 Bad Request", "bad JSON");
    cJSON *o = sched_preview_json(j);
    cJSON_Delete(j);
    // A bad entry is a 400 with the reason, as the other APIs answer.
    const cJSON *err = cJSON_GetObjectItem(o, "error");
    if (cJSON_IsString(err)) {
        esp_err_t ret = send_err(r, "400 Bad Request", err->valuestring);
        cJSON_Delete(o);
        return ret;
    }
    return send_json(r, o);
}

// {"t": seconds since 1970}: the page's clock, for a node that has no NTP.
// Never over an NTP time.
static esp_err_t h_time(httpd_req_t *r)
{
    REQUIRE_AUTH(r);
    cJSON *j = read_json(r);
    const cJSON *t = j ? cJSON_GetObjectItem(j, "t") : NULL;
    if (!cJSON_IsNumber(t)) {
        cJSON_Delete(j);
        return send_err(r, "400 Bad Request", "expected {\"t\": seconds}");
    }
    bool ok = sched_clock_set_browser((time_t)t->valuedouble);
    cJSON_Delete(j);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", ok);
    cJSON_AddStringToObject(o, "src", sched_clock_name());
    return send_json(r, o);
}

// ---- start ------------------------------------------------------------------------

// Every API and page handler runs behind this: Host header check first.
static esp_err_t h_guard(httpd_req_t *r)
{
    if (!host_ok(r))
        return send_err(r, "421 Misdirected Request", "use the node's address or name");
    esp_err_t (*h)(httpd_req_t *) = r->user_ctx;
    return h(r);
}

void web_start(void)
{
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.core_id = 1;  // core 0 carries Wi-Fi/lwIP; six clients on core 0 starved IDLE0 and tripped the watchdog
    c.task_priority = 5;
    c.stack_size = 8192;
    c.max_uri_handlers = 56;
    // keep this below CONFIG_LWIP_MAX_SOCKETS minus the other sockets (see
    // sdkconfig.defaults) so httpd hits its own limit first and LRU purge works
    c.max_open_sockets = 7;
    c.lru_purge_enable = true;
    c.send_wait_timeout = 2;  // seconds; the default 5 let one stuck socket stall every request
    c.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&s_srv, &c) != ESP_OK) {
        ESP_LOGE(TAG, "httpd start failed");
        return;
    }

    const httpd_uri_t uris[] = {
        { "/", HTTP_GET, h_index },
        { "/help", HTTP_GET, h_help_page },
        { "/api/session", HTTP_GET, h_session },
        { "/api/status", HTTP_GET, h_status },
        { "/api/dash", HTTP_GET, h_dash },
        { "/api/login", HTTP_POST, h_login },
        { "/api/logout", HTTP_POST, h_logout },
        { "/api/setup", HTTP_POST, h_setup },
        { "/api/config", HTTP_GET, h_config_get },
        { "/api/config", HTTP_POST, h_config_post },
        { "/api/schema", HTTP_GET, h_schema },
        { "/api/secrets", HTTP_POST, h_secrets },
        { "/api/actions", HTTP_GET, h_actions },
        { "/api/connect", HTTP_POST, h_connect },
        { "/api/disconnect", HTTP_POST, h_disconnect },
        { "/api/dtmf", HTTP_POST, h_dtmf },
        { "/api/link_dtmf", HTTP_POST, h_link_dtmf },
        { "/api/ptt_test", HTTP_POST, h_ptt_test },
        { "/api/radio_setup", HTTP_POST, h_radio_setup },
        { "/api/link_test", HTTP_POST, h_link_test },
        { "/api/cat", HTTP_POST, h_cat },
        { "/api/cat/profiles", HTTP_GET, h_cat_profiles },
        { "/api/cat/profiles/file", HTTP_GET, h_cat_profiles_file_get },
        { "/api/cat/profiles/file", HTTP_POST, h_cat_profiles_file_post },
        { "/api/cat/profiles/clear", HTTP_POST, h_cat_profiles_clear },
        { "/api/cat/detect", HTTP_POST, h_cat_detect },
        { "/api/cat/detect", HTTP_GET, h_cat_detect_get },
        { "/api/ct_test", HTTP_POST, h_ct_test },
        { "/api/peer_check", HTTP_POST, h_peer_check },
        { "/api/wifi/scan", HTTP_GET, h_scan },
        { "/api/logs", HTTP_GET, h_logs },
        { "/api/help", HTTP_GET, h_help },
        { "/api/reboot", HTTP_POST, h_reboot },
        { "/api/factory_reset", HTTP_POST, h_factory },
        { "/api/ota", HTTP_POST, h_ota },
        { "/api/ota", HTTP_GET, h_ota_info },
        { "/api/ota/check", HTTP_POST, h_ota_check },
        { "/api/ota/install", HTTP_POST, h_ota_install },
        { "/api/ota/switch", HTTP_POST, h_ota_switch },
        { "/api/sched", HTTP_GET, h_sched_get },
        { "/api/sched", HTTP_POST, h_sched_post },
        { "/api/sched/run", HTTP_POST, h_sched_run },
        { "/api/sched/preview", HTTP_POST, h_sched_preview },
        { "/api/time", HTTP_POST, h_time },
        { "/api/voice", HTTP_GET, h_voice_get },
        { "/api/voice/upload", HTTP_POST, h_voice_upload },
        { "/api/voice/delete", HTTP_POST, h_voice_delete },
        { "/api/voice/test", HTTP_POST, h_voice_test },
#if CONFIG_ALLSTAR_AUDIO_DIAG
        { "/api/diag", HTTP_GET, h_diag },
        { "/api/diag", HTTP_POST, h_diag },
#endif
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_uri_t u = uris[i];
        u.user_ctx = (void *)u.handler;  // h_guard calls the real handler
        u.handler = h_guard;
        httpd_register_uri_handler(s_srv, &u);
    }
    httpd_uri_t ws = { .uri = "/ws", .method = HTTP_GET, .handler = h_ws, .is_websocket = true };
#if WS_HANDSHAKE_CB
    ws.ws_pre_handshake_cb = ws_pre_handshake;
    ws.ws_post_handshake_cb = ws_post_handshake;
#endif
    httpd_register_uri_handler(s_srv, &ws);
    httpd_register_err_handler(s_srv, HTTPD_404_NOT_FOUND, h_captive);
    dash_stats_init();
    xTaskCreatePinnedToCore(ws_task, "ws_push", 4096, NULL, 5, NULL, 0);
    ESP_LOGI(TAG, "web UI on port 80");
}
