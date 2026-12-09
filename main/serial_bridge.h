// SPDX-License-Identifier: GPL-3.0-or-later
// TCP to RS232 pass-through for remote CAT control (rear DB9, UART1).
#pragma once
#include <stdint.h>
void serial_bridge_start(void);
// Address of the connected TCP client, 0 when none (network byte order).
uint32_t serial_bridge_client(void);
