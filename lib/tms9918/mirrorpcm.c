// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart contributors
//
// mirrorpcm.c -- mirrorpcm.h. The registers follow mirror_frame's rules (the
// screen held off while a picture arrives, a moved table waited for); the
// video RAM goes in its order, as the fill between lib/arcade's samples.
// From the ADAM plugin's lists.c, which sent video RAM this way and left
// the registers for after the samples. mirror.c's small helpers are copied
// here, so mirror.c and the plugins built on it stay as they were.
#include "mirrorpcm.h"

#include <string.h>

#define CATCH_UP 1400                   // mirror.c's: bytes a list surely carries
#define REG_WAIT 4                      // and frames a base register waits for its table

static inline bool is_pending(const mirror_t *m, uint32_t blk) { return m->pending[blk >> 5] >> (blk & 31) & 1; }
static inline void clear_pending(mirror_t *m, uint32_t blk) { m->pending[blk >> 5] &= ~(1u << (blk & 31)); }

// where table r (2-6) is for the registers g, and its size (0: not used): mirror.c's
static void table(const uint8_t g[8], int r, uint32_t *base, uint32_t *size) {
    const bool text = g[1] & 0x10, multi = g[1] & 0x08, g2 = g[0] & 0x02;
    *base = 0;
    *size = 0;
    switch (r) {
    case 2: *base = (uint32_t)(g[2] & 0x0F) << 10; *size = text ? 960 : 768; break;
    case 3:
        if (g2) *base = (uint32_t)(g[3] & 0x80) << 6, *size = 0x1800;
        else if (!text && !multi) *base = (uint32_t)g[3] << 6, *size = 32;
        break;
    case 4:
        if (g2) *base = (uint32_t)(g[4] & 0x04) << 11, *size = 0x1800;
        else *base = (uint32_t)(g[4] & 7) << 11, *size = 0x800;
        break;
    case 5: *base = (uint32_t)(g[5] & 0x7F) << 7; *size = text ? 0 : 128; break;
    case 6: *base = (uint32_t)(g[6] & 7) << 11; *size = text ? 0 : 0x800; break;
    default: break;
    }
}

static bool region_pending(const mirror_t *m, uint32_t base, uint32_t size) {
    for (uint32_t blk = base >> 6; blk < (base + size + 63) >> 6 && blk < 256; blk++)
        if (is_pending(m, blk)) return true;
    return false;
}

// the bytes that differ in the blocks that may, counted; the blocks that
// don't, no longer pending
static uint32_t backlog(mirror_t *m, const uint8_t *vram) {
    uint32_t n = 0;
    for (uint32_t blk = 0; blk < 256; blk++) {
        if (!is_pending(m, blk)) continue;
        const uint8_t *w = vram + blk * 64, *c = m->vram + blk * 64;
        uint32_t d = 0;
        for (int i = 0; i < 64; i++) d += w[i] != c[i];
        if (!d) clear_pending(m, blk);
        n += d;
    }
    return n;
}

// ---- the video RAM between the samples ---------------------------------------------------
// The places to look, most visible first (mirror_frame's order): the sprite
// attributes, the names, the patterns, the colours, the sprite patterns,
// then the rest from the mirror's cursor round to it
#define RANGES 7
typedef struct {
    mirror_t *m;
    const uint8_t *vram;                // the machine's
    uint32_t from[RANGES], to[RANGES];
    int r;                              // the range being looked through
    uint32_t a;                         // and where in it
    uint32_t sent, resent;
} fill_t;

// the next byte that differs from the console's, or false if none
static bool next_diff(fill_t *f, uint32_t *at) {
    mirror_t *m = f->m;
    while (f->r < RANGES) {
        if (f->a < f->from[f->r] || f->a >= f->to[f->r]) {   // this range done (a run may have gone past its end)
            if (++f->r < RANGES) f->a = f->from[f->r];
            continue;
        }
        uint32_t a = f->a;
        const uint32_t blk = a >> 6;
        uint32_t end = (blk + 1) << 6;
        if (end > f->to[f->r]) end = f->to[f->r];
        if (is_pending(m, blk)) {
            while (a < end && f->vram[a] == m->vram[a]) a++;
            if (a < end) {
                f->a = a;
                *at = a;
                return true;
            }
            if (!memcmp(f->vram + blk * 64, m->vram + blk * 64, 64)) clear_pending(m, blk);
        }
        f->a = end;
    }
    return false;
}

static void fill(void *ctx, arc_list_t *l, uint32_t until) {
    fill_t *f = ctx;
    mirror_t *m = f->m;
    while (l->t + ARC_RUN_T + ARC_BYTE_T <= until) {
        uint32_t n = (until - l->t - ARC_RUN_T) / ARC_BYTE_T, a;
        if (n > 255) n = 255;
        // (a run that would pass the end of video RAM starts earlier instead:
        // one run fills the gap, to the cycle)
        if (next_diff(f, &a)) {
            if (a + n > 0x4000) a = 0x4000 - n;
            arc_list_run_bytes(l, (uint16_t)a, f->vram + a, (int)n);
            memcpy(m->vram + a, f->vram + a, n);
            f->a = a + n;
            f->sent += n;
        } else {                        // nothing differs: what the console has, sent again
            a = m->refresh;
            if (a + n > 0x4000) a = 0x4000 - n;
            arc_list_run_bytes(l, (uint16_t)a, m->vram + a, (int)n);
            m->refresh = (uint16_t)((a + n) & 0x3FFF);
            f->resent += n;
        }
    }
}

size_t mirror_pcm_list(mirror_t *m, tms_t *t, const arc_pcm_t *p, uint8_t list[MIRROR_LIST_MAX]) {
    uint32_t dirty[8] = {0};
    tms_take_dirty(t, dirty);
    for (int i = 0; i < 8; i++) m->pending[i] |= dirty[i];
    if (m->sat_on) {                    // sprites that took turns: the machine's table goes back
        m->pending[m->sat_base >> 11] |= 3u << (m->sat_base >> 6 & 31);
        m->sat_on = false;
    }
    const uint32_t behind = backlog(m, t->vram);

    // the registers the console should have, as mirror_frame has them
    const uint8_t *r = t->reg;
    uint8_t want[8] = {(uint8_t)(r[0] & 0x02), (uint8_t)((r[1] & 0x5B) | 0xA0), (uint8_t)(r[2] & 0x0F), r[3],
                       (uint8_t)(r[4] & 0x07), (uint8_t)(r[5] & 0x7F), (uint8_t)(r[6] & 0x07), r[7]};
    const bool on = r[1] & 0x40;
    if (!on || t->blanked) m->was_off = true;
    t->blanked = false;
    bool hold = false;
    if (!on) {
        m->held = 0;
    } else if (m->was_off) {
        if (behind > CATCH_UP && m->held < MIRROR_HOLD_FRAMES) {
            hold = true;
            m->held++;
        } else {
            m->was_off = false;
            m->held = 0;
        }
    }
    if (hold) want[1] &= (uint8_t)~0x40;
    for (int k = 2; k <= 6; k++) {
        if (want[k] == m->reg[k] || hold || !(want[1] & 0x40)) {
            m->reg_wait[k] = 0;
            continue;
        }
        uint32_t base, size;
        table(want, k, &base, &size);
        if (size && region_pending(m, base, size) && m->reg_wait[k] < REG_WAIT) {
            m->reg_wait[k]++;
            want[k] = m->reg[k];
        } else {
            m->reg_wait[k] = 0;
        }
    }
    // R1 first, then the others in order, MIRROR_PCM_REGS at most (the rest
    // go with the next list); none changed: one sent again, in turn (the heal)
    static const uint8_t RORDER[8] = {1, 0, 2, 3, 4, 5, 6, 7};
    uint8_t regs[2 * MIRROR_PCM_REGS];
    int nr = 0;
    for (int i = 0; i < 8 && nr < MIRROR_PCM_REGS; i++) {
        const int k = RORDER[i];
        if (want[k] == m->reg[k]) continue;
        regs[2 * nr] = (uint8_t)k;
        regs[2 * nr + 1] = want[k];
        m->reg[k] = want[k];
        nr++;
    }
    if (!nr) {
        const int k = m->refresh_reg;
        m->refresh_reg = (uint8_t)((k + 1) & 7);
        regs[0] = (uint8_t)k;
        regs[1] = m->reg[k];
        nr = 1;
    }

    // the video RAM, between the samples
    fill_t f = {.m = m, .vram = t->vram};
    static const int ORDER[5] = {5, 2, 4, 3, 6};
    for (int i = 0; i < 5; i++) {
        uint32_t base, size;
        table(t->reg, ORDER[i], &base, &size);
        f.from[i] = base;
        f.to[i] = base + size < 0x4000 ? base + size : 0x4000;
    }
    f.from[5] = (m->cursor & 255) * 64, f.to[5] = 0x4000;
    f.from[6] = 0, f.to[6] = (m->cursor & 255) * 64;
    f.a = f.from[0];
    const size_t n = arc_pcm_list_regs(list, p, regs, nr, fill, &f);
    if (f.r >= 5 && f.r < RANGES) m->cursor = (f.a >> 6) & 255;   // the rest goes on from here

    m->bytes = f.sent;
    m->resent = f.resent;
    m->backlog = backlog(m, t->vram);
    if (m->backlog > m->max_backlog) m->max_backlog = m->backlog;
    if (m->backlog) m->frames_behind++;
    return n;
}
