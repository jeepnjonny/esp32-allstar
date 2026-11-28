// SPDX-License-Identifier: GPL-3.0-or-later
// Version strings like "0.2.0", "v0.2.0" or "0.2.0-rc1". Portable, host-tested.
#pragma once

// <0 if a is older than b, 0 if the same, >0 if newer. A leading 'v' is
// ignored, missing parts count as 0, and a pre-release suffix ("-rc1")
// sorts before the plain release. Text after the numbers that isn't a
// '-' suffix (like "-dirty" from git describe) also counts as pre-release.
int ver_cmp(const char *a, const char *b);
