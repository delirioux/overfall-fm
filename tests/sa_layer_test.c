/* SPDX-License-Identifier: GPL-3.0-only */
/* Overfall FM's layer engine on the host: the patterns, the modifiers, the drop on the bar line, the mutes, the
 * arpeggiator, the chords, the limits.   cc ... tests/sa_layer_test.c firmware/src/sa_layer.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sa_layer.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { int on[8][128]; int total_on, total_off; int per_part[8]; int first1[3], nfirst1; } log_t;
static log_t LG;
static void snd(void *ctx, const sa_event *e)
{
    (void)ctx;
    if (e->on) { LG.on[e->part & 7][e->note & 127]++; LG.total_on++; LG.per_part[e->part & 7]++;
                 if ((e->part & 7) == 1 && LG.nfirst1 < 3) LG.first1[LG.nfirst1++] = e->note; }
    else LG.total_off++;
}

#define SR 44100.0f
static int bar_frames(const sa_groove *g) { return (int)(SR * 60.0f / (float)g->s.bpm * 4.0f); }
static void run_bars(sa_groove *g, int bars)
{
    int n = bar_frames(g) * bars;
    while (n > 0) { int k = n > 128 ? 128 : n; sa_process(g, k); n -= k; }
}
#define K SA_L_DRUM0                         /* the kick of the first groove */
#define BS SA_L_BASS
#define ST SA_L_CHORD
static void clear_log(void) { memset(&LG, 0, sizeof LG); }

/* (Overfall FM: no pattern library) own lines for the tests: drum hits; a synth line of scale steps from the chord's root
 * (SA_REL0 as sa_layer.c's), each len sixteenths; a chord held */
#define T_REL0 (-100)
static void t_drum(sa_code *c, uint16_t hits)
{
    c->type = SA_T_DRUM, c->part = SA_PART_DRUMS, c->own = 1, c->pat = 0;
    c->hits = hits, c->acc = 0, c->chord = 0;
}
static void t_line(sa_code *c, uint16_t steps, int len, int oct)
{
    c->own = 1, c->pat = 0, c->hits = c->acc = c->chord = 0, c->ooct = (uint8_t)oct;
    for (int i = 0; i < 16; ++i) { c->sn[i] = (int8_t)((steps >> i) & 1u ? T_REL0 : SA_NO_NOTE); c->sl[i] = (uint8_t)len; }
}
static void t_chord(sa_code *c, uint16_t steps, int len)
{
    t_line(c, 0, 1, 4);
    c->chord = steps;
    for (int i = 0; i < 16; ++i) c->sl[i] = (uint8_t)len;
}
/* the groove the tests start from (the old first groove's): 4 FLOOR, OFFBEAT hats, 2 + 4 clap, a ROLLER bass (8 a bar),
 * CHORD stabs, a LEAD line */
static void t_init(sa_groove *g, float sr)
{
    sa_init(g, sr);
    sa_code *c = g->s.code;
    t_drum(&c[SA_L_DRUM0 + SA_DR_KICK], 0x1111);
    t_drum(&c[SA_L_DRUM0 + SA_DR_HATS], 0x4444);
    t_drum(&c[SA_L_DRUM0 + SA_DR_CLAP], 0x1010);
    t_line(&c[SA_L_BASS], 0xCCCC, 1, 2);
    t_chord(&c[SA_L_CHORD], 0x0408, 2);
    t_line(&c[SA_L_LEAD], 0x4489, 2, 5);
    sa_edit_reset(g);
}
#define sa_init(g, sr) t_init(g, sr)

static void only(sa_groove *g, int keep)
{
    for (int l = 0; l < SA_LAYERS; ++l)
        if (l != keep) { g->ed[l].type = SA_T_NONE; }
    sa_drop(g);
}

int main(void)
{
    static sa_groove g;
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    CHECK(sa_pending(&g) == 0, "fresh: nothing pending");

    /* the first groove plays: four kicks a bar */
    only(&g, K);                                    /* stopped: drops at once */
    CHECK(sa_pending(&g) == 0, "dropped while stopped");
    sa_play(&g, true);
    clear_log();
    run_bars(&g, 4);
    CHECK(LG.on[3][36] == 16, "4 FLOOR: 16 kicks in 4 bars, got %d", LG.on[3][36]);

    /* FAST 2: twice as many */
    g.ed[K].mod[0].type = SA_M_FAST;
    g.ed[K].mod[0].val = 2;
    CHECK(sa_pending(&g) == 1, "one change pending");
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.on[3][36] == 4, "not dropped yet: still 4 a bar, got %d", LG.on[3][36]);
    /* REC in the middle of a bar: that bar finishes with the old code, the next one has the new */
    clear_log();
    sa_process(&g, bar_frames(&g) / 2);
    sa_drop(&g);
    CHECK(g.drop_armed, "armed while playing");
    sa_process(&g, bar_frames(&g) - bar_frames(&g) / 2);
    CHECK(LG.on[3][36] == 4, "the bar REC was pressed in: the old code, 4, got %d", LG.on[3][36]);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.on[3][36] == 8, "FAST 2 from the next bar line: 8, got %d", LG.on[3][36]);
    CHECK(!g.drop_armed && sa_pending(&g) == 0, "dropped on the bar line");

    /* REV of 4 FLOOR: still 4 a bar (symmetric), LEN 3: polymeter, 6 sixteenths in 16? (0,3 of each 3-step cycle) */
    memset(g.ed[K].mod, 0, sizeof g.ed[K].mod);
    g.ed[K].mod[0].type = SA_M_LEN;
    g.ed[K].mod[0].val = 3;                         /* the first 3 sixteenths (a kick on 0) looped: a kick every 3 */
    sa_drop(&g);
    run_bars(&g, 1);                                /* (the drop's bar) */
    clear_log();
    run_bars(&g, 3);                                /* 48 sixteenths: a kick every 3 -> 16 */
    CHECK(LG.on[3][36] == 16, "LEN 3: a kick every 3 sixteenths, 16 in 3 bars, got %d", LG.on[3][36]);

    /* EUCLID 5/16 */
    g.ed[K].mod[0].type = SA_M_EUCLID;
    g.ed[K].mod[0].val = 5;
    sa_drop(&g);
    run_bars(&g, 1);
    clear_log();
    run_bars(&g, 2);
    CHECK(LG.on[3][36] == 10, "EUCLID 5: 5 a bar, got %d", LG.on[3][36]);

    /* THIN 50 % leaves some, not all */
    g.ed[K].mod[0].type = SA_M_FAST;
    g.ed[K].mod[0].val = 4;
    g.ed[K].mod[1].type = SA_M_THIN;
    g.ed[K].mod[1].val = 5;
    sa_drop(&g);
    run_bars(&g, 1);
    clear_log();
    run_bars(&g, 4);
    CHECK(LG.on[3][36] > 10 && LG.on[3][36] < 54, "FAST 4 THIN 50: between, got %d", LG.on[3][36]);

    /* the mute: at once */
    sa_mute(&g, K, true);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.on[3][36] == 0, "muted: silent, got %d", LG.on[3][36]);
    sa_mute(&g, K, false);

    /* CHANCE: 0 % none, 50 % some; ACCENT: the accents louder than the rest */
    g.s.live[K].cut = 0;
    clear_log();
    run_bars(&g, 2);
    CHECK(LG.on[3][36] == 0, "CHANCE 0: no kick, got %d", LG.on[3][36]);
    g.s.live[K].cut = 50;
    clear_log();
    run_bars(&g, 8);
    CHECK(LG.on[3][36] > 4 && LG.on[3][36] < 60, "CHANCE 50: some of 64, got %d", LG.on[3][36]);
    g.s.live[K].cut = 100;

    /* a synth layer follows the chord; the arpeggiator */
    sa_play(&g, false);
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    only(&g, BS);                                    /* the ROLLER bass alone */
    sa_play(&g, true);
    clear_log();
    run_bars(&g, 2);
    CHECK(LG.per_part[2] == 16, "ROLLER: 8 notes a bar on part 1, got %d", LG.per_part[2]);
    /* A minor: the bass notes are A (57 - 12 = 45 at octave 2) or its octave/fifth */
    CHECK(LG.on[2][45] > 0, "the bass plays A2 in A minor");
    g.ed[BS].amode = SA_AR_UP;
    g.ed[BS].arate = SA_RATE_32;
    t_line(&g.ed[BS], 0x0001, 16, 2);               /* one note the bar long */
    sa_drop(&g);
    run_bars(&g, 1);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.per_part[2] >= 30, "ARP 1/32 over a held note: 32 a bar, got %d", LG.per_part[2]);

    /* own patterns: a drum step added and one taken away (in the copy, dropped with REC) */
    sa_play(&g, false);
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    only(&g, K);                                    /* the kick: 4 FLOOR */
    sa_step_drum(&g, K, 4);                         /* the second kick off */
    sa_step_drum(&g, K, 14);                        /* a pickup on */
    CHECK(g.ed[K].own && g.ed[K].hits == ((1u << 0) | (1u << 8) | (1u << 12) | (1u << 14)), "drum steps: %04x",
          g.ed[K].hits);
    CHECK(g.s.code[K].hits == 0x1111, "the edit waits for REC");
    sa_drop(&g);
    sa_play(&g, true);
    clear_log();
    run_bars(&g, 2);
    CHECK(LG.on[3][36] == 8, "own kick: 4 a bar, got %d", LG.on[3][36]);
    CHECK(sa_preview(&g, &g.s.code[K], K, 0) == g.s.code[K].hits, "the preview shows the own steps");
    /* a synth layer's own notes: a key on a step, the same key again takes it off */
    sa_play(&g, false);
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    only(&g, BS);                                    /* ROLLER: notes on 2 3 6 7 10 11 14 15 */
    sa_step_note(&g, BS, 0, 48);                     /* C3 on step 1 (A minor: C is in the scale) */
    CHECK(g.ed[BS].sn[0] == 48 - 9, "the note is kept above the key (%d)", g.ed[BS].sn[0]);
    sa_step_note(&g, BS, 2, 45);                     /* step 3: A2, ROLLER's own A2 there: it goes */
    CHECK(g.ed[BS].sn[2] == SA_NO_NOTE, "the same note again: off (%d)", g.ed[BS].sn[2]);
    sa_step_note(&g, BS, 4, 49);                     /* (0.8.37) C#3, SNAP OFF (the default): as pressed */
    CHECK(g.ed[BS].sn[4] == 49 - 9, "SNAP OFF: the note as pressed (%d)", g.ed[BS].sn[4]);
    g.snap = true;                                   /* SNAP ON: C#3 not in A minor, snapped to C3 or D3 */
    sa_step_note(&g, BS, 5, 49);
    CHECK(g.ed[BS].sn[5] == 48 - 9 || g.ed[BS].sn[5] == 50 - 9, "SNAP ON: snapped to the scale (%d)", g.ed[BS].sn[5]);
    g.snap = false;
    sa_step_len(&g, BS, 0, 3);
    CHECK(g.ed[BS].sl[0] == 4, "the length: 4 sixteenths (%d)", g.ed[BS].sl[0]);
    sa_drop(&g);
    sa_play(&g, true);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.on[2][48] == 1 + (g.s.code[BS].sn[5] == 48 - 9), "the own C3 plays (%d)", LG.on[2][48]);
    CHECK(LG.on[2][49] == 1, "the C#3 as pressed plays (%d)", LG.on[2][49]);
    CHECK(LG.per_part[2] == 10, "ROLLER's 8 notes, one off, three on: 10, got %d", LG.per_part[2]);
    /* a chord layer: a key toggles the chord */
    sa_play(&g, false);
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    only(&g, ST);                                    /* STAB 2: chords on 4 and 11 */
    CHECK(sa_chordy(&g.s, &g.ed[ST]), "STAB 2 is a chord pattern");
    sa_step_note(&g, ST, 0, 60);
    CHECK(g.ed[ST].chord == ((1u << 0) | (1u << 3) | (1u << 10)), "a chord added on step 1 (%04x)", g.ed[ST].chord);
    sa_drop(&g);
    sa_play(&g, true);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.per_part[1] == 9, "three chords of three notes, got %d", LG.per_part[1]);
    /* (Overfall FM) MODE CHORD: a key of the chord its lowest note (the inversion); MODE NOTE: the chord's lowest note */
    {
        int lo0 = 127, lo1 = 127, root = g.chord_pc[0], third = g.chord_pc[1];
        for (int j = 0; j < LG.nfirst1; ++j) if (LG.first1[j] < lo0) lo0 = LG.first1[j];
        sa_play(&g, false);
        sa_step_press(&g, ST, 0, 60 + (third - 60 % 12 + 12) % 12, false);   /* (step 1: the chord from its third) */
        CHECK(((g.ed[ST].chord >> 0) & 1u) && sa_step_inv(&g.ed[ST], 0) == 1, "MODE CHORD: the third its lowest (%d)",
              sa_step_inv(&g.ed[ST], 0));
        (void)root;
        sa_drop(&g);
        sa_play(&g, true);
        clear_log();
        run_bars(&g, 1);
        for (int j = 0; j < LG.nfirst1; ++j) if (LG.first1[j] < lo1) lo1 = LG.first1[j];
        CHECK(LG.per_part[1] == 9, "still three chords of three notes, got %d", LG.per_part[1]);
        CHECK(lo1 > lo0, "the first chord from its third: its lowest higher (%d, root position's %d)", lo1, lo0);
        sa_play(&g, false);
        sa_chord_mode(&g, ST, false);
        CHECK(!sa_chordy(&g.s, &g.ed[ST]) && g.ed[ST].chord == 0 && g.ed[ST].sn[0] != SA_NO_NOTE,
              "MODE NOTE: notes where the chords were (%04x)", g.ed[ST].chord);
        sa_chord_mode(&g, ST, true);
        CHECK(sa_chordy(&g.s, &g.ed[ST]) && g.ed[ST].chord == ((1u << 0) | (1u << 3) | (1u << 10)),
              "MODE CHORD again: the chords back (%04x)", g.ed[ST].chord);
    }
    /* (Overfall FM) MODE NOTE: keys together on a step, their chord (F A C E: Fmaj7), four notes from F */
    {
        sa_play(&g, false);
        sa_chord_mode(&g, ST, false);
        int nn[4] = {65, 69, 72, 76}, root = 0;
        CHECK(sa_chord_guess(nn, 4, &root) == 3 && root == 65, "F A C E: Fmaj7 from F (root %d)", root);
        int inv[3] = {64, 67, 72};                   /* (E G C: C major, its root C) */
        CHECK(sa_chord_guess(inv, 3, &root) == 0 && root % 12 == 0, "E G C: C major (root %d)", root);
        sa_step_chord(&g, ST, 6, nn, 4);
        CHECK(((g.ed[ST].chord >> 6) & 1u) && sa_ft_get(&g.ed[ST], 6) == 3 && g.ed[ST].cmode == SA_CM_NOTE,
              "step 7: Fmaj7, its own (type %d)", sa_ft_get(&g.ed[ST], 6));
        sa_drop(&g);
        sa_play(&g, true);
        clear_log();
        run_bars(&g, 1);
        CHECK(LG.on[1][65 - 12 * 0] + LG.on[1][65 + 12] + LG.on[1][65 - 12] >= 1 && (LG.on[1][76] || LG.on[1][76 - 12] || LG.on[1][76 + 12]),
              "its F and its E heard");
        /* MY CHORDS: Fmaj7 then G, a bar each */
        sa_play(&g, false);
        g.s.harm.prog = SA_PROG_MY;
        g.s.harm.myn = 2;
        g.s.harm.bars = 1;
        g.s.harm.my[0] = (uint8_t)(5 | 3 << 4);
        g.s.harm.my[1] = (uint8_t)(7 | 0 << 4);
        g.ed_harm = g.s.harm;
        sa_play(&g, true);
        run_bars(&g, 1);
        CHECK(g.chord_nt == 4 || g.chord_nt == 3, "MY CHORDS: its notes (%d)", g.chord_nt);
        char nm[12];
        sa_chord_label(5, 3, nm, sizeof nm);
        CHECK(!strcmp(nm, "Fmaj7"), "the label: Fmaj7 (%s)", nm);
    }

    /* the gate: a held chord cut to 8ths by its volume, no new notes */
    sa_play(&g, false);
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    only(&g, ST);
    t_chord(&g.ed[ST], 0x0001, 16);                  /* the chord held the bar */
    g.ed_gate[ST].pat = 2;                           /* 8THS */
    CHECK(sa_pending(&g) == 1, "the gate is code (one layer pending)");
    sa_drop(&g);
    sa_play(&g, true);
    clear_log();
    {
        int opens = 0, closes = 0, was = -1;
        for (int i = 0; i < bar_frames(&g) * 2 / 128; ++i) {
            sa_process(&g, 128);
            int closed = g.gate_off[1] > 100, open = g.gate_off[1] < 20;
            if (open && was == 0) opens++;
            if (closed && was == 1) closes++;
            if (open) was = 1;
            if (closed) was = 0;
        }
        CHECK(opens >= 14 && closes >= 14, "8THS: open and closed 16 times in 2 bars (%d %d)", opens, closes);
        CHECK(LG.per_part[1] == 6, "the chord played twice, not retriggered by the gate (%d notes)", LG.per_part[1]);
    }
    sa_gate_step(&g, ST, 1);                         /* an own gate step */
    CHECK(g.ed_gate[ST].own && g.ed_gate[ST].mask == (0x5555 | 2), "a gate step on the keys (%04x)", g.ed_gate[ST].mask);

    /* the fixed layers: LEAD CHORD BASS on parts 0 1 2, the drums after them; a moved synth layer goes back */
    sa_init(&g, SR);
    CHECK(g.s.code[SA_L_ARP].pat == SA_PAT_OFF, "first groove: five synth slots (ARP SFX out)");
    {
        static sa_settings z;
        sa_defaults(&z);
        CHECK(!sa_tracks_of(&z), "(Overfall FM) the defaults: no track, each added by the composer");
    }
    {
        sa_settings t = g.s;
        sa_code bass = t.code[SA_L_BASS];
        t.code[SA_L_BASS] = t.code[7];
        t.code[7] = bass;
        sa_settings_fix(&t);
        CHECK(t.code[SA_L_BASS].type == SA_T_SYNTH && t.code[SA_L_BASS].part == SA_L_BASS &&
              t.code[SA_L_BASS].sound == bass.sound, "a synth layer out of place: back on its part's slot");
    }

    CHECK(sa_mod_opts(SA_T_DRUM) < sa_mod_opts(SA_T_SYNTH), "OCT only on synths");

    /* a broken record comes back in range */
    sa_settings s;
    memset(&s, 0xFF, sizeof s);
    sa_settings_fix(&s);
    int synths = 0;
    for (int l = 0; l < SA_LAYERS; ++l) synths += s.code[l].type == SA_T_SYNTH;
    CHECK(synths <= SA_SYNTHS, "fix: at most three synths, got %d", synths);
    CHECK(s.bpm <= 200 && s.harm.key < 12, "fix: ranges");

    /* a fresh groove: a kick, hats, a clap or snare; BASS on its part; CHORD stabs or a pad; LEAD mostly OFF */
    {
        static const uint16_t PB[] = {10, 11, 12}, PK[] = {20, 21}, PP[] = {30, 31, 32}, PL[] = {40, 41};
        sa_pool pool = {PB, PK, PP, PL, 3, 2, 3, 2};
        int differ = 0, gated = 0, leads = 0;
        sa_settings a, b;
        for (uint32_t seed = 1; seed <= 200; ++seed) {
            sa_random(&a, seed, &pool);
            int drums = 0, kick = 0;
            for (int l = SA_L_DRUM0; l < SA_LAYERS; ++l) {
                drums += a.code[l].type == SA_T_DRUM;
                kick += a.code[l].type == SA_T_DRUM && a.code[l].sound == SA_DV_KICK;
            }
            const sa_code *bs = &a.code[SA_L_BASS], *ch = &a.code[SA_L_CHORD], *ld = &a.code[SA_L_LEAD];
            CHECK(bs->type == SA_T_SYNTH && bs->part == SA_L_BASS && bs->sound >= 10 && bs->sound <= 12 &&
                  bs->pat == SA_PAT_OFF, "seed %u: BASS from the bass list, OFF till the composer writes it", seed);
            bool pad = ch->sound >= 30;
            CHECK(ch->type == SA_T_SYNTH && ch->part == SA_L_CHORD && (pad ? ch->sound <= 32 : (ch->sound == 20 ||
                  ch->sound == 21)), "seed %u: CHORD keys or a pad", seed);
            CHECK(ch->amode == SA_AR_OFF, "seed %u: ARP off", seed);
            CHECK(ld->type == SA_T_SYNTH && ld->part == SA_L_LEAD && (ld->sound == 40 || ld->sound == 41),
                  "seed %u: LEAD from the lead list", seed);
            leads += ld->pat == SA_PAT_OFF && !sa_tracks_of(&a);
            gated += sa_gate_on(&a.gate[SA_L_CHORD]);
            CHECK(drums >= 3 && kick == 1, "seed %u: three drums or more, one kick (%d, %d)", seed, drums, kick);
            CHECK(a.bpm >= 120 && a.bpm <= 130, "seed %u: a club tempo, %d", seed, a.bpm);
            sa_random(&b, seed, &pool);
            CHECK(!memcmp(&a, &b, sizeof a), "seed %u: the same seed, the same groove", seed);
            sa_random(&b, seed + 1, &pool);
            differ += memcmp(&a, &b, sizeof a) != 0;
        }
        CHECK(differ == 200, "each seed its own groove (%d of 200)", differ);
        CHECK(gated > 0 && leads == 200, "some gated pads (%d), every track OFF (%d)", gated, leads);

        /* a whole groove in: stopped at once, playing on the bar line; the look stays, what waited goes */
        sa_init(&g, SR);
        sa_set_sound(&g, snd, 0);
        g.s.look = 1;
        g.s.palette = 2;
        sa_random(&a, 7, &pool);
        a.look = 0;
        sa_set_arm(&g, &a);
        CHECK(!g.set_next && g.s.bpm == a.bpm && !memcmp(g.s.code, a.code, sizeof a.code), "stopped: in at once");
        CHECK(g.s.look == 1 && g.s.palette == 2, "the look and the colour stay");
        sa_random(&b, 8, &pool);
        sa_play(&g, true);
        run_bars(&g, 1);
        g.ed[0].mod[0] = sa_mod_opt(SA_T_DRUM, 1);
        sa_set_arm(&g, &b);
        CHECK(g.set_next == &b && g.s.bpm == a.bpm, "playing: armed, the old one plays on");
        run_bars(&g, 1);
        CHECK(!g.set_next && !memcmp(g.s.code, b.code, sizeof b.code) && sa_pending(&g) == 0,
              "on the bar line: in, the copy with it");
        sa_play(&g, false);
    }

    /* INTRO with no drums: BASS from bar 1, CHORD at half; no BASS either: CHORD from bar 1 */
    for (int k = 0; k < 2; ++k) {
        sa_init(&g, SR);
        sa_set_sound(&g, snd, 0);
        for (int r = 0; r < SA_DROWS; ++r) g.s.code[SA_L_DRUM0 + r].pat = g.ed[SA_L_DRUM0 + r].pat = SA_PAT_OFF;
        if (k) g.s.code[SA_L_BASS].pat = g.ed[SA_L_BASS].pat = SA_PAT_OFF;
        g.s.intro = 2;                              /* 8 bars */
        sa_play(&g, true);
        clear_log();
        run_bars(&g, 1);
        CHECK(k ? LG.per_part[1] > 0 : LG.per_part[2] > 0 && LG.per_part[1] == 0, "INTRO, no drums: bar 1 plays (%d: %d %d)",
              k, LG.per_part[2], LG.per_part[1]);
        run_bars(&g, 3);
        clear_log();
        run_bars(&g, 2);
        CHECK(LG.per_part[1] > 0, "INTRO, no drums: CHORD in at half (%d)", k);
        sa_play(&g, false);
    }

    /* the Trugschluss: a section's last four bars V7, vi or bVI, IV, V7, then home; once, in every scale and progression
     * (CHORDS OFF too); none in FREEZE or with MY CHORDS; ARC's cadence not with CHORDS OFF */
    for (int sc = 0; sc < SA_SCALES; ++sc)
        for (int pr = 0; pr < SA_PROGS; ++pr) {
            sa_init(&g, SR);
            sa_set_sound(&g, snd, 0);
            g.s.harm.key = 0, g.s.harm.scale = (uint8_t)sc, g.s.harm.prog = (uint8_t)pr, g.s.harm.bars = (uint8_t)(pr % 2 ? 4 : 1);
            sa_edit_reset(&g);
            g.trug[1] = 4;
            sa_play(&g, true);
            int root[9] = {0}, third[9] = {0}, last = -1;
            for (int k = 0; k < 20000 && g.bar < 9; ++k) {
                sa_process(&g, 128);
                if (g.bar != last && g.bar >= 0 && g.bar < 9) last = g.bar;
                if (last >= 0 && g.bar == last) root[last] = g.chord_pc[0], third[last] = (g.chord_pc[1] + 12 - g.chord_pc[0]) % 12;
            }
            CHECK(root[4] == 7 && third[4] == 4 && root[7] == 7 && third[7] == 4, "Trugschluss: V7 (%d %d: %d %d)", sc, pr, root[4], root[7]);
            CHECK(root[5] == (sc < 3 ? 8 : 9) && third[5] == (sc < 3 ? 4 : 3), "Trugschluss: vi (%d %d: %d %d)", sc, pr, root[5], third[5]);
            CHECK(root[6] == (sc == 4 ? 2 : 5), "Trugschluss: IV (%d %d: %d)", sc, pr, root[6]);
            CHECK(root[8] == 0, "Trugschluss: home after (%d %d: %d)", sc, pr, root[8]);
            sa_play(&g, false);
        }
    for (int k = 0; k < 2; ++k) {
        sa_init(&g, SR);
        sa_set_sound(&g, snd, 0);
        g.s.harm.key = 0, g.s.harm.prog = 0;
        if (k) g.s.arc = 1; else g.trug[1] = 1, g.freeze = 1;
        sa_play(&g, true);
        int off = 0;
        for (int b = 0; b < (k ? 35 : 6); ++b) { run_bars(&g, 1); off += g.chord_pc[0] != 0; }
        CHECK(off == 0, "%s: one chord (%d bars off it)", k ? "CHORDS OFF with ARC" : "FREEZE, no Trugschluss", off);
        sa_play(&g, false);
    }

    /* (0.9) MENU > REC: COUNT (which bar it starts on), STOP, QUANT, TAKE; all at 0: as before */
    for (int cnt = 0; cnt < 3; ++cnt) for (int play = 0; play < 2; ++play) for (int stop = 0; stop < 4; ++stop) for (int add = 0; add < 2; ++add) {
        sa_init(&g, SR);
        sa_set_sound(&g, snd, 0);
        if (play) { sa_play(&g, true); run_bars(&g, 2); while (g.tick < 40) sa_process(&g, 32); }
        g.rec_cnt = (uint8_t)cnt; g.rec_stop = (uint8_t)stop; g.rec_add = (uint8_t)add; g.rec_q = 1;
        uint16_t was = g.s.code[SA_L_DRUM0].hits;
        int b0 = play ? g.bar : -1, want = b0 + 1 + (cnt == 1 ? 0 : cnt == 0 ? !play : 1 + !play), len = stop == 3 ? 4 : stop;
        sa_rec(&g, SA_L_DRUM0, true);
        for (int i = 0; i < 90000 && g.rec_state != SA_REC_ON; ++i) sa_process(&g, 32);
        CHECK(g.rec_state == SA_REC_ON && g.bar == want, "REC: COUNT %d, playing %d: records from bar %d, not %d", cnt, play, g.bar, want);
        while (g.tick < 3 * SA_TPS + 1) sa_process(&g, 32);
        sa_rec_note(&g, SA_L_DRUM0, 60, 100, true);              /* (on step 3, QUANT 1/8: step 4) */
        uint16_t h = g.s.code[SA_L_DRUM0].hits;
        CHECK((h & 0x10) && !(h & 8 & ~was) && (add ? (h & was) == was : h == 0x10), "REC: QUANT 1/8, TAKE %d (%04X on %04X)", add, h, was);
        int s0 = g.bar;
        for (int i = 0; i < 300000 && g.rec_state == SA_REC_ON && g.bar < s0 + 6; ++i) sa_process(&g, 32);
        CHECK(stop ? g.rec_state == SA_REC_OFF && g.bar == s0 + len : g.rec_state == SA_REC_ON, "REC: STOP %d: bar %d from %d", stop, g.bar, s0);
        CHECK(g.s.code[SA_L_DRUM0].hits == h, "REC: over, the take as it was");
    }
    {   /* a key held when STOP ends it: to the bar's end; 1/4: onto the beat, round the bar's end */
        sa_init(&g, SR);
        sa_set_sound(&g, snd, 0);
        g.rec_cnt = 1; g.rec_stop = 1; g.rec_q = 2;
        sa_rec(&g, SA_L_LEAD, true);
        while (g.rec_state != SA_REC_ON) sa_process(&g, 32);
        while (g.tick < 11 * SA_TPS) sa_process(&g, 32);
        sa_rec_note(&g, SA_L_LEAD, g.s.harm.key + 60, 100, true);
        while (g.rec_state == SA_REC_ON) sa_process(&g, 32);
        CHECK(g.s.code[SA_L_LEAD].sn[12] == 60 && g.s.code[SA_L_LEAD].sl[12] == 4 && g.ed[SA_L_LEAD].sl[12] == 4, "REC: held to the end (%d, %d long)",
              g.s.code[SA_L_LEAD].sn[12], g.s.code[SA_L_LEAD].sl[12]);
        CHECK(g.rec_step[SA_L_LEAD][g.s.harm.key + 60] == -1, "REC: let go of");
    }
    /* CATCH: a line played along with REC off, the last whole bar of it into its track; the bar just begun not taken */
    for (int k = 0; k < 2; ++k) {
        sa_init(&g, SR);
        sa_set_sound(&g, snd, 0);
        int ly = -1;
        CHECK(sa_catch(&g, &ly) == SA_CATCH_STOPPED, "CATCH stopped: nothing");
        sa_play(&g, true);
        run_bars(&g, 1);
        CHECK(sa_catch(&g, &ly) == SA_CATCH_NONE, "CATCH, nothing played");
        sa_code dr[SA_DROWS];
        memcpy(dr, &g.s.code[SA_L_DRUM0], sizeof dr);
        int root = g.s.harm.key + 60, want[3] = {0, 4, 10};
        while (g.bar < 3) sa_process(&g, 32);
        for (int i = 0; i < 3; ++i) {
            while (g.bar == 3 && g.tick < want[i] * SA_TPS) sa_process(&g, 32);
            sa_rec_note(&g, k ? SA_L_DRUM0 : SA_L_LEAD, root + i, 100, true);
            while (g.bar == 3 && g.tick < (want[i] + 2) * SA_TPS) sa_process(&g, 32);
            sa_rec_note(&g, k ? SA_L_DRUM0 : SA_L_LEAD, root + i, 0, false);
        }
        while (g.bar < 4 || g.tick < 2) sa_process(&g, 32);
        sa_rec_note(&g, k ? SA_L_DRUM0 : SA_L_LEAD, root, 100, true);
        CHECK(sa_catch(&g, &ly) == SA_CATCH_DONE && ly == (k ? SA_L_DRUM0 : SA_L_LEAD) && g.rec_state == SA_REC_OFF, "CATCH: caught (%d)", ly);
        const sa_code *c = &g.s.code[ly];
        if (k) {
            CHECK((c->hits & 0x0411) == 0x0411 && (c->hits & dr[0].hits) == dr[0].hits, "CATCH: the kicks onto the beat (%04X)", c->hits);
            CHECK(!memcmp(&g.s.code[SA_L_DRUM0 + 1], &dr[1], sizeof dr[1] * (SA_DROWS - 1)), "CATCH: the other drums as they were");
        } else {
            int n = 0;
            for (int i = 0; i < 16; ++i) n += c->sn[i] != SA_NO_NOTE;
            CHECK(n == 3 && c->sn[0] == 60 && c->sn[4] == 61 && c->sn[10] == 62 && c->sl[4] == 2, "CATCH: the line (%d: %d %d %d, %d long)",
                  n, c->sn[0], c->sn[4], c->sn[10], c->sl[4]);
        }
        CHECK(sa_catch(&g, &ly) == SA_CATCH_NONE, "CATCH again: nothing left");
        sa_play(&g, false);
    }

    /* a drone BASS (SCIFI's): in through ARC's break, the drums out; BREAK by hand takes it out */
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    g.s.arc = 1;                                    /* 16 bars: the break from 8 */
    SA_BHOLD_SET(&g.s, true);
    sa_play(&g, true);
    run_bars(&g, 9);
    clear_log();
    run_bars(&g, 2);
    CHECK(g.arr_brk && LG.on[3][36] == 0 && LG.per_part[2] > 0, "ARC's break: the drone in, no kick (%d %d)", LG.on[3][36], LG.per_part[2]);
    sa_break(&g, true);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.per_part[2] == 0, "BREAK by hand: the drone out (%d)", LG.per_part[2]);
    sa_break(&g, false);
    sa_play(&g, false);

    /* INTRO: the kick first, the others coming in; ARC: its break, and the drop */
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    g.s.intro = 2;                                  /* 8 bars */
    g.s.arc = 1;                                    /* 16 bars */
    sa_play(&g, true);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.on[3][36] == 4 && LG.per_part[2] == 0 && LG.per_part[1] == 0, "INTRO bar 1: the kick alone (%d %d %d)",
          LG.on[3][36], LG.per_part[2], LG.per_part[1]);
    CHECK(g.sweep > 0.5f, "INTRO: the filter closed at first");
    run_bars(&g, 7);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.per_part[2] > 0 && LG.per_part[1] > 0, "after INTRO: bass and chord in");
    run_bars(&g, 8);
    clear_log();
    run_bars(&g, 2);
    CHECK(LG.on[3][36] == 0 && LG.per_part[2] == 0 && LG.per_part[1] > 0, "ARC: the break, the chord alone");
    run_bars(&g, 4);                                /* (0.8.49) the build's second half: WOBBLE; its last bar: WASH */
    CHECK(g.arr_wob && !g.arr_wash, "ARC: WOBBLE in the build's second half (bar %d)", g.bar);
    run_bars(&g, 1);
    CHECK(!g.arr_wob && g.arr_wash, "ARC: WASH on its last bar");
    run_bars(&g, 1);
    clear_log();
    run_bars(&g, 1);
    CHECK(LG.on[3][36] == 4, "ARC: the drop, the kick back");
    sa_play(&g, false);

    {   /* (1.0.2) MIDI clock in: a tick for each pulse, none without; the tempo by the pulses */
        static sa_groove m;
        sa_init(&m, SR);
        sa_set_sound(&m, snd, 0);
        m.ext = true;
        m.ext_tf = SR * 0.5f / 24.0f;               /* (120 BPM) */
        sa_play(&m, true);
        uint32_t t0 = m.tick_n;
        sa_process(&m, SR / 10);
        CHECK(m.tick_n == t0, "clock in: no pulse, no tick (%u)", (unsigned)(m.tick_n - t0));
        m.ext_credit = 24;                          /* (a beat of pulses come at once: caught up a few, the rest dropped) */
        sa_process(&m, 512);
        CHECK(m.tick_n - t0 >= 1 && m.ext_credit == 0, "clock in: the pulses ticked (%u)", (unsigned)(m.tick_n - t0));
        int32_t b0 = m.bar;
        for (int k = 0; k < 96; ++k) { m.ext_credit++; sa_process(&m, 256); }   /* (a bar of pulses, one by one) */
        CHECK(m.bar == b0 + 1, "clock in: 96 pulses, a bar (%d)", (int)(m.bar - b0));
        m.ext = false;
        m.s.bpm = 120;
        uint32_t t1 = m.tick_n;
        sa_process(&m, (int)(SR * 0.5f));
        CHECK(m.tick_n - t1 >= 23 && m.tick_n - t1 <= 25, "clock INT: its own 24 to a beat (%u)", (unsigned)(m.tick_n - t1));
    }

    /* own lines with every modifier, two bars: no crash, notes within the bar */
    sa_init(&g, SR);
    sa_set_sound(&g, snd, 0);
    sa_play(&g, true);
    for (int t = SA_T_DRUM; t <= SA_T_SYNTH; ++t) {
        uint32_t rs = 12345u;
        for (int pi = 0; pi < 24; ++pi)
            for (int mi = 0; mi < sa_mod_opts(t); mi += 3) {
                rs = rs * 1664525u + 1013904223u;
                uint16_t bits = (uint16_t)(rs >> 9);
                g.ed[3].part = t == SA_T_DRUM ? SA_PART_DRUMS : 0;
                if (t == SA_T_DRUM) t_drum(&g.ed[3], bits);
                else { g.ed[3].type = SA_T_SYNTH; t_line(&g.ed[3], bits, 1 + pi % 4, 3 + pi % 3); g.ed[3].chord = (uint16_t)(bits & 0x0101); }
                g.ed[3].mod[0] = sa_mod_opt(t, mi);
                g.ed[3].mod[1] = sa_mod_opt(t, (mi * 7) % sa_mod_opts(t));
                g.ed[3].amode = (uint8_t)(pi % SA_AR_MODES);
                (void)sa_preview(&g, &g.ed[3], 3, 1);
                sa_drop(&g);
                run_bars(&g, 1);
            }
    }
    CHECK(g.nheld <= SA_HELD, "held in range");

    {   /* no diminished chord in any scale or progression (dorian's VI, major's VII, minor's ii: the chord a third down) */
        static sa_groove h;
        int dim = 0;
        char where[48] = "";
        for (int sc = 0; sc < SA_SCALES; ++sc)
            for (int pr = 0; pr < SA_PROGS; ++pr) {
                sa_init(&h, SR);
                sa_set_sound(&h, snd, 0);
                h.ed_harm.key = 7, h.ed_harm.scale = (uint8_t)sc, h.ed_harm.prog = (uint8_t)pr, h.ed_harm.bars = 1;
                sa_drop(&h);
                sa_play(&h, true);
                for (int b = 0; b < 4; ++b) {
                    run_bars(&h, 1);
                    if (strstr(h.chord_name, "dim")) { dim++; snprintf(where, sizeof where, "%d/%d %s", sc, pr, h.chord_name); }
                }
            }
        CHECK(dim == 0, "no diminished chords (%d, %s)", dim, where);
    }
    {   /* no ride, no crash: PERC lists its own percussion; a stored ride or crash is the tambourine */
        uint8_t v[16];
        int n = sa_row_voices(SA_DR_PERC, v), cym = 0;
        for (int i = 0; i < n; ++i) cym |= v[i] == SA_DV_RIDE || v[i] == SA_DV_CRASH;
        static sa_settings z;
        sa_defaults(&z);
        z.code[SA_L_DRUM0 + SA_DR_PERC].sound = SA_DV_CRASH;
        sa_settings_fix(&z);
        CHECK(!cym && n == 6 && z.code[SA_L_DRUM0 + SA_DR_PERC].sound == SA_DV_TAMB && sa_dv_gm(SA_DV_TAMB) == 82 &&
                  !strcmp(sa_row_name(SA_DR_PERC), "PERC"),
              "PERC: %d drums, no cymbal; a stored crash is the tambourine", n);
    }

    /* (Overfall FM) PHRASE gone; EVOLVE */
    {
        static sa_groove h;
        sa_init(&h, SR);
        sa_set_sound(&h, snd, 0);
        only(&h, BS);
        t_line(&h.s.code[BS], 0xFFFF, 1, 2);        /* a note every sixteenth */
        sa_edit_reset(&h);
        int nb[8];
        sa_play(&h, true);
        for (int b = 0; b < 8; ++b) { clear_log(); run_bars(&h, 1); nb[b] = LG.per_part[2]; }
        CHECK(nb[3] == nb[0] && nb[7] == nb[4] && nb[1] == nb[0], "(Overfall FM) PHRASE gone: every bar as written (%d %d %d %d)",
              nb[0], nb[1], nb[2], nb[3]);
        h.s.phrase = 1;
        for (int b = 0; b < 4; ++b) { clear_log(); run_bars(&h, 1); nb[b] = LG.per_part[2]; }
        CHECK(nb[3] == nb[0], "PHRASE OFF: every bar the same (%d %d)", nb[0], nb[3]);
        {   /* (Overfall FM) EVOLVE as Overfall's: on every 4 bars a track written anew, nothing left waiting; OFF: none */
            static sa_settings rz;
            sa_random(&rz, 11, &(sa_pool){0});
            sa_compose_settings(&rz, 11, (uint8_t)((1u << SA_TRACKS) - 1u));
            rz.evolve = 0;
            h.s = rz;
            sa_edit_reset(&h);
            run_bars(&h, 8);
            CHECK(!memcmp(h.s.code, rz.code, sizeof rz.code), "EVOLVE OFF: 8 bars, nothing new");
            h.s.evolve = 1;
            int news = 0;
            for (int k = 0; k < 4; ++k) {
                sa_settings before = h.s;
                run_bars(&h, 4);
                news += memcmp(h.s.code, before.code, sizeof before.code) != 0;
            }
            CHECK(news >= 3 && !memcmp(h.ed, h.s.code, sizeof h.ed), "EVOLVE LIGHT: new on %d of 4 phrases, nothing waiting", news);
            /* (0.9.3) CHORDS: OFF not by hand: MORE brings two, later four, never OFF again; by hand, on LIGHT, over notes
             * of yours, MY CHORDS: as they are */
            int grew = 0, full = 0;
            for (int ahead = 0; ahead < 2; ++ahead) for (int seed = 1; seed <= 12; ++seed) for (int w = 0; w < 6; ++w) {
                sa_random(&rz, (uint32_t)seed, &(sa_pool){0});
                sa_compose_settings(&rz, (uint32_t)seed, (uint8_t)((1u << SA_TRACKS) - 1u));
                rz.evolve = w == 2 ? 1 : 2;
                rz.arc = rz.intro = 0;
                rz.harm.prog = w == 4 ? SA_PROG_MY : w == 5 ? 9 : 0;
                rz.harm.myn = 3;
                rz.ch_grow = w == 0 || w == 2 || w == 3;
                if (w == 3) rz.code[SA_L_BASS].sn[0] = 0, rz.code[SA_L_BASS].chord &= (uint16_t)~1u;   /* (a note by hand) */
                sa_init(&h, 44100);
                h.s = rz;
                sa_edit_reset(&h);
                if (w == 3) h.u_keep[SA_L_BASS] = 1;             /* (as an edit or REC marks it) */
                sa_play(&h, true);
                int prev = rz.harm.prog, steps = 0;
                for (int b = 0; b < 160; ++b) {
                    if (ahead) sa_evolve_prep(&h);
                    run_bars(&h, 1);
                    int p = h.s.harm.prog;
                    if (p == prev) continue;
                    steps++;
                    if (w == 0 && steps == 1) { CHECK(p == 1 || p == 2, "first two chords (%d)", p); grew++; }
                    if (w == 0 && steps == 2) { CHECK(p == 4 || p == 5 || p == 6 || p == 8 || p == 9, "then four (%d)", p); full++; }
                    CHECK(p != 0 && p < SA_PROGS && p == h.ed_harm.prog, "never OFF again (%d)", p);
                    prev = p;
                }
                if (w >= 1 && w <= 4) CHECK(!steps, "case %d: the chords stay (%d)", w, prev);
                if (w == 5) CHECK(steps, "a progression: others now and then");
            }
            CHECK(grew == 24 && full == 24, "EVOLVE MORE: chords in (%d, %d of 24)", grew, full);
            /* a sustained bass, chords and an ARP (AMBIENT's): every turn changes notes, written ahead or not */
            for (int ahead = 0; ahead < 2; ++ahead) {
                sa_random(&rz, 5, &(sa_pool){0});
                SA_BEAT_SET(&rz, SA_DS_AUTO, SA_BS_SUSTAIN);
                sa_compose_settings(&rz, 5, 0x16);
                rz.evolve = 1;
                h.s = rz;
                sa_edit_reset(&h);
                sa_evolve_stale(&h);
                int same = 0;
                for (int k = 0; k < 24; ++k) {
                    sa_settings before = h.s;
                    for (int b = 0; b < 4; ++b) { if (ahead) sa_evolve_prep(&h); run_bars(&h, 1); }
                    same += !memcmp(h.s.code, before.code, sizeof before.code);
                }
                CHECK(same == 0, "EVOLVE: a turn always changes something (%d of 24 did not, ahead %d)", same, ahead);
            }
            /* written ahead: the groove's own instruments, never those of the one before (or before a new INSTR) */
            for (int k = 0; k < 2; ++k) {
                for (int l = 0; l < 3; ++l) h.s.code[l].sound = (uint16_t)(k ? 7 + l : 3 + l);
                sa_edit_reset(&h);
                sa_evolve_stale(&h);
                for (int b = 0; b < 40; ++b) { sa_evolve_prep(&h); run_bars(&h, 1); }
                CHECK(h.s.code[0].sound == (k ? 7 : 3) && h.s.code[1].sound == (k ? 8 : 4) && h.s.code[2].sound == (k ? 9 : 5),
                      "EVOLVE keeps the instruments (%d: %d %d %d)", k, h.s.code[0].sound, h.s.code[1].sound, h.s.code[2].sound);
            }
            h.s.evolve = 0;
        }
        {   /* (1.0.3) a fresh groove keeps A/B, EVOLVE, PHRASE, ARC and MANUAL as they are when it comes in (turned on
             * while it waits: on too); a set brings its own */
            static sa_groove m;
            static sa_settings nx, st;
            sa_init(&m, SR);
            sa_set_sound(&m, snd, 0);
            sa_play(&m, true);
            run_bars(&m, 1);
            sa_random(&nx, 12, &(sa_pool){0});
            nx.evolve = 0, nx.phrase = 0;
            m.set_keep = true;
            sa_set_arm(&m, &nx);
            m.s.evolve = 2, m.s.phrase = 1;         /* (turned on while it waits) */
            run_bars(&m, 1);
            CHECK(m.s.bpm == nx.bpm && m.s.evolve == 2 && m.s.phrase == 1,
                  "a fresh groove in: EVOLVE, PHRASE as they were (%d %d)", m.s.evolve, m.s.phrase);
            sa_random(&st, 13, &(sa_pool){0});
            st.evolve = 0;
            sa_set_arm(&m, &st);                    /* (a set: set_keep off) */
            run_bars(&m, 1);
            CHECK(m.s.bpm == st.bpm && m.s.evolve == 0, "a set in: its own EVOLVE");
        }
        {   /* (0.8.42) MANUAL: the bass plays as it is: no PHRASE, not B's line, not held out by INTRO, no NEW */
            static sa_groove m;
            sa_init(&m, SR);
            sa_set_sound(&m, snd, 0);
            only(&m, BS);
            t_line(&m.s.code[BS], 0xFFFF, 1, 2);    /* a note every sixteenth */
            m.s.intro = 2;                          /* (8 bars: the bass in at 4) */
            m.s.live[BS].hand = 1;
            sa_edit_reset(&m);
            sa_play(&m, true);
            int nm[4];
            for (int b = 0; b < 4; ++b) { clear_log(); run_bars(&m, 1); nm[b] = LG.per_part[2]; }
            CHECK(nm[0] == 16 && nm[3] == nm[0], "MANUAL: in from bar 1 through INTRO, bar 4 as bar 1 (%d %d)", nm[0], nm[3]);
            m.s.evolve = 2;
            uint8_t pat = m.s.code[BS].pat;
            run_bars(&m, 8);
            CHECK(m.s.code[BS].pat == pat, "MANUAL: EVOLVE leaves it");
            m.s.evolve = 0;
        }
        sa_settings z;
        sa_random(&z, 7, &(sa_pool){0});
        CHECK(z.chx == SA_CX_TRIADS && z.abauto == 0, "(Overfall FM) PART A/B gone: its fields 0; CHORD TRIADS");
    }

    {   /* (Overfall FM) the tracks: built up from none; ARP and SFX on their own parts (4, 5), muted silent */
        static sa_groove t;
        sa_init(&t, SR);
        sa_set_sound(&t, snd, 0);
        for (int k = 0; k < SA_TRACKS; ++k) sa_track_remove(&t, k);
        CHECK(sa_tracks_of(&t.s) == 0, "EMPTY: no track (%02x)", sa_tracks_of(&t.s));
        for (int k = 0; k < SA_TRACKS; ++k) CHECK(!sa_track_in(&t, k), "EMPTY: track %d out", k);
        sa_play(&t, true);
        clear_log();
        run_bars(&t, 2);
        CHECK(LG.total_on == 0, "no tracks: silent (%d notes)", LG.total_on);
        t.s.sp[SA_PART_ARP].az = -14;
        t.s.sp[SA_PART_ARP].move = 1;
        sa_track_add(&t, SA_TK_ARP, 5);
        CHECK(t.s.sp[SA_PART_ARP].az == 0 && t.s.sp[SA_PART_ARP].move == 0, "a track added: in the middle, still");
        CHECK(sa_tracks_of(&t.s) == 1u << SA_TK_ARP && t.s.code[SA_L_ARP].part == SA_PART_ARP, "ARP in, on its part");
        clear_log();
        run_bars(&t, 2);
        CHECK(LG.per_part[SA_PART_ARP] >= 8 && LG.total_on == LG.per_part[SA_PART_ARP], "ARP plays on part 4 alone (%d of %d)",
              LG.per_part[SA_PART_ARP], LG.total_on);
        sa_track_add(&t, SA_TK_SFX, 6);
        sa_ef_set(&t.s, SA_PART_DRUMS, SA_EF_FUZZ);
        sa_track_add(&t, SA_TK_DRUMS, 7);
        CHECK(sa_ef(&t.s, SA_PART_DRUMS) == SA_EF_OFF, "a track added: no EFFECT of the one before");
        clear_log();
        run_bars(&t, 4);
        CHECK(LG.per_part[SA_PART_SFX] >= 1 && LG.per_part[SA_PART_SFX] <= 4, "SFX now and then on part 5 (%d)", LG.per_part[SA_PART_SFX]);
        CHECK(LG.per_part[SA_PART_DRUMS] > 8, "DRUMS in (%d)", LG.per_part[SA_PART_DRUMS]);
        sa_mute(&t, SA_L_ARP, true);
        clear_log();
        run_bars(&t, 2);
        CHECK(LG.per_part[SA_PART_ARP] == 0 && LG.per_part[SA_PART_DRUMS] > 0, "ARP muted: none of its notes (%d)",
              LG.per_part[SA_PART_ARP]);
        sa_mute(&t, SA_L_ARP, false);
        t.solo = 1u << SA_PART_SFX;
        clear_log();
        run_bars(&t, 4);
        CHECK(LG.total_on == LG.per_part[SA_PART_SFX] && LG.total_on > 0, "SOLO SFX: it alone (%d of %d)", LG.per_part[SA_PART_SFX],
              LG.total_on);
        t.solo = 0;
        sa_track_remove(&t, SA_TK_DRUMS);
        CHECK(!sa_track_in(&t, SA_TK_DRUMS) && sa_tracks_of(&t.s) == (1u << SA_TK_ARP | 1u << SA_TK_SFX), "DRUMS out at once");
        sa_settings z = t.s;
        sa_settings_fix(&z);
        CHECK(sa_tracks_of(&z) == sa_tracks_of(&t.s) && z.code[SA_L_SFX].part == SA_PART_SFX, "fix keeps ARP and SFX");
        for (uint32_t sd = 1; sd < 200; ++sd) {
            uint8_t m = sa_tracks_pick(sd);
            int n = 0;
            for (int k = 0; k < SA_TRACKS; ++k) n += (m >> k) & 1u;
            CHECK(n >= 3 && (m & 0x0Eu), "a fresh groove's tracks: three or more (%02x)", m);
            if (n < 3) break;
        }
        sa_settings c;
        sa_random(&c, 3, &(sa_pool){0});
        sa_compose_settings(&c, 9, 1u << SA_TK_BASS | 1u << SA_TK_ARP);
        CHECK(sa_tracks_of(&c) == (1u << SA_TK_BASS | 1u << SA_TK_ARP), "COMPOSE: the tracks asked (%02x)", sa_tracks_of(&c));
        CHECK(c.code[SA_L_ARP].amode != SA_AR_OFF && c.code[SA_L_ARP].chord, "the composed ARP: a chord, arpeggiated");
    }

    {   /* (Overfall FM) ARC's cadence: the build's last bar V7, the drop i, the next cycle's drop VI (Trugschluss), then i */
        static sa_groove a;
        sa_init(&a, SR);
        sa_set_sound(&a, snd, 0);
        a.s.intro = 0;
        a.s.arc = 1;                                /* (16 bars) */
        a.s.harm.prog = 1;                          /* (i VI) */
        a.s.harm.scale = 0;
        sa_play(&a, true);
        int deg[50];
        char nm[50][8];
        for (int b = 0; b < 50; ++b) {
            run_bars(&a, 1);
            deg[b] = a.chord_deg;
            snprintf(nm[b], sizeof nm[b], "%s", a.chord_name);
        }
        int b0 = a.bar - 49;                        /* (the bar the first one was) */
        #define AT(x) ((x) - b0)
        CHECK(AT(15) >= 0 && deg[AT(15)] == 4 && strchr(nm[AT(15)], '7'), "ARC: the build's last bar V7 (%d %s)", deg[AT(15)], nm[AT(15)]);
        CHECK(deg[AT(16)] == 0, "ARC: the first drop home, i (%d)", deg[AT(16)]);
        CHECK(deg[AT(31)] == 4 && deg[AT(32)] == 5 && deg[AT(33)] == 0, "ARC: the next V7, VI (Trugschluss), then i (%d %d %d)",
              deg[AT(31)], deg[AT(32)], deg[AT(33)]);
        #undef AT
    }

    /* the pump's grids (BEAT, 8THS, OFF) on the sequencer's own beats: after a tempo change, in odd time signatures */
    {
        static const struct { int bpm; const char *meter; } M[] = {
            {120, "4/4"}, {121, "4/4"}, {174, "4/4"}, {128, "7/8 2+2+3"}, {110, "6/8"}, {97, "5/8 3+2"}};
        for (int src = SA_PS_BEAT; src <= SA_PS_OFF; ++src) {
            sa_init(&g, SR);
            sa_set_sound(&g, snd, 0);
            g.s.pump = 100;
            g.s.pl[0] = (sa_pumpl){100, 0, (uint8_t)src, 1};
            sa_play(&g, true);
            for (int i = 0; i < 6; ++i) {
                g.s.bpm = (uint8_t)M[i].bpm;
                for (int m = 0; m < SA_METERS; ++m)
                    if (!strcmp(sa_meter_name(m), M[i].meter)) g.s.meter = (uint8_t)m;
                sa_process(&g, (int)(SR * 31.0f));
                int wrong = 0, seen = 0;
                for (int b = 0; b < (int)SR * 8 / 64; ++b) {
                    sa_process(&g, 64);
                    if (g.tick % SA_TPS != 1) continue;           /* a tick into a sixteenth: held down, if it is one of its */
                    int st = g.tick / SA_TPS;
                    bool beat = (sa_meter_beats(g.s.meter) >> st) & 1u;
                    bool hit = src == SA_PS_BEAT ? beat : src == SA_PS_8THS ? st % 2 == 0 : st % 2 == 0 && !beat;
                    if (hit) { seen++; wrong += g.duck[0] < 60; }
                    else wrong += g.duck[0] > 60;
                }
                CHECK(seen && !wrong, "the pump's source %d at %d BPM in %s (%d blocks wrong)", src, M[i].bpm, M[i].meter, wrong);
            }
            sa_play(&g, false);
        }
    }

    if (fails) { printf("sa_layer_test: %d failed\n", fails); return 1; }
    printf("sa_layer_test: all passed\n");
    return 0;
}
