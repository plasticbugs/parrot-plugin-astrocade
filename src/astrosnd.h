// SPDX-License-Identifier: MIT
// astrosnd.h -- the Astrocade's sound (its I/O chip's eight registers, as
// MAME 0.288's astrocade_io_device plays them) as the ColecoVision's
// SN76489 bytes, once a TV frame. astrosnd.c says how each part is taken.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int8_t noise_mode;          // the noise control last sent (0xE0 byte's low 3 bits), -1 none
    uint8_t since_mode;         // lists since it was sent
} astrosnd_t;

void astrosnd_init(astrosnd_t *s);
// The SN76489 bytes for this frame: reg is the I/O chip's registers 0-7,
// cycles the Z80's cycles since power on at the frame's middle (the
// vibrato's and a slow tone's time). Returns how many bytes (at most 11).
int astrosnd_psg(astrosnd_t *s, const uint8_t reg[8], uint64_t cycles, uint8_t *out);
