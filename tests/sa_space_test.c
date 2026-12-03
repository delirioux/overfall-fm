/* SPDX-License-Identifier: GPL-3.0-only */
/* Siren Space (firmware/src/sa_space.c): in front both ears alike, to the right the right ear louder, behind and far
 * quieter, moving round with the bars, every number finite */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#define NTRK 4
#include "../firmware/src/sa_space.c"

static float rms(int side, float az, float dist, float h, int move, float bars)
{
    float sl = 0.0f, sr = 0.0f;
    sa_space_prepare(0, az, dist, h, move, 3, 0.5f, 0.8f, bars);
    for (int i = 0; i < 4410; ++i) {
        float x = sinf((float)i * 0.0627f) * 10000.0f, l, r;   /* (440 Hz) */
        sa_space_tick(0, x, &l, &r);
        if (!isfinite(l) || !isfinite(r)) return -1.0f;
        if (i > 400) { sl += l * l; sr += r * r; }
    }
    return side ? sqrtf(sr) : sqrtf(sl);
}

int main(void)
{
    int bad = 0;
#define T(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); bad++; } } while (0)
    float fl = rms(0, 0, 0, 0, 0, 0), fr = rms(1, 0, 0, 0, 0, 0);
    T(fl > 0 && fabsf(fl - fr) / fl < 0.02f, "in front: both ears alike (%.0f %.0f)", fl, fr);
    float rl = rms(0, 90, 0, 0, 0, 0), rr = rms(1, 90, 0, 0, 0, 0);
    T(rr > rl * 2.0f, "right: the right ear louder (%.0f %.0f)", rl, rr);
    float far = rms(0, 0, 1, 0, 0, 0);
    T(far < fl * 0.7f, "far: quieter (%.0f %.0f)", far, fl);
    float bk = rms(0, 180, 0, 0, 0, 0);
    T(bk < fl, "behind: a little quieter (%.0f %.0f)", bk, fl);
    float up = rms(0, 0, 0, 1, 0, 0);
    T(up > 0, "above: it sounds (%.0f)", up);
    float o1 = rms(1, 0, 0, 0, 1, 0.5f), o2 = rms(1, 0, 0, 0, 1, 1.5f);   /* (ORBIT over 2 bars: half way round) */
    T(fabsf(o1 - o2) > 100.0f, "ORBIT: it moves with the bars (%.0f %.0f)", o1, o2);
    printf("sa_space: %s\n", bad ? "FAILED" : "all passed");
    return bad != 0;
}
