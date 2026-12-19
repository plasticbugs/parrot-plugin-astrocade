# lib/volpcm: samples made by writing volumes fast

A program that plays a voice or a drum on an SN76489 or an AY-3-8910
parks a tone on a steady level (an SN76489's period of 0 or 1, an AY's
voice with its tone and noise off in the mixer) and writes the volume
thousands of times a second. The console's chip gets the volumes only as
they are when a frame's list sends them, so on the cart that sound is
lost. `volpcm` follows the voices' level as the program writes it, makes
it into samples, and says when the program is doing this
(`volpcm_busy()`), so the plugin can play the samples in lists back to
back (`lib/arcade`'s `arc_pcm_list()`), as it would a speech chip's.

- `volpcm.h`: the state (`volpcm_t`) and the functions.
- `volpcm.c`: the code. Add it to the plugin's sources.
- `test.c`: a smoke test.

## Where it came from

The Parrot Cart ADAM plugin's `src/pcm.c`, which plays the 4 MB
Hitchhiker's Guide cartridge's films that way, made general: the
machine's frame and the samples to a frame are settings, the chips are
parts whose levels add up, and the thresholds are fields. MIT.

## Using it

```c
#include "volpcm/volpcm.h"

static volpcm_t pcm;
volpcm_init(&pcm, 59736, ARC_PCM_N, now);   // a frame's cycles, its samples, the machine's cycle now

// after each write to the SN76489 (lib/ay2sn's ay2sn_sn_t keeps its registers),
// and to the AY's mixer or a volume, at the machine's cycle t:
volpcm_set(&pcm, t, 0, volpcm_sn(sn.reg));
volpcm_set(&pcm, t, 1, volpcm_ay(ay_regs));

// at the end of each frame of the machine:
volpcm_frame(&pcm, frame_end);
if (volpcm_busy(&pcm)) {
    int16_t s[ARC_PCM_N] = {0};
    volpcm_take(&pcm, s, ARC_PCM_N);            // added to what's there (a speech chip's, say)
    n = arc_pcm_list(list, arc_dac_samples(&dac, s, ARC_PCM_N), fill, ctx);
}
```

| Function or field | What |
|---|---|
| `volpcm_init(p, cycles, n, now)` | n samples to each frame of `cycles` of the machine's cycles, from cycle `now` |
| `volpcm_set(p, t, k, level)` | part k's level from cycle t on (up to `VOLPCM_PARTS`, 4) |
| `volpcm_sn(reg)` | an SN76489's level from its tone and volume registers: the tones at period 0 or 1 count, at MAME's 2 dB steps |
| `volpcm_ay(ay)` | an AY's level from its 16 registers: the voices with tone and noise off and no envelope count, by MAME's table |
| `volpcm_frame(p, end)` | the frame's samples made, and whether it's busy |
| `volpcm_busy(p)` | true while the levels change `busy_writes` times or more in a frame, and `busy_frames` frames after |
| `volpcm_take(p, s, n)` | up to n samples added to `s`, clipped |
| `p->busy_writes`, `p->busy_frames` | 60 changes a frame, 20 frames after (the ADAM's) |
| `p->gain_q8` | the level to the samples, x 256 (256: an ADAM's films as loud as in MAME) |

A level is 4096 for a voice at full volume. A part can be any chip's,
worked out by the plugin (a DAC's byte x 16, a third chip). The level's
average is taken out, over about 0.09 s, so a voice parked high doesn't
hold the console's DAC off centre. While not busy the samples aren't
kept, so a burst starts with fresh ones. The samples are the level's
mean over each sample's time, the time worked out to 1/16 of a cycle,
so the frame needn't be a whole number of samples.

A level that changes 60 times in a frame is the program's own samples,
not music: a tune's volume envelope changes a few times a frame. When
the music runs at the same time as the samples (a voice over a tune),
the tune's voices still play on the console's chip as usual, and only
the parked voices make samples.

## How fast

About 0.8 KB of code. A write is a few adds; a sample a divide.

## The smoke test

From the kit's top folder:

```sh
cc -std=c11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Ilib lib/volpcm/test.c lib/volpcm/volpcm.c -o /tmp/volpcmtest && /tmp/volpcmtest
```

It checks the levels of the SN76489's and the AY's voices, a made-up
square written 8,000 times a second for 20 frames (busy from the first
frame, quiet 20 frames after the last, the samples swinging round 0),
the clipping in `volpcm_take()` and the ring. It prints `volpcm: all
passed`, or what failed and exits 1.

## How it was proven

Against the ADAM plugin's `src/pcm.c`: 50 runs of 600 frames of random
writes to an SN76489 and an AY, fast and slow in turn: the busy flag and
every one of the 3 million samples the same.
