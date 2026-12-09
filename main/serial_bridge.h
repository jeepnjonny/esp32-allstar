// SPDX-License-Identifier: GPL-3.0-or-later
// TCP to RS232 pass-through for remote CAT control (rear DB9, UART1).
#pragma once
#include <stdint.h>
#include <stdbool.h>
void serial_bridge_start(void);
// Address of the connected TCP client, 0 when none (network byte order).
uint32_t serial_bridge_client(void);

// For the CAT controller: the port is in use by a TCP client.
bool serial_port_busy(void);
// Send tx, then read into rx until done() says the reply is whole, rxcap
// bytes arrive, or timeout_ms passes. Input waiting before the send is
// dropped. rx NULL: only wait until tx has gone out. Returns the bytes read,
// or -1 when the port is off or a TCP client has it.
int serial_port_xfer(const uint8_t *tx, int txn, uint8_t *rx, int rxcap, int timeout_ms,
                     bool (*done)(const uint8_t *buf, int n, void *ctx), void *ctx);
