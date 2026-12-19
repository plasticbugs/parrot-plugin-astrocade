# lib/sp0256: the GI SP0256 speech chip

General Instrument's SP0256 Narrator, as MAME 0.288 makes its samples:
the microsequencer that runs the chip's ROM (or words from the SPB640's
FIFO) and the 12-pole filter, sample for sample, at the chip's rate,
clock / 336: 9,285 a second at the usual 3.12 MHz. The SP0256-AL2 speaks
allophones on many computers' speech boards (the ADAM's, the Currah
µSpeech); the SP0256-012 with its SPB640 FIFO is the Intellivoice.

- `sp0256.h`: the state (`sp0256_t`, one per chip) and the functions.
- `sp0256.c`: the code. Add it to the plugin's sources, or include it
  from one `.c` file.
- `test.c`: a smoke test.

The chip's ROM isn't here: it's the user's, from MAME's set
(`sp0256-al2.bin` in the board's zip, `sp0256-012.bin` in
`intv_voice.zip`), in the plugin's `NEEDS`.

## Where it came from

It's a C port of MAME's `src/devices/sound/sp0256.cpp` (tag `mame0288`;
copyright holders Joseph Zbiciak and Tim Lindner; BSD-3-Clause), taken
from the Parrot Cart ADAM plugin's `src/sp0256.c` (its speech card), with
the SPB640's port added from the same file of MAME's and the ROM's place
made a setting. MAME's scratch buffer is gone: `sp0256_render()` makes the
samples straight into the caller's buffer, the same samples.

## Using it

```c
#include "sp0256/sp0256.h"

static sp0256_t sp;
sp0256_init(&sp, rom);                  // power on: the 2K ROM at $1000, as MAME maps it
sp0256_ald(&sp, allophone);             // an allophone, while sp0256_lrq() is 1
int busy = !sp0256_lrq(&sp);            // LRQ: 1 when it takes the next
sp0256_render(&sp, buf, n);             // the next n samples (int16_t, MAME's << 2 of the filter's)
```

| Function | What (MAME's name) |
|---|---|
| `sp0256_init(s, rom)` | power on and reset, the chip's 2K ROM at $1000 (NULL: none) |
| `sp0256_init_rom(s, rom, at, len)` | the same, with `len` bytes of ROM at `at` in the chip's 64K |
| `sp0256_reset(s)` | `device_reset`: the FIFO emptied, the sequencer halted, LRQ and SBY 1 |
| `sp0256_ald(s, a)` | `ald_w`: allophone `a`. Dropped while LRQ is 0 |
| `sp0256_lrq(s)`, `sp0256_sby(s)` | `lrq_r`, `sby_r`: the LRQ and SBY lines |
| `sp0256_spb640_r(s, k)` | `spb640_r`: word 0 is LRQ on bit 15, word 1 the FIFO full on bit 15 |
| `sp0256_spb640_w(s, k, d)` | `spb640_w`: word 0 an allophone; word 1 ten bits into the FIFO (dropped when full), or with bit 10 set, the FIFO and the chip reset |
| `sp0256_render(s, out, n)` | `sound_stream_update`: n samples |
| `SP0256_RATE(clock)` | the sample rate for a clock, as MAME rounds it |

The Intellivoice maps the SPB640 at $0080-$0081: a read of $0080 or
$0081 is `sp0256_spb640_r(&sp, a & 1)`, a write `sp0256_spb640_w(&sp, a
& 1, d)`. A game sends its own speech data through the FIFO and starts
it with an allophone of the 012's that jumps there.

### Keeping time as MAME does

LRQ changes only in `sp0256_ald` and `sp0256_render`, so a program that
waits on it sees it change when MAME's does only if the samples are made
up to "now" first. MAME brings the chip's stream up to date before each
read and write of its ports: at time t, every sample whose index is at
most floor(t x rate). Keep a count of the samples made and render up to
that before each access, as `lib/sp0250/README.md` shows with
`lib/sched`. The ADAM plugin counts the ADAM's Z80 cycles instead:
samples = cycles x 9,285 / 3,579,545, before each access to the card's
ports.

The samples come at the chip's rate, not the console's. Resample them to
the lists' rate (`lib/arcade`'s `ARC_PCM_RATE_Q8`) and play them in lists
back to back while the chip talks (`references/porting.md`, "Lists back to
back").

## How fast

About 3.7 KB of code at `-O3`. A sample while the chip talks is the 12
poles, a dozen multiplies and adds; a silent stretch is a `memset`. On
the cart, talking without a pause, a frame's 155 samples take 0.16 ms
(1% of a list), the worst 0.18 ms: about 155 cycles a sample
(`tools/armcount` with the SP0256-AL2's ROM, `sp0256.c` built `-O3
-fno-data-sections`, 300 lists).

## The smoke test

From the kit's top folder:

```sh
cc -std=c11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Ilib lib/sp0256/test.c -o /tmp/sp0256test && /tmp/sp0256test
```

The kit has no SP0256 ROM, so the test makes a 2K one whose allophone 0
jumps to the FIFO, fills the FIFO with made-up words, and checks the
6,000 samples they make (a hash the ADAM plugin's copy makes too), that
they come out the same whatever the pieces they're asked for in, the
lines and the SPB640's reads, a full FIFO, the reset by bit 10, and the
ROM's place. It prints `sp0256: all passed`, or what failed and exits 1.

## How it was proven

- **Against the ADAM plugin's copy**: with the real SP0256-AL2 and
  SP0256-012 ROMs (MAME's), 400 runs each of random allophones at random
  times, rendered in random pieces: 80 million samples, and LRQ after
  each piece, the same at every one. The ADAM plugin's copy is a
  line-for-line port of MAME 0.288's file, and the plugin speaks with it
  on the console.
- The FIFO's code is that same file's, which the ADAM's card never used.
  It hasn't been run against MAME's Intellivoice.
