// SPDX-License-Identifier: GPL-3.0-or-later
// Radio setup (config) mode: the web wizard pauses normal node operation
// (links, repeater, commands, scheduler) while the user checks a radio's
// audio levels and wiring. One flag, one timestamp and the owner's ids: no
// buffers or tasks.
//
// tok is the web session token (sid cookie), id the wizard page's own random
// id. Only that pair may keep setup mode alive or end it.
#pragma once
#include <stdbool.h>

bool setup_mode_active(void);
bool setup_mode_enter(const char *tok, const char *id);  // false: another window owns it
bool setup_mode_touch(const char *tok, const char *id);  // keepalive; false if not the owner
bool setup_mode_leave(const char *tok, const char *id);  // false if not the owner
bool setup_mode_session_ok(const char *tok);             // may this session change the node now?
void setup_mode_tick(void);                              // main loop: leave after 3 min without a keepalive
