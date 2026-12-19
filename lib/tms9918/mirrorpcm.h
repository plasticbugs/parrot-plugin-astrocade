// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart contributors
//
// mirrorpcm.h -- samples with the mirror's picture: lists that run back to
// back (porting.md, "Lists back to back"), each with lib/arcade's
// ARC_PCM_N samples, and the machine's video RAM and registers going to
// the console as mirror_frame() sends them, in the time between the
// samples. For a machine with the console's video chip that plays a
// speech chip, a DAC, or volumes written fast (lib/volpcm).
//
//   while the samples play:   n = mirror_pcm_list(&m, &vdp, arc_dac_samples(&dac, s, ARC_PCM_N), list)
//   then two lists of:        n = arc_list_after(list, psg, npsg)
//   then as before:           n = mirror_frame(&m, &vdp, psg, npsg, list)
//
// A list with samples has no time of its own in the vertical blank, and it
// starts wherever the last one ended, so:
//   - the registers that changed (4 at most a list, R1 first) go in its
//     blank part, which is safe wherever the beam is: the first sample waits
//     for them (114 cycles each) and the rest keep their places. A register
//     write shows from the beam's line on, so a change can tear one TV frame
//   - video RAM goes between the samples at 31 cycles a byte, a run in each
//     gap: about 600 bytes a list, a third of what mirror_frame's can
//     carry, the sprite table and the names first as there
//   - what's left of each gap sends what the console has already (the
//     mirror's heal), so the samples keep to their times
//   - the sprites don't take turns (the machine's own table goes)
// The mirror's copy stays the console's, so mirror_frame() goes on from it.
// Build lib/arcade's arclist.c (and arcdac.c for the samples) with it.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "arcade/arclist.h"
#include "mirror.h"

#define MIRROR_PCM_REGS 4       // registers a list with samples sends at most

// A list with p's samples (arc_dac_samples()'s) and the picture between
// them, into list. Returns its length; publish it as mirror_frame's.
size_t mirror_pcm_list(mirror_t *m, tms_t *t, const arc_pcm_t *p, uint8_t list[MIRROR_LIST_MAX]);
