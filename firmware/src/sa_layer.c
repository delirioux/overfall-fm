/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM layer engine (sa_layer.h): the patterns, the modifiers as transforms of time spans, the arpeggiator, the
 * chords, and the bar's notes played in time. */
#include "sa_layer.h"

#if TUNA_FREESTANDING                             /* the FM-1 has no C library: Felucca's libc.c has these */
#include <stddef.h>
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
#else
#include <string.h>
#endif

static inline __attribute__((always_inline)) int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t fdiv(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }   /* floor, b > 0 */
static uint32_t hash2(uint32_t a, uint32_t b)
{
    uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2));
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}
static void cpy(char *d, const char *s, int n)
{
    int i = 0;
    for (; s[i] && i + 1 < n; ++i) d[i] = s[i];
    if (n > 0) d[i] = 0;
}
static void cat(char *d, const char *s, int n)
{
    int k = 0;
    while (d[k]) ++k;
    cpy(d + k, s, n - k);
}

/* ---- names ---------------------------------------------------------------------------------------------------- */
static const char *const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
const char *sa_note_name(int pc) { return NOTE_NAMES[((pc % 12) + 12) % 12]; }
static const char *const SCALE_NAMES[SA_SCALES] = {"MINOR", "DORIAN", "PHRYGIAN", "MAJOR", "LYDIAN"};
const char *sa_scale_name(int sc) { return SCALE_NAMES[clampi(sc, 0, SA_SCALES - 1)]; }
static const uint8_t SCALE[SA_SCALES][7] = {
    {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11},
    {0, 2, 4, 6, 7, 9, 11}};                     /* (Overfall FM: LYDIAN, the raised fourth) */
/* (Overfall FM) Overfall's kits after SOFT, named to fit the KIT card, no KIT in a name, none twice: CRISP, BIG 808,
 * CLUB, PLUSH, R-BOX, TECHNO, VINYL, FUNK, TRAP, SESSION, JAZZ, SWING, MARCH, FEATHER, LOUNGE, METAL (Overfall's TIGHT,
 * BOOM, CLUB, SOFT, RHYTHM BOX, TECHNO, LO-FI, DISCO, TRAP, SESSION DRUMS, JAZZ BRUSHES, BIG BAND, MARCHING, FEATHER,
 * LOUNGE and METAL kits) */
static const char *const KIT_NAMES[SA_KITS] = {"TECH", "HOUSE", "DEEP", "HARD", "BOOM", "TIGHT", "AFRO", "DUSTY",
                                               "CLASSIC", "ROOM", "VINTAGE", "MINIMAL", "VOLT", "GARAGE", "DISCO",
                                               "BREAKS", "DUB", "LO-FI", "IRON", "ACID", "HYPNO", "RUMBLE", "PUNCH", "SOFT",
                                               "CRISP", "BIG 808", "CLUB", "PLUSH", "R-BOX",
                                               "TECHNO", "VINYL", "FUNK", "TRAP", "SESSION",
                                               "JAZZ", "SWING", "MARCH", "FEATHER", "LOUNGE", "METAL"};
const char *sa_kit_name(int kit) { return KIT_NAMES[clampi(kit, 0, SA_KITS - 1)]; }
static const char *const DV_NAMES[SA_DVS] = {"KICK", "SNARE", "CLAP", "HAT", "OPEN HAT", "RIDE", "CRASH", "RIM",
                                             "TOM", "LOW TOM", "CONGA", "COWBELL", "CLAVE", "SHAKER", "TAMB",
                                             "BONGO", "WOOD", "CABASA", "ZAP"};
/* their notes: General MIDI's; the PERC row's on Overfall FM's own notes 82..87 (eng_drum.c SA_PERC: the drum engine's
 * percussion on the PERC row's channel; RIDE and CRASH, never offered, play the tambourine) */
static const uint8_t DV_GM[SA_DVS] = {36, 38, 39, 42, 46, 82, 82, 37, 45, 41, 63, 85, 75, 70, 82, 83, 84, 86, 87};
const char *sa_dv_name(int dv) { return DV_NAMES[clampi(dv, 0, SA_DVS - 1)]; }
/* the drums -> their rows (the drum engine's channels: the shaker is a closed hat, the conga a tom, the clave a rim;
 * PERC: tambourine, bongo, wood block, cowbell, cabasa, zap, on its own channel) */
static const uint8_t DV_ROW[SA_DVS] = {SA_DR_KICK, SA_DR_SNARE, SA_DR_CLAP, SA_DR_HATS, SA_DR_HATS, SA_DR_PERC,
                                       SA_DR_PERC, SA_DR_RIM, SA_DR_TOMS, SA_DR_TOMS, SA_DR_TOMS, SA_DR_PERC,
                                       SA_DR_RIM, SA_DR_HATS, SA_DR_PERC, SA_DR_PERC, SA_DR_PERC, SA_DR_PERC,
                                       SA_DR_PERC};
static const uint8_t ROW_DEF[SA_DROWS] = {SA_DV_KICK, SA_DV_SNARE, SA_DV_CLAP, SA_DV_HAT, SA_DV_TOM, SA_DV_RIM,
                                          SA_DV_TAMB};
static const char *const ROW_NAMES[SA_DROWS] = {"KICK", "SNARE", "CLAP", "HATS", "TOMS", "RIM", "PERC"};
int sa_dv_row(int dv) { return DV_ROW[clampi(dv, 0, SA_DVS - 1)]; }
static const char *const DVAR_NAMES[SA_DVARS] = {"", "TIGHT", "ROOM", "HIGH", "LOW", "80", "10", "DEEP"};
static const char *const CLAP_NAMES[SA_DVARS] = {"", "TIGHT", "ROOM", "HIGH", "LOW", "80", "77", "DEEP"};
static const char *const PERC_NAMES[SA_DVARS] = {"", "TIGHT", "ROOM", "HIGH", "LOW", "DARK", "BRIGHT", "DEEP"};
const char *sa_dvar_name(int row, int v)
{
    return (row == SA_DR_CLAP ? CLAP_NAMES : row == SA_DR_PERC ? PERC_NAMES : DVAR_NAMES)[clampi(v, 0, SA_DVARS - 1)];
}
const char *sa_row_name(int row) { return ROW_NAMES[clampi(row, 0, SA_DROWS - 1)]; }
int sa_row_voices(int row, uint8_t *out)
{
    int n = 0;
    for (int v = 0; v < SA_DVS; ++v)
        if (DV_ROW[v] == row && v != SA_DV_RIDE && v != SA_DV_CRASH) out[n++] = (uint8_t)v;   /* (no ride nor crash) */
    return n;
}
uint8_t sa_dv_gm(int dv) { return DV_GM[clampi(dv, 0, SA_DVS - 1)]; }
static const char *const RATE_NAMES[SA_RATES] = {"1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"};
static const uint8_t RATE_TICKS[SA_RATES] = {24, 12, 8, 6, 4, 3};
const char *sa_rate_name(int r) { return RATE_NAMES[clampi(r, 0, SA_RATES - 1)]; }

/* ---- the chord progressions: scale degrees (0 = the key's chord), each lasting BARS ---- */
static const struct { uint8_t n, deg[4]; } PROG[SA_PROGS] = {
    {1, {0}},          /* ONE CHORD */
    {2, {0, 5}},       /* i  VI */
    {2, {0, 3}},       /* i  iv */
    {2, {0, 6}},       /* i  VII */
    {4, {0, 6, 5, 6}}, /* i  VII  VI  VII */
    {4, {0, 4, 5, 3}}, /* i  v  VI  iv */
    {4, {0, 2, 6, 5}}, /* i  III  VII  VI */
    {2, {0, 1}},       /* i  ii */
    {4, {5, 6, 0, 0}}, /* VI  VII  i  i */
    {4, {0, 3, 6, 2}}, /* i  iv  VII  III */
};
static const char *const ROMAN[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
/* (Overfall FM) the chord types: MY CHORDS all 16, a step's own chord (MODE NOTE) the first 8 */
static const struct { uint8_t n, iv[4]; const char *sfx, *name; } CT[SA_CTYPES] = {
    {3, {0, 4, 7, 0}, "", "MAJ"},          {3, {0, 3, 7, 0}, "m", "MIN"},       {4, {0, 4, 7, 10}, "7", "7"},
    {4, {0, 4, 7, 11}, "maj7", "MAJ7"},    {4, {0, 3, 7, 10}, "m7", "MIN7"},    {3, {0, 3, 6, 0}, "dim", "DIM"},
    {3, {0, 2, 7, 0}, "sus2", "SUS2"},     {3, {0, 5, 7, 0}, "sus4", "SUS4"},   {3, {0, 4, 8, 0}, "aug", "AUG"},
    {4, {0, 4, 7, 9}, "6", "6"},           {4, {0, 3, 7, 9}, "m6", "MIN6"},     {4, {0, 4, 10, 14}, "9", "9"},
    {4, {0, 3, 10, 14}, "m9", "MIN9"},     {4, {0, 4, 7, 14}, "add9", "ADD9"},  {4, {0, 5, 7, 10}, "7sus4", "7SUS4"},
    {4, {0, 3, 6, 10}, "m7b5", "M7B5"},
};
const char *sa_ctype_name(int t) { return CT[clampi(t, 0, SA_CTYPES - 1)].name; }
void sa_chord_label(int root, int type, char *out, int max)
{
    cpy(out, sa_note_name(((root % 12) + 12) % 12), max);
    cat(out, CT[clampi(type, 0, SA_CTYPES - 1)].sfx, max);
}
int sa_chord_guess(const int *notes, int n, int *root)
{
    int best = -1, bt = 0, br = notes[0];
    for (int i = 0; i < n; ++i) {                  /* (each note as the root: the type its intervals fit best) */
        uint16_t m = 0;
        for (int j = 0; j < n; ++j) m |= (uint16_t)(1u << (((notes[j] - notes[i]) % 12 + 12) % 12));
        for (int t = 0; t < SA_CFREE; ++t) {
            uint16_t c = 0;
            for (int k = 0; k < CT[t].n; ++k) c |= (uint16_t)(1u << (CT[t].iv[k] % 12));
            int hit = __builtin_popcount(m & c), miss = __builtin_popcount(c & ~m), extra = __builtin_popcount(m & ~c);
            int sc = 4 * hit - 3 * miss - 2 * extra - (notes[i] > notes[0] ? 1 : 0);   /* (alike: the lowest the root) */
            if (sc > best) best = sc, bt = t, br = notes[i];
        }
    }
    int lo = br;                                   /* (the root at the lowest note's octave or above it) */
    for (int j = 0; j < n; ++j) if (notes[j] < lo) lo = notes[j];
    while (br - 12 >= lo) br -= 12;
    *root = br;
    return bt;
}
bool sa_ft_has(const sa_code *c, int st, int key, int note)
{
    int t = sa_ft_get(c, st), r = key + c->sn[st];
    for (int k = 0; k < CT[t].n; ++k) if (((note - r - CT[t].iv[k]) % 12 + 12) % 12 == 0) return true;
    return false;
}
/* (Overfall FM) MY CHORDS from a progression: its chords as they sound in the key (triads: MAJ, MIN, DIM) */
void sa_my_from(sa_harm *h, int prog)
{
    int p = clampi(prog, 0, SA_PROGS - 1), sc = clampi(h->scale, 0, SA_SCALES - 1);
    h->myn = PROG[p].n;
    for (int i = 0; i < PROG[p].n && i < 8; ++i) {
        int d = PROG[p].deg[i];
        int r = (h->key + SCALE[sc][d]) % 12, th = (SCALE[sc][(d + 2) % 7] - SCALE[sc][d] + 12) % 12,
            fi = (SCALE[sc][(d + 4) % 7] - SCALE[sc][d] + 12) % 12;
        h->my[i] = (uint8_t)(r | (fi == 6 ? 5 : th == 3 ? 1 : 0) << 4);
    }
}
static bool deg_minor(int sc, int d)
{
    int r = SCALE[sc][d % 7], t = SCALE[sc][(d + 2) % 7];
    return ((t - r + 12) % 12) == 3;
}
void sa_prog_name(int p, char *out, int max)
{
    if (p == SA_PROG_MY) { cpy(out, "MY CHORDS", max); return; }   /* (Overfall FM) the user's own */
    p = clampi(p, 0, SA_PROGS - 1);
    out[0] = 0;
    if (PROG[p].n == 1) {
        cpy(out, "OFF", max);                      /* (Overfall FM) no progression: the key's chord all along */
        return;
    }
    for (int i = 0; i < PROG[p].n; ++i) {
        int d = PROG[p].deg[i];
        char r[8];
        cpy(r, ROMAN[d], sizeof r);
        if (deg_minor(SA_SC_MINOR, d))             /* minor chords in small letters (named as in the minor key) */
            for (char *c = r; *c; ++c) *c = (char)(*c - 'A' + 'a');
        if (i) cat(out, "-", max);
        cat(out, r, max);
    }
}

/* ---- the steps ------------------------------------------------------------------------------------------------- */
#define SA_STEP0 40                                 /* (tones from SA_STEP0 - 20: scale steps, SA_STEP0 the root) */
#define SA_STEP(k) ((uint8_t)(SA_STEP0 + (k)))
/* (Overfall FM) the time signatures: sixteenths a bar and the groups' starts. A pattern is a bar of 4/4 in its own time:
 * a shorter bar plays its first sixteenths, a longer one runs on into its next bar */
#define MB(a, b, c, d, e) ((1u << (a)) | (1u << (b)) | (1u << (c)) | (1u << (d)) | (1u << (e)))   /* (the groups' starts;
                                                    * a start repeated where there are fewer) */
static const struct { uint8_t n; uint32_t beats; const char *name; } METER[SA_METERS] = {
    {16, MB(0, 4, 8, 12, 12), "4/4"}, {12, MB(0, 4, 8, 8, 8), "3/4"}, {12, MB(0, 6, 6, 6, 6), "6/8"},
    {24, MB(0, 6, 12, 18, 18), "12/8"}, {20, MB(0, 4, 8, 12, 16), "5/4"}, {14, MB(0, 4, 8, 8, 8), "7/8 2+2+3"},
    {14, MB(0, 6, 10, 10, 10), "7/8 3+2+2"}, {10, MB(0, 6, 6, 6, 6), "5/8 3+2"}, {16, MB(0, 6, 12, 12, 12), "8/8 3+3+2"}};
#undef MB
int sa_meter_steps(int m) { return METER[(unsigned)m % SA_METERS].n; }
uint32_t sa_meter_beats(int m) { return METER[(unsigned)m % SA_METERS].beats; }
const char *sa_meter_name(int m) { return METER[(unsigned)m % SA_METERS].name; }
/* (Overfall FM, CPU) SA_RAM: the sequencer's every-block path run from internal RAM on the FM-1 (.ram_text.ofs, as the
 * engines' OFS_FN), not from the flash through the cache: its code was cold each block (DIAG: SEQ 21-26 % of a half). It
 * calls nothing in the flash directly (out of a call's reach): SA_FAR, through a pointer the compiler cannot fold */
#if defined(OFS_RAMCODE) && OFS_RAMCODE
#define SA_RAM __attribute__((section(".ram_text.ofs")))
#else
#define SA_RAM
#endif
static inline __attribute__((always_inline)) void *sa_far_p(void *p) { void *volatile q = p; return q; }
#define SA_FAR(fn) ((__typeof__(&fn))sa_far_p((void *)&fn))
SA_RAM static inline __attribute__((always_inline)) int bar_ticks_r(const sa_groove *g) { return g->tpb > 0 ? g->tpb : SA_TPB; }
static inline __attribute__((always_inline)) int bar_ticks(const sa_groove *g) { return g->tpb > 0 ? g->tpb : SA_TPB; }
/* ---- the modifiers: one flat list, grouped by type, for ALGORITHM to turn through ---- */
typedef struct { uint8_t type, lo, hi; } mrange;   /* values lo..hi (the meaning per type: below) */
static const mrange MODS[] = {
    {SA_M_OFF, 0, 0},
    {SA_M_FAST, 2, 4},                             /* x2 x3 x4 */
    {SA_M_SLOW, 2, 4},                             /* /2 /3 /4 */
    {SA_M_REV, 0, 0},
    {SA_M_EVERY, 2, 8},                            /* every n bars: reversed (2..8) */
    {SA_M_THIN, 1, 9},                             /* 10 .. 90 % of the notes left out */
    {SA_M_EUCLID, 1, 15},                          /* k hits spread over 16 */
    {SA_M_SHIFT, 0, 15},                           /* by -8 .. +7 sixteenths (val - 8, 0 left out) */
    {SA_M_LEN, 3, 15},                             /* the first n sixteenths, looped */
    {SA_M_OCT, 0, 4},                              /* -2 .. +2 (val - 2, 0 left out), synth layers */
    {SA_M_PLY, 2, 4},                              /* each note n times */
};
#define NMODR ((int)(sizeof MODS / sizeof MODS[0]))
static bool mod_skip(int type, int mt, int v)
{
    if (mt == SA_M_SHIFT && v == 8) return true;
    if (mt == SA_M_OCT && (v == 2 || type != SA_T_SYNTH)) return true;
    return false;
}
int sa_mod_opts(int type)
{
    int n = 0;
    for (int r = 0; r < NMODR; ++r)
        for (int v = MODS[r].lo; v <= MODS[r].hi; ++v)
            n += !mod_skip(type, MODS[r].type, v);
    return n;
}
sa_mod sa_mod_opt(int type, int i)
{
    int n = 0;
    for (int r = 0; r < NMODR; ++r)
        for (int v = MODS[r].lo; v <= MODS[r].hi; ++v) {
            if (mod_skip(type, MODS[r].type, v)) continue;
            if (n++ == i) {
                sa_mod m = {MODS[r].type, (uint8_t)v};
                return m;
            }
        }
    sa_mod off = {SA_M_OFF, 0};
    return off;
}

/* ---- the query: a layer's notes over a span of ticks, the modifiers applied from the last one in (each one asks
 * the ones before it for the span it needs). One set of buffers, one per depth: the audio's bar line and the
 * screen's preview never run at once (the glue holds the audio off for the preview) ---- */
typedef struct { int32_t t; uint8_t d, tone, v; int8_t oct, n; } qev;   /* n: an own note (tone SA_NOTE) */
#define SA_NOTE 10                                 /* a query note's tone: an own pattern's note, n above the key */
/* (Overfall FM) an own step the composer wrote: a scale step from the bar's chord root, sn = SA_REL0 + k (k -20..20), in
 * the layer's octave (ooct): it follows the chords. Editing makes it a note (sa_own_make) */
#define SA_REL0 (-100)
#define SA_IS_REL(v) ((v) >= SA_REL0 - 20 && (v) <= SA_REL0 + 20)
#define QMAX 64
static qev QB[SA_MODS + 1][QMAX];
static int QN[SA_MODS + 1];
static qev QT[QMAX];                               /* a transform's inner result, copied out of the deeper buffer */

static void qadd(int k, int32_t t, int d, int tone, int oct, int v, int n)
{
    if (QN[k] >= QMAX) return;
    qev *e = &QB[k][QN[k]++];
    e->t = t;
    e->d = (uint8_t)clampi(d, 1, 255);
    e->tone = (uint8_t)tone;
    e->oct = (int8_t)clampi(oct, -4, 4);
    e->v = (uint8_t)clampi(v, 1, 127);
    e->n = (int8_t)n;
}

/* the active modifiers of a code, in order */
static int active_mods(const sa_code *c, sa_mod *out)
{
    int n = 0;
    for (int i = 0; i < SA_MODS; ++i)
        if (c->mod[i].type != SA_M_OFF && c->mod[i].type < SA_M_TYPES) out[n++] = c->mod[i];
    return n;
}

static void query(const sa_code *c, const sa_mod *m, int k, int layer, int32_t a, int32_t b);
static uint32_t drum_rnd = 0x2545F491u;              /* (Overfall FM) DRUM EDIT's CHANCE */

/* the inner (depth k - 1) result over [a, b), copied to QT; its count */
static int inner(const sa_code *c, const sa_mod *m, int k, int layer, int32_t a, int32_t b)
{
    query(c, m, k - 1, layer, a, b);
    int n = QN[k - 1];
    memcpy(QT, QB[k - 1], (size_t)n * sizeof(qev));
    return n;
}

/* (Overfall FM) the composed LEAD moves on: its bar is the motif of a 4-bar phrase counted from PLAY (it carries on over
 * the CHAIN's patterns): 1 the motif, 2 the motif a step or two away, 3 an answer (upside down, a beat or two later), 4
 * the cadence (home to the root). Which step and how much later: the phrase's own, so no two phrases alike. Only its
 * composed steps (chord-relative); edited ones are notes and play as written. 0: not the LEAD's */
static int lead_ph(const sa_code *c, int layer, int32_t cy)
{
    if (layer != SA_L_LEAD || c->type != SA_T_SYNTH || c->chord) return 0;
    return 1 + (int)(cy & 3);
}
static void query(const sa_code *c, const sa_mod *m, int k, int layer, int32_t a, int32_t b)
{
    QN[k] = 0;
    if (b <= a) return;
    if (k == 0) {                                  /* the pattern itself, a bar long, over and over */
        for (int32_t cy = fdiv(a, SA_TPB); cy <= fdiv(b - 1, SA_TPB); ++cy) {
            if (c->own) {                          /* the layer's own: its sixteenths */
                int lp = lead_ph(c, layer, cy), rot = 0, sh = 0, k0 = 0, last = -1;
                if (lp) {                          /* (Overfall FM) the composed LEAD: a 4-bar phrase (lead_ph) */
                    uint32_t h = (uint32_t)(cy >> 2) * 2654435761u + 0x9E37u;
                    h ^= h >> 15;
                    sh = (const int8_t[4]){2, 1, -2, 3}[h & 3u];
                    rot = 2 + 2 * (int)((h >> 4) & 1u);
                    for (int i = 0; i < 16; ++i)
                        if (SA_IS_REL(c->sn[i])) { if (last < 0) k0 = c->sn[i] - SA_REL0; last = i; }
                }
                for (int i = 0; i < 16; ++i) {
                    int32_t t = cy * SA_TPB + i * SA_TPS;
                    int v = (c->acc >> i) & 1u ? 124 : 104;
                    if (c->type == SA_T_DRUM && ((c->hits >> i) & 1u)) {   /* (Overfall FM) DRUM EDIT's CHANCE and NUDGE */
                        int nd = SA_NUDGE_T[sa_nudge(c, i)];
                        if (sa_chance(c, i)) {
                            if (t < a || t >= b) continue;   /* (drawn once, in the step's own window) */
                            drum_rnd = drum_rnd * 1664525u + 1013904223u;
                            if ((drum_rnd >> 24) % 100u >= SA_CHANCE_PCT[sa_chance(c, i)]) continue;
                        }
                        if (nd > 0 || i > 0) t += nd;   /* (the bar's first never before the bar) */
                    }
                    if (c->type == SA_T_DRUM && ((c->hits >> i) & 1u) && sa_roll(c, i)) {   /* a ROLL: its hits in the
                                                    * step (X4: 0 2 3 5 ticks of its 6), rising 72 % .. 100 % (Overfall's) */
                        int nr = SA_ROLL_N[sa_roll(c, i)];
                        for (int h = 0; h < nr; ++h) {
                            int32_t th = t + (h * 2 * SA_TPS + nr) / (2 * nr);
                            if (th >= a && th < b)
                                qadd(0, th, SA_TPS / nr, 0, 0, h ? v * (72 + 28 * h / (nr - 1)) / 100 : v, 0);
                        }
                        continue;
                    }
                    if (t < a || t >= b) continue;
                    if (c->type == SA_T_DRUM) {
                        if ((c->hits >> i) & 1u) qadd(0, t, c->sl[i] > 1 ? c->sl[i] * SA_TPS : 3, 0, 0, v, 0);   /* (a
                                                    * length set: its note that long, MIDI out) */
                    } else if (((c->chord >> i) & 1u) && c->cmode == SA_CM_NOTE && c->sn[i] != SA_NO_NOTE &&
                               !SA_IS_REL(c->sn[i])) {   /* (Overfall FM) MODE NOTE: its own chord, fixed, from its root */
                        int ft = sa_ft_get(c, i);
                        for (int q = 0; q < CT[ft].n; ++q)
                            qadd(0, t, c->sl[i] * SA_TPS, SA_NOTE, 0, v - 4 * q, c->sn[i] + CT[ft].iv[q]);
                    } else if ((c->chord >> i) & 1u) {
                        qadd(0, t, c->sl[i] * SA_TPS, SA_CH, 0, v, sa_step_inv(c, i));   /* (its inversion) */
                    } else if (lp == 3) {              /* (the answer: the motif upside down, a beat or two later) */
                        int si = (i - rot) & 15;
                        if (SA_IS_REL(c->sn[si]) && (si < 12 || i >= si))
                            qadd(0, t, clampi(c->sl[si], 1, 16 - i) * SA_TPS,
                                 SA_STEP(clampi(2 * k0 - (c->sn[si] - SA_REL0), -20, 20)), 0,
                                 (c->acc >> si) & 1u ? 124 : 104, 0);
                    } else if (SA_IS_REL(c->sn[i])) {
                        int kk = c->sn[i] - SA_REL0, len = c->sl[i];
                        if (lp == 2) kk += sh;             /* (the motif again, a step or two away) */
                        else if (lp == 4 && i >= 8) {      /* (the cadence: home to the root, held) */
                            if (i == last) { kk = kk > 3 ? 7 : kk < -3 ? -7 : 0; len = 16 - i; }
                            else kk /= 2;
                        }
                        qadd(0, t, len * SA_TPS, SA_STEP(clampi(kk, -20, 20)), 0, v, 0);
                    } else if (c->sn[i] != SA_NO_NOTE) {
                        qadd(0, t, c->sl[i] * SA_TPS, SA_NOTE, 0, v, c->sn[i]);
                    }
                }
            }                                      /* (Overfall FM: no pattern library: an own one, or nothing) */
        }
        return;
    }
    sa_mod md = m[k - 1];
    int n, x = md.val;
    switch (md.type) {
    case SA_M_FAST:
        n = inner(c, m, k, layer, a * x, b * x);
        for (int i = 0; i < n; ++i) qadd(k, fdiv(QT[i].t, x), QT[i].d / x, QT[i].tone, QT[i].oct, QT[i].v, QT[i].n);
        break;
    case SA_M_SLOW:
        n = inner(c, m, k, layer, fdiv(a, x), fdiv(b + x - 1, x));
        for (int i = 0; i < n; ++i) {
            int32_t t = QT[i].t * x;
            if (t >= a && t < b) qadd(k, t, QT[i].d * x, QT[i].tone, QT[i].oct, QT[i].v, QT[i].n);
        }
        break;
    case SA_M_REV:
    case SA_M_EVERY:
        for (int32_t cy = fdiv(a, SA_TPB); cy <= fdiv(b - 1, SA_TPB); ++cy) {
            int32_t c0 = cy * SA_TPB;
            bool rev = md.type == SA_M_REV || (x > 0 && ((cy % x) + x) % x == x - 1);
            n = inner(c, m, k, layer, c0, c0 + SA_TPB);
            for (int i = 0; i < n; ++i) {
                int32_t t = QT[i].t;
                if (rev) {
                    t = c0 + SA_TPB - (QT[i].t - c0) - QT[i].d;
                    if (t < c0) t = c0;
                }
                if (t >= a && t < b) qadd(k, t, QT[i].d, QT[i].tone, QT[i].oct, QT[i].v, QT[i].n);
            }
        }
        break;
    case SA_M_THIN:
        n = inner(c, m, k, layer, a, b);
        for (int i = 0; i < n; ++i)
            if ((int)(hash2((uint32_t)QT[i].t, (uint32_t)layer * 31u + (uint32_t)k) % 100u) >= x * 10)
                qadd(k, QT[i].t, QT[i].d, QT[i].tone, QT[i].oct, QT[i].v, QT[i].n);
        break;
    case SA_M_EUCLID:
        for (int32_t cy = fdiv(a, SA_TPB); cy <= fdiv(b - 1, SA_TPB); ++cy) {
            int32_t c0 = cy * SA_TPB;
            n = inner(c, m, k, layer, c0, c0 + SA_TPB);
            if (n == 0) continue;
            int j = 0, last = -1;
            for (int s = 0; s < 16; ++s) {
                if (((s * x) % 16) >= x) continue;      /* (Bresenham: x hits spread over 16) */
                int next = 16;
                for (int s2 = s + 1; s2 < 16; ++s2)
                    if (((s2 * x) % 16) < x) { next = s2; break; }
                const qev *e = &QT[j % n];
                int32_t t = c0 + s * SA_TPS;
                int dmax = (next - s) * SA_TPS;
                if (t >= a && t < b) qadd(k, t, e->d < dmax ? e->d : dmax, e->tone, e->oct, e->v, e->n);
                j++;
                last = s;
            }
            (void)last;
        }
        break;
    case SA_M_SHIFT: {
        int32_t sh = (x - 8) * SA_TPS;
        n = inner(c, m, k, layer, a - sh, b - sh);
        for (int i = 0; i < n; ++i) qadd(k, QT[i].t + sh, QT[i].d, QT[i].tone, QT[i].oct, QT[i].v, QT[i].n);
        break;
    }
    case SA_M_LEN: {
        int32_t L = x * SA_TPS;
        for (int32_t j = fdiv(a, L); j <= fdiv(b - 1, L); ++j) {
            n = inner(c, m, k, layer, j * SA_TPB, j * SA_TPB + L);
            for (int i = 0; i < n; ++i) {
                int32_t t = j * L + (QT[i].t - j * SA_TPB);
                int d = QT[i].d;
                if (t + d > (j + 1) * L) d = (int)((j + 1) * L - t);
                if (t >= a && t < b) qadd(k, t, d, QT[i].tone, QT[i].oct, QT[i].v, QT[i].n);
            }
        }
        break;
    }
    case SA_M_OCT:
        n = inner(c, m, k, layer, a, b);
        for (int i = 0; i < n; ++i) qadd(k, QT[i].t, QT[i].d, QT[i].tone, QT[i].oct + (x - 2), QT[i].v, QT[i].n);
        break;
    case SA_M_PLY:
        n = inner(c, m, k, layer, a, b);
        for (int i = 0; i < n; ++i) {
            int d = QT[i].d / x;
            if (d < 1) d = 1;
            for (int r = 0; r < x; ++r) {
                int32_t t = QT[i].t + r * d;
                if (t >= a && t < b) qadd(k, t, d, QT[i].tone, QT[i].oct, QT[i].v - r * 8, QT[i].n);
            }
        }
        break;
    default:
        n = inner(c, m, k, layer, a, b);
        for (int i = 0; i < n; ++i) qadd(k, QT[i].t, QT[i].d, QT[i].tone, QT[i].oct, QT[i].v, QT[i].n);
        break;
    }
}

/* a layer's notes in bar `bar`, ticks [a, b) of it, into QB[depth] (sorted by tick); the count */
static int bar_query(const sa_code *c, int layer, int bar, int a, int b, qev **out)
{
    sa_mod m[SA_MODS];
    int k = active_mods(c, m);
    query(c, m, k, layer, (int32_t)bar * SA_TPB + a, (int32_t)bar * SA_TPB + b);
    qev *e = QB[k];
    int n = QN[k];
    for (int i = 1; i < n; ++i) {                  /* insertion sort by tick */
        qev v = e[i];
        int j = i - 1;
        while (j >= 0 && e[j].t > v.t) { e[j + 1] = e[j]; --j; }
        e[j + 1] = v;
    }
    *out = e;
    return n;
}

uint16_t sa_preview(const sa_groove *g, const sa_code *c, int layer, int bar)
{
    (void)g;
    if (c->type == SA_T_NONE || (c->pat == SA_PAT_OFF && !c->own)) return 0;
    qev *e;
    int n = bar_query(c, layer, bar < 0 ? 0 : bar, 0, SA_TPB, &e);
    uint16_t bits = 0;
    for (int i = 0; i < n; ++i) {
        int32_t t = e[i].t - (int32_t)(bar < 0 ? 0 : bar) * SA_TPB;
        int32_t end = t + 1, st = SA_TPB;                    /* (the arpeggiator: its steps as long as the note) */
        if (c->type == SA_T_SYNTH && c->amode != SA_AR_OFF && c->amode < SA_AR_MODES) {
            end = t + e[i].d > SA_TPB ? SA_TPB : t + e[i].d;
            st = RATE_TICKS[clampi(c->arate, 0, SA_RATES - 1)];
        }
        for (; t < end; t += st) if (t >= 0 && t < SA_TPB) bits |= (uint16_t)(1u << (t / SA_TPS));
    }
    return bits;
}

/* ---- the chords ---------------------------------------------------------------------------------------------- */
int sa_degree(const sa_harm *h, int deg)
{
    int o = deg >= 0 ? deg / 7 : -((6 - deg) / 7);
    return 12 * o + SCALE[h->scale % SA_SCALES][deg - 7 * o];
}

int sa_snap(const sa_harm *h, int note)
{
    const uint8_t *sc = SCALE[clampi(h->scale, 0, SA_SCALES - 1)];
    int best = note, bd = 99;
    for (int d = -6; d <= 6; ++d) {
        int pc = ((note + d - h->key) % 12 + 12) % 12;
        for (int i = 0; i < 7; ++i)
            if (sc[i] == pc) {
                int ad = d < 0 ? -d : d;
                if (ad < bd || (ad == bd && d < 0)) { bd = ad; best = note + d; }
            }
    }
    return best;
}

static void chord_of_bar(sa_groove *g, int bar)
{
    const sa_harm *h = &g->s.harm;
    int p = clampi(h->prog, 0, SA_PROGS - 1);
    int bars = h->bars >= 4 ? 4 : h->bars >= 2 ? 2 : 1;
    g->chord_nt = 0;
    if (h->prog == SA_PROG_MY && h->myn) {         /* (Overfall FM) MY CHORDS: the user's, as set (no cadence of ARC's) */
        int i = (bar < 0 ? 0 : bar / bars) % clampi(h->myn, 1, 8), r = h->my[i] & 15, t = clampi(h->my[i] >> 4, 0,
                                                                                                    SA_CTYPES - 1);
        int sc = clampi(h->scale, 0, SA_SCALES - 1), d = 0, dd = 12;
        for (int k = 0; k < CT[t].n; ++k) g->chord_pc[k] = (uint8_t)((r + CT[t].iv[k]) % 12);
        if (CT[t].n < 4) g->chord_pc[3] = g->chord_pc[0];
        g->chord_nt = CT[t].n;
        for (int k = 0; k < 7; ++k) {              /* (its degree: the scale's note nearest its root, for melodies) */
            int x = ((r - h->key - SCALE[sc][k]) % 12 + 12) % 12, e = x > 6 ? 12 - x : x;
            if (e < dd) dd = e, d = k;
        }
        g->chord_deg = (uint8_t)d;
        sa_chord_label(r, t, g->chord_name, sizeof g->chord_name);
        return;
    }
    int i = (bar < 0 ? 0 : bar / bars) % PROG[p].n;
    int d = PROG[p].deg[i], sc = clampi(h->scale, 0, SA_SCALES - 1);
    bool tg = false;
    for (int k = 0; k < 2 && !tg && !g->freeze; ++k) {   /* (Overfall FM) a song section's last four bars: V7, vi (minor: bVI,
                                                    * dorian's borrowed, its own being diminished), IV, V7; the next
                                                    * section home, as long as a chord lasts */
        int x = bar - g->trug[k];
        if (g->trug[k] < 0 || x < 0) continue;
        if (x >= 4) {
            if (bar / bars == (g->trug[k] + 4) / bars) d = 0, tg = true;
            continue;
        }
        tg = true;
        bool flat6 = x == 1 && (SCALE[sc][2] - SCALE[sc][5] + 12) % 12 == 6;
        if (x == 2) { d = 3; continue; }
        if (x == 1 && !flat6) { d = 5; continue; }
        static const uint8_t V7[4] = {0, 4, 7, 10}, MAJ7[4] = {0, 4, 7, 11};
        int r = (h->key + (flat6 ? 8 : SCALE[sc][4])) % 12;
        for (int t = 0; t < 4; ++t) g->chord_pc[t] = (uint8_t)((r + (flat6 ? MAJ7 : V7)[t]) % 12);
        g->chord_deg = flat6 ? 3 : 4;              /* (bVI: a melody's steps as on the IV, major too) */
        cpy(g->chord_name, sa_note_name(g->chord_pc[0]), sizeof g->chord_name);
        if (!flat6) cat(g->chord_name, "7", sizeof g->chord_name);
        return;
    }
    {   /* (Overfall FM) ARC's cadence: the build's last bar the dominant, major with its seventh (in minor too: the
         * leading tone), V7; the drop after it home to i, or, every other cycle, the deceptive cadence (Trugschluss):
         * VI, then i the bar after; the progression on from there */
        int n = sa_intro_bars(g->s.intro), len = sa_arc_bars(g->s.arc), b = bar < 0 ? 0 : bar;
        if (len >= 4 && b >= n && !g->freeze && PROG[p].n > 1 && !tg) {   /* (CHORDS OFF: one chord, no cadence) */
            int q = (b - n) % len, c = (b - n) / len;
            if (q == len - 1) {
                int r = (h->key + SCALE[sc][4]) % 12;
                static const uint8_t V7[4] = {0, 4, 7, 10};
                for (int t = 0; t < 4; ++t) g->chord_pc[t] = (uint8_t)((r + V7[t]) % 12);
                g->chord_deg = 4;
                cpy(g->chord_name, sa_note_name(g->chord_pc[0]), sizeof g->chord_name);
                cat(g->chord_name, "7", sizeof g->chord_name);
                return;
            }
            if (c >= 1 && q == 0) d = c % 2 ? 0 : 5;   /* (the drop: home, or, every other cycle, VI) */
            else if (c >= 1 && c % 2 == 0 && q == 1) d = 0;   /* (then home, the bar after) */
        }
    }
    if ((SCALE[sc][(d + 4) % 7] - SCALE[sc][d] + 12) % 12 == 6)
        d = (d + 5) % 7;                           /* (a diminished chord in this scale: the chord a third below it,
                                                    * two of its notes the same: dorian's VI the IV, major's VII the
                                                    * V, minor's ii the VII; the bass never on the dim root) */
    for (int t = 0; t < 4; ++t)
        g->chord_pc[t] = (uint8_t)((h->key + SCALE[sc][(d + 2 * t) % 7]) % 12);
    g->chord_deg = (uint8_t)d;
    cpy(g->chord_name, sa_note_name(g->chord_pc[0]), sizeof g->chord_name);
    int third = (g->chord_pc[1] - g->chord_pc[0] + 12) % 12, fifth = (g->chord_pc[2] - g->chord_pc[0] + 12) % 12;
    if (fifth == 6) cat(g->chord_name, "dim", sizeof g->chord_name);
    else if (third == 3) cat(g->chord_name, "m", sizeof g->chord_name);
}

/* the MIDI note of a chord tone at an octave (the third, fifth and seventh above the root) */
static int tone_note(const sa_groove *g, int tone, int oct)
{
    int root = g->chord_pc[0], base = 12 * (oct + 1) + root;
    if (tone >= SA_STEP0 - 20 && tone != SA_NOTE && tone != SA_CH) {   /* a melody's scale step from the root */
        int d = g->chord_deg, k = tone - SA_STEP0;
        return base + sa_degree(&g->s.harm, d + k) - sa_degree(&g->s.harm, d);
    }
    if (tone == 4) return base + 12;
    int t = clampi(tone, 0, 3);
    return base + (g->chord_pc[t] - root + 12) % 12;
}

/* ---- the bar's notes ------------------------------------------------------------------------------------------- */
static void bn_add(sa_groove *g, int tick, int dur, int note, int vel, int layer)
{
    if (g->nbn >= SA_BAR_EVENTS || tick < 0 || tick >= bar_ticks(g)) return;
    tick += g->bn_off;                             /* (the next bar's, worked out ahead: past this one's end) */
    int i = g->nbn++;
    while (i > 0 && g->bn[i - 1].tick > tick) { g->bn[i] = g->bn[i - 1]; --i; }   /* kept sorted */
    sa_bar_note *b = &g->bn[i];
    b->tick = (uint8_t)tick;
    b->dur = (uint8_t)clampi(dur, 1, 255);
    b->note = (uint8_t)clampi(note, 0, 127);
    b->vel = (uint8_t)clampi(vel, 1, 127);
    b->layer = (uint8_t)layer;
}

/* the arpeggiator's i-th note of n (sorted low to high) */
static int arp_pick(int mode, uint32_t i, int n, int layer)
{
    if (n <= 1) return 0;
    uint32_t un = (uint32_t)n;
    switch (mode) {
    case SA_AR_DOWN: return n - 1 - (int)(i % un);
    case SA_AR_UPDOWN: { uint32_t p = i % (2 * un - 2); return (int)(p < un ? p : 2 * un - 2 - p); }
    case SA_AR_DOWNUP: { uint32_t p = i % (2 * un - 2); return n - 1 - (int)(p < un ? p : 2 * un - 2 - p); }
    case SA_AR_CONVERGE: { int k = (int)(i % un); return k % 2 ? n - 1 - k / 2 : k / 2; }
    case SA_AR_DIVERGE: { int k = n - 1 - (int)(i % un); return k % 2 ? n - 1 - k / 2 : k / 2; }
    case SA_AR_RANDOM: return (int)(hash2(i, (uint32_t)layer + 77u) % un);
    case SA_AR_THUMB: { uint32_t k = i % (2 * un - 2); return k % 2 ? 1 + (int)(k / 2) : 0; }
    case SA_AR_PINKY: { uint32_t k = i % (2 * un - 2); return k % 2 ? (int)(k / 2) : n - 1; }
    default: return (int)(i % un);
    }
}

/* a layer's code as it plays */
static const sa_code *code_now(const sa_groove *g, int l) { return &g->s.code[l]; }

static void layer_bar(sa_groove *g, int l, int bar, int ta, int tb)   /* (Overfall FM) its ticks [ta, tb) */
{
    const sa_code *c = code_now(g, l);
    if (c->type == SA_T_NONE || (c->pat == SA_PAT_OFF && !c->own)) return;
    qev *e;
    int n = bar_query(c, l, bar, ta, tb, &e);
    int32_t b0 = (int32_t)bar * SA_TPB;
    if (c->type == SA_T_DRUM) {                    /* LEVEL; ACCENT (env, 50: as written); CHANCE (cut) */
        const sa_live *v = &g->s.live[l];
        int lv = v->level, note = sa_dv_gm(c->sound), ac = v->env, ch = v->cut;
        for (int i = 0; i < n; ++i) {
            if (ch < 100) {
                uint32_t h = ((uint32_t)bar * 2654435761u) ^ ((uint32_t)e[i].t * 40503u) ^ ((uint32_t)l * 2246822519u);
                h ^= h >> 15;
                h *= 2654435761u;
                if ((int)((h >> 16) % 100u) >= ch) continue;
            }
            int vel = e[i].v;
            vel = vel >= 120 ? 90 + (vel - 90) * ac / 50 : vel * (150 - ac) / 100;
            vel = clampi(vel, 20, 127);
            bn_add(g, (int)(e[i].t - b0), e[i].d, note, vel * (20 + lv * 80 / 100) / 100, l);
        }
        return;
    }
    int poct = c->own ? c->ooct : 4;
    for (int i = 0; i < n; ++i) {
        int tick = (int)(e[i].t - b0), oct = poct + e[i].oct;
        int own_note = e[i].tone == SA_NOTE ? g->s.harm.key + e[i].n + 12 * e[i].oct : -1;
        if (own_note >= 0) oct = own_note / 12 - 1;
        if (c->amode == SA_AR_OFF || c->amode >= SA_AR_MODES) {
            if (own_note >= 0) {
                bn_add(g, tick, e[i].d, own_note, e[i].v, l);
            } else if (e[i].tone == SA_CH) {
                bool pad = c->part < SA_PARTS && sa_role(&g->s, c->part) == SA_RO_PAD;   /* (Overfall FM) a PAD: its
                                                    * chord three voices (the FM-1's time: DIAG's BENCH), 7THS 9THS not */
                int nt = g->chord_nt ? g->chord_nt : g->s.chx >= SA_CX_7THS && !pad ? 4 : 3;   /* (Overfall FM) 7THS: the
                                                    * seventh too; 9THS: and the ninth; MY CHORDS: its own */
                int inv = e[i].n == 1 || e[i].n == 2 ? e[i].n : 0;   /* (Overfall FM) its lowest: the root, third or fifth */
                for (int t = 0; t < nt; ++t)
                    bn_add(g, tick, e[i].d, tone_note(g, t, oct) + (t < inv ? 12 : 0), e[i].v - t * 4, l);
                if (g->s.chx >= SA_CX_9THS && !pad && !g->chord_nt) {
                    const uint8_t *sc = SCALE[clampi(g->s.harm.scale, 0, SA_SCALES - 1)];
                    int nine = (sc[(g->chord_deg + 1) % 7] - sc[g->chord_deg % 7] + 12) % 12;
                    if (nine == 2)                 /* (a flat ninth, phrygian's: left out, it clashes) */
                        bn_add(g, tick, e[i].d, tone_note(g, 0, oct) + 14, e[i].v - 16, l);
                }
            } else {
                bn_add(g, tick, e[i].d, tone_note(g, e[i].tone, oct), e[i].v, l);
            }
            continue;
        }
        /* the arpeggiator: the chord's tones over RANGE octaves, from the note's octave up */
        int set[12], ns = 0, range = clampi(c->arange, 1, 4);
        for (int o = 0; o < range; ++o)
            for (int t = 0; t < 3; ++t)
                set[ns++] = tone_note(g, t, oct + o);
        int rate = RATE_TICKS[clampi(c->arate, 0, SA_RATES - 1)];
        int gate = rate * clampi(c->agate, 10, 100) / 100;
        int end = tick + e[i].d;
        if (end > bar_ticks(g)) end = bar_ticks(g);
        for (int t = tick; t < end; t += rate) {
            if (c->amode == SA_AR_STRUM) {
                for (int s = 0; s < ns; ++s)
                    bn_add(g, t + s, gate > 1 ? gate : 1, set[s], e[i].v - s * 3, l);
            } else if (c->amode == SA_AR_P21 || c->amode == SA_AR_P31) {
                /* (Overfall FM) 2+1: two of the chord's tones together, then the next one (up an octave a turn over
                 * RANGE); 3+1: the triad together, then one tone, walking up the chord's tones. The bar's chord: the
                 * progression's */
                uint32_t k = g->arp_i[l]++, j = k / 2u;
                int a = c->amode == SA_AR_P21 ? (int)(3u * j % (uint32_t)ns) : (int)(3u * (j / 3u) % (uint32_t)ns);
                int gl = gate > 1 ? gate : 1;
                if (!(k & 1u)) {
                    int nn = c->amode == SA_AR_P21 ? 2 : 3;
                    for (int s = 0; s < nn; ++s)
                        bn_add(g, t, gl, set[(a + s) % ns], e[i].v - s * 3, l);
                } else {
                    int s1 = c->amode == SA_AR_P21 ? (a + 2) % ns : (a + (int)(j % 3u)) % ns;
                    bn_add(g, t, gl, set[s1], e[i].v, l);
                }
            } else {
                int k = arp_pick(c->amode, g->arp_i[l]++, ns, l);
                bn_add(g, t, gate > 1 ? gate : 1, set[k], e[i].v, l);
            }
        }
    }
}

/* (Overfall FM) the bar's notes worked out a slice at a time as it plays, not all of it on the 1: an eighth's ticks of
 * every layer, half an eighth before they play (a NUDGE early still in time); the 1 only works out its first eighth.
 * (All of it at once on the 1: the work of a whole bar in one audio half, its code cold from the flash, the crack there.)
 * An edit in the bar reaches its slices not yet worked out */
#define BN_SLICE (2 * SA_TPS)
static void bar_slice(sa_groove *g)
{
    int a = g->bn_next, b = a + BN_SLICE, end = bar_ticks(g);
    if (b > end) b = end;
    for (int l = 0; l < SA_LAYERS; ++l)
        layer_bar(g, l, g->bar, a, b);
    g->bn_next = b;
}

/* (Overfall FM, CPU) "smear it out": the 1's own work (its chord, its first slice of every layer) done ahead, in the
 * bar's last halves without a tick, one piece a half, not all on the 1 (DIAG: WORST at TICK 0, its SEQ 14-21 %: this
 * code cold in the flash). What it comes from: the codes, the harmony, CHORDS, INTRO, ARC, the time signature, the drums'
 * LEVEL ACCENT CHANCE, the arpeggiators; a change to any of them after it began (a new pattern on the 1, EVOLVE, an
 * edit): the 1 works it out again, as before. The same notes either way */
#define PRE_DONE (SA_LAYERS + 1)
#define PRE_OK (SA_LAYERS + 2)                 /* (looked over again on the bar's last tick: unchanged) */
#define PRE_OFF 255
static inline __attribute__((always_inline)) uint32_t pre_fnv(uint32_t h, const void *p, int n)
{
    const uint8_t *b = (const uint8_t *)p;
    for (int i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}
SA_RAM static uint32_t pre_sig_of(const sa_groove *g)
{
    uint32_t h = pre_fnv(2166136261u, g->s.code, (int)sizeof g->s.code);
    h = pre_fnv(h, &g->s.harm, (int)sizeof g->s.harm);
    h = pre_fnv(h, &g->s.chx, (int)sizeof g->s.chx);
    h = pre_fnv(h, &g->s.intro, (int)sizeof g->s.intro);
    h = pre_fnv(h, &g->s.arc, (int)sizeof g->s.arc);
    h = pre_fnv(h, &g->freeze, (int)sizeof g->freeze);
    h = pre_fnv(h, &g->s.meter, (int)sizeof g->s.meter);
    h = pre_fnv(h, &g->tpb, (int)sizeof g->tpb);
    for (int l = 0; l < SA_LAYERS; ++l) {
        h = pre_fnv(h, &g->s.live[l].level, 1);
        h = pre_fnv(h, &g->s.live[l].env, 1);
        h = pre_fnv(h, &g->s.live[l].cut, 1);
    }
    return h;
}
/* one piece (sa_process: a block of its own half, after the bar's last slice); done: on the bar's last tick, what it
 * comes from looked over once more (the 1 then takes it as it is: an edit in that last tick reaches the next slice, as
 * any edit) */
SA_RAM static void pre_step(sa_groove *g)
{
    if (g->pre_st == PRE_DONE) {
        if (g->pre_sig == pre_sig_of(g)) g->pre_st = PRE_OK;
        else g->pre_st = PRE_OFF, g->nbn = g->pre_n0;   /* (changed: the 1 works it out, the arpeggiators as before) */
        if (g->pre_st == PRE_OFF) for (int k = 0; k < SA_LAYERS; ++k) g->arp_i[k] = g->pre_arp[k];
        return;
    }
    int end = bar_ticks(g), b = BN_SLICE < end ? BN_SLICE : end;
    uint8_t pc[4], deg;
    char nm[8];
    for (int k = 0; k < 4; ++k) pc[k] = g->chord_pc[k];
    deg = g->chord_deg;
    for (int k = 0; k < 8; ++k) nm[k] = g->chord_name[k];
    if (g->pre_st == 0) {                          /* its chord (this bar's kept as it is) */
        if (end + BN_SLICE > 255) { g->pre_st = PRE_OFF; return; }   /* (the ticks: a byte) */
        g->pre_bar = g->bar + 1;
        g->pre_end = end;
        g->pre_n0 = g->nbn;
        g->pre_sig = pre_sig_of(g);
        for (int l = 0; l < SA_LAYERS; ++l) g->pre_arp[l] = g->arp_i[l];
        SA_FAR(chord_of_bar)(g, g->bar + 1);
        for (int k = 0; k < 4; ++k) g->pre_pc[k] = g->chord_pc[k];
        g->pre_deg = g->chord_deg;
        for (int k = 0; k < 8; ++k) g->pre_name[k] = g->chord_name[k];
    } else {                                       /* a layer's first slice, in that chord */
        int l = g->pre_st - 1;
        for (int k = 0; k < 4; ++k) g->chord_pc[k] = g->pre_pc[k];
        g->chord_deg = g->pre_deg;
        g->bn_off = end;
        SA_FAR(layer_bar)(g, l, g->bar + 1, 0, b);
        g->bn_off = 0;
        if (g->nbn >= SA_BAR_EVENTS) {             /* (full: maybe a note short; the 1 does it) */
            g->nbn = g->pre_n0;
            for (int k = 0; k < SA_LAYERS; ++k) g->arp_i[k] = g->pre_arp[k];
            g->pre_st = PRE_OFF;
        }
    }
    for (int k = 0; k < 4; ++k) g->chord_pc[k] = pc[k];
    g->chord_deg = deg;
    for (int k = 0; k < 8; ++k) g->chord_name[k] = nm[k];
    if (g->pre_st != PRE_OFF) g->pre_st++;
}
/* not taken: its notes and the arpeggiators as before it */
static void pre_drop(sa_groove *g)
{
    if (g->pre_st >= 1 && g->pre_st <= PRE_OK) {
        if (g->nbn > g->pre_n0) g->nbn = g->pre_n0;
        for (int l = 0; l < SA_LAYERS; ++l) g->arp_i[l] = g->pre_arp[l];
    }
    g->pre_st = 0;
    g->bn_off = 0;
}

static void bar_build(sa_groove *g)
{
    if ((g->pre_st == PRE_OK || (g->pre_st == PRE_DONE && g->pre_sig == SA_FAR(pre_sig_of)(g))) &&
        g->pre_bar == g->bar && g->pre_end == bar_ticks(g)) {
        int n0 = g->pre_n0, m = g->nbn - n0, end = g->pre_end;   /* taken: its notes to the front, its chord */
        for (int i = 0; i < m; ++i) {
            g->bn[i] = g->bn[n0 + i];
            g->bn[i].tick = (uint8_t)(g->bn[i].tick - end);
        }
        g->nbn = m;
        g->bn_at = 0;
        g->bn_next = BN_SLICE < end ? BN_SLICE : end;
        for (int k = 0; k < 4; ++k) g->chord_pc[k] = g->pre_pc[k];
        g->chord_deg = g->pre_deg;
        cpy(g->chord_name, g->pre_name, sizeof g->chord_name);
        g->pre_st = 0;
        return;
    }
    pre_drop(g);
    chord_of_bar(g, g->bar);
    g->nbn = 0;
    g->bn_at = 0;
    g->bn_next = 0;
    bar_slice(g);
}

/* ---- the own patterns ------------------------------------------------------------------------------------------ */
/* (Overfall FM) MODE: BASS and LEAD a note a step; the others NOTE or CHORD as set (0: CHORDS and PAD, and a track
 * whose steps are chords already, CHORD) */
bool sa_chord_can(const sa_settings *s, const sa_code *c)
{
    if (c->type != SA_T_SYNTH) return false;
    int ro = c->part < SA_PARTS ? sa_role(s, c->part) : SA_RO_AUTO;
    return ro != SA_RO_BASS && ro != SA_RO_LEAD;
}
bool sa_chordy(const sa_settings *s, const sa_code *c)
{
    if (!sa_chord_can(s, c)) return false;
    if (c->cmode == SA_CM_NOTE) return false;
    if (c->cmode == SA_CM_CHORD) return true;
    int ro = c->part < SA_PARTS ? sa_role(s, c->part) : SA_RO_AUTO;
    return ro == SA_RO_CHORDS || ro == SA_RO_PAD || c->chord != 0;
}
int sa_chord_inv(const sa_groove *g, int note)
{
    if (note < 0) return -1;
    for (int t = 0; t < 3; ++t)
        if (note % 12 == g->chord_pc[t]) return t;
    return -1;
}

void sa_own_make(sa_groove *g, sa_code *c)
{
    if (c->own && c->type == SA_T_SYNTH) {         /* (Overfall FM) a composed part: its steps as notes, as the chord now
                                                    * voices them (editing a step writes a note) */
        for (int i = 0; i < 16; ++i)
            if (SA_IS_REL(c->sn[i]))
                c->sn[i] = (int8_t)clampi(tone_note(g, SA_STEP(c->sn[i] - SA_REL0), c->ooct) - g->s.harm.key, -79, 127);
        return;
    }
    if (c->own || c->type == SA_T_NONE) return;
    c->hits = c->acc = c->chord = 0;
    for (int i = 0; i < 16; ++i) {
        c->sn[i] = SA_NO_NOTE;
        c->sl[i] = 1;
    }
    c->ooct = (uint8_t)(c->part == SA_L_BASS ? 2 : c->part == SA_L_LEAD ? 5 : 4);   /* (OFF: an empty one, in the layer's
                                                    * octave) */
    c->own = 1;
}

static void sa_step_drum_i(sa_groove *g, int l, int st)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return;
    sa_code *c = &g->ed[l];
    if (c->type != SA_T_DRUM) return;
    sa_own_make(g, c);
    c->hits ^= (uint16_t)(1u << st);
    if (!((c->hits >> st) & 1u)) c->acc &= (uint16_t)~(1u << st);
}

static void sa_step_note_i(sa_groove *g, int l, int st, int note)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return;
    sa_code *c = &g->ed[l];
    if (c->type != SA_T_SYNTH) return;
    bool chordy = sa_chordy(&g->s, c);
    sa_own_make(g, c);
    if (chordy) {
        c->chord ^= (uint16_t)(1u << st);
        c->sn[st] = SA_NO_NOTE;
    } else {
        int rel = clampi((g->snap ? sa_snap(&g->ed_harm, note) : note) - g->ed_harm.key, -127, 127);
        if (c->sn[st] == rel && !((c->chord >> st) & 1u)) {
            c->sn[st] = SA_NO_NOTE;
        } else {
            c->sn[st] = (int8_t)rel;
            c->chord &= (uint16_t)~(1u << st);
        }
    }
    if (c->sl[st] < 1) c->sl[st] = 1;
}

static void own_clear(sa_code *c, int oct);
/* (Overfall FM) EDIT's keys, as Overfall's: a press on a step, its shortest note (a drum's hit; a synth's the note, CHORDS
 * the chord); the same again, a sixteenth longer, up to the bar's end; off: the step's note gone (a key held) */
static void sa_step_press_i(sa_groove *g, int l, int st, int note, bool off)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return;
    sa_code *c = &g->ed[l];
    if (c->type == SA_T_NONE) return;
    uint16_t b = (uint16_t)(1u << st);
    int max = 16 - st;
    if (c->type == SA_T_DRUM) {
        if (!c->own) own_clear(c, 0);
        if (off) { c->hits &= (uint16_t)~b; c->acc &= (uint16_t)~b; c->sl[st] = 1; c->sn[st] = 0; }   /* (its ROLL too) */
        else if (c->hits & b) c->sl[st] = (uint8_t)clampi(c->sl[st] + 1, 1, max);
        else { c->hits |= b; c->sl[st] = 1; }
        c->pat = 0;
        return;
    }
    bool chordy = sa_chordy(&g->s, c);
    if (chordy && !off && sa_chord_inv(g, note) < 0) return;   /* (MODE CHORD: a key not in the chord, nothing) */
    sa_own_make(g, c);
    c->pat = 0;
    if (off) {
        c->sn[st] = SA_NO_NOTE;
        c->chord &= (uint16_t)~b;
        c->sl[st] = 1;
        return;
    }
    if (chordy) {                                  /* (Overfall FM) the chord, the key its lowest note (the inversion);
                                                    * the same again: a sixteenth longer */
        int inv = sa_chord_inv(g, note);
        int8_t code = inv ? (int8_t)inv : SA_NO_NOTE;
        if ((c->chord & b) && c->sn[st] == code) c->sl[st] = (uint8_t)clampi(c->sl[st] + 1, 1, max);
        else { c->chord |= b; c->sn[st] = code; c->sl[st] = 1; }
        return;
    }
    int rel = clampi((g->snap ? sa_snap(&g->ed_harm, note) : note) - g->ed_harm.key, -127, 127);
    if (c->sn[st] == rel && !(c->chord & b)) c->sl[st] = (uint8_t)clampi(c->sl[st] + 1, 1, max);
    else { c->sn[st] = (int8_t)rel; c->chord &= (uint16_t)~b; c->sl[st] = 1; }
}

static bool sa_step_roll_i(sa_groove *g, int l, int st, int d)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return false;
    sa_code *c = &g->ed[l];
    if (c->type != SA_T_DRUM || !c->own || !((c->hits >> st) & 1u)) return false;
    c->sn[st] = (int8_t)(((uint8_t)c->sn[st] & ~7u) | (uint8_t)clampi(sa_roll(c, st) + d, 0, SA_ROLLS - 1));
    return true;
}
/* (Overfall FM) DRUM EDIT: a hit's ACCENT (d > 0 on), CHANCE and NUDGE (sa_layer.h), as fm1-loom's step tricks */
static sa_code *drum_hit(sa_groove *g, int l, int st)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return 0;
    sa_code *c = &g->ed[l];
    return c->type == SA_T_DRUM && c->own && ((c->hits >> st) & 1u) ? c : 0;
}
static bool sa_step_acc_i(sa_groove *g, int l, int st, int d)
{
    sa_code *c = drum_hit(g, l, st);
    if (!c) return false;
    if (d > 0) c->acc |= (uint16_t)(1u << st); else c->acc &= (uint16_t)~(1u << st);
    return true;
}
static bool sa_step_bits_i(sa_groove *g, int l, int st, int d, int sh, int n)
{
    sa_code *c = drum_hit(g, l, st);
    if (!c) return false;
    int v = clampi((((uint8_t)c->sn[st] >> sh) & 3) + d, 0, n - 1);
    c->sn[st] = (int8_t)(((uint8_t)c->sn[st] & ~(3u << sh)) | (uint8_t)(v << sh));
    return true;
}

static void sa_step_len_i(sa_groove *g, int l, int st, int d)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return;
    sa_code *c = &g->ed[l];
    if (c->type == SA_T_DRUM) {                    /* (Overfall FM) a drum: a rest turned up, a hit; below 1, gone */
        uint16_t b = (uint16_t)(1u << st);
        if (!(c->hits & b)) { if (d > 0) sa_step_press(g, l, st, 0, false); return; }
        if (c->sl[st] + d < 1) { sa_step_press(g, l, st, 0, true); return; }
        c->sl[st] = (uint8_t)clampi(c->sl[st] + d, 1, 16 - st);
        return;
    }
    if (c->type != SA_T_SYNTH) return;
    if (d > 0 && !(sa_own_make(g, c), c->sn[st] != SA_NO_NOTE || ((c->chord >> st) & 1u))) {
        sa_step_turn(g, l, st, 1);                 /* (0.8.48) a rest: a note there first (the one before it; CHORD: the
                                                    * chord), a sixteenth long */
        c->sl[st] = 1;
        return;
    }
    sa_own_make(g, c);
    if (c->sl[st] + d < 1 && (c->sn[st] != SA_NO_NOTE || ((c->chord >> st) & 1u))) {   /* below 1: the note goes */
        c->sn[st] = SA_NO_NOTE;
        c->chord &= (uint16_t)~(1u << st);
        c->sl[st] = 1;
        return;
    }
    c->sl[st] = (uint8_t)clampi(c->sl[st] + d, 1, 16 - st);   /* (Overfall FM: to the bar's end, as the keys) */
}

static void sa_step_turn_i(sa_groove *g, int l, int st, int d)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15 || !d) return;
    sa_code *c = &g->ed[l];
    if (c->type != SA_T_SYNTH) return;
    bool chordy = sa_chordy(&g->s, c);
    sa_own_make(g, c);
    if (c->sl[st] < 1) c->sl[st] = 1;
    if (chordy) {                                  /* CHORD: right on, left off */
        if (d > 0) c->chord |= (uint16_t)(1u << st);
        else c->chord &= (uint16_t)~(1u << st);
        c->sn[st] = SA_NO_NOTE;
        return;
    }
    const sa_harm *h = &g->ed_harm;
    if (c->sn[st] == SA_NO_NOTE) {                 /* a rest: the note before it, else the root (an octave over C3) */
        int rel = SA_NO_NOTE;
        for (int k = 1; k < 16 && rel == SA_NO_NOTE; ++k) rel = c->sn[(st + 16 - k) % 16];
        if (rel == SA_NO_NOTE) rel = 60;
        c->sn[st] = (int8_t)clampi(sa_snap(h, h->key + rel) - h->key, -127, 127);
        c->chord &= (uint16_t)~(1u << st);
        return;
    }
    int n = h->key + c->sn[st], dir = d > 0 ? 1 : -1;
    for (int k = 0; k < (d > 0 ? d : -d); ++k) {   /* d steps of the scale */
        int m = n + dir;
        while (m > 0 && m < 127 && sa_snap(h, m) != m) m += dir;
        if (m <= 12 || m >= 120) break;
        n = m;
    }
    c->sn[st] = (int8_t)clampi(n - h->key, -127, 127);
}

void sa_pat_label(const sa_code *c, char *out, int max)
{
    if (c->own) { cpy(out, "MY STEPS", max); return; }
    cpy(out, "OFF", max);                          /* (Overfall FM: no pattern library) */
}

/* ---- the gates ---------------------------------------------------------------------------------------------------- */
static const struct { const char *name; uint16_t mask; } GATE[SA_GATES] = {
    {"OFF", 0},
    {"16THS", 0xFFFF},
    {"8THS", 0x5555},
    {"OFFBEATS", 0x4444},
    {"PULSE 4", 0x1111},
    {"TRANCE A", 0x6D6D},                          /* (bit i: the sixteenth i) 0 2 3 5 6 8 10 11 13 14 */
    {"TRANCE B", 0x5B5B},                          /* 0 1 3 4 6 8 9 11 12 14 */
    {"DOTTED", 0x9249},                            /* 0 3 6 9 12 15 */
    {"SYNCO", 0x9999},                             /* 0 3 4 7 8 11 12 15 */
    {"BREATH", 0x7777},                            /* three on, one off */
    {"STUTTER", 0x0F0F},
    {"HALVES", 0x00FF},
    {"SPARSE", 0x0441},                            /* 0 6 10 */
};
const char *sa_gate_name(int p) { return GATE[clampi(p, 0, SA_GATES - 1)].name; }
uint16_t sa_gate_mask(const sa_gate *gt) { return gt->own ? gt->mask : GATE[gt->pat % SA_GATES].mask; }
static inline __attribute__((always_inline)) uint16_t gate_mask_r(const sa_gate *gt) { return gt->own ? gt->mask : GATE[gt->pat % SA_GATES].mask; }   /* (RAM's) */
bool sa_gate_on(const sa_gate *gt) { return gt->own || (gt->pat > 0 && gt->pat < SA_GATES); }
static inline __attribute__((always_inline)) bool gate_on_r(const sa_gate *gt) { return gt->own || (gt->pat > 0 && gt->pat < SA_GATES); }
void sa_gate_label(const sa_gate *gt, char *out, int max)
{
    if (gt->own && gt->pat == 0) { cpy(out, "MY GATE", max); return; }
    cpy(out, sa_gate_name(gt->pat), max);
    if (gt->own) cat(out, " EDIT", max);
}
void sa_gate_step(sa_groove *g, int l, int st)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return;
    sa_gate *gt = &g->ed_gate[l];
    if (!gt->own) {
        gt->mask = GATE[gt->pat % SA_GATES].mask;
        gt->own = 1;
    }
    gt->mask ^= (uint16_t)(1u << st);
}
void sa_gate_pick(sa_groove *g, int l, int d)
{
    if (l < 0 || l >= SA_LAYERS) return;
    sa_gate *gt = &g->ed_gate[l];
    gt->pat = (uint8_t)(((gt->pat + d) % SA_GATES + SA_GATES) % SA_GATES);
    gt->own = 0;
}
static void gate_default(sa_gate *gt)
{
    memset(gt, 0, sizeof *gt);
    gt->depth = 100;
    gt->width = 50;
    gt->smooth = 25;
}

/* each synth part's gate, a block at a time: open on the steps of its layer's gate for WIDTH of the step (an off
 * sixteenth late by FEEL, as the notes), down by DEPTH between them, the edges faded by SMOOTH */
SA_RAM static void gate_block(sa_groove *g, int frames)
{
    float target[SA_SYNTHS], fade[SA_SYNTHS];
    for (int p = 0; p < SA_SYNTHS; ++p) target[p] = fade[p] = 1.0f;
    float tf = g->sr * 60.0f / (float)clampi(g->s.bpm, 60, 200) / 24.0f;
    float pos = (float)(g->tick < 0 ? 0 : g->tick) + 1.0f - (tf > 0.0f ? g->wait / tf : 0.0f);   /* ticks into the bar */
    if (pos < 0.0f) pos = 0.0f;
    int st = (int)(pos / (float)SA_TPS) % 16;
    float f = (pos - (float)(st * SA_TPS)) / (float)SA_TPS;   /* 0..1 through the sixteenth */
    if (st % 2 && g->s.feel) {                     /* (an off sixteenth: late, as the swung notes) */
        float sw = (float)g->s.feel / 100.0f * 0.66f;
        f = f < sw ? -1.0f : (f - sw) / (1.0f - sw);
    }
    for (int l = 0; l < SA_LAYERS; ++l) {
        const sa_code *c = &g->s.code[l];
        const sa_gate *gt = &g->s.gate[l];
        if (c->type != SA_T_SYNTH || c->part >= SA_SYNTHS || !g->playing || !gate_on_r(gt)) continue;
        bool open = ((gate_mask_r(gt) >> st) & 1u) && f >= 0.0f && f < (float)clampi(gt->width, 10, 100) / 100.0f;
        target[c->part] = open ? 1.0f : 1.0f - (float)gt->depth / 100.0f;
        float ms = 1.0f + (float)gt->smooth * 0.2f;          /* 1 .. 21 ms */
        fade[c->part] = (float)frames / (g->sr * ms * 0.001f);
    }
    for (int p = 0; p < SA_SYNTHS; ++p) {
        float d = target[p] - g->gate_gain[p], k = fade[p] > 1.0f ? 1.0f : fade[p];
        g->gate_gain[p] += d * k;
        if (g->gate_gain[p] < 0.0f) g->gate_gain[p] = 0.0f;
        if (g->gate_gain[p] > 1.0f) g->gate_gain[p] = 1.0f;
        g->gate_off[p] = (uint8_t)((1.0f - g->gate_gain[p]) * 127.0f + 0.5f);
    }
}
static inline __attribute__((always_inline)) int pan_val(int pos, int off) { return clampi((pos + off) * 64 / 50, -64, 63); }   /* -50..50 -> -64..63 */
/* a note of a layer: PING-PONG and RANDOM move its part */
SA_RAM static void pan_note(sa_groove *g, int l)
{
    const sa_code *c = &g->s.code[l];
    const sa_pan *p = &g->s.pan[l];
    if (c->type != SA_T_SYNTH || c->part >= SA_SYNTHS) return;
    if (g->s.d3[c->part].on == SA_3D_RANDOM) {     /* 3D RANDOM: each note somewhere round you */
        g->pan_rnd = g->pan_rnd * 1664525u + 1013904223u;
        g->az_now[c->part] = (uint8_t)((g->pan_rnd >> 16) % SA_AZ_STEPS);
        return;
    }
    int w = p->width / 2;                          /* (WIDTH 100: 50 each way) */
    if (p->mode == SA_PAN_PINGPONG) {
        g->pan_side[l] ^= 1u;
        g->pan_now[c->part] = (int8_t)pan_val(p->pos, g->pan_side[l] ? w : -w);
    } else if (p->mode == SA_PAN_RANDOM) {
        g->pan_rnd = g->pan_rnd * 1664525u + 1013904223u;
        int r = w ? (int)((g->pan_rnd >> 16) % (uint32_t)(2 * w + 1)) - w : 0;
        g->pan_now[c->part] = (int8_t)pan_val(p->pos, r);
    }
}
/* every block: FIXED and SWEEP (a triangle from one side to the other and back over RATE) */
SA_RAM static inline __attribute__((always_inline)) int sa_sin5_r(int k)   /* (Overfall FM) sa_sin5, RAM's copy */
{
    static const uint8_t Q[19] = {0, 11, 22, 33, 43, 54, 64, 73, 82, 90, 97, 104, 110, 115, 119, 123, 125, 127, 127};
    k %= SA_AZ_STEPS;
    if (k < 0) k += SA_AZ_STEPS;
    return k <= 18 ? Q[k] : k <= 36 ? Q[36 - k] : k <= 54 ? -Q[k - 36] : -Q[SA_AZ_STEPS - k];
}
int sa_sin5(int k)
{
    static const uint8_t Q[19] = {0, 11, 22, 33, 43, 54, 64, 73, 82, 90, 97, 104, 110, 115, 119, 123, 125, 127, 127};
    k %= SA_AZ_STEPS;
    if (k < 0) k += SA_AZ_STEPS;
    return k <= 18 ? Q[k] : k <= 36 ? Q[36 - k] : k <= 54 ? -Q[k - 36] : -Q[SA_AZ_STEPS - k];
}

SA_RAM static void pan_block(sa_groove *g)
{
    static const uint8_t RATE_Q[SA_PRATES] = {1, 2, 4, 8, 16};     /* in quarter bars */
    for (int l = 0; l < SA_LAYERS; ++l) {
        const sa_code *c = &g->s.code[l];
        const sa_pan *p = &g->s.pan[l];
        if (c->type != SA_T_SYNTH || c->part >= SA_SYNTHS) continue;
        const sa_3d *d = &g->s.d3[c->part];
        if (d->on) {                               /* 3D: where it is now; the angle pans it */
            float len = (float)(SA_TPB / 4 * RATE_Q[g->s.d3rate[c->part] % SA_PRATES]);
            float at = (float)((g->bar < 0 ? 0 : g->bar) * SA_TPB + (g->tick < 0 ? 0 : g->tick));
            float ph = at / len;
            ph -= (float)(int)ph;
            int k = (int)(ph * (float)SA_AZ_STEPS);
            g->el_now[c->part] = 0;                     /* (Overfall FM: no HEIGHT) */
            if (d->on == SA_3D_FIXED) g->az_now[c->part] = d->az;
            else if (d->on == SA_3D_ORBIT || d->on == SA_3D_FLY) g->az_now[c->part] = (uint8_t)((d->az + k) % SA_AZ_STEPS);
            g->pan_now[c->part] = (int8_t)(sa_sin5_r(g->az_now[c->part]) * 63 / 127);
        } else if (p->mode == SA_PAN_FIXED) {
            g->pan_now[c->part] = (int8_t)pan_val(p->pos, 0);
        } else if (p->mode == SA_PAN_SWEEP) {
            float len = (float)(SA_TPB / 4 * RATE_Q[p->rate % SA_PRATES]);
            float at = (float)((g->bar < 0 ? 0 : g->bar) * SA_TPB + (g->tick < 0 ? 0 : g->tick));
            float ph = at / len;
            ph -= (float)(int)ph;
            float tri = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f;   /* -1 .. 1 .. -1 */
            g->pan_now[c->part] = (int8_t)pan_val(p->pos, (int)(tri * (float)(p->width / 2)));
        }
    }
}

/* ---- defaults and checks --------------------------------------------------------------------------------------- */
static void code_drum(sa_code *c, int dv, int pat)
{
    memset(c, 0, sizeof *c);
    c->type = SA_T_DRUM;
    c->sound = (uint8_t)dv;
    c->pat = (uint8_t)pat;
    c->part = SA_PART_DRUMS;
    c->arate = SA_RATE_16;
    c->arange = 1;
    c->agate = 60;
}
static void code_synth(sa_code *c, int sound, int pat, int part)
{
    memset(c, 0, sizeof *c);
    c->type = SA_T_SYNTH;
    c->sound = (uint16_t)sound;
    c->pat = (uint8_t)pat;
    c->part = (uint8_t)part;
    c->arate = SA_RATE_16;
    c->arange = 2;
    c->agate = 60;
}
static void live_default(sa_live *v)
{
    memset(v, 0, sizeof *v);
    v->cut = 100;
    v->reso = 30;
    v->env = 50;
    v->level = 70;                                 /* (0.8.12: 70, headroom; 80 is the sound as it is) */
}

/* the synth sounds the first groove uses (sa_sounds.h indices: kept in step with it) */
#define SA_DEF_BASS 0
#define SA_DEF_STAB 1
void sa_defaults(sa_settings *s)
{
    memset(s, 0, sizeof *s);
    s->bpm = 126;
    s->filter = 100;
    s->feel = 18;
    s->kit = SA_KIT_TECH;
    {   /* (Overfall FM) Siren Space's starting places, as a band on a stage: the drums and the bass in the middle, the
         * chords to the left, the lead to the right, a little apart */
        static const int8_t AZ[SA_PARTS] = {6, -8, 0, 0, -14, 18};  /* (LEAD CHORD BASS DRUMS ARP SFX: 30, -40, 0, 0, -70,
                                                                    * 90 degrees) */
        static const uint8_t DI[SA_PARTS] = {20, 30, 10, 15, 35, 50};
        for (int p = 0; p < SA_PARTS; ++p) { s->sp[p].az = AZ[p]; s->sp[p].dist = DI[p]; s->sp[p].speed = 2; }   /* (SPEED:
                                                                    * 4 BARS) */
    }
    s->ktune = 50;
    s->ktone = 55;
    s->kdecay = 50;
    s->kdrive = 15;
    s->pump = 35;
    s->reverb = 70;
    s->delay = 70;
    s->width = 70;
    s->harm.key = 9;                               /* A minor */
    s->harm.scale = SA_SC_MINOR;
    s->harm.prog = 1;
    s->harm.bars = 2;
    for (int l = 0; l < SA_LAYERS; ++l) {
        live_default(&s->live[l]);
        gate_default(&s->gate[l]);
        s->pan[l].width = 60;
        s->pan[l].rate = SA_PRATE_BAR;
    }
    for (int p = 0; p < SA_SYNTHS; ++p) s->d3rate[p] = SA_PRATE_2BARS;
    s->dvol = 70;
    for (int p = 0; p < SA_SYNTHS; ++p) {          /* LEAD 10 %, CHORD 80 %, BASS 50 % until the glue sets it by type */
        static const uint8_t DEP[SA_SYNTHS] = {10, 80, 50, 0, 60, 0};   /* (ARP 60 %, SFX 0 %) */
        s->pl[p].depth = DEP[p];
        s->pl[p].rel = 50;
        s->pl[p].src = SA_PS_KICK;
        s->pl[p].on = 2;
    }
    code_synth(&s->code[SA_L_LEAD], SA_DEF_BASS, SA_PAT_OFF, SA_L_LEAD);   /* (Overfall FM) no track yet: added, the
                                                    * composer writes it */
    code_synth(&s->code[SA_L_CHORD], SA_DEF_STAB, SA_PAT_OFF, SA_L_CHORD);
    code_synth(&s->code[SA_L_BASS], SA_DEF_BASS, SA_PAT_OFF, SA_L_BASS);
    code_synth(&s->code[SA_L_ARP], 0, SA_PAT_OFF, SA_PART_ARP);      /* (Overfall FM) ARP and SFX: out, till added */
    code_synth(&s->code[SA_L_SFX], 0, SA_PAT_OFF, SA_PART_SFX);
    for (int r = 0; r < SA_DROWS; ++r)
        code_drum(&s->code[SA_L_DRUM0 + r], ROW_DEF[r], SA_PAT_OFF);
}

/* the fixed layers: LEAD CHORD BASS in slots 0..2 on parts 0..2, ARP and SFX in slots 10 and 11 on parts 4 and 5 (Overfall
 * FM; a synth layer elsewhere, or a drum there, moves:
 * its code, sound, gate and pan with it); a slot of them empty: that synth, OFF */
static void canon(sa_settings *s)
{
    sa_code c[SA_LAYERS];
    sa_live v[SA_LAYERS];
    sa_gate gt[SA_LAYERS];
    sa_pan pn[SA_LAYERS];
    bool have[SA_SYNTHS] = {false}, row[SA_DROWS] = {false};
    memset(c, 0, sizeof c);
    for (int l = 0; l < SA_LAYERS; ++l) {
        live_default(&v[l]);
        gate_default(&gt[l]);
        memset(&pn[l], 0, sizeof pn[l]);
        pn[l].width = 60;
        pn[l].rate = SA_PRATE_BAR;
    }
    for (int l = 0; l < SA_LAYERS; ++l) {           /* the synths to their parts' slots (the first of a part wins) */
        const sa_code *o = &s->code[l];
        int to = -1;
        if (o->type == SA_T_SYNTH && SA_IS_SYN(o->part) && !have[o->part]) to = sa_part_layer(o->part);
        else if (o->type == SA_T_DRUM && !row[DV_ROW[o->sound % SA_DVS]]) to = SA_L_DRUM0 + DV_ROW[o->sound % SA_DVS];
        if (to < 0) continue;                      /* (a second drum on a row's channel: it goes) */
        if (o->type == SA_T_SYNTH) have[o->part] = true;
        else row[to - SA_L_DRUM0] = true;
        c[to] = *o;
        v[to] = s->live[l];
        gt[to] = s->gate[l];
        pn[to] = s->pan[l];
    }
    for (int p = 0; p < SA_SYNTHS; ++p)
        if (SA_IS_SYN(p) && !have[p]) code_synth(&c[sa_part_layer(p)], 0, SA_PAT_OFF, p);
    for (int r = 0; r < SA_DROWS; ++r)              /* every row there: OFF if the groove has none */
        if (!row[r]) code_drum(&c[SA_L_DRUM0 + r], ROW_DEF[r], SA_PAT_OFF);
    memcpy(s->code, c, sizeof c);
    memcpy(s->live, v, sizeof v);
    memcpy(s->gate, gt, sizeof gt);
    memcpy(s->pan, pn, sizeof pn);
}

static uint8_t pattern_tracks(const sa_settings *s);
static void compose_tracks(sa_settings *s, uint8_t m, uint32_t seed);
void sa_settings_fix(sa_settings *s)
{

    for (int p = 0; p < SA_PARTS; ++p) if (s->sp[p].pad[0] >= SA_ROS) s->sp[p].pad[0] = 0;   /* (a ROLE past the list) */
    for (int l = 0; l < SA_LAYERS; ++l)            /* no ride, no crash: a set that had one plays the tambourine
                                                    * (before canon: the tambourine's row is another, a second fix
                                                    * would move it) */
        if (s->code[l].type == SA_T_DRUM && (s->code[l].sound == SA_DV_RIDE || s->code[l].sound == SA_DV_CRASH))
            s->code[l].sound = SA_DV_TAMB;
    canon(s);                                      /* (first: the clamps below then hold for every slot) */
    uint8_t old = pattern_tracks(s);               /* (Overfall FM) an old save's tracks on a library pattern: written
                                                    * anew by the composer, at the end */
    s->phrase = 1;                                 /* (Overfall FM: PHRASE gone; 1 its OFF) */
    s->evolve = (uint8_t)(s->evolve % SA_EVOLVES);
    for (int i = 0; i < SA_SYNTHS; ++i) s->trans[i] = (int8_t)clampi(s->trans[i], -24, 24);
    for (int i = 0; i < SA_PARTS; ++i)
        for (int f = 0; f < 8; ++f) s->fl[i][f] = (int8_t)(SA_FL_FROM0(f) ? clampi(s->fl[i][f], 0, 100) : clampi(s->fl[i][f], -50, 50));
    for (int i = 0; i < SA_PARTS; ++i) {
        s->sp[i].az = (int8_t)clampi(s->sp[i].az, -36, 36);
        s->sp[i].dist = (uint8_t)clampi(s->sp[i].dist, 0, 100);
        s->sp[i].h = (int8_t)clampi(s->sp[i].h, -50, 50);
        s->sp[i].move = (uint8_t)(s->sp[i].move % 4u);
        s->sp[i].speed = (uint8_t)(s->sp[i].speed % 8u);
        s->sp[i].depth = (uint8_t)clampi(s->sp[i].depth, 0, 100);
    }
    s->sp_amt = (int8_t)clampi(s->sp_amt, -80, 20);
    s->abauto = 0;                                 /* (Overfall FM: PART A/B gone; abauto reserved, 0; chx: KEY 2's CHORD) */
    s->chx = (uint8_t)clampi(s->chx, 0, SA_CXS - 1);
    for (int p = 0; p < SA_PARTS; ++p) s->sp[p].pad[1] = (uint8_t)sa_ef(s, p);   /* (an EFFECT past the list, or on ARP, SFX: OFF) */
    for (int p = 0; p < SA_SYNTHS; ++p) s->glide[p] = (uint8_t)clampi(s->glide[p], 0, 200);
    for (int k = 0; k < 5; ++k) {
        if (s->lfo[k].to >= SA_LFS) s->lfo[k].to = SA_LF_OFF;
        if (s->lfo[k].rate >= SA_LFRS) s->lfo[k].rate = 4;
        if (s->lfo[k].depth > 100) s->lfo[k].depth = 100;
        if (s->lfo[k].shape >= SA_LFSS) s->lfo[k].shape = SA_LFS_SINE;
    }
    for (int p = 0; p < SA_EFP; ++p) for (int i = 0; i < 3; ++i) s->efv[p][i] = (uint8_t)clampi(s->efv[p][i], 0, 100);
    s->meter = (uint8_t)(s->meter % SA_METERS);
    s->room_size = (int8_t)clampi(s->room_size, -50, 50);
    s->room_tone = (int8_t)clampi(s->room_tone, -50, 50);
    s->bpm = (uint8_t)clampi(s->bpm, 60, 200);
    s->filter = (uint8_t)clampi(s->filter, 0, 100);
    s->feel = (uint8_t)clampi(s->feel, 0, 60);
    s->kit = (uint8_t)clampi(s->kit, 0, SA_KITS - 1);
    s->ktune = (uint8_t)clampi(s->ktune, 0, 100);
    s->ktone = (uint8_t)clampi(s->ktone, 0, 100);
    s->kdecay = (uint8_t)clampi(s->kdecay, 0, 100);
    s->kdrive = (uint8_t)clampi(s->kdrive, 0, 100);
    s->look = (uint8_t)(s->look ? 1 : 0);
    s->pump = (uint8_t)clampi(s->pump, 0, 100);
    s->reverb = (uint8_t)clampi(s->reverb, 0, 100);
    s->delay = (uint8_t)clampi(s->delay, 0, 100);
    s->width = (uint8_t)clampi(s->width, 0, 100);
    s->harm.key %= 12;
    s->harm.scale = (uint8_t)clampi(s->harm.scale, 0, SA_SCALES - 1);
    s->harm.prog = (uint8_t)clampi(s->harm.prog, 0, SA_PROG_MY);
    s->harm.myn = (uint8_t)clampi(s->harm.myn, 0, 8);
    s->ch_grow = (uint8_t)(s->ch_grow ? 1 : 0);
    s->harm.bars = (uint8_t)(s->harm.bars >= 4 ? 4 : s->harm.bars >= 2 ? 2 : 1);
    for (int l = 0; l < SA_LAYERS; ++l) {
        sa_code *c = &s->code[l];
        sa_live *v = &s->live[l];
        if (c->type > SA_T_SYNTH) c->type = SA_T_NONE;
        if (c->type == SA_T_SYNTH) {             /* (canon put each on its part's slot) */
            if (!sa_syn_layer(l)) c->type = SA_T_NONE;
            else {
                c->part = (uint8_t)(l < 3 ? l : l == SA_L_ARP ? SA_PART_ARP : SA_PART_SFX);
                if (!c->own) c->pat = SA_PAT_OFF;   /* (Overfall FM: no pattern library; an old save's: sa_unpattern) */
            }
        }
        if (c->type == SA_T_DRUM) {
            c->part = SA_PART_DRUMS;
            c->sound %= SA_DVS;
            if (!c->own) c->pat = SA_PAT_OFF;
        }
        for (int i = 0; i < SA_MODS; ++i) {        /* (Overfall FM: the modifiers gone; the composer's SLOW on SFX, how
                                                    * often it sounds, its one left) */
            sa_mod *m = &c->mod[i];
            if (m->type >= SA_M_TYPES || !(l == SA_L_SFX && i == 0 && m->type == SA_M_SLOW)) m->type = SA_M_OFF;
            for (int r = 0; r < NMODR; ++r)
                if (MODS[r].type == m->type) m->val = (uint8_t)clampi(m->val, MODS[r].lo, MODS[r].hi);
            if (mod_skip(c->type, m->type, m->val)) m->type = SA_M_OFF;
        }
        c->own = (uint8_t)(c->own ? 1 : 0);
        if (c->type == SA_T_SYNTH) c->ooct = (uint8_t)clampi(c->ooct, 1, 6);   /* (a drum's: unused, left as made) */
        for (int i = 0; i < 16; ++i)               /* (a note sn: any int8 is one, relative (SA_REL0) or not) */
            c->sl[i] = (uint8_t)clampi(c->sl[i], 1, 16);
        c->amode = (uint8_t)(c->amode < (c->type == SA_T_DRUM ? SA_DVARS : SA_AR_MODES) ? c->amode : 0);   /* (a drum: its
                                                                                                   * variation) */
        c->arate = (uint8_t)clampi(c->arate, 0, SA_RATES - 1);
        c->arange = (uint8_t)clampi(c->arange, 1, 4);
        c->agate = (uint8_t)clampi(c->agate, 10, 100);
        v->mute = (uint8_t)(v->mute ? 1 : 0);
        v->cut = (uint8_t)clampi(v->cut, 0, 100);
        v->reso = (uint8_t)clampi(v->reso, 0, 100);
        v->drive = (uint8_t)clampi(v->drive, 0, 100);
        v->env = (uint8_t)clampi(v->env, 0, 100);
        v->level = (uint8_t)clampi(v->level, 0, 100);
        v->nopump = (uint8_t)(v->nopump ? 1 : 0);
        v->hand = (uint8_t)(v->hand ? 1 : 0);
        sa_gate *gt = &s->gate[l];
        gt->pat %= SA_GATES;
        gt->own = (uint8_t)(gt->own ? 1 : 0);
        gt->depth = (uint8_t)clampi(gt->depth, 0, 100);
        gt->width = (uint8_t)clampi(gt->width, 10, 100);
        gt->smooth = (uint8_t)clampi(gt->smooth, 0, 100);
        sa_pan *pn = &s->pan[l];
        pn->mode = (uint8_t)(pn->mode % SA_PAN_MODES);
        pn->pos = (int8_t)clampi(pn->pos, -50, 50);
        pn->width = (uint8_t)clampi(pn->width, 0, 100);
        pn->rate = (uint8_t)(pn->rate % SA_PRATES);
    }
    for (int p = 0; p < SA_SYNTHS; ++p) {
        sa_pumpl *q = &s->pl[p];
        q->depth = (uint8_t)clampi(q->depth, 0, 100);
        q->rel = (uint8_t)clampi(q->rel, 0, 100);
        q->src = (uint8_t)(q->src % SA_PSRCS);
        if (q->on > 2) q->on = 1;
    }
    for (int p = 0; p < SA_SYNTHS; ++p) {
        sa_3d *d = &s->d3[p];
        d->on = (uint8_t)(d->on % SA_3D_MODES);
        s->d3rate[p] = (uint8_t)(s->d3rate[p] % SA_PRATES);
        d->az %= SA_AZ_STEPS;
        d->el = 0;                                  /* (Overfall FM: HEIGHT out, an old save's too) */
        d->dist = (uint8_t)clampi(d->dist, 0, 100);
    }
    s->dvol = (uint8_t)clampi(s->dvol, 0, 100);
    s->mreso = (uint8_t)clampi(s->mreso, 0, 100);
    s->intro %= SA_INTROS;
    s->arc %= SA_ARCS;
    s->dmute = (uint8_t)(s->dmute ? 1 : 0);
    if (old) compose_tracks(s, old, (uint32_t)s->bpm * 977u + s->harm.key * 31u + s->harm.prog);
    for (int l = 0; l < SA_LAYERS; ++l)            /* (and none from the composer's tracks either: a second fix the same) */
        if (s->code[l].type == SA_T_DRUM && (s->code[l].sound == SA_DV_RIDE || s->code[l].sound == SA_DV_CRASH))
            s->code[l].sound = SA_DV_TAMB;
}

/* ---- a fresh groove ---------------------------------------------------------------------------------------------- */
static uint32_t rnd_next(uint32_t *r)
{
    uint32_t x = *r;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *r = x;
}
static int rnd(uint32_t *r, int n) { return n > 0 ? (int)((rnd_next(r) >> 8) % (uint32_t)n) : 0; }
static int pick_sound(uint32_t *r, const uint16_t *list, int n) { return n > 0 ? list[rnd(r, n)] : 0; }

/* ---- EVOLVE: every 4 bars, a track or two written anew, as Overfall's ---- */
/* a layer its new line; false: none to give */
static void compose_into(sa_code *dst, const sa_code *was, const sa_settings *s, int l, uint32_t seed);
static void user_merge(sa_code *n, const sa_code *o, uint16_t keep, uint16_t gone);
static void keep_track(sa_code *dst, const sa_code *was, int l);
/* (Overfall FM) the track EVOLVE may write anew from layer l: its first layer (a drum track: on its hats' turn), -1: not
 * now (not the composer's or yours, out, MANUAL, an edit waiting, just changed by you) */
static int renew_target(const sa_groove *g, int l)
{
    if (l < 0 || l >= SA_LAYERS) return -1;
    const sa_code *o = &g->s.code[l];
    if (o->type == SA_T_NONE || !o->own || o->pat == SA_PAT_OFF || g->s.live[l].hand || sa_layer_pending(g, l)) return -1;
    if (o->type == SA_T_DRUM && l != SA_L_DRUM0 + SA_DR_HATS) return -1;
    int t = o->type == SA_T_DRUM ? SA_L_DRUM0 : l, n = t == SA_L_DRUM0 ? SA_DROWS : 1;
    for (int k = 0; k < n; ++k) if (g->u_hold[t + k]) return -1;
    return t;
}
void sa_evolve_stale(sa_groove *g) { g->evo_gen++; g->evo_ok = 0; }
/* (Overfall FM) EVOLVE's new take of track t into dst, from the track as it is (its instrument, its settings: nothing of
 * what dst held before): written again till its notes differ. false: it has no other take (a held ARP, a style's fixed
 * line), dst as the track is */
static bool renew_take(sa_code *dst, const sa_settings *s, int t, uint32_t *r)
{
    const sa_code *was = s->code;
    int n = t == SA_L_DRUM0 ? SA_DROWS : 1;
    for (int go = 0; go < 6; ++go) {
        for (int k = 0; k < n; ++k) dst[t + k] = was[t + k];
        compose_into(dst, was, s, t, rnd_next(r));
        keep_track(dst, was, t);                   /* (EVOLVE writes notes: the settings stay) */
        for (int k = 0; k < n; ++k) {
            const sa_code *a = &dst[t + k], *b = &was[t + k];
            if (a->hits != b->hits || a->acc != b->acc || a->chord != b->chord || a->ooct != b->ooct ||
                memcmp(a->sn, b->sn, sizeof a->sn) || memcmp(a->sl, b->sl, sizeof a->sl)) return true;
        }
    }
    for (int k = 0; k < n; ++k) dst[t + k] = was[t + k];
    return false;
}
/* chords may come in under it: a melodic track plays, and none has notes put down by hand (those stay where they are, not with
 * the chord) */
static bool ch_free(const sa_settings *s)
{
    static const uint8_t L[4] = {SA_L_LEAD, SA_L_CHORD, SA_L_BASS, SA_L_ARP};
    bool any = false;
    for (int k = 0; k < 4; ++k) {
        const sa_code *c = &s->code[L[k]];
        if (c->type != SA_T_SYNTH || !c->own || c->pat == SA_PAT_OFF) continue;
        for (int i = 0; i < 16; ++i) {
            if (c->sn[i] == SA_NO_NOTE) continue;
            if ((c->chord >> i) & 1u) { if (c->cmode == SA_CM_NOTE && c->sn[i] > 2) return false; }   /* (a chord of its own) */
            else if (!SA_IS_REL(c->sn[i])) return false;
            any = true;
        }
    }
    return any;
}
static uint8_t evo_prog_next(const sa_settings *s, uint32_t *r)
{
    const sa_harm *h = &s->harm;
    if (h->prog >= SA_PROGS) return h->prog;       /* (Overfall FM) MY CHORDS: as the user set them */
    if (!h->prog) return s->ch_grow && ch_free(s) ? (uint8_t)(1 + rnd(r, 2)) : 0;   /* OFF: lightly first, two chords, home and
                                                    * one more (i VI, i iv) */
    if (s->ch_grow && PROG[h->prog].n == 2) {      /* then four */
        static const uint8_t FOUR[5] = {4, 5, 6, 8, 9};
        return FOUR[rnd(r, 5)];
    }
    return (uint8_t)(1 + (h->prog + rnd(r, SA_PROGS - 2)) % (SA_PROGS - 1));   /* another, never OFF (it never came back) */
}
void sa_evolve_prep(sa_groove *g)
{
    if (!g->playing || !g->s.evolve || g->freeze) { g->evo_ok = 0; return; }
    int32_t b = (g->bar / 4 + 1) * 4;              /* (its next turn) */
    if (g->evo_ok && g->evo_bar == b) return;
    uint32_t gen = g->evo_gen;
    g->evo_ok = 0;
    uint32_t sd = (uint32_t)b * 2654435761u + gen * 40503u, r = sd * 2654435761u ^ 0x5BD1E995u;
    if (!r) r = 1;
    int n = g->s.evolve == 2 ? 2 : 1, done = 0, order[SA_LAYERS];
    uint16_t mask = 0;
    for (int l = 0; l < SA_LAYERS; ++l) order[l] = l;
    for (int i = SA_LAYERS - 1; i > 0; --i) { int j = rnd(&r, i + 1), t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int i = 0; i < SA_LAYERS && done < n; ++i) {
        int t = renew_target(g, order[i]);
        if (t < 0 || (mask >> t) & 1u) continue;
        if (!renew_take(g->evo, &g->s, t, &r)) continue;   /* (no other take: another track's turn) */
        for (int k = 0; k < (t == SA_L_DRUM0 ? SA_DROWS : 1); ++k) mask |= (uint16_t)(1u << (t + k));
        done++;
    }
    g->evo_ch = g->s.evolve == 2 && (sd >> 7) % 4u == 0;
    g->evo_prog = evo_prog_next(&g->s, &r);
    if (gen != g->evo_gen) return;                 /* (changed meanwhile: written again next time round) */
    g->evo_mask = mask;
    g->evo_bar = b;
    g->evo_ok = 1;
}
/* the turn written ahead, in at its bar: each track still free, your steps kept in it as they are now */
static void evolve_apply(sa_groove *g)
{
    for (int l = 0; l < SA_LAYERS; ++l) {
        if (!((g->evo_mask >> l) & 1u)) continue;
        int t = renew_target(g, l < SA_L_DRUM0 + SA_DROWS && l >= SA_L_DRUM0 ? SA_L_DRUM0 + SA_DR_HATS : l);
        if (t < 0) continue;
        user_merge(&g->evo[l], &g->s.code[l], g->u_keep[l], g->u_gone[l]);
        g->ed[l] = g->evo[l];
        g->s.code[l] = g->evo[l];
    }
    if (g->evo_ch && !memcmp(&g->ed_harm, &g->s.harm, sizeof g->s.harm)) g->s.harm.prog = g->ed_harm.prog = g->evo_prog;
    g->sound_sig++;
}
static bool renew_layer(sa_groove *g, int l, uint32_t *r)
{
    if (l < 0 || l >= SA_LAYERS) return false;
    {   /* (Overfall FM) a part the composer wrote (or you): EVOLVE has it written anew, as Overfall's (a drum track
         * once, on its hats' turn) */
        sa_code *o = &g->s.code[l];
        if (o->type != SA_T_NONE && o->own && o->pat != SA_PAT_OFF && !g->s.live[l].hand && !sa_layer_pending(g, l)) {
            if (o->type == SA_T_DRUM && l != SA_L_DRUM0 + SA_DR_HATS) return false;
            int t = o->type == SA_T_DRUM ? SA_L_DRUM0 : l, n = t == SA_L_DRUM0 ? SA_DROWS : 1;
            for (int k = 0; k < n; ++k) if (g->u_hold[t + k]) return false;   /* (you just changed it: left alone) */
            if (!renew_take(g->ed, &g->s, t, r)) return false;   /* (no other take: another track's turn) */
            for (int k = 0; k < n; ++k) {          /* your steps kept in the new line */
                user_merge(&g->ed[t + k], &g->s.code[t + k], g->u_keep[t + k], g->u_gone[t + k]);
                g->s.code[t + k] = g->ed[t + k];
            }
            g->sound_sig++;
            return true;
        }
    }
    return false;
}
/* up to n of the layers, picked at random; chords: the progression too (not while one is being edited) */
static int part_renew(sa_groove *g, int n, bool chords, uint32_t seed)
{
    uint32_t r = seed * 2654435761u ^ 0x5BD1E995u;
    if (!r) r = 1;
    int order[SA_LAYERS], m = 0, done = 0;
    for (int l = 0; l < SA_LAYERS; ++l) order[m++] = l;
    for (int i = m - 1; i > 0; --i) { int j = rnd(&r, i + 1), t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int i = 0; i < m && done < n; ++i) done += renew_layer(g, order[i], &r);
    if (chords) {
        sa_harm *h = &g->s.harm;
        if (!memcmp(&g->ed_harm, h, sizeof *h)) {
            g->ed_harm.prog = h->prog = evo_prog_next(&g->s, &r);
        }
    }
    return done;
}

void sa_random(sa_settings *s, uint32_t seed, const sa_pool *p)
{
    static const uint8_t BPM[] = {122, 124, 125, 126, 126, 128, 128, 130};
    static const uint8_t FEEL[] = {0, 8, 14, 18, 18, 24};
    static const uint8_t SCL[] = {SA_SC_MINOR, SA_SC_MINOR, SA_SC_MINOR, SA_SC_MINOR, SA_SC_DORIAN, SA_SC_DORIAN,
                                    SA_SC_PHRYGIAN, SA_SC_MAJOR};
    static const uint8_t BARS[] = {1, 2, 2, 4};
    static const uint8_t PUMP[] = {20, 30, 35, 45};
    uint32_t r = seed * 2654435761u ^ 0x9E3779B9u;
    if (!r) r = 1;
    for (int i = 0; i < 4; ++i) rnd_next(&r);
    sa_defaults(s);
    memset(s->code, 0, sizeof s->code);
    s->bpm = BPM[rnd(&r, sizeof BPM)];
    s->feel = FEEL[rnd(&r, sizeof FEEL)];
    s->kit = (uint8_t)rnd(&r, SA_KITS);
    s->pump = PUMP[rnd(&r, sizeof PUMP)];
    s->harm.key = (uint8_t)rnd(&r, 12);
    s->harm.scale = SCL[rnd(&r, sizeof SCL)];
    s->harm.prog = (uint8_t)rnd(&r, SA_PROGS);
    s->harm.bars = BARS[rnd(&r, sizeof BARS)];
    int l = SA_L_DRUM0;
    /* (Overfall FM) the rows and the sounds, every part OFF: the composer writes them (sa_compose_settings). The drums: a
     * kick, hats (or a shaker), a clap or a snare, sometimes one more row */
    code_drum(&s->code[l++], SA_DV_KICK, SA_PAT_OFF);
    code_drum(&s->code[l++], rnd(&r, 5) ? SA_DV_HAT : SA_DV_SHAKER, SA_PAT_OFF);
    code_drum(&s->code[l++], rnd(&r, 3) ? SA_DV_CLAP : SA_DV_SNARE, SA_PAT_OFF);
    static const uint8_t XROW[4] = {SA_DV_CLAVE, SA_DV_RIM, SA_DV_CONGA, SA_DV_TAMB};
    int x = rnd(&r, 6);
    if (x < 4) code_drum(&s->code[l++], XROW[x], SA_PAT_OFF);
    /* BASS; CHORD keys or a pad (sometimes gated, sweeping); LEAD */
    code_synth(&s->code[SA_L_BASS], pick_sound(&r, p->bass, p->nbass), SA_PAT_OFF, SA_L_BASS);
    if (rnd(&r, 100) < 55) {
        code_synth(&s->code[SA_L_CHORD], pick_sound(&r, p->keys, p->nkeys), SA_PAT_OFF, SA_L_CHORD);
    } else {
        code_synth(&s->code[SA_L_CHORD], pick_sound(&r, p->pad, p->npad), SA_PAT_OFF, SA_L_CHORD);
        if (rnd(&r, 100) < 35) s->gate[SA_L_CHORD].pat = (uint8_t)(1 + rnd(&r, SA_GATES - 1));
        if (rnd(&r, 100) < 40) s->pan[SA_L_CHORD].mode = SA_PAN_SWEEP;
    }
    code_synth(&s->code[SA_L_LEAD], pick_sound(&r, p->lead, p->nlead), SA_PAT_OFF, SA_L_LEAD);
    sa_settings_fix(s);
}

/* ---- the engine ------------------------------------------------------------------------------------------------ */
void sa_init(sa_groove *g, float sample_rate)
{
    memset(g, 0, sizeof *g);
    g->trug[0] = g->trug[1] = SA_NO_TRUG;
    for (int k = 0; k < SA_CATCH; ++k) g->ca[k].bar = -1;
    g->fade_gain = 1.0f;
    g->sr = sample_rate;
    sa_defaults(&g->s);
    g->tick = -1;
    g->bar = 0;
    pre_drop(g);                                   /* (Overfall FM) the 1 worked out ahead: not for this */
    for (int k = 0; k < 27; ++k) {
        g->key_note[k] = -1;
        g->key_part[k] = -1;
        g->key_cx[k][0] = g->key_cx[k][1] = -1;
    }
    sa_edit_reset(g);
    chord_of_bar(g, 0);
}

void sa_set_sound(sa_groove *g, void (*fn)(void *ctx, const sa_event *e), void *ctx)
{
    g->sound = fn;
    g->sound_ctx = ctx;
}

void sa_edit_reset(sa_groove *g)
{
    memcpy(g->ed, g->s.code, sizeof g->ed);
    memcpy(g->ed_gate, g->s.gate, sizeof g->ed_gate);
    g->ed_harm = g->s.harm;
    g->drop_armed = false;
}

bool sa_layer_pending(const sa_groove *g, int l)
{
    return l >= 0 && l < SA_LAYERS && (memcmp(&g->ed[l], &g->s.code[l], sizeof g->ed[l]) != 0 ||
                                       memcmp(&g->ed_gate[l], &g->s.gate[l], sizeof g->ed_gate[l]) != 0);
}

int sa_pending(const sa_groove *g)
{
    int n = 0;
    for (int l = 0; l < SA_LAYERS; ++l)
        n += sa_layer_pending(g, l);
    n += memcmp(&g->ed_harm, &g->s.harm, sizeof g->ed_harm) != 0;
    return n;
}

bool sa_used(const sa_groove *g, int l)
{
    return l >= 0 && l < SA_LAYERS && (g->ed[l].type != SA_T_NONE || g->s.code[l].type != SA_T_NONE);
}



static inline __attribute__((always_inline)) void emit_by(sa_groove *g, int on, int part, int note, int vel, int hand)
{
    if (!g->sound) return;
    sa_event e = {(uint8_t)on, (uint8_t)part, (uint8_t)clampi(note, 0, 127), (uint8_t)clampi(vel, 1, 127), (uint8_t)hand};
    g->sound(g->sound_ctx, &e);
}
static inline __attribute__((always_inline)) void emit(sa_groove *g, int on, int part, int note, int vel) { emit_by(g, on, part, note, vel, 0); }

static void msg(sa_groove *g, const char *m)
{
    cpy(g->msg, m, sizeof g->msg);
    g->msg_new = 1;
}

SA_RAM static void note_off_now(sa_groove *g, int i)
{
    emit(g, 0, g->held[i].part, g->held[i].note, 0);
    { int z = --g->nheld;   /* (field by field: no memcpy, the flash's) */
      g->held[i].note = g->held[z].note; g->held[i].part = g->held[z].part; g->held[i].off = g->held[z].off; }
}

void sa_all_off(sa_groove *g)
{
    while (g->nheld > 0)
        SA_FAR(note_off_now)(g, g->nheld - 1);
    g->npend = 0;
}

static void part_off(sa_groove *g, int part)
{
    for (int i = g->nheld - 1; i >= 0; --i)
        if (g->held[i].part == part) SA_FAR(note_off_now)(g, i);
    for (int i = g->npend - 1; i >= 0; --i)
        if (g->pend[i].part == part) g->pend[i] = g->pend[--g->npend];
}

static inline __attribute__((always_inline)) float tick_frames(const sa_groove *g)
{
    if (g->ext && g->ext_tf > 1.0f) return g->ext_tf;   /* (MIDI clock in: as it comes) */
    return g->sr * 60.0f / (float)clampi(g->s.bpm, 60, 200) / 24.0f;
}

/* a note now, its note-off after len frames; the part's note at that pitch still sounding is cut first */
SA_RAM static void note(sa_groove *g, int part, int n, int vel, uint32_t len)
{
    if (part == SA_PART_DRUMS && n == 36 && !g->s.dmute && g->s.dvol &&   /* a kick: the pump starts again; (Overfall FM)
                                                    * one heard only: the MIXER's DRUMS muted, at 0 or out by a SOLO,
                                                    * no pump (the chords ducked under a kick no one heard: a "whob") */
        !(g->solo && !(g->solo & (1u << SA_PART_DRUMS)))) {
        g->kick_clock = g->clock;
        g->kicked = true;
    }
    for (int i = 0; i < g->nheld; ++i)
        if (g->held[i].part == part && g->held[i].note == n) {
            note_off_now(g, i);
            break;
        }
    if (g->nheld >= SA_HELD) {                     /* full: the oldest goes */
        int o = 0;
        for (int i = 1; i < g->nheld; ++i)
            if ((int32_t)(g->held[i].off - g->held[o].off) < 0) o = i;
        note_off_now(g, o);
    }
    emit(g, 1, part, n, vel);
    g->held[g->nheld].note = (uint8_t)n;
    g->held[g->nheld].part = (uint8_t)part;
    g->held[g->nheld].off = g->clock + (len > 0 ? len : 1u);
    g->nheld++;
}

/* REC: the copy goes in */
static void drop_now(sa_groove *g)
{
    pre_drop(g);                                   /* (Overfall FM) the 1 ahead: not for this (the arpeggiators anew) */
    sa_evolve_stale(g);                            /* (what dropped in: EVOLVE's next turn written with it) */
    for (int l = 0; l < SA_LAYERS; ++l) {
        const sa_code *o = &g->s.code[l], *n = &g->ed[l];
        if (!memcmp(o, n, sizeof *o)) continue;
        if (o->type == SA_T_SYNTH && (n->type != SA_T_SYNTH || n->sound != o->sound || n->part != o->part))
            part_off(g, o->part);                  /* (its sound changes or it goes: let go of its notes) */
        bool newpat = n->type != SA_T_NONE && (n->pat != o->pat || n->own != o->own || n->type != o->type) &&
                      (n->pat != SA_PAT_OFF || n->own);
        if (n->type != o->type || newpat) {        /* a new pattern (or a layer back): in with it, muted or not yet in */
            g->s.live[l].mute = 0;
            g->build_out &= (uint16_t)~(1u << l);
        }
        g->arp_i[l] = 0;
    }
    for (int l = 0; l < SA_LAYERS; ++l)            /* (your GATE, your arpeggiator: noted, for the CHAIN) */
        if (memcmp(&g->ed_gate[l], &g->s.gate[l], sizeof g->ed_gate[l]) || memcmp(&g->ed[l].amode, &g->s.code[l].amode, 4))
            g->set_chg |= (uint16_t)(1u << l);
    g->harm_chg |= (uint8_t)((g->ed_harm.key != g->s.harm.key) | (g->ed_harm.scale != g->s.harm.scale) << 1 |
                             (g->ed_harm.prog != g->s.harm.prog) << 2 | (g->ed_harm.bars != g->s.harm.bars) << 3);
    memcpy(g->s.code, g->ed, sizeof g->ed);
    memcpy(g->s.gate, g->ed_gate, sizeof g->ed_gate);
    g->s.harm = g->ed_harm;
    g->drop_armed = false;
    g->sound_sig++;
}

void sa_sound_now(sa_groove *g, int l, int sound)
{
    if (l < 0 || l >= SA_LAYERS || g->s.code[l].type != SA_T_SYNTH) return;
    part_off(g, g->s.code[l].part);
    g->s.code[l].sound = (uint16_t)sound;
    g->ed[l].sound = (uint16_t)sound;
    sa_evolve_stale(g);                            /* (a turn written ahead would bring the old one back) */
    g->sound_sig++;
}

void sa_drop(sa_groove *g)
{
    if (sa_pending(g) == 0) {                      /* (nothing waits: LIVE's next layer, if a build is on) */
        sa_build_next(g);
        return;
    }
    if (!g->playing) {
        drop_now(g);
        chord_of_bar(g, 0);
        msg(g, "DROPPED");
        return;
    }
    g->drop_armed = true;
}

/* LIVE: the order a mix builds in, by its START (the layers that are off left out); the first in at once (EMPTY:
 * none), the rest out */
static void build_setup(sa_groove *g)
{
    static const uint8_t KICK[12] = {SA_L_DRUM0 + SA_DR_KICK, SA_L_DRUM0 + SA_DR_HATS, SA_L_BASS,
                                            SA_L_DRUM0 + SA_DR_CLAP, SA_L_DRUM0 + SA_DR_SNARE, SA_L_CHORD,
                                            SA_L_DRUM0 + SA_DR_PERC, SA_L_ARP, SA_L_DRUM0 + SA_DR_RIM,
                                            SA_L_DRUM0 + SA_DR_TOMS, SA_L_LEAD, SA_L_SFX};   /* (Overfall FM: ARP, SFX too) */
    static const uint8_t PAD[12] = {SA_L_CHORD, SA_L_DRUM0 + SA_DR_KICK, SA_L_BASS, SA_L_DRUM0 + SA_DR_HATS,
                                           SA_L_DRUM0 + SA_DR_CLAP, SA_L_DRUM0 + SA_DR_SNARE, SA_L_ARP, SA_L_LEAD,
                                           SA_L_DRUM0 + SA_DR_PERC, SA_L_DRUM0 + SA_DR_RIM, SA_L_DRUM0 + SA_DR_TOMS,
                                           SA_L_SFX};
    int st = g->build_cue;
    g->build_cue = 0;
    g->build_out = 0;
    g->build_n = 0;
    g->build_req = false;
    if (st == SA_START_FULL) return;
    const uint8_t *o = st == SA_START_PAD ? PAD : KICK;
    for (int i = 0; i < 12; ++i) {                 /* (every slot: the synths and the drum rows) */
        const sa_code *c = &g->s.code[o[i]];
        if (c->type == SA_T_NONE || (c->pat == SA_PAT_OFF && !c->own) || g->s.live[o[i]].hand) continue;   /* (MANUAL:
                                                    * in from the start, yours) */
        g->build_order[g->build_n++] = o[i];
        g->build_out |= (uint16_t)(1u << o[i]);
    }
    if (st != SA_START_EMPTY && g->build_n) g->build_out &= (uint16_t)~(1u << g->build_order[0]);
}
int sa_build_peek(const sa_groove *g)
{
    for (int i = 0; i < g->build_n; ++i)
        if ((g->build_out >> g->build_order[i]) & 1u) return g->build_order[i];
    return -1;
}
const char *sa_build_name(const sa_groove *g, int l)
{
    static const char *const S[3] = {"LEAD", "CHORD", "BASS"};
    (void)g;
    return l < 0 ? "" : l < 3 ? S[l] : l == SA_L_ARP ? "ARP" : l == SA_L_SFX ? "SFX" : sa_row_name(l - SA_L_DRUM0);
}
static void build_in(sa_groove *g)
{
    int l = sa_build_peek(g);
    if (l < 0) return;
    g->build_out &= (uint16_t)~(1u << l);
    char t[24];
    int n = 0;
    for (const char *p = sa_build_name(g, l); *p && n < 16; ++p) t[n++] = *p;
    for (const char *p = sa_build_peek(g) < 0 ? " IN: ALL IN" : " IN"; *p; ++p) t[n++] = *p;
    t[n] = 0;
    msg(g, t);
}
void sa_build_next(sa_groove *g)
{
    if (sa_build_peek(g) < 0) {
        msg(g, "NOTHING TO DROP");
        return;
    }
    if (!g->playing) {
        build_in(g);
        return;
    }
    g->build_req = true;
    msg(g, "IN ON THE 1");
}

static void set_now(sa_groove *g)
{
    pre_drop(g);                                   /* (Overfall FM) the 1 ahead: not for this (the arpeggiators anew) */
    sa_evolve_stale(g);
    const sa_settings *n = g->set_next;
    uint8_t pal = g->s.palette, look = g->s.look;
    uint8_t ph = g->s.phrase, ev = g->s.evolve, arc = g->s.arc, hand[SA_LAYERS];
    for (int l = 0; l < SA_LAYERS; ++l) hand[l] = g->s.live[l].hand;
    g->set_next = 0;
    if (g->playing) g->npend = 0;                  /* (Overfall FM) playing: one sequence, not patterns cut off at their
                                                    * end: the notes sounding end at their own lengths, a note the new
                                                    * pattern plays again takes its own voice over; only the old
                                                    * pattern's notes still to come go. (All off at every change put
                                                    * every voice into its release while the new ones started: twice
                                                    * the voices at a pattern's 1, the cracks there) */
    else sa_all_off(g);
    if (!g->set_keep) {                            /* (another groove: your changes were the last one's) */
        memset(g->u_keep, 0, sizeof g->u_keep);
        memset(g->u_gone, 0, sizeof g->u_gone);
        memset(g->u_hold, 0, sizeof g->u_hold);
    }
    g->s = *n;
    g->s.palette = pal;
    g->s.look = look;
    if (g->set_keep) {                             /* (a fresh groove: how it plays by itself, as it was) */
        g->s.phrase = ph;
        g->s.evolve = ev;
        g->s.arc = arc;
        for (int l = 0; l < SA_LAYERS; ++l) g->s.live[l].hand = hand[l];
    }
    g->set_keep = false;
    sa_settings_fix(&g->s);
    memset(g->arp_i, 0, sizeof g->arp_i);
    for (int k = 0; k < SA_CATCH; ++k) g->ca[k].bar = -1;   /* (CATCH: played over another groove) */
    build_setup(g);
    sa_edit_reset(g);
    g->sound_sig++;
    if (g->playing && g->on_set) g->on_set(g->sound_ctx);
}

void sa_set_arm(sa_groove *g, const sa_settings *s)
{
    g->set_next = s;
    g->set_gen++;
    if (g->paused) {                               /* (Overfall FM) a new groove while paused: from its 1 */
        sa_play(g, false);
        return;
    }
    if (!g->playing) {
        set_now(g);
        chord_of_bar(g, 0);
    }
}

static void arrange(sa_groove *g);
/* after a long BREAK, the beat of the two bars each drum row is back on: KICK (and the bass) on the 1, the hats,
 * the metal, the rim, the snare on the second bar's 1, the clap, the toms */
static const uint8_t BACK_BEAT[SA_DROWS] = {0, 4, 5, 1, 6, 3, 2};   /* KICK SNARE CLAP HATS TOMS RIM METAL */
static void bar_line(sa_groove *g)
{
    for (int l = 0; l < SA_LAYERS; ++l) {
        g->hits_last[l] = g->hits[l];
        g->hits[l] = 0;
    }
    if (g->arr_fill && !g->fill_held) g->fill_on = 0;   /* (ARC's roll: over on the 1, its crash there) */
    arrange(g);
    if (g->back_on && ++g->back_bar >= 2) g->back_on = 0;   /* (the build back in: two bars) */
    if (g->brk_on && g->brk_held && g->brk_bars < 255) g->brk_bars++;
    if (g->brk_on && !g->brk_held) {               /* BREAK let go: everything back on this 1; after 4 bars or
                                                    * more the drums one by one over two bars (BACK_BEAT) */
        g->brk_on = false;
        g->back_on = g->brk_bars >= 4;
        g->back_bar = 0;
        msg(g, g->back_on ? "BACK IN" : "DROP");
    }
    if (g->build_out && (g->build_req || (!g->freeze && g->build_auto && g->bar > 0 && g->bar % g->build_auto == 0))) {
        g->build_req = false;                      /* LIVE: the next layer in, on this 1 */
        build_in(g);
    }
    for (int l = 0; l < SA_LAYERS; ++l) if (g->u_hold[l]) g->u_hold[l]--;
    if (g->s.evolve && !g->freeze && g->bar > 0 && g->bar % 4 == 0) {   /* (Overfall FM) EVOLVE, as Overfall's: on every 4 bars a
                                                    * track written anew, LIGHT one, MORE two (and now and then the chords) */
        pre_drop(g);                               /* (the 1 ahead: not for the codes written now) */
        if (g->evo_ok && g->evo_bar == g->bar) evolve_apply(g);   /* (written ahead: just in) */
        else {
            uint32_t sd = (uint32_t)g->bar * 2654435761u + g->clock;
            bool ch = g->s.evolve == 2 && (sd >> 7) % 4u == 0;
            part_renew(g, g->s.evolve == 2 ? 2 : 1, ch, sd);
        }
        sa_evolve_stale(g);                        /* (the next turn: written ahead again) */
    }
    if (g->set_next) {
        set_now(g);                                /* (no message: the ON THE 1 badge said it, and it is heard) */
    } else if (g->drop_armed) {
        drop_now(g);
        msg(g, "DROPPED");
    }
    bar_build(g);
}

void sa_pause(sa_groove *g)
{
    if (!g->playing) return;
    sa_all_off(g);
    g->playing = false;
    g->paused = 1;
    g->fade_on = 0;                                /* (a fade under way: called off, the level back) */
    g->fade_gain = 1.0f;
    g->rec_state = SA_REC_OFF;                     /* (REC: as a stop) */
    msg(g, "PAUSED");
}

void sa_fade_out(sa_groove *g)
{
    if (!g->playing || g->fade_on) return;
    g->fade_on = 1;
    g->fade_x = 0.0f;
    msg(g, "FADING OUT");
}
/* FADE: each block; over a bar the gain down ((1 - x) squared: the ear hears it go evenly), then stopped; stopped, a
 * second and a half for the tails, then back up in half a second */
SA_RAM static void fade_block(sa_groove *g, int frames)
{
    if (g->fade_on) {
        g->fade_x += (float)frames / (4.0f * 60.0f / (float)clampi(g->s.bpm, 60, 200) * g->sr);
        if (g->fade_x >= 1.0f) {
            g->fade_gain = 0.0f;
            SA_FAR(sa_play)(g, false);
            g->fade_rest = 0.0f;
            SA_FAR(msg)(g, "FADED OUT");
        } else {
            g->fade_gain = (1.0f - g->fade_x) * (1.0f - g->fade_x);
        }
    } else if (g->fade_gain < 1.0f && !g->playing) {
        g->fade_rest += (float)frames / g->sr;
        if (g->fade_rest > 1.5f) {
            g->fade_gain += (float)frames / (0.5f * g->sr);
            if (g->fade_gain > 1.0f) g->fade_gain = 1.0f;
        }
    }
}
void sa_play(sa_groove *g, bool on)
{
    if (on == g->playing && !g->paused) return;
    if (on && g->paused) {                         /* (Overfall FM) on from where it was paused */
        g->paused = 0;
        g->resumed = 1;
        g->fade_on = 0;
        g->fade_gain = 1.0f;
        g->ext_credit = 0;
        g->playing = true;
        return;
    }
    g->paused = g->resumed = 0;                    /* (a start or a stop: from the 1) */
    g->fade_on = 0;                                /* (FADE: over; playing again at the full level) */
    if (on) g->fade_gain = 1.0f;
    sa_all_off(g);
    g->playing = on;
    g->clock = 0;
    for (int i = 0; i < 3; ++i) g->grid_clock[i] = 0u - (uint32_t)(g->sr * 8.0f);   /* (long ago: no pump before its first) */
    g->wait = 0.0f;
    g->ext_credit = 0;                             /* (MIDI clock in: the first pulse after this, the 1) */
    g->tpb = sa_meter_steps(g->s.meter) * SA_TPS;   /* (Overfall FM) the time signature's bar */
    g->tick = g->tpb - 1;                          /* the first tick wraps into bar 0 (its bar line) */
    g->bar = -1;
    pre_drop(g);                                   /* (Overfall FM) the 1 worked out ahead: not for this */
    g->arr_out = 0;
    g->arr_brk = g->arr_fill = g->arr_wob = g->arr_wash = false;
    g->arr_sw0 = g->arr_sw1 = 0.0f;
    g->back_on = 0;
    if (!on) {
        g->rec_state = SA_REC_OFF;                 /* (Overfall FM) STOP: REC too */
        g->tick = -1;
        g->bar = 0;
        pre_drop(g);
        if (g->set_next) set_now(g);               /* (stopped: what was armed goes in now) */
        else if (g->drop_armed) drop_now(g);
        chord_of_bar(g, 0);
        for (int l = 0; l < SA_LAYERS; ++l) g->hits[l] = g->hits_last[l] = 0;
    }
}

void sa_mute(sa_groove *g, int l, bool m)
{
    if (l < 0 || l >= SA_LAYERS) return;
    g->s.live[l].mute = (uint8_t)m;
    if (m && g->s.code[l].type == SA_T_SYNTH)
        part_off(g, g->s.code[l].part);
}

/* ---- the drum fill (held) ---------------------------------------------------------------------------------------- */
/* the fills: a bar each, a sixteenth a step, up to three hits a step (General MIDI notes: 36 kick, 38 snare, 37 rim,
 * 39 clap, 42 46 the hats, 41 43 45 47 48 50 the toms low to high, 49 crash); a hit's flag: 1 a second one a 32nd
 * later, 2 a flam (a soft one a moment before). Started on a beat, a fill plays from that beat of its bar, so it
 * always peaks on the bar's last sixteenth */
enum { FILL_ROLL, FILL_TOMS, FILL_BUILD, FILL_STUTTER, FILL_FLAM, FILL_SYNCO, FILL_CLAPS, FILL_GHOST, FILLS };
static const char *const FILL_NAMES[FILLS] = {"ROLL", "TOMS", "BUILD", "STUTTER", "FLAM", "SYNCO", "CLAPS", "GHOST"};
typedef struct { uint8_t n, v, f; } fhit;
typedef struct { fhit h[16][3]; } fprog;
#define K(v) {36, v, 0}
#define S(v) {38, v, 0}
#define SD(v) {38, v, 1}
#define SF(v) {38, v, 2}
#define T(n, v) {n, v, 0}
#define C(v) {39, v, 0}
#define CD(v) {39, v, 1}
#define HH(v) {42, v, 0}
#define OH(v) {46, v, 0}
#define R(v) {37, v, 0}
#define NO {0, 0, 0}
static const fprog FILL_PROG[FILLS] = {
    {{{K(110), S(60), NO}, {S(64), NO, NO}, {S(68), NO, NO}, {S(72), NO, NO}, {K(100), S(76), NO}, {S(80), NO, NO},
      {S(84), NO, NO}, {S(88), NO, NO}, {K(110), S(92), NO}, {S(96), NO, NO}, {S(100), NO, NO}, {S(104), NO, NO},
      {K(110), SD(108), NO}, {SD(114), NO, NO}, {SD(120), NO, NO}, {SD(127), K(120), NO}}},
    {{{K(110), S(118), NO}, {S(50), NO, NO}, {T(50, 104), NO, NO}, {T(50, 88), NO, NO}, {K(100), T(48, 106), NO},
      {T(48, 90), NO, NO}, {T(47, 108), NO, NO}, {T(47, 92), NO, NO}, {K(110), T(45, 110), NO}, {T(45, 94), NO, NO},
      {T(43, 112), NO, NO}, {T(43, 96), NO, NO}, {K(110), T(41, 118), NO}, {T(41, 100), NO, NO}, {SD(124), NO, NO},
      {SD(127), K(120), NO}}},
    {{{K(110), S(72), NO}, {NO, NO, NO}, {S(76), NO, NO}, {NO, NO, NO}, {K(100), S(82), NO}, {NO, NO, NO},
      {S(88), NO, NO}, {NO, NO, NO}, {K(110), S(94), NO}, {S(98), NO, NO}, {S(102), NO, NO}, {S(106), NO, NO},
      {K(110), SD(112), NO}, {SD(118), NO, NO}, {SD(124), NO, NO}, {SD(127), OH(110), K(120)}}},
    {{{K(120), HH(100), NO}, {K(70), HH(70), NO}, {K(90), HH(84), NO}, {K(70), HH(70), NO}, {K(120), HH(100), C(110)},
      {K(70), HH(70), NO}, {K(90), HH(84), NO}, {K(70), HH(70), NO}, {K(120), HH(100), NO}, {HH(70), NO, NO},
      {K(90), HH(84), NO}, {HH(70), NO, NO}, {K(120), HH(104), C(118)}, {K(80), HH(80), NO}, {K(110), C(100), NO},
      {K(127), C(124), OH(100)}}},
    {{{K(110), HH(80), NO}, {NO, NO, NO}, {HH(70), S(42), NO}, {NO, NO, NO}, {SF(120), HH(80), NO}, {NO, NO, NO},
      {K(100), HH(70), NO}, {S(44), NO, NO}, {K(110), HH(80), NO}, {NO, NO, NO}, {HH(70), S(46), NO}, {K(96), NO, NO},
      {SF(124), HH(84), NO}, {S(48), NO, NO}, {SF(116), K(100), NO}, {SF(127), K(120), NO}}},
    {{{K(120), S(110), NO}, {NO, NO, NO}, {S(50), NO, NO}, {K(110), S(104), NO}, {NO, NO, NO}, {S(52), NO, NO},
      {K(112), S(110), NO}, {NO, NO, NO}, {K(116), S(112), NO}, {NO, NO, NO}, {S(54), NO, NO}, {K(114), S(114), NO},
      {NO, NO, NO}, {S(60), NO, NO}, {T(45, 118), K(116), NO}, {T(41, 124), SD(120), NO}}},
    {{{K(110), C(90), NO}, {NO, NO, NO}, {C(80), NO, NO}, {NO, NO, NO}, {K(100), C(96), NO}, {NO, NO, NO},
      {C(88), NO, NO}, {NO, NO, NO}, {K(110), C(100), NO}, {C(80), NO, NO}, {C(96), NO, NO}, {C(84), NO, NO},
      {K(110), CD(108), NO}, {CD(114), NO, NO}, {CD(120), NO, NO}, {CD(127), OH(110), K(120)}}},
    {{{K(110), HH(84), NO}, {S(40), NO, NO}, {HH(70), R(70), NO}, {S(44), NO, NO}, {S(118), HH(84), NO},
      {S(42), NO, NO}, {HH(70), K(96), NO}, {S(46), NO, NO}, {K(110), HH(84), NO}, {S(44), R(64), NO},
      {HH(70), S(48), NO}, {K(100), S(52), NO}, {SF(120), HH(84), NO}, {S(56), NO, NO}, {S(62), R(80), NO},
      {SF(127), OH(104), K(118)}}},
};
#undef K
#undef S
#undef SD
#undef SF
#undef T
#undef C
#undef CD
#undef HH
#undef OH
#undef R
#undef NO
void sa_fill(sa_groove *g, bool down)
{
    if (!down && g->fill_on) {
        g->fill_kind = (uint8_t)((g->fill_kind + 1) % FILLS);   /* (next time, the next fill) */
    }
    g->fill_held = down;
    if (!down) g->fill_on = 0;                     /* (let go: the groove again, at once) */
}
void sa_break(sa_groove *g, bool down)
{
    g->brk_held = down;
    if (down && !g->brk_on) {                      /* out at once: let go of what sounds */
        g->brk_on = true;
        g->brk_bars = 0;
        part_off(g, SA_PART_DRUMS);
        part_off(g, g->s.code[SA_L_BASS].part);
        msg(g, "BREAK");
    }
    if (!g->playing && !down) g->brk_on = false;   /* (stopped: no 1 to wait for) */
}
void sa_sweep(sa_groove *g, bool down)
{
    g->sweep_held = down;
    if (!down) g->sweep_man = 0.0f;                /* (let go: open at once) */
}
int sa_intro_bars(int i) { static const uint8_t B[SA_INTROS] = {0, 4, 8, 16}; return B[clampi(i, 0, SA_INTROS - 1)]; }
int sa_arc_bars(int i) { static const uint8_t B[SA_ARCS] = {0, 16, 32, 64}; return B[clampi(i, 0, SA_ARCS - 1)]; }
/* INTRO and ARC, on each bar line: INTRO, from PLAY: the kick first, the other drums at a quarter of it, BASS at half,
 * CHORD at three quarters, LEAD at its end, the filter opening over it (no drums in the groove: BASS first, CHORD and
 * ARP at half; no BASS either: CHORD and ARP first; only LEAD or SFX: those; never a silent start). ARC, after it, a
 * cycle: the groove for half, a break (drums and bass out) for a quarter, a build (the filter closing) for the last
 * quarter, a roll on its last half bar, and the drop on the next 1 */
static void arrange(sa_groove *g)
{
    int n = sa_intro_bars(g->s.intro), len = sa_arc_bars(g->s.arc), b = g->bar < 0 ? 0 : g->bar;
    g->arr_out = 0;
    g->arr_brk = g->arr_fill = g->arr_wob = g->arr_wash = false;
    g->arr_sw0 = g->arr_sw1 = 0.0f;
    if (g->freeze) return;                         /* (Overfall FM) FREEZE: everything in, no ARC */
    if (n == 0) {                                  /* no INTRO: the LEAD in after one pattern (the progression once
                                                    * round, 4..8 bars) */
        const sa_harm *h = &g->s.harm;
        int bars = h->bars >= 4 ? 4 : h->bars >= 2 ? 2 : 1;
        int w = clampi((h->prog == SA_PROG_MY ? clampi(h->myn, 1, 8) : PROG[clampi(h->prog, 0, SA_PROGS - 1)].n) * bars, 4, 8);
        if (b < w) g->arr_out |= (uint16_t)(1u << SA_L_LEAD);
        else if (b == w && g->s.code[SA_L_LEAD].type == SA_T_SYNTH && g->s.code[SA_L_LEAD].pat != SA_PAT_OFF)
            msg(g, "LEAD IN");
    }
    if (b < n) {
        uint8_t tk = sa_tracks_of(&g->s);          /* (bits: DRUMS BASS CHORD LEAD ARP SFX) */
        bool dr = tk & 0x01u, ba = tk & 0x02u, ch = tk & 0x14u;
        for (int l = 0; l < SA_LAYERS; ++l) {
            int at = !dr ? (l == SA_L_BASS ? 0 : l == SA_L_CHORD || l == SA_L_ARP ? (ba ? n / 2 : 0) : ba || ch ? n : 0) :
                     l == SA_L_DRUM0 + SA_DR_KICK ? 0 : l >= SA_L_DRUM0 && l < SA_L_ARP ? n / 4 : l == SA_L_BASS ? n / 2 :
                     l == SA_L_CHORD || l == SA_L_ARP ? 3 * n / 4 : n;
            if (b < at) g->arr_out |= (uint16_t)(1u << l);
        }
        g->arr_sw0 = 0.8f * (1.0f - (float)b / (float)n);
        g->arr_sw1 = 0.8f * (1.0f - (float)(b + 1) / (float)n);
    } else if (len) {
        int p = (b - n) % len, q = len / 4;
        if (p >= len / 2 && p < 3 * q) g->arr_brk = true;
        if (p >= 3 * q) {
            g->arr_sw0 = 0.7f * (float)(p - 3 * q) / (float)q;
            g->arr_sw1 = 0.7f * (float)(p - 3 * q + 1) / (float)q;
        }
        if (p == len - 1) g->arr_fill = true;
        if (p >= 3 * q + q / 2 && p < len - 1) g->arr_wob = true;   /* (0.8.49) the build's second half: WOBBLE */
        if (p == len - 1) g->arr_wash = true;      /* its last bar (Overfall FM: no WASH on it any more, sa_fw.c) */
    }
}
/* a drum note of a fill: the snare's and the clap's as their rows play them (their INSTR), the others as written */
static void fill_hit(sa_groove *g, const fhit *h, uint32_t len)
{
    int n = h->n;
    if (!n) return;
    if (n == 38 && g->s.code[SA_L_DRUM0 + SA_DR_SNARE].type == SA_T_DRUM) n = sa_dv_gm(g->s.code[SA_L_DRUM0 + SA_DR_SNARE].sound);
    float sixteenth = tick_frames(g) * (float)SA_TPS;
    if (h->f == 2 && g->npend < SA_PEND) {         /* a flam: the soft one first, then this a moment later */
        SA_FAR(note)(g, SA_PART_DRUMS, n, h->v / 3, len);
        g->pend[g->npend].at = g->clock + (uint32_t)(g->sr * 0.022f);
        g->pend[g->npend].part = SA_PART_DRUMS;
        g->pend[g->npend].note = (uint8_t)n;
        g->pend[g->npend].vel = h->v;
        g->pend[g->npend].layer = SA_L_DRUM0;
        g->pend[g->npend].len = len;
        g->npend++;
        return;
    }
    SA_FAR(note)(g, SA_PART_DRUMS, n, h->v, len);
    if (h->f == 1 && g->npend < SA_PEND) {         /* a 32nd: the second one half a sixteenth later */
        g->pend[g->npend].at = g->clock + (uint32_t)(sixteenth * 0.5f);
        g->pend[g->npend].part = SA_PART_DRUMS;
        g->pend[g->npend].note = (uint8_t)n;
        g->pend[g->npend].vel = (uint8_t)(h->v > 12 ? h->v - 12 : h->v);
        g->pend[g->npend].layer = SA_L_DRUM0;
        g->pend[g->npend].len = len;
        g->npend++;
    }
}
static void fill_tick(sa_groove *g, int s)
{
    const fprog *p = &FILL_PROG[g->fill_kind % FILLS];
    uint32_t len = (uint32_t)(g->sr * 0.25f);
    for (int k = 0; k < 3; ++k) fill_hit(g, &p->h[s & 15][k], len);
}

/* (Overfall FM) where the band is in bars, between ticks too (a tick is a 96th of a bar: Siren Space's fast turns, an
 * eighth of a bar, went round in twelve jumps of 30 degrees) */
int sa_lfo_to(const sa_settings *s, int part)
{
    int k = sa_lfo_slot(part), to = k < 0 ? SA_LF_OFF : s->lfo[k].to;
    return to >= SA_LFS || (to == SA_LF_PITCH && sa_role(s, part) == SA_RO_ARP) ? SA_LF_OFF : to;
}
float sa_lfo_at(int rate, float bars, float wholes)
{
    static const uint8_t N[SA_LFRS] = {0, 0, 0, 2, 4, 8, 12, 16};
    rate = clampi(rate, 0, SA_LFRS - 1);
    return rate < 3 ? bars * (rate == 0 ? 0.25f : rate == 1 ? 0.5f : 1.0f) : wholes * (float)N[rate];
}
float sa_lfo_val(int shape, float at, int part)
{
    int n = (int)at;
    float x = at - (float)n, y;
    switch (shape) {
    case SA_LFS_TRI: return x < 0.25f ? 4.0f * x : x < 0.75f ? 2.0f - 4.0f * x : 4.0f * x - 4.0f;
    case SA_LFS_UP: return 2.0f * x - 1.0f;
    case SA_LFS_DOWN: return 1.0f - 2.0f * x;
    case SA_LFS_SQUARE: return x < 0.5f ? 1.0f : -1.0f;
    case SA_LFS_RANDOM: {                          /* (one a turn, the same ones each time a bar is played) */
        uint32_t h = ((uint32_t)n + 1u) * 2654435761u ^ ((uint32_t)part + 1u) * 0x9E3779B1u;
        h = (h ^ (h >> 15)) * 0x85EBCA6Bu;
        return (float)((h >> 16) & 0xFFFFu) / 32767.5f - 1.0f;
    }
    default:                                       /* SINE */
        y = x < 0.5f ? 16.0f * x * (0.5f - x) : -16.0f * (x - 0.5f) * (1.0f - x);
        return 0.225f * (y * (y < 0.0f ? -y : y) - y) + y;
    }
}
float sa_bar_pos(const sa_groove *g)
{
    if (!g->playing || g->bar < 0) return 0.0f;
    int tpb = g->tpb > 0 ? g->tpb : SA_TPB;
    float f = 0.0f, tf = tick_frames(g);
    if (!g->ext && tf > 0.0f) {
        f = 1.0f - g->wait / tf;
        f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    }
    return (float)g->bar + ((float)(g->tick < 0 ? 0 : g->tick) + f) / (float)tpb;
}
static void rec_bar_line(sa_groove *g);
static void do_tick(sa_groove *g)
{
    uint32_t (*now)(void) = g->now, tq = now ? now() : 0u, tr;   /* (Overfall FM) DIAG: where its time goes */
    if (++g->tick >= bar_ticks(g)) {
        g->tick = 0;
        g->bar++;
        if (g->on_bar) g->on_bar(g->sound_ctx);    /* (Overfall FM) the glue: the bar line, before its notes */
        bar_line(g);
        g->tpb = sa_meter_steps(g->s.meter) * SA_TPS;   /* (Overfall FM) a new time signature: from this bar (the
                                                         * groove dropped on the bar line has it) */
        rec_bar_line(g);
    }
    if (now) { tr = now(); g->t_line += tr - tq; tq = tr; }
    int t = g->tick;
    if (t % (2 * SA_TPS) == 0) {                   /* the pump's grids, on the sequencer's own 8ths (any tempo, MIDI clock in,
                                                    * from every bar line): each, on a beat (a group's start), between */
        bool beat = (METER[(unsigned)g->s.meter % SA_METERS].beats >> (t / SA_TPS)) & 1u;
        g->grid_clock[SA_PS_8THS - SA_PS_BEAT] = g->clock;
        g->grid_clock[beat ? 0 : SA_PS_OFF - SA_PS_BEAT] = g->clock;
    }
    while (g->bn_next < bar_ticks(g) && t + BN_SLICE / 2 >= g->bn_next) bar_slice(g);   /* (the next slice, ahead) */
    if (now) { tr = now(); g->t_slice += tr - tq; tq = tr; }
    if (g->rec_state == SA_REC_COUNT && g->rec_cnt != 1 && t % SA_TPS == 0 && ((sa_meter_beats(g->s.meter) >> (t / SA_TPS)) & 1u))
        emit(g, 1, SA_PART_DRUMS, sa_dv_gm(t ? SA_DV_RIM : SA_DV_CLAVE), t ? 90 : 120);   /* (the count-in: a click a
                                                                                          * beat, the 1 higher) */
    float tf = tick_frames(g);
    if (t == bar_ticks(g) / 2 && g->arr_fill && !g->fill_on && !g->s.dmute && sa_track_in(g, 0)) {   /* ARC: a roll on
                                                    * the last half bar (Overfall FM: only with the drums in; SCIFI's,
                                                    * none, rolled drums of their own) */
        g->fill_on = 1;
        g->fill_step = 8;
        g->fill_kind = FILL_ROLL;
    }
    if (t % 24 == 0 && g->fill_held && !g->fill_on) {   /* the fill: from the beat after ENV went down, at that beat
                                                      * of its bar (it peaks on the bar's end) */
        g->fill_on = 1;
        g->fill_step = (uint8_t)(t / SA_TPS);
        msg(g, FILL_NAMES[g->fill_kind % FILLS]);
    }
    if (g->fill_on && t % SA_TPS == 0 && !g->brk_on) {
        fill_tick(g, g->fill_step);
        g->fill_step = (uint8_t)(g->fill_step + 1);
        if (g->fill_step >= 16) {                  /* held past a bar: round again, (0.8.43) with the next fill */
            g->fill_step = 0;
            if (g->fill_held && !g->arr_fill) {
                g->fill_kind = (uint8_t)((g->fill_kind + 1) % FILLS);
                msg(g, FILL_NAMES[g->fill_kind % FILLS]);
            }
        }
    }
    uint32_t delay0 = 0;
    if (t % 12 == 6 && g->s.feel)                  /* FEEL: the off sixteenths late */
        delay0 = (uint32_t)(tf * 6.0f * (float)g->s.feel / 100.0f * 0.66f);
    int many = 0;                                  /* (Overfall FM, CPU) this tick's notes: many (a full 1), the chords'
                                                    * a half later (2.9 ms: less than HUMANIZE), the drums, the bass,
                                                    * the lead on it; each half starts half of them */
    for (int i = g->bn_at; i < g->nbn && g->bn[i].tick <= t; ++i) many += g->bn[i].tick == t;
    while (g->bn_at < g->nbn && g->bn[g->bn_at].tick <= t) {
        const sa_bar_note *b = &g->bn[g->bn_at++];
        if (b->tick != t) continue;
        const sa_code *c = &g->s.code[b->layer];
        if (c->type == SA_T_NONE || g->s.live[b->layer].mute) continue;
        if (c->type == SA_T_DRUM && g->fill_on) continue;   /* (the fill plays in place of the drums) */
        bool hand = g->s.live[b->layer].hand;      /* (MANUAL: not ARC's break, not held out by INTRO or LIVE) */
        if ((g->brk_on || (g->arr_brk && !hand)) &&
            (c->type == SA_T_DRUM || (b->layer == SA_L_BASS && (g->brk_on || !SA_BHOLD(&g->s))))) continue;   /* BREAK: out
                                                    * (ARC's: a drone stays, SCIFI's) */
        if (!hand && (((g->arr_out | g->build_out) >> b->layer) & 1u)) continue;   /* INTRO, LIVE: not in yet */
        if (g->back_on && c->type == SA_T_DRUM && b->layer >= SA_L_DRUM0 &&
            g->back_bar * 4 + t / 24 < BACK_BEAT[(b->layer - SA_L_DRUM0) % SA_DROWS]) continue;   /* back one by one */
        if (g->solo && !((g->solo >> (c->type == SA_T_DRUM ? 3 : c->part)) & 1u)) continue;   /* SOLO: the others out */
        if (g->ed_solo && b->layer != g->ed_solo - 1) continue;   /* EDIT's SOLO: the drum edited alone */
        int part = c->type == SA_T_DRUM ? SA_PART_DRUMS : c->part;
        uint32_t len = c->type == SA_T_DRUM && b->dur <= 3 ? (uint32_t)(g->sr * (c->sound == SA_DV_CRASH ? 0.2f :
                                                                  c->sound == SA_DV_OPEN ? 0.4f : 0.3f))
                                            : (uint32_t)((float)b->dur * tf);
        int vel = b->vel;
        if (vel < 1) continue;                     /* (a track deleted mid-bar: the rest of its notes zeroed) */
        /* (Overfall FM) the track's FEEL: SWING its off sixteenths later still; GROOVE over the middle laid back (up to
         * 20 ms), under it the beats leaning on (accented); HUMANIZE each note a little late and softer or harder */
        uint32_t delay = delay0;
        {
            const int8_t *fl = g->s.fl[part % SA_PARTS];
            if (t % 12 == 6 && fl[SA_FL_SWING])
                delay += (uint32_t)(tf * 6.0f * (float)fl[SA_FL_SWING] / 100.0f * 0.4f);
            if (fl[SA_FL_GROOVE] > 0)
                delay += (uint32_t)(g->sr * 0.02f * (float)fl[SA_FL_GROOVE] / 50.0f);
            else if (fl[SA_FL_GROOVE] < 0 && t % 24 == 0)
                vel = clampi(vel + (-fl[SA_FL_GROOVE]) * 20 / 50, 1, 127);
            if (fl[SA_FL_HUMANIZE]) {
                static uint32_t hr = 0x2545F491u;
                hr = hr * 1664525u + 1013904223u;
                delay += (uint32_t)((float)(hr >> 24) / 255.0f * g->sr * 0.012f * (float)fl[SA_FL_HUMANIZE] / 100.0f);
                vel = clampi(vel + ((int)((hr >> 16) & 31u) - 16) * fl[SA_FL_HUMANIZE] / 100, 1, 127);
            }
        }
        if (delay == 0 && many > 6 && (b->layer == SA_L_CHORD || b->layer >= SA_L_ARP)) delay = 128u;
        g->hits[b->layer] |= (uint16_t)(1u << (t / SA_TPS));
        if (c->type == SA_T_SYNTH) {
            int q = g->roll_n & 63, d2 = (b->dur + 1) / 2;
            g->roll[q].layer = b->layer; g->roll[q].note = b->note; g->roll[q].tick = (uint8_t)t;
            g->roll[q].d2 = (uint8_t)(d2 < 1 ? 1 : d2 > 255 ? 255 : d2);
            g->roll_n++;
        }
        if (delay == 0 || g->npend >= SA_PEND) {
            SA_FAR(pan_note)(g, b->layer);
            SA_FAR(note)(g, part, b->note, vel, len);
        } else {
            g->pend[g->npend].at = g->clock + delay;
            g->pend[g->npend].part = (uint8_t)part;
            g->pend[g->npend].note = b->note;
            g->pend[g->npend].vel = (uint8_t)vel;
            g->pend[g->npend].layer = b->layer;
            g->pend[g->npend].len = len;
            g->npend++;
        }
    }
    if (now) g->t_note += now() - tq;
}

/* the gain x dB down (0..40), without libm: e^(-x ln10/20), by its eighth (a short series) cubed in squares */
static inline __attribute__((always_inline)) float db_down(float x)
{
    float y = -x * 0.11512925f / 8.0f, r = 1.0f + y * (1.0f + y * (0.5f + y * (1.0f / 6.0f + y / 24.0f)));
    r *= r;
    r *= r;
    return r * r;
}

/* the pump (1.0.1, made audible): down on the kick in 6 ms, held there 30 ms, then back like a sidechain's release,
 * slowly at first and full again by RELEASE (70 % of a beat at 50); its depth in dB: HOME's PUMP 100 % and the layer's
 * DEPTH 100 %: -18 dB (50 %: -9 dB). It was a cut of the level itself (85 % at most) that came straight back: some
 * 3 dB on a pad at the usual settings, hardly heard */
SA_RAM static void pump_block(sa_groove *g)
{
    float beat = 60.0f / (float)clampi(g->s.bpm, 60, 200), master = (float)g->s.pump / 100.0f;
    for (int p = 0; p < SA_SYNTHS; ++p) {
        const sa_pumpl *pl = &g->s.pl[p];
        float d = 0.0f, t = -1.0f;
        if (g->playing && pl->on && pl->depth && g->s.pump) {
            if (pl->src != SA_PS_KICK) {          /* (a grid: every beat, every 8th, or the 8ths between the beats) */
                t = (float)(g->clock - g->grid_clock[(pl->src - SA_PS_BEAT) % 3]) / g->sr;
            } else if (g->kicked) {
                t = (float)(g->clock - g->kick_clock) / g->sr;
            }
        }
        if (t >= 0.0f) {
            float db = 18.0f * master * (float)pl->depth / 100.0f, back = (0.25f + (float)pl->rel * 0.009f) * beat, e = 0.0f;
            if (t < 0.006f) e = t / 0.006f;                       /* down */
            else if (t < 0.036f) e = 1.0f;                        /* held */
            else {
                float k = (t - 0.036f) / (back - 0.036f > 0.01f ? back - 0.036f : 0.01f);
                if (k < 1.0f) e = 1.0f - k * k;                   /* back: slow at first */
            }
            if (e > 0.0f) d = 1.0f - db_down(db * e);
        }
        g->duck[p] = (uint8_t)(d * 127.0f + 0.5f);
    }
}

SA_RAM void sa_process(sa_groove *g, int frames)
{
    fade_block(g, frames);
    if (g->sweep_held && g->sweep_man < 1.0f) {    /* SWEEP: closing over two bars */
        float bars2 = 2.0f * 4.0f * 60.0f / (float)clampi(g->s.bpm, 60, 200) * g->sr;
        g->sweep_man += (float)frames / bars2;
        if (g->sweep_man > 1.0f) g->sweep_man = 1.0f;
    }
    {   /* INTRO, ARC: their sweep over the bar; the deeper of the two */
        float a = g->playing ? g->arr_sw0 + (g->arr_sw1 - g->arr_sw0) * (float)(g->tick < 0 ? 0 : g->tick) / (float)bar_ticks(g)
                             : 0.0f;
        if (g->playing && (g->wobble || g->arr_wob)) {   /* WOBBLE (REC held, or ARC's build): a triangle on the eighths */
            float x = (float)((g->tick < 0 ? 0 : g->tick) % 12) / 12.0f, w = 0.65f * (x < 0.5f ? 2.0f * x : 2.0f - 2.0f * x);
            if (w > a) a = w;
        }
        if (g->playing && g->fill_on) {            /* a fill dips the filter towards its end, the 1 opens it */
            float f = 0.55f * (float)(g->tick < 0 ? 0 : g->tick) / (float)bar_ticks(g);
            if (f > a) a = f;
        }
        g->sweep = g->sweep_man > a ? g->sweep_man : a;
    }
    if (!g->playing) {
        for (int p = 0; p < SA_SYNTHS; ++p) { g->duck[p] = 0; g->gate_gain[p] = 1.0f; g->gate_off[p] = 0; }
        pan_block(g);
        return;
    }
    float tf = tick_frames(g);
    int left = frames, fired = 0;
    if (g->ext && g->ext_credit > 12) g->ext_credit = 1;   /* (MIDI clock in: half a beat behind, caught up at once) */
    while (left > 0) {
        if (g->wait <= 0.0f) {
            if (!g->ext) {
                SA_FAR(do_tick)(g);
                fired = 1;
                g->tick_n++;
                g->wait += tf;
            } else if (g->ext_credit > 0) {        /* MIDI clock in: a tick as each pulse comes, none before it */
                SA_FAR(do_tick)(g);
                fired = 1;
                g->tick_n++;
                g->ext_credit--;
                g->wait = g->ext_credit > 0 ? 0.0f : 32.0f;
            } else {
                g->wait = 32.0f;                   /* (waiting for the next: looked again in 32 frames) */
            }
        }
        int chunk = (int)g->wait + 1;
        if (chunk > left) chunk = left;
        if (chunk < 1) chunk = 1;
        g->clock += (uint32_t)chunk;
        g->wait -= (float)chunk;
        left -= chunk;
        for (int k = 0; k < g->npend;) {           /* the swung notes */
            if ((int32_t)(g->clock - g->pend[k].at) >= 0) {
                if (!g->s.live[g->pend[k].layer].mute) {
                    pan_note(g, g->pend[k].layer);
                    note(g, g->pend[k].part, g->pend[k].note, g->pend[k].vel, g->pend[k].len);
                }
                { int z = --g->npend;   /* (field by field: no memcpy, the flash's) */ g->pend[k].at = g->pend[z].at; g->pend[k].part = g->pend[z].part; g->pend[k].note = g->pend[z].note; g->pend[k].vel = g->pend[z].vel; g->pend[k].layer = g->pend[z].layer; g->pend[k].len = g->pend[z].len; }
            } else {
                ++k;
            }
        }
        for (int k = 0; k < g->nheld;) {           /* the note-offs */
            if ((int32_t)(g->clock - g->held[k].off) >= 0) note_off_now(g, k);
            else ++k;
        }
    }
    if (fired) g->pre_wait = 4;                    /* (Overfall FM) the 1 ahead: a piece a half, none in a tick's */
    else if (g->pre_wait) g->pre_wait--;
    else if (g->tick >= 0 && g->bn_next >= bar_ticks(g) &&
             (g->pre_st < PRE_DONE || (g->pre_st == PRE_DONE && g->tick == bar_ticks(g) - 1))) {
        pre_step(g);
        g->pre_wait = 4;
    }
    pump_block(g);
    gate_block(g, frames);
    pan_block(g);
}

/* (Overfall FM) MIDI IN: a note on a layer's part as it comes (no SNAP; on the drums its General MIDI number), vel 0 off */
void sa_midi_play(sa_groove *g, int layer, int note, int vel)
{
    if (layer < 0 || layer >= SA_LAYERS || note < 0 || note > 127) return;
    const sa_code *c = &g->s.code[layer];
    int part = c->type == SA_T_DRUM ? SA_PART_DRUMS : c->type == SA_T_SYNTH ? (int)c->part : -1;
    if (part >= 0) emit_by(g, vel > 0, part, note, vel, 1);
}

void sa_key_drum(sa_groove *g, int k, int dv, bool down) { sa_key(g, k, -1 - clampi(dv, 0, SA_DVS - 1), down, -2); }

void sa_key(sa_groove *g, int k, int note_in, bool down, int layer)
{
    if (k < 0 || k >= 27) return;
    if (down) {
        if (g->key_note[k] >= 0) emit(g, 0, g->key_part[k], g->key_note[k], 0);
        int part = -1, n = note_in, vel = 104;
        if (layer == -2) {                         /* (sa_key_drum: a drum voice, note -1 - dv) */
            part = SA_PART_DRUMS;
            n = sa_dv_gm(-1 - note_in);
        } else if (layer >= 0 && layer < SA_LAYERS && g->s.code[layer].type == SA_T_DRUM) {
            part = SA_PART_DRUMS;
            n = sa_dv_gm(g->s.code[layer].sound);
        } else {
            if (layer >= 0 && layer < SA_LAYERS && g->s.code[layer].type == SA_T_SYNTH)
                part = g->s.code[layer].part;      /* the open layer's part */
            if (part < 0)                          /* no synth layer open: the first synth layer's */
                for (int l = 0; l < SA_LAYERS && part < 0; ++l)
                    if (g->s.code[l].type == SA_T_SYNTH) part = g->s.code[l].part;
            if (part < 0) return;
            n = g->snap ? sa_snap(&g->s.harm, note_in) : note_in;   /* (SNAP OFF: the key as pressed) */
        }
        g->keys |= 1u << k;
        g->key_note[k] = n;
        g->key_part[k] = part;
        emit_by(g, 1, part, n, vel, 1);
    } else {
        g->keys &= ~(1u << k);
        if (g->key_note[k] >= 0)
            emit(g, 0, g->key_part[k], g->key_note[k], 0);
        g->key_note[k] = -1;
        g->key_part[k] = -1;
    }
}

/* (Overfall FM) a key on a track in MODE CHORD: the chord now from it up (it its lowest note), as REC records it; a key
 * not in the chord: nothing. Else (and its release) as sa_key */
void sa_key_chord(sa_groove *g, int k, int note, bool down, int layer)
{
    if (k < 0 || k >= 27) return;
    if (!down) {
        for (int j = 0; j < 2; ++j)
            if (g->key_cx[k][j] >= 0 && g->key_part[k] >= 0) emit(g, 0, g->key_part[k], g->key_cx[k][j], 0);
        g->key_cx[k][0] = g->key_cx[k][1] = -1;
        sa_key(g, k, note, false, layer);
        return;
    }
    if (layer < 0 || layer >= SA_LAYERS || !sa_chordy(&g->s, &g->s.code[layer])) { sa_key(g, k, note, true, layer); return; }
    int inv = sa_chord_inv(g, note);
    if (inv < 0) return;
    sa_key(g, k, note, true, layer);
    int part = g->key_part[k], prev = g->key_note[k];
    if (part < 0 || prev < 0) return;
    for (int j = 1; j < 3; ++j) {                  /* (the chord's next tones above it, in turn) */
        int pc = g->chord_pc[(inv + j) % 3], nn = prev + (pc - prev % 12 + 12) % 12;
        if (nn == prev) nn += 12;
        if (nn > 127) break;
        emit_by(g, 1, part, nn, 96, 1);
        g->key_cx[k][j - 1] = (int16_t)nn;
        prev = nn;
    }
}

/* (Overfall FM) MODE NOTE: keys together on a step: the chord they make, fixed (its root, its type: the nearest of the
 * eight); MODE NOTE set (the step's chord its own, not the progression's) */
static void sa_free_chord(sa_groove *g, sa_code *c, int st, const int *notes, int n, const sa_harm *h)
{
    int root = notes[0], t = sa_chord_guess(notes, n, &root);
    c->chord |= (uint16_t)(1u << st);
    c->sn[st] = (int8_t)clampi(root - h->key, 3, 127);
    sa_ft_set(c, st, t);
    c->cmode = SA_CM_NOTE;
    (void)g;
}
void sa_step_chord(sa_groove *g, int l, int st, const int *notes, int n)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15 || n < 1) return;
    sa_code *c = &g->ed[l];
    if (!sa_chord_can(&g->s, c) || sa_chordy(&g->s, c)) return;
    if (n < 2) { sa_step_press(g, l, st, notes[0], false); return; }
    sa_own_make(g, c);
    c->pat = 0;
    sa_free_chord(g, c, st, notes, n, &g->ed_harm);
    c->sl[st] = 1;
}

/* (Overfall FM) EDIT's MODE: NOTE or CHORD, every step turned over (a note: the chord there, from it if it is one of
 * the chord's tones; a chord: its lowest note), none lost */
void sa_chord_mode(sa_groove *g, int l, bool chord)
{
    if (l < 0 || l >= SA_LAYERS) return;
    sa_code *c = &g->ed[l];
    if (!sa_chord_can(&g->s, c) || sa_chordy(&g->s, c) == chord) return;
    sa_own_make(g, c);
    c->pat = 0;
    for (int st = 0; st < 16; ++st) {
        uint16_t b = (uint16_t)(1u << st);
        if (chord && c->sn[st] != SA_NO_NOTE && !SA_IS_REL(c->sn[st]) && c->sn[st] > 2) {   /* (a note, or its own
                                                    * chord: the progression's from its root) */
            int inv = sa_chord_inv(g, g->ed_harm.key + c->sn[st]);
            c->chord |= b;
            c->sn[st] = inv > 0 ? (int8_t)inv : SA_NO_NOTE;
        } else if (!chord && (c->chord & b)) {
            int nn = tone_note(g, sa_step_inv(c, st), c->own ? c->ooct : 4);
            c->chord &= (uint16_t)~b;
            c->sn[st] = (int8_t)clampi(nn - g->ed_harm.key, -127, 127);
        }
    }
    c->cmode = chord ? SA_CM_CHORD : SA_CM_NOTE;
}

/* ---- (Overfall FM) the composer: Overfall's (of_comp.h gen_bass, gen_chords, gen_lead_motif, gen_drums), a bar long,
 * steered by the track's FEEL. It writes the edit copy (SEQ drops it), as an own pattern of chord-relative steps: it
 * follows the chords as they change. The same seed writes the same part ---- */
static float fl01(const sa_settings *s, int part, int f) { return (float)(s->fl[part % SA_PARTS][f] + 50) * 0.01f; }
static float rf(uint32_t *r) { return (float)(rnd_next(r) >> 8) * (1.0f / 16777216.0f); }
static void own_clear(sa_code *c, int oct)
{
    c->own = 1;
    c->pat = 0;
    c->hits = c->acc = c->chord = 0;
    c->ooct = (uint8_t)oct;
    for (int i = 0; i < 16; ++i) { c->sn[i] = SA_NO_NOTE; c->sl[i] = 1; }
    for (int i = 0; i < SA_MODS; ++i) c->mod[i].type = SA_M_OFF;
}
static void own_note(sa_code *c, int st, int k, int len, bool acc)
{
    c->sn[st] = (int8_t)(SA_REL0 + clampi(k, -20, 20));
    c->sl[st] = (uint8_t)clampi(len, 1, 16);
    if (acc) c->acc |= (uint16_t)(1u << st);
}

/* (Overfall FM) a style's BASS LINE (Overfall's gen_bass_style, a bar): the tones in steps of the scale from the chord's
 * root (4 the fifth, 7 the octave), the lengths in sixteenths; false: AUTO, or not 4/4 */
static bool comp_bass_style(sa_code *c, const sa_settings *s, uint32_t *r)
{
    int bs = (int)SA_BASS_OF(s);
    float e = fl01(s, c->part, SA_FL_ENERGY), cx = fl01(s, c->part, SA_FL_COMPLEX);
    if (!bs || s->meter != SA_MT_44) return false;
    own_clear(c, 2);
    switch (bs) {
    case SA_BS_OFFBEAT: for (int st = 2; st < 16; st += 4) own_note(c, st, st == 14 && rf(r) < cx * 0.6f ? 7 : 0, 2, true); break;
    case SA_BS_OCTAVE: for (int st = 0; st < 16; st += 2) own_note(c, st, st % 4 == 2 ? 7 : 0, 1, st % 4 == 0); break;
    case SA_BS_ROLL: for (int st = 0; st < 16; ++st) if (st % 4) own_note(c, st, 0, 1, st % 4 == 2); break;
    case SA_BS_TUMBAO:                             /* the anticipated bass: the fifth on the and of two, the root on four */
        own_note(c, 6, 4, 6, true);
        own_note(c, 12, 0, 4, false);
        if (rf(r) < cx * 0.4f) own_note(c, 0, 0, 2, false);
        break;
    case SA_BS_SUSTAIN:
        own_note(c, 0, 0, rf(r) < cx * 0.4f ? 12 : 16, true);
        if (c->sl[0] == 12) own_note(c, 12, 4, 4, false);
        break;
    case SA_BS_OOMPAH:                             /* the tuba: the root on one, the fifth below on three, a pickup */
        own_note(c, 0, 0, 2, true);
        own_note(c, 8, -3, 2, false);
        if (rf(r) < cx * 0.6f) own_note(c, 12, 7, 1, false);
        break;
    case SA_BS_BOSSA:                              /* root, the fifth on the and of two, the fifth, the root */
        own_note(c, 0, 0, 3, true);
        own_note(c, 6, 4, 1, false);
        own_note(c, 8, 4, 3, false);
        own_note(c, 14, 0, 1, false);
        break;
    case SA_BS_WALK:                               /* quarters: the root, a step, the fifth, a step towards the next */
        own_note(c, 0, 0, 4, true);
        own_note(c, 4, 1 + rnd(r, 2), 4, false);
        own_note(c, 8, 4, 4, false);
        own_note(c, 12, rnd(r, 2) ? 5 : -1, 4, false);
        break;
    case SA_BS_RIFF: {                             /* NU-METAL: on the riff, an octave down; calm: held */
        static const char *const RIFF[6] = {"X..x..x.X..x.x..", "X.xx.xx.X.xx.x.x", "X...x.x.X...x.xx",
                                            "X..X..X.x.x.X...", "Xxx.Xxx.Xx.xX...", "X.x.x..xX.x.x..x"};
        if (e < 0.5f) { own_note(c, 0, -7, 8, true); own_note(c, 8, -7, 8, false); break; }
        const char *R = RIFF[rnd(r, 6)];
        for (int st = 0; st < 16; ++st) {
            if (R[st] == '.') continue;
            int nx = st + 1;
            while (nx < 16 && R[nx] == '.') nx++;
            own_note(c, st, -7, R[st] == 'X' ? nx - st : 1, R[st] == 'X');
        }
        break;
    }
    case SA_BS_808: {                              /* TRAP (Overfall's, 4 Dec): the 808 on the kick, each note to the next
                                                    * kick, now and then an octave up (more with COMPLEX); no kick: 1, 11 */
        const sa_code *kc = &s->code[SA_L_DRUM0 + SA_DR_KICK];
        uint16_t kh = kc->type == SA_T_DRUM && kc->own ? kc->hits : 0;
        if (!kh) kh = (uint16_t)(1u | 1u << 10);
        for (int st = 0, first = 1; st < 16; ++st) {
            if (!((kh >> st) & 1u)) continue;
            int nx = st + 1;
            while (nx < 16 && !((kh >> nx) & 1u)) nx++;
            own_note(c, st, !first && rf(r) < 0.15f + cx * 0.45f ? 7 : 0, nx - st, first);
            first = 0;
        }
        break;
    }
    default: return false;
    }
    return true;
}

static void comp_bass(sa_code *c, const sa_settings *s, uint32_t *r)
{
    if (comp_bass_style(c, s, r)) return;          /* (Overfall FM) the style's BASS LINE */
    float e = fl01(s, c->part, SA_FL_ENERGY), dn = fl01(s, c->part, SA_FL_DENSITY), cx = fl01(s, c->part, SA_FL_COMPLEX);
    static const int8_t T[5][8] = {{0, 8, -1}, {0, 3, 6, 8, 11, 14, -1}, {0, 2, 6, 10, 14, -1}, {0, 4, 7, 8, 12, 15, -1},
                                   {0, 6, 10, -1}};
    int pick = (int)(rnd_next(r) >> 9) % 2;
    int t = e < 0.35f ? (dn < 0.4f ? 0 : 4) : e < 0.65f ? 1 + pick * 2 : 2 + pick;
    own_clear(c, 2);
    int n = 0;
    while (n < 8 && T[t][n] >= 0) n++;
    for (int i = 0; i < n; ++i) {
        int st = T[t][i], next = i + 1 < n ? T[t][i + 1] : 16, k = 0;
        if (i > 0 && rf(r) < cx * 0.5f) k = rnd(r, 2) ? 4 : 7;   /* the fifth or the octave */
        int len = (int)((float)(next - st) * (0.55f + 0.4f * (1.0f - e)) + 0.5f);
        own_note(c, st, k, len, st % 4 == 0 && e > 0.4f);
    }
    if (dn > 0.6f)
        for (int st = 1; st < 16; st += 2)
            if (c->sn[st] == SA_NO_NOTE && rf(r) < dn - 0.6f) own_note(c, st, 0, 1, false);
}

/* (Overfall FM) a style's held chords (SA_CHELD): a bar, or two halves (DENSITY up: more often) */
static void comp_held(sa_code *c, const sa_settings *s, uint32_t *r)
{
    int n = sa_meter_steps(s->meter), h = 8;
    if (n > 16) n = 16;
    if (s->meter != SA_MT_44) {                    /* (another time: the second on the group nearest the middle) */
        uint32_t beats = sa_meter_beats(s->meter);
        h = 0;
        for (int i = 1; i < n; ++i)
            if ((beats >> i) & 1u && (!h || 2 * i <= n)) h = i;
    }
    own_clear(c, 4);
    c->chord = c->acc = 1u;
    c->sl[0] = (uint8_t)n;
    if (h && rf(r) < fl01(s, c->part, SA_FL_DENSITY)) {
        c->chord |= (uint16_t)(1u << h);
        c->sl[0] = (uint8_t)h;
        c->sl[h] = (uint8_t)(n - h);
    }
}

static void comp_chords(sa_code *c, const sa_settings *s, uint32_t *r)
{
    float e = fl01(s, c->part, SA_FL_ENERGY), dn = fl01(s, c->part, SA_FL_DENSITY);
    static const int8_t T[5][8] = {{0, -1}, {0, 8, -1}, {2, 6, 10, 14, -1}, {0, 3, 6, 8, 11, 14, -1}, {0, 6, 8, 14, -1}};
    static const uint8_t LEN[5] = {16, 6, 2, 2, 3};
    int sd = (int)((rnd_next(r) >> 8) % 4u);
    int t = dn < 0.3f ? 0 : e > 0.6f ? 2 + sd % 2 : 1 + sd;
    if (t > 4) t = 4;
    own_clear(c, 4);
    for (int i = 0; i < 8 && T[t][i] >= 0; ++i) {
        int st = T[t][i];
        c->chord |= (uint16_t)(1u << st);
        c->sl[st] = LEN[t];
        if (st % 8 == 0 && e > 0.5f) c->acc |= (uint16_t)(1u << st);
    }
}

static void comp_lead(sa_code *c, const sa_settings *s, uint32_t *r)
{
    float dn = fl01(s, c->part, SA_FL_DENSITY), e = fl01(s, c->part, SA_FL_ENERGY), mo = fl01(s, c->part, SA_FL_MOOD);
    float cx = fl01(s, c->part, SA_FL_COMPLEX);
    own_clear(c, mo > 0.7f ? 5 : 4);               /* (MOOD up: brighter, an octave higher) */
    int pos = 2 + rnd(r, 3), last = -1;            /* (a scale step from the chord's root) */
    for (int st = 0; st < 16; ++st) {
        float p = st % 4 == 0 ? 0.55f : st % 2 == 0 ? 0.35f : 0.12f * (0.5f + cx);
        p *= 0.5f + dn;
        if (st >= 12) p *= 0.4f;                   /* (it breathes at the bar's end) */
        if (rf(r) >= p) continue;
        int step = rnd(r, 5) - 2;
        if (step == 0) step = rnd(r, 2) ? 1 : -1;
        pos += step;
        if (pos < -2) pos = 0;
        if (pos > 9) pos = 7;
        if (st % 4 == 0 && pos % 2) pos += pos > 4 ? -1 : 1;   /* (on a beat: a chord tone, the root, third or fifth) */
        if (last >= 0 && last < 16) c->sl[last] = (uint8_t)clampi(st - last, 1, 16);
        own_note(c, st, mo < 0.3f && pos > 4 ? pos - 7 : pos, 2, st % 4 == 0 && e > 0.5f);
        last = st;
    }
    if (last >= 0 && last < 16) c->sl[last] = (uint8_t)clampi(16 - last, 1, 16);
    if (last < 0) own_note(c, 0, 0, 8, true);      /* (never silent) */
}

/* (Overfall FM, Overfall's roles) PAD: long chords underneath, a bar (DENSITY up: two halves) */
static void comp_pad(sa_code *c, const sa_settings *s, uint32_t *r)
{
    float dn = fl01(s, c->part, SA_FL_DENSITY);
    own_clear(c, 3);                               /* ((Overfall FM) an octave lower: under the chords, warm, and
                                                    * computed at half rate (sa_ofsynth.c) with nothing lost) */
    if (dn > 0.65f && rnd(r, 2)) { c->chord = 1u | 1u << 8; c->sl[0] = c->sl[8] = 8; }
    else { c->chord = 1u; c->sl[0] = 16; }
    c->acc = 1u;
}
/* PLUCK: a short figure on top, a melody's notes plucked (a sixteenth each, an octave up) */
static void comp_pluck(sa_code *c, const sa_settings *s, uint32_t *r)
{
    comp_lead(c, s, r);
    c->ooct = (uint8_t)(c->ooct < 6 ? c->ooct + 1 : 6);
    for (int st = 0; st < 16; ++st) if (c->sn[st] != SA_NO_NOTE) c->sl[st] = 1;
}
/* (Overfall FM) ARP: the bar's chord held for the arpeggiator, its mode and rate by ENERGY and DENSITY */
static void comp_arp(sa_code *c, const sa_settings *s, uint32_t *r)
{
    float e = fl01(s, c->part, SA_FL_ENERGY), dn = fl01(s, c->part, SA_FL_DENSITY);
    static const uint8_t MODE[6] = {SA_AR_UP, SA_AR_UPDOWN, SA_AR_DOWN, SA_AR_CONVERGE, SA_AR_RANDOM, SA_AR_PINKY};
    own_clear(c, 4);
    if (dn < 0.6f || rnd(r, 2)) { c->chord = 1u; c->sl[0] = 16; }
    else { c->chord = 1u | 1u << 8; c->sl[0] = c->sl[8] = 8; }
    c->acc = 1u;
    c->amode = MODE[rnd(r, 6)];
    c->arate = (uint8_t)(e > 0.7f ? SA_RATE_16 : e < 0.3f ? SA_RATE_8 : rnd(r, 3) ? SA_RATE_16 : SA_RATE_8T);
    c->arange = (uint8_t)(1 + rnd(r, 2) + (e > 0.6f));
    c->agate = (uint8_t)(40 + rnd(r, 4) * 10);
}
/* (Overfall FM) SFX: a sound now and then, on the 1 every two or four bars (DENSITY up: more often) */
static void comp_sfx(sa_code *c, const sa_settings *s, uint32_t *r)
{
    float dn = fl01(s, c->part, SA_FL_DENSITY), mo = fl01(s, c->part, SA_FL_MOOD);
    own_clear(c, mo > 0.6f ? 5 : 4);
    own_note(c, 0, rnd(r, 3) * 2, 16, true);
    if (dn > 0.7f) own_note(c, 8 + rnd(r, 2) * 2, 4, 6, false);
    c->mod[0].type = SA_M_SLOW;
    c->mod[0].val = (uint8_t)(dn > 0.45f ? 2 : 4);
}

/* (the time signature: the composer writes the bar's first sixteenths, at most 16 (a longer bar runs on into the
 * part's start); its groups where the beats fall) */
static int comp_n(const sa_settings *s) { int n = sa_meter_steps(s->meter); return n > 16 ? 16 : n; }
static uint16_t comp_mask(const sa_settings *s) { return (uint16_t)((1u << comp_n(s)) - 1u); }
static void comp_cut(sa_code *c, const sa_settings *s)   /* (nothing past the bar's end) */
{
    int n = comp_n(s);
    for (int i = n; i < 16; ++i) { c->sn[i] = SA_NO_NOTE; c->sl[i] = 1; }
    c->hits &= comp_mask(s);
    c->acc &= comp_mask(s);
    c->chord &= comp_mask(s);
    for (int i = 0; i < n; ++i)                    /* (a note held past the bar's end: to it) */
        if (c->sl[i] > n - i) c->sl[i] = (uint8_t)(n - i);
}

static void drum_row(sa_code *dst, const sa_code *was, int row, uint16_t hits, uint16_t acc)
{
    sa_code *c = &dst[SA_L_DRUM0 + row];
    if (c->type != SA_T_DRUM) {
        *c = was[SA_L_DRUM0 + row];
        c->type = SA_T_DRUM;
        c->part = SA_PART_DRUMS;
        c->sound = ROW_DEF[row];                   /* (Overfall FM: the row's own, as a new row's; the first in its list
                                                    * made a new PERC row a cowbell) */
    }
    if (row == SA_DR_PERC && c->sound == SA_DV_COWBELL) {   /* (Overfall FM) a cowbell once or twice a pattern, never a
                                                    * shaker's sixteenths: its first hit, and one half a bar on or more */
        uint16_t keep = 0;
        int first = -1;
        for (int st = 0; st < 16; ++st)
            if (hits >> st & 1u) {
                if (first < 0) { first = st; keep = (uint16_t)(1u << st); }
                else if (st - first >= 8) { keep |= (uint16_t)(1u << st); break; }
            }
        hits = keep;
    }
    own_clear(c, 0);
    c->hits = hits;
    c->acc = (uint16_t)(acc & hits);
    if (!hits) { c->pat = SA_PAT_OFF; c->own = 0; }   /* (nothing on it: the row OFF, still there to edit; Overfall FM) */
}

/* (Overfall FM) a style's BEAT in 4/4 (Overfall's gen_drums_style, a bar), on the rows: KICK SNARE CLAP HATS (closed,
 * open, the ride: one row) TOMS RIM PERC (a shaker, a bell, the pedal hat). Its fill is the fills' (ENV, ARC); false:
 * AUTO, or another time */
static bool comp_drums_style(sa_code *dst, const sa_code *was, const sa_settings *s, uint32_t *r)
{
    int ds = (int)SA_BEAT_OF(s);
    float e = fl01(s, SA_PART_DRUMS, SA_FL_ENERGY), dn = fl01(s, SA_PART_DRUMS, SA_FL_DENSITY),
          cx = fl01(s, SA_PART_DRUMS, SA_FL_COMPLEX);
    if (!ds || s->meter != SA_MT_44) return false;
    uint16_t k = 0, sn = 0, cl = 0, hh = 0, tm = 0, rm = 0, pc = 0, ka = 0, sa = 0, ha = 0, ca = 0;
    uint8_t roll[16] = {0};                        /* (TRAP) the hats' ROLLs */
#define B(st) ((uint16_t)(1u << (st)))
    /* the hats' figures: sixteenths, eighths, x.xx, the offbeats and a pickup */
    static const uint16_t HF[4] = {0xFFFFu, 0x5555u, 0xDDDDu, 0xCCCCu};
    /* a percussion voice: a shaker in sixteenths, rims on the "a"s, a rim and clap answer */
    switch (ds) {
    case SA_DS_FOUR: case SA_DS_DISCO: case SA_DS_SPARSE: {
        static const uint8_t XK[4] = {255, 14, 7, 15};
        k = 0x1111u;
        ka = k;
        int xk = rnd(r, 4);
        if (XK[xk] < 16 && ds != SA_DS_SPARSE) k |= B(XK[xk]);
        if (ds != SA_DS_SPARSE) {
            int bb = rnd(r, 4);                    /* clap, snare, both, the clap with a snare pickup */
            uint16_t back = B(4) | B(12);
            if (ds == SA_DS_DISCO || bb == 1) sn = back; else cl = back;
            if (bb == 2) { sn = back; cl = back; }
            if (bb == 3) sn |= B(15);
            sa = back;
        } else {
            for (int st = 6; st < 16; st += 8) if (rf(r) < 0.5f + cx * 0.4f) rm |= B(st);
        }
        hh = 0x4444u;                              /* the open hats on the offbeats */
        ha = hh;
        if (ds == SA_DS_DISCO || dn > 0.45f) hh |= HF[ds == SA_DS_DISCO ? (rnd(r, 2) ? 0 : 2) : rnd(r, 4)] & (uint16_t)~0x4444u;
        if (ds == SA_DS_SPARSE && dn > 0.3f) { for (int st = 1; st < 16; st += 2) if (rf(r) < dn) pc |= B(st); }
        else if (ds != SA_DS_SPARSE && dn > 0.3f) {
            int v = rnd(r, 4);
            if (v == 1) pc = 0xFFFFu;
            else if (v == 2) rm |= B(3) | B(11) | (rf(r) < 0.5f ? B(14) : 0);
            else if (v == 3) { rm |= B(7) | B(10); cl |= B(15); }
        }
        break;
    }
    case SA_DS_METAL: {                            /* NU-METAL: the kick on the riff, the snare on two and four (calm: three) */
        static const char *const RIFF[6] = {"X..x..x.X..x.x..", "X.xx.xx.X.xx.x.x", "X...x.x.X...x.xx",
                                            "X..X..X.x.x.X...", "Xxx.Xxx.Xx.xX...", "X.x.x..xX.x.x..x"};
        const char *R = RIFF[rnd(r, 6)];
        bool half = e < 0.4f;
        for (int st = 0; st < 16; ++st) if (R[st] == 'X' || (R[st] == 'x' && e > 0.6f)) { k |= B(st); if (R[st] == 'X') ka |= B(st); }
        sn = half ? B(8) : B(4) | B(12);
        sa = sn;
        int step = dn < 0.3f ? 4 : dn > 0.65f ? 1 : 2;
        for (int st = 0; st < 16; st += step) hh |= B(st);
        ha = 0x1111u;
        if (dn > 0.4f && !half) for (int st = 6; st < 16; st += 8) if (rf(r) < (dn - 0.3f) * 0.9f) sn |= B(st);
        if (dn > 0.75f && !half) k |= 0xF000u;
        break;
    }
    case SA_DS_BREAK: case SA_DS_DNB: {
        static const uint8_t K[6][3] = {{0, 10, 255}, {0, 7, 10}, {0, 3, 10}, {0, 2, 10}, {0, 8, 10}, {0, 6, 11}};
        static const uint8_t KD[4][3] = {{0, 10, 255}, {0, 10, 13}, {0, 3, 10}, {0, 6, 10}};
        const uint8_t *kk = ds == SA_DS_DNB ? KD[rnd(r, 4)] : K[rnd(r, 6)];
        for (int i = 0; i < 3; ++i) if (kk[i] < 16) k |= B(kk[i]);
        ka = k;
        sn = B(4) | B(12);
        sa = sn;
        hh = ds == SA_DS_DNB || dn > 0.6f ? 0xFFFFu : 0x5555u;
        ha = 0x4444u;
        static const uint8_t G[3][2] = {{7, 15}, {9, 14}, {3, 11}};
        const uint8_t *gg = G[rnd(r, 3)];
        for (int j = 0; j < 2; ++j) if (rf(r) < cx * 0.7f) sn |= B(gg[j]);
        if (dn > 0.3f) { int v = rnd(r, 4); if (v == 1) pc = 0xFFFFu; else if (v == 2) rm = B(3) | B(11); else if (v == 3) { rm = B(7) | B(10); cl = B(15); } }
        break;
    }
    case SA_DS_80S: {
        static const uint8_t K[4][3] = {{0, 8, 255}, {0, 6, 8}, {0, 8, 10}, {0, 3, 8}};
        const uint8_t *kk = K[rnd(r, 4)];
        for (int j = 0; j < 3; ++j) if (kk[j] < 16 && (j == 0 || kk[j] == 8 || e > 0.4f)) k |= B(kk[j]);
        ka = B(0) | B(8);
        sn = B(4) | B(12);
        sa = sn;
        hh = HF[dn < 0.3f ? 1 : dn > 0.65f ? 0 : rnd(r, 2) ? 1 : 2];
        ha = 0x5555u;
        if (dn > 0.55f) { int v = rnd(r, 4); if (v == 1) pc = 0xFFFFu; else if (v == 2) rm = B(3) | B(11); }
        if (dn > 0.75f) k |= B(10);
        break;
    }
    case SA_DS_LATIN:                              /* son clave 3-2 on the rim, a soft bombo, the bell, the shaker, the
                                                    * tumbao on the toms, bongos */
        rm = B(0) | B(3) | B(6) | B(10) | B(12);
        k = B(0) | B(10);
        pc = 0x1111u;
        hh = 0x5555u;
        ha = 0x4444u;
        tm = B(7) | B(14) | B(15);
        for (int st = 2; st < 16; st += 4) if (rf(r) < 0.5f + dn * 0.4f) cl |= B(st);
        break;
    case SA_DS_SWING:                              /* the ride, its skip beats, the hat's foot on 2 and 4, feathered kicks */
        hh = 0x1111u | (dn > 0.25f ? B(6) | B(14) : 0) | (dn > 0.7f ? B(2) | B(10) : 0);
        ha = B(4) | B(12);
        pc = B(4) | B(12);
        for (int st = 0; st < 16; st += 4) if (rf(r) < 0.3f + e * 0.5f) k |= B(st);
        for (int st = 2; st < 16; st += 4) if (rf(r) < dn * 0.6f) sn |= B(st);
        if (e > 0.6f && rf(r) < 0.3f) k |= B(14);
        break;
    case SA_DS_MARCH: {                            /* the bass drum on 1 and 3, the cymbals on 2 and 4, the snare's cadence */
        static const uint8_t CAD[2][9] = {{0, 3, 4, 6, 8, 10, 11, 12, 14}, {0, 2, 4, 6, 7, 8, 12, 13, 14}};
        const uint8_t *cd = CAD[rnd(r, 2)];
        k = B(0) | B(8);
        ka = B(0);
        pc = B(4) | B(12);
        for (int i = 0; i < 9; ++i) if (cd[i] % 4 == 0 || rf(r) < 0.2f + dn) sn |= B(cd[i]);
        sa = B(4) | B(12);
        if (dn > 0.85f) sn |= 0xF000u;
        break;
    }
    case SA_DS_BOSSA:                              /* the cross-stick's clave, a soft bass drum, the hats in eighths */
        rm = B(0) | B(6) | B(12);
        k = B(0) | B(6) | B(8) | B(14);
        hh = 0x5555u;
        ha = 0x1111u;
        if (dn > 0.5f) for (int st = 1; st < 16; st += 2) if (rf(r) < dn * 0.6f) pc |= B(st);
        break;
    case SA_DS_TRAP: {                             /* TRAP (Overfall's, 4 Dec): half time (the clap on three, a snare
                                                    * under it), a sparse kick, the hats in sixteenths (sparse: eighths)
                                                    * and here and there a ROLL, more as DENSITY and COMPLEX go up */
        static const uint8_t K[5][4] = {{0, 10, 255, 255}, {0, 6, 10, 255}, {0, 3, 11, 255}, {0, 7, 10, 14}, {0, 11, 14, 255}};
        const uint8_t *kk = K[rnd(r, 5)];
        for (int i = 0; i < 4; ++i) if (kk[i] < 16) k |= B(kk[i]);
        ka = B(0);
        cl = B(8);
        ca = B(8);
        sn = B(8);
        for (int st = 0; st < 16; st += dn < 0.3f ? 2 : 1) hh |= B(st);
        ha = 0x1111u;
        static const uint8_t RS[8] = {7, 15, 6, 14, 3, 11, 13, 5};   /* into the clap, into the next bar, before the beats */
        int nr = (int)(dn * 2.4f + cx * 1.4f + rf(r));
        if (nr > 4) nr = 4;
        for (int j = 0, o = rnd(r, 8); j < nr; ++j) {
            int st = RS[(o + j * 3) % 8];
            float x = rf(r);                       /* mostly X2 and X3, now and then X4, rarely X6 */
            hh |= B(st);
            roll[st] = (uint8_t)(x < 0.45f ? 1 : x < 0.78f ? 2 : (x < 0.94f || cx < 0.55f) ? 3 : 4);
        }
        if (dn > 0.55f) rm = B(rnd(r, 2) ? 13 : 5);   /* a rim */
        break;
    }
    default: return false;
    }
#undef B
    drum_row(dst, was, SA_DR_KICK, k, ka);
    drum_row(dst, was, SA_DR_SNARE, sn, sa);
    drum_row(dst, was, SA_DR_CLAP, cl, cl & (sa | ca));
    drum_row(dst, was, SA_DR_HATS, hh, ha);
    for (int st = 0; st < 16; ++st)
        if (roll[st] && dst[SA_L_DRUM0 + SA_DR_HATS].own) dst[SA_L_DRUM0 + SA_DR_HATS].sn[st] = (int8_t)roll[st];
    drum_row(dst, was, SA_DR_TOMS, tm, 0);
    drum_row(dst, was, SA_DR_RIM, rm, 0);
    drum_row(dst, was, SA_DR_PERC, pc, 0);
    return true;
}

static void comp_drums(sa_code *dst, const sa_code *was, const sa_settings *s, uint32_t *r)
{
    if (comp_drums_style(dst, was, s, r)) return;   /* (Overfall FM) the style's BEAT */
    float e = fl01(s, SA_PART_DRUMS, SA_FL_ENERGY), dn = fl01(s, SA_PART_DRUMS, SA_FL_DENSITY),
          cx = fl01(s, SA_PART_DRUMS, SA_FL_COMPLEX);
    uint16_t mask = comp_mask(s), kick = 0, snare = 0, clap = 0, hats = 0, rim = 0, perc = 0, ghost = 0;
    uint16_t beats = (uint16_t)(sa_meter_beats(s->meter) & mask);
    int ng = 0, gs[8];
    for (int i = 0; i < 16; ++i) if ((beats >> i) & 1u) gs[ng++] = i;
    if (s->meter == SA_MT_44) {                    /* 4/4: Overfall's ten kick figures */
        static const uint8_t K[10][4] = {{0, 4, 8, 12}, {0, 10, 255, 255}, {0, 7, 10, 255}, {0, 8, 255, 255}, {0, 6, 8, 14},
                                         {0, 3, 8, 10}, {0, 8, 11, 255}, {0, 6, 10, 255}, {0, 2, 8, 10}, {0, 4, 8, 12}};
        int kv = e > 0.7f ? (rnd(r, 3) ? 0 : 9) : rnd(r, 10);
        for (int i = 0; i < 4; ++i) if (K[kv][i] < 16) kick |= (uint16_t)(1u << K[kv][i]);
        if (kv == 9) kick |= 1u << 14;
        snare = (1u << 4) | (1u << 12);
    } else {                                       /* another time: the kick on the first group (and some others),
                                                    * the backbeat on the groups after it */
        kick = 1u;
        for (int k = 1; k < ng; ++k) if (k % 2 == 0 && (e > 0.5f || rnd(r, 2))) kick |= (uint16_t)(1u << gs[k]);
        if (e > 0.6f && ng > 1) kick |= (uint16_t)(1u << (gs[ng - 1] + (gs[ng - 1] + 2 < comp_n(s) ? 2 : 0)));
        for (int k = 1; k < ng; ++k)
            if (ng <= 2 || k % 2 == 1 || (ng == 3 && s->meter == SA_MT_34)) snare |= (uint16_t)(1u << gs[k]);
    }
    int bv = rnd(r, 4);                            /* the backbeat: snare, clap, both, the snare with a pickup */
    if (bv == 1) { clap = snare; snare = 0; }
    if (bv == 2) clap = snare;
    if (bv == 3 && comp_n(s) >= 16) snare |= 1u << 15;
    for (int st = 1; st < 16; st += 2) if (rf(r) < dn * cx * 0.35f) ghost |= (uint16_t)(1u << st);
    int hv = rnd(r, 5);                            /* the hats: eighths, sixteenths, offbeats, a skip, a shuffle */
    if (dn < 0.35f && (hv == 0 || hv == 2)) hv = 1;
    static const uint16_t H[5] = {0xFFFFu, 0x5555u, 0x4444u, 0x5575u, 0x6DB6u};
    hats = H[hv];
    if (s->meter != SA_MT_44 && hv == 2) hats = 0x5555u;   /* (offbeats are 4/4's: eighths in another time) */
    if (dn < 0.35f) hats &= 0x5555u;
    if (dn > 0.3f) {                               /* a percussion voice */
        static const uint16_t P[4] = {0x0808u, 0x2222u, 0x0480u, 0x9248u};
        perc = P[rnd(r, 4)];
    }
    if (cx > 0.6f) rim = (uint16_t)(1u << (rnd(r, 2) ? 7 : 13));
    drum_row(dst, was, SA_DR_KICK, (uint16_t)(kick & mask), beats);
    drum_row(dst, was, SA_DR_SNARE, (uint16_t)((snare | ghost) & mask), snare & ~ghost);
    drum_row(dst, was, SA_DR_CLAP, (uint16_t)(clap & mask), clap);
    drum_row(dst, was, SA_DR_HATS, (uint16_t)(hats & mask), e > 0.5f ? (uint16_t)(beats << 2) : 0);
    drum_row(dst, was, SA_DR_RIM, (uint16_t)(rim & mask), 0);
    drum_row(dst, was, SA_DR_PERC, (uint16_t)(perc & mask), 0);
    drum_row(dst, was, SA_DR_TOMS, 0, 0);
}

/* a part into dst (the edit copy, or a groove being made), the playing one was[] its sounds' */
static void compose_into(sa_code *dst, const sa_code *was, const sa_settings *s, int l, uint32_t seed)
{
    uint32_t r = seed * 2654435761u ^ 0x5bd1e995u ^ (uint32_t)l * 40503u;
    if (!r) r = 1;
    for (int i = 0; i < 3; ++i) rnd_next(&r);
    if (l >= SA_L_DRUM0 && l < SA_L_ARP) { comp_drums(dst, was, s, &r); return; }
    sa_code *c = &dst[l];
    if (c->type == SA_T_NONE) *c = was[l];
    c->type = SA_T_SYNTH;
    c->part = (uint8_t)(l < 3 ? l : l == SA_L_ARP ? SA_PART_ARP : SA_PART_SFX);
    int ro = sa_role(s, c->part);                  /* (Overfall FM) by the track's ROLE, not its slot */
    if (ro == SA_RO_BASS) comp_bass(c, s, &r);
    else if (ro == SA_RO_CHORDS && SA_CHELD(s)) { comp_held(c, s, &r); comp_cut(c, s); return; }
    else if (ro == SA_RO_CHORDS) comp_chords(c, s, &r);
    else if (ro == SA_RO_PAD) { comp_pad(c, s, &r); comp_cut(c, s); return; }
    else if (ro == SA_RO_PLUCK) { comp_pluck(c, s, &r); comp_cut(c, s); return; }
    else if (ro == SA_RO_ARP) { comp_arp(c, s, &r); comp_cut(c, s); return; }
    else if (ro == SA_RO_SFX) { comp_sfx(c, s, &r); comp_cut(c, s); return; }
    else comp_lead(c, s, &r);
    if (s->meter != SA_MT_44) {                    /* another time: a note on each group's start (BASS, CHORDS) */
        uint16_t beats = (uint16_t)(sa_meter_beats(s->meter) & comp_mask(s));
        for (int i = 0; i < 16; ++i) {
            if (!((beats >> i) & 1u)) continue;
            if (ro == SA_RO_CHORDS && !(c->chord & (1u << i))) { c->chord |= (uint16_t)(1u << i); c->sl[i] = 2; }
            if (ro == SA_RO_BASS && c->sn[i] == SA_NO_NOTE) own_note(c, i, i ? 4 : 0, 2, i == 0);
        }
    }
    comp_cut(c, s);
}

/* (Overfall FM) a track written anew keeps its settings, the user's: the arpeggiator (MODE, RATE, RANGE, GATE), a drum's
 * variation; only its notes are new (a track that was out: all the composer's) */
static void keep_sets(sa_code *n, const sa_code *o)
{
    if (o->type != n->type || o->pat == SA_PAT_OFF || o->type == SA_T_NONE) return;
    n->amode = o->amode;
    if (n->type == SA_T_SYNTH) { n->arate = o->arate; n->arange = o->arange; n->agate = o->agate; }
}
static void keep_track(sa_code *dst, const sa_code *was, int l)
{
    if (l >= SA_L_DRUM0 && l < SA_L_DRUM0 + SA_DROWS)
        for (int k = 0; k < SA_DROWS; ++k) keep_sets(&dst[SA_L_DRUM0 + k], &was[SA_L_DRUM0 + k]);
    else keep_sets(&dst[l], &was[l]);
}
void sa_compose(sa_groove *g, int l, uint32_t seed)
{
    compose_into(g->ed, g->s.code, &g->s, l, seed);
    keep_track(g->ed, g->s.code, l);               /* (GENERATE: a new take, the settings yours) */
}

/* (Overfall FM) the tracks: DRUMS (every drum row), BASS, CHORD, LEAD, ARP, SFX. A track is in the groove while it has
 * a pattern (a drum row any); out, its pattern OFF */
static const uint8_t TRACK_L[SA_TRACKS] = {SA_L_DRUM0, SA_L_BASS, SA_L_CHORD, SA_L_LEAD, SA_L_ARP, SA_L_SFX};
int sa_track_layer(int t) { return TRACK_L[(unsigned)t % SA_TRACKS]; }
static bool code_in(const sa_code *c, int l)
{
    if (l >= SA_L_DRUM0 && l < SA_L_ARP) {
        for (int r = 0; r < SA_DROWS; ++r)
            if (c[SA_L_DRUM0 + r].type == SA_T_DRUM && c[SA_L_DRUM0 + r].pat != SA_PAT_OFF) return true;
        return false;
    }
    return c[l].type == SA_T_SYNTH && c[l].pat != SA_PAT_OFF;
}
bool sa_track_in(const sa_groove *g, int t)
{
    int l = sa_track_layer(t);
    return code_in(g->s.code, l) || code_in(g->ed, l);
}
uint8_t sa_tracks_of(const sa_settings *s)
{
    uint8_t m = 0;
    for (int t = 0; t < SA_TRACKS; ++t) if (code_in(s->code, TRACK_L[t])) m |= (uint8_t)(1u << t);
    return m;
}
static void code_out(sa_code *c, int l)
{
    if (l >= SA_L_DRUM0 && l < SA_L_ARP) {
        for (int r = 0; r < SA_DROWS; ++r) { c[SA_L_DRUM0 + r].pat = SA_PAT_OFF; c[SA_L_DRUM0 + r].own = 0; }
        return;
    }
    c[l].pat = SA_PAT_OFF;
    c[l].own = 0;
}
/* a track in, written by the composer, playing from the next bar (stopped: at once) */
/* (Overfall FM) a track added: in the middle, still, no EFFECT (nothing of the one deleted from its slot before) */
static void track_fresh(sa_settings *s, int p)
{
    if (p < 0 || p >= SA_PARTS) return;
    s->sp[p].az = s->sp[p].h = 0;
    s->sp[p].move = 0;
    s->sp[p].speed = 2;                            /* (4 BARS) */
    s->sp[p].pad[1] = SA_EF_OFF;
    if (p < SA_EFP) memset(s->efv[p], 0, sizeof s->efv[p]);
    if (p < SA_SYNTHS) s->glide[p] = 0;
    if (sa_lfo_slot(p) >= 0) memset(&s->lfo[sa_lfo_slot(p)], 0, sizeof s->lfo[0]);
}
void sa_track_add(sa_groove *g, int t, uint32_t seed)
{
    int l = sa_track_layer(t);
    track_fresh(&g->s, l == SA_L_DRUM0 ? (int)SA_PART_DRUMS : (int)g->s.code[l].part);
    compose_into(g->ed, g->s.code, &g->s, l, seed);
    if (l == SA_L_DRUM0)
        for (int r = 0; r < SA_DROWS; ++r) g->s.code[SA_L_DRUM0 + r] = g->ed[SA_L_DRUM0 + r];
    else g->s.code[l] = g->ed[l];
    g->s.live[l].mute = 0;
    sa_evolve_stale(g);                            /* (Overfall FM) EVOLVE's next turn written again, with it */
    g->sound_sig++;
}
/* (Overfall FM) a pattern of the CHAIN, as a track went in or out of the groove: out, gone from it; in (where it has
 * none), the track as the groove has it (its sound, role, level), its notes written for this pattern's key and chords */
void sa_set_track(sa_settings *s, const sa_settings *from, int t, bool in, uint32_t seed)
{
    int l = sa_track_layer(t), n = l == SA_L_DRUM0 ? SA_DROWS : 1;
    if (!in) { code_out(s->code, l); return; }
    if (code_in(s->code, l)) return;
    for (int k = 0; k < n; ++k) {
        s->code[l + k] = from->code[l + k];
        s->live[l + k] = from->live[l + k];
        s->live[l + k].mute = 0;
    }
    if (l != SA_L_DRUM0) sa_role_set(s, s->code[l].part, sa_role(from, from->code[l].part));
    track_fresh(s, l == SA_L_DRUM0 ? (int)SA_PART_DRUMS : (int)s->code[l].part);
    compose_into(s->code, from->code, s, l, seed);
}
/* a track out, at once */
void sa_track_remove(sa_groove *g, int t)
{
    int l = sa_track_layer(t);
    code_out(g->s.code, l);
    code_out(g->ed, l);
    for (int i = g->bn_at; i < g->nbn; ++i)        /* (the rest of this bar's notes on it: gone too) */
        if (l == SA_L_DRUM0 ? g->bn[i].layer >= SA_L_DRUM0 && g->bn[i].layer < SA_L_DRUM0 + SA_DROWS : g->bn[i].layer == l)
            g->bn[i].vel = 0;
    if (l == SA_L_DRUM0) part_off(g, SA_PART_DRUMS);
    else part_off(g, g->s.code[l].part);
    sa_evolve_stale(g);                            /* (Overfall FM) a turn written ahead would bring it back */
    g->sound_sig++;
}
/* the tracks a fresh groove has: the drums and the bass mostly, the others now and then (three at least) */
uint8_t sa_tracks_pick(uint32_t seed)
{
    static const uint8_t P[SA_TRACKS] = {90, 85, 70, 50, 35, 0};   /* (in %: DRUMS BASS CHORD LEAD ARP SFX; Overfall FM:
                                                    * the composer never takes SFX, ADD TRACK does) */
    uint32_t r = seed * 2654435761u ^ 0x2545F491u;
    if (!r) r = 1;
    for (;;) {
        uint8_t m = 0;
        int n = 0;
        for (int t = 0; t < SA_TRACKS; ++t)
            if (rnd(&r, 100) < P[t]) { m |= (uint8_t)(1u << t); n++; }
        if (n >= 3 && (m & 0x0Eu)) return m;       /* (three or more, one of them BASS CHORD or LEAD) */
    }
}

void sa_compose_groove(sa_groove *g, uint32_t seed)
{
    uint32_t r = seed * 2246822519u ^ 0x9E3779B9u;
    if (!r) r = 1;
    rnd_next(&r);
    int p = g->ed_harm.prog;
    for (int k = 0; k < 4 && p == g->ed_harm.prog; ++k) p = rnd(&r, SA_PROGS);   /* new chords */
    g->ed_harm.prog = (uint8_t)p;
    g->s.ch_grow = 1;                              /* (OFF drawn: not by hand) */
    uint8_t m = 0;                                 /* (the tracks there; none: some picked) */
    for (int t = 0; t < SA_TRACKS; ++t) if (sa_track_in(g, t)) m |= (uint8_t)(1u << t);
    if (!m) m = sa_tracks_pick(seed);
    for (int t = 0; t < SA_TRACKS; ++t)
        if ((m >> t) & 1u) sa_compose(g, TRACK_L[t], seed * 3u + 1u + (uint32_t)t);
}

/* (Overfall FM) a groove written whole, into s (its style, key, tempo and time already in it): the tracks of m (a bit a
 * track, SA_TRACKS' order), the others out */
/* (Overfall FM) the tracks with a layer on a pattern of the library that is gone (an old save's), a bit a track */
static uint8_t pattern_tracks(const sa_settings *s)
{
    uint8_t m = 0;
    for (int t = 0; t < SA_TRACKS; ++t) {
        int l = TRACK_L[t], n = l == SA_L_DRUM0 ? SA_DROWS : 1;
        for (int k = l; k < l + n; ++k)
            if (s->code[k].type != SA_T_NONE && !s->code[k].own && s->code[k].pat != SA_PAT_OFF) m |= (uint8_t)(1u << t);
    }
    return m;
}
/* those tracks written by the composer, the others as they are */
static void compose_tracks(sa_settings *s, uint8_t m, uint32_t seed)
{
    sa_code was[SA_LAYERS];
    memcpy(was, s->code, sizeof was);
    for (int t = 0; t < SA_TRACKS; ++t)
        if ((m >> t) & 1u) compose_into(s->code, was, s, TRACK_L[t], seed * 3u + 1u + (uint32_t)t);
}
void sa_compose_settings(sa_settings *s, uint32_t seed, uint8_t m)
{
    sa_code was[SA_LAYERS];
    memcpy(was, s->code, sizeof was);
    for (int t = 0; t < SA_TRACKS; ++t) {
        if ((m >> t) & 1u) compose_into(s->code, was, s, TRACK_L[t], seed * 3u + 1u + (uint32_t)t);
        else code_out(s->code, TRACK_L[t]);
    }
}

/* ---- (Overfall FM) REC: as Overfall's, a track recorded from the keys or MIDI. A bar's count-in (a click on each
 * beat; stopped, PLAY starts with it), then the bar is the take: the track's pattern cleared, each note put on its
 * nearest sixteenth with its length as held (a second note on a step of CHORDS: the chord there), a drum's hit on its
 * row; heard from the next time round. It goes on bar after bar, adding, until REC again or STOP. The pattern is the
 * layer's own, in the groove and its copy at once ---- */
static void rec_clear(sa_code *c)
{
    c->own = 1;
    c->hits = c->acc = c->chord = 0;
    for (int i = 0; i < 16; ++i) { c->sn[i] = SA_NO_NOTE; c->sl[i] = 1; }
    for (int i = 0; i < SA_MODS; ++i) c->mod[i].type = SA_M_OFF;
}
/* (0.9) the take over with keys still down: their notes to the bar's end */
static void rec_held(sa_groove *g)
{
    int n = sa_meter_steps(g->s.meter);
    if (n < 1 || n > 16) n = 16;
    for (int l = 0; l < SA_LAYERS; ++l)
        for (int m = 0; m < 128; ++m) {
            int at = g->rec_step[l][m];
            if (at < 0 || at >= n) continue;
            if (g->s.code[l].type == SA_T_SYNTH && g->s.code[l].own) g->ed[l].sl[at] = g->s.code[l].sl[at] = (uint8_t)(n - at);
            g->rec_step[l][m] = -1;
        }
}
static void rec_bar_line(sa_groove *g)
{
    if (g->rec_state == SA_REC_ON && g->rec_left && !--g->rec_left) {   /* (0.9) STOP: the bars are in */
        rec_held(g);
        g->rec_state = SA_REC_OFF;
        g->rec_layer = -1;
        msg(g, "REC: DONE");
        return;
    }
    if (g->rec_state != SA_REC_COUNT || g->rec_layer < 0) return;
    if (g->rec_wait > 1) { g->rec_wait--; return; }
    sa_evolve_stale(g);                            /* (the track emptied for REC: no old turn over it) */
    for (int l = g->rec_all ? SA_L_DRUM0 : g->rec_layer; l < (g->rec_all ? SA_L_DRUM0 + SA_DROWS : g->rec_layer + 1); ++l) {
        if (g->s.code[l].type == SA_T_SYNTH && !g->s.code[l].own)   /* (its octave: the pattern's own, kept) */
            sa_own_make(g, &g->s.code[l]);
        bool none = g->s.code[l].type == SA_T_NONE;
        if (none) g->s.code[l].type = sa_syn_layer(l) ? SA_T_SYNTH : SA_T_DRUM;
        if (g->rec_add && !none && !g->s.code[l].own) sa_own_make(g, &g->s.code[l]);   /* (0.9) ADD: onto what is there */
        if (!g->rec_add || none) rec_clear(&g->s.code[l]);
        g->ed[l] = g->s.code[l];
        memset(g->rec_step[l], -1, sizeof g->rec_step[l]);
    }
    g->rec_state = SA_REC_ON;
    g->rec_left = g->rec_stop > 2 ? 4 : g->rec_stop;
    msg(g, "RECORDING");
}
void sa_rec(sa_groove *g, int layer, bool on)
{
    g->rec_all = layer == SA_L_DRUM0 + SA_DROWS;
    if (g->rec_all) layer = SA_L_DRUM0;
    if (!on || layer < 0 || layer >= SA_LAYERS) {
        if (g->rec_state) msg(g, "REC OFF");
        g->rec_state = SA_REC_OFF;
        g->rec_layer = -1;
        return;
    }
    g->rec_layer = (int8_t)layer;
    g->rec_state = SA_REC_COUNT;
    g->rec_wait = g->playing || g->paused || g->rec_cnt == 1 ? 1 : 2;
    if (g->rec_cnt == 2) g->rec_wait++;
    g->rec_left = 0;               /* (stopped: bar 0's line comes at once, the count-in is bar 0) */
    if (!g->playing) sa_play(g, true);
    msg(g, g->rec_cnt == 1 ? "REC: FROM THE 1" : "REC: COUNT-IN");
}

/* (Overfall FM) a step you changed by hand: kept as you left it when EVOLVE writes the track anew, and the track left
 * alone for two of EVOLVE's turns */
static bool step_has(const sa_code *c, int st)
{
    uint16_t b = (uint16_t)(1u << st);
    return c->type == SA_T_DRUM ? (c->hits & b) != 0 : c->sn[st] != SA_NO_NOTE || (c->chord & b) != 0;
}
static void user_touch(sa_groove *g, int l, int st)
{
    if (l < 0 || l >= SA_LAYERS || st < 0 || st > 15) return;
    uint16_t b = (uint16_t)(1u << st);
    if (step_has(&g->ed[l], st)) { g->u_keep[l] |= b; g->u_gone[l] &= (uint16_t)~b; }
    else { g->u_gone[l] |= b; g->u_keep[l] &= (uint16_t)~b; }
    g->u_hold[l] = 8;
    sa_evolve_stale(g);
}
/* a new line n (EVOLVE's) with your steps from o, the line as you left it */
static void user_merge(sa_code *n, const sa_code *o, uint16_t keep, uint16_t gone)
{
    if (!(keep | gone) || !o->own || n->type != o->type) return;
    if (keep && n->type == SA_T_SYNTH) n->ooct = o->ooct;
    for (int st = 0; st < 16; ++st) {
        uint16_t b = (uint16_t)(1u << st), nb = (uint16_t)~b;
        if (!((keep | gone) & b)) continue;
        bool k = (keep & b) != 0;
        n->hits = (uint16_t)((n->hits & nb) | (k ? o->hits & b : 0));
        n->acc = (uint16_t)((n->acc & nb) | (k ? o->acc & b : 0));
        n->chord = (uint16_t)((n->chord & nb) | (k ? o->chord & b : 0));
        n->sn[st] = k ? o->sn[st] : (n->type == SA_T_DRUM ? 0 : SA_NO_NOTE);
        n->sl[st] = k ? o->sl[st] : 1;
    }
}
void sa_step_drum(sa_groove *g, int l, int st) { sa_step_drum_i(g, l, st); user_touch(g, l, st); }
/* (Overfall FM) DRUM EDIT: a drum row not in the groove, in it, its steps empty (its usual drum) */
void sa_drum_row_add(sa_groove *g, int row)
{
    if (row < 0 || row >= SA_DROWS) return;
    sa_code *c = &g->ed[SA_L_DRUM0 + row];
    if (c->type == SA_T_DRUM) return;
    uint8_t dv[SA_DVS];
    int n = sa_row_voices(row, dv);
    code_drum(c, n ? dv[0] : SA_DV_KICK, 0);
    own_clear(c, 0);
    c->pat = 0;
}
void sa_step_note(sa_groove *g, int l, int st, int note) { sa_step_note_i(g, l, st, note); user_touch(g, l, st); }
void sa_step_press(sa_groove *g, int l, int st, int note, bool off) { sa_step_press_i(g, l, st, note, off); user_touch(g, l, st); }
bool sa_step_roll(sa_groove *g, int l, int st, int d) { bool r = sa_step_roll_i(g, l, st, d); if (r) user_touch(g, l, st); return r; }
bool sa_step_acc(sa_groove *g, int l, int st, int d) { bool r = sa_step_acc_i(g, l, st, d); if (r) user_touch(g, l, st); return r; }
bool sa_step_chance(sa_groove *g, int l, int st, int d) { bool r = sa_step_bits_i(g, l, st, d, 3, SA_CHANCES); if (r) user_touch(g, l, st); return r; }
bool sa_step_nudge(sa_groove *g, int l, int st, int d) { bool r = sa_step_bits_i(g, l, st, d, 5, SA_NUDGES); if (r) user_touch(g, l, st); return r; }
void sa_step_len(sa_groove *g, int l, int st, int d) { sa_step_len_i(g, l, st, d); user_touch(g, l, st); }
void sa_step_turn(sa_groove *g, int l, int st, int d) { sa_step_turn_i(g, l, st, d); user_touch(g, l, st); }

/* CATCH: the bar (by the nearest sixteenth) a key went down in */
static int catch_bar(const sa_groove *g, int i, int n)
{
    return g->ca[i].bar + ((g->ca[i].tick + SA_TPS / 2) / SA_TPS >= n ? 1 : 0);
}
int sa_catch(sa_groove *g, int *layer)
{
    if (g->rec_state != SA_REC_OFF) return SA_CATCH_NONE;
    int n = sa_meter_steps(g->s.meter), last = -1, at = 0, best = -1, most = 0;
    if (n < 1 || n > 16) n = 16;
    for (int i = 0; i < SA_CATCH; ++i) {           /* the last key down: its track, its bar */
        int k = (g->ca_w + SA_CATCH - 1 - i) % SA_CATCH;
        if (g->ca[k].vel && g->ca[k].bar >= 0) { last = g->ca[k].layer; at = catch_bar(g, k, n); break; }
    }
    if (last < 0) return g->playing ? SA_CATCH_NONE : SA_CATCH_STOPPED;
    bool dr = g->s.code[last].type == SA_T_DRUM;
    for (int b = at; b >= at - 1; --b) {           /* that bar or the one before: the fuller one (the last just begun) */
        int c = 0;
        for (int k = 0; k < SA_CATCH; ++k)
            if (g->ca[k].vel && g->ca[k].bar >= 0 && catch_bar(g, k, n) == b &&
                (dr ? g->ca[k].layer >= SA_L_DRUM0 && g->ca[k].layer < SA_L_ARP : g->ca[k].layer == last)) c++;
        if (c > most) { most = c; best = b; }
    }
    if (!most || g->s.code[last].type == SA_T_NONE) return SA_CATCH_NONE;
    if (!dr) {                                     /* (the drums: onto the beat; a line: in its place) */
        if (!g->s.code[last].own) sa_own_make(g, &g->s.code[last]);
        rec_clear(&g->s.code[last]);
        g->ed[last] = g->s.code[last];
    }
    for (int l = 0; l < SA_LAYERS; ++l) memset(g->rec_step[l], -1, sizeof g->rec_step[l]);
    int tick = g->tick, was = g->rec_layer;
    bool all = g->rec_all;
    g->rec_state = SA_REC_ON;
    g->rec_all = dr;
    g->rec_layer = (int8_t)(dr ? SA_L_DRUM0 : last);
    for (int i = 0; i < SA_CATCH; ++i) {           /* as REC takes them: in their order, at their times */
        int k = (g->ca_w + i) % SA_CATCH;
        if (g->ca[k].bar < 0 || (g->ca[k].vel && catch_bar(g, k, n) != best)) continue;
        g->tick = g->ca[k].tick;
        sa_rec_note(g, g->ca[k].layer, g->ca[k].note, g->ca[k].vel, g->ca[k].vel != 0);
    }
    g->rec_state = SA_REC_OFF;
    g->rec_all = all;
    g->rec_layer = (int8_t)was;
    g->tick = tick;
    for (int k = 0; k < SA_CATCH; ++k) g->ca[k].bar = -1;   /* (caught) */
    sa_evolve_stale(g);
    if (layer) *layer = last;
    return SA_CATCH_DONE;
}

void sa_rec_note(sa_groove *g, int layer, int note, int vel, bool down)
{
    if (g->rec_state == SA_REC_OFF && g->playing && g->bar >= 0 && layer >= 0 && layer < SA_LAYERS && note >= 0 && note <= 127) {
        int k = g->ca_w;                           /* (CATCH: kept as played) */
        g->ca[k].bar = (int16_t)(g->bar & 0x7FFF);
        g->ca[k].tick = (uint16_t)(g->tick < 0 ? 0 : g->tick);
        g->ca[k].layer = (uint8_t)layer;
        g->ca[k].note = (uint8_t)note;
        g->ca[k].vel = (uint8_t)(down ? clampi(vel, 1, 127) : 0);
        g->ca_w = (uint8_t)((k + 1) % SA_CATCH);
    }
    if (g->rec_state != SA_REC_ON || layer < 0 || layer >= SA_LAYERS || note < 0 || note > 127) return;
    if (layer != g->rec_layer && !(g->rec_all && layer >= SA_L_DRUM0 && layer < SA_L_ARP)) return;
    int n = sa_meter_steps(g->s.meter);
    if (n < 1 || n > 16) n = 16;
    int by = SA_TPS << (g->rec_q > 2 ? 2 : g->rec_q), st = (g->tick + by / 2) / by * (by / SA_TPS);   /* (0.9: QUANT) */
    if (st >= n) st = 0;                            /* (the nearest sixteenth: late in the bar, the next bar's 1) */
    sa_code *c = &g->s.code[layer];
    if (down) { g->u_keep[layer] |= (uint16_t)(1u << st); g->u_gone[layer] &= (uint16_t)~(1u << st); g->u_hold[layer] = 8; }
    if (c->type == SA_T_DRUM) {
        if (!down) return;
        c->hits |= (uint16_t)(1u << st);
        if (vel >= 110) c->acc |= (uint16_t)(1u << st);
        g->ed[layer] = *c;
        return;
    }
    if (c->type != SA_T_SYNTH) return;
    int8_t *at = &g->rec_step[layer][note];
    if (down) {
        int rel = clampi(note - g->s.harm.key, -127, 127);
        if (sa_chordy(&g->s, c)) {                 /* (Overfall FM) MODE CHORD: the chord, its lowest note the lowest
                                                    * key down on this step (a chord played: its inversion) */
            int inv = sa_chord_inv(g, note);
            if (inv < 0) return;                   /* (a key not in the chord: nothing) */
            bool lowest = true;
            for (int m = 0; m < note && lowest; ++m) if (g->rec_step[layer][m] == st) lowest = false;
            if (lowest) { c->chord |= (uint16_t)(1u << st); c->sn[st] = inv ? (int8_t)inv : SA_NO_NOTE; }
        } else {
            int nn[8], k = 0;                      /* (Overfall FM) MODE NOTE: keys down together on this step (a chord
                                                    * played): their chord, fixed; one: the note */
            if (sa_chord_can(&g->s, c))
                for (int m = 0; m < 128 && k < 7; ++m) if (m != note && g->rec_step[layer][m] == st) nn[k++] = m;
            if (k) {
                nn[k++] = note;
                sa_free_chord(g, c, st, nn, k, &g->s.harm);
            } else {
                c->chord &= (uint16_t)~(1u << st); /* (a note a step, the last key) */
                c->sn[st] = (int8_t)rel;
            }
        }
        c->sl[st] = 1;
        *at = (int8_t)st;
    } else if (*at >= 0) {                          /* let go: its length, in sixteenths (round the bar's end too) */
        int len = (st - *at + n) % n;
        c->sl[*at] = (uint8_t)clampi(len ? len : 1, 1, 16);
        *at = -1;
    }
    g->ed[layer] = *c;
}
