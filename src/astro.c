// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria, Mike Coates, Frank Palazzolo, Aaron Giles, Dirk Best
//
// astro.c -- the Bally Astrocade as MAME 0.288's astrocde driver runs it
// (astro.h says which files). The Z80 is the kit's lib/z80 (MAME 0.288's),
// included here as its README says, so every memory access inlines.
//
// Build this file with -O3 -fno-data-sections (CMakeLists.txt).
#include "astro.h"

#include <math.h>
#include <string.h>

#include "z80/z80.h"

// Strict C on Linux and Windows leaves M_PI out of math.h
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define ASTRO_HOT __attribute__((section(".time_critical.astro")))
#else
#define ASTRO_HOT
#endif

astro_t astro;
uint8_t astro_ram[0x1000];
static uint8_t cart_img[0x2000];        // $2000-$3FFF as the Z80 reads it
static const uint8_t zeros[256];        // an unmapped page reads 0 (MAME's unmap value)
#ifdef ASTRO_HOOKS
void (*astro_io_hook)(uint16_t port, uint8_t data, uint64_t cycle);
#endif

// ---- the timing (MAME's attoseconds) --------------------------------------
// The screen: 7,159,090 Hz (XTAL 14,318,181 / 2, as a whole number), 455
// pixels a line, 262 lines. The Z80: 1,789,772 Hz. MAME rounds each period
// down to a whole attosecond, so a frame is 29,802.49 cycles.
#define PIX_AS   139682557420ull
#define LINE_AS  (PIX_AS * 455)
#define FRAME_AS (LINE_AS * 262)
#define CYC_AS   ASTRO_CYCLE_AS
#define FRAME_Q  (FRAME_AS / CYC_AS)            // whole cycles in a frame
#define FRAME_R  (FRAME_AS % CYC_AS)            // and the attoseconds left

static uint64_t base_cycles;    // floor(frame start / cycle), the frame start being frames x FRAME_AS
static uint64_t base_rem;       // (frame start) mod cycle, in attoseconds
static bool irq_held;           // the IRQ line, held until the acknowledge (HOLD_LINE)
static uint8_t irq_vec;
static int64_t intoff_at;       // the interrupt_off timer, attoseconds from this frame's start (-1: none)

// run the Z80 to `off` attoseconds after this frame's start: the whole
// cycles before it, as MAME's scheduler does
static ASTRO_HOT void run_to(uint64_t off) {
    const uint64_t target = base_cycles + (base_rem + off) / CYC_AS;
    const uint64_t now = z80_total(0);
    if (target > now) z80_run(0, (int)(target - now));
}

// ---- the data chip's registers (video_register_w/_r) ----------------------
static void irq_clear(void) {
    irq_held = false;
    z80_set_irq(0, 0);
}

static void video_w(uint16_t offset, uint8_t data) {
    switch (offset & 0xff) {
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
        astro.colors[offset & 7] = data;
        break;
    case 0x08: astro.video_mode = data & 1; break;
    case 0x09:
        astro.colorsplit = (uint8_t)(2 * (data & 0x3f));
        astro.bgdata = (uint8_t)(((data & 0xc0) >> 6) * 0x55);
        break;
    case 0x0a: astro.vblank = data; break;
    case 0x0b: astro.colors[(offset >> 8) & 7] = data; break;        // the colour block transfer (OUTIR)
    case 0x0c:
        astro.fg_control = data;
        astro.fg_expand_count = 0;
        astro.fg_rotate_count = 0;
        astro.fg_shift_prev = 0;
        break;
    case 0x0d: astro.int_vector = data; irq_clear(); break;
    case 0x0e: astro.int_enable = data; irq_clear(); break;
    case 0x0f: astro.int_line = data; irq_clear(); break;
    }
}

static uint8_t video_r(uint16_t offset) {
    switch (offset & 0xff) {
    case 0x08: {
        const uint8_t r = astro.fg_intercept;
        astro.fg_intercept = 0;
        return r;
    }
    case 0x0e: return astro.vfeedback;
    case 0x0f: return astro.hfeedback;
    }
    return 0xff;
}

// ---- the function generator: writes to $0000-$0FFF land in the screen
// RAM at $4000, shifted, rotated, expanded, flopped, ORed or XORed
// (astrocade_funcgen_w)
static ASTRO_HOT void funcgen_w(uint16_t offset, uint8_t data) {
    if (astro.fg_control & 0x08) {              // expand
        astro.fg_expand_count ^= 1;
        data >>= 4 * astro.fg_expand_count;
        data = (uint8_t)((astro.fg_expand_color[(data >> 3) & 1] << 6) | (astro.fg_expand_color[(data >> 2) & 1] << 4) |
                         (astro.fg_expand_color[(data >> 1) & 1] << 2) | (astro.fg_expand_color[(data >> 0) & 1] << 0));
    }
    const uint8_t prev = astro.fg_shift_prev;
    astro.fg_shift_prev = data;
    if (astro.fg_control & 0x04) {              // rotate: 4 writes taken in, 4 written out
        if ((astro.fg_rotate_count & 4) == 0) {
            astro.fg_rotate_data[astro.fg_rotate_count++ & 3] = data;
            return;
        }
        const unsigned shift = 2u * (~astro.fg_rotate_count++ & 3u);
        data = (uint8_t)((((astro.fg_rotate_data[3] >> shift) & 3) << 6) | (((astro.fg_rotate_data[2] >> shift) & 3) << 4) |
                         (((astro.fg_rotate_data[1] >> shift) & 3) << 2) | (((astro.fg_rotate_data[0] >> shift) & 3) << 0));
    } else {                                    // shift, with the last byte's pixels coming in
        const unsigned shift = 2u * (astro.fg_control & 0x03);
        data = (uint8_t)((data >> shift) | (prev << (8 - shift)));
    }
    if (astro.fg_control & 0x40)                // flop: the 4 pixels mirrored
        data = (uint8_t)((data >> 6) | ((data >> 2) & 0x0c) | ((data << 2) & 0x30) | (data << 6));
    uint8_t *const p = &astro_ram[offset & 0x0fff];
    if (astro.fg_control & 0x30) {              // OR or XOR, with the intercepts
        const uint8_t old = *p;
        astro.fg_intercept &= 0x0f;
        if ((old & 0xc0) && (data & 0xc0)) astro.fg_intercept |= 0x11;
        if ((old & 0x30) && (data & 0x30)) astro.fg_intercept |= 0x22;
        if ((old & 0x0c) && (data & 0x0c)) astro.fg_intercept |= 0x44;
        if ((old & 0x03) && (data & 0x03)) astro.fg_intercept |= 0x88;
        if (astro.fg_control & 0x10) data |= old;
        else if (astro.fg_control & 0x20) data ^= old;
    }
    *p = data;
}

// ---- the I/O chip (astrocade_io_device::read/write) and inputs_r ----------
static uint8_t io_r(uint16_t port) {
    const uint8_t lo = (uint8_t)port;
    if (lo < 0x10) return video_r(port);
    if (lo < 0x20) {
        const uint8_t o = lo & 0x0f;
        if (o < 8) return (o & 4) ? astro.in.keypad[o & 3] : astro.in.handle[o & 3];
        if (o >= 0x0c) return astro.in.knob[o & 3];
        return 0xff;
    }
    return 0;                                   // unmapped
}

static void io_w(uint16_t port, uint8_t data) {
#ifdef ASTRO_HOOKS
    if (astro_io_hook) astro_io_hook(port, data, z80_total(0));
#endif
    const uint8_t lo = (uint8_t)port;
    if (lo < 0x10) video_w(port, data);
    else if (lo <= 0x18) {
        const unsigned o = lo - 0x10u;
        astro.snd[(o & 8) ? (port >> 8) & 7 : o & 7] = data;      // 18: the sound block transfer (OUTIR)
    } else if (lo == 0x19) {
        astro.fg_expand_color[0] = data & 0x03;
        astro.fg_expand_color[1] = (data >> 2) & 0x03;
    }
}

static uint8_t mem_r(uint16_t a) {
    (void)a;
    return 0;                                   // (every readable page is set)
}

static ASTRO_HOT void mem_w(uint16_t a, uint8_t d) {
    if (a < 0x1000) funcgen_w(a, d);            // $1000-$3FFF is ROM, $5000 up unmapped
}

// The IRQ's acknowledge: HOLD_LINE lets go, and the vector is the one held
static uint8_t irq_ack(void) {
    irq_held = false;
    z80_set_irq(0, 0);
    return irq_vec;
}

#define Z80_CPUS 1
#define Z80_RD(cpu, a) mem_r(a)
#define Z80_WR(cpu, a, d) mem_w(a, d)
#define Z80_IN(cpu, port) io_r(port)
#define Z80_OUT(cpu, port, d) io_w(port, d)
#define Z80_IRQ_VECTOR(cpu) irq_ack()
#ifdef ASTRO_HOOKS
void (*astro_trace_hook)(void);
#define Z80_TRACE(cpu) do { if (astro_trace_hook) astro_trace_hook(); } while (0)
#endif
#include "z80/z80.c"

// ---- the beam: a line drawn (screen_update_astrocde's reads for it) -------
static ASTRO_HOT void draw_line(int y) {
    astro_line_t *const l = &astro.line[y];
    int effy = y - ASTRO_TOP;
    if (effy < 0) effy += 262;
    memcpy(l->colors, astro.colors, 8);
    l->split = (uint8_t)(astro.colorsplit >> 1);
    l->bg = astro.bgdata;
    if (effy < astro.vblank) {
        const int xystep = 2 - astro.video_mode;
        const unsigned offset = (unsigned)((effy / xystep) * (80 / xystep));
        // (high resolution needs 16K of screen RAM; the console has 4K, and
        // a game that asks for it reads the 4K again)
        for (int i = 0; i < 40; i++) l->data[i] = astro_ram[(offset + (unsigned)i) & 0x0fff];
        l->game = 1;
    } else {
        memset(l->data, astro.bgdata, 40);
        l->game = 0;
    }
}

// a line's timer (scanline_callback): the line before it drawn, and the
// interrupt if it's this line's
static ASTRO_HOT void scanline(int s, uint64_t at) {
    if (s > 0 && s < ASTRO_LINES) draw_line(s - 1);   // (line 239 at the VBLANK, astro_frame)
    int aline = s - ASTRO_TOP;
    if (aline < 0) aline += 262;
    if (aline == astro.int_line && (astro.int_enable & 0x08)) {
        irq_vec = astro.int_vector;
        z80_set_irq(0, 1);
        if ((astro.int_enable & 0x04) == 0) {
            irq_held = true;                    // until acknowledged, or the VBLANK's end
            const uint64_t j = (uint64_t)((s + 262 - 240) % 262);      // this line, from the frame's start
            intoff_at = (int64_t)(j < 22 ? 22 * LINE_AS : FRAME_AS + 22 * LINE_AS);
        } else {
            intoff_at = (int64_t)(at + CYC_AS);   // for one cycle
        }
    }
}

// run to `off`, with the interrupt_off timer if it comes first
static ASTRO_HOT void run_events_to(uint64_t off) {
    if (intoff_at >= 0 && (uint64_t)intoff_at <= off) {
        run_to((uint64_t)intoff_at);
        intoff_at = -1;
        irq_clear();
    }
    run_to(off);
}

void ASTRO_HOT astro_frame(void) {
    const bool first = astro.frames == 0;
    for (int j = 0; j < 262; j++) {
        if (first && j < 23) continue;          // the line timer starts at line 1 (video_start)
        const uint64_t at = (uint64_t)j * LINE_AS;
        run_events_to(at);
        scanline((240 + j) % 262, at);
    }
    run_events_to(FRAME_AS);
    draw_line(ASTRO_LINES - 1);                 // the VBLANK's update (line 239)
    // the next frame
    if (intoff_at >= 0) intoff_at -= (int64_t)FRAME_AS;
    base_cycles += FRAME_Q;
    base_rem += FRAME_R;
    if (base_rem >= CYC_AS) {
        base_rem -= CYC_AS;
        base_cycles++;
    }
    astro.frames++;
}

uint64_t astro_cycles(void) {
    return z80_total(0);
}

void astro_init(const uint8_t *bios, const uint8_t *cart, uint32_t cart_size) {
    memset(&astro, 0, sizeof astro);
    memset(astro_ram, 0, sizeof astro_ram);
    astro.int_line = 0xff;
    astro.in.knob[0] = astro.in.knob[1] = 127;      // two hand controllers, their knobs where MAME starts them (3 and 4: none, 0)
    // $2000-$3FFF: the cartridge ($FF past its end), or the ROM region's zeros without one
    if (cart) {
        memset(cart_img, 0xff, sizeof cart_img);
        memcpy(cart_img, cart, cart_size < sizeof cart_img ? cart_size : sizeof cart_img);
    } else {
        memset(cart_img, 0, sizeof cart_img);
    }
    for (int p = 0; p < 256; p++) {
        z80_rd_page[0][p] = zeros;
        z80_wr_page[0][p] = NULL;
    }
    for (int p = 0x00; p < 0x20; p++) z80_rd_page[0][p] = bios + (p << 8);
    for (int p = 0x20; p < 0x40; p++) z80_rd_page[0][p] = cart_img + ((p - 0x20) << 8);
    for (int p = 0x40; p < 0x50; p++) z80_rd_page[0][p] = z80_wr_page[0][p] = astro_ram + ((p - 0x40) << 8);
    base_cycles = 0;
    base_rem = 0;
    irq_held = false;
    intoff_at = -1;
    z80_start(0);
    z80_reset(0);
}

uint32_t astro_rgb(uint8_t c) {
    // astrocade_palette(): pen 2c of its 512 (the colour's 5 bits, then its 3
    // bits of luminance times 2)
    const int color = c >> 3, luma = (c & 7) * 2;
    const double angle = (color / 32.0) * (2.0 * M_PI);
    const float ry = color ? (float)(0.75 * sin(angle)) : 0;
    const float by = color ? (float)(1.15 * cos(angle)) : 0;
    const float y = (float)(luma / 15.0);
    // (as MAME's expressions are, so the compiler can fuse them the same way)
    const float r_f = (ry + y) * 255;
    const float g_f = ((y - 0.299f * (ry + y) - 0.114f * (by + y)) / 0.587f) * 255;
    const float b_f = (by + y) * 255;
    int r = (int)r_f, g = (int)g_f, b = (int)b_f;
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return (uint32_t)(r << 16 | g << 8 | b);
}

#ifdef ASTRO_HOOKS
void astro_regs(uint16_t out[8]) {
    z80_regs_t r;
    z80_regs(0, &r);
    out[0] = r.pc; out[1] = r.sp; out[2] = r.af; out[3] = r.bc;
    out[4] = r.de; out[5] = r.hl; out[6] = r.ix; out[7] = r.iy;
}
#endif
