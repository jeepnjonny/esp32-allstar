// SPDX-License-Identifier: GPL-3.0-or-later
#include "ota_ver.h"
#include <ctype.h>
#include <string.h>

static const char *nums(const char *s, long v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (*s == 'v' || *s == 'V')
        s++;
    for (int i = 0; i < 3; i++) {
        if (!isdigit((unsigned char)*s))
            break;
        long n = 0;
        while (isdigit((unsigned char)*s))
            n = n * 10 + (*s++ - '0');
        v[i] = n;
        if (*s == '.' && isdigit((unsigned char)s[1]))
            s++;
        else
            break;
    }
    return s;  // rest: "" for a release, "-rc1" etc. otherwise
}

int ver_cmp(const char *a, const char *b)
{
    long va[3], vb[3];
    const char *ra = nums(a ? a : "", va), *rb = nums(b ? b : "", vb);
    for (int i = 0; i < 3; i++)
        if (va[i] != vb[i])
            return va[i] < vb[i] ? -1 : 1;
    if (!*ra && !*rb)
        return 0;
    if (!*ra)
        return 1;  // release beats pre-release
    if (!*rb)
        return -1;
    int c = strcmp(ra, rb);
    return c < 0 ? -1 : c > 0;
}
