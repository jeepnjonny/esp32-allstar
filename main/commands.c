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
    return "*1<node> disconnect node\n"
           "*2<node> connect node, monitor only\n"
           "*3<node> connect node, transceive\n"
           "*4<node> connect node permanently (reconnects if dropped)\n"
           "*70 link status in CW (number of links)\n"
           "*71 disconnect all links\n"
           "*80 send ID now\n"
           "*81 send IP address in CW\n"
           "*90 panel speaker off\n"
           "*91 panel speaker on\n"
           "Macros from the DTMF page expand to any command above.";
}

void commands_submit(const char *cmd, cmd_src_t src)
{
    cmdmsg_t m = { .src = src };
    strncpy(m.cmd, cmd, sizeof(m.cmd) - 1);
    if (s_q) xQueueSend(s_q, &m, 0);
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
    if (c[0] != '*' || !c[1]) { nak(); return; }
    const char *arg = c + 2;
    switch (c[1]) {
    case '1': if (*arg) { linkmgr_disconnect(arg); ack(); } else nak(); return;
    case '2': if (*arg) { linkmgr_connect(arg, LM_MONITOR, false); ack(); } else nak(); return;
    case '3': if (*arg) { linkmgr_connect(arg, LM_TRANSCEIVE, false); ack(); } else nak(); return;
    case '4': if (*arg) { linkmgr_connect(arg, LM_TRANSCEIVE, true); ack(); } else nak(); return;
    case '7':
        if (strcmp(arg, "0") == 0) {
            char b[16];
            links_lock();
            int n = links_count_up();
            links_unlock();
            snprintf(b, sizeof(b), "%d L", n);
            repeater_send_cw(b);
            return;
        }
        if (strcmp(arg, "1") == 0) { linkmgr_disconnect_all(); ack(); return; }
        break;
    case '8':
        if (strcmp(arg, "0") == 0) { repeater_force_id(); return; }
        if (strcmp(arg, "1") == 0) { ip_cw(); return; }
        break;
    case '9':
        if (strcmp(arg, "0") == 0 || strcmp(arg, "1") == 0) {
            g_cfg.panel_spk = arg[0] == '1';
            board_set_panel_spk(g_cfg.panel_spk);
            config_mark_changed();
            ack();
            return;
        }
        break;
    }
    nak();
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
