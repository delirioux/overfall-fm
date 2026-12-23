/* SPDX-License-Identifier: GPL-3.0-only */
/* (Overfall FM) the cost of each of Overfall's sounds, for LIFEGUARD (tools/sa_ofcost.sh runs it under callgrind,
 * the work functions only counted): one voice held, then three, after their attack; the third and second voices' share
 * is a voice's cost.
 * The OVERFALL engine on the host: every one of Overfall's sounds struck, held two seconds
 * and let go: it sounds (not silent), stays finite and within its headroom, and ends after it is let go (the voice
 * goes back to the pool). Prints the quietest and the loudest.
 *   sa_ofsynth_test --trims OUT   also writes each sound's trim (half-dB steps, +-12 dB) to bring its loudest 50 ms to
 *                                 the middle one's: firmware/src/sa_oftrim.inc (sa_sounds.h adds it to the level) */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define NVOICE 10
#define NPART 4
#include "../firmware/engines/src/felucca_engine.h"

#define CTL 32
enum { P_E0, P_E1, P_E2, P_E3, P_VOICE, P_GLIDE, P_COUNT = 16 };
enum { V_POLY };
typedef struct track { int16_t p[P_COUNT]; voice_t v[NVOICE]; } track_t;
static track_t trk[NPART];
static uint8_t mem[NPART][13000] __attribute__((aligned(8)));
#define ENG_MEM(p) ((void *)mem[p])
#define ENG_MEM_FITS(name, size) _Static_assert((size) <= sizeof mem[0], name)
static inline int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
#ifndef OFS_TRIMS
#define OFS_TRIMS 1
#endif
#include "../firmware/src/sa_ofsynth.c"

#include <valgrind/callgrind.h>

static vmod_t vm[3];
static void __attribute__((noinline)) run(track_t *t, int nv, int blocks)
{
    int32_t out[CTL];
    for (int b = 0; b < blocks; b++) {
        ENG_OVERFALL.block(t);
        for (int i = 0; i < nv; i++) { memset(out, 0, sizeof out); ENG_OVERFALL.render(t, &t->v[i], out, CTL, &vm[i]); }
    }
}
static void __attribute__((noinline)) work1(track_t *t, int blocks) { run(t, 1, blocks); }
static void __attribute__((noinline)) work3(track_t *t, int blocks) { run(t, 3, blocks); }

static void start(track_t *t, int i, int nv)
{
    memset(t, 0, sizeof *t);
    memset(mem[0], 0, sizeof mem[0]);
    t->p[P_E0] = (int16_t)i; t->p[P_E1] = 64; t->p[P_E2] = 30; t->p[P_E3] = 50;
    for (int b = 0; b < 2000; b++) ENG_OVERFALL.block(t);
    static const int NOTE[3] = {60, 64, 67};
    for (int k = 0; k < nv; k++) {
        voice_t *v = &t->v[k];
        v->note = (uint8_t)NOTE[k]; v->vel = 100; v->gate = 1;
        ENG_OVERFALL.note_on(t, v);
        memset(&vm[k], 0, sizeof vm[k]); vm[k].pitch16 = NOTE[k] * 16; vm[k].amp0 = vm[k].amp1 = 32767;
    }
    run(t, nv, 44100 / 4 / CTL);                     /* (the attack, not counted) */
}

int main(void)
{
    const int B = 44100 / 4 / CTL;
    for (int i = 0; i < OFS_NPATCH; i++) {
        char d[32];
        track_t *t = &trk[0];
        start(t, i, 1); work1(t, B); snprintf(d, sizeof d, "P%d V1", i); CALLGRIND_DUMP_STATS_AT(d);
        start(t, i, 3); work3(t, B); snprintf(d, sizeof d, "P%d V3", i); CALLGRIND_DUMP_STATS_AT(d);
    }
    printf("%d %d\n", OFS_NPATCH, B * CTL);
    return 0;
}
