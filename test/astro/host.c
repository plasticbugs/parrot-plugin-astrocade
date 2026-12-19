// SPDX-License-Identifier: MIT
// test/astro/host.c -- the Astrocade machine (src/astro.c) on the Mac, writing
// the records tools/mame-compare/mame-dump.sh writes from MAME with
// test/astro/astrocde.desc: the dump, the pictures and the I/O writes.
//
//   cc ... -DASTRO_HOOKS src/astro.c test/astro/host.c   (test/astro/compare.sh builds it)
//   astro_host -bios astro.bin [-cart game.bin] -frames N [-script FILE]
//              -dump out.dump [-pix out.pix -pixevery N] [-taps out.taps]
//              [-palette FILE]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "astro.h"
#include "mame_compare.h"

static uint8_t *load(const char *path, uint32_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc((size_t)n + 1);
    if (!p || fread(p, 1, (size_t)n, f) != (size_t)n) { perror(path); exit(1); }
    fclose(f);
    *size = (uint32_t)n;
    return p;
}

static FILE *taps, *trace;
static void trace_hook(void) {
    uint16_t r[8];
    astro_regs(r);
    fprintf(trace, "SP=%04X AF=%04X BC=%04X DE=%04X HL=%04X IX=%04X IY=%04X %04X\n", r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[0]);
}
static uint32_t frames_done;
static void io_hook(uint16_t port, uint8_t data, uint64_t cycle) {
    // MAME's time inside the write: the cycles run, in attoseconds
    const unsigned __int128 t = (unsigned __int128)cycle * ASTRO_CYCLE_AS;
    const uint64_t s = (uint64_t)(t / 1000000000000000000ull), as = (uint64_t)(t % 1000000000000000000ull);
    mc_tap(taps, "io", frames_done, port, data, (uint32_t)s, (int64_t)as);
}

// MAME's screen: 352 x 240, each byte's 4 pixels twice across
static void render(const astro_line_t *lines, uint32_t *rgb) {
    for (int y = 0; y < ASTRO_LINES; y++) {
        const astro_line_t *l = &lines[y];
        uint32_t *d = rgb + y * 352;
        for (int i = 0; i < 44; i++) {
            const int effx = 2 * i - 4;
            const uint8_t *base = &l->colors[effx < 2 * l->split ? 4 : 0];
            uint8_t data = effx >= 0 && effx < 80 ? l->data[effx / 2] : l->bg;
            for (int k = 0; k < 4; k++) {
                const uint32_t c = astro_rgb(base[data >> 6]);
                *d++ = c;
                *d++ = c;
                data = (uint8_t)(data << 2);
            }
        }
    }
}

int main(int argc, char **argv) {
    const char *bios_path = NULL, *cart_path = NULL, *script_path = NULL, *dump_path = NULL, *pix_path = NULL;
    const char *taps_path = NULL, *pal_path = NULL, *trace_path = NULL;
    unsigned trace_from = 0, trace_to = 0;
    unsigned frames = 600, pixevery = 0;
    for (int i = 1; i < argc; i += 2) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!v) { fprintf(stderr, "astro_host: %s needs a value\n", a); return 2; }
        if (!strcmp(a, "-bios")) bios_path = v;
        else if (!strcmp(a, "-cart")) cart_path = v;
        else if (!strcmp(a, "-frames")) frames = (unsigned)atoi(v);
        else if (!strcmp(a, "-script")) script_path = v;
        else if (!strcmp(a, "-dump")) dump_path = v;
        else if (!strcmp(a, "-pix")) pix_path = v;
        else if (!strcmp(a, "-pixevery")) pixevery = (unsigned)atoi(v);
        else if (!strcmp(a, "-taps")) taps_path = v;
        else if (!strcmp(a, "-palette")) pal_path = v;
        else if (!strcmp(a, "-trace")) trace_path = v;               // each instruction's registers, as mame-trace.sh's
        else if (!strcmp(a, "-tracefrom")) trace_from = (unsigned)atoi(v);   // from frame F's end
        else if (!strcmp(a, "-traceto")) trace_to = (unsigned)atoi(v);       // to frame N's
        else { fprintf(stderr, "astro_host: what is %s?\n", a); return 2; }
    }
    if (!bios_path) { fprintf(stderr, "astro_host: -bios FILE\n"); return 2; }
    if (pal_path) {     // MAME's palette, dumped by a Lua script: "pen RRGGBB" lines
        FILE *f = fopen(pal_path, "r");
        if (!f) { perror(pal_path); return 1; }
        unsigned pen, rgb, bad = 0, n = 0;
        while (fscanf(f, "%u %x", &pen, &rgb) == 2)
            if (!(pen & 1)) {
                n++;
                if (astro_rgb((uint8_t)(pen >> 1)) != rgb) {
                    if (bad++ < 5) printf("pen %u: %06X, MAME %06X\n", pen, astro_rgb((uint8_t)(pen >> 1)), rgb);
                }
            }
        fclose(f);
        printf("palette: %u of %u colours as MAME's\n", n - bad, n);
        return bad ? 1 : 0;
    }
    uint32_t bios_size, cart_size = 0;
    const uint8_t *bios = load(bios_path, &bios_size);
    const uint8_t *cart = cart_path ? load(cart_path, &cart_size) : NULL;
    if (bios_size != 8192) { fprintf(stderr, "astro_host: the BIOS is %u bytes, not 8192\n", bios_size); return 1; }
    mc_script_t s;
    if (mc_script_load(script_path, &s) != 0) { perror(script_path); return 1; }
    FILE *dump = dump_path ? fopen(dump_path, "wb") : NULL;
    FILE *pix = pix_path ? fopen(pix_path, "wb") : NULL;
    taps = taps_path ? fopen(taps_path, "w") : NULL;
    if ((dump_path && !dump) || (pix_path && !pix) || (taps_path && !taps)) { perror("astro_host"); return 1; }
    if (pix) mc_pix_rot(pix_path, 0, 0, 0);
    if (taps) astro_io_hook = io_hook;

    astro_init(bios, cart, cart_size);
    static astro_line_t before[ASTRO_LINES];        // the frame before's picture (what MAME's pixels() gives)
    static uint32_t rgb[352 * 240];
    trace = trace_path ? fopen(trace_path, "w") : NULL;
    if (trace && trace_from == 0) astro_trace_hook = trace_hook;
    for (unsigned n = 1; n <= frames; n++) {
        frames_done = n - 1;
        astro_frame();
        if (pix && pixevery && n % pixevery == 0) {
            render(before, rgb);
            mc_pix(pix, n, 352, 240, rgb);
        }
        memcpy(before, astro.line, sizeof before);
        if (trace) {
            if (n >= trace_from && n <= trace_to) fprintf(trace, "-- frame %u\n", n);
            astro_trace_hook = n >= trace_from && n < trace_to ? trace_hook : NULL;
        }
        for (int i = 0; i < s.n; i++) {
            if (s.ev[i].frame != n) continue;
            const char *nm = s.ev[i].name;
            const unsigned v = s.ev[i].value;
            if (!strcmp(nm, "p1")) astro.in.handle[0] = (uint8_t)mc_apply(astro.in.handle[0], 0x1f, v);
            else if (!strcmp(nm, "p2")) astro.in.handle[1] = (uint8_t)mc_apply(astro.in.handle[1], 0x1f, v);
            else if (!strcmp(nm, "knob1")) astro.in.knob[0] = (uint8_t)v;
            else if (!strcmp(nm, "knob2")) astro.in.knob[1] = (uint8_t)v;
            else if (!strncmp(nm, "kp", 2) && nm[2] >= '0' && nm[2] <= '3' && !nm[3])
                astro.in.keypad[nm[2] - '0'] = (uint8_t)mc_apply(astro.in.keypad[nm[2] - '0'], 0x3f, v);
            else { fprintf(stderr, "astro_host: no input %s\n", nm); return 1; }
        }
        if (dump) {
            mc_begin(dump, "ASFR", n);
            mc_bytes(dump, astro_ram, sizeof astro_ram);
            mc_bytes(dump, astro.colors, 8);
            mc_u8(dump, astro.colorsplit);
            mc_u8(dump, astro.bgdata);
            mc_u8(dump, astro.vblank);
            mc_u8(dump, astro.video_mode);
            mc_u8(dump, astro.int_enable);
            mc_u8(dump, astro.int_vector);
            mc_u8(dump, astro.int_line);
            uint16_t r[8];
            astro_regs(r);
            for (int i = 0; i < 8; i++) mc_u16(dump, r[i]);
        }
    }
    if (dump) fclose(dump);
    if (pix) fclose(pix);
    if (taps) fclose(taps);
    mc_script_free(&s);
    return 0;
}
