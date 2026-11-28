// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
void   logbuf_init(void);              // tee ESP_LOG output into a RAM ring
size_t logbuf_read(char *out, size_t cap);
