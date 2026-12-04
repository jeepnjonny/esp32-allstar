// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Password-guessing limit, shared by the web login and IAX phone logins.
// After 5 wrong passwords from one IPv4 address, that address is refused
// for 5 minutes. Other addresses are not affected, so a guesser can't lock
// the owner out.
bool authlimit_blocked(uint32_t ip);    // true: refuse without checking the password
void authlimit_fail(uint32_t ip);
void authlimit_ok(uint32_t ip);         // a good password clears the count
