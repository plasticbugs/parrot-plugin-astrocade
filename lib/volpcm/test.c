// lib/volpcm/test.c -- a smoke test of lib/volpcm: a made-up program that
// writes an SN76489's volume 8,000 times a second (a 2 kHz square) on a
// ColecoVision's frame, then stops; the AY's voices; and the ring. Exits 1
// on a failure. Build and run (README.md):
//   cc -std=c11 -O1 -Wall -Wextra -Ilib lib/volpcm/test.c lib/volpcm/volpcm.c -o /tmp/volpcmtest && /tmp/volpcmtest
#include <stdio.h>
#include <string.h>

#include "volpcm/volpcm.h"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FRAME 59736u                    // the console's Z80 cycles a frame
#define N 100                           // samples a frame (lib/arcade's ARC_PCM_N)

int main(void) {
    static volpcm_t p;
    volpcm_init(&p, FRAME, N, 0);
    CHECK(p.sample_t == FRAME * 16 / N && p.busy_writes == 60 && p.busy_frames == 20 && p.gain_q8 == 256, "init");

    // the levels: SN tones at period 0 or 1 count, others don't; AY voices
    // with tone and noise off and no envelope count
    uint16_t sn[6] = {1, 0, 0, 15, 5, 0};
    CHECK(volpcm_sn(sn) == 4096, "SN level %u", (unsigned)volpcm_sn(sn));
    uint8_t ay[16] = {0};
    ay[7] = 0x3F, ay[8] = 15, ay[9] = 0x1F, ay[10] = 8;
    CHECK(volpcm_ay(ay) == 4096 + 498, "AY level %u", (unsigned)volpcm_ay(ay));
    ay[7] = 0x3E;                       // voice A's tone on
    CHECK(volpcm_ay(ay) == 498, "AY level with A's tone on %u", (unsigned)volpcm_ay(ay));

    // 20 frames of a square: volume 0 and 15, two writes each, 8,000 writes
    // a second (447 cycles apart at 3.58 MHz); then 30 frames of nothing
    uint64_t t = 0;
    int16_t s[N];
    int busy_at = -1, quiet_at = -1, high = 0, low = 0, swings = 0;
    for (int f = 1; f <= 50; f++) {
        const uint64_t end = (uint64_t)f * FRAME;
        if (f <= 20) {
            for (; t + 447 < end; t += 447) {
                sn[1] = (t / 447) & 2 ? 0 : 15;   // a 2 kHz square
                volpcm_set(&p, t, 0, volpcm_sn(sn));
            }
        }
        volpcm_frame(&p, end);
        if (volpcm_busy(&p) && busy_at < 0) busy_at = f;
        if (!volpcm_busy(&p) && busy_at >= 0 && quiet_at < 0) quiet_at = f;
        memset(s, 0, sizeof s);
        volpcm_take(&p, s, N);
        if (f == 15) {
            for (int i = 0; i < N; i++) {
                high += s[i] > 1000, low += s[i] < -1000;
                swings += i && (s[i] > 0) != (s[i - 1] > 0);
            }
        }
    }
    CHECK(busy_at == 1, "busy from frame %d, not 1", busy_at);
    CHECK(quiet_at == 40, "quiet from frame %d, not 40 (20 frames after the last)", quiet_at);
    // by frame 15 the average is out: as many high as low, a swing at each edge
    CHECK(high > 25 && low > 25 && swings > 40, "frame 15: %d high, %d low, %d swings", high, low, swings);
    CHECK(p.head == p.tail, "samples kept when quiet");

    // take adds and clips
    volpcm_init(&p, FRAME, N, 0);
    p.gain_q8 = 256 * 16;
    sn[1] = 15;
    for (int f = 1; f <= 2; f++) {
        for (int k = 0; k < 70; k++) {
            sn[1] = k & 1 ? 0 : 15;
            volpcm_set(&p, (uint64_t)(f - 1) * FRAME + (uint64_t)k * 800, 0, volpcm_sn(sn));
        }
        volpcm_frame(&p, (uint64_t)f * FRAME);
    }
    for (int i = 0; i < N; i++) s[i] = 30000;
    volpcm_take(&p, s, N);
    int clipped = 0;
    for (int i = 0; i < N; i++) clipped += s[i] == 32767;
    CHECK(clipped > 0, "nothing clipped at 32767");

    // the ring keeps the newest VOLPCM_RING
    volpcm_init(&p, FRAME, N, 0);
    p.busy_writes = 0;                  // (every frame busy)
    for (int f = 1; f <= 20; f++) volpcm_frame(&p, (uint64_t)f * FRAME);
    CHECK(p.head == 20 * N && p.head - p.tail == VOLPCM_RING, "ring: head %u tail %u", (unsigned)p.head, (unsigned)p.tail);

    if (fails) return 1;
    printf("volpcm: all passed\n");
    return 0;
}
