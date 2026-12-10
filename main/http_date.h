// SPDX-License-Identifier: GPL-3.0-or-later
// Parse an HTTP Date header, so a server's reply can set the clock. Portable C, host-tested.
#pragma once
#include <stdbool.h>
#include <time.h>

// RFC 7231 IMF-fixdate, "Tue, 09 Dec 2026 23:41:56 GMT" (the day name is not checked).
// Sets *t to seconds since 1970 (UTC) and returns true, or returns false for any other text.
bool http_date_parse(const char *s, time_t *t);
