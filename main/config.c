// SPDX-License-Identifier: GPL-3.0-or-later
#include "config.h"
#include "node_state.h"
#include "radio_profiles.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "config";
#define CFG_VERSION 2

static node_config_t s_cfg_buf[2];
node_config_t *volatile g_cfg_p = &s_cfg_buf[0];
static uint32_t s_swap_ms;
static uint32_t s_gen;
static SemaphoreHandle_t s_lock;

uint32_t config_generation(void)
{
    return s_gen;
}
void config_mark_changed(void)
{
    s_gen++;
}

static const cfg_ct_seg_t CT_LOCAL_DEFAULT[CFG_CT_SEGS] = { { 880, 0, 60 }, { 0, 0, 30 }, { 660, 0, 60 } };
static const cfg_ct_seg_t CT_LINK_DEFAULT[CFG_CT_SEGS] = { { 660, 880, 120 } };
static const cfg_ct_seg_t CT_PORT_DEFAULT[CFG_CT_SEGS] = { { 1200, 0, 80 } };

void config_defaults(node_config_t *c)
{
    memset(c, 0, sizeof(*c));
#define D_S(m, d)                        strncpy(c->m, (const char *)(d), sizeof(c->m) - 1);
#define D_L                              D_S
#define D_B(m, d)                        c->m = (d);
#define D_I(m, d)                        c->m = (d);
#define D_F(m, d)                        c->m = (d);
#define D_E(m, d)                        c->m = (d);
#define X(key, t, m, d, mn, mx, g, l, o) D_##t(m, d)
    CONFIG_FIELDS(X)
#undef X
    memcpy(c->ct_local, CT_LOCAL_DEFAULT, sizeof(c->ct_local));
    memcpy(c->ct_link, CT_LINK_DEFAULT, sizeof(c->ct_link));
    memcpy(c->ct_port, CT_PORT_DEFAULT, sizeof(c->ct_port));
    cmd_table_defaults(c->cmds);
    // a few ASL-style macros as examples
    strcpy(c->macros[0].code, "*51");
    strcpy(c->macros[0].cmd, "*355553");  // parrot test
    // dashboard Quick commands buttons
    strcpy(c->quick[0].label, "Parrot test");
    strcpy(c->quick[0].cmd, "*355553");
    strcpy(c->quick[1].label, "Status");
    strcpy(c->quick[1].cmd, "*70");
    strcpy(c->quick[2].label, "Disconnect all");
    strcpy(c->quick[2].cmd, "*806");
}

static cJSON *segs_json(const cfg_ct_seg_t *s)
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < CFG_CT_SEGS; i++) {
        if (!s[i].ms)
            break;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "f1", s[i].f1);
        cJSON_AddNumberToObject(o, "f2", s[i].f2);
        cJSON_AddNumberToObject(o, "ms", s[i].ms);
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

cJSON *config_to_json(const node_config_t *c)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "version", CFG_VERSION);
#define J_S(k, m)                        cJSON_AddStringToObject(j, #k, c->m);
#define J_L                              J_S
#define J_B(k, m)                        cJSON_AddBoolToObject(j, #k, c->m);
#define J_I(k, m)                        cJSON_AddNumberToObject(j, #k, c->m);
#define J_F(k, m)                        cJSON_AddNumberToObject(j, #k, c->m);
#define J_E(k, m)                        cJSON_AddNumberToObject(j, #k, c->m);
#define X(key, t, m, d, mn, mx, g, l, o) J_##t(key, m)
    CONFIG_FIELDS(X)
#undef X
    cJSON *a = cJSON_AddArrayToObject(j, "peers");
    for (int i = 0; i < CFG_MAX_PEERS; i++) {
        if (!c->peers[i].node[0])
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "node", c->peers[i].node);
        if (c->peers[i].name[0])
            cJSON_AddStringToObject(o, "name", c->peers[i].name);
        cJSON_AddStringToObject(o, "host", c->peers[i].host);
        cJSON_AddNumberToObject(o, "port", c->peers[i].port);
        cJSON_AddItemToArray(a, o);
    }
    a = cJSON_AddArrayToObject(j, "phones");
    for (int i = 0; i < CFG_MAX_PHONES; i++) {
        if (!c->phones[i].user[0])
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "user", c->phones[i].user);
        cJSON_AddStringToObject(o, "callsign", c->phones[i].callsign);
        cJSON_AddBoolToObject(o, "enabled", c->phones[i].enabled);
        cJSON_AddItemToArray(a, o);
    }
    a = cJSON_AddArrayToObject(j, "macros");
    for (int i = 0; i < CFG_MAX_MACROS; i++) {
        if (!c->macros[i].code[0])
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "code", c->macros[i].code);
        cJSON_AddStringToObject(o, "cmd", c->macros[i].cmd);
        cJSON_AddItemToArray(a, o);
    }
    a = cJSON_AddArrayToObject(j, "quick");
    for (int i = 0; i < CFG_MAX_QUICK; i++) {
        if (!c->quick[i].cmd[0])
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "label", c->quick[i].label);
        cJSON_AddStringToObject(o, "cmd", c->quick[i].cmd);
        cJSON_AddItemToArray(a, o);
    }
    a = cJSON_AddArrayToObject(j, "commands");
    for (int i = 0; i < CFG_MAX_CMDS; i++) {
        if (!c->cmds[i].code[0])
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "code", c->cmds[i].code);
        cJSON_AddStringToObject(o, "action", CMD_ACTIONS[c->cmds[i].action].name);
        if (c->cmds[i].login)
            cJSON_AddBoolToObject(o, "login", true);
        cJSON_AddItemToArray(a, o);
    }
    a = cJSON_AddArrayToObject(j, "dtmf_users");
    for (int i = 0; i < CFG_MAX_DTMF_USERS; i++) {
        if (!c->dtmf_users[i].id[0])
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", c->dtmf_users[i].id);
        cJSON_AddStringToObject(o, "name", c->dtmf_users[i].name);
        cJSON_AddItemToArray(a, o);
    }
    cJSON_AddItemToObject(j, "ct_local", segs_json(c->ct_local));
    cJSON_AddItemToObject(j, "ct_link", segs_json(c->ct_link));
    cJSON_AddItemToObject(j, "ct_port", segs_json(c->ct_port));
    return j;
}

static bool str_field(const cJSON *v, char *dst, size_t cap, const char *key, char *err, int el)
{
    if (!cJSON_IsString(v)) {
        snprintf(err, el, "%s must be a string", key);
        return false;
    }
    if (strlen(v->valuestring) >= cap) {
        snprintf(err, el, "%s is too long", key);
        return false;
    }
    strcpy(dst, v->valuestring);
    return true;
}

static bool num_field(const cJSON *v, double mn, double mx, double *out, const char *key, char *err, int el)
{
    if (cJSON_IsBool(v)) {
        *out = cJSON_IsTrue(v);
        return true;
    }
    if (!cJSON_IsNumber(v)) {
        snprintf(err, el, "%s must be a number", key);
        return false;
    }
    if (v->valuedouble < mn || v->valuedouble > mx) {
        snprintf(err, el, "%s must be between %g and %g", key, mn, mx);
        return false;
    }
    *out = v->valuedouble;
    return true;
}

static bool segs_from(const cJSON *a, cfg_ct_seg_t *s, char *err, int el)
{
    if (!cJSON_IsArray(a)) {
        snprintf(err, el, "courtesy tone must be a list");
        return false;
    }
    cfg_ct_seg_t tmp[CFG_CT_SEGS] = { 0 };
    int i = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, a)
    {
        if (i >= CFG_CT_SEGS)
            break;
        int f1 = cJSON_GetNumberValue(cJSON_GetObjectItem(o, "f1"));
        int f2 = cJSON_GetNumberValue(cJSON_GetObjectItem(o, "f2"));
        int ms = cJSON_GetNumberValue(cJSON_GetObjectItem(o, "ms"));
        if (f1 < 0 || f1 > 3500 || f2 < 0 || f2 > 3500 || ms < 1 || ms > 2000) {
            snprintf(err, el, "courtesy tone segment %d out of range", i + 1);
            return false;
        }
        tmp[i++] = (cfg_ct_seg_t){ f1, f2, ms };
    }
    memcpy(s, tmp, sizeof(tmp));
    return true;
}

static bool digits_only(const char *s)
{
    for (; *s; s++)
        if (*s < '0' || *s > '9')
            return false;
    return true;
}

// Version 1 (one radio port, DB9 + mini-DIN) to 2 (two mini-DIN ports):
// the carrier-detect choices changed. Returns a migrated copy, or NULL when
// j needs no change.
static cJSON *migrate(const cJSON *j)
{
    const cJSON *ver = cJSON_GetObjectItem(j, "version");
    const cJSON *cos = cJSON_GetObjectItem(j, "cos_src");
    if (!ver || !cJSON_IsNumber(ver) || ver->valuedouble >= 2 || !cJSON_IsNumber(cos))
        return NULL;
    // old: None, COS on DB9, COS on mini-DIN, VOX, CTCSS detect pin, CTCSS firmware
    static const int MAP[6] = { COS_NONE, COS_PIN, COS_PIN, COS_VOX, COS_CTCSS, COS_CTCSS };
    int o = (int)cos->valuedouble;
    cJSON *c = cJSON_Duplicate(j, true);
    if (c)
        cJSON_ReplaceItemInObject(c, "cos_src", cJSON_CreateNumber(o >= 0 && o < 6 ? MAP[o] : COS_PIN));
    return c;
}

static bool parse_peers(const cJSON *v, node_config_t *c, char *err, int el)
{
    memset(c->peers, 0, sizeof(c->peers));
    int i = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, v)
    {
        if (i >= CFG_MAX_PEERS)
            break;
        const char *n = cJSON_GetStringValue(cJSON_GetObjectItem(o, "node"));
        const char *h = cJSON_GetStringValue(cJSON_GetObjectItem(o, "host"));
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItem(o, "name"));
        int p = cJSON_GetNumberValue(cJSON_GetObjectItem(o, "port"));
        if (!n || !h || !digits_only(n) || strlen(n) >= 12 || strlen(h) >= 64) {
            snprintf(err, el, "peer %d is invalid", i + 1);
            return false;
        }
        if (nm && strlen(nm) >= sizeof(c->peers[i].name)) {
            snprintf(err, el, "peer %d: name is longer than %d characters", i + 1, (int)sizeof(c->peers[i].name) - 1);
            return false;
        }
        strcpy(c->peers[i].node, n);
        strcpy(c->peers[i].host, h);
        if (nm)
            strcpy(c->peers[i].name, nm);
        c->peers[i].port = (p > 0 && p < 65536) ? p : 4569;
        i++;
    }
    return true;
}

static bool parse_phones(const cJSON *v, node_config_t *c, char *err, int el)
{
    memset(c->phones, 0, sizeof(c->phones));
    int i = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, v)
    {
        if (i >= CFG_MAX_PHONES)
            break;
        const char *u = cJSON_GetStringValue(cJSON_GetObjectItem(o, "user"));
        const char *cs = cJSON_GetStringValue(cJSON_GetObjectItem(o, "callsign"));
        if (!u || !u[0] || strlen(u) >= 24 || (cs && strlen(cs) >= 16)) {
            snprintf(err, el, "phone user %d is invalid", i + 1);
            return false;
        }
        strcpy(c->phones[i].user, u);
        strcpy(c->phones[i].callsign, cs ? cs : "");
        const cJSON *en = cJSON_GetObjectItem(o, "enabled");
        c->phones[i].enabled = en ? cJSON_IsTrue(en) : true;
        i++;
    }
    return true;
}

static bool parse_macros(const cJSON *v, node_config_t *c, char *err, int el)
{
    memset(c->macros, 0, sizeof(c->macros));
    int i = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, v)
    {
        if (i >= CFG_MAX_MACROS)
            break;
        const char *k = cJSON_GetStringValue(cJSON_GetObjectItem(o, "code"));
        const char *m = cJSON_GetStringValue(cJSON_GetObjectItem(o, "cmd"));
        if (!k || !m || k[0] != '*' || strlen(k) >= 8 || strlen(m) >= sizeof(c->macros[i].cmd)) {
            snprintf(err, el, "macro %d is invalid (code must start with *)", i + 1);
            return false;
        }
        strcpy(c->macros[i].code, k);
        strcpy(c->macros[i].cmd, m);
        // At most CFG_MACRO_CMDS commands. A piece the command table does not
        // know is not refused here: this also runs on the stored settings at
        // boot, where one stale macro must not throw every setting away. It is
        // refused (NAK) when the macro runs, as before.
        char pieces[CFG_MACRO_CMDS][32];
        if (cmd_split_macro(c->cmds, m, pieces, CFG_MACRO_CMDS) < 0) {
            snprintf(err, el, "macro %s: at most %d commands", k, CFG_MACRO_CMDS);
            return false;
        }
        i++;
    }
    return true;
}

static bool parse_quick(const cJSON *v, node_config_t *c, char *err, int el)
{
    memset(c->quick, 0, sizeof(c->quick));
    int i = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, v)
    {
        if (i >= CFG_MAX_QUICK) {
            snprintf(err, el, "at most %d dashboard buttons", CFG_MAX_QUICK);
            return false;
        }
        const char *lb = cJSON_GetStringValue(cJSON_GetObjectItem(o, "label"));
        const char *m = cJSON_GetStringValue(cJSON_GetObjectItem(o, "cmd"));
        if (!lb || !m || !lb[0] || !m[0] || strlen(lb) >= 16 || strlen(m) >= sizeof(c->quick[i].cmd)) {
            snprintf(err, el, "dashboard button %d is invalid (name up to 15 characters, command up to 31)", i + 1);
            return false;
        }
        strcpy(c->quick[i].label, lb);
        strcpy(c->quick[i].cmd, m);
        i++;
    }
    return true;
}

static bool parse_commands(const cJSON *v, node_config_t *c, char *err, int el)
{
    memset(c->cmds, 0, sizeof(c->cmds));
    int i = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, v)
    {
        if (i >= CFG_MAX_CMDS) {
            snprintf(err, el, "at most %d commands", CFG_MAX_CMDS);
            return false;
        }
        const char *k = cJSON_GetStringValue(cJSON_GetObjectItem(o, "code"));
        const char *a = cJSON_GetStringValue(cJSON_GetObjectItem(o, "action"));
        int act = a ? cmd_action_by_name(a) : ACT_NONE;
        if (!k || strlen(k) >= sizeof(c->cmds[i].code) || act == ACT_NONE) {
            snprintf(err, el, "command %d is invalid", i + 1);
            return false;
        }
        strcpy(c->cmds[i].code, k);
        c->cmds[i].action = act;
        c->cmds[i].login = cJSON_IsTrue(cJSON_GetObjectItem(o, "login"));
        i++;
    }
    if (!cmd_table_valid(c->cmds, err, el))
        return false;
    // a table nobody edited moves to the ASL layout with the firmware
    if (cmd_table_is_old_default(c->cmds))
        cmd_table_defaults(c->cmds);
    return true;
}

static bool parse_dtmf_users(const cJSON *v, node_config_t *c, char *err, int el)
{
    memset(c->dtmf_users, 0, sizeof(c->dtmf_users));
    int i = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, v)
    {
        if (i >= CFG_MAX_DTMF_USERS) {
            snprintf(err, el, "at most %d DTMF logins", CFG_MAX_DTMF_USERS);
            return false;
        }
        const char *id = cJSON_GetStringValue(cJSON_GetObjectItem(o, "id"));
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItem(o, "name"));
        if (!id || strlen(id) != 4 || !digits_only(id)) {
            snprintf(err, el, "DTMF login %d: the ID must be 4 digits", i + 1);
            return false;
        }
        if (nm && strlen(nm) >= sizeof(c->dtmf_users[i].name)) {
            snprintf(err, el, "DTMF login %s: the name is too long", id);
            return false;
        }
        for (int k = 0; k < i; k++)
            if (strcmp(c->dtmf_users[k].id, id) == 0) {
                snprintf(err, el, "DTMF login %s is listed twice", id);
                return false;
            }
        strcpy(c->dtmf_users[i].id, id);
        strcpy(c->dtmf_users[i].name, nm ? nm : "");
        i++;
    }
    return true;
}

bool config_from_json(node_config_t *dst, const cJSON *j, char *err, int el)
{
    cJSON *mig = migrate(j);
    if (mig)
        j = mig;
    node_config_t *c = malloc(sizeof(*c));
    if (!c) {
        snprintf(err, el, "out of memory");
        cJSON_Delete(mig);
        return false;
    }
    memcpy(c, dst, sizeof(*c));
    const cJSON *v;
    double d;
    bool ok = true;
#define P_S(k, m, mn, mx)                                                                                              \
    if ((v = cJSON_GetObjectItem(j, #k)))                                                                              \
        ok = ok && str_field(v, c->m, sizeof(c->m), #k, err, el);
#define P_B(k, m, mn, mx)                                                                                              \
    if ((v = cJSON_GetObjectItem(j, #k))) {                                                                            \
        if (ok && num_field(v, 0, 1, &d, #k, err, el))                                                                 \
            c->m = d != 0;                                                                                             \
        else                                                                                                           \
            ok = false;                                                                                                \
    }
#define P_I(k, m, mn, mx)                                                                                              \
    if ((v = cJSON_GetObjectItem(j, #k))) {                                                                            \
        if (ok && num_field(v, mn, mx, &d, #k, err, el))                                                               \
            c->m = (int)d;                                                                                             \
        else                                                                                                           \
            ok = false;                                                                                                \
    }
#define P_F(k, m, mn, mx)                                                                                              \
    if ((v = cJSON_GetObjectItem(j, #k))) {                                                                            \
        if (ok && num_field(v, mn, mx, &d, #k, err, el))                                                               \
            c->m = (float)d;                                                                                           \
        else                                                                                                           \
            ok = false;                                                                                                \
    }
#define P_E(k, m, mn, mx)                   P_I(k, m, mn, mx)
#define P_L(k, m, mn, mx)                   P_S(k, m, mn, mx)
#define X(key, t, m, dflt, mn, mx, g, l, o) P_##t(key, m, mn, mx)
    CONFIG_FIELDS(X)
#undef X
    if (ok && c->node[0] && !digits_only(c->node)) {
        snprintf(err, el, "node must be digits");
        ok = false;
    }
    if (ok && c->autoconnect[0] && !digits_only(c->autoconnect)) {
        snprintf(err, el, "auto-connect node must be digits");
        ok = false;
    }
    if (ok && strlen(c->lnkact_macro) > 31) {
        snprintf(err, el, "link activity command is too long");
        ok = false;
    }
    if (ok && c->lnkact_macro[0] && c->lnkact_macro[0] != '*') {
        snprintf(err, el, "link activity command must start with *");
        ok = false;
    }
    if (ok && strlen(c->cat_profile) > CFG_CAT_PROFILE_MAX) {
        snprintf(err, el, "cat_profile is longer than %d characters", CFG_CAT_PROFILE_MAX);
        ok = false;
    }

    if (ok && (v = cJSON_GetObjectItem(j, "peers")))
        ok = parse_peers(v, c, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "phones")))
        ok = parse_phones(v, c, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "macros")))
        ok = parse_macros(v, c, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "quick")))
        ok = parse_quick(v, c, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "commands")))
        ok = parse_commands(v, c, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "dtmf_users")))
        ok = parse_dtmf_users(v, c, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "ct_local")))
        ok = segs_from(v, c->ct_local, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "ct_link")))
        ok = segs_from(v, c->ct_link, err, el);
    if (ok && (v = cJSON_GetObjectItem(j, "ct_port")))
        ok = segs_from(v, c->ct_port, err, el);
    if (ok && c->p2_node[0] && (!digits_only(c->p2_node) || strlen(c->p2_node) > 6)) {
        snprintf(err, el, "port 2 node must be up to 6 digits");
        ok = false;
    }

    if (ok)
        memcpy(dst, c, sizeof(*c));
    free(c);
    cJSON_Delete(mig);
    return ok;
}

void port_cfg_get(int port, port_cfg_t *pc)
{
    const node_config_t *c = &g_cfg;
    if (port == 0) {
        *pc = (port_cfg_t){
            .on = c->p1_role != 0,
            .cos_src = c->cos_src,
            .cos_active_high = c->cos_active_high,
            .ctcss_and_cos = c->ctcss_and_cos,
            .rx_deemph = c->rx_deemph,
            .tx_preemph = c->tx_preemph,
            .ctcss_rx_hz = c->ctcss_rx_hz,
            .ctcss_tx_hz = c->ctcss_tx_hz,
            .ctcss_tx_db = c->ctcss_tx_db,
            .vox_db = c->vox_db,
            .rx_gain_db = c->rx_gain_db,
            .tx_gain_db = c->tx_gain_db,
            .vox_hang_ms = c->vox_hang_ms,
            .duplex = c->duplex,
            .hang_ms = c->hang_ms,
            .alt_hang_ms = c->alt_hang_ms,
            .tot_s = c->tot_s,
            .tx_max_s = c->tx_max_s,
            .id_mode = c->id_mode,
            .stuck_cos_min = c->stuck_cos_min,
            .clear_wait_s = 0,
        };
    } else {
        *pc = (port_cfg_t){
            .on = c->p2_role != P2_OFF,
            .cos_src = c->p2_cos_src,
            .cos_active_high = c->p2_cos_active_high,
            .ctcss_and_cos = c->p2_ctcss_and_cos,
            .rx_deemph = c->p2_rx_deemph,
            .tx_preemph = c->p2_tx_preemph,
            .ctcss_rx_hz = c->p2_ctcss_rx_hz,
            .ctcss_tx_hz = c->p2_ctcss_tx_hz,
            .ctcss_tx_db = c->p2_ctcss_tx_db,
            .vox_db = c->p2_vox_db,
            .rx_gain_db = c->p2_rx_gain_db,
            .tx_gain_db = c->p2_tx_gain_db,
            .vox_hang_ms = c->p2_vox_hang_ms,
            .duplex = c->p2_duplex,
            .hang_ms = c->p2_hang_ms,
            .alt_hang_ms = c->p2_hang_ms,
            .tot_s = c->p2_tot_s,
            .tx_max_s = c->p2_tx_max_s,
            .id_mode = c->p2_id_mode,
            .stuck_cos_min = c->p2_stuck_cos_min,
            .clear_wait_s = c->p2_role == P2_LINK ? c->p2_clear_wait_s : 0,
        };
    }
}

bool config_apply_json(const cJSON *j, char *err, int el)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    // A reader may still hold a pointer into the copy we are about to
    // reuse; reads take microseconds, so 50 ms since the last swap is ample.
    int32_t since = (int32_t)(now_ms() - s_swap_ms);
    if (since >= 0 && since < 50)
        vTaskDelay(pdMS_TO_TICKS(50 - since));
    node_config_t *cur = g_cfg_p, *spare = cur == &s_cfg_buf[0] ? &s_cfg_buf[1] : &s_cfg_buf[0];
    memcpy(spare, cur, sizeof(*spare));
    bool ok = config_from_json(spare, j, err, el);
    if (ok) {
        g_cfg_p = spare;
        s_swap_ms = now_ms();
        config_mark_changed();
    }
    xSemaphoreGive(s_lock);
    return ok;
}

// Rejects keys that are not settings, so a typo in an edit or a hand-edited
// backup is reported instead of silently ignored. Only for edits through the
// API: the stored config is loaded leniently, so a setting renamed in newer
// firmware does not throw the whole stored config away.
bool config_check_keys(const cJSON *j, char *err, int el)
{
    static const char *const extra[] = { "version",
                                         "peers",
                                         "phones",
                                         "macros",
                                         "commands",
                                         "dtmf_users",
                                         "quick",
                                         "ct_local",
                                         "ct_link",
                                         "ct_port",
                                         "sched",
                                         // read-only extras of GET /api/config: ignored in old backups
                                         "commands_default",
                                         "secrets_set" };
    if (!cJSON_IsObject(j)) {
        snprintf(err, el, "expected a JSON object");
        return false;
    }
    const cJSON *it;
    cJSON_ArrayForEach(it, j)
    {
        const char *k = it->string;
        bool known = false;
#define X(key, t, m, d, mn, mx, g, l, o) known = known || strcmp(k, #key) == 0;
        CONFIG_FIELDS(X)
#undef X
        for (size_t i = 0; !known && i < sizeof(extra) / sizeof(extra[0]); i++)
            known = strcmp(k, extra[i]) == 0;
        if (!known) {
            snprintf(err, el, "unknown setting \"%.40s\"", k);
            return false;
        }
    }
    return true;
}

bool config_ct_from_json(const cJSON *a, cfg_ct_seg_t *segs, char *err, int el)
{
    return segs_from(a, segs, err, el);
}

cJSON *config_schema_json(void)
{
    cJSON *a = cJSON_CreateArray();
#define TYPESTR_S "string"
#define TYPESTR_L "string"
#define TYPESTR_B "bool"
#define TYPESTR_I "int"
#define TYPESTR_F "float"
#define TYPESTR_E "enum"
#define X(key, t, m, d, mn, mx, g, l, o)                                                                               \
    {                                                                                                                  \
        cJSON *f = cJSON_CreateObject();                                                                               \
        cJSON_AddStringToObject(f, "key", #key);                                                                       \
        cJSON_AddStringToObject(f, "type", TYPESTR_##t);                                                               \
        cJSON_AddStringToObject(f, "group", g);                                                                        \
        cJSON_AddStringToObject(f, "label", l);                                                                        \
        cJSON_AddNumberToObject(f, "min", mn);                                                                         \
        cJSON_AddNumberToObject(f, "max", mx);                                                                         \
        if ((o)[0])                                                                                                    \
            cJSON_AddStringToObject(f, "options", o);                                                                  \
        cJSON_AddItemToArray(a, f);                                                                                    \
    }
    CONFIG_FIELDS(X)
#undef X
    return a;
}

cJSON *config_actions_json(void)
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 1; i < ACT_COUNT; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "name", CMD_ACTIONS[i].name);
        cJSON_AddStringToObject(o, "label", CMD_ACTIONS[i].label);
        cJSON_AddBoolToObject(o, "node", CMD_ACTIONS[i].takes_node);
        cJSON_AddStringToObject(o, "arg", cmd_action_arg(i));
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

// Writing NVS can erase a flash sector, which stalls both cores (including
// the audio task that drives the PTT heartbeat) for up to a few hundred ms.
// So while the radio is transmitting the write waits: the new settings are
// already live in RAM, and config_tick() stores them once PTT is down.
static volatile bool s_save_pending;
// A save asked for "soon" (the volume slider) waits until the setting has
// been still for a moment, so dragging the slider writes flash once, not on
// every step: a flash write stalls the audio for a moment.
static volatile bool s_save_soon;
static volatile uint32_t s_save_due_ms;

bool config_save(void)
{
    s_save_soon = false;
    if (g_state.ptt_out) {
        s_save_pending = true;
        config_mark_changed();
        ESP_LOGI(TAG, "transmitting: settings applied, saving after unkey");
        return true;
    }
    s_save_pending = false;
    cJSON *j = config_to_json(&g_cfg);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!s)
        return false;
    nvs_handle_t h;
    bool ok = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (nvs_open("config", NVS_READWRITE, &h) == ESP_OK) {
        // a blob: NVS strings stop at 4000 bytes and the config is now bigger, so every save failed
        ok = nvs_set_blob(h, "json2", s, strlen(s) + 1) == ESP_OK;
        if (ok)
            nvs_erase_key(h, "json");  // the old string copy is stale from here on
        ok = ok && nvs_commit(h) == ESP_OK;
        nvs_close(h);
    }
    xSemaphoreGive(s_lock);
    free(s);
    config_mark_changed();
    ESP_LOGI(TAG, "saved (%s)", ok ? "ok" : "FAILED");
    return ok;
}

void config_save_soon(void)
{
    s_save_due_ms = now_ms() + 2000;
    s_save_soon = true;
}

void config_tick(void)
{
    if (s_save_soon && (int32_t)(now_ms() - s_save_due_ms) >= 0)
        config_save();
    if (s_save_pending && !g_state.ptt_out)
        config_save();
}

void config_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    config_defaults(&g_cfg);
    nvs_handle_t h;
    if (nvs_open("config", NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGW(TAG, "no config, using defaults");
        return;
    }
    size_t len = 0;
    bool blob = nvs_get_blob(h, "json2", NULL, &len) == ESP_OK && len > 0;
    if (blob || (nvs_get_str(h, "json", NULL, &len) == ESP_OK && len > 0)) {  // "json" = pre-blob string
        char *s = malloc(len);
        if (s && (blob ? nvs_get_blob(h, "json2", s, &len) : nvs_get_str(h, "json", s, &len)) == ESP_OK) {
            cJSON *j = cJSON_Parse(s);
            char err[96];
            if (!j || !config_from_json(&g_cfg, j, err, sizeof(err)))
                ESP_LOGE(TAG, "stored config rejected (%s), using defaults", j ? err : "parse error");
            cJSON_Delete(j);
        }
        free(s);
    }
    nvs_close(h);
    ESP_LOGI(TAG, "loaded: node %s, callsign %s", g_cfg.node, g_cfg.callsign);
}

bool secret_get(const char *key, char *out, size_t cap)
{
    nvs_handle_t h;
    out[0] = 0;
    if (nvs_open("secrets", NVS_READONLY, &h) != ESP_OK)
        return false;
    size_t len = cap;
    bool ok = nvs_get_str(h, key, out, &len) == ESP_OK;
    nvs_close(h);
    if (!ok)
        out[0] = 0;
    return ok;
}

bool secret_set(const char *key, const char *val)
{
    nvs_handle_t h;
    if (nvs_open("secrets", NVS_READWRITE, &h) != ESP_OK)
        return false;
    bool ok = nvs_set_str(h, key, val) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

void phone_secret_key(const char *user, char key[PHONE_KEY_MAX])
{
    if (strlen(user) <= PHONE_KEY_MAX - 4) {
        snprintf(key, PHONE_KEY_MAX, "ph_%s", user);
        return;
    }
    uint32_t h = 2166136261u;  // FNV-1a
    for (const char *p = user; *p; p++)
        h = (h ^ (uint8_t)*p) * 16777619u;
    snprintf(key, PHONE_KEY_MAX, "pk%08x", (unsigned)h);
}

bool secret_erase(const char *key)
{
    nvs_handle_t h;
    if (nvs_open("secrets", NVS_READWRITE, &h) != ESP_OK)
        return false;
    nvs_erase_key(h, key);
    bool ok = nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

void config_factory_reset(void)
{
    nvs_handle_t h;
    if (nvs_open("config", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    if (nvs_open("secrets", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    if (!radio_profiles_factory_reset())
        ESP_LOGW(TAG, "radio profile override file was not deleted");
    ESP_LOGW(TAG, "factory reset done");
}
