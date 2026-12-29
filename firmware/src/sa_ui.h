/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM screen and controls: Overfall FM's screens on Felucca's drawing (gfx.c: canvas, fonts, palettes, icons), in the
 * family's frame (the header, four knob cards, the panel, the footer). Compiled after gfx.c in one unit (the firmware's
 * felucca.c through sa_fw.c, or a host test).
 *
 * The layers (0.7), always there, each can be OFF: LEAD, CHORD, BASS (a synth part each) and DRUMS (every drum on the
 * kit). HOME shows them all playing. On a layer the FX button turns through its pages, from its home page; another
 * layer always opens on its home page.
 *
 * The controls
 *   SELECT     the tempo, everywhere
 *   PRESETS    HOME, LEAD, CHORD, BASS, DRUMS
 *   ALGORITHM  the pattern of the layer (OFF first; a drum: OFF, then REMOVE; + ADD: which drum). Waits for SEQ
 *   KNOB 1..4  HOME: FILTER FEEL PUMP SPACE (FX: RESO WIDTH). A synth layer's pages: its home CUTOFF RESO DRIVE ENV (at once);
 *              SOUND (TYPE, SOUND, PUMP: at once); ARP (MODE RATE RANGE GATE); PAN (at once); 3D (MODE: OFF FIXED
 *              ORBIT RANDOM FLY, ANGLE or RATE, HEIGHT, DISTANCE: at once, headphones); PUMP (DEPTH RELEASE SOURCE ON, at once); GATE; MOD (the
 *              four modifiers); MIX (MUTE, LEVEL: at once). DRUMS: DRUM LEVEL ACCENT CHANCE; KIT (KIT TUNE TONE DECAY);
 *              MOD; MIX
 *   FX         a layer: its next page (the last: back to its home)
 *   SEQ        drop what waits (pattern, steps, modifiers, ARP, GATE, the key): playing, on the next bar line
 *   REC        step recording on a layer, on and off: a synth layer's steps (KNOB 1 the step, KNOB 2 its length, a
 *              key its note), a drum's 16 steps on the lowest keys, on GATE the gate's steps
 *   PLAY       start / stop
 *   SCL        the KEY page (KEY SCALE CHORDS BARS), again: back
 *   SAVE       SETS (eight sets and LAST), again: back
 *   EDIT       a layer's pattern editor: KNOB 1 the step, KNOB 2 FILL (CURR, the pattern as it was, or a ready fill:
 *              a line, a drum fill), KNOB 3 its LENGTH (a drum: its HIT); REC: a key writes the step (a drum: the 16
 *              lowest keys its steps, lit); again: back
 *   ENV        held: a drum fill from the next beat, in place of the drums, a different one each time (ROLL SNARE
 *              BUILD TOMS STUTTER); let go: the groove again
 *   ARP        held: BREAK, the drums and the bass out at once; let go: back in on the next 1
 *   LFO        held: SWEEP, the whole mix's filter closing over two bars; let go: open at once
 *   GLO        GLOBAL, each press its next page: the MIXER (LEAD CHORD BASS DRUMS: their VOLUME), their MUTE, their
 *              SOLO, STYLE INTRO ARC (SEQ: a fresh groove in the STYLE, on the 1); past the last: back
 *   HOME       HOME; held: MENU (colour, look)
 *   keys       the layer open, live (HOME: LEAD), snapped to the scale; REC: its steps. Music and steps only
 *   OCT- OCT+  the keys' octave */
#ifndef SA_UI_H
#define SA_UI_H

#include <stdbool.h>
#include <stdint.h>
#include "sa_layer.h"

enum { SV_K_MASTER, SV_K_SELECT, SV_K_PRESETS, SV_K_ALGO, SV_K1, SV_K2, SV_K3, SV_K4, SV_KNOBS };
enum {
    SV_B_FX, SV_B_SCL, SV_B_ENV, SV_B_LFO, SV_B_EDIT, SV_B_GLO,
    SV_B_HOME, SV_B_SAVE, SV_B_ARP, SV_B_SEQ, SV_B_PLAY, SV_B_REC,
    SV_B_OCTDN, SV_B_OCTUP, SV_BUTTONS
};
enum { SV_PG_MAIN, SV_PG_LAYER, SV_PG_KEY, SV_PG_MENU, SV_PG_SETS, SV_PG_MIXER, SV_PG_EDIT, SV_PG_WIZ, SV_PG_START, SV_PAGES };   /* (WIZ: Overfall FM's NEW SONG) */
enum { SV_V_HOME, SV_V_LEAD, SV_V_CHORD, SV_V_BASS, SV_V_ARP, SV_V_SFX, SV_V_DRUMS, SV_VIEWS };   /* what PRESETS turns
                                                                                       * through (the synths LEAD..SFX) */
#define SV_V_TRACKS SV_VIEWS                  /* (Overfall FM) HOME's last row, TRACKS: a track in or out (not a view) */
enum { SVP_HOME, SVP_SOUND, SVP_ARP, SVP_PAN, SVP_GATE, SVP_MOD, SVP_MIX, SVP_KIT, SVP_3D, SVP_PUMP, SVP_HAND,
       SVP_TRACK, SVP_FEEL, SVP_FEEL2, SVP_SPACE, SVP_MOVE,
       SVP_DSTEPS, SVP_DKIT,                        /* (Overfall FM) DRUM EDIT's (SEQ on DRUMS' SOUND) */
       SVP_EFFECT,                                 /* (Overfall FM) EFFECT: one a track, its picture */
       SVP_INSTR,                                  /* (0.7) INSTRUMENT: the list, by KIND and MOOD */
       SVP_LFO,                                    /* (0.9) LFO: one a track, not on DRUMS */
       SVP_MINE,                                   /* (0.9) SAVE, in SOUND EDIT */
       SVP_PX0 };                                   /* (Overfall FM) SVP_PX0 + r: SOUND's row r (sa_px.h), the sound's engine's */  /* (Overfall FM) TRACK: INSTR VOLUME TRANSPOSE VARIATION; FEEL's two pages */  /* a layer's pages (FX) */
#define ML_N 16                           /* MIDI LEARN: the CCs it keeps */
enum { ML_OFF, ML_PICK, ML_WAIT };       /* LEARN: off, for a knob to be turned, for a CC */
enum { SV_GLUE_OFF, SV_GLUE_SOFT, SV_GLUE_FULL, SV_GLUES };   /* sa_master.c */
typedef struct { uint8_t cc, part, param, pad; uint16_t pid; } sv_ml;   /* param 0: none; pid: SOUND EDIT's, engine << 8 | which */
#define SV_KEY_LO 53                      /* F3: the FM-1's lowest key */
#define SV_KEY_HI 79                      /* G5 */

/* SETS: eight grooves in the flash (the glue keeps them; the screen shows what each holds and asks for the action) */
#define SV_SETS 8
#define SV_LAST SV_SETS                       /* the ninth slot: the last groove, kept by itself (LOAD only) */
#define SV_SLOTS (SV_SETS + 1)
enum { SV_SA_LOAD, SV_SA_STORE, SV_SA_CLEAR, SV_SA_SONGW, SV_SA_COMPW, SV_SA_ACTS, SV_SA_STYLE = 9, SV_SA_LIVE = 10,
       SV_SA_TEMPO = 13, SV_SA_SONG = 14, SV_SA_COMPOSE = 15,
       SV_SA_EMPTY = 16, SV_SA_SSAVE = 17, SV_SA_SLOAD = 18, SV_SA_DEMO = 19, SV_SA_UNDO = 20 };   /* (SSAVE SSLOAD: MENU > SESSIONS) */   /* (SONGW COMPW: PATTERNS' actions that
                                                    * open NEW SONG; SONG: STEP BY STEP, COMPOSE: an empty groove) */   /* (Overfall FM) TEMPO: a pattern's own tempo or SAME */   /* (STYLE, LIVE, STYLE MIX:
                                                                                                  * GLO's pages) */
/* (0.9) MINE: sounds of your own: an instrument, SOUND EDIT's edits of it, SOUND's four knobs, a name. A groove keeps the
 * instrument and the edits themselves, so what it plays stays as it was whatever happens here. Kept in the flash by
 * sa_fw.c (sa_mine_*); SV_MINE of them, then a plain one an engine to start from */
#define SV_MINE 32
#define SV_MINE_NEW 5
#define SV_MINE_NAME 10
typedef struct { uint16_t snd; uint8_t used, v[22], live[4]; char name[SV_MINE_NAME + 1]; } sv_mine_t;
typedef struct {
    uint8_t used, bpm, key, scale, kit, nsyn;
    uint16_t snd[SA_SYNTHS];                          /* its synth layers' sounds */
    uint8_t wait;                                     /* stored while playing: written once stopped */
    uint8_t own_bpm;                                  /* (Overfall FM) the pattern brings its tempo (else SAME) */
} sv_set_info;
/* (Overfall FM, as Overfall's MENU > SESSIONS) a session: the groove playing, its eight PATTERNS and the CHAIN's song,
 * eight of them in the flash; what each holds, for its row (the glue fills it) */
#define SV_SESS 8
typedef struct { uint8_t used, bpm, key, scale, style; } sv_ss_info;

/* MOVES (0.8.5): tap OCT- OCT+ EDIT REC as ever; held past SV_MOVE_MS, a live move while held (the glue plays them):
 * OCT- WASH (everything into the reverb; back dry on the next 1), OCT+ THROW (into the delay, the echoes ring out),
 * EDIT STOP (a tape stop), REC WOBBLE (the synth layers' filter on the eighths) */
enum { SV_MV_WASH, SV_MV_THROW, SV_MV_STOP, SV_MV_WOBBLE, SV_MOVES };
#define SV_MOVE_MS 300
#define SV_NEW_MS 1000
#define SV_EDIT_HOLD 500                  /* (Overfall FM) EDIT: a key held this long takes its step's note off */
#define SV_EH 8                           /* .. the keys (and MIDI notes) held at once it follows */

/* SONG (GLO's 5th page): up to eight steps, each a set for a number of bars, played in turn round and round
 * while SONG is ON (the glue loads each on its bar line); kept with the preferences */
#define SV_STEPS 8
#define SV_SONG_BARS 5                        /* 4 8 16 32 64 */
typedef struct {
    uint8_t set[SV_STEPS];                    /* 0: END (nothing), 1..8 the set */
    uint8_t bars[SV_STEPS];                   /* 0..4: 4 8 16 32 64 bars */
    uint8_t on, pad[3];
} sv_song;
int sv_song_bars(int i);
void sv_song_default(sv_song *s);

typedef struct {
    sa_groove *g;
    int page;
    int view;                             /* SV_V_*: the layer open (HOME: none) */
    int fx;                               /* the page of it FX turned to (0: its home) */
    uint8_t dfx;                          /* (Overfall FM) DRUM EDIT: the DRUMS page EDIT opened it on (back to it) */
    bool sedit;                           /* (Overfall FM) SOUND EDIT: the engine's own pages (FX turns them, HOME back);
                                           * on DRUMS: DRUM EDIT (STEPS, KIT) */
    int8_t dhold;                         /* (Overfall FM) DRUM EDIT: the step a white key holds (-1 none) */
    bool dhold_used;                      /* (a knob turned while it was held: no toggle on letting go) */
    int16_t dhold_ms;
    bool rec;                             /* REC: step recording */
    int layer;                            /* the layer's slot (DRUMS: the drum picked; -1: + ADD) */
    int drow;                             /* DRUMS: the row picked (the last one: + ADD) */
    int back;                             /* the page KEY goes back to */
    int mback;                            /* the page the MIXER goes back to */
    int start_pick;                       /* (Overfall FM) the start page's row: NEW EMPTY GROOVE LOAD GENERATE COMPOSE STEP BY STEP */
    int wz_style, wz_key, wz_bpm, wz_meter, wz_mode;   /* (Overfall FM) NEW SONG: STYLE KEY TEMPO METER; 0 STEP BY STEP, 1 COMPOSE */
    int wz_ds, wz_bs;                     /* (Overfall FM) the wizard's BEAT and BASS LINE: 0 the style's, else SA_DS_* / SA_BS_* */
    int wz_step, wz_scale, wz_kit, wz_prog;           /* (Overfall FM) its step (SV_WZ_*), SCALE, KIT, CHORDS */
    int wz_snd[3];                                    /* (Overfall FM) BASS CHORDS LEAD sounds (sa_sounds.h) */
    uint32_t take[1 + SA_TRACKS];         /* (Overfall FM) the take each plays (GROOVE, then SA_TK_*): random, its seed;
                                          * DENSITY writes the same take sparser or busier */
    uint32_t rng;                         /* (Overfall FM) the takes' random numbers */
    int hsel;                             /* (Overfall FM) HOME's row picked (PRESETS): 0 GROOVE, then the groove's tracks
                                           * (DRUMS BASS CHORDS LEAD ARP SFX, those it has), then TRACKS */
    int tk_pick;                          /* (Overfall FM) ADD TRACK: the track picked (SA_TK_*) */
    int mix_off;                          /* (Overfall FM) the MIXER's track picked (SA_TK_*), PRESETS moves it */
    int del_arm, del_ms;                  /* (Overfall FM) FX held on a track: armed (track + 1), an FX within del_ms deletes */
    int home2;                            /* HOME's page (FX turns them): 0 FILTER FEEL PUMP SPACE, 1 SPACE (RESO, WIDTH),
                                           * 2 PARTS (PHRASE, A/B, EVOLVE), 3 VIEW (HOME again: the scopes, what comes),
                                           * 4 ADD TRACK (Overfall FM: the GROOVE's last page; ENV opens it) */
    bool menu_rec;                        /* (0.9) MENU > REC, after MIDI (menu2 still on) */
    bool menu2;                           /* MENU's second page (FX): MIDI */
    bool menu3;
    bool start_held;                      /* (Overfall FM) the start page from HOME held: HOME then goes to MENU */                           /* (Overfall FM) MENU's third page: SYSTEM, the 2ND CORE */
    int cpu2, cpu2_run;                   /* (Overfall FM) 2ND CORE: ON (from the next power-on; the glue keeps it), running now */
    uint8_t clock_ext;                    /* (1.0.2) MENU's CLOCK: 0 INT (Overfall FM's, sent out), 1 EXT (follows MIDI in) */
    uint8_t clock_in;                     /* (the glue: EXT, a clock coming in this last second) */
    uint8_t midi_ch[SA_PARTS];            /* MIDI: the channel each track sends on, by part (LEAD CHORD BASS DRUMS ARP SFX):
                                           * 0 OFF, 1..16 (the glue keeps them with the preferences) */
    uint8_t midi_in[SA_PARTS];            /* (Overfall FM) MIDI IN, by part: 0 ANY (it plays while it is the track picked), 1..16
                                           * that channel always plays it; a channel has one track at most */
    int midi_pick;                        /* (Overfall FM) MIDI OUT: the track picked (SA_TK_*, HOME's order) */
    /* MIDI LEARN (sa_learn.h): the table, the main loop's (the audio's interrupt reads it), packed; each one's last value
     * and the new ones, the interrupt's; ml_heard: the CC that came while it waited (its value << 8 | it + 1) */
    sv_ml ml[ML_N], ml_new;
    volatile uint8_t ml_last[ML_N], ml_state;
    volatile uint16_t ml_pend, ml_press, ml_heard;
    int ml_sel;                           /* MENU > MIDI: the one shown, -1 none */
    uint8_t prog_tk;                      /* (0.9) PROG: MIDI's program buttons pick 0 the INSTRUMENT, 1 the TRACK (kept) */
    uint8_t glue;                         /* MASTER's GLUE, the mix's compressor: SV_GLUE_* (kept with the preferences) */
    int mixmute;                          /* GLO's page: 0 VOLUME, 1 MUTE, 2 SOLO, 3 STYLE, 4 LIVE, 5 SONG, 6 MASTER (GLO turns them);
                                           * (Overfall FM: 6, STYLE MIX, gone) */
    bool play_down;                       /* (0.8.38) PLAY down while playing: a tap stops, held FADE */
    int play_ms;
    bool glo_down;                        /* GLO down: a tap turns GLO's pages (on letting go), held STYLE MIX */
    int glo_ms;
    bool env_down, env_fired;             /* (Overfall FM) ENV down: a tap adds a track (TRACKS), held past SV_MOVE_MS the fill */
    int env_ms;
    bool fx_down, fx_fired;               /* (Overfall FM) FX down: a tap acts on letting go, held SV_MENU_HOLD_MS on a track's
                                           * row (HOME) takes the track out */
    int fx_ms;
    int live_start;                       /* LIVE: the START (SA_START_KICK PAD EMPTY), the BUILD (0 BY HAND, 1 8 BARS,
                                           * 2 16 BARS) */
    int live_build;
    sv_song song;                         /* SONG (the glue keeps it) */
    int song_pick;                        /* SONG: the step KNOB 1 picked */
    int song_step;                        /* SONG: the step playing (-1: none; the glue sets it) */
    uint8_t ho_down, ho_fired;            /* (Overfall FM) SAVE, SCL held (bits 0, 1; SV_NEW_MS): CATCH, UNDO */
    uint16_t ho_ms[2], un_ms;             /* (un_ms: since the last knob or button, UNDO's one gesture) */
    bool un_dirty;                        /* (it changed something) */
    bool seq_down, seq_fired;            /* SEQ held (SV_NEW_MS): GENERATE (Overfall FM: as Overfall's F4) */
    int seq_ms;
    uint8_t hb_down, moves;               /* MOVES: OCT- OCT+ EDIT REC held (a bit each, SV_MV_*); the moves on */
    int hb_ms[4];                         /* .. how long each has been held */
    int style_pick;                       /* the MIXER's STYLE page: the style SEQ makes a groove in */
    int scur;                             /* REC on a synth layer, EDIT: the step the keys write */
    int fill;                             /* EDIT: KNOB 2's FILL (0 CURR: the pattern as it was) */
    sa_code fill_orig;                    /* EDIT: the pattern as it was when EDIT opened (CURR) */
    int hot, hot_ms;                      /* the knob just turned (its card lit); 9: the chip */
    char msg[32];
    int msg_ms;
    int busy_ms;                 /* (Overfall FM) LIFEGUARD at work: the head's dot, this long */
    uint8_t busy_kind;           /* (its strongest step meanwhile: 1 HOLD, 2 TAILS, 3 SHED, 4 CUT, 5 MISS: the dot's colour) */
    uint8_t msg_s;                        /* (Overfall FM, Overfall's MESSAGES) how long an on-screen message stays: SV_MSG_S[] */
    int home_ms;
    bool home_down;
    int oct;
    int key_sent[27];
    struct { int16_t id, ms; int8_t st, layer; uint8_t on, done, midi, pitch, wait; } eh[SV_EH];   /* (Overfall FM) EDIT: a key
                                          * or a MIDI note down, its step, how long; on its release: the step's note (again:
                                          * longer); held SV_EDIT_HOLD: off */
    int8_t key_home[27];                  /* (Overfall FM) a key HOME's picked track played: its layer, or -2 - the drum voice; -1 none */
    uint32_t frame;
    int batt;
    int8_t wave[96];                      /* the open synth layer's sound now, a cycle or two (the glue fills it) */
    int wave_n;                           /* how many (0: silent, a flat line) */
    int8_t scopes[6][54];                 /* (0.8.47) HOME's VIEW: each part now, by part: LEAD CHORD BASS DRUMS ARP SFX
                                          * (the glue fills them) */
    uint8_t scope_on[6];                  /* (each: sounding) */
#define SV_EQ 12
    uint8_t eq[6][SV_EQ];                 /* (Overfall FM) VIEW's EQ behind each track: its bands now, 0..100, falling back
                                          * slowly (the glue fills them, by part) */
    uint8_t home_was;                     /* (the layout drawn last time: 0 cards, 1 HOME's tall panel, 2 VIEW) */
    uint32_t sig_view[2];                 /* (VIEW, full screen: its two halves as last sent) */
    uint8_t restart;                      /* (Overfall FM) a new groove: the glue stops, clears, a pause, plays it from the 1 */
    uint8_t loadm;                        /* (Overfall FM) MENU > DIAG on: the loads measured and shown (the header's CPU, DIAG's
                                           * page, each track's load on HOME, not its level); off: none of it, the CPU spared */
    uint8_t part_load[6];                 /* .. by part (LEAD CHORD BASS DRUMS ARP SFX), the glue's every half second */
    uint16_t mix_chg;                     /* (Overfall FM) a track's mixer (LEVEL, MUTE, CUT ..) changed by hand: a bit a
                                           * layer, bit 15 the DRUMS' volume; carried as instr_chg */
    const int16_t *(*wtab)(int t, int f); /* (Overfall FM) SOUND EDIT: a wavetable's frame f (0..7) of table t, 256 points
                                           * (the engine's own, sa_fw; 0: none, not drawn) */
    int8_t edst[2];                       /* (Overfall FM) SOUND EDIT's dot: the track's newest note, its amp's and its
                                           * filter's envelope: the stage (1 attack 2 decay 3 release; 0 none), the level */
    float edlv[2];
    uint8_t mine_sv, mine_to, mine_cur, mine_act, mine_ask;   /* (0.9) SAVE in SOUND EDIT: open; the place, the letter, SAVE or
                                           * DELETE; asked once, a place in use */
    uint8_t mine_dirty;                   /* .. the flash behind: 1 written once stopped, 2 at once */
    uint8_t mine_at[5];                   /* .. the one picked last on each slot, + 1 */
    char mine_name[SV_MINE_NAME + 1];
    uint8_t ins_kind, ins_mood;           /* (0.7) INSTRUMENT: the KIND and the MOOD its list shows (0 ANY) */
    uint16_t instr_chg;                   /* (Overfall FM) a track's instrument changed by hand (a bit a layer; bit 15 the
                                          * KIT): the glue carries it into the CHAIN's patterns, as Overfall's sounds are
                                          * the song's */
    const uint8_t *ld;                    /* (Overfall FM) DIAG's load scope: SV_LD_N columns, % (audio.c), ld_w the next */
    uint16_t ld_w;
    int wk_ln, wk_sl, wk_nt;              /* (Overfall FM) DIAG: WORST's sequencer tick, % of a half: line, slices, notes */
    int wk_peak, wk_seq, wk_ev, wk_pos;   /* (Overfall FM) DIAG's WORST: the highest PEAK since DIAG went on, its shares,
                                           * where (bar << 8 | tick) */
    int8_t bn_step;                       /* (Overfall FM) DIAG's BENCH: -1 none, the case measuring, SA_BN_N done */
#define SV_BN_N 16                        /* (BENCH's cases) */
    int16_t bn_avg[SV_BN_N], bn_max[SV_BN_N];   /* each case's time a half, average and worst, in tenths of a % */
    int pk_seq, pk_ev;                    /* (Overfall FM) DIAG: PEAK's half, its sequencer's and note events' share, % */
    int cpu, cpu_peak, shed, peak;        /* (peak: DIAG's PEAK, the worst half of the last second, %) */
                 /* MENU: the audio's load now (its average) and its worst, in %; voices shed */
    int miss;                             /* (Overfall FM) MENU > SYSTEM: halves the audio did not finish in time */
    int cpu1, cpu1_high;                  /* (Overfall FM) the second core's load now, its highest (CORE 2 running) */
    int cpu_high;
    bool sp_live;                         /* (Overfall FM) SPACE: the glue fills where each part is now (moving) */
    int16_t sp_az_now[6];                 /* its angle now, degrees (0 in front, + right) */
    uint8_t sp_d_now[6];                  /* its distance now, 0..100 */                         /* (Overfall FM) MENU: the highest load shown so far (since power-on), in % */
    bool changed;                         /* a setting changed: the glue applies it (and keeps the look) */
    sv_set_info sets[SV_SLOTS];           /* what each set holds, and LAST (the glue fills it) */
    sv_ss_info sess[SV_SESS];             /* (Overfall FM) MENU > SESSIONS: what each holds */
    int ss_slot, ss_act;                  /* .. the one picked, LOAD (0) or SAVE (1) */
    bool menu5;                           /* (Overfall FM) MENU's DIAG (after SYSTEM) */
    bool menu6;                           /* (Overfall FM) MENU's CREDITS (after DIAG) */
    int cred_ms;                          /* (its scroll, ms since it opened) */
    bool menu4, ss_start;                 /* MENU's fourth page: SESSIONS; opened from the start page (LOAD A GROOVE) */
    bool arm_chain;                       /* the groove armed (set_next) is the CHAIN's next, not one picked by hand */
    bool key2;                            /* (Overfall FM) KEY's second page (FX): CHORD, the chords' notes */
    bool key3;                            /* (Overfall FM) KEY's MY CHORDS page (CHORDS on MY CHORDS: SCL from KEY) */
    int myslot;                           /* (its chord picked, 0..7) */
    bool started;                         /* a groove taken up since power-on (CONTINUE LAST GROOVE: back to it) */
    int set_slot, set_act;                /* SETS: the set picked, the action (SV_SA_*) */
    int req_act, req_slot;                /* REC on SETS: what the glue is to do (req_act -1: nothing) */
    uint8_t trk_req;
    uint8_t resume_chain;                 /* (Overfall FM) CONTINUE LAST GROOVE: the CHAIN as at power-off (the glue) */                      /* (Overfall FM) a track in (0x80 | t + 1) or out (t + 1): the CHAIN's patterns too */
    int sback, sback_layer;               /* the page SAVE goes back to */
    uint32_t sig_head, sig_card[4], sig_foot, sig_panel;
    uint32_t bg_gen;                      /* the look the background was last drawn in (+1; 0: never) */
    bool force;
    /* the previews (the code's bar, a bit a sixteenth), worked out again when the code changes */
    sa_code pv_code[2];
    uint16_t pv_bits[2];
    int pv_layer, pv_bar;
    uint16_t main_bits[SA_LAYERS];
    sa_code main_code[SA_LAYERS];
    int main_ms;
    uint16_t ed_bits[SA_LAYERS];          /* the copy's bars (DRUMS' rows) */
    sa_code ed_code[SA_LAYERS];
} sa_ui;

void sv_init(sa_ui *u, sa_groove *g);
void sv_knob(sa_ui *u, int knob, int delta);
void sv_button(sa_ui *u, int button, bool down);
int sv_midi_layer(sa_ui *u);                /* (MIDI IN: the layer a note plays, -1 none) */
int sv_midi_fixed(const sa_ui *u, int ch);          /* the layer channel ch (0..15) always plays (MIDI's IN), -1 none */
void sv_key(sa_ui *u, int note, bool down);
bool sv_edit_midi(sa_ui *u, int note, bool down);   /* (Overfall FM) a MIDI note in on EDIT: as a key there; true: taken */
void sv_tick(sa_ui *u, int ms);
void sv_draw(sa_ui *u);
void sv_draw_all(sa_ui *u);
int sv_page_button(const sa_ui *u);       /* the button whose LED shows the page (SV_B_*), -1 none */
/* the keys' LEDs while editing (bit k: the key SV_KEY_LO + k): DRUMS lights the 16 step keys dim and the steps set
 * full; STEPS lights the scale's keys dim and the step's note full. False: no editing (the glue's own) */
enum { SV_WZ_STYLE, SV_WZ_TEMPO, SV_WZ_TRACKS, SV_WZ_CHORDS, SV_WZ_DONE, SV_WZ_N };   /* (Overfall FM) STEP BY STEP's steps */
#define SV_LD_N 192                       /* (audio.c SA_LD_N) */
bool sv_key_leds(const sa_ui *u, uint32_t *full, uint32_t *dim);
/* DRUMS: the drum picked's key; else the notes the open synth layer sounds now, on the keys (bit k: SV_KEY_LO + k; an octave out of the keys' reach
 * folded into it). 0: not on a synth layer */
uint32_t sv_play_keys(const sa_ui *u);
/* (0.7: nothing; kept for the glue) */
uint32_t sv_play_dim(const sa_ui *u);

void sv_ml_load(sa_ui *u, const sv_ml *t);
void sv_ml_drop(sa_ui *u, int part, int eng);
void sv_ml_bind(sa_ui *u, int cc, int v);
void sv_ml_turn(sa_ui *u, const sv_ml *m, int v);
void sv_program_track(sa_ui *u, int n);           /* (PROG TRACK) MIDI's Program Change: HOME's track n */
void sv_program(sa_ui *u, int part, int n);       /* MIDI's Program Change: number n of the track's INSTRUMENT list */
float sv_px_preset(int sound, int i);              /* (the glue) a sound's parameter i as made (sa_px.h) */
#endif
