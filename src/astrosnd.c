// SPDX-License-Identifier: MIT
// astrosnd.c -- the Astrocade's sound on the SN76489 (astrosnd.h).
//
// The Astrocade (MAME's astrocade_io_device::sound_stream_update): a master
// counter at the Z80's clock divides by reg 0 + 1, and each tone (A, B, C)
// divides that again by its register (1, 2, 3) + 1 and toggles: a square
// wave at 1,789,772 / (2 (r0 + 1) (rX + 1)) Hz, its volume reg 6's low
// nibble (A), its high one (B) and reg 5's low one (C), mixed linearly. The
// master's period changes in one of two ways: vibrato (reg 4: a depth taken
// off it while a slow square wave is low, at one of four speeds), or noise
// (reg 5 bit 4: a random amount, masked by reg 7, taken off each period).
// Noise (reg 5 bit 5) adds reg 7's high nibble while a 15-bit noise shift
// register's top bit is set, shifted at the clock / 64.
//
// The SN76489 at 3,579,545 Hz: a tone of period N is 3,579,545 / (32 N) Hz,
// so N = (r0 + 1) (rX + 1) / 8, the Astrocade's notes exactly. Here:
//  - tone A, B, C are voices 0, 1, 2. Notes under the SN's lowest (N over
//    1,024) go up an octave at a time, but those under 30 Hz (a slow click,
//    an engine's beat) are played as they are: the voice held at a steady
//    level that goes on and off with the tone, a frame at a time.
//  - vibrato: the master's period as it is at the frame's middle.
//  - noise on the master: a small random amount (under a quarter of the
//    period) is a tone at the average period; more makes the tones noise,
//    and the loudest becomes the SN's noise clocked by voice 2, at its
//    average pitch, with the tones' volumes together.
//  - the noise: the SN's white noise at its fastest (3,579,545 / 512 Hz a
//    shift: the Astrocade shifts at 27,965 Hz, faster than the SN can).
//  - volume: the Astrocade's 0-15 is linear, the SN's 2 dB steps: each
//    level to the nearest step (15 loudest, 0 off).
#include "astrosnd.h"

#include <string.h>

// the Astrocade's linear volume as the SN's attenuation (round(10 log10(15/v)) steps of 2 dB)
static const uint8_t att_of[16] = {15, 12, 9, 7, 6, 5, 4, 3, 3, 2, 2, 1, 1, 1, 0, 0};

void astrosnd_init(astrosnd_t *s) {
    s->noise_mode = -1;
    s->since_mode = 0;
}

// the master's period in Z80 cycles, the counter reloaded at ~r0 plus add
// (an 8-bit counter: a sum past 255 wraps, as MAME's uint8_t does)
static unsigned master_period(uint8_t r0, unsigned add) {
    const unsigned start = (255u - r0 + add) & 0xff;
    return 256u - start;
}

// period (r0 + 1)(rX + 1) master cycles x 2 for a whole wave -> the SN's N (rounded)
static unsigned sn_period(unsigned cycles_half) {
    return (cycles_half + 4) / 8;       // N = P T / 8
}

int astrosnd_psg(astrosnd_t *s, const uint8_t reg[8], uint64_t cycles, uint8_t *out) {
    // the master's period: its average, and whether the noise on it is a lot
    unsigned period;                    // x 16, for the average's fraction
    bool noisy = false;
    if (reg[5] & 0x10) {                // noise on the master: reg 7 masks a random byte (bit-reversed, still random)
        unsigned sum = 0, lo = 256, hi = 0;
        for (unsigned v = 0; v < 256; v++) {
            const unsigned p = master_period(reg[0], v & reg[7]);
            sum += p;
            if (p < lo) lo = p;
            if (p > hi) hi = p;
        }
        period = sum / 16;              // the average x 16
        noisy = (hi - lo) * 16 * 4 > period;   // the spread over a quarter of the average
    } else {
        unsigned add = 0;
        const unsigned vib = (unsigned)(cycles / 64);           // the vibrato clock: one count each 64 cycles
        if (!((vib >> (reg[4] >> 6)) & 0x200)) add = reg[4] & 0x3f;
        period = master_period(reg[0], add) * 16;
    }
    const uint8_t vol[3] = {(uint8_t)(reg[6] & 15), (uint8_t)(reg[6] >> 4), (uint8_t)(reg[5] & 15)};
    int n = 0;
    unsigned noise_vol = (reg[5] & 0x20) ? reg[7] >> 4 : 0;
    int noise_mode = 4;                 // white, the fastest shift
    unsigned noise_n = 0;               // voice 2's period when it clocks the noise
    unsigned tone_n[3] = {0, 0, 0}, tone_att[3] = {15, 15, 15};
    if (noisy) {
        unsigned loud = 0, sum = 0;
        for (int i = 0; i < 3; i++) {
            if (!vol[i]) continue;
            sum += vol[i];
            if (vol[i] >= vol[loud] || !vol[loud]) loud = (unsigned)i;
        }
        if (sum) {
            // the noise's shifts as often as the tone's wave changes: twice a wave
            unsigned nn = sn_period(period * ((unsigned)reg[1 + loud] + 1) / 16) / 2;
            if (nn < 1) nn = 1;
            while (nn > 1023) nn >>= 1;
            noise_n = nn;
            noise_mode = 7;             // white, clocked by voice 2
            noise_vol += sum;
            if (noise_vol > 15) noise_vol = 15;
        }
    } else {
        for (int i = 0; i < 3; i++) {
            if (!vol[i]) continue;
            const uint64_t half = (uint64_t)period * ((unsigned)reg[1 + i] + 1);   // half a wave, x 16
            if (half >= 16ull * 29830) {         // under 30 Hz: a steady level, on and off with the wave
                const uint64_t phase = cycles * 16 / half;
                tone_n[i] = 1;
                tone_att[i] = (phase & 1) ? 15 : att_of[vol[i]];
                continue;
            }
            unsigned nn = sn_period((unsigned)(half / 16));
            while (nn > 1024) nn = (nn + 1) >> 1;   // up an octave
            if (nn < 2) continue;               // over 56 kHz: nothing to hear
            tone_n[i] = nn;
            tone_att[i] = att_of[vol[i]];
        }
    }
    if (noise_mode == 7) {
        tone_n[2] = noise_n;                // voice 2 clocks the noise, unheard
        tone_att[2] = 15;
    }
    for (int i = 0; i < 3; i++) {
        const unsigned nn = tone_n[i] == 1024 ? 0 : tone_n[i];
        out[n++] = (uint8_t)(0x80 | i << 5 | (nn & 15));
        out[n++] = (uint8_t)((nn >> 4) & 0x3f);
        out[n++] = (uint8_t)(0x90 | i << 5 | tone_att[i]);
    }
    // the noise's control only when it changes (writing it starts the noise
    // again), and now and then while it's quiet (a byte misread on the bus
    // would stay wrong)
    if (noise_vol && noise_mode != s->noise_mode) {
        out[n++] = (uint8_t)(0xE0 | noise_mode);
        s->noise_mode = (int8_t)noise_mode;
        s->since_mode = 0;
    } else if (!noise_vol && ++s->since_mode >= 60) {
        out[n++] = (uint8_t)(0xE0 | (s->noise_mode < 0 ? 4 : s->noise_mode));
        s->since_mode = 0;
    }
    out[n++] = (uint8_t)(0xF0 | (noise_vol ? att_of[noise_vol] : 15));
    return n;
}
