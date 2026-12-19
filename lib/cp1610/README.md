# lib/cp1610: the General Instrument CP1610

The Intellivision's CPU as MAME 0.288 runs it: the same instructions,
cycle counts, SDBD, interrupt checks (an interrupt waits for an
interruptible instruction) and timeslice behaviour, so a board built on
it can match MAME frame by frame.

- `cp1610.h`: the state (`cp1610_t`, one global `cp1610`) and the
  functions.
- `cp1610.c`: the instructions, a template. Your `.c` file defines the
  CPU's connections and includes it.
- `test.c`: a smoke test.

## Where it came from

It's a C port of MAME's `src/devices/cpu/cp1610/cp1610.cpp` (tag
`mame0288`; copyright holder Frank Palazzolo; BSD-3-Clause), from the
Parrot Cart Intellivision plugin's `src/cp1610.inc`, unchanged but for
its comments and a check that the connections are defined. MAME's
instruction functions and opcode switch are as they are there.

## Using it

```c
#include "cp1610/cp1610.h"

#define CP1610_READ(a)      board_read(a)       // a 16-bit word (fetches too)
#define CP1610_WRITE(a, d)  board_write(a, d)
#define CP1610_IAB()        board_iab()         // the vector on the interrupt address bus
#include "cp1610/cp1610.c"

void board_reset(void) { cp1610_init(); cp1610_reset(); }
```

| Macro | What | Default |
|---|---|---|
| `CP1610_READ(a)`, `CP1610_WRITE(a, d)` | the 16-bit address space | required |
| `CP1610_IAB()` | where a reset or an interrupt goes: the Intellivision's `iab_r` gives $1000 after a reset, $1004 after that | required |
| `CP1610_BEXT(e)` | `BEXT`'s external condition e, 0-15 | 0 |
| `CP1610_TRACE()` | before each instruction | nothing |
| `CP1610_INLINE` | the instruction functions' attributes | `noinline, noclone` |

| Function | What (MAME's name) |
|---|---|
| `cp1610_init()` | `device_start`: the registers and flags 0 |
| `cp1610_reset()` | `device_reset`: the vector is taken from `CP1610_IAB()` at the next run |
| `cp1610_run(cycles)` | `execute_run`: a timeslice; returns the cycles run (the last instruction may overrun) |
| `cp1610_abort()` | `abort_timeslice`, from a handler |
| `cp1610_done()` | the cycles run so far in this timeslice |
| `cp1610_adjust_icount(d)` | d more cycles left (negative: a wait) |
| `cp1610_set_intrm(state)` | the INTRM line (masked by `DIS`): 1 asserted, 0 clear |
| `cp1610_set_intr(state)` | the INTR line (not masked) |

With `lib/sched`:

```c
#define SCHED_CPUS 1
#define SCHED_RUN(d, n)  cp1610_run(n)
#define SCHED_ABORT(d)   cp1610_abort()
#define SCHED_DONE(d)    cp1610_done()
#define SCHED_RESET(d)   cp1610_reset()
#include "sched/sched.c"

sched_line(LINE_INTRM, 0, SCHED_LINE_NORMAL, 0, cp1610_set_intrm);
```

The Intellivision plugin's `src/intv.c` is a whole board on it: the
STIC's bus requests and interrupt with `lib/sched`, the memory map, the
cartridge's banks.

### Code size

Each instruction is a function, called from a switch of 1,024 cases.
Inlined, as GCC does at `-O3`, they come to 139 KB of code; kept apart
(`CP1610_INLINE`'s default) the core is about 21 KB, and the speed
hardly changes. Build the board's file `-O3 -fno-data-sections`, as the
other cores (`lib/README.md`). `cp1610_run` goes in the cart's fast RAM
(`.time_critical.cp1610`).

## How fast

On the cart at 150 MHz, a frame of the Intellivision's CPU (14,934
cycles) took 0.62 ms (4% of a list), in a bench of short instructions
and an interrupt every 26 cycles, with memory that's a plain array
(`tools/armcount`). A real board's memory handlers cost more.

## The smoke test

From the kit's top folder:

```sh
cc -std=c11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Ilib lib/cp1610/test.c -o /tmp/cp1610test && /tmp/cp1610test
```

It runs a small hand-made program: a loop (its cycles are MAME's), an
SDBD immediate, a JSR and return, a `BEXT`, and an interrupt raised by
an `MVO` (it waits for the next instruction, as on the chip, since an
`MVO` can't be interrupted). It runs again in slices of every size up
to 40 and with an abort in the write handler: the same writes at the
same cycles, the same registers. Then INTR with interrupts off. It
prints `cp1610: all passed`, or what failed and exits 1.

## How it was proven

- The Intellivision plugin built on this copy (its `src/cp1610.inc`
  swapped for it) makes the same `INTV.CVP`, byte for byte.
- That plugin's `test/intv/compare.sh` runs a game on its board and in
  MAME 0.288's `intv` with the same player, and compares the CPU's
  registers, the RAM, the STIC and GRAM every frame. With this copy,
  Pitfall!: 1,200 frames, all identical. With the plugin's own copy, 20
  games, 3,598 frames each, all identical.
