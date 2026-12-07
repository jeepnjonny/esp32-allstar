// SPDX-License-Identifier: GPL-3.0-or-later
// DTMF logins, as in app_rpt's TOTP authentication (rpt_auth): *A1 then a
// 4-digit user ID and the 6-digit code from an authenticator app. One login
// at a time per node; it ends after 5 minutes without a command, or on *A3.
// While someone is logged in, the commands marked "needs login" work for
// every command source on this node, as in app_rpt.
#pragma once
#include <stdbool.h>

enum { AUTH_OK = 0, AUTH_BAD = -1, AUTH_LOCKED = -2, AUTH_DISABLED = -3, AUTH_NO_CLOCK = -4 };

bool dtmf_auth_enabled(void);              // at least one DTMF login is set up
bool dtmf_auth_active(void);               // someone is logged in now
void dtmf_auth_touch(void);                // a command ran: restart the 5 minutes
int  dtmf_auth_login(const char *digits);  // 10 digits: ID then code. AUTH_*
void dtmf_auth_logout(void);
bool dtmf_auth_user(char *id, int cap);    // the logged-in user's ID
int  dtmf_auth_left_s(void);               // seconds left in the login, 0 if none
