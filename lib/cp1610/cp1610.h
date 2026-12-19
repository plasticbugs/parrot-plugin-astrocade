// license:BSD-3-Clause
// copyright-holders:Frank Palazzolo
//
// cp1610.h -- the General Instrument CP1610, the Intellivision's CPU, as
// MAME 0.288 runs it (src/devices/cpu/cp1610/cp1610.cpp), in C: the same
// instructions, cycle counts and interrupt checks. README.md says where it
// came from and how it was proven; cp1610.c has the license's line.
//
// The instructions are a template, cp1610.c: the board's .c file says how
// the CPU reaches its memory and includes it (cp1610.c has the list):
//
//   #define CP1610_READ(a)      board_read(a)        // a 16-bit word
//   #define CP1610_WRITE(a, d)  board_write(a, d)
//   #define CP1610_IAB()        board_iab()          // the reset and interrupt vector
//   #include "cp1610/cp1610.c"
//
// There's one CP1610, `cp1610`: no machine has two. It runs with lib/sched's
// CPU interface (lib/sched/sched.h): run a timeslice, abort it, the cycles
// done, and the INTRM line.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t r[8];              // R0-R7 (R6 the stack, R7 the PC)
    uint8_t flags;              // S 0x80, Z 0x40, OV 0x20, C 0x10
    bool intr_enabled;
    bool reset_pending, intr_pending, intrm_pending;
    bool mask_interrupts;
    int intr_state, intrm_state;
    int icount;                 // cycles left in the timeslice
    int running;                // the timeslice's cycles, less what an abort took back
} cp1610_t;

extern cp1610_t cp1610;

void cp1610_init(void);                 // device_start: registers and flags 0
void cp1610_reset(void);                // device_reset: the reset vector is fetched at the next run
int cp1610_run(int cycles);             // a timeslice: returns the cycles run
void cp1610_abort(void);                // abort_timeslice
int cp1610_done(void);                  // the cycles run so far in this timeslice
void cp1610_adjust_icount(int delta);
void cp1610_set_intrm(int state);       // the INTRM line: 1 asserted, 0 clear
void cp1610_set_intr(int state);        // the INTR line (NMI)
