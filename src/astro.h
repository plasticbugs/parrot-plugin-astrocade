// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria, Mike Coates, Frank Palazzolo, Aaron Giles, Dirk Best
//
// astro.h -- the Bally Astrocade (Bally Professional Arcade) as MAME 0.288's
// astrocde driver runs it: src/mame/midway/astrohome.cpp, astrocde_v.cpp
// (the data chip: colours, the function generator, the interrupts) and
// src/devices/sound/astrocde.cpp (the I/O chip: the sound registers, the
// controllers, the keypad and the knobs). Portable C: the plugin, the Mac
// model (test/astro) and the armcount bench all build it.
//
// One machine, a frame at a time. A frame runs from the VBLANK's start
// (MAME's frame_done, where tools/mame-compare dumps) to the next, with the
// Z80 run to each line's timer at MAME's attosecond times, so its
// interrupts land on MAME's cycles.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define ASTRO_LINES 240         // MAME's visible lines (the screen's 262, less the VBLANK)
#define ASTRO_TOP   22          // the first line of the game's picture (VERT_OFFSET)
#define ASTRO_ROWS  102         // the picture's rows in low resolution: 2 lines each
#define ASTRO_WIDTH 160         // its pixels across, 4 a byte, 2 bits a pixel

// One line of the picture, as the beam drew it: what MAME's
// screen_update_astrocde() reads for the line, at the moment it reads it
typedef struct {
    uint8_t data[40];           // the screen RAM row (the border's byte where there is none)
    uint8_t colors[8];          // 0-3 right of the split, 4-7 left of it
    uint8_t split;              // the split's byte: bytes left of it take colours 4-7
    uint8_t bg;                 // the border's 2-bit pixels, as a byte (0x00, 0x55, 0xAA, 0xFF)
    uint8_t game;               // 1: a line of the picture; 0: border only
    uint8_t pad;
} astro_line_t;

typedef struct {
    uint8_t handle[4];          // the hand controllers: 01 up, 02 down, 04 left, 08 right, 10 the trigger
    uint8_t knob[4];            // their knobs, 0-255 (MAME starts them at 127)
    uint8_t keypad[4];          // the keypad's 4 columns, 6 rows each, a 1 bit pressed (KEYPAD0-3)
} astro_input_t;

typedef struct {
    // the data chip (astrocde_v.cpp)
    uint8_t colors[8], colorsplit, bgdata, vblank, video_mode;
    uint8_t fg_expand_color[2], fg_control, fg_expand_count, fg_rotate_count, fg_rotate_data[4];
    uint8_t fg_shift_prev, fg_intercept;
    uint8_t int_enable, int_vector, int_line, vfeedback, hfeedback;
    // the I/O chip's sound registers (astrocde.cpp: m_reg)
    uint8_t snd[8];
    astro_input_t in;
    uint32_t frames;            // frames run since power on
    astro_line_t line[ASTRO_LINES];   // the last frame's picture, a line at a time
} astro_t;

extern astro_t astro;
extern uint8_t astro_ram[0x1000];   // the screen RAM, $4000-$4FFF

// bios: the 8K system ROM ($0000-$1FFF). cart: the cartridge ($2000-$3FFF),
// up to 8K (a shorter one reads $FF past its end, as MAME's), or NULL for
// none: the built-in games. Both are kept by pointer; power on.
void astro_init(const uint8_t *bios, const uint8_t *cart, uint32_t cart_size);
// one frame: to the next VBLANK's start
void astro_frame(void);
// the Z80's cycles since power on (at a frame's end, after astro_frame)
uint64_t astro_cycles(void);
#define ASTRO_FRAME_CYCLES 29802    // a frame's whole cycles (29,802.49)

// The machine's colour (a colour register's byte) as MAME's palette makes it,
// 0xRRGGBB (astrocade_palette)
uint32_t astro_rgb(uint8_t colour);

// For the Mac model: every I/O write, with the Z80's cycle count inside
// it (MAME's tap time is that times the cycle's attoseconds).
#ifdef ASTRO_HOOKS
extern void (*astro_io_hook)(uint16_t port, uint8_t data, uint64_t cycle);
void astro_regs(uint16_t out[8]);   // PC SP AF BC DE HL IX IY
extern void (*astro_trace_hook)(void);  // before each instruction
#endif
#define ASTRO_CYCLE_AS 558730385769ull   // the Z80's cycle at 1,789,772 Hz, in attoseconds (MAME's)
