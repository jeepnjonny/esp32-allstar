// SPDX-License-Identifier: GPL-3.0-or-later
#include "portlink.h"
#include "config.h"
#include "control.h"
#include "setup_mode.h"
#include <stdio.h>
#include <string.h>
#include "esp_log.h"

static const char *TAG = "portlink";
portlink_t g_portlink;
static bool s_saved_up;
static link_mode_t s_saved_mode;

bool portlink_is_node(const char *node)
{
    return g_cfg.p2_role != P2_OFF && g_cfg.p2_node[0] && strcmp(node, g_cfg.p2_node) == 0;
}

// The same announcements a link to another node gets (app_rpt CONNECTED,
// REMALREADY, REMDISC), so port 2 sounds like any other linked node.
void portlink_connect(link_mode_t mode, bool quiet)
{
    if (setup_mode_active())
        return;  // radio setup keeps port 2 unlinked
    char t[24], v[112];
    if (g_cfg.p2_role == P2_OFF) {
        if (!quiet)
            telem_say("?", "");
        return;
    }
    bool same = g_portlink.up && g_portlink.mode == mode;
    g_portlink.mode = mode;
    g_portlink.up = true;
    link_event(g_cfg.p2_node, true, "port 2 linked (%s)", link_mode_name(mode));
    ESP_LOGI(TAG, "port 2 (%s) linked, %s", g_cfg.p2_node, link_mode_name(mode));
    control_link_changed();
    if (quiet)
        return;
    if (same) {
        telem_say("ALREADY", "rpt/remote_already");
        return;
    }
    snprintf(t, sizeof(t), "%.7s CON", g_cfg.p2_node);
    snprintf(v, sizeof(v), "N%.7s rpt/connected-to N%.11s", g_cfg.p2_node, g_cfg.node);
    telem_say(t, v);
}

void portlink_disconnect(bool quiet)
{
    if (!g_portlink.up) {
        if (!quiet)
            telem_say("?", "");
        return;
    }
    g_portlink.up = false;
    link_event(g_cfg.p2_node, false, "port 2 unlinked");
    ESP_LOGI(TAG, "port 2 (%s) unlinked", g_cfg.p2_node);
    control_link_changed();
    if (quiet)
        return;
    char t[24], v[40];
    snprintf(t, sizeof(t), "%.7s DIS", g_cfg.p2_node);
    snprintf(v, sizeof(v), "N%.7s rpt/remote_disc", g_cfg.p2_node);
    telem_say(t, v);
}

void portlink_save_and_drop(void)
{
    s_saved_up = g_portlink.up;
    s_saved_mode = g_portlink.mode;
    if (g_portlink.up)
        portlink_disconnect(true);
}

void portlink_restore(void)
{
    if (s_saved_up && !g_portlink.up)
        portlink_connect(s_saved_mode, true);
}

static bool s_susp_up;
static link_mode_t s_susp_mode;

void portlink_suspend(void)
{
    s_susp_up = g_portlink.up;
    s_susp_mode = g_portlink.mode;
    if (g_portlink.up)
        portlink_disconnect(true);
}

void portlink_resume(void)
{
    if (s_susp_up && !g_portlink.up)
        portlink_connect(s_susp_mode, true);
    s_susp_up = false;
}

// Settings changed (web page or wizard): apply port 2's role and start-up
// link now instead of at the next boot. Turning the port off drops its
// link; turning it on, or changing "At start-up", links it in the start-up
// mode. "Stay disconnected" leaves a link someone made by hand alone. In
// radio setup mode the change is remembered and applied when setup ends.
void portlink_config_changed(int old_role, int old_connect)
{
    if (g_cfg.p2_role == old_role && g_cfg.p2_connect == old_connect)
        return;
    if (g_cfg.p2_role == P2_OFF) {
        s_susp_up = false;
        if (g_portlink.up)
            portlink_disconnect(true);
        return;
    }
    if (!g_cfg.p2_connect)
        return;
    link_mode_t mode = g_cfg.p2_connect == 2 ? LM_MONITOR : LM_TRANSCEIVE;
    if (setup_mode_active()) {
        s_susp_up = true;
        s_susp_mode = mode;
        return;
    }
    if (!g_portlink.up || g_portlink.mode != mode)
        portlink_connect(mode, true);
}

void portlink_start(void)
{
    if (g_cfg.p2_role == P2_OFF || !g_cfg.p2_connect)
        return;
    portlink_connect(g_cfg.p2_connect == 2 ? LM_MONITOR : LM_TRANSCEIVE, true);
}
