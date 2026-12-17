// SPDX-License-Identifier: GPL-3.0-or-later
// Port 2 as a local link. In ASL a second radio is a second node on the
// same server, linked to the first; here port 2 has a private node number
// (p2_node) and the usual link commands connect, monitor and drop it:
// *3 1999 transceive, *2 1999 monitor (port 1 hears port 2, port 2 hears
// nothing from here), *808 1999 local monitor, *1 1999 disconnect.
#pragma once
#include <stdbool.h>
#include "links.h"

typedef struct {
    volatile bool up;
    volatile link_mode_t mode;
} portlink_t;
extern portlink_t g_portlink;

void portlink_start(void);                // after config_init: connect if p2_connect says so
bool portlink_is_node(const char *node);  // node is port 2's private number (and port 2 is on)
void portlink_connect(link_mode_t mode, bool quiet);
void portlink_disconnect(bool quiet);
void portlink_save_and_drop(void);  // *6: remembered for *16
void portlink_restore(void);        // *16
void portlink_suspend(void);        // radio setup: drop, remember for resume
void portlink_resume(void);
void portlink_config_changed(int old_role, int old_connect);  // settings saved: apply port 2 role / start-up link now         // radio setup ended: restore if it was up
