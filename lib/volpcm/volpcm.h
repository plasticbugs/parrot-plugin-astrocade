// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart contributors
//
// lib/volpcm/volpcm.h -- samples a program plays through its sound chips'
// volumes: tones (or an AY's mixer) parked on a steady level and the
// volumes written thousands of times a second, as a digitized voice or
// drum on an SN76489 or an AY-3-8910 is made. A frame's list gives the
// console's chip the volumes as they are at the end of the frame only, so
// while the volumes change that fast (volpcm_busy()), the voices' summed
// level is made into samples, for lists that run back to back
// (lib/arcade's arc_pcm_list()). README.md has more.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define VOLPCM_PARTS 4                  // chips (or parts) whose levels add up
#define VOLPCM_RING 1024u               // samples kept until they're taken (a power of 2)

typedef struct {
    // set by volpcm_init, to change after it if need be
    uint64_t sample_t;                  // a sample's time, in 1/16ths of the machine's cycles
    uint32_t busy_writes;               // level changes in a frame that mean samples (60)
    uint32_t busy_frames;               // frames the samples go on after the last such frame (20)
    int32_t gain_q8;                    // the level (0 to 3 x 4096 a chip) to the samples, x 256 (256)
    // the state
    uint32_t part[VOLPCM_PARTS];        // each part's level, x 4096 a voice
    uint64_t at16;                      // where the samples have got to, in 1/16ths of a cycle
    uint64_t acc;                       // the level x time in the sample being made
    uint32_t writes;                    // level changes this frame
    uint32_t busy;                      // frames of samples to go
    int32_t dc;                         // the level's average, x 256
    int16_t ring[VOLPCM_RING];
    uint32_t head, tail;                // made and taken, wrapping
} volpcm_t;

// samples_per_frame samples to each frame of frame_cycles of the machine's
// cycles, from the machine's cycle now
void volpcm_init(volpcm_t *p, uint32_t frame_cycles, int samples_per_frame, uint64_t now);
// part k's level from the machine's cycle t on. Call it after each write that
// changes what a chip plays, with the level from volpcm_sn() or volpcm_ay()
// (or a level of your own, 4096 a voice at full volume)
void volpcm_set(volpcm_t *p, uint64_t t, int k, uint32_t level);
// The end of a frame, at the machine's cycle end: its samples made
void volpcm_frame(volpcm_t *p, uint64_t end);
// True while the levels have been changing fast, in the last busy_frames frames
bool volpcm_busy(const volpcm_t *p);
// up to n samples added to s (samples_per_frame a list)
void volpcm_take(volpcm_t *p, int16_t *s, int n);

// The level of an SN76489's tones that sit on a steady output (a period of
// 0 or 1), from its registers as lib/ay2sn's ay2sn_sn_t keeps them: tone
// 0, volume 0, tone 1, volume 1, tone 2, volume 2 (MAME's 2 dB steps)
uint32_t volpcm_sn(const uint16_t reg[6]);
// The level of an AY-3-8910's voices with their tone and noise off in the
// mixer (register 7) and no envelope, from its 16 registers (MAME's table)
uint32_t volpcm_ay(const uint8_t ay[16]);
