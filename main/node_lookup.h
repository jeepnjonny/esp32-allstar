// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "lwip/sockets.h"

// Resolve an AllStar node number to its IAX2 address: static peer table
// first, then (internet mode) DNS SRV _iax._udp.<node>.nodes.allstarlink.org.
// Blocking (up to ~3 s); call from the link manager task only.
bool node_lookup(const char *node, struct sockaddr_in *out);
void node_lookup_flush(void);
void node_lookup_forget(const char *node);  // drop one cached answer, so the next lookup asks DNS again
