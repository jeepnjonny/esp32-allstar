// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Minimal mDNS responder: answers "<hostname>.local" with the node's
// address, so the web page opens at http://allstar-node.local/ without
// looking up the IP. No service records, just the name.
void mdns_lite_start(void);
