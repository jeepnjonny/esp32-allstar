// SPDX-License-Identifier: GPL-3.0-or-later
// The CAT port (UART1: rear DB9 and 3.5 mm jack) and its TCP pass-through.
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
int serial_port_xfer(const uint8_t *tx,
                     int txn,
                     uint8_t *rx,
                     int rxcap,
                     int timeout_ms,
                     bool (*done)(const uint8_t *buf, int n, void *ctx),
                     void *ctx);

// ser_line setting: where the radio is and which way round the data is
enum { SER_LINE_RING, SER_LINE_TIP, SER_LINE_RING_INV };

// Radio detection takes the port for a few seconds. begin returns NULL, or
// why it can't have the port (a TCP client has it, busy, no memory). Between begin and end, set the line and speed freely; end
// puts back the settings' line and speed (or closes the UART if it was off).
const char *serial_detect_begin(void);
void serial_detect_line(int line, int bps);
// Idle levels over 100 ms: how many of 100 samples read high on the tip
// read-back and on the inverted DB9/ring input (high there = space).
void serial_detect_levels(int *tip_high, int *rxd_n_high);
int serial_detect_xfer(const uint8_t *tx,
                       int txn,
                       uint8_t *rx,
                       int rxcap,
                       int timeout_ms,
                       bool (*done)(const uint8_t *buf, int n, void *ctx),
                       void *ctx);
void serial_detect_end(void);
