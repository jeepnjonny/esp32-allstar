// SPDX-License-Identifier: GPL-3.0-or-later
// TOTP one-time codes (RFC 6238, HMAC-SHA1, 6 digits), as authenticator
// apps make them, for DTMF logins. Portable C, host-tested.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

void totp_sha1(const uint8_t *data, size_t len, uint8_t out[20]);
void totp_hmac_sha1(const uint8_t *key, size_t klen, const uint8_t *msg, size_t mlen, uint8_t out[20]);
// Base32 (RFC 4648, as in otpauth:// links): letters A-Z and 2-7, case,
// spaces and '=' padding ignored. Returns the byte count, or -1 if invalid.
int  totp_base32_decode(const char *in, uint8_t *out, size_t cap);
// The 6-digit code for time step counter (unix time / step).
uint32_t totp_code(const uint8_t *key, size_t klen, uint64_t counter);
