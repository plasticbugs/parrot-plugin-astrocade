// lib/cp1610/test.c -- a smoke test of the CP1610 core: a small hand-made
// program (no ROM bytes from anywhere) with a loop, SDBD, a JSR, an
// external branch and interrupts, run in one slice and in slices of every
// size up to 40, with and without an abort in a write handler, which must
// give the same writes at the same cycles and the same registers. Exits 1
// on a failure. Build and run (README.md):
//   cc -std=c11 -O1 -Wall -Wextra -Ilib lib/cp1610/test.c -o /tmp/cp1610test && /tmp/cp1610test
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint16_t mem[0x10000];
static char evlog[16384];
static size_t evlen;
static int fails, abort_on_irq, traced;
static long base;                       // the cycles before this timeslice
static uint16_t iab_next;

#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void board_write(uint16_t a, uint16_t d);
static uint16_t board_read(uint16_t a) { return mem[a]; }
static uint16_t board_iab(void) {
    const uint16_t v = iab_next;
    iab_next = 0x1050;                  // the reset goes to $1000, interrupts to $1050
    return v;
}

#define CP1610_READ(a) board_read((uint16_t)(a))
#define CP1610_WRITE(a, d) board_write((uint16_t)(a), (uint16_t)(d))
#define CP1610_IAB() board_iab()
#define CP1610_BEXT(e) ((e) == 3)       // external condition 3 true, the rest false
#define CP1610_TRACE() (traced++)
#include "cp1610/cp1610.c"

static void board_write(uint16_t a, uint16_t d) {
    mem[a] = d;
    const long t = base + cp1610_done();
    if (evlen < sizeof evlog - 32) evlen += (size_t)snprintf(evlog + evlen, sizeof evlog - evlen, "%04X=%04X@%ld ", a, d, t);
    if (a == 0x300) {                   // raise INTRM (an MVO: taken after the next instruction)
        cp1610_set_intrm(1);
        if (abort_on_irq) cp1610_abort();
    }
    if (a == 0x301) cp1610_set_intrm(0);   // the handler's acknowledge
}

static const uint16_t prog[][2] = {
    // address, word
    {0x1000, 0x2BE}, {0x1001, 0x02F0},  // MVII #$2F0, R6         the stack
    {0x1002, 0x2B8}, {0x1003, 0x0000},  // MVII #0, R0
    {0x1004, 0x2B9}, {0x1005, 0x000A},  // MVII #10, R1
    {0x1006, 0x0C8},                    // ADDR R1, R0            loop: R0 += R1
    {0x1007, 0x011},                    // DECR R1
    {0x1008, 0x22C}, {0x1009, 0x0003},  // BNEQ $1006
    {0x100A, 0x240}, {0x100B, 0x0200},  // MVO R0, $200           55
    {0x100C, 0x002},                    // EIS
    {0x100D, 0x2BA}, {0x100E, 0x1234},  // MVII #$1234, R2
    {0x100F, 0x001}, {0x1010, 0x2BB},   // SDBD MVII ..., R3      two bytes, low first
    {0x1011, 0x0034}, {0x1012, 0x0012},
    {0x1013, 0x243}, {0x1014, 0x0201},  // MVO R3, $201           $1234
    {0x1015, 0x004}, {0x1016, 0x110}, {0x1017, 0x040},   // JSR R5, $1040
    {0x1018, 0x213}, {0x1019, 0x0002},  // BEXT 3, $101C          taken: the MVO below skipped
    {0x101A, 0x240}, {0x101B, 0x0203},  // MVO R0, $203
    {0x101C, 0x00A},                    // INCR R2                loop
    {0x101D, 0x240}, {0x101E, 0x0300},  // MVO R0, $300           raises INTRM
    {0x101F, 0x220}, {0x1020, 0x0004},  // B $101C                the interrupt is taken after it
    {0x1040, 0x2BC}, {0x1041, 0x5555},  // MVII #$5555, R4        the subroutine
    {0x1042, 0x244}, {0x1043, 0x0202},  // MVO R4, $202
    {0x1044, 0x0AF},                    // JR R5 (MOVR R5, R7)
    {0x1050, 0x241}, {0x1051, 0x0301},  // MVO R1, $301           the interrupt: acknowledge
    {0x1052, 0x2B7},                    // PULR R7                and return
};

// power on, then `total` cycles in slices of `slice` (0: one slice)
static void run(long total, int slice) {
    memset(mem, 0, sizeof mem);
    for (size_t i = 0; i < sizeof prog / sizeof prog[0]; i++) mem[prog[i][0]] = prog[i][1];
    evlen = 0;
    evlog[0] = 0;
    base = 0;
    traced = 0;
    iab_next = 0x1000;
    cp1610_init();
    cp1610_reset();
    while (base < total) {
        const long left = total - base;
        base += cp1610_run((int)(slice && slice < left ? slice : left));
    }
}

int main(void) {
    const long total = 3000;
    run(total, 0);
    char want[sizeof evlog];
    memcpy(want, evlog, evlen + 1);
    const cp1610_t regs = cp1610;
    const long end = base;
    const int instructions = traced;

    // the program's results
    CHECK(mem[0x200] == 55 && mem[0x201] == 0x1234 && mem[0x202] == 0x5555 && mem[0x203] == 0,
          "results %04X %04X %04X %04X", mem[0x200], mem[0x201], mem[0x202], mem[0x203]);
    // MAME's cycles: three MVII (8), ten ADDR and DECR (6), nine BNEQ taken (9), one not (7)
    CHECK(strncmp(want, "0200=0037@232 ", 14) == 0, "first write: %.20s", want);
    // the interrupt waits for the B after the MVO, so $101C is pushed, not $101F
    CHECK(strstr(want, "02F0=101C@") != NULL && strstr(want, "02F0=101F@") == NULL, "the interrupt's return: %s", want);
    CHECK(regs.r[6] == 0x2F0 && regs.intr_enabled, "R6 %04X, interrupts %d", regs.r[6], regs.intr_enabled);
    int irqs = 0;
    for (const char *p = want; (p = strstr(p, "0301=")) != NULL; p++) irqs++;
    CHECK(irqs > 30, "%d interrupts", irqs);
    printf("cp1610: %d instructions, %d interrupts, %ld cycles\n", instructions, irqs, end);

    // the same in slices of every size up to 40, and with an abort at each raise
    for (abort_on_irq = 0; abort_on_irq < 2; abort_on_irq++) {
        for (int slice = abort_on_irq ? 0 : 1; slice <= 40; slice++) {
            run(total, slice);
            CHECK(evlen == strlen(want) && !memcmp(evlog, want, evlen), "slice %d abort %d: writes differ", slice, abort_on_irq);
            CHECK(!memcmp(cp1610.r, regs.r, sizeof regs.r) && cp1610.flags == regs.flags && base == end && traced == instructions,
                  "slice %d abort %d: registers, cycles %ld or instructions %d differ", slice, abort_on_irq, base, traced);
        }
    }

    // the INTR line (non-maskable): taken even with interrupts off
    run(40, 0);                         // three MVII and the loop's start, interrupts off
    cp1610_set_intr(1);
    base += cp1610_run(1);
    CHECK(cp1610.r[7] == 0x1050 && mem[0x2F0] != 0, "INTR not taken: PC %04X", cp1610.r[7]);

    if (fails) return 1;
    printf("cp1610: all passed\n");
    return 0;
}
