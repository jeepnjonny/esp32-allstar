// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>

// Start the W5500 add-on when the Connection setting asks for Ethernet.
// Call after wifi_start() (which creates the event loop and netif layer).
// Returns false if Ethernet is off or no module answers.
bool eth_start(void);
