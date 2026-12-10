/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 delirioux
 *
 * Overfall FM – the FM-1's time a half, estimated from the emulator's instructions (run under valgrind's callgrind by
 * tests/sa_cycles.sh, the audio interrupt only counted): THE DEMO and every style played, a count dumped each bar
 * (or, asked for, each half of one bar), with the halves and the load model's ratio of two cores to one in it.
 * The script turns them into FM-1 percent: DIAG's BENCH on one core against the same cases' instructions here,
 * 2.3 % + 0.21 % per 1000 a half (its cases within some 2.5 %, PHYSICAL's four notes 7 % under).
 * Args: none (every bar), or "half <style> <bar>" (style -1: THE DEMO): that bar's halves one by one.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <valgrind/callgrind.h>
#include "../web/emu/sa_web.c"

static int half_style = -2, half_bar = -1, cur = -2, bar0;   /* bar0: the style's first bar (bars counted from it) */
static uint32_t nh;
static double r1, r2;
static void dump(const char *what, int bar)
{
    char t[80];
    snprintf(t, sizeof t, "%s S%d B%d H%u R%u", what, cur, bar - bar0, nh, r1 > 0 ? (unsigned)(r2 / r1 * 1000.0) : 1000u);
    CALLGRIND_DUMP_STATS_AT(t);
    nh = 0;
    r1 = r2 = 0;
}
static void play(double secs)
{
    uint32_t h0 = audio_halves;
    int bar = sa_g.bar;
    long end = (long)(secs * FS / HALF_FRAMES);
    for (long k = 0; k < end && (cur >= 0 || sa_dm.on); ) {
        web_ms();
        if (audio_halves == h0) continue;
        h0 = audio_halves;
        k++;
        nh++;
        r1 += lm_load2(-1, 0);
        r2 += lm_load2(-1, 1);
        bool halfmode = cur == half_style && sa_g.bar - bar0 == half_bar;
        if (halfmode) dump("half", sa_g.bar);
        else if (sa_g.bar != bar) {
            if (cur != half_style) dump("bar", bar);
            else { CALLGRIND_ZERO_STATS; nh = 0; r1 = r2 = 0; }
            bar = sa_g.bar;
        }
    }
    CALLGRIND_ZERO_STATS;
    nh = 0;
    r1 = r2 = 0;
}
int main(int argc, char **argv)
{
    if (argc == 2) {                                     /* "names": the styles', a line each (the script's table) */
        for (int k = 0; k < SAS_NSTYLES; ++k) printf("%d %s\n", k, SAS_STYLE[k].name);
        return 0;
    }
    if (argc == 4) { half_style = atoi(argv[2]); half_bar = atoi(argv[3]); }
    web_nor_erase();
    web_boot();
    for (int i = 0; i < 300; ++i) web_render(512);
    if (half_style == -2 || half_style == -1) {
        cur = -1;
        CALLGRIND_ZERO_STATS;
        sa_demo_start();
        play(600);
    }
    for (int k = 0; k < SAS_NSTYLES; ++k) {
        if (half_style != -2 && half_style != k) continue;
        cur = -2;
        web_test_style((uint32_t)k, 7919u + (uint32_t)k);
        for (int i = 0; i < 10; ++i) web_render(441);
        if (!sa_g.playing) sa_play(&sa_g, true);
        cur = k;
        bar0 = sa_g.bar;
        CALLGRIND_ZERO_STATS;
        play(30);
    }
    return 0;
}
