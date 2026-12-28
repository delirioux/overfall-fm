/* Overfall FM's LFO a track (sa_layer.c sa_lfo_*, sa_fw.c sa_lfo_set) in the emulator: what TO picks moves, by DEPTH and
 * in time; nothing else does */
#include "../web/emu/sa_web.c"
#include <math.h>
#include <stdio.h>
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static float lo[3], hi[3];
static void span(int p, int halves)                          /* the least and most of cut, pitch, level over that long */
{
    for (int k = 0; k < 3; ++k) lo[k] = 1e9f, hi[k] = -1e9f;
    for (int i = 0; i < halves; ++i) {
        web_render(HALF_FRAMES);
        float v[3] = {ofs_lfo_cut[p], ofs_lfo_pit[p], (float)sa_lfo_off[p]};
        for (int k = 0; k < 3; ++k) { if (v[k] < lo[k]) lo[k] = v[k]; if (v[k] > hi[k]) hi[k] = v[k]; }
    }
}
int main(void)
{
    static const int PT[5] = {0, 1, 2, SA_PART_ARP, SA_PART_SFX};
    web_nor_erase();
    web_boot();
    for (int i = 0; i < 400; ++i) web_render(128);
    int other = 0;
    for (int i = 0; i < SAS_NSOUNDS; ++i) if (!sas_hidden(i) && sas_of(i)->engine != SAS_OF) other++;
    CHECK(!other, "%d sounds in the lists not on Overfall's engine: no CUTOFF, no PITCH there", other);
    for (int shape = 0; shape < SA_LFSS; ++shape) for (int part = 0; part < 5; ++part) {
        float a = 1, b = -1;
        for (int i = 0; i < 4000; ++i) { float v = sa_lfo_val(shape, (float)i * 0.013f, part); if (v < a) a = v; if (v > b) b = v; }
        CHECK(a >= -1.001f && b <= 1.001f && a < -0.85f && b > 0.85f, "shape %d: %f .. %f", shape, a, b);
    }
    for (int play = 0; play < 2; ++play) {
        if (play) { sa_play(&sa_g, true); for (int i = 0; i < 40; ++i) web_render(128); }
        for (int k = 0; k < 5; ++k) for (int to = 0; to < SA_LFS; ++to) for (int dep = 0; dep <= 100; dep += 50) {
            memset(sa_g.s.lfo, 0, sizeof sa_g.s.lfo);
            sa_g.s.lfo[k].to = (uint8_t)to; sa_g.s.lfo[k].rate = 5; sa_g.s.lfo[k].depth = (uint8_t)dep;
            for (int i = 0; i < 12; ++i) web_render(HALF_FRAMES);
            for (int j = 0; j < 5; ++j) {
                span(PT[j], 220);
                float d = j == k ? (float)dep * 0.01f : 0.0f, oct = PT[j] == SA_PART_SFX ? 12.0f : 1.0f;
                float c = to == SA_LF_CUT ? 0.5f * d : 0, l = to == SA_LF_LEVEL ? 127.0f * d : 0;
                float up = to == SA_LF_PITCH && PT[j] != SA_PART_ARP ? powf(2, d * oct / 12) - 1 : 0, dn = 1 - 1 / (1 + up);
                CHECK(fabsf(hi[0] - c) < 0.02f && fabsf(lo[0] + c) < 0.02f, "play %d part %d to %d depth %d on %d: cut %f %f", play, PT[k], to, dep, PT[j], lo[0], hi[0]);
                CHECK(fabsf(hi[1] - up) < 0.03f && fabsf(lo[1] + dn) < 0.03f, "play %d part %d to %d depth %d on %d: pitch %f %f", play, PT[k], to, dep, PT[j], lo[1], hi[1]);
                CHECK(hi[2] <= l + 1 && hi[2] >= l - 5 && lo[2] <= 4, "play %d part %d to %d depth %d on %d: level %f %f", play, PT[k], to, dep, PT[j], lo[2], hi[2]);
            }
        }
    }
    memset(sa_g.s.lfo, 0, sizeof sa_g.s.lfo);                /* in time: a SQUARE at 1/4 turns on each beat's half */
    sa_g.s.lfo[0].to = SA_LF_CUT; sa_g.s.lfo[0].depth = 100; sa_g.s.lfo[0].rate = 4; sa_g.s.lfo[0].shape = SA_LFS_SQUARE;
    int bad = 0;
    for (int i = 0; i < 20; ++i) web_render(HALF_FRAMES);
    for (int i = 0; i < 3000; ++i) {
        web_render(HALF_FRAMES);
        float x = sa_bar_pos(&sa_g) * 4.0f; x -= floorf(x);
        if (sa_g.tpb == SA_TPB && ((x > 0.1f && x < 0.45f && ofs_lfo_cut[0] < 0.49f) || (x > 0.6f && x < 0.95f && ofs_lfo_cut[0] > -0.49f))) bad++;
    }
    CHECK(!bad, "1/4 out of time in %d halves", bad);
    sa_settings z;
    z = sa_g.s;
    memset(z.lfo, 0xFF, sizeof z.lfo);
    sa_settings_fix(&z);
    for (int k = 0; k < 5; ++k) CHECK(!z.lfo[k].to && z.lfo[k].rate < SA_LFRS && z.lfo[k].depth <= 100 && z.lfo[k].shape < SA_LFSS, "a wrong LFO read: put right");
    if (!fails) puts("sa_lfo_test: all passed");
    return fails != 0;
}
