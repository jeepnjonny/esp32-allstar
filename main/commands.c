// SPDX-License-Identifier: GPL-3.0-or-later
#include "commands.h"
#include "config.h"
#include "node_state.h"
#include "links.h"
#include "repeater.h"
#include "board.h"
#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "cmd";
static QueueHandle_t s_q;
typedef struct { char cmd[32]; cmd_src_t src; } cmdmsg_t;

const char *commands_help(void)
{
    // built from the live command table
    static char buf[1024];
    size_t n = 0;
    buf[0] = 0;
    for (int i = 0; i < CFG_MAX_CMDS && n < sizeof(buf) - 80; i++) {
        const cfg_cmd_t *c = &g_cfg.cmds[i];
        if (!c->code[0]) continue;
        n += snprintf(buf + n, sizeof(buf) - n, "%s%s  %s\n", c->code,
                      CMD_ACTIONS[c->action].takes_node ? "<node>" : "", CMD_ACTIONS[c->action].label);
    }
    for (int i = 0; i < CFG_MAX_MACROS && n < sizeof(buf) - 60; i++) {
        const cfg_macro_t *m = &g_cfg.macros[i];
        if (m->code[0]) n += snprintf(buf + n, sizeof(buf) - n, "%s  macro: runs %s\n", m->code, m->cmd);
    }
    return buf;
}

void commands_submit(const char *cmd, cmd_src_t src)
{
    cmdmsg_t m = { .src = src };
    strncpy(m.cmd, cmd, sizeof(m.cmd) - 1);
    if (s_q) xQueueSend(s_q, &m, 0);
}

bool commands_known(const char *c)
{
    for (int i = 0; i < CFG_MAX_MACROS; i++)
        if (g_cfg.macros[i].code[0] && strcmp(g_cfg.macros[i].code, c) == 0) return true;
    return cmd_match(g_cfg.cmds, c, NULL) != ACT_NONE;
}

static void ack(void) { repeater_send_cw("R"); }
static void nak(void) { repeater_send_cw("?"); }

static void ip_cw(void)
{
    char buf[48];
    snprintf(buf, sizeof(buf), "%s", g_state.ip[0] ? g_state.ip : "NO IP");
    repeater_send_cw(buf);
}

static void execute(const char *c, int depth)
{
    ESP_LOGI(TAG, "command %s", c);
    g_state.cmds++;
    for (int i = 0; i < CFG_MAX_MACROS && depth == 0; i++) {
        if (g_cfg.macros[i].code[0] && strcmp(g_cfg.macros[i].code, c) == 0) {
            execute(g_cfg.macros[i].cmd, 1);
            return;
        }
    }
    const char *arg = "";
    int act = cmd_match(g_cfg.cmds, c, &arg);
    switch (act) {
    case ACT_DISCONNECT:     linkmgr_disconnect(arg); ack(); return;
    case ACT_MONITOR:        linkmgr_connect(arg, LM_MONITOR, false); ack(); return;
    case ACT_CONNECT:        linkmgr_connect(arg, LM_TRANSCEIVE, false); ack(); return;
    case ACT_CONNECT_PERM:   linkmgr_connect(arg, LM_TRANSCEIVE, true); ack(); return;
    case ACT_DISCONNECT_ALL: linkmgr_disconnect_all(); ack(); return;
    case ACT_ID:             repeater_force_id(); return;
    case ACT_SAY_IP:         ip_cw(); return;
    case ACT_STATUS: {
        char b[16];
        links_lock();
        int n = links_count_up();
        links_unlock();
        snprintf(b, sizeof(b), "%d L", n);
        repeater_send_cw(b);
        return;
    }
    case ACT_PANEL_OFF:
    case ACT_PANEL_ON:
        g_cfg.panel_spk = act == ACT_PANEL_ON;
        board_set_panel_spk(g_cfg.panel_spk);
        config_mark_changed();
        ack();
        return;
    case ACT_MIC_OFF:
    case ACT_MIC_ON:
        g_cfg.kmic_enable = act == ACT_MIC_ON;
        config_mark_changed();
        ack();
        return;
    default:
        ESP_LOGW(TAG, "unknown command %s", c);
        nak();
        return;
    }
}

static void cmd_task(void *arg)
{
    cmdmsg_t m;
    for (;;) {
        if (xQueueReceive(s_q, &m, portMAX_DELAY) == pdTRUE) execute(m.cmd, 0);
    }
}

void commands_start(void)
{
    s_q = xQueueCreate(8, sizeof(cmdmsg_t));
    xTaskCreatePinnedToCore(cmd_task, "repeater_ctl", 4096, NULL, 12, NULL, 1);
}
