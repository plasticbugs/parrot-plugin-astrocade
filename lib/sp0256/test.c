// lib/sp0256/test.c -- a smoke test of the SP0256 without a real ROM (the
// kit has none): a made-up 2K whose allophone 0 jumps to the SPB640's FIFO,
// and made-up microcode words in the FIFO. The samples' hash is this code's
// own (it makes the same samples as the ADAM plugin's copy, README.md);
// the lines, the FIFO's ports and the ROM's place are checked as MAME has
// them. Exits 1 on a failure. Build and run (README.md):
//   cc -std=c11 -O1 -Wall -Wextra -Ilib lib/sp0256/test.c -o /tmp/sp0256test && /tmp/sp0256test
#include <stdio.h>
#include <string.h>

#include "sp0256/sp0256.c"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t rom[2048];
#define N 6000
#define WANT_HASH 0xf5aff68fu           // FNV-1a of the N samples (the ADAM plugin's copy makes the same)

static uint16_t word(int i) { return (uint16_t)((i * 0x2c9 + (i >> 2) * 0x115 + 0x0a7) & 0x3ff); }

static uint32_t fnv(const int16_t *x, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) h = ((h ^ (uint8_t)x[i]) * 16777619u ^ (uint8_t)(x[i] >> 8)) * 16777619u;
    return h;
}

// power on, the FIFO filled, allophone 0 (a jump to the FIFO), n samples
static void speak(sp0256_t *s, int16_t *out, int n, int piece) {
    for (int i = 0; i < 64; i++) sp0256_spb640_w(s, 1, word(i));
    sp0256_spb640_w(s, 0, 0);
    for (int done = 0; done < n; done += piece) sp0256_render(s, out + done, done + piece > n ? n - done : piece);
}

int main(void) {
    CHECK(SP0256_RATE(3120000) == 9285, "rate %d", SP0256_RATE(3120000));
    rom[0] = 0xE1;                      // JMP: immed 1 (bit 14 of the target) | opcode E; the page's $8000 makes $C000,
    rom[1] = 0x00;                      // the FIFO ($1800 << 3)
    sp0256_t s;
    sp0256_init(&s, rom);
    CHECK(sp0256_lrq(&s) && sp0256_sby(&s), "power on: LRQ %d SBY %d", sp0256_lrq(&s), sp0256_sby(&s));
    CHECK(sp0256_spb640_r(&s, 0) == 0x8000 && sp0256_spb640_r(&s, 1) == 0, "SPB640 reads %04x %04x",
          sp0256_spb640_r(&s, 0), sp0256_spb640_r(&s, 1));

    // the FIFO: 64 words, then full, a 65th dropped
    for (int i = 0; i < 64; i++) sp0256_spb640_w(&s, 1, word(i));
    CHECK(sp0256_spb640_r(&s, 1) == 0x8000 && s.fifo_head == 64, "full: %04x head %u", sp0256_spb640_r(&s, 1), (unsigned)s.fifo_head);
    sp0256_spb640_w(&s, 1, 0x3ff);
    CHECK(s.fifo_head == 64 && s.fifo[0] == word(0), "a 65th word wasn't dropped");
    // bit 10: the FIFO and the chip reset
    sp0256_ald(&s, 5);
    sp0256_spb640_w(&s, 1, 0x400);
    CHECK(s.fifo_head == 0 && s.fifo_tail == 0 && sp0256_lrq(&s) && sp0256_sby(&s) && s.halted, "bit 10 didn't reset it");

    // an allophone: LRQ and SBY go to 0, and a second write is dropped
    sp0256_init(&s, rom);
    sp0256_ald(&s, 0);
    CHECK(!sp0256_lrq(&s) && !sp0256_sby(&s) && s.ald == 0, "ALD: LRQ %d SBY %d", sp0256_lrq(&s), sp0256_sby(&s));
    sp0256_ald(&s, 9);
    CHECK(s.ald == 0, "a second ALD while busy wasn't dropped");

    // the samples, from the FIFO: the same however they're asked for
    static int16_t a[N], b[N], c[N];
    sp0256_init(&s, rom);
    speak(&s, a, N, N);
    int peak = 0;
    for (int i = 0; i < N; i++) peak = a[i] > peak ? a[i] : -a[i] > peak ? -a[i] : peak;
    const uint32_t h = fnv(a, N);
    CHECK(h == WANT_HASH, "hash %08x", (unsigned)h);
    CHECK(peak > 1000, "peak %d", peak);
    CHECK(sp0256_sby(&s) && s.halted, "the FIFO's words end in a halt: SBY %d", sp0256_sby(&s));
    sp0256_init(&s, rom);
    speak(&s, b, N, 37);
    CHECK(!memcmp(a, b, sizeof a), "37 at a time isn't all at once");
    // the ROM placed by sp0256_init_rom at $1000 is sp0256_init's
    sp0256_init_rom(&s, rom, 0x1000, sizeof rom);
    speak(&s, c, N, 500);
    CHECK(!memcmp(a, c, sizeof a), "init_rom at $1000 isn't init");
    // and elsewhere, the allophone finds zeros: an RTS with nothing on the
    // stack, so it halts at once, silent, and stands by again
    sp0256_init_rom(&s, rom, 0x0000, sizeof rom);
    speak(&s, c, 500, 500);
    int loud = 0;
    for (int i = 0; i < 500; i++) loud |= c[i];
    CHECK(!loud && sp0256_sby(&s) && sp0256_lrq(&s), "no ROM at $1000: loud %d SBY %d", loud, sp0256_sby(&s));

    if (fails) return 1;
    printf("sp0256: all passed\n");
    return 0;
}
