/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM layer engine: live club mixing as a stack of layers, each one a line of "code" the player builds on the
 * device. A layer is a sound and a pattern, bent by up to four modifiers (FAST, SLOW, REV, EVERY, THIN, EUCLID,
 * SHIFT, LEN, OCT, PLY) and, on a synth layer, an arpeggiator. Edits go into a copy of the code (the screen shows it
 * in the second colour) and nothing changes in the music until REC drops the copy in: on the next bar line while
 * playing, at once while stopped. The sound of a layer (CUTOFF RESO DRIVE ENV, a drum layer's LEVEL) and the mutes
 * act at once.
 *
 * Time runs in ticks, 96 to the bar (24 to the beat): a sixteenth is 6, a sixteenth triplet 4, an eighth triplet 8.
 * On every bar line the engine works out the whole bar of every layer (the modifiers act on spans of time, not on
 * single steps) into one list of notes, then plays it tick by tick; FEEL swings the off sixteenths.
 *
 * Parts: up to three synth layers, each on a part (a track) of its own (0..2), so each has its own sound and filter;
 * every drum layer plays on part 3, the kit (the FM-1's engine runs four parts and eight voices).
 *
 * The key and the chords (the KEY page) are code too: a key change drops with the rest. Every synth layer follows the
 * chord of the bar; drums ignore it.
 *
 * No libm, no doubles: floats on the FPU (single precision). */
#ifndef SA_LAYER_H
#define SA_LAYER_H

#include <stdbool.h>
#include <stdint.h>

#define SA_LAYERS 12
/* (Overfall FM) the parts: 0..2 Felucca's synth parts (LEAD CHORD BASS), 3 its drum part, 4 ARP and 5 SFX: the side
 * parts, outside Felucca's four, played by the glue's own Overfall voices (sa_side.c). Arrays by synth part are
 * SA_SYNTHS long (the drums' slot 3 in them unused) */
#define SA_SYNTHS 6
#define SA_PART_DRUMS 3
#define SA_PART_ARP 4
#define SA_PART_SFX 5
#define SA_PARTS 6
#define SA_FPARTS 4                                 /* Felucca's parts (0..3) */
#define SA_IS_SYN(p) ((unsigned)(p) < SA_SYNTHS && (p) != SA_PART_DRUMS)
#define SA_IS_SIDE(p) ((p) == SA_PART_ARP || (p) == SA_PART_SFX)
#define SA_MODS 4
#define SA_TPB 96                                   /* ticks per bar */
#define SA_TPS 6                                    /* ticks per sixteenth */
#define SA_BAR_EVENTS 192                           /* notes a bar can hold, all layers */

enum { SA_T_NONE, SA_T_DRUM, SA_T_SYNTH };
enum { SA_M_OFF, SA_M_FAST, SA_M_SLOW, SA_M_REV, SA_M_EVERY, SA_M_THIN, SA_M_EUCLID, SA_M_SHIFT, SA_M_LEN, SA_M_OCT,
       SA_M_PLY, SA_M_TYPES };
enum { SA_AR_OFF, SA_AR_UP, SA_AR_DOWN, SA_AR_UPDOWN, SA_AR_DOWNUP, SA_AR_CONVERGE, SA_AR_DIVERGE, SA_AR_RANDOM,
       SA_AR_THUMB, SA_AR_PINKY, SA_AR_STRUM,
       SA_AR_P21, SA_AR_P31,                        /* (Overfall FM) two tones together then one, the chord then one */
       SA_AR_MODES };
enum { SA_RATE_4, SA_RATE_8, SA_RATE_8T, SA_RATE_16, SA_RATE_16T, SA_RATE_32, SA_RATES };
enum { SA_SC_MINOR, SA_SC_DORIAN, SA_SC_PHRYGIAN, SA_SC_MAJOR, SA_SC_LYDIAN, SA_SCALES };   /* (Overfall FM: LYDIAN added,
                                                                                       * last: the saves' values kept) */
enum { SA_KIT_TECH, SA_KIT_HOUSE, SA_KIT_DEEP, SA_KIT_HARD, SA_KIT_BOOM, SA_KIT_TIGHT, SA_KIT_AFRO, SA_KIT_DUSTY,
       SA_KIT_CLASSIC, SA_KIT_ROOM, SA_KIT_VINTAGE, SA_KIT_MINIMAL, SA_KIT_VOLT, SA_KIT_GARAGE, SA_KIT_DISCO,
       SA_KIT_BREAKS, SA_KIT_DUB, SA_KIT_LOFI, SA_KIT_IRON, SA_KIT_ACID,
       SA_KIT_HYPNO, SA_KIT_RUMBLE, SA_KIT_PUNCH, SA_KIT_SOFT,
       /* Overfall's kits (sa_ofdrum.c), in Overfall's order */
       SA_KIT_OF0, SA_KITS = SA_KIT_OF0 + 16 };   /* (0.7: ROOM .. ACID; 0.8: HYPNO .. SOFT) */
#define SA_KIT_INKEY(k) ((k) >= SA_KIT_HYPNO && (k) <= SA_KIT_SOFT)   /* their kick tuned to the key's root */
#define SA_KIT_OF(k) ((k) >= SA_KIT_OF0)                 /* one of Overfall's: 1..16 for the DRUM engine's ofd_kit */
/* the drum voices a drum layer can be */
enum { SA_DV_KICK, SA_DV_SNARE, SA_DV_CLAP, SA_DV_HAT, SA_DV_OPEN, SA_DV_RIDE, SA_DV_CRASH, SA_DV_RIM, SA_DV_TOM,
       SA_DV_LOTOM, SA_DV_CONGA, SA_DV_COWBELL, SA_DV_CLAVE, SA_DV_SHAKER,
       SA_DV_TAMB, SA_DV_BONGO, SA_DV_WOOD, SA_DV_CABASA, SA_DV_ZAP, SA_DVS };   /* (RIDE CRASH: never offered) */
#define SA_PROGS 10                                 /* the chord progressions (sa_layer.c) */
#define SA_CH 9                                     /* a pattern step's tone: the whole chord */

/* a modifier's value: one entry of the flat list ALGORITHM turns through (sa_mod_opt) */
typedef struct { uint8_t type, val; } sa_mod;

/* a layer's code: what REC drops in */
typedef struct {
    uint8_t type;                                   /* SA_T_* */
    uint8_t pat;                                    /* the pattern, in its type's list */
    uint16_t sound;                                 /* SA_DV_* or a synth sound (sa_sounds.h; Overfall FM: over 255) */
    uint8_t part;                                   /* a synth layer's part, 0..2 (drums: 3) */
    sa_mod mod[SA_MODS];                            /* applied in order; OFF ones are skipped */
    uint8_t amode, arate, arange, agate;            /* the arpeggiator (synth): SA_AR_*, SA_RATE_*, 1..4 octaves, 10..100 % */
    /* the layer's own pattern (own 1): a ready pattern becomes one the first time a step is edited; picking a
     * pattern again drops it. A drum layer: a hit on each sixteenth of `hits`, accented on `acc`. A synth layer: a
     * note on each step with sn != SA_NO_NOTE (semitones above the key's C, MIDI), sl sixteenths long; a step of
     * `chord` plays the bar's chord instead (rooted in octave ooct): it follows the progression */
    uint8_t own, ooct;
    uint8_t cmode;                                  /* (Overfall FM) EDIT's MODE: SA_CM_* (0: as the track's role) */
    uint16_t hits, acc, chord;
    int8_t sn[16];
    uint8_t sl[16];
    uint8_t ft[6];                                  /* (Overfall FM) MODE NOTE, a chord on a step (chord bit; sn its root):
                                                    * its type, three bits a step (sa_ft_get) */
} sa_code;
#define SA_NO_NOTE (-128)
#define SA_PAT_OFF 255                              /* a layer's pattern OFF: it plays nothing (a ready pattern's place) */
/* (Overfall FM, as Overfall's 4 Dec) a drum step's ROLL: its hits, evenly inside the step, rising into the next; kept in
 * the step's sn (a drum has no notes there): 0 (or SA_NO_NOTE) one hit, 1..4 X2 X3 X4 X6 */
#define SA_ROLLS 5
static const uint8_t SA_ROLL_N[SA_ROLLS] = {1, 2, 3, 4, 6};
static inline int sa_roll(const sa_code *c, int st) { int v = (uint8_t)c->sn[st & 15] & 7u; return v >= 1 && v < SA_ROLLS ? v : 0; }
/* (Overfall FM) DRUM EDIT, as fm1-loom's (LOOM-8) step tricks: a drum step's CHANCE (sn bits 3..4: 100 75 50 25 %) and
 * NUDGE (bits 5..6: 0, a tick late, two, a tick early); its ROLL bits 0..2 */
#define SA_CHANCES 4
static const uint8_t SA_CHANCE_PCT[SA_CHANCES] = {100, 75, 50, 25};
static inline int sa_chance(const sa_code *c, int st) { return ((uint8_t)c->sn[st & 15] >> 3) & 3u; }
#define SA_NUDGES 4
static const int8_t SA_NUDGE_T[SA_NUDGES] = {0, 1, 2, -1};
static inline int sa_nudge(const sa_code *c, int st) { return ((uint8_t)c->sn[st & 15] >> 5) & 3u; }
/* the fixed layers (0.7): LEAD, CHORD and BASS on the synth parts of the same number; the drums in the slots after */
#define SA_CATCH 64                             /* (Overfall FM) CATCH: the keys it remembers */
enum { SA_L_LEAD, SA_L_CHORD, SA_L_BASS, SA_L_DRUM0, SA_L_ARP = 10, SA_L_SFX = 11 };
/* a synth part's layer (0..2 its own number, ARP and SFX the last two slots), -1 none */
static inline int sa_part_layer(int p) { return p < 3 ? p : p == SA_PART_ARP ? SA_L_ARP : p == SA_PART_SFX ? SA_L_SFX : -1; }
static inline bool sa_syn_layer(int l) { return l == SA_L_LEAD || l == SA_L_CHORD || l == SA_L_BASS || l == SA_L_ARP || l == SA_L_SFX; }
/* the drum rows (0.7): seven, always there, each on a drum channel of its own (none choke another); a row's INSTR one
 * of its channel's drums */
enum { SA_DR_KICK, SA_DR_SNARE, SA_DR_CLAP, SA_DR_HATS, SA_DR_TOMS, SA_DR_RIM, SA_DR_PERC, SA_DROWS };
int sa_dv_row(int dv);                              /* the row a drum voice plays on */
int sa_row_voices(int row, uint8_t *out);           /* a row's drum voices (its INSTR list) */
const char *sa_row_name(int row);
/* a drum row's variation (its code's amode, 0.7): the kit's own drum (0), TIGHT ROOM HIGH LOW (it, reshaped), or another
 * drum machine's (80 10 DEEP); the glue sets the drum engine's lane by it */
#define SA_DVARS 8
const char *sa_dvar_name(int row, int v);           /* "", "TIGHT" .. (CLAP: its own eight, all short) */

/* a layer's sound: at once */
typedef struct {
    uint8_t mute;
    uint8_t cut, reso, drive, env;                  /* synth: 0..100 (CUT 100: the sound as it is) */
    uint8_t level;                                  /* 0..100 (80: as it is; MIX's LEVEL, a drum's LEVEL) */
    uint8_t nopump;                                 /* synth: 1 = this layer does not duck under the kick (0.4) */
    uint8_t hand;                                   /* (0.8.42) MANUAL: 1 = played by hand, nothing automatic on it (no
                                                     * PHRASE, no B pattern, no EVOLVE or NEW, not held out by INTRO,
                                                     * ARC or LIVE): what it has plays as it is */
} sa_live;

/* a drum layer's ACCENT and CHANCE (0.7) live in its sa_live's env (0..100, 50: the pattern's own accents) and cut
 * (0..100 %: how likely each hit plays) */

/* a synth layer's gate (0.5): its volume cut to a rhythm on the sixteenths, the note held (no new attack). Code: it
 * drops with REC. pat 0: off; own: the steps of `mask` (edited on the keys), else the ready gate pat's */
typedef struct {
    uint8_t pat, own;
    uint8_t depth, width, smooth;                   /* 0..100: how far it closes; 10..100 % of a step open; the fade */
    uint8_t pad;
    uint16_t mask;
} sa_gate;
#define SA_GATES 13                                 /* OFF and twelve ready gates (sa_layer.c) */

/* a synth layer's panning (0.5): at once, as its sound. FIXED at PAN; SWEEP from side to side over RATE; PING-PONG
 * each note on the other side; RANDOM each note somewhere in WIDTH around PAN */
enum { SA_PAN_FIXED, SA_PAN_SWEEP, SA_PAN_PINGPONG, SA_PAN_RANDOM, SA_PAN_MODES };
enum { SA_PRATE_QUARTER, SA_PRATE_HALF, SA_PRATE_BAR, SA_PRATE_2BARS, SA_PRATE_4BARS, SA_PRATES };
typedef struct {
    uint8_t mode;
    int8_t pos;                                     /* -50 (left) .. 50 (right) */
    uint8_t width, rate;                            /* 0..100 how far it moves; SA_PRATE_* (SWEEP) */
} sa_pan;

/* a synth layer's place around you (0.7, headphones): ANGLE (az, 5-degree steps: 0 in front, 18 right, 36 behind, 54
 * left), HEIGHT (-50 below .. 50 above), DISTANCE (0 close .. 100 far). At once. On, the angle pans the layer (the PAN
 * page rests); behind and below darker, above brighter, far quieter, darker and wetter. MODE (on): FIXED where ANGLE
 * says; ORBIT round you over RATE (d3rate, SA_PRATE_*), from ANGLE; RANDOM each note somewhere round you; FLY an orbit
 * rising and falling about HEIGHT */
enum { SA_3D_OFF, SA_3D_FIXED, SA_3D_ORBIT, SA_3D_RANDOM, SA_3D_FLY, SA_3D_MODES };
typedef struct { uint8_t on, az; int8_t el; uint8_t dist; } sa_3d;   /* on: the MODE (SA_3D_*; 0.7's first 1: FIXED) */
#define SA_AZ_STEPS 72
int sa_sin5(int k);                                 /* sin(k * 5 degrees) * 127 */

/* a synth layer's pump (0.7): DEPTH (0..100 % of HOME's PUMP), RELEASE (0 tight .. 100 breathing; 50: back over 0.7 of
 * a beat), SOURCE (the kick layer's hits, or every beat), ON. At once. on 2: not set yet, the glue sets DEPTH by the
 * sound's type (sas_fix) */
enum { SA_PS_KICK, SA_PS_BEAT, SA_PS_8THS, SA_PS_OFF, SA_PSRCS };   /* (Overfall FM: 8THS twice a beat, OFF on the
                                                                        * off-beats, the bounce) */
typedef struct { uint8_t depth, rel, src, on; } sa_pumpl;

enum { SA_CX_TRIADS, SA_CX_7THS, SA_CX_9THS, SA_CXS };   /* (Overfall FM) KEY's CHORD: a whole chord's notes */
/* the key and the chords: code too */
typedef struct {
    uint8_t key, scale, prog, bars;                 /* 0..11 (C..B), SA_SC_*, the progression, 1 2 4 bars a chord */
    uint8_t myn, my[8];                             /* (Overfall FM) MY CHORDS (prog SA_PROG_MY): how many, each its
                                                    * root (low 4 bits, 0..11 C..B) and type (high 4: SA_CT_*) */
} sa_harm;
#define SA_PROG_MY SA_PROGS                         /* (Overfall FM) the CHORDS after the progressions: the user's own */
#define SA_CTYPES 16                                /* (Overfall FM) the chord types MY CHORDS has (sa_layer.c CT) */
#define SA_CFREE 8                                  /* (the first 8: a step's own chord, MODE NOTE; three bits) */

/* what is saved (sa_fw.c): append only */
typedef struct {
    uint8_t bpm, filter, feel, kit;                 /* MAIN: 60..200, 0..100 (100 open), 0..60 % swing, SA_KIT_* */
    uint8_t ktune, ktone, kdecay, kdrive;           /* the kit's (a drum layer's cards) */
    uint8_t palette, look;
    uint8_t pad[2];                                 /* pad[0] bit 0: the pattern's own tempo, bit 1: the chords
                                                     * held (SA_CHELD), bit 2: BASS a drone (SA_BHOLD); (Overfall FM) pad[1]: the
                                                     * style's BEAT and BASS LINE for the composer (SA_BEAT_OF) */
    sa_harm harm;
    sa_code code[SA_LAYERS];
    sa_live live[SA_LAYERS];
    /* 0.4, SPACE (MAIN's second page): PUMP 0..100 how deep the synth layers duck under the kick; REVERB, DELAY,
     * WIDTH 0..100, 70 the sounds' own sends and spread */
    uint8_t pump, reverb, delay, width;
    sa_gate gate[SA_LAYERS];                        /* 0.5 */
    sa_pan pan[SA_LAYERS];                          /* 0.5 */
    sa_3d d3[SA_SYNTHS];                            /* 0.7: LEAD CHORD BASS */
    sa_pumpl pl[SA_SYNTHS];                         /* 0.7 */
    uint8_t d3rate[SA_SYNTHS];                      /* 0.7: 3D's RATE (ORBIT, FLY) */
    uint8_t dvol, dmute;                            /* 0.7: the MIXER's DRUMS, all the drums (80: as it is) */
    uint8_t mreso;                                  /* 0.7: HOME's RESO, on the whole mix's filter (each synth layer's) */
    uint8_t style, intro, arc;                      /* 0.7: the STYLE last dropped; INTRO 0 OFF, 1..3 4 8 16 bars; ARC 0 OFF,
                                                     * 1..3 a cycle of 16 32 64 bars */
    uint8_t efv[4][3];                              /* (Overfall FM) EFFECT on LEAD CHORD BASS DRUMS (by part): DEPTH, TONE
                                                     * (the moving ones: SPEED), MIX, 0..100; which: SA_EF (in PART A/B's
                                                     * room, always 0 in older saves) */
    /* (Overfall FM) phrase (1), abauto (0): reserved for the saves' layout, PART A/B's and PHRASE's */
    uint8_t chx, phrase, abauto;                    /* (Overfall FM) chx: the chords' notes, SA_CX_* (was PART B's
                                                     * progression, kept 0: TRIADS) */
    uint8_t evolve;                                 /* EVOLVE: 0 OFF, 1 LIGHT, 2 MORE (a track or two new every 4 bars) */
    int8_t trans[SA_SYNTHS];                        /* (Overfall FM) TRANSPOSE per synth track (LEAD CHORD BASS), -24..24 semitones */
    /* (Overfall FM) FEEL per track (by part: LEAD CHORD BASS DRUMS), Overfall's eight: SA_FL_*. Stored round the middle,
     * -50..50, 0 the track as it is (the screen shows 0..100, 50 the middle); SWING and HUMANIZE from 0 (0..100) */
    int8_t fl[SA_PARTS][8];
    /* (Overfall FM) Siren Space per track (by part): its place, ANGLE (-36..36: 5 degrees a step, 0 in front, 36 behind),
     * DIST 0..100, HEIGHT -50..50; its movement SA_SP_* (sa_space.c), SPEED 0..7 (a turn in 16 bars .. 1/8 bar), DEPTH
     * 0..100. The room: AMOUNT of the cues round 80 (-80..20), SIZE and TONE round the hall's own (-50..50) */
    struct { int8_t az; uint8_t dist; int8_t h; uint8_t move, speed, depth, pad[2]; } sp[SA_PARTS];
    int8_t sp_amt, room_size, room_tone, sp_pad;
    uint8_t meter;                                  /* (Overfall FM) the time signature, SA_MT_* (0: 4/4) */
    /* (Overfall FM) SOUND's edits (sa_px.h), by slot: LEAD CHORD BASS ARP SFX. snd: the sound they were made on (another
     * sound on the track: not played, kept for it); v: a byte a parameter, 0 the sound's own */
    uint8_t px_pad;
    struct { uint16_t snd; uint8_t v[22]; } px[5];
    /* (Overfall FM) DRUM EDIT's KIT: each drum row's own TUNE (semitones), TONE and DECAY over the kit's, a signed nibble
     * each (-8..7; TONE and DECAY six steps a unit): row r's at nibbles 3r, 3r+1, 3r+2 (the room the sets have left) */
    uint8_t dk[11];
    uint8_t glide[SA_SYNTHS];                       /* (0.7) GLIDE by part, LEAD CHORD BASS (sa_glide); a shorter set: 0 */
    uint8_t ch_grow;                                /* (0.9.3) CHORDS OFF not by hand (a new empty groove's, a GENERATE's):
                                                     * EVOLVE MORE may bring chords in; 0 in older ones */
    struct { uint8_t to, rate, depth, shape; } lfo[5];   /* (0.9) the LFO by slot, LEAD CHORD BASS ARP SFX (sa_lfo_slot): SA_LF_*,
                                                     * SA_LFR_*, 0..100, SA_LFS_*; a shorter set: 0, OFF */
} sa_settings;
enum { SA_LF_OFF, SA_LF_CUT, SA_LF_LEVEL, SA_LF_PITCH, SA_LFS };
enum { SA_LFS_SINE, SA_LFS_TRI, SA_LFS_UP, SA_LFS_DOWN, SA_LFS_SQUARE, SA_LFS_RANDOM, SA_LFSS };
#define SA_LFRS 8                                   /* 4 BARS 2 BARS 1 BAR 1/2 1/4 1/8 1/8T 1/16 */
static inline int sa_dk(const sa_settings *s, int r, int w) { int n = r * 3 + w; return (((s->dk[n >> 1] >> ((n & 1) * 4)) & 15) ^ 8) - 8; }
static inline void sa_dk_set(sa_settings *s, int r, int w, int v)
{
    int n = r * 3 + w, sh = (n & 1) * 4;
    v = v < -8 ? -8 : v > 7 ? 7 : v;
    s->dk[n >> 1] = (uint8_t)((s->dk[n >> 1] & ~(15 << sh)) | (((v + 8) ^ 8) & 15) << sh);
}
#define SA_PX_SLOT(part) ((part) < 3 ? (part) : (part) == SA_PART_ARP ? 3 : (part) == SA_PART_SFX ? 4 : -1)
/* (Overfall FM, as Overfall's) a synth track's ROLE, the user's choice (ADD TRACK): what the composer writes on it, the
 * sounds it takes, its name. Kept in sp[part].pad[0]; 0 (an old save): the slot's own (LEAD CHORDS BASS - ARP SFX) */
enum { SA_RO_AUTO, SA_RO_BASS, SA_RO_CHORDS, SA_RO_PAD, SA_RO_LEAD, SA_RO_PLUCK, SA_RO_ARP, SA_RO_SFX, SA_ROS };
static inline int sa_role_def(int p)
{
    static const uint8_t D[SA_PARTS] = {SA_RO_LEAD, SA_RO_CHORDS, SA_RO_BASS, SA_RO_AUTO, SA_RO_ARP, SA_RO_SFX};
    return (unsigned)p < SA_PARTS ? D[p] : SA_RO_AUTO;
}
static inline int sa_role(const sa_settings *s, int p)
{
    int r = (unsigned)p < SA_PARTS && p != SA_PART_DRUMS ? s->sp[p].pad[0] : 0;
    return r > SA_RO_AUTO && r < SA_ROS ? r : sa_role_def(p);
}
/* (Overfall FM) GLIDE, s->glide: 0 OFF, 1..100 SOLO (one note at a time), 101..200 POLY 1..100 (chords slide, each note
 * from the nearest one of the chord before). As the knob turns: -100..-1 SOLO, 0 OFF, 1..100 POLY. BASS: SOLO; CHORDS
 * and pads: POLY; LEAD and PLUCK: both; ARP and SFX: none */
static inline int sa_glide_lo(const sa_settings *s, int p)
{
    int r = (unsigned)p < SA_SYNTHS ? sa_role(s, p) : SA_RO_SFX;
    return r == SA_RO_BASS || r == SA_RO_LEAD || r == SA_RO_PLUCK ? -100 : 0;
}
static inline int sa_glide_hi(const sa_settings *s, int p)
{
    int r = (unsigned)p < SA_SYNTHS ? sa_role(s, p) : SA_RO_SFX;
    return r == SA_RO_CHORDS || r == SA_RO_PAD || r == SA_RO_LEAD || r == SA_RO_PLUCK ? 100 : 0;
}
static inline bool sa_glides(const sa_settings *s, int p) { return sa_glide_lo(s, p) < sa_glide_hi(s, p); }
/* (one its role hasn't, left by another role: OFF) */
static inline int sa_glide(const sa_settings *s, int p)
{
    if (!sa_glides(s, p)) return 0;
    int g = s->glide[p] > 100 ? s->glide[p] - 100 : -(int)s->glide[p];
    return g < sa_glide_lo(s, p) || g > sa_glide_hi(s, p) ? 0 : g;
}
static inline uint8_t sa_glide_as(const sa_settings *s, int p, int g)
{
    int lo = sa_glide_lo(s, p), hi = sa_glide_hi(s, p);
    g = g < lo ? lo : g > hi ? hi : g;
    return (uint8_t)(g > 0 ? 100 + g : -g);
}
/* (Overfall FM) EFFECT, one a track (LEAD CHORD BASS DRUMS: Felucca's insert, its types in its order; ARP, SFX play outside
 * it). Kept in sp[part].pad[1] */
enum { SA_EF_OFF, SA_EF_SOFT, SA_EF_HARD, SA_EF_FOLD, SA_EF_FUZZ, SA_EF_CRUSH, SA_EF_PHASER, SA_EF_FLANGER, SA_EF_CHORUS, SA_EFS };
enum { SA_EFP = 4 };                                /* the parts that have one: 0..3 */
static inline int sa_ef(const sa_settings *s, int p) { return (unsigned)p < SA_EFP && s->sp[p].pad[1] < SA_EFS ? s->sp[p].pad[1] : 0; }
static inline int sa_ef_family(int e) { return e <= SA_EF_FUZZ ? 1 : e == SA_EF_CRUSH ? 2 : 3; }
/* another effect: its family's starting values when it has none yet or comes from another family, else as they are */
static inline void sa_ef_set(sa_settings *s, int p, int e)
{
    static const uint8_t DEF[3][3] = {{45, 65, 100}, {45, 80, 100}, {60, 40, 100}};
    if ((unsigned)p >= SA_EFP || e < 0 || e >= SA_EFS) return;
    int was = sa_ef(s, p);
    uint8_t *v = s->efv[p];
    if (e && (!(v[0] | v[1] | v[2]) || sa_ef_family(was) != sa_ef_family(e)))
        for (int i = 0; i < 3; ++i) v[i] = DEF[sa_ef_family(e) - 1][i];
    s->sp[p].pad[1] = (uint8_t)e;
}
static inline void sa_role_set(sa_settings *s, int p, int r)
{
    if ((unsigned)p < SA_PARTS && p != SA_PART_DRUMS) s->sp[p].pad[0] = (uint8_t)(r > SA_RO_AUTO && r < SA_ROS ? r : 0);
}
/* (Overfall FM) the time signatures: a bar of so many sixteenths, its groups (where the beats fall, a bit a sixteenth) */
enum { SA_MT_44, SA_MT_34, SA_MT_68, SA_MT_128, SA_MT_54, SA_MT_78A, SA_MT_78B, SA_MT_58, SA_MT_88, SA_METERS };
int sa_meter_steps(int m);                          /* sixteenths in a bar */
uint32_t sa_meter_beats(int m);                     /* its groups' first sixteenths */
const char *sa_meter_name(int m);
enum { SA_FL_ENERGY, SA_FL_DENSITY, SA_FL_SWING, SA_FL_GROOVE, SA_FL_BRIGHT, SA_FL_MOOD, SA_FL_COMPLEX, SA_FL_HUMANIZE };
#define SA_FL_FROM0(f) ((f) == SA_FL_SWING || (f) == SA_FL_HUMANIZE)   /* 0..100, else -50..50 round the middle */
#define SA_EVOLVES 3

typedef struct {
    uint8_t on, part, note, vel;                    /* part 3: note is a General MIDI drum note */
    uint8_t hand;                                   /* 1: by key or MIDI, 0: the groove's */
} sa_event;

/* a note of the bar: worked out on the bar line */
typedef struct { uint8_t tick, dur, note, vel, layer, pad; } sa_bar_note;

#define SA_HELD 32
#define SA_PEND 48

typedef struct {
    sa_settings s;                                  /* what plays */
    sa_harm ed_harm;                                /* the edit copy: the screen edits these */
    sa_code ed[SA_LAYERS];
    sa_gate ed_gate[SA_LAYERS];
    bool drop_armed;                                /* REC pressed: the copy goes in on the next bar line */
    const sa_settings *set_next;                    /* a whole groove armed (a set, a fresh one): in on the next bar line */
    float sr;
    bool playing;
    uint32_t clock;                                 /* frames since PLAY */
    float wait;                                     /* frames until the next tick */
    int tick;                                       /* the tick sounding in its bar (0..tpb-1; -1 before the first) */
    int tpb;                                        /* (Overfall FM) ticks in this bar: its time signature's (96 in 4/4) */
    int bar;                                        /* bars since PLAY */
    sa_bar_note bn[SA_BAR_EVENTS];
    int nbn, bn_at;                                 /* the bar's notes, sorted by tick; the next to play */
    int bn_next;                                    /* (Overfall FM) the bar's notes worked out up to this tick */
    uint32_t arp_i[SA_LAYERS];                      /* each layer's arpeggiator, where it is */
    uint16_t hits[SA_LAYERS], hits_last[SA_LAYERS]; /* what each layer played, a bit per sixteenth (the screen) */
    uint8_t chord_pc[4];                            /* the bar's chord as pitch classes (root third fifth seventh) */
    uint8_t chord_deg;                              /* its degree (0..6) */
    uint8_t chord_nt;                               /* (Overfall FM) MY CHORDS: its notes (3, 4); 0: as KEY's CHORD */
    char chord_name[8];
    /* (Overfall FM, CPU) the next bar's first slice worked out ahead, a piece a half in the bar's last quiet halves (its
     * chord, then each layer), its notes kept after this bar's (their ticks past its end, by bn_off); taken on the 1 if
     * nothing they come from changed since (pre_sig), else worked out there as before */
    uint8_t pre_st, pre_wait;
    uint8_t pre_pc[4], pre_deg;
    char pre_name[8];
    int pre_bar, pre_n0, pre_end, bn_off;
    uint32_t pre_sig, pre_arp[SA_LAYERS];
    struct { uint8_t note, part; uint32_t off; } held[SA_HELD];
    int nheld;
    struct { uint8_t layer, note, tick, d2; } roll[64];  /* (0.9) the synths' notes as they go out, for the screen: a ring,
                                                     * roll_n the count; d2 their length, two ticks each */
    uint8_t roll_n;
    struct { uint32_t at; uint8_t part, note, vel, layer; uint32_t len; } pend[SA_PEND];
    int npend;
    uint32_t keys;                                  /* the FM-1's keys held */
    bool snap;                                      /* (0.8.37, MENU's SNAP) the keys snapped to the scale; OFF: as pressed */
    int key_note[27], key_part[27];
    int16_t key_cx[27][2];                          /* (Overfall FM) MODE CHORD: a key's chord, its other two notes */
    uint8_t sound_sig;                              /* bumped when the code changed (the glue loads the sounds) */
    uint32_t kick_clock;                            /* the last kick a layer played (the pump) */
    bool kicked;
    uint32_t grid_clock[3];                         /* (Overfall FM) the last beat, 8th, off-beat (the pump's BEAT, 8THS, OFF) */
    uint8_t duck[SA_SYNTHS];                        /* 0..127: how far each synth part is ducked now (each block) */
    float gate_gain[SA_SYNTHS];                     /* each synth part's gate, 0..1, as it fades */
    uint8_t gate_off[SA_SYNTHS];                    /* 0..127: how far each synth part's gate has it down now */
    int8_t pan_now[SA_SYNTHS];                      /* each synth part's pan now, -64..63 (the glue puts it in) */
    bool fill_held;                                 /* ENV held: a drum fill from the next beat, as long as it is held */
    /* (Overfall FM) what you changed by hand, kept: the steps you set (keep) or took out (gone) on a track, EVOLVE
     * writes its new lines around them; u_hold: bars EVOLVE leaves a track you just touched alone */
    uint16_t u_keep[SA_LAYERS], u_gone[SA_LAYERS];
    uint8_t harm_chg;                      /* (Overfall FM) KEY (1), SCALE (2), CHORDS (4), BARS (8) changed as they dropped in:
                                            * for the CHAIN's patterns (the glue takes it) */
    uint16_t set_chg;                      /* (Overfall FM) a track's GATE or arpeggiator changed as it dropped in: a bit a
                                            * layer, for the CHAIN's patterns (the glue takes it) */
    uint8_t u_hold[SA_LAYERS];
    /* (Overfall FM) EVOLVE written in advance (sa_evolve_prep, the main loop): the tracks its next turn rewrites (evo_mask),
     * ready for bar evo_bar; anything you change makes it stale (evo_gen), it is written again with it */
    sa_code evo[SA_LAYERS];
    uint16_t evo_mask;
    int32_t evo_bar;
    uint8_t evo_ok, evo_ch, evo_prog;
    volatile uint32_t evo_gen;
    uint8_t fill_on, fill_kind, fill_step;          /* playing it; which (ROLL TOMS BUILD STUTTER FLAM SYNCO CLAPS GHOST,
                                                     * by turns); the step of its bar */
    bool brk_held, brk_on;                          /* ARP held: BREAK, the drums and the bass out; back on the next 1 */
    uint8_t brk_bars;                               /* the bar lines BREAK has been held over */
    uint8_t back_on, back_bar;                      /* after a long BREAK (4 bars or more): the drums back one by one
                                                     * over two bars (back_bar: which of the two) */
    uint8_t solo;                                   /* the MIXER's SOLO: bit 0 LEAD 1 CHORD 2 BASS 3 DRUMS; none: all */
    bool sweep_held;                                /* LFO held: SWEEP, the mix's filter closing over two bars */
    float sweep;                                    /* 0..1: how far the filter is closed now (SWEEP held, INTRO, ARC) */
    float sweep_man;                                /* SWEEP held: its own (let go: 0) */
    float arr_sw0, arr_sw1;                         /* INTRO, ARC: the sweep over this bar, from .. to */
    uint16_t arr_out;                               /* INTRO: the layers not in yet (a bit per slot) */
    bool arr_brk, arr_fill;                         /* ARC: its break (drums and bass out), its fill (the last half bar) */
    bool arr_wob, arr_wash;                         /* (0.8.49) ARC: WOBBLE in the build's second half, WASH on its last bar */
    /* (1.0.2) MIDI clock: ext, the ticks follow the clock coming in (24 to a beat, one tick each): a tick as a pulse
     * has come (ext_credit: the pulses not yet ticked), none without one; ext_tf the frames a pulse lasts, as
     * measured (the swing, the lengths, the pump by it). tick_n counts every tick (the clock going out) */
    bool ext;
    bool set_keep;                                  /* (1.0.3) the groove armed is a fresh one (not a set): as it comes in,
                                                     * it keeps PHRASE, A/B, EVOLVE, ARC and MANUAL as they are then */
    int16_t ext_credit;
    float ext_tf;
    uint32_t tick_n;
    uint8_t az_now[SA_SYNTHS];                      /* 3D: each synth part's angle and height now (moving: ORBIT RANDOM FLY) */
    int8_t el_now[SA_SYNTHS];
    uint8_t pan_side[SA_LAYERS];                    /* PING-PONG: the side the next note goes to */
    uint32_t pan_rnd;
    bool wobble;                                    /* WOBBLE held: the synth layers' filter on the eighths */
    /* LIVE (GLO): a mix built by hand. build_out: the layers not in yet; they come in one at a time on the 1 in
     * build_order (SEQ with nothing to drop, or every build_auto bars by itself). build_cue: the START for the next
     * groove in (set_now), SA_START_* */
    uint16_t build_out;
    uint8_t build_order[SA_LAYERS], build_n, build_auto, build_cue;
    int32_t trug[2];                                /* (Overfall FM) the bar a section's V vi IV V starts on, the one
                                                     * before's and this one's (SA_NO_TRUG: none): the CHAIN's */
    uint8_t freeze;                                 /* (Overfall FM) FREEZE: the groove as it is, nothing moves on by
                                                     * itself (no EVOLVE, ARC, LIVE's builds, CHAIN; INTRO all in); 1 the
                                                     * card, 2 an edit page open. Not saved; the settings untouched */
    bool build_req;
    /* 0.8.38, FADE (PLAY held): the whole mix down over a bar, then stopped. fade_gain: the master's gain now (the glue,
     * sa_audio_post), 0..1; after the stop it stays down a moment (the tails) and comes back for the keys */
    uint8_t fade_on;
    uint8_t paused, resumed;                        /* (Overfall FM) PLAY tapped: paused where it was (PLAY: on from
                                                     * there; resumed: that start a CONTINUE); a full stop is from the 1 */
    uint8_t ed_solo;                                /* (0.8.39) EDIT's SOLO: the drum row edited alone (its slot + 1; 0 none) */
    float fade_x, fade_gain, fade_rest;
    char msg[24];
    uint8_t msg_new;
    void (*sound)(void *ctx, const sa_event *e);
    void *sound_ctx;
    uint8_t set_gen;                                /* (Overfall FM) counts each arming (sa_set_arm) */
    uint32_t (*now)(void);                          /* (Overfall FM) DIAG: the clock (the glue's, DIAG on; else 0) */
    uint32_t t_line, t_slice, t_note;               /* (its ticks in do_tick: the bar line, the slices, the notes) */
    void (*on_bar)(void *ctx);                      /* (Overfall FM) on each bar line, before its notes (audio) */
    void (*on_set)(void *ctx);                      /* (Overfall FM) at a new pattern's bar line, playing (audio): its
                                                     * settings, made ready a bar ahead, go in before its first notes */
    /* (Overfall FM) REC: a track recorded from the keys or MIDI, a bar a take, overdubbed bar after bar */
    int8_t rec_layer;                               /* the layer recorded (-1 none) */
    uint8_t rec_state;                              /* SA_REC_* */
    uint8_t rec_wait;                               /* bar lines before it records (the count-in) */
    uint8_t rec_q, rec_cnt, rec_stop, rec_add;      /* (0.9) MENU > REC, 0 each as it always was: QUANT 1/16 1/8 1/4; COUNT
                                                     * 1 BAR, OFF, 2 BARS; STOP by hand, after 1 2 4 bars; TAKE NEW, ADD */
    uint8_t rec_left;                               /* .. the bars still to go (0: until REC) */
    uint8_t rec_all;                                /* the drums: every row (the kit across the keys), else rec_layer's */
    struct { int16_t bar; uint16_t tick; uint8_t layer, note, vel; } ca[SA_CATCH];   /* (Overfall FM) CATCH: what you played
                                                     * along, REC off, the last SA_CATCH keys down and up (vel 0) */
    uint8_t ca_w;                                   /* (the next one's place) */
    int8_t rec_step[SA_LAYERS][128];                /* a note held: the sixteenth it went down on (-1 none) */
} sa_groove;
enum { SA_REC_OFF, SA_REC_COUNT, SA_REC_ON };
void sa_rec(sa_groove *g, int layer, bool on);       /* (Overfall FM) REC: on: a bar's count-in (stopped: PLAY too);
                                                     * SA_L_DRUM0 + SA_DROWS: every drum row */
enum { SA_CATCH_NONE, SA_CATCH_STOPPED, SA_CATCH_DONE };
int sa_catch(sa_groove *g, int *layer);               /* (Overfall FM) CATCH: the last bar played along, into its track */
void sa_rec_note(sa_groove *g, int layer, int note, int vel, bool down);   /* a key or a MIDI note into it */
void sa_evolve_prep(sa_groove *g);            /* (Overfall FM) EVOLVE's next turn written ahead (the main loop) */
void sa_evolve_stale(sa_groove *g);           /* .. something changed: written again */

/* ---- the lists ---- */
const char *sa_dv_name(int dv);
uint8_t sa_dv_gm(int dv);                           /* the General MIDI note a drum voice plays */
int sa_mod_opts(int type);                          /* the modifier list for a layer type (OCT on synths only) */
sa_mod sa_mod_opt(int type, int i);
const char *sa_rate_name(int rate);
const char *sa_scale_name(int sc);
const char *sa_note_name(int pc);
void sa_prog_name(int prog, char *out, int max);    /* "i-VI" */
const char *sa_kit_name(int kit);

/* ---- the engine ---- */
void sa_defaults(sa_settings *s);                   /* the first groove: kick, hats, clap, bass, stab, in TECH */
void sa_settings_fix(sa_settings *s);               /* every field into its range (a loaded record) */
void sa_init(sa_groove *g, float sample_rate);
void sa_set_sound(sa_groove *g, void (*fn)(void *ctx, const sa_event *e), void *ctx);
void sa_edit_reset(sa_groove *g);                   /* the edit copy = what plays */
int sa_pending(const sa_groove *g);                 /* how many changes wait for REC (layers, plus 1 for the key) */
bool sa_layer_pending(const sa_groove *g, int l);
void sa_drop(sa_groove *g);                         /* SEQ: playing, on the next bar line; stopped, at once */
void sa_sound_now(sa_groove *g, int l, int sound);  /* a synth layer's sound, at once (in the copy too) */
void sa_fill(sa_groove *g, bool down);              /* the drum fill button: held from the next beat, a fill in place of
                                                     * the drums; let go: the groove again */
void sa_break(sa_groove *g, bool down);             /* BREAK: held, the drums and the bass out at once; let go: in on the 1 */
void sa_sweep(sa_groove *g, bool down);
enum { SA_START_FULL, SA_START_KICK, SA_START_PAD, SA_START_EMPTY, SA_STARTS };
void sa_build_next(sa_groove *g);                   /* LIVE: the next layer in, on the 1 (stopped: at once) */
const char *sa_build_name(const sa_groove *g, int l);   /* a layer's name in the build: LEAD .. BASS, a drum row */
int sa_build_peek(const sa_groove *g);              /* the next layer the build brings in, -1 none */
#define SA_INTROS 4                                 /* INTRO: OFF, 4, 8, 16 bars */
#define SA_ARCS 4                                   /* ARC: OFF, 16, 32, 64 bars */
int sa_intro_bars(int i);
int sa_arc_bars(int i);             /* SWEEP: held, the filter closes over two bars; let go: open at once */
/* a whole groove in (a set loaded, a fresh one): playing, on the next bar line; stopped, at once. What waits for REC
 * goes, the colour and the look stay. s is read on the bar line: the caller keeps it until then */
void sa_set_arm(sa_groove *g, const sa_settings *s);
/* a fresh groove from a seed: a kick, hats, a clap or snare and maybe more, a bass, stabs or a pad, now and then a
 * lead, a key, scale, progression, kit, tempo and swing that suit a club. The sounds come from the glue's lists */
typedef struct { const uint16_t *bass, *keys, *pad, *lead; uint8_t nbass, nkeys, npad, nlead; } sa_pool;
void sa_random(sa_settings *s, uint32_t seed, const sa_pool *p);
void sa_play(sa_groove *g, bool on);
void sa_pause(sa_groove *g);                       /* (Overfall FM) PLAY tapped: silent, the place kept for PLAY */
void sa_fade_out(sa_groove *g);                    /* (0.8.38) PLAY held: the mix out over a bar, then stopped */
void sa_process(sa_groove *g, int frames);
/* (Overfall FM) the composer: a track's part new in the edit copy (SEQ drops it; l: a synth layer, or SA_L_DRUM0 for every
 * drum row), steered by its FEEL; the same seed, the same part. On the GROOVE: new chords and every part */
void sa_compose(sa_groove *g, int l, uint32_t seed);
void sa_compose_groove(sa_groove *g, uint32_t seed);
/* (Overfall FM) a style's BEAT and BASS LINE, as Overfall's (of_comp.h DS_*, BS_*): how the composer writes the drums
 * and the bass in 4/4 (AUTO: its own, by FEEL). Kept in sa_settings.pad[1]: the beat low, the bass line high */
enum { SA_DS_AUTO, SA_DS_FOUR, SA_DS_DISCO, SA_DS_BREAK, SA_DS_80S, SA_DS_LATIN, SA_DS_SPARSE, SA_DS_DNB, SA_DS_SWING,
       SA_DS_MARCH, SA_DS_BOSSA, SA_DS_METAL, SA_DS_TRAP, SA_DSS };
enum { SA_BS_AUTO, SA_BS_OFFBEAT, SA_BS_OCTAVE, SA_BS_ROLL, SA_BS_TUMBAO, SA_BS_SUSTAIN, SA_BS_WALK, SA_BS_OOMPAH,
       SA_BS_BOSSA, SA_BS_RIFF, SA_BS_808, SA_BSS };
#define SA_BEAT_OF(s) ((s)->pad[1] & 15u)
#define SA_BASS_OF(s) ((s)->pad[1] >> 4)
/* the style's CHORDS track in held chords, a bar or a half, never stabs (AMBIENT, SCIFI, CINEMATIC) */
#define SA_CHELD(s) ((s)->pad[0] & 2u)
#define SA_CHELD_SET(s, on) ((s)->pad[0] = (uint8_t)(((s)->pad[0] & ~2u) | ((on) ? 2u : 0u)))
/* the style's BASS a drone: ARC's break leaves it in (SCIFI); BREAK by hand takes it out */
/* a song's Trugschluss (the deceptive cadence): this pattern's last time in the CHAIN ends V vi IV V, then home */
#define SA_TRUG(s) ((s)->pad[0] & 8u)
#define SA_TRUG_SET(s, on) ((s)->pad[0] = (uint8_t)(((s)->pad[0] & ~8u) | ((on) ? 8u : 0u)))
#define SA_NO_TRUG (-1000)
#define SA_BHOLD(s) ((s)->pad[0] & 4u)
#define SA_BHOLD_SET(s, on) ((s)->pad[0] = (uint8_t)(((s)->pad[0] & ~4u) | ((on) ? 4u : 0u)))
#define SA_BEAT_SET(s, ds, bs) ((s)->pad[1] = (uint8_t)(((ds) % SA_DSS) | ((bs) % SA_BSS) << 4))
/* (Overfall FM) the tracks, in HOME's order: a groove has any of them (none: EMPTY), each at most once */
enum { SA_TK_DRUMS, SA_TK_BASS, SA_TK_CHORD, SA_TK_LEAD, SA_TK_ARP, SA_TK_SFX, SA_TRACKS };
int sa_track_layer(int t);                          /* its layer (DRUMS: SA_L_DRUM0) */
bool sa_track_in(const sa_groove *g, int t);        /* in the groove (or waiting for SEQ to come in) */
uint8_t sa_tracks_of(const sa_settings *s);         /* the tracks s has, a bit a track */
void sa_track_add(sa_groove *g, int t, uint32_t seed);   /* in, the composer's part, from the next bar */
void sa_track_remove(sa_groove *g, int t);          /* out, at once */
void sa_set_track(sa_settings *s, const sa_settings *from, int t, bool in, uint32_t seed);   /* (Overfall FM) a pattern:
                                                    * track t out, or in as from has it, written for its key and chords */
uint8_t sa_tracks_pick(uint32_t seed);              /* a fresh groove's tracks (three or more) */
void sa_compose_settings(sa_settings *s, uint32_t seed, uint8_t tracks);   /* a groove written into s: those tracks */
void sa_all_off(sa_groove *g);
void sa_mute(sa_groove *g, int l, bool m);
void sa_midi_play(sa_groove *g, int layer, int note, int vel);   /* (MIDI IN: a note on a layer, vel 0 off) */
void sa_key(sa_groove *g, int k, int note, bool down, int layer);   /* a key on the layer (its part), snapped */
void sa_key_drum(sa_groove *g, int k, int dv, bool down);          /* a key playing a drum voice (SA_DV_*) */
bool sa_used(const sa_groove *g, int l);            /* a layer that plays or will (in either copy) */
int sa_snap(const sa_harm *h, int note);
int sa_degree(const sa_harm *h, int deg);          /* a scale degree (0 the root, 7 the octave up) in semitones */
/* a whole bar of one layer's code, for the screen: a bit per sixteenth (bar 0) */
uint16_t sa_preview(const sa_groove *g, const sa_code *c, int layer, int bar);
/* the own pattern (in the copy, the edits wait for REC): made from the ready pattern on the first edit */
void sa_own_make(sa_groove *g, sa_code *c);
enum { SA_CM_AUTO, SA_CM_NOTE, SA_CM_CHORD };       /* (Overfall FM) a synth track's MODE on EDIT */
bool sa_chordy(const sa_settings *s, const sa_code *c);   /* a synth track in MODE CHORD: its steps follow the chords;
                                                    * a key records the chord, itself the chord's lowest note */
bool sa_chord_can(const sa_settings *s, const sa_code *c);   /* (a synth track that can: not BASS, not LEAD) */
void sa_chord_mode(sa_groove *g, int layer, bool chord);   /* EDIT's MODE: NOTE or CHORD, the steps turned over */
int sa_chord_inv(const sa_groove *g, int note);     /* the chord now: which of its tones the note is (0 root, 1 third, 2
                                                    * fifth: the inversion it starts), -1 none */
void sa_key_chord(sa_groove *g, int k, int note, bool down, int layer);   /* a key: MODE CHORD the chord from it (a key
                                                    * not in the chord: nothing), else as sa_key */
static inline int sa_ft_get(const sa_code *c, int st)   /* a step's own chord type (MODE NOTE): 0..SA_CFREE-1 */
{
    int b = 3 * st;
    return ((c->ft[b >> 3] | (b >> 3 < 5 ? c->ft[(b >> 3) + 1] << 8 : 0)) >> (b & 7)) & 7;
}
static inline void sa_ft_set(sa_code *c, int st, int t)
{
    int b = 3 * st, i = b >> 3, sh = b & 7;
    uint16_t w = (uint16_t)(c->ft[i] | (i < 5 ? c->ft[i + 1] << 8 : 0));
    w = (uint16_t)((w & ~(7u << sh)) | ((unsigned)(t & 7) << sh));
    c->ft[i] = (uint8_t)w;
    if (i < 5) c->ft[i + 1] = (uint8_t)(w >> 8);
}
const char *sa_ctype_name(int t);                  /* (Overfall FM) MAJ MIN 7 MAJ7 .. as the TYPE card says it */
void sa_chord_label(int root, int type, char *out, int max);   /* "Fmaj7" */
void sa_my_from(sa_harm *h, int prog);             /* MY CHORDS filled with a progression's chords (its first time) */
void sa_step_chord(sa_groove *g, int layer, int step, const int *notes, int n);   /* MODE NOTE: keys together on a
                                                    * step: the chord they make (its root, its type), fixed */
int sa_chord_guess(const int *notes, int n, int *root);   /* the type the notes make (*root its root's note) */
bool sa_ft_has(const sa_code *c, int step, int key, int note);   /* a step's own chord: the note one of its tones */
static inline int sa_step_inv(const sa_code *c, int st)   /* a chord step's inversion (its sn: 1, 2; else 0) */
{
    return c->sn[st] == 1 || c->sn[st] == 2 ? c->sn[st] : 0;
}
void sa_step_drum(sa_groove *g, int layer, int step);           /* a drum hit on or off */
void sa_step_press(sa_groove *g, int l, int st, int note, bool off);   /* (Overfall FM) EDIT's keys: a step's note, again
                                                    * longer (to the bar's end), off: gone */
void sa_step_note(sa_groove *g, int layer, int step, int note); /* a note (snapped) on, the same again off; a chord
                                                                 * layer: the chord on or off */
void sa_step_len(sa_groove *g, int layer, int step, int d);   /* (a note's length; below 1: the note goes) */
bool sa_step_roll(sa_groove *g, int layer, int step, int d);  /* a drum hit's ROLL d up or down; false: no hit there */
void sa_drum_row_add(sa_groove *g, int row);           /* (Overfall FM) DRUM EDIT: a row into the groove */
bool sa_step_acc(sa_groove *g, int l, int st, int d);      /* (Overfall FM) DRUM EDIT: a hit's ACCENT, CHANCE, NUDGE */
bool sa_step_chance(sa_groove *g, int l, int st, int d);
bool sa_step_nudge(sa_groove *g, int l, int st, int d);
void sa_step_turn(sa_groove *g, int layer, int step, int d);  /* EDIT's NOTE knob: a rest gets a note (the one before,
                                                               * else the layer's root), a note moves d steps of the
                                                               * scale; a chord layer's step: the chord on or off */
void sa_pat_label(const sa_code *c, char *out, int max);       /* "MY STEPS" for an own one, else "OFF" */
/* (0.9) the LFO a track. to: what it moves (PITCH on an ARP: OFF, its notes too short to hear anything but out of tune);
 * at: how many turns in, by the bars gone by and the whole notes (another meter's bar is not one); val: -1..1 there */
static inline int sa_lfo_slot(int part) { return part >= 0 && part < 3 ? part : part == SA_PART_ARP ? 3 : part == SA_PART_SFX ? 4 : -1; }
int sa_lfo_to(const sa_settings *s, int part);
float sa_lfo_at(int rate, float bars, float wholes);
float sa_lfo_val(int shape, float at, int part);
/* the gates */
const char *sa_gate_name(int pat);
uint16_t sa_gate_mask(const sa_gate *gt);           /* its steps */
bool sa_gate_on(const sa_gate *gt);
void sa_gate_label(const sa_gate *gt, char *out, int max);     /* "TRANCE A", "TRANCE A EDIT", "MY GATE", "OFF" */
void sa_gate_step(sa_groove *g, int layer, int step);          /* a gate step on or off (the copy) */
void sa_gate_pick(sa_groove *g, int layer, int d);             /* the next ready gate (the copy) */

float sa_bar_pos(const sa_groove *g);   /* (Overfall FM) the band's place in bars, between ticks too */
#endif
