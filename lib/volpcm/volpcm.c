// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart contributors
//
// lib/volpcm/volpcm.c -- volpcm.h. The level is the sum of the parts'
// levels. Each sample is the level's mean over its time, so a frame of the
// machine gives samples_per_frame of them. The level's average is taken
// out (over about 0.09 s at 6,000 samples a second), so a voice parked
// high doesn't push the console's DAC off centre. From the Parrot Cart
// ADAM plugin's src/pcm.c, which plays the 4 MB Hitchhiker's Guide's films.
#include "volpcm.h"

#include <string.h>

// the voices' levels, x 4096 (MAME's SN76489: 2 dB a step; the AY's table)
static const uint16_t sn_level[16] = {4096, 3254, 2584, 2053, 1631, 1295, 1029, 817,
                                      649, 516, 410, 325, 258, 205, 163, 0};
static const uint16_t ay_level[16] = {0, 43, 61, 91, 131, 191, 272, 425,
                                      498, 841, 1198, 1529, 2018, 2603, 3300, 4096};

void volpcm_init(volpcm_t *p, uint32_t frame_cycles, int samples_per_frame, uint64_t now) {
    memset(p, 0, sizeof *p);
    p->sample_t = (uint64_t)frame_cycles * 16 / (uint32_t)samples_per_frame;
    p->busy_writes = 60;
    p->busy_frames = 20;
    p->gain_q8 = 256;
    p->at16 = now * 16;
}

// the level held from where the samples are to t
static void run_to(volpcm_t *p, uint64_t t) {
    const uint64_t t16 = t * 16;
    uint32_t level = 0;
    for (int k = 0; k < VOLPCM_PARTS; k++) level += p->part[k];
    while (t16 > p->at16) {
        const uint64_t edge = p->at16 - p->at16 % p->sample_t + p->sample_t;
        const uint64_t to = t16 < edge ? t16 : edge;
        p->acc += (uint64_t)level * (to - p->at16);
        p->at16 = to;
        if (p->at16 == edge) {
            const int32_t x = (int32_t)(p->acc / p->sample_t);
            p->acc = 0;
            p->dc += (x * 256 - p->dc) / 512;
            int32_t y = (x - p->dc / 256) * p->gain_q8 / 256;
            y = y > 32767 ? 32767 : y < -32768 ? -32768 : y;
            if (p->head - p->tail >= VOLPCM_RING) p->tail++;
            p->ring[p->head++ % VOLPCM_RING] = (int16_t)y;
        }
    }
}

void volpcm_set(volpcm_t *p, uint64_t t, int k, uint32_t level) {
    run_to(p, t);
    if (level != p->part[k]) p->writes++;
    p->part[k] = level;
}

void volpcm_frame(volpcm_t *p, uint64_t end) {
    run_to(p, end);
    if (p->writes >= p->busy_writes) p->busy = p->busy_frames;
    else if (p->busy) p->busy--;
    p->writes = 0;
    if (!p->busy) p->tail = p->head;                // nothing kept for later
}

bool volpcm_busy(const volpcm_t *p) { return p->busy != 0; }

void volpcm_take(volpcm_t *p, int16_t *s, int n) {
    for (int k = 0; k < n && p->tail != p->head; k++) {
        const int32_t v = s[k] + p->ring[p->tail++ % VOLPCM_RING];
        s[k] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}

uint32_t volpcm_sn(const uint16_t reg[6]) {
    uint32_t l = 0;
    for (int v = 0; v < 3; v++)
        if (reg[v * 2] <= 1) l += sn_level[reg[v * 2 + 1] & 15];
    return l;
}

uint32_t volpcm_ay(const uint8_t ay[16]) {
    uint32_t l = 0;
    for (int v = 0; v < 3; v++)
        if ((ay[7] >> v & 9) == 9 && !(ay[8 + v] & 0x10)) l += ay_level[ay[8 + v] & 15];
    return l;
}
