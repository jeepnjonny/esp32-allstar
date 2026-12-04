// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>

// Optional SA818 / DRA818 radio module (rev A draft 3). The module's PTT is
// diode-ORed from the radio-port PTT, its squelch feeds the mini-DIN COS
// input (solder jumper) and its audio is RX mux input 3, so the only thing
// firmware adds is the AT setup over UART1 and the power select pin.
void sa818_start(void);          // after config_init(); does nothing unless enabled
void sa818_power_tick(int supply_mv);   // safety task, 50 Hz: pick 0.5 W or 1 W
