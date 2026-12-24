// SPDX-License-Identifier: GPL-3.0-or-later
// The password-guess lock shared by the web login and the IAX2 phone logins.
#include "authlimit.h"
#include <stdio.h>

static uint32_t s_now = 1000;
uint32_t now_ms(void) { return s_now; }

static int bad;
static void check(int ok, const char *what)
{
    printf("%s authlimit: %s\n", ok ? "ok  " : "FAIL", what);
    bad += !ok;
}

int main(void)
{
    const uint32_t a = 0x0100000a, b = 0x0200000a;

    for (int i = 0; i < 4; i++) authlimit_fail(a);
    check(!authlimit_blocked(a), "4 wrong passwords do not lock");
    authlimit_fail(a);
    check(authlimit_blocked(a), "the 5th wrong password locks the address");
    check(!authlimit_blocked(b), "another address is not locked");

    s_now += 5 * 60 * 1000 - 1;
    check(authlimit_blocked(a), "still locked just before 5 minutes");
    s_now += 2;
    check(!authlimit_blocked(a), "unlocked after 5 minutes");

    for (int i = 0; i < 4; i++) authlimit_fail(b);
    authlimit_ok(b);
    authlimit_fail(b);
    check(!authlimit_blocked(b), "a good password clears the count");

    // a full table reuses the entry seen longest ago and must not unlock the others
    for (int i = 0; i < 5; i++) authlimit_fail(a);
    for (uint32_t ip = 100; ip < 105; ip++) {
        s_now += 10;
        authlimit_fail(ip);
    }
    check(authlimit_blocked(a), "a few other addresses do not push out a locked one");

    printf("%s\n", bad ? "authlimit tests FAILED" : "authlimit tests passed");
    return bad != 0;
}
