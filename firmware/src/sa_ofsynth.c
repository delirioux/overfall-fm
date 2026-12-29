/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL: Overfall's own synths on the FM-1 (github.com/delirioux/overfall, of_synth.h oan_render ofm_render and
 * of_engines.h pm_* nt_* wt_* me_*, GPL-3.0, the same author's), as a Felucca engine (engines.c includes this, the
 * last engine: ENGI_OVERFALL): ANALOG (two band-limited oscillators, a state-variable filter, two envelopes), FM (four
 * operators, four algorithms), PHYS (a plucked string, an electric and an amp guitar, a flute, struck bars and bells,
 * rain, drops, a waterfall, thunder, a scratch), WAVE (eight tables of eight frames, tools/gen_of_wavetables.py) and
 * REELTAPE (a tape per key). The sounds are Overfall's patches as they are (sa_ofsounds.inc, tools/gen_of_sounds.py);
 * EDIT 1 (P_E0) picks one, EDIT 2 (P_E1) is Overfall's BRIGHT (64: as made), what Overfall FM's CUTOFF moves.
 *
 * Floats on the FPU, per sample, as Overfall; its control rate (16 samples) inside Felucca's blocks. The maths (vd_*:
 * the sine, 2^x, the polyBLEP waves, the filter, the envelopes, the noise) are the VIBE FM SDK's (vibe_dsp, Apache-2.0,
 * Sven Trogus), so the sounds come out as they do in Overfall. Its own envelopes are the voice's amplitude (ownenv).
 * What the FM-1 cannot hold is smaller: five voices a part; a string's or a pipe's delay line 1024 int16 samples (down
 * to 43 Hz; Overfall's: 2048 floats), the cave's echo of DROPS 9 ms (Overfall's 37); the wavetables' top band (4
 * harmonics) is the 16 one; GRAIN (sources and samples) is a WAVE pad close to it (the generator). */

#include "sa_ofwt.h"                              /* OFS_WT[8][8][2][256] (build/gen) */

/* (Overfall FM) on the FM-1 the whole engine runs from internal RAM (.ram_text, copied there at boot), not from the
 * flash through the cache: its float voices are the heaviest code in the audio (M-VAVE's own DX7 voices, Melodee's
 * and Frodhes' engines run from RAM too). Its tables stay in the flash. RAM is out of a direct call's reach from the
 * flash (23 bits): the firmware calls in through the engine's table or OFS_FAR (engines.c), and the engine calls
 * nothing in the flash (its own sqrt below). OFS_FN on each function: the section attribute, as the flash driver's
 * RAMFN (the JieLi clang ignores #pragma clang section, too old for it) */
#ifndef OFS_FN                                     /* (engines.c defines it; the host tests here) */
#if defined(OFS_RAMCODE) && OFS_RAMCODE
#define OFS_FN __attribute__((section(".ram_text.ofs")))
#else
#define OFS_FN
#endif
#endif
#ifndef OFS_FAR                                    /* (the host tests: a plain call) */
#define OFS_FAR(fn) fn
#endif
/* (the JieLi clang left dsp.c's clamp a call into the flash, out of reach: the engine's own, always inlined) */
OFS_FN static inline __attribute__((always_inline)) int32_t ofs_clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
#define clamp(v, lo, hi) ofs_clamp(v, lo, hi)

#define OFS_SR 44100.0f
#define OFS_SUB 16
#define OFS_POLY 5
#define OFS_POLY10 10                             /* LEAD and CHORDS, the sounds without a line (ofs_ten) */
#define OFS_PN 1024
#define OFS_GAIN 56000.0f                         /* Overfall's one voice (about 0.42) as loud as Felucca's (VOICE_FS) */
#ifndef OFS_TRIMS
#define OFS_TRIMS 1                               /* (the trims' measurement: 0) */
#endif

/* ---- the VIBE FM SDK's maths (Apache-2.0) ---- */
OFS_FN static inline float vd_clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
OFS_FN static inline float vd_absf(float v) { return v < 0 ? -v : v; }
OFS_FN static float vd_sin(float ph)
{
    ph -= (float)(int)ph;
    if (ph < 0) ph += 1.0f;
    float x = ph * 6.28318530717959f - 3.14159265358979f;
    float y = 1.27323954f * x - 0.405284735f * x * vd_absf(x);
    y = 0.225f * (y * vd_absf(y) - y) + y;
    return -y;
}
OFS_FN static float vd_exp2(float x)
{
    if (x < -126.0f) return 0.0f;
    if (x > 126.0f) x = 126.0f;
    int i = (int)x;
    if (x < 0 && x != (float)i) i--;
    float f = x - (float)i;
    float p = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * 0.0013334f))));
    union { float f; uint32_t i; } b;
    b.i = (uint32_t)(i + 127) << 23;
    return p * b.f;
}
OFS_FN static float vd_log2(float x)
{
    if (x <= 0) return -126.0f;
    union { float f; uint32_t i; } b;
    b.f = x;
    int e = (int)((b.i >> 23) & 255) - 127;
    b.i = (b.i & 0x007FFFFF) | 0x3F800000;
    float m = b.f;
    float p = -1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m;
    return p * 1.4426950f + (float)e;
}
OFS_FN static inline float vd_tanh(float x)
{
    if (x > 3) return 1;
    if (x < -3) return -1;
    float x2 = x * x;
    return x * (27 + x2) / (27 + 9 * x2);
}
#if defined(OFS_RAMCODE) && OFS_RAMCODE
OFS_FN static inline float vd_sqrt(float x)               /* (Overfall FM) Tuna's sqrtf (tuna_libm.c), here in RAM */
{
    if (x <= 0) return 0;
    union { float f; uint32_t u; } b = {x};
    b.u = 0x1FBD1DF5u + (b.u >> 1);
    float y = b.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}
#else
OFS_FN static inline float vd_sqrt(float x) { return x <= 0 ? 0 : __builtin_sqrtf(x); }
#endif
OFS_FN static inline float vd_mtof(float n) { return 440.0f * vd_exp2((n - 69.0f) / 12.0f); }
OFS_FN static inline float vd_coef(float s, float sr) { return s <= 0 ? 0 : vd_exp2(-1.442695f / (s * sr)); }
typedef struct { uint32_t s; } vd_noise;
OFS_FN static inline float vd_noise_next(vd_noise *n)
{
    uint32_t x = n->s ? n->s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    n->s = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}
OFS_FN static inline float vd_blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
OFS_FN static inline float vd_saw(float ph, float dt) { return 2.0f * ph - 1.0f - vd_blep(ph, dt); }
OFS_FN static inline float vd_square(float ph, float dt)
{
    float v = ph < 0.5f ? 1.0f : -1.0f, p2 = ph + 0.5f;
    if (p2 >= 1.0f) p2 -= 1.0f;
    return v + vd_blep(ph, dt) - vd_blep(p2, dt);
}
typedef struct { float ic1, ic2; } vd_svf;
typedef struct { float lp, bp, hp; } vd_svf_out;
typedef struct { float k, a1, a2, a3; } vd_svf_c;
OFS_FN static void vd_svf_set(vd_svf_c *c, float fc, float q, float sr)
{
    fc = vd_clamp(fc, 10.0f, sr * 0.45f);
    float ph = fc / sr * 0.5f, g = vd_sin(ph) / vd_sin(ph + 0.25f);
    c->k = 1.0f / (q > 0.3f ? q : 0.3f);
    c->a1 = 1.0f / (1.0f + g * (g + c->k)); c->a2 = g * c->a1; c->a3 = g * c->a2;
}
OFS_FN static inline vd_svf_out vd_svf_tick(vd_svf *f, const vd_svf_c *c, float in)
{
    float v3 = in - f->ic2, v1 = c->a1 * f->ic1 + c->a2 * v3, v2 = f->ic2 + c->a2 * f->ic1 + c->a3 * v3;
    f->ic1 = 2.0f * v1 - f->ic1; f->ic2 = 2.0f * v2 - f->ic2;
    vd_svf_out o = {v2, v1, in - c->k * v1 - v2};
    return o;
}
typedef struct { float level, a_inc, d_coef, r_coef, sustain; int stage; } vd_env;   /* 0 off 1 a 2 d 3 r */
OFS_FN static void vd_env_set(vd_env *e, float a, float d, float s, float r, float sr)
{
    e->a_inc = a > 0.0005f ? 1.0f / (a * sr) : 1.0f;
    e->d_coef = vd_coef(d / 3.0f, sr);
    e->r_coef = vd_coef(r / 3.0f, sr);
    e->sustain = s;
}
OFS_FN static inline void vd_env_gate(vd_env *e, int on) { e->stage = on ? 1 : (e->stage ? 3 : 0); }
OFS_FN static inline float vd_env_next(vd_env *e)
{
    switch (e->stage) {
    case 1: e->level += e->a_inc; if (e->level >= 1.0f) { e->level = 1.0f; e->stage = 2; } break;
    case 2: e->level = e->sustain + (e->level - e->sustain) * e->d_coef; break;
    case 3: e->level *= e->r_coef; if (e->level < 0.0001f) { e->level = 0; e->stage = 0; } break;
    default: e->level = 0;
    }
    return e->level;
}
/* (Overfall FM, CPU) m samples of an envelope at once, as m calls of vd_env_next (the decay's and the release's
 * coefficient to the m-th power, the attack's line to its top and the decay on from there): for one read once a
 * sub-block only (ANALOG's filter envelope), not a sample */
OFS_FN static inline float vd_pow_n(float c, int m)
{
    float r = 1.0f;
    while (m) { if (m & 1) r *= c; c *= c; m >>= 1; }
    return r;
}
OFS_FN static inline void vd_env_skip(vd_env *e, int m)
{
    if (e->stage == 1) {
        int k = e->a_inc > 0.0f ? (int)((1.0f - e->level) / e->a_inc) + 1 : m + 1;   /* (the steps to the top) */
        if (k > m) { e->level += e->a_inc * (float)m; return; }
        e->level = 1.0f;
        e->stage = 2;
        m -= k;
    }
    if (e->stage == 2) e->level = e->sustain + (e->level - e->sustain) * vd_pow_n(e->d_coef, m);
    else if (e->stage == 3) {
        e->level *= vd_pow_n(e->r_coef, m);
        if (e->level < 0.0001f) { e->level = 0; e->stage = 0; }
    } else if (e->stage == 0) e->level = 0;
}
OFS_FN static inline float of_lerp(float a, float b, float t) { return a + (b - a) * t; }
OFS_FN static inline float of_pole(float x)
{
    return x > -0.02f ? 1.0f + x * (1.0f + x * (0.5f + x * 0.16666667f)) : vd_exp2(x * 1.4426950f);
}

/* ---- Overfall's patches (of_core.h) ---- */
typedef struct {
    uint8_t wave1, wave2;
    float tune2, detune, mix2, noise, cutoff, res, env_amt, fa, fd, fs, fr, aa, ad, as, ar, drive, glide;
} ofs_an;
typedef struct {
    uint8_t algo;
    float ratio[4], level[4], decay[4], sustain[4], feedback, attack, release, vel_bright;
} ofs_fm;
enum { OPM_STRING, OPM_BLOWN, OPM_MARIMBA, OPM_VIBES, OPM_BELL, OPM_KALIMBA, OPM_RAIN, OPM_DROPS, OPM_FALLS, OPM_THUNDER,
       OPM_SLEIGH, OPM_HANDBELL, OPM_CHURCH, OPM_CELESTA, OPM_EGTR, OPM_DGTR, OPM_SCRATCH, OPM_PIANO, OPM_PAN, OPM_COUNT };
OFS_FN static inline __attribute__((always_inline)) int opm_str(int t) { return t == OPM_STRING || t == OPM_EGTR || t == OPM_DGTR || t == OPM_PIANO; }
OFS_FN static inline __attribute__((always_inline)) int opm_nature(int t) { return t >= OPM_RAIN && t <= OPM_THUNDER; }
typedef struct { uint8_t type; float decay, bright, body, hard, detune, release, vib; } ofs_pm;
typedef struct {
    uint8_t table;
    float pos, pos_env, pos_decay, lfo_rate, lfo_pos, detune, cutoff, res, env_amt, aa, ad, as, ar;
} ofs_wt;
enum { OME_STRINGS, OME_FLUTE, OME_CHOIR, OME_BRASS, OME_N };
typedef struct { uint8_t tape; float tone, wobble, age, attack, length, release; uint8_t vel; } ofs_me;
enum { OFE_AN, OFE_FM, OFE_PM, OFE_WT, OFE_ME };
typedef struct {
    uint8_t engine;
    union { ofs_an an; ofs_fm fm; ofs_pm pm; ofs_wt wt; ofs_me me; } p;
} ofs_patch;

#define OFS(name, role, e, b0, b1, b2, f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, \
            f18, f19) OFS_##e(b0, b1, b2, f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, \
                              f18, f19),
#define OFS_OFE_AN(b0, b1, b2, f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19) \
    {OFE_AN, .p.an = {(uint8_t)(b0), (uint8_t)(b1), f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16}}
#define OFS_OFE_FM(b0, b1, b2, f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19) \
    {OFE_FM, .p.fm = {(uint8_t)(b0), {f0, f1, f2, f3}, {f4, f5, f6, f7}, {f8, f9, f10, f11}, {f12, f13, f14, f15}, f16, f17, \
                      f18, f19}}
#define OFS_OFE_PM(b0, b1, b2, f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19) \
    {OFE_PM, .p.pm = {(uint8_t)(b0), f0, f1, f2, f3, f4, f5, f6}}
#define OFS_OFE_WT(b0, b1, b2, f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19) \
    {OFE_WT, .p.wt = {(uint8_t)(b0), f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12}}
#define OFS_OFE_ME(b0, b1, b2, f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19) \
    {OFE_ME, .p.me = {(uint8_t)(b0), f0, f1, f2, f3, f4, f5, (uint8_t)(b1)}}
static const ofs_patch OFS_PATCH[] = {
#include "sa_ofsounds.inc"
#define OFSX(n, r, v, gl, vb, w, rv, dl, ...) OFS(n, r, __VA_ARGS__)
#include "sa_ofsounds_port.inc"   /* (Sardine's sounds as OVERFALL patches) */
#include "sa_ofsounds_orch.inc"   /* (the orchestra) */
#undef OFSX
};
#undef OFS
#define OFS_NPATCH ((int)(sizeof OFS_PATCH / sizeof OFS_PATCH[0]))
/* each sound's level trim, half-dB steps (measured: tests/sa_ofsynth_test.c --trims), so the list plays at one loudness */
static const int8_t OFS_TRIM[] = {
#include "sa_oftrim.inc"
};
/* (Overfall FM) how the orchestra plays, its sounds being the last ones: the vibrato (cents, its rate in 0.1 Hz, in after
 * so many 10 ms, full half a second on; the brightness goes with it), the slide into the note (cents from below, - from
 * above) and how much duller it starts (%), both gone after so many ms */
typedef struct { uint8_t vib, rate, after; int8_t scoop; uint8_t dull; uint16_t in; } ofs_x;
static const ofs_x OFS_X[] = {
    {13, 53, 38, 38, 62, 70},  /* TRUMPET */
    {11, 55, 38, 30, 45, 60},  /* MUTED TRUMPET */
    {12, 48, 45, 55, 62, 95},  /* TROMBONE */
    {6, 46, 60, 25, 55, 110},  /* FRENCH HORN */
    {5, 45, 60, 25, 55, 90},  /* TUBA */
    {14, 57, 25, 12, 40, 40},  /* PICCOLO */
    {9, 50, 35, 18, 40, 40},  /* RECORDER */
    {12, 54, 30, 15, 35, 55},  /* OBOE */
    {11, 50, 35, 15, 35, 65},  /* ENGLISH HORN */
    {8, 48, 40, 15, 35, 60},  /* BASSOON */
    {5, 48, 50, 12, 45, 60},  /* BASS CLARINET */
    {15, 50, 28, 45, 45, 75},  /* SAXOPHONE */
    {17, 58, 22, 18, 30, 90},  /* SOLO VIOLIN */
    {15, 55, 25, 18, 30, 100},  /* VIOLA */
    {14, 52, 34, 18, 30, 180},  /* CELLO */
    {8, 48, 35, 15, 30, 110},  /* CONTRABASS */
    {0, 0, 0, 0, 0, 0},  /* PIZZICATO */
    {0, 0, 0, 0, 0, 0},  /* XYLOPHONE */
    {0, 0, 0, 0, 0, 0},  /* GLOCKENSPIEL */
    {0, 0, 0, -28, 0, 90},  /* TIMPANI */
    {0, 0, 0, 0, 0, 0},  /* TUBULAR BELLS */
    {0, 0, 0, 0, 45, 60},  /* PIPE ORGAN */
    {0, 0, 0, 0, 0, 0},  /* LUTE */
    {0, 0, 0, 0, 0, 0},  /* CLASSIC GUITAR */
    {0, 0, 0, 0, 0, 0},  /* STEEL DRUM */
    {10, 56, 12, 20, 40, 60},  /* HARMONICA */
    {0, 0, 0, 0, 30, 70},  /* ACCORDION */
    {0, 0, 0, -45, 0, 170},  /* SITAR */
    {0, 0, 0, 0, 0, 0},  /* GAMELAN */
    {8, 45, 40, 0, 50, 600},  /* GLASS CHOIR */
    {0, 0, 0, 0, 0, 0},  /* SOLID BASS */
    {0, 0, 0, 0, 0, 0},  /* COSMO BRASS */
};
/* (0.7) the same for sounds that are not last, by their place in the list, and what the orchestra's rows have no room for:
 * trm a tremolo (%, at the vibrato's rate and after), air the breath in the held note, chf the chiff it starts with (a
 * breath on its octave, gone in 60 ms), rot an organ's rotor (cents; slow, held longer than after it spins up), r1 r2 two
 * more drawbars (16ths of the note), lay how loud; fal: instead a struck layer (a piano's other strings,
 * a hair sharp; a bell), half as loud after so many 0.1 s (at C4: longer below, shorter above); a bowed sound's 1: its
 * breath only as the string slips, hair and no hiss */
typedef struct { uint16_t pid; ofs_x x; uint8_t trm, air, chf, rot, r1, r2, lay, fal; } ofs_xp;
#define OFS_FLUTE 32
#define OFS_SITAR 541
static const ofs_xp OFS_XP[] = {
    {OFS_FLUTE, {4, 48, 40, -12, 0, 60}, 0, 14, 25, 0, 0, 0, 0, 0},    /* FLUTE: air, a traverso's start */
    {58, {0, 0, 0, 0, 0, 0}, 0, 0, 0, 0, 44, 86, 10, 5},         /* CELESTA: a touch of bell */
    {63, {0, 0, 0, 0, 0, 0}, 0, 0, 55, 0, 16, 32, 40, 11},        /* GRAND PIANO: the hammer's knock, its strings */
    {90, {3, 36, 45, 10, 45, 50}, 32, 4, 10, 0, 0, 0, 0, 0},       /* CLARINET: the reed's slow tremolo, held */
    {125, {0, 0, 70, 0, 0, 0}, 0, 0, 0, 15, 48, 128, 30, 0},      /* GOSPEL ORGAN: 2 2/3' and 1', the rotor */
    {144, {9, 50, 45, 42, 85, 210}, 0, 0, 8, 0, 0, 0, 0, 0},       /* BRASS LEAD: a french horn's start */
    {398, {0, 0, 0, 0, 0, 0}, 0, 0, 45, 0, 0, 0, 0, 0},   /* SLAP: the thumb */
    {154, {24, 36, 60, 60, 40, 900}, 20, 0, 0, 0, 19, 8, 22, 0},   /* HAUNTED CHOIR: a wail, a minor third in it */
    {202, {1, 2, 0, 0, 0, 0}, 20, 0, 0, 0, 8, 16, 60, 0},   /* DARK DRONE TAPE: an octave under it */
    {276, {1, 4, 0, 0, 0, 0}, 15, 0, 0, 0, 32, 48, 34, 0},   /* BRIGHT DRONE TAPE: its octave and twelfth over it */
    {313, {1, 2, 0, 0, 0, 0}, 25, 0, 0, 0, 64, 96, 26, 0},   /* COLD DRONE TAPE: high and thin over it, as glass */
    {343, {0, 0, 0, 0, 0, 0}, 0, 0, 0, 0, 32, 48, 26, 9},   /* DREAMY PLUCK DIGI: a shimmer over it, dying away */
    {350, {3, 3, 0, 0, 0, 0}, 45, 0, 0, 0, 24, 32, 22, 0},   /* DREAMY DRONE TAPE: a fifth in it, it breathes */
    {387, {1, 45, 0, 0, 0, 0}, 70, 0, 0, 0, 8, 24, 26, 0},   /* HARD DRONE TAPE: it throbs */
    {375, {0, 0, 0, 0, 0, 0}, 0, 0, 18, 0, 8, 24, 30, 3},   /* HARD KEYS DIGI: a knock, a thump under it */
    {379, {0, 0, 0, 60, 0, 25}, 0, 0, 14, 0, 8, 16, 24, 3},   /* HARD PLUCK FM: a snap into it, a thump under it */
    {399, {14, 50, 35, 45, 30, 110}, 0, 0, 0, 0, 0, 0, 0, 0},   /* FRETLESS: slides in, sings */
    {403, {0, 0, 0, 0, 0, 0}, 0, 0, 40, 0, 16, 32, 30, 9},        /* PIANO */
    {404, {0, 0, 0, 0, 0, 0}, 0, 0, 0, 9, 64, 128, 45, 0},   /* FULL ORGAN: the rotor fast at once, 2' and 1' */
    {408, {1, 55, 0, 0, 0, 0}, 45, 0, 0, 0, 0, 0, 0, 0},   /* E-PIANO: a reed piano, its tremolo */
    {409, {4, 45, 60, 30, 62, 130}, 0, 0, 6, 0, 0, 0, 0, 0},       /* HORNS: french horns */
    {412, {0, 0, 70, 0, 0, 0}, 0, 0, 0, 15, 48, 128, 30, 0},      /* GOSPEL */
    {418, {9, 55, 18, 10, 30, 120}, 0, 1, 8, 0, 0, 0, 0, 0},   /* VIOLINS: a section's vibrato */
    {419, {4, 2, 50, 0, 0, 0}, 25, 0, 0, 0, 0, 0, 0, 0},   /* DRONE: it breathes, slowly */
    {420, {5, 45, 50, 0, 40, 500}, 20, 10, 0, 0, 0, 0, 0, 0},   /* BOWED: a bow on metal bars */
    {427, {1, 250, 0, 0, 0, 0}, 90, 0, 0, 0, 0, 0, 0, 0},   /* ROBOT: a ring modulator, near enough */
    {445, {6, 50, 40, 8, 25, 300}, 0, 12, 10, 0, 32, 48, 26, 0},   /* CHOIR AIR: breath, an octave and a twelfth over it */
    {462, {0, 0, 0, 110, 0, 70}, 0, 0, 40, 0, 0, 0, 0, 0},   /* VOX CHOP */
    {504, {13, 58, 16, 14, 25, 70}, 0, 2, 10, 0, 0, 0, 0, 0},   /* DISCO STRINGS: the bite, vibrato */
    {510, {3, 120, 10, 0, 0, 0}, 70, 0, 0, 0, 0, 0, 0, 0},   /* ROBOT CHOIR */
    {526, {17, 58, 22, 18, 30, 90}, 0, 18, 24, 0, 0, 0, 0, 1},   /* SOLO VIOLIN: the hair's rasp, its bite */
    {539, {5, 55, 25, 12, 25, 45}, 35, 3, 6, 0, 0, 0, 0, 0},   /* HARMONICA: the hand's tremolo */
    {492, {14, 9, 0, 0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0},     /* LOFI BASS: a worn tape's slow wobble */
    {376, {0, 0, 0, 0, 0, 0}, 0, 0, 12, 0, 32, 48, 26, 0},   /* HARD KEYS TAPE: an octave's edge */
    {191, {0, 0, 0, 0, 0, 0}, 0, 0, 0, 0, 8, 16, 34, 0},   /* DARK KEYS TAPE: an octave under it */
    {178, {0, 0, 0, 0, 0, 0}, 0, 0, 0, 0, 8, 12, 36, 0},   /* DARK PAD TAPE: deep, an octave under */
    {239, {0, 0, 0, 0, 0, 0}, 15, 0, 0, 0, 8, 16, 60, 0},   /* WARM DRONE TAPE: a hum, few voices */
    {512, {12, 8, 0, 0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0},   /* DUSTY KEYS: it drifts */
    {16, {4, 5, 0, 0, 0, 0}, 30, 0, 0, 0, 0, 0, 0, 0},   /* FM PAD: it moves, slowly */
    {416, {4, 52, 0, 0, 0, 0}, 25, 0, 0, 0, 32, 64, 30, 0},   /* SHIMMER: octaves up, they sparkle */
    {68, {11, 46, 40, 0, 0, 0}, 12, 0, 0, 0, 0, 0, 0, 0},   /* LULLABY: a gentle vibrato */
    {252, {0, 0, 0, 0, 0, 0}, 0, 14, 10, 0, 80, 96, 50, 0},   /* BRIGHT PAD TAPE: thin and high, some air */
    {461, {24, 58, 22, 35, 30, 140}, 0, 10, 12, 0, 0, 0, 0, 1},   /* STRING LEAD: a bow, its vibrato */
    {471, {35, 28, 5, 0, 0, 0}, 40, 0, 0, 0, 0, 0, 0, 0},   /* TORNADO: it swirls */
    {77, {8, 48, 35, 20, 0, 90}, 0, 0, 0, 0, 0, 0, 0, 0},   /* SMOOTH OPERATOR: a slight vibrato */
    {456, {0, 0, 0, 120, 0, 110}, 0, 0, 0, 0, 0, 0, 0, 0},   /* RUBBER: bends up into the note */
    {88, {6, 45, 40, 25, 0, 60}, 0, 22, 35, 0, 0, 0, 0, 0},   /* OCARINA: breath, a chiff */
    {516, {12, 48, 45, 120, 75, 160}, 0, 0, 6, 0, 0, 0, 0, 0},   /* TROMBONE: the slide, opening up */
    {522, {16, 46, 25, 20, 40, 130}, 12, 3, 5, 0, 0, 0, 0, 0},   /* ENGLISH HORN: mournful */
    {523, {4, 45, 50, 10, 15, 40}, 0, 2, 16, 0, 8, 16, 26, 0},   /* BASSOON: a dry reed, an octave's body */
    {525, {17, 52, 22, 60, 45, 90}, 12, 14, 20, 0, 0, 0, 0, 0},   /* SAXOPHONE: breath and growl */
    {521, {14, 57, 20, 10, 20, 40}, 10, 0, 4, 0, 0, 0, 0, 0},   /* OBOE: thin, piercing */
    {527, {16, 52, 28, 22, 40, 130}, 0, 6, 12, 0, 0, 0, 0, 0},   /* VIOLA */
};
#define OFS_NXP ((int)(sizeof OFS_XP / sizeof OFS_XP[0]))
#define OFS_XBASE (OFS_NPATCH - (int)(sizeof OFS_X / sizeof OFS_X[0]))
_Static_assert(sizeof OFS_TRIM == OFS_NPATCH, "a trim per sound: run tests/sa_ofsynth_test.c --trims");

/* ---- a voice (Overfall's of_voice, without the sample and the grains) ---- */
typedef struct {
    uint8_t active, held, note, pm_type;
    float vel, freq;
    uint32_t age;
    float ph1, ph2;
    vd_svf flt; vd_svf_c fc;
    vd_env amp, fenv;
    vd_noise nz;
    float oph[4], oenv[4], fb_prev;
    int32_t pm_w; float pm_lp, pm_lp2, pm_t, pm_len;
    float md[4][2], mc[4][2], mg[4];
    int16_t pid;                                  /* the patch it plays (another one: it ends) */
    uint8_t kill;                                 /* (the side's, dropped under load: the blocks left of its fade, OFS_KILL) */
    uint8_t take, tn, tv;                         /* (a slow sound's voice taken over: ofs_taken) */
    float gain;                                   /* its trim */
    float xt, xp;                                 /* (OFS_X: how long it sounds, s; its vibrato's phase) */
    float hy;                                     /* (Overfall FM) at half rate: the last sample computed (between) */
    union { int16_t s[OFS_PN]; float f[OFS_PN / 2]; } b;   /* the string's or the pipe's line; nature's state */
} ofs_voice_t;
/* OFS_XP's state, where the engine has none of its own: FM's operators' phases elsewhere, PHYSICAL's modes in FM */
#define OFS_XQ(o, e) ((e) == OFE_FM ? (o)->mg : (o)->oph)
#define OFS_XQG(o, e) ((e) == OFE_FM ? &(o)->md[0][0] : &(o)->oenv[0])
ENG_MEM_FITS("OVERFALL", sizeof(ofs_voice_t) * OFS_POLY);
#define OFS_NP (NPART + 2)                       /* (Overfall FM: Felucca's parts, then ARP and SFX, the side's) */
static uint32_t ofs_clock[OFS_NP];                /* samples, a part's (REELTAPE's springs: differences only, so a wrap
                                                  * after 27 hours is harmless) */
static float ofs_wow[OFS_NP][2];                  /* REELTAPE's motor: its two slow phases, in turns, kept within 0..1 (as
                                                  * Overfall's from its clock, which loses its fractions after hours) */
static uint32_t ofs_ages;

/* ---- (Overfall FM) ten notes: a voice without a line (a string's, a pipe's, nature's: PHYSICAL's) is its head alone, so
 * voices 6..10 live in the first voice's line, no memory more. One or the other: ofs_xon, a part's, 1: the heads there */
#define OFS_HEAD __builtin_offsetof(ofs_voice_t, b)
_Static_assert(OFS_HEAD % 4u == 0u && OFS_HEAD * (OFS_POLY10 - OFS_POLY) <= sizeof(((ofs_voice_t *)0)->b), "voices 6..10 in a line");
static uint8_t ofs_xon[NPART];
/* (Overfall FM) ten notes on a string (ofs_xon 2): the part's strings at half rate, each voice's line its first OFS_HPN
 * samples; voices 6..10 in the rest of the first five's lines, a head and a line each (ofs_to_half) */
#define OFS_HPN 446
_Static_assert(OFS_HPN * 4 + OFS_HEAD <= sizeof(((ofs_voice_t *)0)->b) && OFS_HPN * 2 % 4 == 0, "two half lines and a head in a line");
static uint8_t ofs_h2;                            /* the voice playing or starting: its part's strings at half rate */
OFS_FN static inline __attribute__((always_inline)) ofs_voice_t *ofs_extra(uint32_t p, uint32_t i)
{
    if (ofs_xon[p] == 2) return (ofs_voice_t *)(void *)((uint8_t *)&((ofs_voice_t *)ENG_MEM(p))[i - OFS_POLY].b + OFS_HPN * 2);
    return (ofs_voice_t *)(void *)((uint8_t *)ENG_MEM(p) + OFS_HEAD * (i - OFS_POLY + 1u));
}
OFS_FN static inline __attribute__((always_inline)) int ofs_line(const ofs_patch *pp)    /* its voices need their line */
{
    return pp->engine == OFE_PM && (opm_str(pp->p.pm.type) || pp->p.pm.type == OPM_BLOWN || opm_nature(pp->p.pm.type));
}
OFS_FN static inline __attribute__((always_inline)) int ofs_tenstr(const ofs_patch *pp)   /* a string: ten at half rate */
{
    return pp->engine == OFE_PM && opm_str(pp->p.pm.type);
}

OFS_FN static ofs_voice_t *ofs_voice_of(track_t *t, voice_t *v)
{
    if (t < &trk[0] || t >= &trk[NPART]) return 0;
    uint32_t i = (uint32_t)(v - t->v), p = (uint32_t)(t - trk);
    if (i < OFS_POLY) return (ofs_voice_t *)ENG_MEM(p) + i;
    return i < OFS_POLY10 && ofs_xon[p] ? ofs_extra(p, i) : 0;
}
/* ---- (Overfall FM) a track's sound edited (sa_px.h): its patch copied and changed, kept per slot (the three synth
 * tracks, then ARP and SFX); the glue sets it, the voices of that slot playing that patch take it ---- */
#include <stddef.h>
#include <stdbool.h>
#include "sa_px.h"
#define OFS_PXO(f) ((uint16_t)offsetof(ofs_patch, f))
#define OFS_PXB 0x8000u                                /* (a byte field: an enum) */
static const uint16_t OFS_PX_AN[] = {OFS_PXO(p.an.wave1) | OFS_PXB, OFS_PXO(p.an.wave2) | OFS_PXB, OFS_PXO(p.an.mix2),
    OFS_PXO(p.an.tune2), OFS_PXO(p.an.detune), OFS_PXO(p.an.noise), OFS_PXO(p.an.glide), OFS_PXO(p.an.cutoff),
    OFS_PXO(p.an.res), OFS_PXO(p.an.drive), OFS_PXO(p.an.env_amt), OFS_PXO(p.an.fa), OFS_PXO(p.an.fd), OFS_PXO(p.an.fs),
    OFS_PXO(p.an.fr), OFS_PXO(p.an.aa), OFS_PXO(p.an.ad), OFS_PXO(p.an.as), OFS_PXO(p.an.ar)};
static const uint16_t OFS_PX_FM[] = {OFS_PXO(p.fm.algo) | OFS_PXB, OFS_PXO(p.fm.feedback), OFS_PXO(p.fm.vel_bright),
    OFS_PXO(p.fm.ratio[0]), OFS_PXO(p.fm.ratio[1]), OFS_PXO(p.fm.ratio[2]), OFS_PXO(p.fm.ratio[3]),
    OFS_PXO(p.fm.level[0]), OFS_PXO(p.fm.level[1]), OFS_PXO(p.fm.level[2]), OFS_PXO(p.fm.level[3]),
    OFS_PXO(p.fm.decay[0]), OFS_PXO(p.fm.decay[1]), OFS_PXO(p.fm.decay[2]), OFS_PXO(p.fm.decay[3]),
    OFS_PXO(p.fm.sustain[0]), OFS_PXO(p.fm.sustain[1]), OFS_PXO(p.fm.sustain[2]), OFS_PXO(p.fm.sustain[3]),
    OFS_PXO(p.fm.attack), OFS_PXO(p.fm.release)};
static const uint16_t OFS_PX_PM[] = {OFS_PXO(p.pm.type) | OFS_PXB, OFS_PXO(p.pm.bright), OFS_PXO(p.pm.body),
    OFS_PXO(p.pm.hard), OFS_PXO(p.pm.detune), OFS_PXO(p.pm.vib), OFS_PXO(p.pm.decay), OFS_PXO(p.pm.release)};
static const uint16_t OFS_PX_WT[] = {OFS_PXO(p.wt.table) | OFS_PXB, OFS_PXO(p.wt.pos), OFS_PXO(p.wt.detune),
    OFS_PXO(p.wt.pos_env), OFS_PXO(p.wt.pos_decay), OFS_PXO(p.wt.lfo_rate), OFS_PXO(p.wt.lfo_pos), OFS_PXO(p.wt.cutoff),
    OFS_PXO(p.wt.res), OFS_PXO(p.wt.env_amt), OFS_PXO(p.wt.aa), OFS_PXO(p.wt.ad), OFS_PXO(p.wt.as), OFS_PXO(p.wt.ar)};
static const uint16_t OFS_PX_ME[] = {OFS_PXO(p.me.tape) | OFS_PXB, OFS_PXO(p.me.tone), OFS_PXO(p.me.wobble),
    OFS_PXO(p.me.age), OFS_PXO(p.me.attack), OFS_PXO(p.me.length), OFS_PXO(p.me.release), OFS_PXO(p.me.vel) | OFS_PXB};
_Static_assert(PX_LEN(OFS_PX_AN) == PX_LEN(PXD_AN) && PX_LEN(OFS_PX_FM) == PX_LEN(PXD_FM) &&
               PX_LEN(OFS_PX_PM) == PX_LEN(PXD_PM) && PX_LEN(OFS_PX_WT) == PX_LEN(PXD_WT) &&
               PX_LEN(OFS_PX_ME) == PX_LEN(PXD_ME), "a parameter each");
/* (the sound pages' editing, ofs_px_map to ofs_px_set: in the flash, no OFS_FN, beside memcpy; ofs_px_slot and ofs_pp
 * always inlined into both) */
static const uint16_t *ofs_px_map(int e, int *n)
{
    switch (e) {
    case OFE_AN: *n = PX_LEN(OFS_PX_AN); return OFS_PX_AN;
    case OFE_FM: *n = PX_LEN(OFS_PX_FM); return OFS_PX_FM;
    case OFE_PM: *n = PX_LEN(OFS_PX_PM); return OFS_PX_PM;
    case OFE_WT: *n = PX_LEN(OFS_PX_WT); return OFS_PX_WT;
    case OFE_ME: *n = PX_LEN(OFS_PX_ME); return OFS_PX_ME;
    default: *n = 0; return 0;
    }
}
#define OFS_PXSLOTS 5                                  /* LEAD CHORD BASS (their tracks), ARP SFX (the sides) */
static ofs_patch ofs_px[OFS_PXSLOTS] __attribute__((section(".pool")));
static uint16_t ofs_px_on[OFS_PXSLOTS];               /* the patch + 1 it holds (0: none) */
OFS_FN static inline __attribute__((always_inline)) int ofs_px_slot(int part)                /* a voice's part (0..NPART-1 tracks, NPART + side) */
{
    return part < 3 ? part : part >= NPART && part < NPART + 2 ? 3 + part - NPART : -1;
}
OFS_FN static inline __attribute__((always_inline)) const ofs_patch *ofs_pp(int part, int pid)
{
    int k = ofs_px_slot(part);
    return k >= 0 && ofs_px_on[k] == (uint16_t)(pid + 1) ? &ofs_px[k] : &OFS_PATCH[pid];
}
/* a parameter's value in patch pid as it is made (the screen's starting point) */
__attribute__((unused)) static float ofs_px_get(int pid, int i)
{
    int n;
    pid = clamp(pid, 0, OFS_NPATCH - 1);
    const uint16_t *m = ofs_px_map(OFS_PATCH[pid].engine, &n);
    if (!m || i < 0 || i >= n) return 0.0f;
    const uint8_t *b = (const uint8_t *)&OFS_PATCH[pid] + (m[i] & 0x7FFFu);
    if (m[i] & OFS_PXB) return (float)*b;
    float f;
    memcpy(&f, b, sizeof f);
    return f;
}
/* slot k plays patch pid with the edits v (SA_PX_N bytes, 0 its own); none (v 0, or every byte 0): as made */
__attribute__((unused)) static void ofs_px_set(int k, int pid, const uint8_t *v)
{
    if ((unsigned)k >= OFS_PXSLOTS) return;
    int n, any = 0, nd;
    pid = clamp(pid, 0, OFS_NPATCH - 1);
    const uint16_t *m = ofs_px_map(OFS_PATCH[pid].engine, &n);
    const sa_pxd *d = sa_px_list(OFS_PATCH[pid].engine, &nd);
    for (int i = 0; v && m && i < n; ++i) any |= v[i];
    if (!any) { ofs_px_on[k] = 0; return; }
    ofs_px_on[k] = 0;                                  /* (the voices on the preset while it is made) */
    ofs_px[k] = OFS_PATCH[pid];
    for (int i = 0; i < n && i < nd; ++i) {
        if (!v[i]) continue;
        float x = sa_px_val(&d[i], v[i]);
        uint8_t *b = (uint8_t *)&ofs_px[k] + (m[i] & 0x7FFFu);
        if (m[i] & OFS_PXB) *b = (uint8_t)(x + 0.5f);
        else memcpy(b, &x, sizeof x);
    }
    ofs_px_on[k] = (uint16_t)(pid + 1);
}
OFS_FN static inline const ofs_patch *ofs_patch_of(const track_t *t)
{
    return ofs_pp((int)(t - trk) % NPART, clamp(t->p[P_E0], 0, OFS_NPATCH - 1));
}

OFS_FN static inline __attribute__((always_inline)) int ofs_ten(const track_t *t)        /* ten notes: LEAD and CHORDS (parts 0, 1) */
{
    const ofs_patch *pp = ofs_patch_of(t);
    return t - trk < 2 && (!ofs_line(pp) || ofs_tenstr(pp));
}

/* ---- the wavetables ---- */
#define OWT_F 8
#define OWT_N 256
OFS_FN static inline float owt_read(const int16_t *w, float ph)
{
    float p = ph * OWT_N;
    int i = (int)p;
    float f = p - i, a = w[i & (OWT_N - 1)];
    return (a + (w[(i + 1) & (OWT_N - 1)] - a) * f) * (1.0f / 32767.0f);
}
OFS_FN static inline const int16_t *owt_tab(int t, int f, int lvl) { return OFS_WT[t & 7][f & 7][lvl ? 1 : 0]; }
OFS_FN static inline int owt_lvl(float pf) { return pf * 64.0f < OFS_SR * 0.45f ? 0 : 1; }

/* ---- ANALOG (of_synth.h) ---- */
OFS_FN static inline float oan_wave(int w, float ph, float dt)
{
    switch (w) {
    case 0: return vd_saw(ph, dt);
    case 1: return vd_square(ph, dt);
    case 2: { float t = ph < 0.5f ? ph : 1.0f - ph; return 4.0f * t - 1.0f; }
    default: return vd_sin(ph);
    }
}
/* (Overfall FM) the track's RESO and ENV on the sound being rendered: -1..+1, 0 the sound as made (RESO 30, ENV 50).
 * RESO: ANALOG and WAVETABLE the filter's resonance, FM the edge (the modulators' depth, the feedback), PHYSICAL the ring; ENV: ANALOG and WAVETABLE how
 * far the filter (and the wave) sweeps on a note, FM how fast the brightness falls after the attack, PHYSICAL how hard
 * the note is struck */
static float ofs_mr, ofs_menv;
OFS_FN static void ofs_macros(int reso, int env)
{
    ofs_mr = reso >= 30 ? (float)(reso - 30) * (1.0f / 70.0f) : (float)(reso - 30) * (1.0f / 30.0f);
    ofs_menv = (float)(env - 50) * (1.0f / 50.0f);
}
OFS_FN static float ofs_res_of(float res)                /* a filter's resonance 0..1, RESO on it */
{
    float r = res * vd_exp2(ofs_mr * 1.5f) + (ofs_mr > 0.0f ? ofs_mr * 0.5f : 0.0f);
    return r > 1.4f ? 1.4f : r;
}
OFS_FN static float ofs_env_of(float amt)                /* a filter envelope's reach (octaves), ENV on it */
{
    float a = amt * (1.0f + ofs_menv) + (ofs_menv > 0.0f ? ofs_menv * 2.0f : 0.0f);
    return a < 0.0f ? 0.0f : a;
}
/* (Overfall FM, CPU) half rate: BASS's and PAD's tracks (the glue sets it a block, by ROLE): their ANALOG and
 * WAVETABLE voices computed every other sample (the oscillators twice the step, the filter set for 22 kHz, its top
 * 9.9 kHz), the samples between the halfway of the two either side; the envelopes still a sample each. Half the work, a
 * bass's or a pad's sound under 10 kHz as it was */
static volatile uint8_t ofs_half[6];
OFS_FN static void oan_render(ofs_voice_t *v, const ofs_an *p, float fb, float *out, int n, int half)
{
    const float env_amt = ofs_env_of(p->env_amt), res = ofs_res_of(p->res);
    float bright = vd_exp2((fb - 0.5f) * 2.5f);
    float d2 = vd_exp2((p->tune2 + p->detune * 0.01f) / 12.0f);
    float keytrk = vd_exp2((v->note - 60) * 0.5f / 12.0f);
    float m1 = 1.0f - 0.5f * p->mix2, m2 = p->mix2;
    float drive = 1.0f + 3.0f * p->drive;
    for (int s0 = 0; s0 < n; s0 += OFS_SUB) {
        int m = n - s0 < OFS_SUB ? n - s0 : OFS_SUB;
        float fe = v->fenv.level;
        float cut = p->cutoff * keytrk * bright * vd_exp2(env_amt * fe * (0.6f + 0.4f * v->vel));
        float sr = half ? OFS_SR * 0.5f : OFS_SR;
        cut = vd_clamp(cut, 30.0f, sr * 0.45f);
        vd_svf_set(&v->fc, cut, 0.5f + res * 6.0f, sr);
        float dt1 = v->freq / sr, dt2 = v->freq * d2 / sr;
        vd_env_skip(&v->fenv, m);                  /* ((Overfall FM, CPU) the filter's envelope: read once a sub-block,
                                                    * stepped so: m samples at once, not each) */
        for (int i = 0; i < m; i += 1 + half) {
            float x = oan_wave(p->wave1, v->ph1, dt1) * m1;
            if (m2 != 0.0f) x += oan_wave(p->wave2, v->ph2, dt2) * m2;   /* ((CPU) BLEND at 0: no second oscillator) */
            if (p->noise > 0.0f) x += vd_noise_next(&v->nz) * p->noise;
            v->ph1 += dt1; if (v->ph1 >= 1.0f) v->ph1 -= 1.0f;
            v->ph2 += dt2; if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
            vd_svf_out o = vd_svf_tick(&v->flt, &v->fc, x);
            float a = vd_env_next(&v->amp);
            float y = o.lp;
            if (p->drive > 0.0f) y = vd_tanh(y * drive) / drive * 1.4f;
            y *= v->vel * 0.42f;
            if (half) {                            /* (the one between, then this one) */
                out[s0 + i] += (v->hy + y) * 0.5f * a;
                float a2 = vd_env_next(&v->amp);
                if (i + 1 < m) out[s0 + i + 1] += y * a2;
                v->hy = y;
            } else out[s0 + i] += y * a;
        }
    }
    if (!v->amp.stage) v->active = 0;
}

static float ofs_xd = 1.0f;                       /* (OFS_X) the modulators' depth now: duller as the note starts */
/* ---- FM (of_synth.h) ---- */
OFS_FN static void ofm_render(ofs_voice_t *v, const ofs_fm *p, float fb, float *out, int n)
{
    float bright = 0.4f + 1.2f * vd_clamp(fb, 0.0f, 1.2f);
    v->ph2 += (v->vel - v->ph2) * 0.08f;           /* (a new note's velocity on a voice sounding: over ~10 ms) */
    float depth = bright * (1.0f - p->vel_bright + p->vel_bright * v->ph2) * vd_exp2(ofs_mr) * ofs_xd;   /* (RESO: the edge,
                                                  * the modulators deeper or shallower, with the feedback) */
    float dts[4], dc[4];
    const float fbk = vd_clamp(p->feedback * (1.0f + ofs_mr) + (ofs_mr > 0.0f ? ofs_mr * 0.6f : 0.0f), 0.0f, 1.5f);
    for (int k = 0; k < 4; k++) {
        dts[k] = v->freq * p->ratio[k] / OFS_SR;
        dc[k] = vd_coef(k ? p->decay[k] * vd_exp2(-ofs_menv * 1.5f) : p->decay[k], OFS_SR / OFS_SUB);   /* (ENV: the
                                                  * modulators' fall, faster: a brighter attack dying down) */
    }
    for (int s0 = 0; s0 < n; s0 += OFS_SUB) {
        int m = n - s0 < OFS_SUB ? n - s0 : OFS_SUB;
        float l[4], up = 0.0f;
        if (v->fenv.stage == 1) {                  /* (started again while sounding: the operators up, not at once) */
            float left = 1.0f - v->fenv.level, st = v->fenv.a_inc * (float)m;
            if (st >= left) { up = 1.0f; v->fenv.stage = 0; } else up = st / left;
            v->fenv.level += st;
        }
        for (int k = 0; k < 4; k++) {
            if (up > 0.0f) v->oenv[k] += (1.0f - v->oenv[k]) * up;
            else v->oenv[k] = p->sustain[k] + (v->oenv[k] - p->sustain[k]) * dc[k];
            l[k] = p->level[k] * v->oenv[k] * (k ? depth : 1.0f);
        }
        for (int i = 0; i < m; i++) {            /* (Overfall, 7 Dec: OP 1's LEVEL, DECAY, SUSTAIN act, the carrier
                                                  * dying away while held: a piano, a pluck, a mallet) */
            float o4 = vd_sin(v->oph[3] + v->fb_prev * fbk) * l[3];
            v->fb_prev = o4;
            float o1, o2, o3, y;
            switch (p->algo) {
            case 0: o3 = vd_sin(v->oph[2] + o4) * l[2]; o2 = vd_sin(v->oph[1] + o3) * l[1]; o1 = vd_sin(v->oph[0] + o2) * l[0]; y = o1; break;
            case 1: o2 = vd_sin(v->oph[1]) * l[1]; o1 = vd_sin(v->oph[0] + o2) * l[0]; o3 = vd_sin(v->oph[2] + o4); y = (o1 + o3 * l[2]) * 0.7f; break;
            case 2: o2 = vd_sin(v->oph[1]) * l[1]; o3 = vd_sin(v->oph[2]) * l[2]; o1 = vd_sin(v->oph[0] + o2 + o3 + o4) * l[0]; y = o1; break;
            default: o1 = vd_sin(v->oph[0] + o4) * l[0]; o2 = vd_sin(v->oph[1] + o4); o3 = vd_sin(v->oph[2] + o4);
                     y = (o1 + o2 * l[1] + o3 * l[2]) * 0.6f; break;
            }
            for (int k = 0; k < 4; k++) { v->oph[k] += dts[k]; if (v->oph[k] >= 1.0f) v->oph[k] -= 1.0f; }
            float a = vd_env_next(&v->amp);
            out[s0 + i] += y * a * v->vel * 0.36f;
        }
    }
    if (!v->amp.stage) v->active = 0;
}

/* ---- PHYSICAL (of_engines.h) ---- */
#define OMODE_ROWS 8
static const float OMODE_RATIO[OMODE_ROWS][4] = {
    {1.0f, 3.93f, 9.54f, 16.0f}, {1.0f, 4.0f, 10.0f, 17.0f}, {1.0f, 2.756f, 5.404f, 8.933f}, {1.0f, 5.95f, 9.8f, 16.4f},
    {1.0f, 1.31f, 1.73f, 2.27f}, {1.0f, 3.01f, 4.95f, 7.62f}, {0.5f, 1.0f, 1.19f, 2.0f}, {1.0f, 2.756f, 5.404f, 8.933f}};
static const float OMODE_GAIN[OMODE_ROWS][4] = {
    {1.0f, 0.35f, 0.12f, 0.05f}, {1.0f, 0.4f, 0.15f, 0.06f}, {1.0f, 0.7f, 0.5f, 0.35f}, {1.0f, 0.25f, 0.1f, 0.04f},
    {1.0f, 0.9f, 0.8f, 0.7f}, {1.0f, 0.45f, 0.15f, 0.07f}, {0.55f, 1.0f, 0.75f, 0.6f}, {1.0f, 0.12f, 0.05f, 0.02f}};
static const float OMODE_DECAY[OMODE_ROWS][4] = {
    {1.0f, 0.35f, 0.15f, 0.08f}, {1.0f, 0.6f, 0.3f, 0.15f}, {1.0f, 0.75f, 0.55f, 0.4f}, {1.0f, 0.2f, 0.1f, 0.05f},
    {1.0f, 0.85f, 0.75f, 0.6f}, {1.0f, 0.45f, 0.25f, 0.15f}, {1.3f, 0.75f, 0.6f, 0.4f}, {1.0f, 0.22f, 0.08f, 0.04f}};
OFS_FN static inline int opm_row(int t)
{
    return t >= OPM_SLEIGH && t <= OPM_CELESTA ? 4 + t - OPM_SLEIGH : (t >= OPM_MARIMBA && t <= OPM_KALIMBA ? t - OPM_MARIMBA : 0);
}
#ifndef OPM_PAP
#define OPM_PAP 392.0f                             /* a piano's strings from here up: read by an allpass */
#endif
#define OPM_Q 16384.0f                             /* the line's int16 scale (a string: within +-1) */
#define OPM_BORE 768                               /* the pipe: its bore 0..767, its jet 768..1023 */
#define OPM_JET 256

/* nature: rain, drops, a waterfall, thunder; its state in the voice's line, as floats */
enum { NT_DROPS = 0, NT_ST = 64, NT_ECHO = 112, NT_ECHO_N = 400 };
enum { NS_HP1, NS_HP2, NS_LP1, NS_LP2, NS_LP3, NS_B1L, NS_B1B, NS_B2L, NS_B2B, NS_B3L, NS_B3B, NS_M1, NS_M1T, NS_M2, NS_M2T,
       NS_M3, NS_M3T, NS_GUST, NS_GUSTT, NS_ROLLT, NS_ROLLN, NS_WAIT, NS_CRACK, NS_BUMP, NS_EW = NS_BUMP + 16, NS_CLK };
OFS_FN static inline float ont_u(ofs_voice_t *v) { return 0.5f + 0.5f * vd_noise_next(&v->nz); }
OFS_FN static void ont_drop(float *b, float f, float tau, float amp, float rise)
{
    int k = -1;
    float q = 1e9f;
    for (int i = 0; i < 8; i++) {
        float *d = b + NT_DROPS + i * 8;
        if (d[0] == 0.0f) { k = i; break; }
        if (d[4] < q) { q = d[4]; k = i; }
    }
    float *d = b + NT_DROPS + k * 8;
    if (f > OFS_SR * 0.42f) f = OFS_SR * 0.42f;
    if (tau < 0.0008f) tau = 0.0008f;
    d[0] = 1.0f; d[1] = 0.0f; d[2] = f; d[3] = vd_exp2(vd_log2(rise) / (tau * 3.0f * OFS_SR)); d[4] = amp;
    d[5] = of_pole(-1.0f / (tau * OFS_SR));
}
OFS_FN static void ont_roll(ofs_voice_t *v, float *s, const ofs_pm *p)
{
    float len = vd_clamp(p->decay, 1.0f, 12.0f), t = 0.0f, a = 1.0f;
    s[NS_ROLLT] = 0.0f; s[NS_ROLLN] = len;
    s[NS_CRACK] = ont_u(v) < p->hard * 0.8f + 0.15f ? 0.6f + 0.4f * p->hard : 0.0f;
    for (int k = 0; k < 8; k++) {
        s[NS_BUMP + k * 2] = t; s[NS_BUMP + k * 2 + 1] = a * (0.5f + 0.5f * ont_u(v));
        t += (0.3f + 1.1f * ont_u(v)) * len / 8.0f;
        a *= 0.62f + 0.4f * ont_u(v);
        if (a > 1.0f) a = 1.0f;
    }
}
OFS_FN static void ont_on(ofs_voice_t *v, const ofs_pm *p, int fresh)
{
    float *b = v->b.f, *s = b + NT_ST;
    if (fresh) {
        for (int i = 0; i < OFS_PN / 2; i++) b[i] = 0.0f;
        v->nz.s = 0x2545F491u ^ (v->age * 2654435761u); v->pm_w = 0; v->pm_t = 0.0f;
        s[NS_WAIT] = 1e9f; s[NS_ROLLT] = 1e9f;
        for (int k = NS_M1; k <= NS_M3T; k++) s[k] = 0.5f;
        s[NS_GUST] = s[NS_GUSTT] = 0.5f;
    }
    if (p->type == OPM_THUNDER) ont_roll(v, s, p);
    if (p->type == OPM_DROPS)
        ont_drop(b, v->freq * 1.96f * vd_exp2((ont_u(v) - 0.5f) * p->detune * 0.02f), vd_clamp(p->decay * 0.02f, 0.004f, 0.3f),
                0.6f + 0.4f * v->vel, 1.03f + 0.06f * p->bright);
}
OFS_FN static void ont_render(ofs_voice_t *v, const ofs_pm *p, float fb, float *out, int n)
{
    float *b = v->b.f, *s = b + NT_ST;
    float bright = vd_clamp(p->bright + (fb - 0.5f) * 0.6f, 0.0f, 1.0f);
    float pf = v->freq, kt = vd_sqrt(pf / 261.63f);
    float hard = vd_clamp(p->hard, 0.0f, 1.0f), body = vd_clamp(p->body, 0.0f, 1.0f);
    const float inv = 1.0f / OFS_SR;
#define NT_LP(fc) (6.2831853f * (fc) * inv > 0.9f ? 0.9f : 6.2831853f * (fc) * inv)
#define NT_SVF(fc) vd_clamp(2.0f * vd_sin(vd_clamp((fc) * inv, 0.0f, 0.24f) * 0.5f), 0.0f, 0.55f)
    float rate = 0.0f, ctau = 0.004f;
    switch (p->type) {
    case OPM_RAIN: rate = 30.0f + 900.0f * hard * vd_sqrt(hard); break;
    case OPM_DROPS: s[NS_GUST] -= (float)n * inv; ctau = vd_clamp(p->decay * 0.02f, 0.004f, 0.3f); break;
    case OPM_FALLS: rate = 60.0f + 400.0f * hard; break;
    default: break;
    }
    if (p->type == OPM_DROPS && s[NS_GUST] <= 0.0f && v->amp.stage != 3) {   /* (0.7) held: more drops, softer, evenly, on the note
                                                    * or its octave (they fell anywhere, up to a fifth off) */
        float u = ont_u(v);
        s[NS_GUST] = (0.94f + 0.12f * ont_u(v)) / (0.4f + 10.0f * hard * hard);
        ont_drop(b, pf * (u < 0.6f ? 1.96f : 3.92f) * vd_exp2((ont_u(v) - 0.5f) * p->detune * 0.02f), ctau, 0.3f + 0.25f * ont_u(v),
                 1.03f + 0.06f * p->bright);
    }
    float pdrop = rate * inv;
    float c_lp_low = NT_LP(160.0f * kt), c_m = NT_LP(0.8f), c_g = NT_LP(0.3f);
    float f_hiss = NT_SVF((2500.0f + 5000.0f * bright) * kt), f_mid = NT_SVF(700.0f * kt), f_hi = NT_SVF((1800.0f + 3500.0f * bright) * kt);
    float c_th1 = NT_LP(55.0f * kt * (1.0f + 1.5f * bright)), c_th2 = NT_LP(300.0f * (0.4f + bright)), c_cr = NT_LP(1500.0f);
    for (int i = 0; i < n; i++) {
        float a = vd_env_next(&v->amp);
        float w = vd_noise_next(&v->nz), y = 0.0f;
        if (pdrop > 0.0f && a > 0.001f && ont_u(v) < pdrop) {
            float u = ont_u(v);
            if (p->type == OPM_RAIN) ont_drop(b, (1500.0f + 4500.0f * u * u) * kt * (0.7f + 0.6f * bright), 0.002f + 0.006f * ont_u(v), 0.08f + 0.3f * u * u * u, 1.3f);
            else ont_drop(b, (300.0f + 1700.0f * u * u) * kt, 0.008f + 0.012f * ont_u(v), 0.05f + 0.1f * ont_u(v), 1.4f);
        }
        float dsum = 0.0f;
        for (int k = 0; k < 8; k++) {
            float *d = b + NT_DROPS + k * 8;
            if (d[0] == 0.0f) continue;
            dsum += d[4] * vd_sin(d[1]);
            d[1] += d[2] * inv; if (d[1] >= 1.0f) d[1] -= 1.0f;
            d[2] *= d[3]; d[4] *= d[5];
            if (d[4] < 1e-4f) d[0] = 0.0f;
        }
        switch (p->type) {
        case OPM_RAIN: {
            s[NS_B1L] += f_hiss * s[NS_B1B]; float hp = w - s[NS_B1L] - 1.4f * s[NS_B1B]; s[NS_B1B] += f_hiss * hp;
            s[NS_LP1] += (w - s[NS_LP1]) * c_lp_low; s[NS_LP2] += (s[NS_LP1] - s[NS_LP2]) * c_lp_low;
            if (ont_u(v) < 0.3f * inv) s[NS_GUSTT] = ont_u(v);
            s[NS_GUST] += (s[NS_GUSTT] - s[NS_GUST]) * c_g;
            float g = 0.75f + 0.5f * s[NS_GUST];
            y = (s[NS_B1B] * (0.12f + 0.3f * hard) + dsum + s[NS_LP2] * body * (0.5f + hard) * 6.0f) * g * 0.8f;
            break; }
        case OPM_DROPS: {
            float e = b[NT_ECHO + (v->pm_w + 1) % NT_ECHO_N];
            s[NS_EW] += (e - s[NS_EW]) * 0.35f;
            b[NT_ECHO + v->pm_w] = dsum + s[NS_EW] * body * 0.65f;
            v->pm_w = (v->pm_w + 1) % NT_ECHO_N;
            y = (dsum + s[NS_EW] * body * 0.8f) * 0.7f;
            break; }
        case OPM_FALLS: {
            for (int k = 0; k < 3; k++) {
                if (ont_u(v) < (3.0f + 2.5f * k) * inv) s[NS_M1T + k * 2] = ont_u(v);
                s[NS_M1 + k * 2] += (s[NS_M1T + k * 2] - s[NS_M1 + k * 2]) * c_m * (1.0f + k);
            }
            float dp = 0.15f + 0.5f * hard;
            s[NS_LP1] += (w - s[NS_LP1]) * c_lp_low; s[NS_LP2] += (s[NS_LP1] - s[NS_LP2]) * c_lp_low;
            s[NS_B2L] += f_mid * s[NS_B2B]; float h2 = w - s[NS_B2L] - 1.4f * s[NS_B2B]; s[NS_B2B] += f_mid * h2;
            s[NS_B3L] += f_hi * s[NS_B3B]; float h3 = w - s[NS_B3L] - 1.4f * s[NS_B3B]; s[NS_B3B] += f_hi * h3;
            float lo = s[NS_LP2] * 8.0f * (0.2f + body) * (1.0f - dp + dp * 2.0f * s[NS_M1]);
            float mi = s[NS_B2B] * 0.6f * (1.0f - dp + dp * 2.0f * s[NS_M2]);
            float hi = s[NS_B3B] * (0.25f + 0.5f * bright) * (1.0f - dp + dp * 2.0f * s[NS_M3]);
            y = (lo + mi + hi + dsum) * 0.7f;
            break; }
        case OPM_THUNDER: {
            if (s[NS_ROLLT] < 1e8f) s[NS_ROLLT] += inv;
            if (v->amp.stage && v->amp.stage != 3 && s[NS_ROLLT] > s[NS_ROLLN] * 0.8f) {
                if (s[NS_WAIT] > 1e8f) s[NS_WAIT] = (1.5f + (1.0f - hard) * 8.0f) * (0.5f + ont_u(v));
                s[NS_WAIT] -= inv;
                if (s[NS_WAIT] <= 0.0f) { s[NS_WAIT] = 1e9f; ont_roll(v, s, p); }
            }
            float t = s[NS_ROLLT], env = 0.0f, dk = 0.3f + 0.3f * s[NS_ROLLN] / 7.0f;
            if (t < 1e8f)
                for (int k = 0; k < 8; k++) {
                    float x = t - s[NS_BUMP + k * 2];
                    if (x < 0.0f) continue;
                    env += s[NS_BUMP + k * 2 + 1] * (x < 0.15f ? x * 6.667f : vd_exp2(-(x - 0.15f) / dk * 1.4427f));
                }
            s[NS_LP1] += (w - s[NS_LP1]) * c_th1; s[NS_LP2] += (s[NS_LP1] - s[NS_LP2]) * c_th1;
            s[NS_LP3] += (w - s[NS_LP3]) * c_th2;
            float rum = s[NS_LP2] * (14.0f + 10.0f * body) + s[NS_LP3] * (1.5f + 2.0f * bright);
            float cr = 0.0f;
            if (s[NS_CRACK] > 0.0f && t < 0.6f) {
                s[NS_HP1] += (w - s[NS_HP1]) * c_cr;
                float ce = vd_exp2(-t / 0.09f * 1.4427f) * s[NS_CRACK];
                cr = (w - s[NS_HP1]) * ce * (ont_u(v) < 0.3f ? 1.6f : 0.6f);
            }
            y = (rum * env + cr) * 0.9f;
            break; }
        default: break;
        }
        out[i] += y * a * (0.6f + 0.4f * v->vel);
        if (v->amp.stage == 3 && a < 0.0005f) { v->active = 0; return; }
    }
    if (!v->amp.stage) v->active = 0;
#undef NT_LP
#undef NT_SVF
}

/* ---- a steel drum (a tenor pan). What makes it one, from measurements (Monteil, Touze 2013; Hansen, Rossing 2005; a
 * spectrum by McClain 2002): the octave and the double octave hammered in tune with the note, and the shell passing the
 * note's energy up to them. So the octave comes after the strike and swells past the note, the harder the more, the double
 * octave follows it; octave and double octave are each a pair a little apart, which shimmer; one partial out of tune
 * (5.3) and the eighth only while it is struck; a rubber mallet, 1 to 2 ms */
#define OPAN_N 7
static const struct { float ratio, pair, amp, hard, rise, fall; } OPAN[OPAN_N] = {   /* (pair: how far apart, by DETUNE;
                                                    * hard: how its level goes by the strike; rise and fall in s) */
    {1.0f, 0.0f, 0.62f, 0.0f, 0.0015f, 0.42f},
    {2.0f, -0.010f, 0.60f, 0.7f, 0.016f, 0.36f}, {2.0f, 0.008f, 0.42f, 0.7f, 0.022f, 0.50f},   /* (the octave's pair) */
    {4.0f, -0.010f, 0.36f, 1.6f, 0.019f, 0.20f}, {4.0f, 0.008f, 0.22f, 1.6f, 0.024f, 0.15f},   /* (the double octave's) */
    {5.3f, 0.0f, 0.20f, 1.8f, 0.006f, 0.07f},
    {8.0f, 0.0f, 0.16f, 2.2f, 0.012f, 0.06f}};
/* (each partial a sine turned on by two multiplications a sample, its place md mc, its level oph then oenv) */
OFS_FN static inline __attribute__((always_inline)) float *opan_lv(ofs_voice_t *v, int k) { return k < 4 ? &v->oph[k] : &v->oenv[k - 4]; }
/* a block of it into y (n <= CTL), its envelope (the hand off it: let go) opm_render's; 0: died away */
OFS_FN static int opan_block(ofs_voice_t *v, const ofs_pm *p, float fb, float *y, int n)
{
    const float dt = (float)n / OFS_SR, f = v->freq;
    const float st = vd_log2(vd_clamp(0.25f + 0.75f * v->vel + (fb + p->bright - 1.0f) * 0.8f + ofs_menv * 0.35f, 0.05f, 1.3f));   /* the strike */
    const float ring = vd_clamp(vd_sqrt(523.0f / f), 0.55f, 1.6f) * p->decay * vd_exp2(ofs_mr * 1.5f);
    const float still = vd_exp2(-dt * 360.0f);
    float top = 0.0f;
    v->pm_t += dt;
    const float t = v->pm_t * -1.4427f, w = f * (1.0f - 0.004f * vd_exp2(t * 16.0f)) * (0.5f / OFS_SR);   /* (struck, it sags a few
                                                    * cents, then up to pitch) */
    float hit = (0.2f + 0.8f * p->hard) * vd_exp2(t * 416.0f + st), c = 0.10f + 0.25f * p->hard;
    for (int i = 0; i < n; i++) {                  /* (the mallet) */
        v->pm_lp += (vd_noise_next(&v->nz) * hit - v->pm_lp) * c;
        y[i] = v->pm_lp;
    }
    for (int k = 0; k < OPAN_N; k++) {
        float r = OPAN[k].ratio * (1.0f + OPAN[k].pair * p->detune), *lv = opan_lv(v, k), l = *lv, a = 0.0f;
        if (w * r < 0.21f) a = OPAN[k].amp * vd_exp2(st * OPAN[k].hard + t / (OPAN[k].fall * ring)) * (1.0f - vd_exp2(t / OPAN[k].rise));
        if (k == 2) a *= 0.4f + 1.2f * p->body;    /* (BODY: the pan's other notes answering) */
        if (a < l * still) a = l * still;          /* (struck again while it rings: from there, no jump) */
        *lv = a;
        top += a;
        if (a + l < 0.00004f) continue;            /* (died away: no work) */
        const float dl = (a - l) / (float)n, e = 2.0f * vd_sin(w * r);
        float s = v->md[k & 3][k >> 2], q = v->mc[k & 3][k >> 2];
        for (int i = 0; i < n; i++) {
            y[i] += s * l;
            l += dl;
            s += e * q;
            q -= e * s;
        }
        v->md[k & 3][k >> 2] = s; v->mc[k & 3][k >> 2] = q;
    }
    return v->pm_t < 0.1f || top > 0.0004f;
}

OFS_FN static void opm_on(ofs_voice_t *v, const ofs_pm *p, int sounding)
{
    float f = v->freq;
    if (!sounding || v->pm_type != p->type) { v->pm_w = 0; v->pm_lp = 0.0f; v->pm_lp2 = 0.0f; }
    v->pm_t = 0.0f; v->pm_type = p->type;
    if (opm_nature(p->type)) {
        vd_env_set(&v->amp, p->type == OPM_RAIN || p->type == OPM_FALLS ? 0.8f : 0.002f, 0.1f, 1.0f, p->release, OFS_SR);
        vd_env_gate(&v->amp, 1);
        ont_on(v, p, 1);
        return;
    }
    vd_env_set(&v->amp, p->type == OPM_BLOWN ? 0.04f + p->hard * 0.1f : 0.0005f, 0.1f, 1.0f, p->release, OFS_SR);
    vd_env_gate(&v->amp, 1);
    if (opm_str(p->type)) {
        if (v->pid == OFS_SITAR) v->flt.ic1 = v->flt.ic2 = 0.0f;
        for (int k = 0; k < 4; k++) v->md[k][0] = v->md[k][1] = 0.0f;
        v->mc[0][0] = v->mc[0][1] = 0.0f;         /* (what the line's 16 bits cut off, its last read: opm_render) */
        const int pn = ofs_h2 ? OFS_HPN : OFS_PN;
        const float sr = ofs_h2 ? OFS_SR * 0.5f : OFS_SR;
        float len = sr / f;
        if (len > pn - 4) len = pn - 4;
        if (len < 4) len = 4;
        int n = (int)len;
        float lp = 0.0f, b = 0.15f + 0.8f * p->bright * (0.5f + 0.5f * v->vel);
        for (int i = 0; i < pn; i++) v->b.s[i] = 0;
        if (p->type == OPM_PIANO) {               /* a felt hammer an eighth down the string: a short push, shorter the harder
                                                   * and the higher; the same each time (a pluck's noise is not) */
            float w = (0.0026f - 0.0016f * p->hard) * (1.5f - 0.9f * v->vel) * vd_sqrt(vd_sqrt(261.63f / f)) * sr, sum = 0.0f;
            if (w > 0.8f * (float)n) w = 0.8f * (float)n;
            if (w < 3.0f) w = 3.0f;
            int e = n / 8 < 1 ? 1 : n / 8;
            for (int k = 0; k < 2; k++)            /* (the push, and back from the near end turned over) */
                for (int i = 0; i < (int)w; i++) {
                    float h = vd_sin((float)i / w * 0.5f);
                    int at = (i + k * e) % n;
                    v->b.s[at] = (int16_t)((float)v->b.s[at] + (k ? -9000.0f : 9000.0f) * h);
                }
            for (int i = 0; i < n; i++) sum += (float)v->b.s[i];
            for (int i = 0; i < n; i++) v->b.s[i] = (int16_t)((float)v->b.s[i] - sum / (float)n);
            v->pm_w = n;
            return;
        }
        for (int i = 0; i < n; i++) {             /* (at half scale: the pick's comb below adds up to 0.8 more) */
            lp += (vd_noise_next(&v->nz) - lp) * b;
            v->b.s[i] = (int16_t)vd_clamp(lp * OPM_Q * 0.5f, -32767.0f, 32767.0f);
        }
        int pick = (int)(n * (0.08f + 0.3f * (1.0f - p->hard)));
        for (int i = n - 1; i >= pick; i--) {     /* (from the top down: each reads the shape before its comb) */
            int32_t x = (int32_t)v->b.s[i] - (int32_t)v->b.s[i - pick] * 4 / 5;
            v->b.s[i] = (int16_t)(x > 16383 ? 16383 : x < -16383 ? -16383 : x);
        }
        for (int i = 0; i < n; i++) v->b.s[i] = (int16_t)(v->b.s[i] * 2);
        v->pm_w = n;
    } else if (p->type == OPM_BLOWN) {
        if (!sounding || v->pid != OFS_FLUTE) for (int i = 0; i < OFS_PN; i++) v->b.s[i] = 0;
    } else if (p->type == OPM_PAN) {
        if (!sounding) for (int k = 0; k < 8; k++) { v->md[k & 3][k >> 2] = 0.0f; v->mc[k & 3][k >> 2] = 1.0f; *opan_lv(v, k) = 0.0f; }
    } else if (p->type == OPM_SCRATCH) {
        for (int k = 0; k < 4; k++) v->md[k][0] = v->md[k][1] = 0.0f;   /* (md[3][1]: the strokes' phase) */
        if (!v->nz.s) v->nz.s = 0x2545F491u;
    } else {
        int t = opm_row(p->type);
        if (p->type == OPM_SLEIGH) {
            if (!v->nz.s) v->nz.s = 0x9E3779B9u;
            f = 2960.0f * vd_exp2(((float)v->note - 84.0f) / 48.0f) * (1.0f + vd_noise_next(&v->nz) * 0.03f);
            v->pm_lp = 0.0f; v->pm_lp2 = 0.0f;
        }
        for (int k = 0; k < 4; k++) {
            float fk = f * OMODE_RATIO[t][k] * (k ? 1.0f + p->detune * 0.01f * k : 1.0f);
            v->md[k][0] = v->md[k][1] = 0.0f;
            if (fk > OFS_SR * 0.45f) { v->mc[k][0] = v->mc[k][1] = 0.0f; v->mg[k] = 0.0f; continue; }
            float hi = 1.4f - 0.4f * f / 2000.0f;
            if (hi < 0.2f) hi = 0.2f;
            float dk = p->decay * OMODE_DECAY[t][k] * hi;
            if (dk < 0.001f) dk = 0.001f;
            if (p->type == OPM_SLEIGH) dk = p->decay * OMODE_DECAY[t][k];
            float r = of_pole(-6.9078f / (dk * OFS_SR));
            float w = 6.2831853f * fk / OFS_SR;
            v->mc[k][0] = 2.0f * r * vd_sin(0.25f + fk / OFS_SR); v->mc[k][1] = -r * r;
            v->mg[k] = OMODE_GAIN[t][k] * (k ? (0.4f + 0.6f * p->bright * v->vel) : 1.0f) * w * 0.5f;
        }
        v->pm_len = f;                            /* (the pitch they are at: opm_retune) */
    }
}

OFS_FN static inline float opm_pk(float bright, float f)   /* a piano string's damping: less of it high up, or it stops dead */
{
    float k = 0.55f - 0.52f * bright;
    float r = f > 523.0f ? 523.0f / f : 1.0f;
    return 1.0f - k * r * r;
}
/* mallets and bells: GLIDE, bend and the LFO's PITCH, their modes as they ring to the pitch now */
OFS_FN static __attribute__((noinline)) void opm_retune(ofs_voice_t *v, const ofs_pm *p)
{
    int t = opm_row(p->type);
    v->pm_len = v->freq;
    for (int k = 0; k < 4; k++) {
        float fk = v->freq * OMODE_RATIO[t][k] * (k ? 1.0f + p->detune * 0.01f * (float)k : 1.0f);
        if (v->mg[k] == 0.0f) continue;
        if (fk > OFS_SR * 0.45f) fk = OFS_SR * 0.45f;
        v->mc[k][0] = 2.0f * vd_sqrt(-v->mc[k][1]) * vd_sin(0.25f + fk / OFS_SR);
    }
}
OFS_FN static void opm_render(ofs_voice_t *v, const ofs_pm *p, float fb, float *out, int n)
{
    if (v->pm_type != p->type) { v->active = 0; return; }
    if (((p->type >= OPM_MARIMBA && p->type <= OPM_KALIMBA) || (p->type >= OPM_HANDBELL && p->type <= OPM_CELESTA)) &&
        vd_absf(v->freq - v->pm_len) > v->pm_len * 0.0002f) opm_retune(v, p);
    if (opm_nature(p->type)) { ont_render(v, p, fb, out, n); return; }
    float pan[CTL];
    if (p->type == OPM_PAN && (n > CTL || !opan_block(v, p, fb, pan, n))) { v->active = 0; return; }
    int16_t *buf = v->b.s;
    float bright = vd_clamp(p->bright + (fb - 0.5f) * 0.6f + ofs_menv * 0.35f, 0.0f, 1.0f);   /* (ENV: struck harder) */
    float pf = v->freq, g = 0.0f;
    const bool h2 = ofs_h2 && opm_str(p->type);   /* (ten notes: half rate, a short line) */
    const int pn = h2 ? OFS_HPN : OFS_PN;
    if (opm_str(p->type)) {
        float len = (h2 ? OFS_SR * 0.5f : OFS_SR) / pf - 0.5f;
        if (len > pn - 4) len = pn - 4;
        if (len < 2) len = 2;
        v->pm_len = len;
        float dk = p->decay;
        if (p->type == OPM_PIANO) {                /* (in tune with its loop's filter; the bass rings longer) */
            float k = opm_pk(bright, pf);
            if (h2) k *= 2.0f - k;
            v->pm_len = len = len + 0.5f - (1.0f - k) / k;
            dk *= vd_sqrt(261.63f / pf);
        }
        g = of_pole(-6.9078f / (dk * vd_exp2(ofs_mr * 1.5f) * pf));   /* (RESO: the ring, longer or shorter) */
    }
    const bool ap = p->type == OPM_PIANO && pf > OPM_PAP;   /* (high up a line's straight read loses too much: an allpass) */
    int apm = 0;
    float apc = 0.0f;
    if (ap) {
        apm = (int)(v->pm_len - 0.5f);
        if (apm < 1) apm = 1;
        float d = v->pm_len - (float)apm;
        apc = (1.0f - d) / (1.0f + d);
    }
    const bool jaw = p->type == OPM_STRING && v->pid == OFS_SITAR;
    if (jaw) {                                     /* (its bridge: a resonance down the overtones as it rings) */
        float fc = pf * (5.0f + 12.0f * vd_exp2(-v->md[2][0] * 2.5f));
        v->md[2][0] += (float)n / OFS_SR;
        vd_svf_set(&v->fc, fc > 9000.0f ? 9000.0f : fc, 5.0f, h2 ? OFS_SR * 0.5f : OFS_SR);
    }
    float lpk = p->type == OPM_PIANO ? opm_pk(bright, pf) : 0.2f + 0.75f * bright;
    float c1 = p->type == OPM_DGTR ? 0.035f : 0.02f, c2 = p->type == OPM_DGTR ? 0.30f + 0.35f * bright : 0.25f + 0.5f * bright,
          c3 = 0.012f, cb = 0.04f, jd = 0.9997f;   /* (the guitars' and the body's filters, the bridge's buzz) */
    if (h2) { lpk *= 2.0f - lpk; c1 *= 2.0f - c1; c2 *= 2.0f - c2; c3 *= 2.0f - c3; cb *= 2.0f - cb; jd *= jd; }
    float vib = p->vib > 0.0f ? p->vib : 0.0f;
    const float iq = 1.0f / OPM_Q;
    float s_spd = 0.0f, s_brv = 0.0f, s_fan = 0.0f;   /* (Overfall FM, CPU) the slow wobbles' sines: one each 8 samples */
    for (int i = 0; i < n; i++) {
        const int k8 = (i & 7) == 0;
        float a = vd_env_next(&v->amp);
        float y = 0.0f;
        if (p->type == OPM_PAN) y = pan[i];
        else if (opm_str(p->type) && h2 && (i & 1)) y = v->md[3][0];   /* (half rate: each other sample between two) */
        else if (opm_str(p->type)) {
            float x;
            if (ap) {
                int i0 = v->pm_w - apm, i1;
                if (i0 < 0) i0 += pn;
                i1 = i0 ? i0 - 1 : pn - 1;
                x = apc * ((float)buf[i0] * iq - v->mc[0][1]) + (float)buf[i1] * iq;
            } else {
                float rp = (float)v->pm_w - v->pm_len;
                while (rp < 0.0f) rp += pn;
                int i0 = (int)rp;
                float fr = rp - i0;
                int i1 = i0 + 1 >= pn ? 0 : i0 + 1;
                x = (buf[i0] + (buf[i1] - buf[i0]) * fr) * iq;
            }
            v->pm_lp += (x - v->pm_lp) * lpk;
            float fbk = v->pm_lp * (v->amp.stage == 3 ? g * 0.985f : g);
            v->mc[0][1] = x;                       /* (the allpass' last) */
            fbk = vd_clamp(fbk * OPM_Q + v->mc[0][0], -32767.0f, 32767.0f);   /* (what 16 bits cut off goes to the next
                                                    * sample: else a high note, round thousands of times a second, stops dead) */
            buf[v->pm_w] = (int16_t)fbk;
            v->mc[0][0] = fbk - (float)buf[v->pm_w];
            if (++v->pm_w >= pn) v->pm_w = 0;
            v->pm_lp2 += (x - v->pm_lp2) * cb;
            y = (x + v->pm_lp2 * p->body * 1.6f) * 4.0f;
            if (jaw) {                             /* the string rattles on the bridge's curve: the louder side of its
                                                    * wave cut to a buzz, as loud as it still swings */
                float e = vd_absf(x);
                v->md[2][1] = e > v->md[2][1] ? e : v->md[2][1] * jd;
                e = v->md[2][1] + 0.0001f;
                y = y * 0.8f + vd_svf_tick(&v->flt, &v->fc, x > 0.35f * e ? e : 0.0f).bp * 1.9f;
            } else if (p->type == OPM_EGTR) {
                v->md[0][0] += (x - v->md[0][0]) * c1;
                y = (x - v->md[0][0] * 0.7f) * 4.0f;
                v->md[0][1] += (y - v->md[0][1]) * c2;
                y = v->md[0][1];
            } else if (p->type == OPM_DGTR) {
                v->md[0][0] += (x - v->md[0][0]) * c1;
                float d = (x - v->md[0][0] * (0.6f + 0.35f * p->body)) * (10.0f + 50.0f * p->hard);
                d = d / (1.0f + vd_absf(d));
                v->md[0][1] += (d - v->md[0][1]) * c2;
                v->md[1][0] += (v->md[0][1] - v->md[1][0]) * c2;
                v->md[1][1] += (v->md[1][0] - v->md[1][1]) * c3;
                y = (v->md[1][0] + v->md[1][1] * 0.8f) * 0.55f;
            }
            if (h2) {                              /* (and the one between: halfway from the last) */
                float yn = y;
                y = v->md[3][1] != 0.0f ? (yn + v->md[3][0]) * 0.5f : yn;
                v->md[3][0] = yn; v->md[3][1] = 1.0f;
            }
        } else if (p->type == OPM_SCRATCH) {
            float rate = 1.5f + p->decay * 1.5f;
            v->md[3][1] += rate / OFS_SR;          /* (the strokes' phase, in turns, within 0..64: Overfall's from seconds) */
            if (v->md[3][1] >= 64.0f) v->md[3][1] -= 64.0f;
            float ph = v->md[3][1];
            if (k8) s_spd = vd_sin(ph);
            float spd = s_spd, as = vd_absf(spd);
            float fi = pf * (0.15f + 1.85f * as);
            v->md[0][0] += fi / OFS_SR; if (v->md[0][0] >= 1.0f) v->md[0][0] -= 1.0f;
            float src = 2.0f * v->md[0][0] - 1.0f + vd_noise_next(&v->nz) * (0.05f + 0.25f * p->hard);
            float fc = (500.0f + 2600.0f * as * (0.5f + 0.5f * bright)) / OFS_SR, q = 0.18f;
            float f1 = 6.2831853f * fc;
            if (f1 > 0.9f) f1 = 0.9f;
            float hp = src - v->md[1][0] - q * v->md[1][1];
            v->md[1][1] += f1 * hp; v->md[1][0] += f1 * v->md[1][1];
            float cut = 1.0f;
            if (p->body > 0.05f) {                 /* (the fader: a phase of its own, in turns within 0..1; from the strokes'
                                                    * one it jumped at their wrap) */
                v->md[3][0] += rate * (1.0f + 3.0f * p->body) / OFS_SR;
                if (v->md[3][0] >= 1.0f) v->md[3][0] -= 1.0f;
                cut = v->md[3][0] < 0.5f ? 1.0f : 0.0f;
            }
            v->md[2][0] += (cut - v->md[2][0]) * 0.02f;
            y = v->md[1][1] * vd_sqrt(as) * v->md[2][0] * 2.2f;
            if (v->amp.stage == 3 && a < 0.0005f) { v->active = 0; return; }
        } else if (p->type == OPM_BLOWN) {
            float len = OFS_SR / (pf * 0.66667f) - 0.5f;
            if (len > OPM_BORE - 8) len = OPM_BORE - 8;
            if (len < 4.0f) len = 4.0f;
            float jl = len * 0.32f;
            if (jl > OPM_JET - 6) jl = OPM_JET - 6;
            if (k8) s_brv = vd_sin(v->pm_t * 5.0f);
            float breath = a * (0.75f + 0.2f * v->vel) * (1.0f + vib * 0.08f * s_brv);
            breath *= 1.0f + vd_noise_next(&v->nz) * (0.02f + 0.12f * p->hard);
            v->pm_t += 1.0f / OFS_SR; if (v->pm_t >= 2.0f) v->pm_t -= 2.0f;   /* (ten vibrato turns: Overfall's 1000 s
                                                                                * lost the 1 / SR steps after ~4 minutes) */
            int bw = v->pm_w % OPM_BORE, jw0 = v->pm_w % OPM_JET;
            float rb = (float)bw - len;
            while (rb < 0.0f) rb += (float)OPM_BORE;
            int b0 = (int)rb;
            float bf = rb - b0;
            int b1 = b0 + 1 >= OPM_BORE ? 0 : b0 + 1;
            const float bq = 1.0f / 8192.0f;
            float bore = (buf[b0] + (buf[b1] - buf[b0]) * bf) * bq;
            float pole = 0.75f - 0.25f * bright;
            v->pm_lp = (1.0f - pole) * bore + pole * v->pm_lp;
            float temp = -v->pm_lp, pd = breath * 1.1f - 0.5f * temp;
            buf[OPM_BORE + jw0] = (int16_t)vd_clamp(pd * 8192.0f, -32767.0f, 32767.0f);
            float rj = (float)jw0 - jl;
            while (rj < 0.0f) rj += (float)OPM_JET;
            float jet = buf[OPM_BORE + ((int)rj % OPM_JET)] * bq;
            jet = vd_clamp(jet * (jet * jet - 1.0f), -1.0f, 1.0f);
            float o = jet + 0.5f * temp;
            buf[bw] = (int16_t)vd_clamp(o * 8192.0f, -32767.0f, 32767.0f);
            v->pm_w = (v->pm_w + 1) % OPM_BORE;    /* (768 is a multiple of 256: both rings from one counter) */
            v->pm_lp2 += (bore - v->pm_lp2) * 0.002f;
            y = (bore - v->pm_lp2) * 0.45f;
            a = 1.0f;
            if (v->amp.stage == 0) { v->active = 0; return; }
        } else {
            float x;
            if (p->type == OPM_SLEIGH) {
                if (v->pm_t >= v->pm_lp && v->pm_t < 0.02f + 0.08f * p->hard) {
                    v->pm_lp2 = 0.4f + 0.6f * ont_u(v);
                    v->pm_lp = v->pm_t + 0.002f + 0.009f * ont_u(v);
                }
                x = vd_noise_next(&v->nz) * v->pm_lp2 * 0.12f;
                v->pm_lp2 *= 0.985f;
                y += x * (0.15f + 0.25f * bright);
            } else {
                x = v->pm_t == 0.0f ? 1.0f : 0.0f;
                if (v->pm_t < 0.002f) x += vd_noise_next(&v->nz) * p->hard * 0.3f;
            }
            if (v->pm_t < 1.0f) v->pm_t += 1.0f / OFS_SR;   /* (the strike's time: only its first 100 ms matter) */
            for (int k = 0; k < 4; k++) {
                float s = v->mc[k][0] * v->md[k][0] + v->mc[k][1] * v->md[k][1] + x;
                v->md[k][1] = v->md[k][0]; v->md[k][0] = s;
                y += s * v->mg[k] * 4.0f;
            }
            if (vib > 0.0f && p->type != OPM_SLEIGH) {   /* the vibraphone's fans: their own phase (pm_lp) */
                v->pm_lp += 5.5f / OFS_SR;
                if (v->pm_lp >= 1.0f) v->pm_lp -= 1.0f;
                if (k8) s_fan = vd_sin(v->pm_lp);
                y *= 1.0f - vib * 0.4f * (0.5f + 0.5f * s_fan);
            }
            if (v->amp.stage == 3 && a < 0.0005f) { v->active = 0; return; }
        }
        out[i] += y * a * v->vel * 0.5f;
    }
    if (!v->amp.stage) v->active = 0;
    if (opm_str(p->type) && v->pm_t == 0.0f) {         /* a string stops on its own: when its loop is silent */
        int32_t e = 0;
        int lp = (int)v->pm_len;         /* (all round the loop: a hammer's push is short, the rest of it still) */
        for (int k = 0; k < 64; k++) {
            int32_t q = buf[(v->pm_w + pn - 1 - k * lp / 64) % pn];
            e += q < 0 ? -q : q;
        }
        if (e < 8) v->active = 0;
    }
}

/* ---- WAVETABLE (of_engines.h) ---- */
/* a voice still sounding starts again (its note once more, or taken over): what would jump to its start (the filter's
 * envelope, the wavetable's place, FM's modulators) rises over the sound's own attack instead, 3 ms to 0.25 s: on a
 * pad, loud already, the jump was a tick on that note */
OFS_FN static inline __attribute__((always_inline)) float ofs_rise(float attack)
{
    return attack < 0.003f ? 0.003f : attack > 0.25f ? 0.25f : attack;
}
/* its loudness goes on from where it is: the envelope makes up for the new note's velocity */
OFS_FN static inline __attribute__((always_inline)) void ofs_go_on(ofs_voice_t *o, float was)
{
    if (o->vel <= 0.001f || was <= 0.0f) return;
    o->amp.level *= was / o->vel;
    if (o->amp.level > 4.0f) o->amp.level = 4.0f;
    if (o->amp.level >= 1.0f) o->amp.stage = 2;    /* (louder than the new one's top: down to its sustain) */
}
OFS_FN static void owt_on(ofs_voice_t *v, const ofs_wt *p, int sounding)
{
    if (!sounding) { v->ph1 = 0.0f; v->ph2 = 0.5f; v->flt.ic1 = v->flt.ic2 = 0.0f; v->hy = 0.0f; }
    vd_env_set(&v->amp, p->aa, p->ad, p->as, p->ar, OFS_SR);
    vd_env_set(&v->fenv, sounding ? ofs_rise(p->aa) : 0.002f, p->pos_decay, 0.0f, p->pos_decay, OFS_SR);
    vd_env_gate(&v->amp, 1); vd_env_gate(&v->fenv, 1);
    if (!sounding) v->pm_t = 0.0f;                 /* (the LFO goes on) */
}
OFS_FN static void owt_render(ofs_voice_t *v, const ofs_wt *p, float fb, float *out, int n, int half)
{
    float bright = vd_exp2((fb - 0.5f) * 2.5f);
    for (int s0 = 0; s0 < n; s0 += OFS_SUB) {
        int m = n - s0 < OFS_SUB ? n - s0 : OFS_SUB;
        float pf = v->freq;
        int lvl = owt_lvl(pf);
        v->pm_t += m * p->lfo_rate / OFS_SR;      /* (the LFO's phase in turns, kept within 0..1: Overfall's seconds lose
                                                   * their fractions on a pad held for hours) */
        if (v->pm_t >= 1.0f) v->pm_t -= (float)(int)v->pm_t;
        float lfo = vd_sin(v->pm_t);
        float pos = vd_clamp(p->pos + (p->pos_env * (1.0f + ofs_menv) + (ofs_menv > 0.0f ? ofs_menv * 0.3f : 0.0f)) *
                             v->fenv.level + p->lfo_pos * lfo, 0.0f, 1.0f) * (OWT_F - 1);
        int f0 = (int)pos;
        if (f0 > OWT_F - 2) f0 = OWT_F - 2;
        float ff = pos - f0;
        const int16_t *wa = owt_tab(p->table, f0, lvl), *wb = owt_tab(p->table, f0 + 1, lvl);
        float sr = half ? OFS_SR * 0.5f : OFS_SR;   /* ((Overfall FM) half rate: ofs_half) */
        float dt1 = pf / sr, dt2 = pf * vd_exp2(p->detune / 1200.0f) / sr;
        float cut = vd_clamp(p->cutoff * bright * vd_exp2(ofs_env_of(p->env_amt) * v->fenv.level), 40.0f, sr * 0.45f);
        vd_svf_set(&v->fc, cut, 0.5f + ofs_res_of(p->res) * 6.0f, sr);
        vd_env_skip(&v->fenv, m);                  /* ((Overfall FM, CPU) read once a sub-block: stepped so) */
        for (int i = 0; i < m; i += 1 + half) {
            float x = of_lerp(owt_read(wa, v->ph1), owt_read(wb, v->ph1), ff);
            if (p->detune > 0.0f) x = 0.6f * (x + of_lerp(owt_read(wa, v->ph2), owt_read(wb, v->ph2), ff));
            v->ph1 += dt1; if (v->ph1 >= 1.0f) v->ph1 -= 1.0f;
            v->ph2 += dt2; if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
            vd_svf_out o = vd_svf_tick(&v->flt, &v->fc, x);
            float a = vd_env_next(&v->amp), y = o.lp * v->vel * 0.42f;
            if (half) {
                out[s0 + i] += (v->hy + y) * 0.5f * a;
                float a2 = vd_env_next(&v->amp);
                if (i + 1 < m) out[s0 + i + 1] += y * a2;
                v->hy = y;
            } else out[s0 + i] += y * a;
        }
    }
    if (!v->amp.stage) v->active = 0;
}

/* ---- REELTAPE (of_engines.h): a tape per key, G2 to F5 ---- */
#define OME_LO 43
#define OME_HI 77
#define OME_REWIND 12.0f
static float ome_pos[OFS_NP][OME_HI - OME_LO + 1];   /* where each key's tape was let go, in seconds of tape */
static uint32_t ome_rel[OFS_NP][OME_HI - OME_LO + 1];   /* and when (ofs_clock) */
OFS_FN static void ome_on(ofs_voice_t *v, const ofs_me *p, int part, int sounding)
{
    int key = v->note;
    while (key < OME_LO) key += 12;
    while (key > OME_HI) key -= 12;
    if (key != v->note) v->md[3][0] = (float)(key - v->note);   /* (the octaves in: the pitch follows) */
    else v->md[3][0] = 0.0f;
    v->md[0][1] = (float)(key - OME_LO);
    float back = (float)(ofs_clock[part] - ome_rel[part][key - OME_LO]) / OFS_SR * OME_REWIND;
    float pos = ome_pos[part][key - OME_LO] - back;
    if (pos < 0.0f) pos = 0.0f;
    if (!sounding) { v->ph1 = 0.0f; v->ph2 = 0.31f; v->oph[0] = 0.67f; v->flt.ic1 = v->flt.ic2 = 0.0f; }
    float att = pos > 0.05f ? 0.004f : p->attack;
    vd_env_set(&v->amp, att > 0.004f ? att : 0.004f, 0.2f, 1.0f, p->release > 0.01f ? p->release : 0.01f, OFS_SR);
    vd_env_gate(&v->amp, 1);
    v->pm_t = pos;
    if (!sounding) v->pm_lp2 = 0.0f;
    uint32_t h = (uint32_t)v->note * 2654435761u ^ (uint32_t)(part * 40503u);
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    float spread = 0.3f + vd_clamp(p->age, 0.0f, 1.0f);
    float u1 = (float)(h & 1023) / 1023.0f - 0.5f, u2 = (float)((h >> 10) & 1023) / 1023.0f - 0.5f;
    v->mg[0] = vd_exp2(u1 * 8.0f * spread / 1200.0f);
    v->mg[1] = vd_exp2(u2 * 0.5f * spread);
    v->pm_lp = (float)(h >> 20 & 255) / 255.0f;
    v->md[0][0] = 0.0f;
    v->md[2][0] = v->md[2][1] = 0.0f;
}
OFS_FN static void ome_render(ofs_voice_t *v, const ofs_me *p, int part, float fb, float *out, int n)
{
    int t = p->tape % OME_N;
    static const uint8_t TAB[OME_N] = {0, 0, 2, 0};
    static const float FRAME[OME_N] = {0.66f, 0.18f, 0.12f, 0.82f};
    static const float DET[OME_N] = {7.0f, 0.0f, 5.0f, 3.0f};
    float bright = vd_exp2((fb - 0.5f) * 2.0f);
    float age = vd_clamp(p->age, 0.0f, 1.0f), wobble = vd_clamp(p->wobble, 0.0f, 1.0f);
    float sat = 1.0f + age * 1.5f;
    float bump = 1.0f - vd_exp2(-6.2831853f * 120.0f / OFS_SR * 1.4427f);
    float vel = p->vel ? v->vel : 0.8f;
    float oct = vd_exp2(v->md[3][0] / 12.0f);
    for (int s0 = 0; s0 < n; s0 += OFS_SUB) {
        int m = n - s0 < OFS_SUB ? n - s0 : OFS_SUB;
        if (v->pm_t < 4096.0f) v->pm_t += m / OFS_SR;   /* (the tape's seconds: a tape for ever stops counting) */
        if (p->length > 0.05f && v->pm_t > p->length && v->amp.stage && v->amp.stage != 3) {
            vd_env_set(&v->amp, 0.01f, 0.2f, 1.0f, 0.06f, OFS_SR);
            vd_env_gate(&v->amp, 0);
        }
        if (v->amp.stage == 3 && v->md[0][1] >= 0.0f) {
            int k = (int)v->md[0][1];
            if (k >= 0 && k <= OME_HI - OME_LO) {
                ome_pos[part][k] = p->length > 0.05f && v->pm_t > p->length ? p->length : v->pm_t;
                ome_rel[part][k] = ofs_clock[part];
            }
            v->md[0][1] = -1.0f;
        }
        float wow = 0.0065f * vd_sin(ofs_wow[part][0] + part * 0.13f) + 0.0025f * vd_sin(ofs_wow[part][1]);
        v->md[2][0] += m * (7.3f / OFS_SR);       /* (flutter: its own phase, not the tape's seconds) */
        if (v->md[2][0] >= 1.0f) v->md[2][0] -= 1.0f;
        float flut = 0.0018f * vd_sin(v->md[2][0] + v->pm_lp);
        float grab = -0.010f * (0.4f + age) * vd_exp2(-v->pm_t / 0.035f * 1.4427f);
        float pf = v->freq * oct * v->mg[0] * (1.0f + wobble * (wow + flut) + grab);
        int lvl = owt_lvl(pf);
        float fx = FRAME[t] * (OWT_F - 1);
        v->md[2][1] += m * (0.21f / OFS_SR);      /* (the choir's drift: its own phase, not the tape's seconds) */
        if (v->md[2][1] >= 1.0f) v->md[2][1] -= 1.0f;
        if (t == OME_CHOIR) fx += 0.4f * vd_sin(v->md[2][1]);
        int f0 = (int)fx;
        if (f0 > OWT_F - 2) f0 = OWT_F - 2;
        if (f0 < 0) f0 = 0;
        float ff = fx - f0;
        const int16_t *wa = owt_tab(TAB[t], f0, lvl), *wb = owt_tab(TAB[t], f0 + 1, lvl);
        float d = vd_exp2(DET[t] / 1200.0f);
        float dt0 = pf / OFS_SR, dt1 = dt0 * d, dt2 = dt0 / d;
        float cut = (700.0f + vd_clamp(p->tone, 0.0f, 1.0f) * 5200.0f) * (1.0f - 0.45f * age) * bright;
        if (t == OME_BRASS) cut *= 0.45f + 0.75f * v->amp.level;
        vd_svf_set(&v->fc, vd_clamp(cut, 60.0f, OFS_SR * 0.45f), 0.6f, OFS_SR);
        v->pm_lp2 += (vd_noise_next(&v->nz) * age - v->pm_lp2) * 0.002f * m;
        float lvl_g = v->mg[1] * (1.0f + 0.25f * v->pm_lp2);
        for (int i = 0; i < m; i++) {
            float x = of_lerp(owt_read(wa, v->ph1), owt_read(wb, v->ph1), ff);
            if (DET[t] > 0.0f) {
                x += of_lerp(owt_read(wa, v->ph2), owt_read(wb, v->ph2), ff) + of_lerp(owt_read(wa, v->oph[0]), owt_read(wb, v->oph[0]), ff);
                x *= 0.42f;
            }
            v->ph1 += dt0; if (v->ph1 >= 1.0f) v->ph1 -= 1.0f;
            v->ph2 += dt1; if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
            v->oph[0] += dt2; if (v->oph[0] >= 1.0f) v->oph[0] -= 1.0f;
            float nz = vd_noise_next(&v->nz);
            if (t == OME_FLUTE) x += nz * 0.10f;
            x += nz * age * 0.03f;
            if (v->pm_t < 0.012f) x += nz * 0.12f * (1.0f - v->pm_t / 0.012f);
            vd_svf_out o = vd_svf_tick(&v->flt, &v->fc, x);
            float y = o.lp;
            v->md[0][0] += (y - v->md[0][0]) * bump;
            y += v->md[0][0] * 0.35f;
            y = y * sat; y = y / (1.0f + vd_absf(y)) / sat * 1.25f;
            float a = vd_env_next(&v->amp);
            out[s0 + i] += y * a * vel * 0.38f * lvl_g;
        }
    }
    if (!v->amp.stage) v->active = 0;
}

/* ---- the engine ---- */
/* a voice started: patch pid, the note, its velocity (0..127), on part (the clock and the tapes: OFS_NP) */
/* FLUTE: an empty pipe took up to a quarter second to speak, its breath alone before it, and soft low notes did not at
 * all. Its note is in the pipe from the start and swells in (ofs_run); one still sounding goes on from its loudness and
 * the place in its wave */
#define OFS_PIPE 6500.0f                          /* (its wave there, of 8192) */
OFS_FN static void ofs_pipe(ofs_voice_t *o, int sounding, float was)
{
    float len = OFS_SR / (o->freq * 0.66667f) - 0.5f, ph = 0.0f, g = 0.0f;
    if (len > OPM_BORE - 8) len = OPM_BORE - 8;
    if (len < 4.0f) len = 4.0f;
    const int w = (o->pm_w + OPM_BORE - (int)len) % OPM_BORE;
    if (sounding) {
        float pk = 1.0f;
        for (int k = 0; k < OPM_BORE; k++) { float x = vd_absf((float)o->b.s[k] - o->pm_lp2 * 8192.0f); if (x > pk) pk = x; }
        float x = ((float)o->b.s[w] - o->pm_lp2 * 8192.0f) / pk;
        ph = x * (0.16f + 0.09f * x * x);          /* (near enough an arcsine, in turns) */
        if (o->b.s[(w + 1) % OPM_BORE] < o->b.s[w]) ph = 0.5f - ph;
        if (ph < 0.0f) ph += 1.0f;
        g = pk / OFS_PIPE * *OFS_XQG(o, OFE_PM) * was / (o->vel > 0.01f ? o->vel : 0.01f);
        if (g > 1.0f) g = 1.0f;
    }
    const float d = o->freq / OFS_SR;
    for (int k = 0, i = w; k < OPM_BORE; k++) {
        o->b.s[i] = (int16_t)(OFS_PIPE * vd_sin(ph));
        ph += d;
        if (ph >= 1.0f) ph -= 1.0f;
        if (++i >= OPM_BORE) i = 0;
    }
    o->amp.level = 1.0f;
    *OFS_XQG(o, OFE_PM) = g;
}

static float ofs_from;                             /* (GLIDE on a string: the pitch it is struck at, its line filled for that;
                                                    * for the note's own, a slide down began on the strike's silent end) */
OFS_FN static void ofs_start(ofs_voice_t *o, int pid, int note, int vel, int part)
{
    ofs_h2 = part >= 0 && part < NPART && ofs_xon[part] == 2;
    pid = clamp(pid, 0, OFS_NPATCH - 1);
    const ofs_patch *pp = ofs_pp(part, pid);
    int sounding = o->active && o->pid == (int16_t)pid;
    const float was = o->vel;
    o->note = (uint8_t)note;
    o->vel = (float)vel * (1.0f / 127.0f);
    o->freq = ofs_from > 0.0f ? ofs_from : vd_mtof((float)note);
    ofs_from = 0.0f;
    o->held = 1;
    o->age = ++ofs_ages;
    o->pid = (int16_t)pid;
    o->xt = o->xp = 0.0f;
    o->gain = OFS_TRIMS ? vd_exp2((float)OFS_TRIM[pid] * (0.5f / 6.0206f)) : 1.0f;
    if (!o->nz.s) o->nz.s = 0x1234567u + o->age * 7919u;
    switch (pp->engine) {
    case OFE_AN: {
        const ofs_an *p = &pp->p.an;
        if (!sounding) { o->ph1 = 0.0f; o->ph2 = 0.37f; o->flt.ic1 = o->flt.ic2 = 0.0f; o->hy = 0.0f; }
        o->nz.s = 0x1234567u + o->age * 7919u;
        vd_env_set(&o->amp, p->aa, p->ad, p->as, p->ar, OFS_SR);
        vd_env_set(&o->fenv, sounding && p->fa < ofs_rise(p->aa) ? ofs_rise(p->aa) : p->fa, p->fd, p->fs, p->fr, OFS_SR);
        vd_env_gate(&o->amp, 1); vd_env_gate(&o->fenv, 1);
        if (sounding) ofs_go_on(o, was);
        break; }
    case OFE_FM: {
        const ofs_fm *p = &pp->p.fm;
        for (int k = 0; k < 4; k++) if (!sounding) { o->oph[k] = 0.0f; o->oenv[k] = 1.0f; }
        if (!sounding) { o->fb_prev = 0.0f; o->ph2 = o->vel; }   /* (ph2: the velocity its modulators have) */
        vd_env_set(&o->fenv, ofs_rise(p->attack), 0.05f, 1.0f, 0.05f, OFS_SR);   /* (sounding: their rise) */
        o->fenv.level = 0.0f; o->fenv.stage = sounding ? 1 : 0;
        vd_env_set(&o->amp, p->attack, 0.05f, 1.0f, p->release, OFS_SR);
        vd_env_gate(&o->amp, 1);
        if (sounding) ofs_go_on(o, was);
        break; }
    case OFE_PM: opm_on(o, &pp->p.pm, sounding); break;
    case OFE_WT: owt_on(o, &pp->p.wt, sounding); if (sounding) ofs_go_on(o, was); break;
    default: ome_on(o, &pp->p.me, part, sounding); if (sounding && pp->p.me.vel) ofs_go_on(o, was); break;
    }
    if (!sounding)                                 /* (OFS_XP's rotor, its speed, the layer's two phases; the gain) */
        for (int i = 0; i < OFS_NXP; i++)
            if (OFS_XP[i].pid == pid) {
                float *q = OFS_XQ(o, pp->engine);
                q[0] = q[2] = q[3] = 0.0f;
                q[1] = 0.8f; *OFS_XQG(o, pp->engine) = 1.0f;
                if (pp->engine != OFE_AN && pp->engine != OFE_WT) o->flt.ic1 = o->flt.ic2 = 0.0f;
            }
    if (pid == OFS_FLUTE && pp->engine == OFE_PM && pp->p.pm.type == OPM_BLOWN) ofs_pipe(o, sounding, was);
    o->active = 1;
    o->take = 0;
}

/* (Overfall FM) a slow sound (a pad, a drone) with every voice sounding: the one taken over jumped to the new note at
 * full level, a hiccup. Instead it fades out over OFS_TAKE blocks (~12 ms) on its old note, and the new one swells in
 * from nothing as the others do. Fast sounds, a sound's own glide and one voice at a time (MONO, LEGATO): at once, as before.
 * true: that is under way, the note starts when it is done */
#define OFS_TAKE 16
OFS_FN static bool ofs_taken(ofs_voice_t *o, const ofs_patch *pp, int pid, int note, int vel)
{
    float a = pp->engine == OFE_AN ? pp->p.an.aa : pp->engine == OFE_FM ? pp->p.fm.attack : pp->engine == OFE_WT ? pp->p.wt.aa :
              pp->engine == OFE_ME ? pp->p.me.attack : 0.0f;
    if (!o->active || o->pid != (int16_t)pid || a < 0.05f || (o->note == note && !o->take)) return false;
    if (!o->take) o->take = OFS_TAKE;
    o->tn = (uint8_t)note;
    o->tv = (uint8_t)vel;
    return true;
}
/* a block of its fade done; the last: the new note started (tv 0: let go meanwhile, no note) */
OFS_FN static void ofs_take_step(ofs_voice_t *o, int part)
{
    if (--o->take) return;
    o->active = 0;
    if (o->tv) ofs_start(o, o->pid, o->tn, o->tv, part);
}

/* (Overfall FM) a sixth note on a string (ten by hand): the part's strings to half rate, each sounding one's line to its
 * first OFS_HPN samples (each other one, two averaged; the newest last), voices 6..10's heads cleared in the rest. Rare:
 * from the flash (OFS_FAR) */
static void ofs_to_half(uint32_t p)
{
    static int16_t hs[OFS_HPN];
    ofs_voice_t *v = (ofs_voice_t *)ENG_MEM(p);
    for (int j = 0; j < OFS_POLY; ++j) {
        ofs_voice_t *o = &v[j];
        if (o->active && !(ofs_line(ofs_pp((int)p, o->pid)) && opm_str(o->pm_type))) o->active = 0;   /* (another sound's: its memory is the heads', it ends) */
        if (o->active) {
            for (int k = 0; k < OFS_HPN; ++k) {
                int a = (int)((o->pm_w - 1 - 2 * k) & (OFS_PN - 1)), b = (a - 1) & (OFS_PN - 1);
                hs[OFS_HPN - 1 - k] = (int16_t)(((int32_t)o->b.s[a] + o->b.s[b]) / 2);
            }
            for (int k = 0; k < OFS_HPN; ++k) o->b.s[k] = hs[k];
            o->pm_w = 0;
            o->md[3][1] = 0.0f;
        }
        uint32_t *w = (uint32_t *)(void *)((uint8_t *)&o->b + OFS_HPN * 2);
        for (uint32_t k = 0; k < OFS_HEAD / 4u; ++k) w[k] = 0;
    }
    ofs_xon[p] = 2;
}

OFS_FN static void ofs_note_on(track_t *t, voice_t *v)
{
    uint32_t p = (uint32_t)(t - trk) % NPART, i = (uint32_t)(v - t->v);
    if (i < OFS_POLY) {
        const ofs_patch *pp = ofs_patch_of(t);
        if (ofs_xon[p] == 1 && ofs_line(pp)) ofs_xon[p] = 0;   /* (the lines back: voices 6..10, another sound's, end) */
        else if (ofs_xon[p] == 2) {                /* (the whole lines back: the part quiet, or another sound: they end) */
            int any = 0;
            for (uint32_t k = 0; k < OFS_POLY10; ++k) any |= (k < OFS_POLY ? (ofs_voice_t *)ENG_MEM(p) + k : ofs_extra(p, k))->active;
            if (!any || !ofs_tenstr(pp)) {
                for (uint32_t k = 0; k < OFS_POLY10; ++k) (k < OFS_POLY ? (ofs_voice_t *)ENG_MEM(p) + k : ofs_extra(p, k))->active = 0;
                ofs_xon[p] = 0;
            }
        }
    } else if (i < OFS_POLY10 && ofs_xon[p] != 2 && ofs_tenstr(ofs_patch_of(t))) {
        if (ofs_xon[p] == 1)                       /* (voices 6..10 of a sound without a line, still sounding: they end) */
            for (uint32_t k = OFS_POLY; k < OFS_POLY10; ++k) ofs_extra(p, k)->active = 0;
        OFS_FAR(ofs_to_half)(p);
    } else if (i < OFS_POLY10 && ofs_line(ofs_patch_of(t)) && !ofs_tenstr(ofs_patch_of(t))) {
        return;                                    /* (a pipe's, nature's: five, no line for a sixth) */
    } else if (i < OFS_POLY10 && !ofs_xon[p]) {
        ofs_voice_t *f = (ofs_voice_t *)ENG_MEM(p);
        if (f->active && ofs_line(&OFS_PATCH[f->pid])) f->active = 0;   /* (the first one's line goes: it ends, another sound's) */
        uint32_t *w = (uint32_t *)(void *)ofs_extra(p, OFS_POLY);
        for (uint32_t k = 0; k < OFS_HEAD * (OFS_POLY10 - OFS_POLY) / 4u; k++) w[k] = 0;
        ofs_xon[p] = 1;
    }
    ofs_voice_t *o = ofs_voice_of(t, v);
    if (!o || (t->p[P_VOICE] == V_POLY && (!t->p[P_GLIDE] || t->p[P_GLMODE]) && v->vel && ofs_taken(o, ofs_patch_of(t), t->p[P_E0], v->note, v->vel))) return;
    const ofs_patch *pp = ofs_patch_of(t);
    ofs_from = pp->engine == OFE_PM && opm_str(pp->p.pm.type) && v->pitch_cur != v->pitch16
               ? vd_mtof((float)v->pitch_cur * (1.0f / 16.0f)) : 0.0f;
    ofs_start(o, t->p[P_E0], v->note, v->vel, (int)(t - trk) % NPART);
}

OFS_FN static int ofs_done(track_t *t, voice_t *v)
{
    ofs_voice_t *o = ofs_voice_of(t, v);
    return !o || !o->active;
}

/* (0.9) the track's LFO, by part (then ARP and SFX), as the glue sets it a half at a time (sa_fw.c sa_lfo_set) */
static volatile float ofs_lfo_cut[6], ofs_lfo_pit[6];        /* (added to BRIGHT; the pitch's factor less 1) */
OFS_FN static void ofs_run(ofs_voice_t *o, const ofs_patch *pp, int part, float fb, float *y, int n)
{
    int half = part >= 0 && part < 6 && ofs_half[part];
    ofs_h2 = part >= 0 && part < NPART && ofs_xon[part] == 2;
    const float f00 = o->freq;
    if (part >= 0 && part < 6) {
        o->freq = f00 * (1.0f + ofs_lfo_pit[part]);
        fb = vd_clamp(fb + ofs_lfo_cut[part], 0.0f, 1.0f);
    }
    float f0 = o->freq;
    ofs_xd = 1.0f;
    const ofs_xp *xp = 0;
    float *q = OFS_XQ(o, pp->engine), *qg = OFS_XQG(o, pp->engine);
    float t[CTL], *mix = y, gain = 1.0f;
    for (int i = 0; i < OFS_NXP; i++) if (OFS_XP[i].pid == o->pid) xp = &OFS_XP[i];
    if (xp && n <= CTL) { for (int i = 0; i < n; i++) t[i] = 0.0f; y = t; }   /* (on its own: y may hold other voices) */
    else xp = 0;
    if (xp || o->pid >= OFS_XBASE) {              /* (the orchestra's playing, a block at a time) */
        const ofs_x *x = xp ? &xp->x : &OFS_X[o->pid - OFS_XBASE];
        float dt = (float)n / OFS_SR, on = 0.0f, s = 0.0f;
        if (o->xt * 1000.0f < (float)x->in) { on = 1.0f - o->xt * 1000.0f / (float)x->in; on *= on; }
        float w = vd_clamp((o->xt - (float)x->after * 0.01f) * 2.0f, 0.0f, 1.0f);
        if (x->vib && w > 0.0f) {
            s = vd_sin(o->xp) * w;
            if (xp) gain = 1.0f - (float)xp->trm * 0.005f * (w + s);
            s *= (float)x->vib;
            o->xp += (float)x->rate * 0.1f * dt;
            if (o->xp >= 1.0f) o->xp -= 1.0f;
        }
        if (o->xt < 60.0f) o->xt += dt;
        if (xp && xp->rot) {                       /* the rotor: its pitch and its loudness a quarter turn apart */
            q[1] += ((w > 0.0f ? 6.7f : 0.8f) - q[1]) * dt * 1.6f;
            q[0] += q[1] * dt;
            if (q[0] >= 1.0f) q[0] -= 1.0f;
            s = vd_sin(q[0]) * (float)xp->rot;
            gain = 1.0f - 0.2f * (1.0f + vd_sin(q[0] + 0.25f)) * (0.5f + 0.5f * w);
        }
        o->freq = f0 * (1.0f + (s - (float)x->scoop * on) * 0.00057762f);   /* (a cent: ln 2 / 1200) */
        ofs_xd = 1.0f - (float)x->dull * 0.01f * on;
        fb = vd_clamp(fb + s * 0.006f, 0.0f, 1.0f);
        if (pp->engine != OFE_FM) fb *= 0.5f + 0.5f * ofs_xd;
    }
    switch (pp->engine) {
    case OFE_AN: oan_render(o, &pp->p.an, fb, y, n, half); break;
    case OFE_FM: ofm_render(o, &pp->p.fm, fb, y, n); break;
    case OFE_PM: opm_render(o, &pp->p.pm, fb, y, n); break;
    case OFE_WT: owt_render(o, &pp->p.wt, fb, y, n, half); break;
    default: ome_render(o, &pp->p.me, part, fb, y, n); break;
    }
    if (xp) {
        if (o->pid == OFS_FLUTE && gain > *qg + (float)n / (0.04f * OFS_SR)) gain = *qg + (float)n / (0.04f * OFS_SR);
        float a = o->amp.level * o->vel, g = *qg, dg = (gain - g) / (float)n, ch = o->xt < 0.4f ? vd_exp2(-o->xt * 32.0f) : 0.0f;
        float br = ((float)xp->air * a + (float)xp->chf * ch * o->vel * (o->held ? 1.0f : 0.0f)) * 0.01f;
        float l2 = xp->fal ? 0.25f : 0.5f, la = (float)xp->lay * 0.004f * a, d1 = o->freq * (float)xp->r1 * 0.0625f / OFS_SR, d2 = o->freq * (float)xp->r2 * 0.0625f / OFS_SR;
        if (d2 > 0.4f) d2 *= 0.5f;                 /* (1' past hearing: folds back an octave, as an organ's) */
        if (xp->fal) {                             /* (a piano: the knock low, the strings dying away) */
            la *= vd_exp2(-o->xt * 10.0f / (float)xp->fal * vd_sqrt(o->freq / 261.63f));
            d1 *= 1.0011f; d2 *= 1.0016f;
        }
        const bool bow = pp->engine == OFE_AN || pp->engine == OFE_WT;     /* (its filter is its own: a band by two poles; the hair's rasp goes with
                                                    * the string's saw, gripping and slipping) */
        if (br > 0.0005f && !bow) vd_svf_set(&o->fc, xp->fal ? 190.0f : o->freq * 2.0f, 0.9f + (xp->fal ? 0.0f : 4.0f * ch), OFS_SR);
        const float dgr = o->freq / OFS_SR;
        for (int i = 0; i < n; i++) {
            float z = t[i];
            if (br > 0.0005f && bow) {
                o->pm_lp += (vd_noise_next(&o->nz) - o->pm_lp) * 0.6f;
                o->pm_lp2 += (o->pm_lp - o->pm_lp2) * 0.22f;
                float gr = o->ph1 + dgr * (float)i;
                gr -= (float)(int)gr;
                gr *= gr;
                z += (o->pm_lp - o->pm_lp2) * br * (xp->fal ? 0.1f + 2.1f * gr * gr : 0.25f + 1.5f * gr);   /* (fal: in the slip only) */
            } else if (br > 0.0005f) z += vd_svf_tick(&o->flt, &o->fc, vd_noise_next(&o->nz)).bp * br;
            if (la > 0.0f) {
                z += (vd_sin(q[2]) + l2 * vd_sin(q[3])) * la;
                q[2] += d1; if (q[2] >= 1.0f) q[2] -= 1.0f;
                q[3] += d2; if (q[3] >= 1.0f) q[3] -= 1.0f;
                if (xp->rot) z = vd_tanh(z * 2.2f) * 0.5f;   /* (the valve amp, warm) */
            }
            g += dg;
            mix[i] += z * g;
        }
        *qg = gain;
    }
    o->freq = f00;
}

OFS_FN static void ofs_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    ofs_voice_t *o = ofs_voice_of(t, v);
    if (!o || !o->active || n > CTL) return;
    if (o->pid != (int16_t)t->p[P_E0]) { o->active = 0; return; }   /* (another sound: this voice ends) */
    const ofs_patch *pp = ofs_patch_of(t);
    int part = (int)(t - trk) % NPART;
    if (!o->take && !v->gate && o->held) {                    /* let go: the envelopes' release */
        o->held = 0;
        vd_env_gate(&o->amp, 0); vd_env_gate(&o->fenv, 0);
    }
    /* the pitch as Felucca plays it (glide, bend, TUNE, the LFO), in Hz */
    if (!o->take)                                 /* (taken over: the old note, fading) */
        o->freq = vd_mtof((float)m->pitch16 * (1.0f / 16.0f)) * (1.0f + (float)m->fine * (1.0f / 4096.0f));
    float fb = (float)clamp(t->p[P_E1], 0, 127) * (1.0f / 127.0f);   /* Overfall's BRIGHT */
    float y[CTL];
    for (uint32_t i = 0; i < n; i++) y[i] = 0.0f;
    ofs_macros(t->p[P_E2], t->p[P_E3]);
    ofs_run(o, pp, part, fb, y, (int)n);
    float g = OFS_GAIN / 32768.0f * o->gain;
    float a0 = (float)m->amp0 * g, a1 = (float)m->amp1 * g;
    if (o->take) { a0 *= (float)o->take / OFS_TAKE; a1 *= (float)(o->take - 1) / OFS_TAKE; }
    float da = (a1 - a0) / (float)n;
    for (uint32_t i = 0; i < n; i++, a0 += da) {
        float s = y[i] * a0;
        out[i] += (int32_t)(s > 60000.0f ? 60000.0f : s < -60000.0f ? -60000.0f : s);
    }
    if (o->take) ofs_take_step(o, part);
}

OFS_FN static void ofs_tick(uint32_t p)
{
    ofs_clock[p] += CTL;
    ofs_wow[p][0] += CTL * (0.55f / OFS_SR);
    ofs_wow[p][1] += CTL * (0.23f / OFS_SR);
    for (int k = 0; k < 2; k++) if (ofs_wow[p][k] >= 1.0f) ofs_wow[p][k] -= 1.0f;
}
OFS_FN static void ofs_block(track_t *t) { ofs_tick((uint32_t)(t - trk) % NPART); }

/* ---- (Overfall FM) the side: ARP's and SFX's voices, outside Felucca's parts (no track, no Felucca voice: the notes
 * straight from the groove, the envelopes Overfall's own). Mono out, at the voices' level (Felucca's voice scale);
 * fx.c sa_side_mix places and sends it. The voices in the pool ---- */
#define OFS_SIDES 2
#ifndef OFS_BUSY
#define OFS_BUSY() 0                         /* (the host tests: no load) */
#endif
#ifndef OFS_LM_OVER
#define OFS_LM_ADD(p) ((void)0)
#define OFS_LM_SUB(p) ((void)0)
#define OFS_LM_OVER(p) 0                     /* (the host tests: no load model) */
#endif
#define OFS_KILL 8                                /* a dropped side voice's fade, in blocks */
static const uint8_t OFS_SIDE_N[OFS_SIDES] = {3, 2};   /* (ARP three, SFX two: a held sound and the next) */
static ofs_voice_t ofs_side_v[5] __attribute__((section(".pool")));
static int16_t ofs_side_pid[OFS_SIDES];
OFS_FN static ofs_voice_t *ofs_side_first(int sd) { return &ofs_side_v[sd ? OFS_SIDE_N[0] : 0]; }
OFS_FN static void ofs_side_sound(int sd, int pid)       /* its sound (another: its voices end) */
{
    if ((unsigned)sd >= OFS_SIDES) return;
    ofs_side_pid[sd] = (int16_t)clamp(pid, 0, OFS_NPATCH - 1);
}
OFS_FN static void ofs_side_on(int sd, int note, int vel)
{
    if ((unsigned)sd >= OFS_SIDES) return;
    ofs_voice_t *v = ofs_side_first(sd), *o = 0;
    for (int i = 0; i < OFS_SIDE_N[sd] && !o; i++)   /* (the same note again: its voice; else a free one; else the
                                                     * oldest) */
        if (v[i].active && (v[i].take ? v[i].tn : v[i].note) == note) o = &v[i];
    int over = OFS_LM_OVER(NPART + sd);
    if (!o && (OFS_BUSY() || over))      /* (Overfall FM) the audio loaded (or the load model over its cap): the oldest one sounding taken
                                                     * over, no voice more */
        for (int i = 0; i < OFS_SIDE_N[sd]; i++)
            if (v[i].active && (!o || (int32_t)(v[i].age - o->age) < 0)) o = &v[i];
    for (int i = 0; i < OFS_SIDE_N[sd] && !o; i++)
        if (!v[i].active) o = &v[i];
    if (!o) {
        o = &v[0];
        for (int i = 1; i < OFS_SIDE_N[sd]; i++)
            if ((int32_t)(v[i].age - o->age) < 0) o = &v[i];
    }
    if (!o->active) OFS_LM_ADD(NPART + sd);
    if (over)                                         /* (over the cap: the side's other tails out as well) */
        for (int i = 0; i < OFS_SIDE_N[sd]; i++)
            if (&v[i] != o && v[i].active && !v[i].held && !v[i].take && !v[i].kill) {
                v[i].kill = OFS_KILL;
                OFS_LM_SUB(NPART + sd);
            }
    if (!o->kill && vel && ofs_taken(o, ofs_pp(NPART + sd, ofs_side_pid[sd]), ofs_side_pid[sd], note, vel)) return;
    o->kill = 0;
    ofs_start(o, ofs_side_pid[sd], note, vel, NPART + sd);
}
OFS_FN static void ofs_side_off(int sd, int note)
{
    if ((unsigned)sd >= OFS_SIDES) return;
    ofs_voice_t *v = ofs_side_first(sd);
    for (int i = 0; i < OFS_SIDE_N[sd]; i++)
        if (v[i].active && v[i].take) { if (v[i].tn == note) v[i].tv = 0; }
        else if (v[i].active && v[i].held && v[i].note == note) {
            v[i].held = 0;
            vd_env_gate(&v[i].amp, 0); vd_env_gate(&v[i].fenv, 0);
        }
}
OFS_FN static void ofs_side_all_off(int sd)
{
    if ((unsigned)sd >= OFS_SIDES) return;
    ofs_voice_t *v = ofs_side_first(sd);
    for (int i = 0; i < OFS_SIDE_N[sd]; i++)
        if (v[i].active && v[i].take) v[i].tv = 0;
        else if (v[i].active && v[i].held) {
            v[i].held = 0;
            vd_env_gate(&v[i].amp, 0); vd_env_gate(&v[i].fenv, 0);
        }
}
/* a block of side sd into y (added, n <= CTL), BRIGHT fb 0..1; 1: something sounded */
OFS_FN static int ofs_side_render(int sd, float fb, int reso, int env, float *y, int n)
{
    if ((unsigned)sd >= OFS_SIDES || n > CTL) return 0;
    ofs_voice_t *v = ofs_side_first(sd);
    const ofs_patch *pp = ofs_pp(NPART + sd, ofs_side_pid[sd]);
    int any = 0;
    float t[CTL];
    ofs_tick(NPART + (uint32_t)sd);
    for (int i = 0; i < OFS_SIDE_N[sd]; i++) {
        ofs_voice_t *o = &v[i];
        if (!o->active) continue;
        if (o->pid != ofs_side_pid[sd]) { o->active = 0; continue; }
        for (int k = 0; k < n; k++) t[k] = 0.0f;
        ofs_macros(reso, env);
        ofs_run(o, pp, NPART + sd, fb, t, n);
        float g = OFS_GAIN * o->gain;
        if (o->kill) {                             /* (dropped: faded out over OFS_KILL blocks, ~6 ms, then gone) */
            float g0 = g * (float)o->kill / (float)OFS_KILL, dg = g / ((float)OFS_KILL * (float)n);
            for (int k = 0; k < n; k++) y[k] += t[k] * (g0 - dg * (float)k);
            if (!--o->kill) o->active = 0;
        } else if (o->take) {
            float g0 = g * (float)o->take / OFS_TAKE, dg = g / ((float)OFS_TAKE * (float)n);
            for (int k = 0; k < n; k++) y[k] += t[k] * (g0 - dg * (float)k);
            ofs_take_step(o, NPART + sd);
        } else {
            for (int k = 0; k < n; k++) y[k] += t[k] * g;
        }
        any = 1;
    }
    return any;
}
/* the CPU over its budget (audio.c shed_voice): one of the side's voices dropped, the oldest; held 0: only one already
 * let go. 1: one was */
OFS_FN static int ofs_side_shed(int held)
{
    ofs_voice_t *best = 0;
    for (int i = 0; i < OFS_SIDE_N[0] + OFS_SIDE_N[1]; i++) {
        ofs_voice_t *o = &ofs_side_v[i];
        if (!o->active || o->kill || (o->held && !held)) continue;
        if (!best || (int32_t)(o->age - best->age) < 0) best = o;
    }
    if (!best) return 0;
    best->kill = OFS_KILL;
    return 1;
}

static const preset_t OFS_PRESETS[] = {
    {"OVERFALL", {0, 64, 0, 0, 0, 0, 0, 0}, {0, 64, 127, 40}, 0, 0, FX(0, 0, 0, 0), 0},
};
static const engine_t ENG_OVERFALL = {
    .name = "OVERFALL",
    .page_title = {"SOUND", "-"},
    .edit = {
        {"SOUND", F_INT, 0, 511, 0, 0, 0},
        {"BRIT", F_PCT, 0, 127, 64, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
    },
    .presets = OFS_PRESETS,
    .npresets = 1,
    .knob = {P_E0, P_E1, P_E2, P_E3},
    .poly = OFS_POLY,
    .note_on = ofs_note_on,
    .render = ofs_render,
    .block = ofs_block,
    .ownenv = 1,
    .done = ofs_done,
    .mem = sizeof(ofs_voice_t) * OFS_POLY,
};
#undef clamp                                       /* (the rest of the firmware: dsp.c's) */
