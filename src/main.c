// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// Astrocade: the Bally Astrocade (Bally Professional Arcade) on the
// ColecoVision: its cartridges and its four built-in games.
//
// The machine is MAME 0.288's astrocde driver, ported to C (astro.c, on
// the kit's lib/z80): a frame of it each TV frame. Its picture goes to the
// console through lib/nescv (astropic.c lays it out), its sound to the
// SN76489 (astrosnd.c), and the console's controllers, USB pads, a mouse
// and a keyboard are its hand controllers and keypad (inputs(), below;
// README.md has the table).
//
// The cartridge is the file the menu opened (.bin, or a .zip with one in
// it); with none, the Astrocade's own built-in games. The BIOS is the
// 8K astro.bin, in /BIOS (NEEDS in CMakeLists.txt).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "astro.h"
#include "astropic.h"
#include "astrosnd.h"
#include "cvdiag.h"
#include "cvframes.h"
#include "cvinput.h"            // cvin_decode_key
#include "cvplayers.h"
#include "cvsd.h"
#include "cvusb.h"
#include "dial/dial.h"
#include "font8.h"
#include "gbkernel.h"
#include "handoff.h"
#include "nescv/nescv.h"
#include "swzip.h"

#define NAME "Astrocade"

// ---- the files --------------------------------------------------------------------------
static fs_t fs;                 // (static: the file system's structures are big)
static fs_file_t file;
static bool mounted;
static uint8_t sector[512];
static uint8_t bios[8192];
static uint8_t cart[8192];
static uint32_t cart_size;
static bool have_cart;
#define ZIP_MAX 16384           // a zip of one 8K ROM is under 8K
static uint8_t zip[ZIP_MAX];
static char game_name[40];

// the open file's first n bytes into dst (n no more than its size)
static bool read_open(uint8_t *dst, uint32_t n) {
    for (uint32_t k = 0; k * 512 < n; k++) {
        const uint32_t lba = fs_lba(&fs, k);
        if (!lba || !cvsd_read(lba, sector)) return false;
        const uint32_t m = n - k * 512 < 512 ? n - k * 512 : 512;
        memcpy(dst + k * 512, sector, m);
        cvf_task(time_us_32());
    }
    return true;
}

static bool mount(void) {
    if (mounted) return true;
    if (!cvsd_init() || fs_mount(&fs, cvsd_read) != FS_OK) return false;
    mounted = true;
    return true;
}

static bool ends_with(const char *s, const char *ext) {
    const size_t n = strlen(s), m = strlen(ext);
    if (n < m) return false;
    for (size_t i = 0; i < m; i++) {
        char c = s[n - m + i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c != ext[i]) return false;
    }
    return true;
}

// The cartridge the menu opened, if any: NULL, or what went wrong
static const char *load_cart(void) {
    const cvl_t *b = cvf_launch();
    if (!b || !b->path[0]) return NULL;
    const char *slash = strrchr(b->path, '/');
    snprintf(game_name, sizeof game_name, "%.39s", slash ? slash + 1 : b->path);
    const int r = cvsd_open_launched(&fs, b, false, &file);
    cvf_task(time_us_32());
    if (r != FS_OK) return r == FS_EIO ? "THE CARD DIDN'T START" : "THE GAME WON'T OPEN";
    mounted = true;
    if (ends_with(game_name, ".zip")) {
        if (file.size > ZIP_MAX) return "THE ZIP IS TOO BIG";
        if (!read_open(zip, file.size)) return "THE ZIP DIDN'T READ";
        swzip_entry_t e;
        for (int i = 0; swzip_entry(zip, file.size, i, &e); i++) {
            if (e.usize == 0 || e.usize > sizeof cart) continue;
            if (!swzip_read(&e, cart)) return "THE ZIP'S ROM DIDN'T COME OUT";
            cart_size = e.usize;
            have_cart = true;
            return NULL;
        }
        return "THE ZIP HAS NO ROM OF 8K";
    }
    if (file.size == 0) return "THE GAME IS AN EMPTY FILE";
    if (file.size > sizeof cart) return "THE GAME IS OVER 8K";
    if (!read_open(cart, file.size)) return "THE GAME DIDN'T READ";
    cart_size = file.size;
    have_cart = true;
    return NULL;
}

// The BIOS: the menu's need 0 (firmware 1.11), else where it's kept
static const char *load_bios(void) {
    fs_file_t f;
    const char *path = cvsd_need(0, &f);
    if (!mount()) return "THE CARD DIDN'T START";
    if (!path) {
        static const char *const places[] = {CVPLUGIN_NEED0, "/BIOS/astrocade.bin", "/Astrocade/astro.bin", "/astro.bin"};
        bool found = false;
        for (unsigned i = 0; i < sizeof places / sizeof places[0] && !found; i++)
            found = fs_find(&fs, places[i], &f) == FS_OK && !f.is_dir;
        if (!found) return "NO BIOS ON THE CARD";
    }
    if (f.size != sizeof bios) {
        cvsd_need_bad(0);
        return "THE BIOS ISN'T 8K";
    }
    if (fs_open(&fs, &f) != FS_OK || !read_open(bios, sizeof bios)) return "THE BIOS DIDN'T READ";
    return NULL;
}

// ---- the inputs ----------------------------------------------------------------------------
// The Astrocade's keypad keys: column (its port, 0x14 + c) x 8 + row bit
enum {
    K_PCT = 0x00, K_DIV = 0x01, K_MUL = 0x02, K_SUB = 0x03, K_ADD = 0x04, K_EQ = 0x05,
    K_DOWN = 0x08, K_CH = 0x09, K_9 = 0x0A, K_6 = 0x0B, K_3 = 0x0C, K_DOT = 0x0D,
    K_UP = 0x10, K_MS = 0x11, K_8 = 0x12, K_5 = 0x13, K_2 = 0x14, K_0 = 0x15,
    K_C = 0x18, K_MR = 0x19, K_7 = 0x1A, K_4 = 0x1B, K_1 = 0x1C, K_CE = 0x1D,
};
// the console's keypad (0-9, then # at 11): as it is, and after *
static const int8_t key_plain[12] = {K_0, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, -1, K_EQ};
static const int8_t key_star[12] = {K_MR, K_ADD, K_SUB, K_MUL, K_DIV, K_PCT, K_DOT, K_C, K_CE, K_CH, -1, K_MS};

typedef struct {
    dial_t dial;                // the knob's turning
    int last;                   // the console keypad's key last frame
    bool star;                  // * pressed: the next key is its other one
    int8_t held;                // the Astrocade key the console's keypad holds, -1 none
} player_t;
static player_t player[2];
static cvplayers_t players;

// the keyboard's keys held: its usage, and the Astrocade key
#define KB_HELD 8
static struct { uint8_t usage; int8_t key; } kb[KB_HELD];

static int8_t kb_key(const cvkey_t *k) {
    const char c = k->ascii;
    if (c >= '0' && c <= '9') return key_plain[c - '0'];
    switch (c) {
    case '+': return K_ADD;
    case '-': return K_SUB;
    case '*': case 'x': case 'X': return K_MUL;
    case '/': return K_DIV;
    case '%': return K_PCT;
    case '.': return K_DOT;
    case '=': case '\r': return K_EQ;
    case 'c': case 'C': case 27: return K_C;
    case 'e': case 'E': case '\b': return K_CE;
    case 'h': case 'H': return K_CH;
    case 'r': case 'R': return K_MR;
    case 's': case 'S': case 'm': case 'M': return K_MS;
    }
    switch (k->usage) {
    case 0x52: case 0x4B: return K_UP;          // up, page up
    case 0x51: case 0x4E: return K_DOWN;        // down, page down
    case 0x58: return K_EQ;                     // the number pad's Enter
    case 0x29: return K_C;                      // Escape
    }
    return -1;
}

static void key_in(const cvkey_t *k) {
    int free_at = -1;
    for (int i = 0; i < KB_HELD; i++) {
        if (kb[i].key >= 0 && kb[i].usage == k->usage) {
            kb[i].key = -1;                     // let go (or pressed again: taken anew)
            if (free_at < 0) free_at = i;
        } else if (kb[i].key < 0 && free_at < 0) {
            free_at = i;
        }
    }
    if (!k->down || free_at < 0) return;
    const int8_t key = kb_key(k);
    if (key < 0) return;
    kb[free_at].usage = k->usage;
    kb[free_at].key = key;
}

// One TV frame's controls into astro.in: player 1 is the console's
// controller 1 and USB pad 1 (and the mouse), player 2 controller 2 and pad
// 2 (cvplayers.h swaps the pads). Both console keypads and the keyboard
// are the Astrocade's keypad.
static void inputs(void) {
    uint8_t joy[2], fire[2], key[2];
    cvf_input(&joy[0], &fire[0], &key[0]);
    cvf_input2(&joy[1], &fire[1], &key[1]);
    uint8_t handle[2] = {0, 0}, keypad[4] = {0, 0, 0, 0};
    bool turn_l[2] = {false, false}, turn_r[2] = {false, false};
    int pad_x[2] = {0, 0};
    for (int p = 0; p < 2; p++) {
        const bool up = !(joy[p] & 1), right = !(joy[p] & 2), down = !(joy[p] & 4), left = !(joy[p] & 8);
        if (!(fire[p] & 2)) {                   // the right fire held: the stick turns the knob, and is up/down
            turn_l[p] = left;
            turn_r[p] = right;
            if (up) keypad[K_UP >> 3] |= 1 << (K_UP & 7);
            if (down) keypad[K_DOWN >> 3] |= 1 << (K_DOWN & 7);
        } else {
            handle[p] = (uint8_t)((up ? 1 : 0) | (down ? 2 : 0) | (left ? 4 : 0) | (right ? 8 : 0));
        }
        if (!(fire[p] & 1)) handle[p] |= 0x10;  // the left fire: the trigger
        player_t *pl = &player[p];
        const int k = cvin_decode_key(key[p]);
        if (k != pl->last) {
            pl->held = -1;
            if (k == CVIN_STAR) {
                pl->star = !pl->star;
            } else if (k >= 0) {
                pl->held = (pl->star ? key_star : key_plain)[k];
                pl->star = false;
            }
            pl->last = k;
        }
        if (pl->held >= 0) keypad[pl->held >> 3] |= (uint8_t)(1 << (pl->held & 7));
    }
    for (int n = 0; n < 2; n++) {
        gamepad_t g;
        if (!cvusb_pad(n, &g)) continue;
        const int who = cvplayers_pad(&players, n, &g);
        const uint32_t d = cvusb_pad_dirs(&g);
        handle[who] |= (uint8_t)((d & GP_UP ? 1 : 0) | (d & GP_DOWN ? 2 : 0) | (d & GP_LEFT ? 4 : 0) | (d & GP_RIGHT ? 8 : 0));
        if (g.buttons & (GP_SOUTH | GP_EAST)) handle[who] |= 0x10;
        if (g.buttons & GP_L) turn_l[who] = true;
        if (g.buttons & GP_R) turn_r[who] = true;
        pad_x[who] = g.rx;
        if (g.buttons & GP_PLUS) keypad[K_EQ >> 3] |= 1 << (K_EQ & 7);
        if (g.buttons & GP_ZL) keypad[K_DOWN >> 3] |= 1 << (K_DOWN & 7);
        if (g.buttons & GP_ZR) keypad[K_UP >> 3] |= 1 << (K_UP & 7);
    }
    int32_t mouse_dx = 0;
    cvmouse_t m;
    if (cvusb_mouse(&m)) {
        mouse_dx = m.dx;
        if (m.buttons & 1) handle[0] |= 0x10;
    }
    for (int i = 0; i < KB_HELD; i++)
        if (kb[i].key >= 0) keypad[kb[i].key >> 3] |= (uint8_t)(1 << (kb[i].key & 7));
    for (int p = 0; p < 2; p++) {
        // turning right makes the Astrocade's knob read less (MAME's PORT_INVERT)
        const int v = astro.in.knob[p] - dial_step(&player[p].dial, turn_l[p], turn_r[p], pad_x[p], p ? 0 : mouse_dx);
        astro.in.knob[p] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        astro.in.handle[p] = handle[p];
    }
    memcpy(astro.in.keypad, keypad, 4);
}

// ---- a page of text, for when it can't start ------------------------------------------------
static char text[24][33];
static void say(int row, const char *s) {
    int i = 0;
    for (; i < 32 && s[i]; i++) text[row][i] = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];   // the font is upper case
    text[row][i] = 0;
}

static void text_band(int r, uint8_t *px) {
    enum { FG = 15, BG = 4 };                   // white on dark blue
    const int n = (int)strlen(text[r]);
    for (int y = 0; y < 8; y++)
        for (int col = 0; col < 32; col++) {
            const char c = col < n ? text[r][col] : ' ';
            const uint8_t bits = c >= 32 && c < 96 ? font8[c - 32][y] : 0;
            for (int x = 0; x < 8; x++) px[y * 256 + col * 8 + x] = bits & (0x80 >> x) ? FG : BG;
        }
}

// ---- the start, and the loop ----------------------------------------------------------------
static nescv_t enc;             // about 92 KB
static uint8_t list[NESCV_LIST_MAX];
static uint8_t band[8 * 256];
static astrosnd_t snd;
static uint32_t late, pictures, frames_run;

static void on_exit(void) {
    // the menu's bottom line: lists late on the bus, and pictures a second
    static char note[64];
    const uint32_t per_s = frames_run ? (uint32_t)((uint64_t)pictures * 60 / frames_run) : 0;
    snprintf(note, sizeof note, "Astrocade: %u late, %u pics/s", (unsigned)(late > 9999 ? 9999 : late),
             (unsigned)(per_s > 99 ? 99 : per_s));
    note[32] = 0;
    cvf_note(note);
}

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvf_note(NAME);
    for (int p = 0; p < 2; p++) {
        dial_init(&player[p].dial);
        player[p].last = -1;
        player[p].held = -1;
    }
    for (int i = 0; i < KB_HELD; i++) kb[i].key = -1;
    nescv_init(&enc);
    astropic_init();
    astrosnd_init(&snd);

    // the files: the card's start can take a second or so
    const char *err = load_cart();
    if (!err) err = load_bios();
    cvf_task(time_us_32());
    cvusb_start();              // after the kernel's start: a host, for the hub
    static char note[33];
    if (err) {
        say(4, "  ASTROCADE");
        say(7, "  IT CAN'T START:");
        char s[33];
        snprintf(s, sizeof s, "  %.30s", err);
        say(9, s);
        if (game_name[0]) {
            say(12, "  THE GAME:");
            snprintf(s, sizeof s, "  %.28s", game_name);
            say(13, s);
        }
        say(16, "  THE BIOS IS ASTRO.BIN, 8K,");
        say(17, "  IN /BIOS ON THE CARD.");
        say(20, "  RESET: BACK TO THE MENU");
        snprintf(note, sizeof note, "Astrocade: %.20s", err);
        cvf_note(note);
    } else {
        snprintf(note, sizeof note, "Astrocade: %.20s", have_cart ? game_name : "built-in games");
        cvf_note(note);
        astro_init(bios, have_cart ? cart : NULL, cart_size);
        cvf_on_exit(on_exit);
    }

    bool pending = false;
    uint32_t seen = cvf_frames();
    uint64_t index = 0;
    size_t len = 0;
    for (;;) {
        cvf_task(time_us_32());
        cvusb_task();
        cvkey_t k;
        while (cvusb_key(&k)) key_in(&k);
        if (pending && cvf_publish(list, len)) pending = false;
        if (pending) continue;
        const uint32_t now = cvf_frames();
        if (now == seen) continue;
        if (now - seen > 1 && frames_run) late += now - seen - 1;      // TV frames that started with no new list
        seen = now;
        uint8_t psg[12];
        int npsg;
        if (err) {
            if (nescv_wants_picture(&enc)) {
                for (int r = 0; r < 24; r++) {
                    text_band(r, band);
                    nescv_band(&enc, r, band, 256, NULL);
                }
                nescv_band_done(&enc, ++index, 4);
            }
            static const uint8_t quiet[] = {0x9F, 0xBF, 0xDF, 0xFF};
            memcpy(psg, quiet, sizeof quiet);
            npsg = sizeof quiet;
        } else {
            inputs();
            astro_frame();
            frames_run++;
            npsg = astrosnd_psg(&snd, astro.snd, astro_cycles() - ASTRO_FRAME_CYCLES / 2, psg);
            if (nescv_wants_picture(&enc)) {
                for (int r = 0; r < 24; r++) {
                    astropic_band(r, band);
                    nescv_band(&enc, r, band, 256, NULL);
                }
                nescv_band_done(&enc, ++index, astropic_backdrop());
                pictures++;
            }
        }
        len = nescv_tv_frame(&enc, psg, npsg, list);
        pending = !cvf_publish(list, len);
    }
}
