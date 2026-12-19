// SPDX-License-Identifier: MIT
// test/bench.c -- the plugin's work for each list, for tools/armcount
// (docs/testing.md, "Fast enough on the cart"): a frame of the Astrocade,
// its sound as PSG bytes, its picture through lib/nescv when the encoder
// wants one, and the list. The inputs are made up: keys to start a game
// (1, 9, 9, =), then the sticks, triggers and knobs at random.
//
// bench_data is the BIOS (8K) and the cartridge after it, made 8K with
// $FF as the Astrocade reads past a short one's end (none: the built-in
// games, Gunfight), as one file:
//
//   python3 -c 'import sys; c = open(sys.argv[2], "rb").read(); open(sys.argv[3], "wb").write(
//       open(sys.argv[1], "rb").read() + c + b"\xff" * (8192 - len(c)))' astro.bin game.bin /tmp/astro-bench.bin
//   tools/armcount/build.sh /tmp/astro-bench.elf test/bench.c src/astrosnd.c \
//       --hot src/astro.c src/astropic.c lib/nescv/nescv.c -- -Isrc -DNESCV_FAST_KEYS -DZ80_NO_TRACE
//   ~/armcount-venv/bin/python3 tools/armcount/armcount.py /tmp/astro-bench.elf \
//       --load bench_data=/tmp/astro-bench.bin --lists 3600 --from 2 --print pictures
//
// (the python3 and build.sh lines are each one command)
#include <stdint.h>
#include <string.h>

#include "astro.h"
#include "astropic.h"
#include "astrosnd.h"
#include "benchclock.h"
#include "nescv/nescv.h"

uint8_t bench_data[16384];
uint32_t pictures, lists;

static nescv_t enc;
static uint8_t list[NESCV_LIST_MAX];
static uint8_t band[8 * 256];
static astrosnd_t snd;
static uint64_t index_;
static uint32_t rnd = 12345;

static uint32_t next(void) {
    rnd = rnd * 1103515245u + 12345u;
    return rnd >> 16;
}

// the keys: frame, column, bit (1, 9, 9, =)
static const struct { uint16_t at; uint8_t col, bit; } keys[] = {
    {100, 3, 0x10}, {220, 3, 0x10}, {300, 1, 0x04}, {340, 1, 0x04}, {420, 0, 0x20},
};

static void bench_inputs(uint32_t f) {
    memset(astro.in.keypad, 0, 4);
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (f >= keys[i].at && f < keys[i].at + 6u) astro.in.keypad[keys[i].col] |= keys[i].bit;
    if (f > 500 && f % 20 == 0)
        for (int p = 0; p < 2; p++) {
            static const uint8_t sticks[] = {0, 0, 1, 2, 4, 8, 5, 6, 9, 10};
            astro.in.handle[p] = (uint8_t)(sticks[next() % 10] | (next() % 5 < 2 ? 0x10 : 0));
            int k = astro.in.knob[p] + (int)(next() % 81) - 40;
            astro.in.knob[p] = (uint8_t)(k < 0 ? 0 : k > 255 ? 255 : k);
        }
}

static void bench_list(void) {
    bench_inputs(++lists);
    astro_frame();
    uint8_t psg[12];
    const int npsg = astrosnd_psg(&snd, astro.snd, astro_cycles() - ASTRO_FRAME_CYCLES / 2, psg);
    if (nescv_wants_picture(&enc)) {
        for (int r = 0; r < 24; r++) {
            astropic_band(r, band);
            nescv_band(&enc, r, band, 256, NULL);
        }
        nescv_band_done(&enc, ++index_, astropic_backdrop());
        pictures++;
    }
    (void)nescv_tv_frame(&enc, psg, npsg, list);
}

#ifdef BENCH_HOST
#include <stdio.h>
#include <stdlib.h>
void bench_mark(void) {
    static uint32_t n, limit, t0;
    if (!limit) {
        const char *s = getenv("BENCH_LISTS");
        limit = s && atoi(s) > 0 ? (uint32_t)atoi(s) : 600;
        t0 = bench_us();
    }
    if (++n >= limit) {
        printf("%u lists in %u ms on this computer, %u pictures\n", (unsigned)n, (unsigned)((bench_us() - t0) / 1000),
               (unsigned)pictures);
        exit(0);
    }
}
#else
void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }
#endif

int main(void) {
    bench_load(bench_data, sizeof bench_data);
    nescv_init(&enc);
    astropic_init();
    astrosnd_init(&snd);
    bool cart = false;          // (with none, the file ends at the BIOS, and the rest is 0)
    for (int i = 8192; i < 16384 && !cart; i++) cart = bench_data[i] != 0;
    astro_init(bench_data, cart ? bench_data + 8192 : NULL, cart ? 8192 : 0);
    for (;;) {
        bench_list();
        bench_mark();
    }
}

#ifndef BENCH_HOST
extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) {
    __asm volatile("ldr sp, =__stack_top\n bl main\n b .");
}
void *_sbrk(int n) { (void)n; return (void *)-1; }
#endif
