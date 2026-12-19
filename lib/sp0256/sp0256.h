// license:BSD-3-Clause
// copyright-holders:Joseph Zbiciak,Tim Lindner
//
// lib/sp0256/sp0256.h -- the General Instrument SP0256 speech chip as MAME
// 0.288 makes its samples (sp0256.c, README.md): the allophone port (ALD,
// LRQ, SBY), the SPB640 FIFO's port (the Intellivoice's), and the samples
// at the chip's clock / 336 (9,285 a second at 3.12 MHz, as MAME rounds it).
#pragma once
#include <stdint.h>

typedef struct {
    int rpt, cnt;                   // Repeat counter, Period down-counter.
    uint32_t per, rng;              // Period, Amplitude, Random Number Generator
    int amp;
    int16_t f_coef[6];              // F0 through F5.
    int16_t b_coef[6];              // B0 through B5.
    int16_t z_data[6][2];           // Time-delay data for the filter stages.
    uint8_t r[16];                  // The encoded register set.
    int interp;
} lpc12_t;

typedef struct {
    const uint8_t *rom;             // the ROM, rom_len bytes at rom_at in the chip's 64K (MAME's region)
    uint32_t rom_at, rom_len;
    int sby;                        // the SBY line: 1 standing by (MAME's m_sby_line)
    int silent;                     // Flag: SP0256 is silent.
    lpc12_t filt;                   // 12-pole filter
    int lrq;                        // the LRQ line: 1, an allophone is taken (MAME's m_lrq)
    int ald;                        // Address LoaD.
    int pc;                         // Microcontroller's PC value.
    int stack;                      // Microcontroller's PC stack.
    int fifo_sel;                   // True when executing from FIFO.
    int halted;                     // True when CPU is halted.
    uint32_t mode;                  // Mode register.
    uint32_t page;                  // Page set by SETPAGE
    uint32_t fifo_head, fifo_tail, fifo_bitp;
    uint16_t fifo[64];              // the SPB640's 10-bit words
} sp0256_t;

#define SP0256_DIVIDER 336                              // MAME's CLOCK_DIVIDER (7 x 6 x 8)
#define SP0256_RATE(clock) ((clock) / SP0256_DIVIDER)   // samples a second, as MAME's stream has it

// power on, the chip's own 2K ROM at $1000 (where every board MAME has puts
// it: the AL2's, the Intellivoice's 012), then MAME's reset. rom NULL: none
void sp0256_init(sp0256_t *s, const uint8_t *rom);
// the same, with len bytes of ROM at `at` in the chip's 64K instead
void sp0256_init_rom(sp0256_t *s, const uint8_t *rom, uint32_t at, uint32_t len);
void sp0256_reset(sp0256_t *s);                     // MAME's device_reset (the ROM kept)
void sp0256_ald(sp0256_t *s, uint8_t data);         // an allophone (ald_w): dropped while LRQ is 0
int sp0256_lrq(const sp0256_t *s);                  // lrq_r: 1, it takes one now
int sp0256_sby(const sp0256_t *s);                  // sby_r: 1, standing by (done talking)
uint16_t sp0256_spb640_r(const sp0256_t *s, unsigned offset);   // the SPB640's two words
void sp0256_spb640_w(sp0256_t *s, unsigned offset, uint16_t data);
void sp0256_render(sp0256_t *s, int16_t *out, int n);           // the next n samples (MAME's stream)
