// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
void   logbuf_init(void);              // tee ESP_LOG output into a RAM ring
size_t logbuf_read(char *out, size_t cap);
void   logbuf_clock_ok(void);          // SNTP set the clock: date-stamp lines from now on
