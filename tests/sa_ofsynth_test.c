/* SPDX-License-Identifier: GPL-3.0-only */
/* The OVERFALL engine (firmware/src/sa_ofsynth.c) on the host: every one of Overfall's sounds struck, held two seconds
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
enum { P_E0, P_E1, P_E2, P_E3, P_VOICE, P_GLIDE, P_GLMODE, P_COUNT = 16 };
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

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* (Overfall FM) SOUND's edits: patch pid on track 0 (slot 0), held, its rms over ms after skip ms; finite */
static double px_rms(int pid, int skip, int ms, int *finite)
{
    track_t *t = &trk[0];
    memset(t, 0, sizeof *t);
    memset(mem[0], 0, sizeof mem[0]);
    t->p[P_E0] = (int16_t)pid; t->p[P_E1] = 64; t->p[P_E2] = 30; t->p[P_E3] = 50;
    voice_t *v = &t->v[0];
    v->note = 48; v->vel = 100; v->gate = 1;
    ENG_OVERFALL.note_on(t, v);
    vmod_t m = {0};
    m.pitch16 = 48 * 16; m.amp0 = m.amp1 = 32767;
    int32_t out[CTL];
    double sum = 0; long n = 0;
    for (int b = 0; b < 44100 * (skip + ms) / 1000 / CTL; b++) {
        memset(out, 0, sizeof out);
        ENG_OVERFALL.block(t);
        ENG_OVERFALL.render(t, v, out, CTL, &m);
        for (int k = 0; k < CTL; k++) {
            if (out[k] > 2000000000 || out[k] < -2000000000) *finite = 0;
            if (b >= 44100 * skip / 1000 / CTL) { sum += (double)out[k] * out[k]; n++; }
        }
    }
    return n ? sqrt(sum / n) : 0;
}
int main(int argc, char **argv)
{
    static double loud[1024], body[1024];
    static const char *const NAME[] = {
#define OFS(n, ...) n,
#include "../firmware/src/sa_ofsounds.inc"
#define OFSX(n, ...) n,
#include "../firmware/src/sa_ofsounds_port.inc"
#include "../firmware/src/sa_ofsounds_orch.inc"
#undef OFSX
#undef OFS
    };
    _Static_assert(sizeof NAME / sizeof NAME[0] == OFS_NPATCH, "the names and the patches");
    double lo = 1e9, hi = 0;
    int ilo = 0, ihi = 0;
    for (int i = 0; i < OFS_NPATCH; i++) {
        track_t *t = &trk[i % NPART];
        memset(t, 0, sizeof *t);
        memset(mem[i % NPART], 0, sizeof mem[0]);
        t->p[P_E0] = (int16_t)i;
        t->p[P_E1] = 64;
        t->p[P_E2] = 30;                         /* (RESO, ENV: the sound as made) */
        t->p[P_E3] = 50;
        voice_t *v = &t->v[0];
        v->note = 48; v->vel = 100; v->gate = 1;
        for (int b = 0; b < 44100 * 2 / CTL; b++) ENG_OVERFALL.block(t);   /* (REELTAPE: the last one's tape home) */
        ENG_OVERFALL.note_on(t, v);
        vmod_t m = {0};
        m.pitch16 = 48 * 16;
        m.amp0 = m.amp1 = 32767;
        int32_t out[CTL];
        double peak = 0, sum = 0, win = 0, wmax = 0;
        int n = 0, ended = 0, finite = 1, wn = 0;
        for (int b = 0; b < 44100 * 14 / CTL; b++) {
            if (b == 44100 * 2 / CTL) v->gate = 0;          /* two seconds held, then let go */
            if (ENG_OVERFALL.done(t, v)) { ended = 1; break; }
            memset(out, 0, sizeof out);
            ENG_OVERFALL.block(t);
            ENG_OVERFALL.render(t, v, out, CTL, &m);
            for (int k = 0; k < CTL; k++) {
                double x = fabs((double)out[k]);
                if (x != x) finite = 0;
                if (x > peak) peak = x;
                if (b < 44100 * 2 / CTL) {
                    sum += (double)out[k] * out[k]; n++;
                    win += (double)out[k] * out[k];
                    if (++wn == 2205) { if (win / wn > wmax) wmax = win / wn; win = 0; wn = 0; }   /* (50 ms) */
                }
            }
        }
        double rms = n ? sqrt(sum / n) : 0;
        loud[i] = sqrt(wmax);
        body[i] = loud[i] > 1.0 ? rms / loud[i] : 1.0;   /* (held two seconds against its loudest 50 ms: a pluck dies away) */
        CHECK(finite, "%s: finite", NAME[i]);
        CHECK(peak > 200.0, "%s: it sounds (peak %.0f)", NAME[i], peak);
        CHECK(peak <= 60000.0, "%s: within its headroom (peak %.0f)", NAME[i], peak);
        CHECK(ended, "%s: it ends after it is let go", NAME[i]);
        if (rms > 0 && rms < lo) { lo = rms; ilo = i; }
        if (rms > hi) { hi = rms; ihi = i; }
    }
    {   /* (Overfall FM) SOUND's edits: none the sound as made exactly; OP 1's SUSTAIN 0 and a short DECAY: an FM sound
         * dies away while held; every parameter of every engine at both ends: still finite */
        int fin = 1, fm = -1;
        uint8_t v[SA_PX_N];
        for (int i = 0; i < OFS_NPATCH && fm < 0; i++)   /* (an FM sound all through OP 1: ALGO 4>3>2>1 or 2+3+4>1) */
            if (OFS_PATCH[i].engine == OFE_FM && (OFS_PATCH[i].p.fm.algo == 0 || OFS_PATCH[i].p.fm.algo == 2)) fm = i;
        double a = px_rms(fm, 300, 300, &fin);
        memset(v, 0, sizeof v);
        ofs_px_set(0, fm, v);
        double b = px_rms(fm, 300, 300, &fin);
        CHECK(a == b && a > 100.0, "%s: no edits, as made (%.1f %.1f)", NAME[fm], a, b);
        v[11] = 1; v[15] = 1;                       /* (OP 1's DECAY 10 ms, SUSTAIN 0) */
        ofs_px_set(0, fm, v);
        double c = px_rms(fm, 300, 300, &fin);
        CHECK(c < a * 0.1, "%s: OP 1's DECAY, SUSTAIN act: held, it dies away (%.1f of %.1f)", NAME[fm], c, a);
        v[11] = v[15] = 0; v[4] = 45;               /* (OP 2's ratio 3.0: another sound, still sounding) */
        ofs_px_set(0, fm, v);
        double d = px_rms(fm, 300, 300, &fin);
        CHECK(d > 100.0 && d != a, "%s: OP 2's RATIO acts (%.1f, as made %.1f)", NAME[fm], d, a);
        CHECK(OFS_PATCH[fm].p.fm.ratio[1] != 3.0f && ofs_patch_of(&trk[0])->p.fm.ratio[1] == 3.0f,
              "the edit in the slot's copy, the preset untouched");
        for (int e = 0; e < 5; e++) {
            int pid = -1, nd = 0;
            for (int i = 0; i < OFS_NPATCH && pid < 0; i++) if (OFS_PATCH[i].engine == e) pid = i;
            const sa_pxd *dd = sa_px_list(e, &nd);
            for (int i = 0; i < nd && pid >= 0; i++)
                for (int end = 0; end < 2; end++) {
                    memset(v, 0, sizeof v);
                    v[i] = (uint8_t)(end ? sa_px_top(&dd[i]) : 1);
                    ofs_px_set(0, pid, v);
                    int f1 = 1;
                    double r = px_rms(pid, 0, 120, &f1);
                    CHECK(f1 && r < 1e6, "%s: %s at its %s: finite (%.0f)", NAME[pid], dd[i].name, end ? "top" : "bottom", r);
                    float x = sa_px_val(&dd[i], v[i]);
                    CHECK(x >= dd[i].lo - 1e-3f && x <= dd[i].hi + 1e-3f && sa_px_byte(&dd[i], x) == v[i],
                          "%s: a byte, its value, the byte again (%d %.4f %d)", dd[i].name, v[i], x, sa_px_byte(&dd[i], x));
                }
        }
        ofs_px_set(0, 0, 0);
        CHECK(fin, "edits: finite");
    }
    if (argc > 2 && !strcmp(argv[1], "--trims")) {
        double v[1024];
        memcpy(v, loud, sizeof v);
        for (int a = 1; a < OFS_NPATCH; a++)        /* (the middle one: sorted) */
            for (int b = a; b > 0 && v[b] < v[b - 1]; b--) { double x = v[b]; v[b] = v[b - 1]; v[b - 1] = x; }
        double mid = v[OFS_NPATCH / 2];
        printf("sa_ofsynth: the middle sound's loudest 50 ms, rms %.0f\n", mid);
        FILE *f = fopen(argv[2], "w");
        if (!f) return 1;
        fprintf(f, "/* generated by tests/sa_ofsynth_test.c --trims: each OVERFALL sound's level trim in half-dB steps\n"
                   " * (its loudest 50 ms, held, to the middle sound's; a pluck lower, up to 5 dB; +-12 dB at most), in\n"
                   " * sa_ofsounds.inc's order */\n");
        for (int i = 0; i < OFS_NPATCH; i++) {
            double d = loud[i] > 1.0 ? 40.0 * log10(mid / loud[i]) : 0.0;
            /* (Overfall FM) a plucked sound: as loud at its strike as a held one is, it stands out (it is bright, it is
             * all attack). Down by how fast it dies away, up to 5 dB; a PLUCK by name at least 3 dB */
            double pen = (0.45 - body[i]) / 0.28 * 10.0;
            if (strstr(NAME[i], "PLUCK") && pen < 6.0) pen = 6.0;
            if (pen > 10.0) pen = 10.0;
            if (pen > 0.0) d -= pen;
            int t = (int)lround(d < -24.0 ? -24.0 : d > 24.0 ? 24.0 : d);
            fprintf(f, "%d,%s", t, i % 20 == 19 || i == OFS_NPATCH - 1 ? "\n" : " ");
        }
        fclose(f);
    }
    {   /* (Overfall FM) the side (ARP, SFX): every sound on each, a chord of four held (one voice stolen on ARP's three,
         * two on SFX's two), let go: it sounds, stays finite, ends; all off ends it too */
        static float y[CTL];
        for (int sd = 0; sd < OFS_SIDES; sd++)
            for (int i = 0; i < OFS_NPATCH; i += 7) {
                double e = 0.0;
                int ok = 1, any = 0;
                ofs_side_sound(sd, i);
                for (int k = 0; k < 4; k++) ofs_side_on(sd, 57 + k * 4, 100);
                for (int b = 0; b < 400; b++) {
                    for (int k = 0; k < CTL; k++) y[k] = 0.0f;
                    if (b == 300) for (int k = 0; k < 4; k++) ofs_side_off(sd, 57 + k * 4);
                    any |= ofs_side_render(sd, 0.5f, 30, 50, y, CTL);
                    for (int k = 0; k < CTL; k++) { ok &= isfinite(y[k]) && fabsf(y[k]) < 1.0e7f; e += (double)y[k] * y[k]; }
                }
                ofs_side_all_off(sd);
                for (int b = 0; b < 20000 && ofs_side_render(sd, 0.5f, 30, 50, y, CTL); b++) for (int k = 0; k < CTL; k++) y[k] = 0.0f;
                for (int k = 0; k < CTL; k++) y[k] = 0.0f;
                if (!ok || !any || e <= 0.0 || ofs_side_render(sd, 0.5f, 30, 50, y, CTL)) {
                    printf("sa_ofsynth: side %d sound %d (%s): %s\n", sd, i, NAME[i], !ok ? "out of range" : !any || e <= 0.0 ? "silent" : "never ends");
                    fails++;
                }
            }
    }
    {   /* (Overfall FM) under load: the side's voices dropped one by one (a let-go one first), each out in a block */
        static float y[CTL];
        ofs_side_sound(0, 0);
        for (int k = 0; k < 3; k++) ofs_side_on(0, 60 + k * 4, 100);
        ofs_side_off(0, 60);
        int n0 = 0, ok = 1;
        for (int i = 0; i < 3; i++) n0 += ofs_side_v[i].active;
        ok &= ofs_side_shed(0) == 1 && !ofs_side_v[0].held && ofs_side_v[0].kill;   /* (the one let go first) */
        ok &= ofs_side_shed(0) == 0;               /* (no other let go) */
        for (int b = 0; b < OFS_KILL; b++) {       /* (its fade: OFS_KILL blocks) */
            for (int k = 0; k < CTL; k++) y[k] = 0.0f;
            ofs_side_render(0, 0.5f, 30, 50, y, CTL);
        }
        int n1 = 0;
        for (int i = 0; i < 3; i++) n1 += ofs_side_v[i].active;
        ok &= ofs_side_shed(1) == 1 && ofs_side_shed(1) == 1 && ofs_side_shed(1) == 0;
        for (int b = 0; b < OFS_KILL; b++) {
            for (int k = 0; k < CTL; k++) y[k] = 0.0f;
            ofs_side_render(0, 0.5f, 30, 50, y, CTL);
            for (int k = 0; k < CTL; k++) ok &= isfinite(y[k]);
        }
        ok &= n0 == 3 && n1 == 2 && !ofs_side_render(0, 0.5f, 30, 50, y, CTL);
        if (!ok) { printf("sa_ofsynth: side shed: %d %d\n", n0, n1); fails++; }
    }
    {   /* (Overfall FM) half rate (BASS's and PAD's tracks): each ANALOG and WAVETABLE sound finite, its level within 2 dB */
        int worst = -1;
        double wr = 1.0;
        for (int k = 0; k < OFS_NPATCH; ++k) {
            if (OFS_PATCH[k].engine != OFE_AN && OFS_PATCH[k].engine != OFE_WT) continue;
            int fin = 1;
            ofs_half[0] = 0;
            double a = px_rms(k, 50, 300, &fin);
            ofs_half[0] = 1;
            double b = px_rms(k, 50, 300, &fin);
            ofs_half[0] = 0;
            double r = a > 1.0 ? b / a : 1.0;
            if (!fin) { printf("FAIL half rate: %s not finite\n", NAME[k]); fails++; }
            if (r < 0.79 || r > 1.26) { printf("FAIL half rate: %s level x%.2f\n", NAME[k], r); fails++; }
            if ((r < 1.0 ? 1.0 / r : r) > (wr < 1.0 ? 1.0 / wr : wr)) { wr = r; worst = k; }
        }
        printf("sa_ofsynth: half rate, the furthest level x%.2f (%s)\n", wr, worst >= 0 ? NAME[worst] : "-");
    }
    printf("sa_ofsynth: %d sounds, held rms %.0f (%s) .. %.0f (%s), %s\n", OFS_NPATCH, lo, NAME[ilo], hi, NAME[ihi],
           fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
