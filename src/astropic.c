// SPDX-License-Identifier: MIT
// astropic.c -- the Astrocade's picture on the console (astropic.h).
//
// The Astrocade's picture is 160 x 102 in low resolution: 4 pixels a byte,
// each 2 bits, each row two TV lines. A pixel's 2 bits pick one of four
// colours from 256 (32 hues, 8 brightnesses), and the line has two sets
// of four: bytes left of the colour split take colours 4-7, the rest 0-3.
// The border (all round) is one 2-bit value through the same sets. The
// game sets how many lines the picture has (its VBLANK register): 191 in
// most games, 204 at the most; below that is border.
//
// The console's is 256 x 192, each 8-pixel row of an 8 x 8 cell in two of
// 15 colours (lib/nescv does that part). Here:
//  - across: the 160 pixels at 240, from x 8: each pair of pixels becomes
//    three, the first of the two twice (the Intellivision's way in the
//    kit). The border's colours fill x 0-7 (the left set's) and 248-255
//    (the set at the right border), as the Astrocade's left and right
//    borders show them.
//  - down: the game's lines one for one, from the top of its picture.
//    A picture over 192 lines (VBLANK 193-204) shows some rows a line
//    instead of two, spread evenly down it: a 204-line picture loses 12
//    of its 204 lines and no row.
//  - colours: each Astrocade colour as its nearest console colour
//    (colours.h, CIE76). Two different colours of a set that came to the
//    same console colour would make what the game draws in one vanish
//    into the other, so a set's colours are kept apart: the surest colour
//    first, each takes its nearest that no colour of its own set has
//    taken (a colour in both sets is the same colour in both).
#include "astropic.h"

#include <string.h>

#include "colours.h"

static uint8_t line_of[192];    // the game's line (from its picture's top) for each console line
static int lines_for = -1;      // the VBLANK it was made for
static int squashed;

static void make_lines(int vblank) {
    int lines = vblank > 2 * ASTRO_ROWS ? 2 * ASTRO_ROWS : vblank;
    lines_for = vblank;
    if (lines <= 192) {
        for (int t = 0; t < 192; t++) line_of[t] = (uint8_t)t;
        squashed = 0;
        return;
    }
    const int rows = lines / 2, drop = lines - 192;        // whole rows; rows shown a line
    int t = 0;
    for (int r = 0; r < (lines + 1) / 2 && t < 192; r++) {
        // a row is single where the count of singles so far steps up (from the row's middle)
        const bool single = r < rows && (2 * r * drop + 2 * drop + rows) / (2 * rows) != (2 * r * drop + rows) / (2 * rows);
        line_of[t++] = (uint8_t)(2 * r);
        if (!single && t < 192 && 2 * r + 1 < lines) line_of[t++] = (uint8_t)(2 * r + 1);
    }
    while (t < 192) line_of[t] = line_of[t - 1], t++;
    squashed = drop;
}

int astropic_squashed(void) {
    return squashed;
}

void astropic_init(void) {
    lines_for = -1;
    make_lines(191);
}

// ---- a line's two sets as console colours ---------------------------------
typedef struct {
    uint8_t colors[8], split, bg, game;
} key_t_;
static key_t_ last_key;
static bool have_last;
static uint8_t last_set[8];     // 0-3 right of the split, 4-7 left: console colours

static void sets_of(const astro_line_t *l, uint8_t set[8]) {
    key_t_ k;
    memcpy(k.colors, l->colors, 8);
    k.split = l->split;
    k.bg = l->bg & 3;
    k.game = l->game;
    if (have_last && !memcmp(&k, &last_key, sizeof k)) {
        memcpy(set, last_set, 8);
        return;
    }
    // which of the 8 can be seen: a set's 4 where game pixels use it, else
    // only the border's
    uint8_t seen = 0;
    const bool left_game = l->game && l->split > 0, right_game = l->game && l->split < 40;
    seen |= left_game ? 0xF0 : (uint8_t)(0x10 << k.bg);
    seen |= right_game ? 0x0F : (uint8_t)(0x01 << k.bg);
    // the distinct colours seen, each with the sets it's in (bit 0 right, bit 1 left)
    uint8_t col[8], in[8], tms[8];
    int n = 0;
    for (int i = 0; i < 8; i++) {
        if (!(seen >> i & 1)) continue;
        const uint8_t c = l->colors[i], s = i < 4 ? 1 : 2;
        int j = 0;
        while (j < n && col[j] != c) j++;
        if (j == n) col[n] = c, in[n] = 0, n++;
        in[j] |= s;
    }
    // surest first: each takes its nearest console colour that no colour
    // sharing a set with it has
    bool done[8] = {false};
    for (int round = 0; round < n; round++) {
        int best = -1;
        for (int j = 0; j < n; j++)
            if (!done[j] && (best < 0 || astro_tms_far[col[j]][0] < astro_tms_far[col[best]][0])) best = j;
        const uint8_t c = col[best];
        uint8_t pick = astro_tms[c][0];
        for (int k2 = 0; k2 < 4; k2++) {
            const uint8_t t = astro_tms[c][k2];
            bool clash = false;
            for (int j = 0; j < n && !clash; j++) clash = done[j] && (in[j] & in[best]) && tms[j] == t;
            if (!clash) {
                pick = t;
                break;
            }
        }
        tms[best] = pick;
        done[best] = true;
    }
    for (int i = 0; i < 8; i++) {
        const uint8_t c = l->colors[i];
        uint8_t t = astro_tms[c][0];
        for (int j = 0; j < n; j++)
            if (col[j] == c) t = tms[j];
        set[i] = t;
    }
    last_key = k;
    have_last = true;
    memcpy(last_set, set, 8);
}

void astropic_band(int r, uint8_t *px) {
    if (astro.vblank != lines_for) make_lines(astro.vblank);
    for (int y = 0; y < 8; y++) {
        const astro_line_t *l = &astro.line[ASTRO_TOP + line_of[8 * r + y]];
        uint8_t *d = px + y * ASTROPIC_W;
        uint8_t set[8];
        sets_of(l, set);
        const uint8_t bg = l->bg & 3;
        memset(d, set[4 + bg], 8);
        memset(d + 248, set[(l->split > 40 ? 4 : 0) + bg], 8);
        uint8_t *o = d + 8;
        for (int b = 0; b < 40; b++, o += 6) {
            const uint8_t *s = b < l->split ? set + 4 : set;
            const uint8_t v = l->data[b];
            const uint8_t p0 = s[v >> 6], p1 = s[(v >> 4) & 3], p2 = s[(v >> 2) & 3], p3 = s[v & 3];
            o[0] = p0;
            o[1] = p0;
            o[2] = p1;
            o[3] = p2;
            o[4] = p2;
            o[5] = p3;
        }
    }
}

uint8_t astropic_backdrop(void) {
    const astro_line_t *l = &astro.line[ASTRO_TOP - 1];     // the border's line above the picture
    uint8_t set[8];
    sets_of(l, set);
    return set[(20 < l->split ? 4 : 0) + (l->bg & 3)];
}
