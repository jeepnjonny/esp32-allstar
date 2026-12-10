// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
void safety_start(void);
void safety_ptt_test(int port, int seconds);   // port 0 or 1: key it with a test tone
// Seconds until the TX time-out cuts this port off, -1 when it is not keyed.
int  safety_tx_left_s(int port);
