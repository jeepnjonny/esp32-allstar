// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
uint8_t ulaw_encode(int16_t pcm);
int16_t ulaw_decode(uint8_t u);
