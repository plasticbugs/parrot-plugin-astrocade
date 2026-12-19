// SPDX-License-Identifier: MIT
// astropic.h -- the Astrocade's picture (astro.line[], the last frame's) as
// the console's: 24 bands of 8 lines x 256 pixels in TMS9918A colours
// 1-15, for lib/nescv. astropic.c says how it is laid out.
#pragma once
#include <stdint.h>

#include "astro.h"

#define ASTROPIC_W 256

void astropic_init(void);
// band r (0-23): its 8 lines, 256 pixels each, into px (8 x 256 bytes)
void astropic_band(int r, uint8_t *px);
// the border's colour (the TMS9918A's R7), 1-15
uint8_t astropic_backdrop(void);
// lines of the game's picture that the console shows a line of instead of
// two (0 when the picture is 192 lines or fewer, as it mostly is)
int astropic_squashed(void);
