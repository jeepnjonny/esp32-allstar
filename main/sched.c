// SPDX-License-Identifier: GPL-3.0-or-later
// Scheduler glue: entry storage, the run loop, results and the JSON forms.
// The rules (which entry is due when) are in sched_core.c.
#include "sched.h"
#include "sched_core.h"
#include "cmd_table.h"
#include "commands.h"
#include "config.h"
#include "control.h"
#include "logbuf.h"
#include "node_state.h"
#include "voice.h"
#include "setup_mode.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "sched";

#define TICK_MS         500
#define CLEAR_NEEDED_MS 1000        // the channel must stay clear this long before we key up
#define CLEAR_WAIT_MS   120000      // give up on a busy channel after this
#define CMD_GAP_MS      250         // between the commands of one entry: the command queue is short
#define REAPPLY_AFTER_S 15          // let links and the radio come up before re-applying
#define NEXT_REFRESH_S  300         // recompute next runs this often even when nothing changed
#define CLOCK_MIN_EPOCH 1735689600  // 2025-01-01: an earlier time is the chip's unset clock

// ---- the clock ---------------------------------------------------------------

static volatile sched_clk_t s_src;
static volatile uint32_t s_set_up_s;  // uptime when the clock was last set
static volatile bool s_restart;       // sched_clock_restart() asked

sched_clk_t sched_clock_src(void)
{
    return s_src;
}
bool sched_clock_valid(void)
{
    return s_src != SCHED_CLK_NONE;
}

const char *sched_clock_name(void)
{
    static const char *const n[] = { "none", "kept", "browser", "http", "ntp" };
    return n[s_src];
}

void sched_clock_ntp(void)
{
    s_src = SCHED_CLK_NTP;
    s_set_up_s = uptime_s();
}

bool sched_clock_set_browser(time_t t)
{
    if (s_src >= SCHED_CLK_HTTP)
        return false;  // a server's or NTP's time is better
    if (t < CLOCK_MIN_EPOCH || t > 4102444800)
        return false;  // 2025..2100
    struct timeval tv = { .tv_sec = t };
    if (settimeofday(&tv, NULL) != 0)
        return false;
    s_src = SCHED_CLK_BROWSER;
    s_set_up_s = uptime_s();
    logbuf_clock_ok();
    ESP_LOGI(TAG, "clock set from the browser");
    return true;
}

bool sched_clock_set_http(time_t t)
{
    if (s_src == SCHED_CLK_NTP)
        return false;
    if (t < CLOCK_MIN_EPOCH || t > 4102444800)
        return false;
    time_t now = time(NULL);
    // the Date header has 1 s resolution plus network delay: leave a close clock alone
    if (now < CLOCK_MIN_EPOCH || now - t > 2 || t - now > 2) {
        struct timeval tv = { .tv_sec = t };
        if (settimeofday(&tv, NULL) != 0)
            return false;
        logbuf_clock_ok();
        ESP_LOGI(TAG, "clock set from the AllStarLink server");
    }
    s_src = SCHED_CLK_HTTP;
    s_set_up_s = uptime_s();
    return true;
}

void sched_clock_restart(void)
{
    s_restart = true;
}

// ---- state -------------------------------------------------------------------

static SemaphoreHandle_t s_mu;  // guards everything below up to "task only"
#define LOCK()   xSemaphoreTake(s_mu, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_mu)

static sched_entry_t s_list[SCHED_MAX];
static int s_n;
static uint32_t s_gen;  // bumps when the list changes
static bool s_save_pending;
// per entry, in RAM only
static time_t s_last[SCHED_MAX];  // when it last ran (0: never, or no clock)
static char s_res[SCHED_MAX][8];  // "ok" "refused" "skipped" "busy" "waiting" or ""
static char s_why[SCHED_MAX][48];
static time_t s_next[SCHED_MAX];  // cached next run, 0 for none
static int s_last_idx = -1;       // entry with the most recent result
static uint32_t s_req;            // bit i: run entry i at the next tick

// task only
EXT_RAM_BSS_ATTR static sched_entry_t s_work[SCHED_MAX];  // PSRAM: copies, not hot
static sched_clock_t s_clk;                               // the minute walker of sched_core
static int32_t s_key[SCHED_MAX];                          // last local minute each entry ran in
static bool s_started[SCHED_MAX];                         // startup entries that have run
static uint64_t s_boot_due_ms[SCHED_MAX];                 // interval entries with no clock: next run, from boot
static bool s_waiting[SCHED_MAX];                         // say/cw queued for a clear channel
static uint32_t s_wait_t0[SCHED_MAX];
static uint32_t s_hold_until_ms;  // a say/cw is on its way out: wait before the next
static uint32_t s_clear_since_ms;
static bool s_was_valid, s_reapply_due;

static uint64_t uptime_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void result_set(int i, const char *res, const char *why)
{
    LOCK();
    strlcpy(s_res[i], res, sizeof(s_res[i]));
    strlcpy(s_why[i], why, sizeof(s_why[i]));
    s_last[i] = sched_clock_valid() ? time(NULL) : 0;
    s_last_idx = i;
    UNLOCK();
}

// ---- JSON <-> entry ------------------------------------------------------------

static void hhmm(char *out, int n, int minutes)
{
    snprintf(out, n, "%02d:%02d", minutes / 60, minutes % 60);
}

static cJSON *entry_json(const sched_entry_t *e)
{
    cJSON *o = cJSON_CreateObject();
    char b[16];
    cJSON_AddBoolToObject(o, "on", e->on);
    cJSON_AddStringToObject(o, "name", e->name);
    cJSON_AddStringToObject(o, "type", sched_type_name(e->type));
    cJSON_AddStringToObject(o, "act", sched_act_name(e->act));
    cJSON_AddStringToObject(o, "action", e->action);
    hhmm(b, sizeof(b), e->hh * 60 + e->mm);
    cJSON_AddStringToObject(o, "at", b);
    cJSON_AddNumberToObject(o, "days", e->days);
    cJSON_AddNumberToObject(o, "mday", e->mday);
    cJSON_AddNumberToObject(o, "nth", e->nth);
    cJSON_AddNumberToObject(o, "wday", e->wday);
    snprintf(b, sizeof(b), "%04d-%02d-%02d", e->year ? e->year : 2000, e->month ? e->month : 1, e->mday ? e->mday : 1);
    cJSON_AddStringToObject(o, "date", b);
    cJSON_AddNumberToObject(o, "every", e->every_min);
    hhmm(b, sizeof(b), e->win_start);
    cJSON_AddStringToObject(o, "from", b);
    hhmm(b, sizeof(b), e->win_end);
    cJSON_AddStringToObject(o, "to", b);
    cJSON_AddNumberToObject(o, "delay", e->delay_s);
    cJSON_AddBoolToObject(o, "reapply", e->reapply);
    return o;
}

// "7:05" or "07:05" -> minutes after midnight, or -1
static int parse_hhmm(const char *s)
{
    int h, m, n = 0;
    if (!s || sscanf(s, "%d:%d%n", &h, &m, &n) != 2 || s[n] || h < 0 || h > 23 || m < 0 || m > 59)
        return -1;
    return h * 60 + m;
}

// Optional number field: leaves *out alone when absent.
static bool num_field(const cJSON *j, const char *key, int lo, int hi, int *out, char *err, int el)
{
    const cJSON *v = cJSON_GetObjectItem(j, key);
    if (!v)
        return true;
    if (!cJSON_IsNumber(v) || v->valuedouble < lo || v->valuedouble > hi) {
        snprintf(err, el, "%s must be %d to %d", key, lo, hi);
        return false;
    }
    *out = (int)v->valuedouble;
    return true;
}

static bool time_field(const cJSON *j, const char *key, int *minutes, bool required, char *err, int el)
{
    const cJSON *v = cJSON_GetObjectItem(j, key);
    if (!v) {
        if (required) {
            snprintf(err, el, "%s is missing", key);
            return false;
        }
        return true;
    }
    int m = cJSON_IsString(v) ? parse_hhmm(v->valuestring) : -1;
    if (m < 0) {
        snprintf(err, el, "%s must be a time like 18:55", key);
        return false;
    }
    *minutes = m;
    return true;
}

static bool bool_field(const cJSON *j, const char *key, bool def)
{
    const cJSON *v = cJSON_GetObjectItem(j, key);
    if (cJSON_IsBool(v))
        return cJSON_IsTrue(v);
    if (cJSON_IsNumber(v))
        return v->valuedouble != 0;
    return def;
}

// Fills e from the JSON form and checks it with the rules in sched_core.
// Command words are checked separately (check_commands): they can change.
static bool entry_parse(const cJSON *j, sched_entry_t *e, char *err, int el)
{
    memset(e, 0, sizeof(*e));
    e->days = SCHED_DAYS_ALL;
    if (!cJSON_IsObject(j)) {
        snprintf(err, el, "not an entry");
        return false;
    }
    const cJSON *v;
    e->on = bool_field(j, "on", true);
    e->reapply = bool_field(j, "reapply", false);
    v = cJSON_GetObjectItem(j, "type");
    int t = cJSON_IsString(v) ? sched_type_by_name(v->valuestring) : -1;
    if (t < 0) {
        snprintf(err, el, "unknown type");
        return false;
    }
    e->type = t;
    v = cJSON_GetObjectItem(j, "act");
    int a = cJSON_IsString(v) ? sched_act_by_name(v->valuestring) : -1;
    if (a < 0) {
        snprintf(err, el, "unknown action type");
        return false;
    }
    e->act = a;
    v = cJSON_GetObjectItem(j, "name");
    if (v) {
        if (!cJSON_IsString(v) || strlen(v->valuestring) >= sizeof(e->name)) {
            snprintf(err, el, "name is at most %d characters", SCHED_NAME_LEN - 1);
            return false;
        }
        strcpy(e->name, v->valuestring);
    }
    v = cJSON_GetObjectItem(j, "action");
    if (!cJSON_IsString(v) || !v->valuestring[0] || strlen(v->valuestring) >= sizeof(e->action)) {
        snprintf(err, el, "action is missing or longer than %d characters", SCHED_ACT_LEN - 1);
        return false;
    }
    strcpy(e->action, v->valuestring);

    int at = 0, from = 0, to = 0, n;
    bool uses_at = t == SCHED_DAILY || t == SCHED_MONTHLY || t == SCHED_ONCE;
    if (!time_field(j, "at", &at, uses_at, err, el))
        return false;
    e->hh = at / 60;
    e->mm = at % 60;
    if (!time_field(j, "from", &from, false, err, el) || !time_field(j, "to", &to, false, err, el))
        return false;
    e->win_start = from;
    e->win_end = to;
    n = e->days;
    if (!num_field(j, "days", 0, 127, &n, err, el))
        return false;
    e->days = n;
    n = 0;
    if (!num_field(j, "mday", 0, 31, &n, err, el))
        return false;
    e->mday = n;
    n = 0;
    if (!num_field(j, "nth", 0, 5, &n, err, el))
        return false;
    e->nth = n;
    n = 0;
    if (!num_field(j, "wday", 0, 6, &n, err, el))
        return false;
    e->wday = n;
    n = 0;
    if (!num_field(j, "every", 0, 65535, &n, err, el))
        return false;
    e->every_min = n;
    n = 0;
    if (!num_field(j, "delay", 0, 65535, &n, err, el))
        return false;
    e->delay_s = n;
    if (t == SCHED_ONCE) {
        v = cJSON_GetObjectItem(j, "date");
        int y, mo, d, k = 0;
        if (!cJSON_IsString(v) || sscanf(v->valuestring, "%d-%d-%d%n", &y, &mo, &d, &k) != 3 || v->valuestring[k] ||
            y < 2000 || y > 2100 || mo < 1 || mo > 12 || d < 1 || d > 31) {
            snprintf(err, el, "date must look like 2027-01-15");
            return false;
        }
        e->year = y;
        e->month = mo;
        e->mday = d;
    }
    return sched_entry_valid(e, err, el);
}

// The commands of a "cmd" entry. Words are split the way a macro is, so an
// ASL-style run like "*32000*81" (from an imported rpt.conf) is two
// commands, as it is in app_rpt. Returns the count, or -1 if too many.
static int entry_cmds(const char *action, char w[CFG_MACRO_CMDS][32])
{
    return cmd_split_macro(g_cfg.cmds, action, w, CFG_MACRO_CMDS);
}

// Every command of a "cmd" entry must be a macro or a known command.
static bool check_commands(const sched_entry_t *e, char *err, int el)
{
    if (e->act != SCHED_ACT_CMD)
        return true;
    char w[CFG_MACRO_CMDS][32];
    int n = entry_cmds(e->action, w);
    if (n <= 0) {
        snprintf(err, el, "give 1 to %d commands", CFG_MACRO_CMDS);
        return false;
    }
    for (int i = 0; i < n; i++)
        if (!commands_known(w[i])) {
            snprintf(err, el, "%.31s is not a command or macro", w[i]);
            return false;
        }
    return true;
}

// The httpd task is the only caller of the parse functions after start-up,
// so one static buffer holds the entries being checked.
EXT_RAM_BSS_ATTR static sched_entry_t s_parse[SCHED_MAX];  // PSRAM

static bool parse_all(const cJSON *arr, bool check_cmds, char *err, int el, int *count)
{
    if (!cJSON_IsArray(arr)) {
        snprintf(err, el, "entries must be a list");
        return false;
    }
    int n = cJSON_GetArraySize(arr);
    if (n > SCHED_MAX) {
        snprintf(err, el, "at most %d entries", SCHED_MAX);
        return false;
    }
    char why[96];
    for (int i = 0; i < n; i++) {
        if (!entry_parse(cJSON_GetArrayItem(arr, i), &s_parse[i], why, sizeof(why)) ||
            (check_cmds && !check_commands(&s_parse[i], why, sizeof(why)))) {
            snprintf(err, el, "entry %d: %s", i + 1, why);
            return false;
        }
    }
    *count = n;
    return true;
}

bool sched_check_json(const cJSON *arr, char *err, int el)
{
    int n;
    return parse_all(arr, true, err, el, &n);
}

cJSON *sched_entries_json(void)
{
    cJSON *a = cJSON_CreateArray();
    LOCK();
    for (int i = 0; i < s_n; i++)
        cJSON_AddItemToArray(a, entry_json(&s_list[i]));
    UNLOCK();
    return a;
}

// ---- storage -------------------------------------------------------------------

// A blob, not a string: 20 entries are longer than NVS's 4000-byte string limit.
static void save_now(void)
{
    cJSON *a = sched_entries_json();
    char *s = cJSON_PrintUnformatted(a);
    cJSON_Delete(a);
    if (!s)
        return;
    nvs_handle_t h;
    bool ok = false;
    if (nvs_open("config", NVS_READWRITE, &h) == ESP_OK) {
        ok = nvs_set_blob(h, "sched", s, strlen(s)) == ESP_OK && nvs_commit(h) == ESP_OK;
        nvs_close(h);
    }
    free(s);
    ESP_LOGI(TAG, "saved (%s)", ok ? "ok" : "FAILED");
}

static void load(void)
{
    nvs_handle_t h;
    if (nvs_open("config", NVS_READONLY, &h) != ESP_OK)
        return;
    size_t len = 0;
    if (nvs_get_blob(h, "sched", NULL, &len) == ESP_OK && len > 0) {
        char *s = malloc(len + 1);
        if (s && nvs_get_blob(h, "sched", s, &len) == ESP_OK) {
            s[len] = 0;
            cJSON *a = cJSON_Parse(s);
            char err[80];
            // not commands_known(): a macro may have been deleted since, and that is reported when it runs
            for (int i = 0; a && i < cJSON_GetArraySize(a) && s_n < SCHED_MAX; i++) {
                if (entry_parse(cJSON_GetArrayItem(a, i), &s_list[s_n], err, sizeof(err)))
                    s_n++;
                else
                    ESP_LOGW(TAG, "stored entry %d dropped: %s", i + 1, err);
            }
            cJSON_Delete(a);
        }
        free(s);
    }
    nvs_close(h);
    ESP_LOGI(TAG, "%d entries", s_n);
}

// Replacing the list: results and "already ran" marks belong to the old one.
static void reset_runtime(void)
{
    memset(s_last, 0, sizeof(s_last));
    memset(s_res, 0, sizeof(s_res));
    memset(s_why, 0, sizeof(s_why));
    memset(s_next, 0, sizeof(s_next));
    s_last_idx = -1;
    s_req = 0;
    memset(s_started, 1, sizeof(s_started));  // startup entries run at boot, not when edited
    memset(s_boot_due_ms, 0, sizeof(s_boot_due_ms));
    s_gen++;
    s_restart = true;
}

bool sched_set_json(const cJSON *arr, char *err, int el)
{
    int n;
    if (!parse_all(arr, true, err, el, &n))
        return false;
    LOCK();
    memcpy(s_list, s_parse, n * sizeof(s_list[0]));
    s_n = n;
    reset_runtime();
    s_save_pending = true;  // the task writes it once the radio is not keyed
    UNLOCK();
    return true;
}

// ---- control -------------------------------------------------------------------

bool sched_running(void)
{
    return g_cfg.sched_enable && !g_ctl.sched_off;
}

bool sched_set_enable(bool on, char *err, int el)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "sched_enable", on);
    bool ok = config_apply_json(j, err, el);
    cJSON_Delete(j);
    if (!ok)
        return false;
    if (on)
        g_ctl.sched_off = false;  // the switch on the page means "run"
    config_save();
    return true;
}

// once: the entry turns itself off. Called with the lock held.
static void request_locked(int i, bool manual)
{
    s_req |= 1u << i;
    if (!manual && s_list[i].type == SCHED_ONCE) {
        s_list[i].on = false;
        s_save_pending = true;
        s_gen++;
    }
}

static void request_run(int i, bool manual)
{
    LOCK();
    if (i < s_n)
        request_locked(i, manual);
    UNLOCK();
}

bool sched_run_now(int i, char *err, int el)
{
    LOCK();
    bool ok = i >= 0 && i < s_n;
    if (ok)
        request_locked(i, true);
    UNLOCK();
    if (!ok)
        snprintf(err, el, "no entry %d", i);
    return ok;
}

// ---- running an entry ----------------------------------------------------------

// Nobody receiving on either port, no link or mic audio going out, nothing
// of ours on the air. telem_ports picks which transmitters count, the same
// ones the announcements use.
static bool channel_clear(void)
{
    for (int p = 0; p < NPORTS; p++) {
        const port_state_t *ps = &g_state.port[p];
        if (ps->rx_active || ps->tx_audio)
            return false;
        bool announces = g_cfg.telem_ports == TELEM_BOTH || (g_cfg.telem_ports == TELEM_P1 ? p == 0 : p == 1);
        if (announces && ps->ptt_out)
            return false;
    }
    return !g_state.mic_ptt;
}

static void start_run(int i)
{
    if (setup_mode_active()) {
        result_set(i, "refused", "radio setup in progress");
        return;
    }
    sched_entry_t e;
    LOCK();
    e = s_list[i];
    UNLOCK();
    ESP_LOGI(TAG, "run \"%s\" (%s: %s)", e.name, sched_act_name(e.act), e.action);
    if (e.act == SCHED_ACT_CMD) {
        char w[CFG_MACRO_CMDS][32], why[48];
        int n = entry_cmds(e.action, w);
        for (int k = 0; k < n; k++) {
            if (!commands_known(w[k])) {
                snprintf(why, sizeof(why), "%.30s is not a command", w[k]);
                result_set(i, "refused", why);
                return;
            }
        }
        for (int k = 0; k < n; k++) {
            commands_submit(w[k], CMD_SRC_SCHED);
            if (k + 1 < n)
                vTaskDelay(pdMS_TO_TICKS(CMD_GAP_MS));
        }
        result_set(i, n > 0 ? "ok" : "refused", n > 0 ? "" : "no command");
        return;
    }
    if (g_ctl.tx_disabled) {
        result_set(i, "refused", "transmitter disabled");
        return;
    }
    if (e.act == SCHED_ACT_SAY && !voice_ready()) {
        result_set(i, "refused", "no voice pack");
        return;
    }
    s_waiting[i] = true;
    s_wait_t0[i] = now_ms();
    result_set(i, "waiting", "channel not clear");
}

// Plays at most one waiting say/cw entry per call, when the channel has
// been clear for a moment. Entries that wait too long are dropped.
static void play_waiting(void)
{
    uint32_t t = now_ms();
    bool clear = channel_clear();
    if (!clear)
        s_clear_since_ms = 0;
    else if (!s_clear_since_ms)
        s_clear_since_ms = t ? t : 1;
    bool ready = clear && t - s_clear_since_ms >= CLEAR_NEEDED_MS && (int32_t)(t - s_hold_until_ms) >= 0;
    for (int i = 0; i < SCHED_MAX; i++) {
        if (!s_waiting[i])
            continue;
        if (g_ctl.tx_disabled) {
            s_waiting[i] = false;
            result_set(i, "refused", "transmitter disabled");
            continue;
        }
        if (t - s_wait_t0[i] >= CLEAR_WAIT_MS) {
            s_waiting[i] = false;
            result_set(i, "busy", "channel not clear for 2 minutes");
            continue;
        }
        if (!ready)
            continue;
        sched_entry_t e;
        LOCK();
        e = s_list[i];
        UNLOCK();
        s_waiting[i] = false;
        ready = false;
        if (e.act == SCHED_ACT_SAY) {
            // a bare T says the time it plays at
            char say[SCHED_ACT_LEN + 16];
            struct tm lt;
            time_t now = time(NULL);
            localtime_r(&now, &lt);
            sched_say_expand(e.action, &lt, say, sizeof(say));
            if (voice_say(say, true))
                result_set(i, "ok", "");
            else
                result_set(i, "refused", "voice is busy or not ready");
            s_hold_until_ms = t + 6000;
        } else {
            telem_send_always(e.action);
            result_set(i, "ok", "");
            s_hold_until_ms = t + 1000 + (uint32_t)strlen(e.action) * 12000 / (g_cfg.cw_wpm > 0 ? g_cfg.cw_wpm : 20);
        }
    }
}

// ---- next runs -------------------------------------------------------------------

static void next_refresh(time_t now)
{
    LOCK();
    memcpy(s_work, s_list, sizeof(s_work));
    int n = s_n;
    uint32_t gen = s_gen;
    UNLOCK();
    time_t nx[SCHED_MAX] = { 0 };
    for (int i = 0; i < n; i++)
        nx[i] = s_work[i].on && sched_clock_valid() ? sched_next(&s_work[i], now) : 0;
    LOCK();
    if (gen == s_gen)
        memcpy(s_next, nx, sizeof(s_next));
    UNLOCK();
}

// ---- the task -------------------------------------------------------------------

// Runs, oldest first, the latest past occurrence of each re-apply entry, so
// a pair like "linking off 22:00" / "linking on 06:00" ends in the state
// the newer one set, whatever their order in the list.
static void reapply(time_t now)
{
    time_t when[SCHED_MAX] = { 0 };
    for (int i = 0; i < SCHED_MAX; i++) {
        sched_entry_t e = { 0 };
        LOCK();
        bool have = i < s_n;
        if (have)
            e = s_list[i];
        UNLOCK();
        if (have && e.on && e.reapply)
            when[i] = sched_prev(&e, now);
    }
    for (;;) {
        int pick = -1;
        for (int i = 0; i < SCHED_MAX; i++)
            if (when[i] && (pick < 0 || when[i] < when[pick]))
                pick = i;
        if (pick < 0)
            break;
        when[pick] = 0;
        LOCK();
        bool still = pick < s_n;
        UNLOCK();
        if (!still)
            continue;
        ESP_LOGI(TAG, "re-applying entry %d", pick + 1);
        request_run(pick, false);
        start_run(pick);  // now, before the next one's turn
        LOCK();
        s_req &= ~(1u << pick);
        UNLOCK();
    }
}

static void tick(void)
{
    if (setup_mode_active())
        return;  // radio setup pauses the scheduler
    time_t now = time(NULL);
    bool valid = sched_clock_valid();
    bool running = sched_running();
    uint64_t up = uptime_ms();

    if (s_restart) {
        s_restart = false;
        sched_clock_reset(&s_clk);
        memset(s_key, 0x80, sizeof(s_key));  // very negative: nothing has run this minute
    }
    if (valid && !s_was_valid) {
        s_was_valid = true;
        s_reapply_due = true;
        sched_clock_reset(&s_clk);
    }
    if (s_reapply_due && valid && uptime_s() >= REAPPLY_AFTER_S) {
        s_reapply_due = false;
        if (running)
            reapply(now);
    }

    LOCK();
    int n = s_n;
    UNLOCK();
    if (!running) {
        sched_clock_reset(&s_clk);   // no catching up when it is switched back on
        for (int i = 0; i < n; i++)  // and startup entries do not run late either
            if (s_list[i].type == SCHED_STARTUP && up >= (uint64_t)s_list[i].delay_s * 1000)
                s_started[i] = true;
    } else {
        for (int i = 0; i < n; i++) {
            sched_entry_t e;
            LOCK();
            e = s_list[i];
            UNLOCK();
            if (!e.on)
                continue;
            if (e.type == SCHED_STARTUP && !s_started[i] && up >= (uint64_t)e.delay_s * 1000) {
                s_started[i] = true;
                request_run(i, false);
            } else if (e.type == SCHED_INTERVAL && !valid) {
                // no clock: every N minutes counted from boot, window and days ignored
                uint64_t every = (uint64_t)e.every_min * 60000;
                if (!s_boot_due_ms[i])
                    s_boot_due_ms[i] = (up / every + 1) * every;
                if (up >= s_boot_due_ms[i]) {
                    s_boot_due_ms[i] += every;
                    request_run(i, false);
                }
            }
        }
        if (valid) {
            uint8_t due[SCHED_MAX];
            LOCK();
            int k = sched_step(&s_clk, s_list, s_n, s_key, now, due, SCHED_MAX);
            UNLOCK();
            for (int j = 0; j < k; j++) {
                LOCK();
                bool on = due[j] < s_n && s_list[due[j]].on;
                UNLOCK();
                if (on)
                    request_run(due[j], false);
            }
        }
    }
    // an entry that was added or turned on mid-run has no "already started" mark to lose
    LOCK();
    uint32_t req = s_req;
    s_req = 0;
    UNLOCK();
    for (int i = 0; i < SCHED_MAX; i++)
        if (req & (1u << i)) {
            if (!s_waiting[i])
                start_run(i);
        }
    play_waiting();

    // next runs: when one has passed, when the list changed, and now and then (time zone, DST)
    static uint32_t gen_seen, last_refresh_s;
    static time_t soonest;
    LOCK();
    uint32_t gen = s_gen;
    UNLOCK();
    if (gen != gen_seen || (valid && soonest && now >= soonest) || uptime_s() - last_refresh_s >= NEXT_REFRESH_S) {
        gen_seen = gen;
        last_refresh_s = uptime_s();
        next_refresh(now);
        soonest = 0;
        LOCK();
        for (int i = 0; i < s_n; i++)
            if (s_next[i] && (!soonest || s_next[i] < soonest))
                soonest = s_next[i];
        UNLOCK();
    }

    // the once-entries that turned themselves off: write them when the radio is not keyed
    if (s_save_pending && !g_state.ptt_out) {
        LOCK();
        s_save_pending = false;
        UNLOCK();
        save_now();
    }
}

static void sched_task(void *arg)
{
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        tick();
    }
}

void sched_init(void)
{
    s_mu = xSemaphoreCreateMutex();
    // ESP system time survives esp_restart(): a time after 2025 was set before this boot
    if (time(NULL) >= CLOCK_MIN_EPOCH) {
        s_src = SCHED_CLK_KEPT;
        s_set_up_s = uptime_s();
        logbuf_clock_ok();
    }
    memset(s_key, 0x80, sizeof(s_key));
    sched_clock_reset(&s_clk);
    load();
    xTaskCreatePinnedToCore(sched_task, "sched", 5120, NULL, 3, NULL, 1);
}

// ---- JSON for the web page -------------------------------------------------------

static void local_label(char *out, int n, time_t t, const char *fmt)
{
    struct tm tm;
    out[0] = 0;
    if (t > 0 && localtime_r(&t, &tm))
        strftime(out, n, fmt, &tm);
}

cJSON *sched_api_json(void)
{
    time_t now = time(NULL);
    char b[32];
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "enable", g_cfg.sched_enable);
    cJSON_AddBoolToObject(j, "running", sched_running());
    cJSON_AddBoolToObject(j, "dtmf_off", g_ctl.sched_off);
    cJSON_AddNumberToObject(j, "max", SCHED_MAX);
    cJSON *c = cJSON_AddObjectToObject(j, "clock");
    cJSON_AddBoolToObject(c, "set", sched_clock_valid());
    cJSON_AddStringToObject(c, "src", sched_clock_name());
    cJSON_AddNumberToObject(c, "age_s", sched_clock_valid() ? (int)(uptime_s() - s_set_up_s) : -1);
    cJSON_AddNumberToObject(c, "now", (double)now);
    local_label(b, sizeof(b), sched_clock_valid() ? now : 0, "%a %d %b %H:%M");
    cJSON_AddStringToObject(c, "local", b);
    cJSON_AddStringToObject(c, "tz", g_cfg.tz);
    cJSON *a = cJSON_AddArrayToObject(j, "entries");
    LOCK();
    for (int i = 0; i < s_n; i++) {
        cJSON *o = entry_json(&s_list[i]);
        cJSON_AddNumberToObject(o, "next", (double)s_next[i]);
        local_label(b, sizeof(b), s_next[i], "%a %d %b %H:%M");
        cJSON_AddStringToObject(o, "next_local", b);
        cJSON_AddNumberToObject(o, "last", (double)s_last[i]);
        cJSON_AddStringToObject(o, "result", s_res[i]);
        cJSON_AddStringToObject(o, "why", s_why[i]);
        cJSON_AddItemToArray(a, o);
    }
    UNLOCK();
    return j;
}

cJSON *sched_status_json(void)
{
    char b[24];
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "running", sched_running());
    cJSON_AddBoolToObject(j, "enable", g_cfg.sched_enable);
    cJSON_AddBoolToObject(j, "dtmf_off", g_ctl.sched_off);
    cJSON_AddStringToObject(j, "clock", sched_clock_name());
    cJSON *nx = cJSON_AddArrayToObject(j, "next");
    LOCK();
    bool used[SCHED_MAX] = { 0 };
    for (int k = 0; k < 3; k++) {  // the three soonest enabled entries
        int best = -1;
        for (int i = 0; i < s_n; i++)
            if (!used[i] && s_list[i].on && s_next[i] && (best < 0 || s_next[i] < s_next[best]))
                best = i;
        if (best < 0)
            break;
        used[best] = true;
        cJSON *r = cJSON_CreateArray();
        cJSON_AddItemToArray(r, cJSON_CreateNumber(best));
        cJSON_AddItemToArray(r, cJSON_CreateNumber((double)s_next[best]));
        cJSON_AddItemToArray(r, cJSON_CreateString(s_list[best].name));
        local_label(b, sizeof(b), s_next[best], "%a %H:%M");
        cJSON_AddItemToArray(r, cJSON_CreateString(b));
        cJSON_AddItemToArray(nx, r);
    }
    if (s_last_idx >= 0 && s_last_idx < s_n) {
        int i = s_last_idx;
        cJSON *r = cJSON_AddArrayToObject(j, "last");
        cJSON_AddItemToArray(r, cJSON_CreateNumber(i));
        cJSON_AddItemToArray(r, cJSON_CreateNumber((double)s_last[i]));
        cJSON_AddItemToArray(r, cJSON_CreateString(s_list[i].name));
        cJSON_AddItemToArray(r, cJSON_CreateString(s_res[i]));
        cJSON_AddItemToArray(r, cJSON_CreateString(s_why[i]));
    } else {
        cJSON_AddNullToObject(j, "last");
    }
    UNLOCK();
    return j;
}

cJSON *sched_preview_json(const cJSON *entry)
{
    cJSON *j = cJSON_CreateObject();
    sched_entry_t e;
    char err[80];
    if (!entry_parse(entry, &e, err, sizeof(err))) {
        cJSON_AddStringToObject(j, "error", err);
        return j;
    }
    // No clock: empty lists and "clock": false, so the page can say why
    // without treating it as a mistake in the entry.
    cJSON *n = cJSON_AddArrayToObject(j, "next");
    cJSON *l = cJSON_AddArrayToObject(j, "local");
    cJSON_AddBoolToObject(j, "clock", sched_clock_valid());
    if (!sched_clock_valid())
        return j;
    time_t t = time(NULL);
    for (int k = 0; k < 3; k++) {
        t = sched_next(&e, t);
        if (!t)
            break;
        char b[32];
        local_label(b, sizeof(b), t, "%a %d %b %H:%M");
        cJSON_AddItemToArray(n, cJSON_CreateNumber((double)t));
        cJSON_AddItemToArray(l, cJSON_CreateString(b));
    }
    return j;
}
