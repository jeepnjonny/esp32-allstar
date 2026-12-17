// SPDX-License-Identifier: GPL-3.0-or-later
// Radio setup (config) mode: the web wizard pauses normal node operation
// (links, repeater, commands, scheduler) while the user checks a radio's
// audio levels and wiring. One flag and one timestamp: no buffers or tasks.
#pragma once
#include <stdbool.h>

bool setup_mode_active(void);
void setup_mode_enter(void);  // drop links, pause repeating, start the idle timer
void setup_mode_touch(void);  // keepalive from the setup page
void setup_mode_leave(void);  // stop the test tone, resume normal operation
void setup_mode_tick(void);   // main loop: leave after 30 s without a keepalive
