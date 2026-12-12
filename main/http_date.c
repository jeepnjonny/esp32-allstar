// SPDX-License-Identifier: GPL-3.0-or-later
#include "http_date.h"
#include <string.h>
#include <stdlib.h>

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm). Done
// by hand because timegm() is not in every C library.
static long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    int yoe = (int)(y - era * 400);
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

// two digits at p, or -1
static int two(const char *p)
{
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9')
        return -1;
    return (p[0] - '0') * 10 + (p[1] - '0');
}

bool http_date_parse(const char *s, time_t *t)
{
    static const char MON[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    // "Tue, 09 Dec 2026 23:41:56 GMT": fixed width, 29 characters
    if (!s || strlen(s) != 29 || s[3] != ',' || s[4] != ' ' || s[7] != ' ' || s[11] != ' ' || s[16] != ' ' ||
        s[19] != ':' || s[22] != ':' || s[25] != ' ' || strcmp(s + 26, "GMT") != 0)
        return false;
    int day = two(s + 5), hh = two(s + 17), mm = two(s + 20), ss = two(s + 23);
    int c1 = two(s + 12), c2 = two(s + 14);
    if (day < 1 || day > 31 || hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 60 || c1 < 0 || c2 < 0)
        return false;
    int mon = 0;
    for (int i = 0; i < 12; i++)
        if (strncmp(s + 8, MON + i * 3, 3) == 0) {
            mon = i + 1;
            break;
        }
    if (!mon)
        return false;
    int year = c1 * 100 + c2;
    *t = (time_t)(days_from_civil(year, mon, day) * 86400L + hh * 3600L + mm * 60L + ss);
    return true;
}
