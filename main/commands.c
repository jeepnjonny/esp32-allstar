// SPDX-License-Identifier: GPL-3.0-or-later
#include "commands.h"
#include "config.h"
#include "control.h"
#include "dtmf_auth.h"
#include "node_state.h"
#include "links.h"
#include "portlink.h"
#include "repeater.h"
#include "board.h"
#include "cat.h"
#include "cat_proto.h"
#include "dtmf_cmd.h"
#include "dash_stats.h"
#include "setup_mode.h"
#include "esp_app_desc.h"
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "cmd";
static QueueHandle_t s_q;
typedef struct {
    char cmd[32];
    cmd_src_t src;
} cmdmsg_t;

const char *commands_help(void)
{
    // built from the live command table; kept in PSRAM (about 3 KB)
    static char *buf;
    const size_t cap = 3584;
    if (!buf)
        buf = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf)
        return "";
    size_t n = 0;
    buf[0] = 0;
    bool auth = dtmf_auth_enabled();
    for (int i = 0; i < CFG_MAX_CMDS && n < cap - 120; i++) {
        const cfg_cmd_t *c = &g_cfg.cmds[i];
        if (!c->code[0])
            continue;
        n += snprintf(buf + n,
                      cap - n,
                      "%s%s  %s%s\n",
                      c->code,
                      cmd_action_arg(c->action),
                      CMD_ACTIONS[c->action].label,
                      c->login && auth ? " (needs login)" : "");
    }
    for (int i = 0; i < CFG_MAX_MACROS && n < cap - 60; i++) {
        const cfg_macro_t *m = &g_cfg.macros[i];
        if (m->code[0])
            n += snprintf(buf + n, cap - n, "%s  macro: runs %s\n", m->code, m->cmd);
    }
    return buf;
}

void commands_submit(const char *cmd, cmd_src_t src)
{
    if (setup_mode_active())
        return;  // radio setup pauses all commands
    cmdmsg_t m = { .src = src };
    strncpy(m.cmd, cmd, sizeof(m.cmd) - 1);
    if (s_q)
        xQueueSend(s_q, &m, 0);
}

bool commands_known(const char *c)
{
    for (int i = 0; i < CFG_MAX_MACROS; i++)
        if (g_cfg.macros[i].code[0] && strcmp(g_cfg.macros[i].code, c) == 0)
            return true;
    return cmd_match(g_cfg.cmds, c, NULL) != ACT_NONE;
}

// Telemetry replies, in CW. app_rpt's words become short CW: COMPLETE is R,
// an error is ?, and the control operator replies are app_rpt's own
// ARB_ALPHA strings (TOTENA, LNKDIS, ...).
// What the DTMF log (dashboard tile) records for the command being run. Only
// the top-level command writes it: a macro's own steps leave it alone.
static bool s_log_on, s_log_ok;
static char s_log_what[32];
static void log_what(bool ok, const char *what)
{
    if (!s_log_on)
        return;
    s_log_ok = ok;
    snprintf(s_log_what, sizeof(s_log_what), "%s", what);
}

static void ack(void)
{
    telem_complete();
}
static void nak(void)
{
    if (s_log_on)
        s_log_ok = false;
    telem_say("?", "");
}  // CW in either mode: app_rpt has no voice for it

// app_rpt's STATUS words for a link's mode
static const char *mode_voice(char m)
{
    switch (m) {
    case 'T':
        return "rpt/transceive";
    case 'R':
        return "rpt/monitor";
    case 'L':
        return "rpt/localmonitor";
    default:
        return "rpt/connecting";
    }
}

static const char *mode_word(char m)
{
    switch (m) {
    case 'T':
        return "TX";
    case 'R':
        return "MON";
    case 'L':
        return "LMON";
    default:
        return "WAIT";  // connecting
    }
}

// ilink,5 / ilink,15: this node's number, then each node and its mode, or
// RPT ONLY with no links. full adds the nodes behind each link (from their
// link lists), the way app_rpt's FULLSTATUS reads them.
static void say_status(bool full)
{
    EXT_RAM_BSS_ATTR static char list[600], text[700], say[1400];  // command task only; PSRAM
    links_lock();
    links_build_list(-1, full, list, sizeof(list));
    links_unlock();
    int n = snprintf(text, sizeof(text), "%s", g_cfg.node[0] ? g_cfg.node : "");
    int v = snprintf(say, sizeof(say), "N%s", g_cfg.node);
    int count = 0;
    if (g_portlink.up) {  // port 2, as a linked node
        char m = g_portlink.mode == LM_TRANSCEIVE ? 'T' : g_portlink.mode == LM_MONITOR ? 'R' : 'L';
        n += snprintf(text + n, sizeof(text) - n, " %s %s", g_cfg.p2_node, mode_word(m));
        v += snprintf(say + v, sizeof(say) - v, " N%s %s", g_cfg.p2_node, mode_voice(m));
        count++;
    }
    for (char *p = list; *p && n < (int)sizeof(text) - 24;) {
        char *e = strchr(p, ',');
        if (e)
            *e = 0;
        char m = (*p >= '0' && *p <= '9') ? 'T' : *p;
        const char *node = (*p >= '0' && *p <= '9') ? p : p + 1;
        if (strcmp(node, "000000") != 0) {  // app_rpt's "list was cut here" marker
            n += snprintf(text + n, sizeof(text) - n, " %s %s", node, mode_word(m));
            if (v < (int)sizeof(say) - 40)
                v += snprintf(say + v, sizeof(say) - v, " N%s %s", node, mode_voice(m));
            count++;
        }
        if (!e)
            break;
        p = e + 1;
    }
    if (!count) {
        snprintf(text + n, sizeof(text) - n, " RPT ONLY");
        snprintf(say + v, sizeof(say) - v, " rpt/repeat_only");
    }
    telem_say(text, say);
}

static void say_time(void)
{
    time_t now = time(NULL);
    struct tm tm;
    if (!localtime_r(&now, &tm) || tm.tm_year < 120) {
        nak();
        return;
    }  // no NTP yet
    char b[16], v[24];
    snprintf(b, sizeof(b), "%02d%02d", tm.tm_hour, tm.tm_min);
    snprintf(v, sizeof(v), "T%s", b);  // app_rpt STATS_TIME: "good evening, the time is ..."
    telem_say(b, v);
}

static void say_ip(void)
{
    char buf[48];
    snprintf(buf, sizeof(buf), "%s", g_state.ip[0] ? g_state.ip : "NO IP");
    telem_say(buf, NULL);
}

// a node action's digits: "0" means the last node a link command named
static bool node_arg(const char *arg, char *node, size_t cap)
{
    if (strcmp(arg, "0") == 0) {
        control_get_last_link(node, cap);
        return node[0] != 0;
    }
    strlcpy(node, arg, cap);
    return strlen(arg) < cap;
}

// radio control: R when the radio took it, ? when not
static void cat_reply(const char *err)
{
    if (err) {
        ESP_LOGW(TAG, "radio: %s", err);
        nak();
    } else
        ack();
}

static void cat_freq(const char *arg)
{
    uint32_t hz;
    int shift;
    if (!cat_parse_dtmf_freq(arg, &hz, &shift)) {
        nak();
        return;
    }
    cat_status_t st;
    cat_get(&st);
    // "simplex" on a radio with no repeater shift (an HF rig) is no error
    if (shift > 0 && !(st.caps & CATCAP_SHIFT)) {
        cat_reply("no repeater shift on this radio");
        return;
    }
    const char *e = cat_set(CATOP_FREQ, hz);
    if (!e && shift >= 0 && (st.caps & CATCAP_SHIFT))
        e = cat_set(CATOP_SHIFT, (uint32_t)shift);
    cat_reply(e);
}

static void cat_tone(const char *arg)
{
    uint32_t t;
    if (!cat_parse_dtmf_tone(arg, &t)) {
        nak();
        return;
    }
    cat_reply(cat_set(CATOP_TONE_HZ, t));
}

static void cat_say_status(void)
{
    char cw[40], say[64];
    if (cat_status_text(cw, sizeof(cw), say, sizeof(say)))
        telem_say(cw, say);
    else
        nak();
}

static void set_flag(volatile bool *f, bool v, const char *reply)
{
    *f = v;
    if (reply)
        telem_say(reply, NULL);  // app_rpt ARB_ALPHA: spelled out
}

#define MACRO_GAP_MS 300  // between the commands of one macro

static void execute(const char *c, cmd_src_t src, int depth);

// Like app_rpt, the macro text is run as if keyed in: each command in turn,
// with the caller's trust. The gap lets one reply finish before the next
// command starts.
static bool run_macro(const char *c, cmd_src_t src, int depth)
{
    for (int i = 0; i < CFG_MAX_MACROS && depth == 0; i++) {
        if (g_cfg.macros[i].code[0] && strcmp(g_cfg.macros[i].code, c) == 0) {
            char what[16];
            snprintf(what, sizeof(what), "macro %d", i + 1);
            log_what(true, what);
            s_log_on = false;  // the steps are not logged on their own
            char pieces[CFG_MACRO_CMDS][32];
            int n = cmd_split_macro(g_cfg.cmds, g_cfg.macros[i].cmd, pieces, CFG_MACRO_CMDS);
            for (int k = 0; k < n; k++) {
                if (k)
                    vTaskDelay(pdMS_TO_TICKS(MACRO_GAP_MS));
                execute(pieces[k], src, 1);
            }
            return true;
        }
    }
    return false;
}

// Commands marked "needs login" work for anyone once a DTMF login is active
// (app_rpt's authed command set is per node). The web page and the node's own
// timers are already trusted.
static bool command_allowed(const cfg_cmd_t *e, const char *c, cmd_src_t src)
{
    int kind = CMD_ACTIONS[e->action].kind;
    bool trusted = src == CMD_SRC_WEB || src == CMD_SRC_INTERNAL || src == CMD_SRC_SCHED;
    if (e->login && !trusted && dtmf_auth_enabled() && !dtmf_auth_active()) {
        ESP_LOGW(TAG, "%s needs a DTMF login", c);
        log_what(false, "needs login");
        nak();
        return false;
    }
    // app_rpt refuses linking while the transmitter or linking is disabled,
    // and user functions while those are disabled
    if (kind == CMDK_LINK && (g_ctl.tx_disabled || g_ctl.link_disabled)) {
        ESP_LOGW(TAG, "%s: linking is disabled", c);
        log_what(false, "linking is disabled");
        nak();
        return false;
    }
    if (kind == CMDK_USER && (g_ctl.tx_disabled || g_ctl.user_disabled)) {
        ESP_LOGW(TAG, "%s: user commands are disabled", c);
        log_what(false, "user commands disabled");
        nak();
        return false;
    }
    // Port 2's commands can be limited to linking and status (Settings > Port 2)
    if (src == CMD_SRC_RF2 && g_cfg.p2_dtmf == P2_DTMF_LINK && kind != CMDK_LINK && kind != CMDK_USER &&
        e->action != ACT_LOGIN && e->action != ACT_LOGOUT && e->action != ACT_LOGIN_STATUS) {
        ESP_LOGW(TAG, "%s: not allowed from port 2", c);
        log_what(false, "not allowed from port 2");
        nak();
        return false;
    }
    return true;
}

// Port 2's private node number links port 2, not a network node.
static bool portlink_action(int act, const char *node)
{
    if (!portlink_is_node(node))
        return false;
    switch (act) {
    case ACT_DISCONNECT:
    case ACT_DISCONNECT_PERM:
        portlink_disconnect(false);
        return true;
    case ACT_MONITOR:
    case ACT_MONITOR_PERM:
        portlink_connect(LM_MONITOR, false);
        return true;
    case ACT_CONNECT:
    case ACT_CONNECT_PERM:
        portlink_connect(LM_TRANSCEIVE, false);
        return true;
    case ACT_LOCAL_MONITOR:
    case ACT_LOCAL_MONITOR_PERM:
        portlink_connect(LM_LOCAL_MONITOR, false);
        return true;
    default:
        return false;
    }
}

// ---- linking (ilink)
static bool run_link_action(int act, const char *node)
{
    switch (act) {
    case ACT_DISCONNECT:
        linkmgr_disconnect_cmd(node, false);
        return true;
    case ACT_DISCONNECT_PERM:
        linkmgr_disconnect_cmd(node, true);
        return true;
    case ACT_MONITOR:
        linkmgr_connect(node, LM_MONITOR, false);
        return true;
    case ACT_CONNECT:
        linkmgr_connect(node, LM_TRANSCEIVE, false);
        return true;
    case ACT_LOCAL_MONITOR:
        linkmgr_connect(node, LM_LOCAL_MONITOR, false);
        return true;
    case ACT_MONITOR_PERM:
        linkmgr_connect(node, LM_MONITOR, true);
        return true;
    case ACT_CONNECT_PERM:
        linkmgr_connect(node, LM_TRANSCEIVE, true);
        return true;
    case ACT_LOCAL_MONITOR_PERM:
        linkmgr_connect(node, LM_LOCAL_MONITOR, true);
        return true;
    case ACT_DISCONNECT_ALL:
        portlink_save_and_drop();
        linkmgr_disconnect_all();
        ack();
        return true;
    case ACT_RECONNECT:
        portlink_restore();
        linkmgr_reconnect();
        return true;
    default:
        return false;
    }
}

// ---- status
static bool run_status_action(int act, char *node, size_t cap)
{
    switch (act) {
    case ACT_STATUS:
        say_status(false);
        return true;
    case ACT_FULL_STATUS:
        say_status(true);
        return true;
    case ACT_LAST_KEYED:
        control_get_last_keyed(node, cap);
        if (node[0]) {
            char v[16];
            snprintf(v, sizeof(v), "N%s", node);
            telem_say(node, v);
        }
        return true;
    case ACT_ID:
        repeater_force_id();
        return true;
    case ACT_TIME:
        say_time();
        return true;
    case ACT_VERSION: {  // "0.3.0", without a build suffix like "-5-gabc"
        char v[40];
        snprintf(v, sizeof(v), "V%s", esp_app_get_description()->version);
        char *dash = strchr(v, '-');
        if (dash)
            *dash = 0;
        // app_rpt STATS_VERSION: "version 0 point 3 ..."
        char say[64];
        int n = snprintf(say, sizeof(say), "rpt/version");
        for (char *p = v + 1; *p && n < (int)sizeof(say) - 12;) {
            n += snprintf(say + n, sizeof(say) - n, " #%d", atoi(p));
            p += strspn(p, "0123456789");
            if (*p == '.') {
                n += snprintf(say + n, sizeof(say) - n, " C.");
                p++;
            } else
                break;
        }
        telem_say(v, say);
        return true;
    }
    case ACT_LAST_USER:  // app_rpt LASTUSER: phonetic
        control_get_last_user(node, cap);
        if (node[0]) {
            char v[16];
            snprintf(v, sizeof(v), "P%s", node);
            telem_say(node, v);
        }
        return true;
    case ACT_SAY_IP:
        say_ip();
        return true;
    default:
        return false;
    }
}

// ---- this node's front panel
static bool run_panel_action(int act)
{
    switch (act) {
    case ACT_PANEL_OFF:
    case ACT_PANEL_ON:
        g_cfg.panel_spk = act == ACT_PANEL_ON;
        board_set_panel_spk(g_cfg.panel_spk);
        config_mark_changed();
        ack();
        return true;
    case ACT_MIC_OFF:
    case ACT_MIC_ON:
        g_cfg.kmic_enable = act == ACT_MIC_ON;
        config_mark_changed();
        ack();
        return true;
    default:
        return false;
    }
}

// ---- control operator (cop): until the node restarts, as in app_rpt
static bool run_control_action(int act)
{
    switch (act) {
    case ACT_SYS_ENABLE:
        set_flag(&g_ctl.tx_disabled, false, "RPTENA");
        return true;
    case ACT_SYS_DISABLE:
        set_flag(&g_ctl.tx_disabled, true, NULL);
        return true;  // app_rpt says nothing: the TX is off
    case ACT_TOT_ENABLE:
        set_flag(&g_ctl.tot_disabled, false, "TOTENA");
        return true;
    case ACT_TOT_DISABLE:
        set_flag(&g_ctl.tot_disabled, true, "TOTDIS");
        return true;
    case ACT_LINK_ENABLE:
        set_flag(&g_ctl.link_disabled, false, "LNKENA");
        return true;
    case ACT_LINK_DISABLE:
        set_flag(&g_ctl.link_disabled, true, "LNKDIS");
        return true;
    case ACT_USER_ENABLE:
        set_flag(&g_ctl.user_disabled, false, "UFENA");
        return true;
    case ACT_USER_DISABLE:
        set_flag(&g_ctl.user_disabled, true, "UFDIS");
        return true;
    case ACT_ALT_HANG_ON:
        set_flag(&g_ctl.alt_hang, true, "ATENA");
        return true;
    case ACT_ALT_HANG_OFF:
        set_flag(&g_ctl.alt_hang, false, "ATDIS");
        return true;
    case ACT_INCOMING_OFF:
        set_flag(&g_ctl.no_incoming, true, "NOICE");
        return true;
    case ACT_INCOMING_ON:
        set_flag(&g_ctl.no_incoming, false, "NOICD");
        return true;
    case ACT_LAT_ENABLE:
        if (!g_cfg.lnkact_macro[0]) {
            nak();
            return true;
        }
        g_ctl.lat_enabled = true;
        telem_say("LATENA", NULL);
        return true;
    case ACT_SCHED_ENABLE:
        set_flag(&g_ctl.sched_off, false, "SKENA");
        return true;
    case ACT_SCHED_DISABLE:
        set_flag(&g_ctl.sched_off, true, "SKDIS");
        return true;
    case ACT_LAT_DISABLE:
        set_flag(&g_ctl.lat_enabled, false, "LATDIS");
        return true;
    case ACT_TELEM_ON:
        g_ctl.telem = TELEM_ON;
        ack();
        return true;
    case ACT_TELEM_OFF:
        g_ctl.telem = TELEM_OFF;
        return true;  // nothing to hear it with
    case ACT_TELEM_TIMED:
        g_ctl.telem = TELEM_TIMED;
        telem_command_ran();
        ack();
        return true;
    default:
        return false;
    }
}

// ---- DTMF login (app_rpt auth)
static bool run_login_action(int act, const char *arg)
{
    switch (act) {
    case ACT_LOGIN: {
        int r = dtmf_auth_login(arg);
        if (r == AUTH_OK)
            ack();
        else
            nak();
        return true;
    }
    case ACT_LOGIN_STATUS:
        ack();
        return true;  // app_rpt: COMPLETE either way
    case ACT_LOGOUT:
        dtmf_auth_logout();
        ack();
        return true;
    default:
        return false;
    }
}

// ---- radio control through the CAT port (app_rpt remote base)
static bool run_cat_action(int act, const char *arg)
{
    switch (act) {
    case ACT_CAT_MEM:
        cat_reply(cat_set(CATOP_MEM, (uint32_t)atoi(arg)));
        return true;
    case ACT_CAT_FREQ:
        cat_freq(arg);
        return true;
    case ACT_CAT_TX_TONE:
    case ACT_CAT_RX_TONE:
        cat_tone(arg);
        return true;
    case ACT_CAT_STATUS:
        cat_say_status();
        return true;
    case ACT_CAT_MODE: {
        int m = cat_dtmf_mode(arg);
        if (m == CAT_MODE_NONE) {
            nak();
            return true;
        }
        cat_reply(cat_set(CATOP_MODE, (uint32_t)m));
        return true;
    }
    case ACT_CAT_RX_PL_OFF:
        cat_reply(cat_set_pl(true, false));
        return true;
    case ACT_CAT_RX_PL_ON:
        cat_reply(cat_set_pl(true, true));
        return true;
    case ACT_CAT_TX_PL_OFF:
        cat_reply(cat_set_pl(false, false));
        return true;
    case ACT_CAT_TX_PL_ON:
        cat_reply(cat_set_pl(false, true));
        return true;
    case ACT_CAT_PWR_LOW:
        cat_reply(cat_set(CATOP_POWER, CAT_PWR_LOW));
        return true;
    case ACT_CAT_PWR_MED:
        cat_reply(cat_set(CATOP_POWER, CAT_PWR_MED));
        return true;
    case ACT_CAT_PWR_HIGH:
        cat_reply(cat_set(CATOP_POWER, CAT_PWR_HIGH));
        return true;
    default:
        return false;
    }
}

static void execute(const char *c, cmd_src_t src, int depth)
{
    if (setup_mode_active())
        return;  // queued just before setup mode started
    g_state.cmds++;
    // timed telemetry: the reply to a command is heard, and what follows it
    // for 2 minutes (app_rpt rpt_telem_select)
    telem_command_ran();
    if (run_macro(c, src, depth))
        return;

    const char *arg = "";
    int idx = cmd_find(g_cfg.cmds, c, &arg);
    if (idx < 0) {
        ESP_LOGW(TAG, "unknown command %s", c);
        log_what(false, "unknown command");
        nak();
        return;
    }
    const cfg_cmd_t *e = &g_cfg.cmds[idx];
    int act = e->action;
    if (act == ACT_LOGIN && s_log_on)
        dash_dtmf_mask(strlen(e->code));  // the code stays; the secret digits do not
    if (act == ACT_LOGIN)
        ESP_LOGI(TAG, "command %s (login)", e->code);  // keep the code out of the log
    else
        ESP_LOGI(TAG, "command %s", c);
    if (!command_allowed(e, c, src))
        return;

    // from here the command runs: log its action (and the digits it was given, except a login's)
    if (s_log_on) {
        char what[32];
        if (act != ACT_LOGIN && arg[0])
            snprintf(what, sizeof(what), "%.20s %.10s", CMD_ACTIONS[act].name, arg);
        else
            snprintf(what, sizeof(what), "%.31s", CMD_ACTIONS[act].name);
        log_what(true, what);
    }

    char node[12] = "";
    if (strcmp(cmd_action_arg(act), "<node>") == 0) {
        if (!node_arg(arg, node, sizeof(node))) {
            log_what(false, "bad node number");
            nak();
            return;
        }
        control_set_last_link(node);
        if (portlink_action(act, node))
            return;
    }

    if (run_link_action(act, node) || run_status_action(act, node, sizeof(node)) || run_panel_action(act) ||
        run_control_action(act) || run_login_action(act, arg) || run_cat_action(act, arg))
        return;
    nak();
}

static void cmd_task(void *arg)
{
    cmdmsg_t m;
    for (;;) {
        if (xQueueReceive(s_q, &m, portMAX_DELAY) == pdTRUE) {
            dash_dtmf_begin(m.src, m.cmd);
            s_log_on = true;
            s_log_ok = true;
            s_log_what[0] = 0;
            execute(m.cmd, m.src, 0);
            s_log_on = false;
            dash_dtmf_result(s_log_ok, s_log_what);
            dtmf_auth_touch();
        }
    }
}

static bool star_hook(const char *partial)
{
    return cmd_star_continues(g_cfg.cmds, partial);
}

void commands_start(void)
{
    dtmf_cmd_set_star_hook(star_hook);
    s_q = xQueueCreate(8, sizeof(cmdmsg_t));
    xTaskCreatePinnedToCore(cmd_task, "repeater_ctl", 4096, NULL, 12, NULL, 1);
}
