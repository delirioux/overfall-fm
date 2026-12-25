/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol), the
 * factory patterns (SAVE > PHRASES) and the parts' sounds at power-on. */
#include "../engines/src/dsp.c"   /* Felucca-Engines (MIT): the shared DSP blocks */

/* The parts' engine memory (1.5): a part plays one engine at a time, so the engines with large per-part state
 * (engine_t.mem: PHYS's slots, GRAIN's grains and index, DRUM's lanes, FM6's notes, SLICE's reverse windows)
 * keep it in one region per part instead of an array each. The region holds the state of the engine that
 * last claimed it (eng_mem_owner); a switch to another such engine zeroes its engine_t.mem bytes, which is
 * the state each had at power-on, so a switch sounds as it did with the arrays (tests/union_test.c). State
 * that runs on across notes and switches stays outside (WHEEL's wheels, GRAIN's random numbers).
 * Sized by the largest, ADPCM when it is built (else PHYS, 3 x SYMP's slot); an engine that needs more than ENG_MEM_PART grows it for
 * every part (x NPART of the pool). Zero-initialised pool section: main.c fm1_cstart clears it. */
#define ENG_MEM_PART 11584u                /* (Overfall FM: OVERFALL's five voices, 11520; PHYS, retired, needed 12888) */
static union {
    uint64_t align;
    uint8_t b[ENG_MEM_PART];
} eng_mem[NPART] __attribute__((section(".pool")));
static uint8_t eng_mem_owner[NPART];       /* engine index + 1 whose state is in the region, 0 = none (zeros) */
#define ENG_MEM(p) ((void *)eng_mem[p].b)  /* part p's region (p < NPART) */
#define ENG_MEM_FITS(name, size) _Static_assert((size) <= ENG_MEM_PART, name " state over ENG_MEM_PART")

/* (Overfall FM) OFS_FN: a function run from internal RAM on the FM-1 (.ram_text.ofs, copied there at boot), not from
 * the flash through the cache: the drum engine (eng_drum.c, drum_voice.c, sa_ofdrum.c) and the Overfall engine
 * (sa_ofsynth.c), the heaviest audio code. A section attribute, as RAMFN (the JieLi clang ignores #pragma clang
 * section). They call nothing in the flash (out of a direct call's reach): calls in go through the engine tables or
 * OFS_FAR */
#if defined(OFS_RAMCODE) && OFS_RAMCODE
#define OFS_FN __attribute__((section(".ram_text.ofs")))
#else
#define OFS_FN
#endif
#include "ram_dsp.h"                                 /* (dsp.c's helpers, always inlined, in RAM) */
#if defined(OFS_RAMCODE) && OFS_RAMCODE              /* (the drum engine: those, not dsp.c's) */
#define clamp r_clamp
#define mulq15 r_mulq15
#define mulq16 r_mulq16
#define sine_i r_sine_i
#define softclip r_softclip
#define noise32 r_noise32
#define tsvf_coef_k r_tsvf_coef_k
#define amp_at r_amp_at
#define voice_amp r_voice_amp
#define soft_knee r_soft_knee
#define pitch_inc r_pitch_inc
#endif
#include "eng_drum.c"           /* DRUM: the 8-lane kit (drum_voice.c) */
#if defined(OFS_RAMCODE) && OFS_RAMCODE
#undef clamp
#undef mulq15
#undef mulq16
#undef sine_i
#undef softclip
#undef noise32
#undef tsvf_coef_k
#undef amp_at
#undef voice_amp
#undef soft_knee
#undef pitch_inc
#endif
/* Felucca's synth engines retired: their numbers stay (the stores hold them), a silent stub in their place */
static void eng_gone_note_on(struct track *t, voice_t *v) { (void)t; (void)v; }
static void eng_gone_render(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    (void)t; (void)v; (void)out; (void)n; (void)m;
}
static const engine_t ENG_GONE = {
    .name = "-",
    .page_title = {"-", "-"},
    .edit = {{"-", F_INT, 0, 7, 0, 0, 0}, {"-", F_INT, 0, 14, 1, 0, 0}, {"-", F_INT, 0, 14, 1, 0, 0}, {"-", F_INT, 0, 14, 1, 0, 0},
             {"-", F_PCT, 0, 127, 60, 0, 0}, {"-", F_INT, 0, 127, 60, 0, 0}, {"-", F_PCT, 0, 127, 0, 0, 0},
             {"-", F_INT, 0, 0, 0, 0, 0}},
    .note_on = eng_gone_note_on,
    .render = eng_gone_render,
    .knob = {P_E4, P_E5, P_E6, P_REL},
};
/* (Overfall FM) the audio's load as measured (audio.c, each half: up at once, down slowly), 1/256: above VOICE_LOAD_CAP
 * a new note takes a voice over instead of adding one (voice.c voice_full, sa_ofsynth.c ARP and SFX). The voice count alone
 * cannot see how heavy a voice is (Overfall's synths in float); this sees the time. SHED (85 %) stays the last resort */
static volatile uint16_t voice_load_q8;
static volatile uint8_t mute_quiet[NTRK];          /* (Overfall FM) a track muted by its black key, faded out: no
                                                   * new notes, its voices stopped (fx.c mix_part_i, voice.c) */
static volatile uint16_t lm_now;                   /* (Overfall FM) the load model's load now, tenths of a % (voice.c's
                                                   * lm_load, each half: audio.c) */
static int32_t lm_inc;                            /* (Overfall FM, CPU) the voices started (+) and faded (-) since
                                                   * lm_now: their cost, so a note asks the model in a few steps, not
                                                   * a split worked out again (voice.c lm_quick) */
static uint32_t lm_tails, lm_cuts;                /* (Overfall FM) LIFEGUARD's: tails out on a bar line (voice.c),
                                                   * voices cut by a half's deadline (audio.c); held: lm_held */
static uint8_t lm_bar;                            /* (Overfall FM, CPU) this half has a bar line: the model's cap
                                                   * lower by its own work (voice.c) */
static uint16_t lm_mc[6], lm_vc[6];               /* (each part's cost of one voice more as of lm_now, part and all;
                                                   * of one voice of it) */
static volatile uint8_t lm_over;                   /* over its cap now: ARP's and SFX's voices take one over */
static volatile uint32_t lm_held;                  /* notes the model held to the voices there were */
static volatile uint8_t sa_bench;                  /* (Overfall FM) DIAG's BENCH running: no gate, no SHED, the output silent
                                                   * (sa_fw.c), each half's time summed (audio.c) */
#define VOICE_LOAD_CAP 179u                       /* 70 % */
#define OFS_BUSY() (voice_load_q8 >= VOICE_LOAD_CAP)
static int lm_side_over(int p);                    /* (Overfall FM) the load model over its cap, or with a voice more of
                                                    * part p (ARP, SFX; voice.c) */
#define OFS_LM_OVER(p) lm_side_over(p)
#define OFS_LM_ADD(p) (lm_inc += lm_mc[p], lm_mc[p] = lm_vc[p])    /* (a voice more of it, one gone: till the next half) */
#define OFS_LM_SUB(p) (lm_inc -= lm_vc[p])
/* (Overfall FM) a call from the flash into the Overfall engine (in RAM on the FM-1, sa_ofsynth.c): through a pointer
 * the compiler cannot fold back (as fm1_flash.h FL_FAR); never inlined into the flash */
static inline __attribute__((always_inline)) void *ofs_far_p(void *p) { void *volatile q = p; return q; }
#define OFS_FAR(fn) ((__typeof__(&fn))ofs_far_p((void *)&fn))
#include "sa_ofsynth.c"          /* (Overfall FM) OVERFALL: Overfall's own synths, the last engine */

/* the editor protocol, user presets and projects store these indices: append, never reorder */
/* (Overfall's engine, OVERFALL, and the drums, DRUM, both from RAM, play every sound) */
static const engine_t *const ENGINES[NENGINES] = {
    &ENG_GONE,      /* 0 ANALOG */
    &ENG_GONE,               /* 1: reserved (DIGITAL, retired: its sounds convert to FM6, fm4_convert.c) */
    &ENG_GONE,                   /* 2 PHASE */
    &ENG_GONE,                    /* 3 LOFI */
    &ENG_GONE,                  /* 4 SAMPLE */
    &ENG_GONE,                 /* 5 FORMANT VOICE (eng_formant.c: "voice" is a sounding note in voice.c) */
    &ENG_GONE,                    /* 6 TRIO */
    &ENG_GONE,                   /* 7 WHEEL */
    &ENG_GONE,                   /* 8 GRAIN */
    &ENG_GONE,                    /* 9 PHYS (ENGI_PHYS) */
    &ENG_DRUM,                   /* 10 (ENGI_DRUM) */
    &ENG_GONE,                   /* 11 NOISE */
    &ENG_GONE,                     /* 12 FM6 (ENGI_FM6) */
    &ENG_OVERFALL,               /* (Overfall FM: ENGI_OVERFALL, the last) */
};

/* a track's engine number as an index (the audio paths: a compare, cheaper than % NENGINES; a bad number: 0) */
static inline __attribute__((always_inline)) uint32_t eng_idx(uint32_t e) { return e < NENGINES ? e : 0u; }

/* part t's engine memory goes to its engine (t->engine; voice.c engine_block, once a block: on a switch, after
 * the old engine's fade, before any note on the new one): zeroed (its engine_t.mem bytes) when another
 * engine's state is in it. An engine without memory leaves it as it is: a switch back finds its state. */
static void eng_mem_claim(const track_t *t)
{
    uint32_t p = (uint32_t)(t - trk), e, k, n;
    uint32_t *w;
    if (p >= NPART)
        return;
    e = eng_idx(t->engine);
    n = ENGINES[e]->mem;
    if (!n || eng_mem_owner[p] == e + 1u)
        return;
    w = (uint32_t *)ENG_MEM(p);
    for (k = 0; k < (n + 3u) / 4u; k++)
        w[k] = 0;
    eng_mem_owner[p] = (uint8_t)(e + 1u);
}


/* factory sequence patterns: SAVE > PHRASES loads one into the selected track (ui.c pat_load); a preset
 * only suggests one with PAT(n), loading a sound never touches the steps. Absolute notes, loaded as they
 * are (DRUM plays them as GM drums, SLICE as slices; SCL TRANS and OCT transpose): 0 = rest;
 * flags 1 = accent, 2 = slide, 4 = tie (holds the previous note). Names: at most 8 characters */
#define T_ 4
#undef T_
