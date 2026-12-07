// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "links.h"

void iax2_start(void);
void iax2_kick(void);                             // audio task: link frames are queued
// All of these are called with links_lock() held.
void iax2_place_call(int idx);                    // send NEW for an outbound link
void iax2_hangup(int idx, const char *cause);     // send HANGUP, free the slot
void iax2_accept(int idx);                        // inbound IP check passed
void iax2_reject(int idx, const char *cause);
void iax2_send_text(int idx, const char *text);
void iax2_send_dtmf(int idx, char digit);
void iax2_send_link_dtmf(int idx, char digit);  // to a linked node's command parser
