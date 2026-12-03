/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM's sounds on Felucca's engines, its kits on the DRUM engine, and how a layer sets its part's track: shared by
 * the firmware (sa_fw.c) and the host tests. Needs core.h (track_t, P_*, preset_t, the song) first.
 *
 * A synth layer is one of the sounds below: an engine and its factory preset, a sound of Overfall FM's own on that engine
 * (Sill's, the same author's), or an FM6 patch (sa_fm6.inc). The list runs BASS, KEYS (stabs and chords), PADS, LEADS,
 * FX. The PIANO is the SAMPLE engine's set 0 (tools/si_piano.py's: six notes of a Kawai grand, VCSL, CC0).
 *
 * A layer's CUTOFF takes the sound's brightness (the engine parameter `bright`) from what the preset has (100) down to
 * nothing (0); MAIN's FILTER does the same to every part at once. RESO is the engine's resonance where it has one
 * (ANALOG, TRIO, NOISE), DRIVE the track's DIST over the sound's own, ENV the filter envelope's amount (50: the
 * preset's).
 *
 * The AMBIENT sounds at the end of the list (pads, dub stabs, a rumbling bass) carry their own stereo spread, reverb
 * and delay; the others take their role's. The room is a big hall.
 *
 * The kits: the DRUM engine's model kits (all synthesised: no samples), each with its own tuning, tone, decay, snap
 * and drive; a drum layer's TUNE, TONE and DECAY move the whole kit around its own values. */
#ifndef SA_SOUNDS_H
#define SA_SOUNDS_H

#include "sa_layer.h"

enum { SAS_ANALOG = 0, SAS_PHASE = 2, SAS_LOFI = 3, SAS_SAMPLE = 4, SAS_VOICE = 5, SAS_TRIO = 6, SAS_WHEEL = 7,
       SAS_GRAIN = 8, SAS_PHYS = 9, SAS_DRUM = 10, SAS_NOISE = 11, SAS_FM6 = 12, SAS_OF = (int)ENGI_OVERFALL };   /* (OF: Overfall's synths) */
enum { SAS_KEEP = -1 };
enum { SAS_POLY = 0, SAS_MONO = 1, SAS_LEGATO = 2, SAS_UNISON = 3 };
enum { SAS_R_BASS, SAS_R_KEYS, SAS_R_PAD, SAS_R_LEAD, SAS_R_FX, SAS_ROLES };

typedef struct {
    const char *name;
    uint8_t role, engine, preset;
    int8_t dist, glide, voice;
    const preset_t *own;
    const uint8_t *fm6;
    int8_t bright, reso;                  /* the E parameters CUTOFF and RESO move (-1: none) */
    int8_t trim;                          /* added to the level (half-dB steps): each role's sounds at one loudness,
                                           * measured in the browser build with a pattern of their role */
    uint8_t wide, rev, dly;               /* the stereo spread of its voices, its reverb and delay sends (0: its role's) */
    uint8_t vib;                          /* (0.8.23) a vibrato that fades in after the note's start: the LFO's pitch
                                           * depth (1: +-19 cents, 2: +-38), 5.4 Hz, a third of a second in; 0 none */
    const struct sas_motion *mo;          /* (0.8.24) a RAVE sound's movement (0: none) */
    uint16_t ofs;                         /* (Overfall FM) an OVERFALL sound: Overfall's patch (sa_ofsounds.inc) */
} sas_sound;
/* (0.8.24) what moves in a RAVE sound: the envelope's pitch and shape depth (the pitch only on sounds without a
 * sustain: it ends on the note), the LFO (its tempo SYNC as Felucca's: 1 4BAR 2 2BAR 3 1/1 4 1/2 5 1/4 6 1/8 7 8T
 * 8 1/16 9 16T 10 1/32; its wave 0 SIN 1 TRI 2 SAW 3 SQR 4 S&H) onto the filter, the shape (PWM, the sync) and the level */
typedef struct sas_motion { int8_t epit, eshp; uint8_t lsync, lwave; int8_t lflt, lshp; uint8_t lamp; } sas_motion;

/* ---- the own sounds (Felucca's preset layout: {name, E0..E7, ATK DEC SUS REL, ENV->FLT, mono, FX(dist, chorus,
 * delay, reverb)}; ANALOG's E: WAVE DTN MIX NOIS CUT RES DRV KTR). Sill's, as they are ---- */
/* (0.7.1) DTN at most 12..16 cents on the chord, pad and lead sounds: two saws 30..42 cents apart beat
 * sourly in a chord (TRANCE was way off); REESE and HOOVER keep theirs, it is their sound */
static const preset_t SAS_SUPER = {"SUPER", {0, 14, 64, 0, 110, 22, 12, 64}, {0, 64, 84, 26}, 12, 0, FX(0, 60, 25, 25)};
static const preset_t SAS_SUPERLEAD = {"SUPER LEAD", {0, 12, 64, 0, 112, 18, 16, 64}, {1, 60, 104, 30}, 8, 1,
                                       FX(0, 50, 35, 30)};
static const preset_t SAS_OCTAVE = {"OCTAVE", {6, 0, 40, 0, 62, 35, 20, 64}, {0, 52, 60, 14}, 30, 1, FX(5, 0, 5, 10)};
static const preset_t SAS_REESE = {"REESE", {0, 22, 64, 0, 58, 20, 15, 64}, {0, 80, 110, 18}, 6, 1, FX(0, 0, 0, 8)};
static const preset_t SAS_HOOVER = {"HOOVER", {4, 38, 64, 0, 96, 30, 20, 64}, {0, 70, 100, 30}, 16, 1, FX(6, 40, 20, 25)};
static const preset_t SAS_DUBCHORD = {"DUB CHORD", {1, 14, 64, 0, 86, 32, 10, 64}, {0, 58, 46, 20}, 22, 0,
                                      FX(0, 40, 30, 30)};
static const preset_t SAS_TRANCESTAB = {"TRANCE", {0, 12, 64, 0, 110, 24, 12, 64}, {0, 58, 30, 18}, 36, 0, FX(0, 50, 40, 30)};
static const preset_t SAS_TECHBASS = {"TECH BASS", {0, 0, 0, 0, 70, 40, 12, 64}, {0, 46, 30, 10}, 34, 1, FX(0, 0, 0, 6)};
static const preset_t SAS_SINEBASS = {"SINE BASS", {3, 0, 0, 0, 127, 0, 25, 0}, {0, 70, 100, 12}, 0, 1, FX(0, 0, 0, 4)};
static const preset_t SAS_WHISTLE = {"WHISTLE", {3, 0, 0, 6, 127, 0, 0, 64}, {6, 70, 110, 25}, 0, 1, FX(0, 20, 40, 45)};
static const preset_t SAS_ROBOT = {"ROBOT", {0, 64, 40, 0, 127, 0, 110, 0}, {2, 70, 110, 30}, 0, 1, FX(0, 15, 30, 25)};

/* ---- the ambient sounds (0.3): wide, slow pads, dub stabs with long tails, a rumbling bass. ANALOG's WAVE: 0 SAW
 * 1 SQR 2 TRI 3 SIN 4 PWM 5 SYNC 6 SUB ---- */
static const preset_t SAS_WIDEPAD = {"WIDE PAD", {0, 16, 64, 0, 72, 12, 0, 32}, {70, 90, 115, 100}, 8, 0, FX(0, 100, 20, 90)};
static const preset_t SAS_DARKPAD = {"DARK PAD", {1, 14, 64, 0, 48, 18, 0, 32}, {90, 90, 115, 105}, 6, 0, FX(0, 80, 10, 90)};
static const preset_t SAS_GLASS = {"GLASS", {2, 14, 64, 0, 100, 8, 0, 48}, {60, 90, 110, 100}, 4, 0, FX(0, 90, 35, 95)};
static const preset_t SAS_VAPOR = {"VAPOR", {0, 16, 64, 40, 64, 20, 0, 32}, {100, 90, 110, 110}, 10, 0, FX(0, 90, 20, 100)};
static const preset_t SAS_SWELL = {"SWELL", {4, 16, 50, 0, 80, 14, 0, 40}, {118, 100, 120, 110}, 20, 0, FX(0, 80, 25, 95)};
static const preset_t SAS_NIGHT = {"NIGHT", {0, 10, 40, 0, 56, 28, 6, 32}, {85, 100, 112, 100}, 24, 0, FX(0, 70, 30, 90)};
static const preset_t SAS_DRONEPAD = {"DRONE PAD", {6, 14, 64, 0, 60, 16, 8, 32}, {90, 100, 120, 115}, 4, 0, FX(0, 90, 10, 100)};
static const preset_t SAS_SKY = {"SKY", {3, 14, 64, 8, 110, 0, 0, 64}, {90, 100, 115, 110}, 0, 0, FX(0, 110, 30, 110)};
static const preset_t SAS_TAPEPAD = {"TAPE PAD", {0, 18, 64, 12, 58, 10, 18, 32}, {70, 90, 110, 95}, 6, 0, FX(0, 60, 10, 80)};
static const preset_t SAS_CHOIRAIR = {"CHOIR AIR", {0, 0, 40, 0, 40, 26, 64, 6}, {60, 90, 112, 90}, 0, 0, FX(0, 90, 15, 100)};
static const preset_t SAS_DUBSTAB = {"DUB STAB", {1, 14, 64, 0, 78, 34, 10, 64}, {0, 58, 40, 24}, 26, 0, FX(0, 50, 90, 70)};
static const preset_t SAS_SPACESTAB = {"SPACE STAB", {0, 14, 64, 0, 96, 22, 8, 64}, {0, 52, 30, 40}, 30, 0, FX(0, 70, 60, 100)};
static const preset_t SAS_ECHOCHORD = {"ECHO CHORD", {4, 14, 64, 0, 84, 30, 0, 64}, {0, 50, 20, 30}, 28, 0, FX(0, 40, 100, 60)};
static const preset_t SAS_RUMBLE = {"RUMBLE", {0, 12, 64, 0, 46, 10, 40, 32}, {0, 80, 100, 40}, 10, 1, FX(0, 0, 0, 70)};
static const preset_t SAS_DEEPSUB = {"DEEP SUB", {3, 0, 0, 0, 127, 0, 0, 0}, {2, 80, 120, 30}, 0, 1, FX(0, 0, 0, 4)};
static const preset_t SAS_AIRLEAD = {"AIR LEAD", {3, 6, 64, 6, 110, 0, 0, 64}, {10, 80, 110, 60}, 0, 1, FX(0, 40, 70, 80)};
/* (0.8.23) the LEADS made for the STYLEs, one or two each where a style had none or a borrowed one. ANALOG's E as
 * above; TRIO's: WAVE INT2 INT3 DTN MODE CUT RES PW; VOICE's: VOWL VOWL2 TALK SHIFT BUZZ BRTH Q RAND */
static const preset_t SAS_SOFTLEAD = {"SOFT LEAD", {2, 8, 40, 0, 74, 12, 0, 48}, {6, 70, 105, 45}, 10, 1, FX(0, 30, 50, 55)};
static const preset_t SAS_FILTERLEAD = {"FILTER LEAD", {0, 10, 64, 0, 56, 64, 22, 64}, {2, 66, 96, 30}, 40, 1, FX(5, 30, 40, 30)};
static const preset_t SAS_BLIP = {"BLIP", {1, 0, 0, 0, 52, 44, 10, 64}, {0, 40, 0, 22}, 50, 1, FX(0, 0, 70, 30)};
static const preset_t SAS_DARKSAW = {"DARK SAW", {6, 8, 50, 0, 50, 56, 30, 64}, {0, 70, 80, 30}, 30, 1, FX(10, 0, 50, 40)};
static const preset_t SAS_ACIDLEAD = {"ACID LEAD", {1, 0, 0, 0, 44, 106, 36, 64}, {0, 50, 30, 25}, 52, 1, FX(25, 0, 60, 20)};
static const preset_t SAS_PLUCKLEAD = {"PLUCK LEAD", {0, 10, 64, 0, 40, 30, 0, 64}, {0, 58, 20, 40}, 52, 1, FX(0, 30, 90, 50)};
static const preset_t SAS_RAVELEAD = {"RAVE LEAD", {4, 14, 64, 0, 92, 22, 40, 64}, {0, 64, 100, 30}, 20, 1, FX(20, 30, 40, 30)};
static const preset_t SAS_DUBLEAD = {"DUB LEAD", {2, 6, 64, 0, 64, 20, 0, 48}, {4, 60, 40, 60}, 15, 1, FX(0, 20, 110, 70)};
static const preset_t SAS_STRINGLEAD = {"STRING LEAD", {0, 12, 64, 0, 80, 10, 0, 48}, {24, 80, 110, 50}, 6, 1, FX(0, 100, 20, 50)};
static const preset_t SAS_PANFLUTE = {"PAN FLUTE", {3, 0, 0, 22, 90, 10, 0, 64}, {10, 70, 100, 40}, 0, 1, FX(0, 20, 40, 60)};
static const preset_t SAS_SCREECH = {"SCREECH", {0, 18, 64, 0, 96, 40, 90, 64}, {0, 60, 100, 25}, 10, 1, FX(40, 0, 30, 25)};
static const preset_t SAS_VOXCHOP = {"VOX CHOP", {64, 20, 30, 0, 90, 20, 80, 40}, {0, 50, 30, 30}, 0, 1, FX(0, 20, 60, 40)};
static const preset_t SAS_TRIOACID = {"RUBBER", {2, 0, 0, 3, 0, 46, 100, 40}, {0, 52, 40, 25}, 50, 1, FX(15, 0, 55, 20)};
/* (0.8.24) RAVE: ten wild ones, detuned squares and saws that stab, gate, sweep and scream */
static const preset_t SAS_STORM = {"STORM", {1, 16, 64, 0, 100, 30, 45, 64}, {0, 56, 0, 18}, 34, 1, FX(25, 30, 70, 30)};
static const preset_t SAS_TWISTER = {"TWISTER", {1, 16, 64, 0, 96, 30, 45, 64}, {0, 64, 110, 20}, 20, 1, FX(20, 30, 60, 30)};
static const preset_t SAS_BUZZSAW = {"BUZZSAW", {4, 20, 64, 0, 100, 25, 70, 64}, {0, 64, 110, 20}, 16, 1, FX(30, 20, 40, 25)};
static const preset_t SAS_SIREN = {"SIREN", {5, 40, 127, 0, 110, 20, 50, 64}, {0, 64, 110, 25}, 10, 1, FX(20, 20, 50, 35)};
static const preset_t SAS_ZAPPER = {"ZAPPER", {2, 6, 64, 0, 110, 10, 30, 64}, {0, 50, 0, 20}, 0, 1, FX(10, 0, 70, 30)};
static const preset_t SAS_WOBBLER = {"WOBBLER", {6, 8, 64, 0, 60, 70, 40, 64}, {0, 64, 115, 20}, 10, 1, FX(20, 0, 40, 25)};
static const preset_t SAS_POWER = {"POWER", {0, 7, 12, 8, 0, 96, 30, 64}, {0, 60, 70, 20}, 20, 1, FX(25, 0, 40, 25)};
static const preset_t SAS_HYPERSAW = {"HYPERSAW", {0, 0, 0, 30, 0, 110, 15, 64}, {0, 64, 105, 30}, 10, 1, FX(15, 100, 50, 40)};
static const preset_t SAS_TORNADO = {"TORNADO", {1, 12, 64, 40, 88, 80, 30, 64}, {0, 64, 110, 30}, 10, 1, FX(15, 20, 50, 40)};
static const preset_t SAS_STROBE = {"STROBE", {4, 14, 64, 0, 96, 20, 30, 64}, {0, 64, 115, 20}, 10, 1, FX(15, 30, 40, 30)};
/*                                   epit eshp lsync lwave lflt lshp lamp */
static const sas_motion SAM_STORM = {3, 0, 0, 0, 0, 0, 0};
static const sas_motion SAM_TWISTER = {0, 0, 8, 3, 0, 0, 110};      /* a 1/16 gate */
static const sas_motion SAM_BUZZSAW = {0, 0, 6, 1, 0, 40, 0};       /* the pulse's width, by the 1/8 */
static const sas_motion SAM_SIREN = {0, 50, 2, 1, 0, 40, 0};        /* the sync swept by the note and over 2 bars */
static const sas_motion SAM_ZAPPER = {63, 0, 0, 0, 0, 0, 0};        /* down an octave as it hits */
static const sas_motion SAM_WOBBLER = {0, 0, 6, 1, 45, 0, 0};       /* the filter by the 1/8 */
static const sas_motion SAM_DUBWOB = {0, 0, 5, 1, 60, 0, 0};        /* (0.8.45) the filter by the beat: wob, wob, wob */
static const sas_motion SAM_TORNADO = {0, 0, 1, 1, 28, 0, 0};       /* the filter over 4 bars */
static const sas_motion SAM_STROBE = {0, 0, 10, 3, 0, 0, 127};      /* a 1/32 gate */
/* (0.8.41) the STYLES' own: a bass and a chord sound made for each style. ANALOG's E: WAVE DTN MIX NOIS CUT RES DRV
 * KTR (WAVE 0 SAW 1 SQR 2 TRI 3 SIN 4 PWM 5 SYNC 6 SUB); VOICE's: VOWL VOWL2 TALK SHIFT BUZZ BRTH Q RAND */
static const preset_t SAS_VELVETSUB = {"VELVET SUB", {3, 0, 0, 0, 90, 0, 15, 0}, {3, 70, 115, 40}, 0, 1, FX(0, 0, 0, 10)};
static const preset_t SAS_DISCOBASS = {"DISCO BASS", {0, 8, 40, 0, 42, 48, 22, 64}, {0, 55, 40, 20}, 45, 1, FX(0, 0, 0, 5)};
static const preset_t SAS_WARMBASS = {"WARM BASS", {2, 4, 40, 0, 62, 8, 12, 48}, {1, 70, 100, 30}, 10, 1, FX(0, 0, 0, 5)};
static const preset_t SAS_TECHPLUCK = {"TECH PLUCK", {1, 0, 0, 0, 40, 60, 25, 64}, {0, 45, 20, 15}, 50, 1, FX(0, 0, 0, 5)};
static const preset_t SAS_CLICKBASS = {"CLICK BASS", {3, 0, 0, 14, 80, 0, 10, 64}, {0, 42, 40, 15}, 20, 1, FX(0, 0, 0, 5)};
static const preset_t SAS_DARKROLL = {"DARK ROLL", {6, 6, 50, 0, 40, 40, 45, 64}, {0, 60, 70, 20}, 25, 1, FX(5, 0, 0, 5)};
static const preset_t SAS_HARDBASS = {"HARD BASS", {0, 14, 64, 0, 70, 30, 95, 64}, {0, 60, 100, 20}, 15, 1, FX(45, 0, 0, 5)};
static const preset_t SAS_BUZZBASS = {"BUZZ BASS", {4, 10, 64, 0, 80, 20, 90, 64}, {0, 50, 90, 15}, 10, 1, FX(60, 0, 0, 5)};
static const preset_t SAS_ACIDSQ = {"ACID SQUARE", {1, 0, 0, 0, 40, 105, 35, 64}, {0, 50, 30, 20}, 52, 1, FX(20, 0, 20, 5)};
static const preset_t SAS_ROLLING = {"ROLLING", {0, 10, 64, 0, 60, 30, 20, 64}, {0, 48, 25, 15}, 30, 1, FX(0, 0, 0, 5)};
static const preset_t SAS_PROGBASS = {"PROG BASS", {0, 6, 64, 0, 45, 35, 15, 64}, {2, 70, 80, 30}, 20, 1, FX(0, 0, 0, 8)};
static const preset_t SAS_FUNKBASS = {"FUNK BASS", {1, 0, 0, 0, 35, 55, 12, 64}, {0, 50, 50, 20}, 55, 1, FX(0, 0, 0, 5)};
static const preset_t SAS_LOGDRUM = {"LOG DRUM", {3, 0, 0, 0, 110, 0, 25, 64}, {0, 48, 0, 35}, 0, 1, FX(0, 0, 0, 15)};
static const preset_t SAS_WARPBASS = {"WARP BASS", {6, 8, 64, 0, 52, 50, 30, 64}, {0, 64, 110, 20}, 10, 1, FX(10, 0, 0, 5)};
static const preset_t SAS_NEURO = {"NEURO", {0, 24, 64, 0, 55, 35, 60, 64}, {0, 70, 110, 20}, 10, 1, FX(25, 0, 0, 5)};
static const preset_t SAS_DUBSUB = {"DUB SUB", {3, 0, 0, 0, 80, 0, 8, 0}, {2, 75, 110, 45}, 0, 1, FX(0, 0, 0, 20)};
static const preset_t SAS_BOWEDBASS = {"BOWED BASS", {2, 6, 64, 0, 55, 10, 5, 32}, {40, 80, 110, 60}, 5, 1, FX(0, 20, 0, 40)};
static const preset_t SAS_ZAPBASS = {"ZAP BASS", {1, 0, 0, 0, 70, 40, 30, 64}, {0, 70, 0, 30}, 20, 1, FX(10, 0, 0, 5)};
static const preset_t SAS_DONK = {"DONK", {3, 0, 0, 0, 100, 20, 30, 64}, {0, 38, 0, 20}, 10, 1, FX(10, 0, 0, 10)};
static const preset_t SAS_LOFIBASS = {"LOFI BASS", {2, 0, 0, 6, 48, 5, 30, 48}, {1, 65, 95, 25}, 5, 1, FX(15, 0, 0, 10)};
static const preset_t SAS_MISTPAD = {"MIST PAD", {4, 10, 64, 6, 45, 20, 0, 32}, {100, 90, 115, 110}, 6, 0, FX(0, 90, 20, 95)};
static const preset_t SAS_FILTERSTAB = {"FILTER STAB", {0, 10, 64, 0, 45, 55, 20, 64}, {0, 55, 30, 30}, 45, 0, FX(5, 40, 30, 40)};
static const preset_t SAS_DEEPCHORD = {"DEEP CHORD", {1, 8, 64, 0, 52, 25, 5, 48}, {0, 60, 30, 40}, 25, 0, FX(0, 40, 50, 70)};
static const preset_t SAS_HOUSESTAB = {"HOUSE STAB", {1, 4, 40, 0, 70, 15, 10, 64}, {0, 45, 10, 25}, 20, 0, FX(0, 20, 40, 40)};
static const preset_t SAS_BLIPCHORD = {"BLIP CHORD", {3, 0, 0, 0, 110, 0, 0, 64}, {0, 35, 0, 25}, 0, 0, FX(0, 0, 80, 50)};
static const preset_t SAS_HYPNOSTAB = {"HYPNO STAB", {0, 12, 64, 0, 42, 60, 30, 48}, {0, 60, 20, 35}, 35, 0, FX(5, 20, 70, 60)};
static const preset_t SAS_HARDSTAB = {"HARD STAB", {0, 16, 64, 0, 80, 30, 85, 64}, {0, 45, 10, 20}, 20, 0, FX(40, 0, 20, 30)};
static const preset_t SAS_ALARM = {"ALARM", {1, 18, 64, 0, 95, 20, 60, 64}, {0, 55, 0, 20}, 10, 0, FX(30, 20, 20, 30)};
static const preset_t SAS_ACIDCHORD = {"ACID CHORD", {0, 8, 64, 0, 40, 90, 30, 64}, {0, 48, 20, 20}, 55, 0, FX(15, 0, 50, 30)};
static const preset_t SAS_GATEDSUPER = {"GATED SUPER", {0, 24, 64, 0, 90, 15, 10, 48}, {0, 64, 115, 30}, 5, 0, FX(0, 90, 40, 60)};
static const preset_t SAS_PROGPAD = {"PROG PAD", {0, 14, 64, 0, 50, 25, 0, 48}, {60, 85, 110, 80}, 20, 0, FX(0, 80, 40, 80)};
static const preset_t SAS_DISCOSTR = {"DISCO STRINGS", {0, 12, 64, 0, 85, 8, 0, 48}, {20, 80, 112, 45}, 5, 0, FX(0, 110, 10, 50)};
static const preset_t SAS_SOFTKEYS = {"SOFT KEYS", {2, 4, 40, 0, 80, 5, 5, 64}, {0, 70, 40, 45}, 10, 0, FX(0, 30, 30, 50)};
static const preset_t SAS_STABORGAN = {"STAB ORGAN", {1, 6, 64, 0, 90, 5, 15, 64}, {0, 40, 60, 20}, 0, 0, FX(0, 40, 20, 35)};
static const preset_t SAS_BREAKSTAB = {"BREAK STAB", {0, 20, 64, 0, 85, 25, 40, 64}, {0, 50, 15, 25}, 25, 0, FX(15, 40, 40, 50)};
/* (0.8.45) DUB SKANK made over: it was a click under its echo (quiet, all decay); now detuned saws, a body that holds a
 * moment, the filter's envelope, into the long echo */
static const preset_t SAS_DUBSKANK = {"DUB SKANK", {0, 14, 64, 0, 66, 40, 8, 64}, {0, 52, 30, 30}, 36, 0, FX(0, 40, 110, 70)};
/* (0.8.45) DUB's raw wobble lead: a driven saw on a sub, the resonant filter swung by the beat, into the echo */
static const preset_t SAS_DUBWOB = {"DUB WOB", {0, 6, 64, 0, 50, 85, 45, 64}, {0, 64, 115, 25}, 10, 1, FX(10, 10, 90, 50)};
static const preset_t SAS_AURORA = {"AURORA", {4, 12, 64, 10, 55, 20, 0, 32}, {120, 100, 120, 120}, 8, 0, FX(0, 100, 40, 120)};
static const preset_t SAS_ROBOTCHOIR = {"ROBOT CHOIR", {40, 90, 60, 0, 100, 10, 90, 10}, {10, 70, 100, 40}, 0, 0, FX(0, 40, 30, 40)};
static const preset_t SAS_HAPPYSTAB = {"HAPPY STAB", {4, 14, 64, 0, 95, 15, 25, 64}, {0, 55, 40, 25}, 15, 0, FX(10, 40, 30, 40)};
static const preset_t SAS_DUSTYKEYS = {"DUSTY KEYS", {2, 6, 40, 8, 55, 5, 15, 48}, {0, 70, 40, 40}, 10, 0, FX(10, 30, 20, 60)};
/*                                     epit eshp lsync lwave lflt lshp lamp */
static const sas_motion SAM_LOGDRUM = {30, 0, 0, 0, 0, 0, 0};       /* the log drum's fall */
static const sas_motion SAM_WARP = {0, 0, 6, 1, 35, 0, 0};          /* the filter by the 1/8 */
static const sas_motion SAM_NEURO = {0, 0, 5, 0, 30, 0, 0};         /* the filter by the 1/4 */
static const sas_motion SAM_ZAPBASS = {24, 0, 0, 0, 0, 0, 0};
static const sas_motion SAM_DONK = {40, 0, 0, 0, 0, 0, 0};
static const sas_motion SAM_HYPNO = {0, 0, 1, 1, 20, 0, 0};         /* the filter drifting over 4 bars */
static const sas_motion SAM_ALARM = {6, 0, 0, 0, 0, 0, 0};
static const sas_motion SAM_GATED = {0, 0, 8, 3, 0, 0, 110};        /* the trance gate, 1/16 */
static const sas_motion SAM_PROGPAD = {0, 0, 2, 1, 18, 0, 0};       /* the filter over 2 bars */
static const sas_motion SAM_SOFTKEYS = {0, 0, 5, 0, 0, 0, 30};      /* a tremolo by the 1/4 */
static const sas_motion SAM_AURORA = {0, 0, 1, 1, 22, 0, 0};

#include "sa_fm6.inc"

#define S(n, r, e, p, b, rs, v, tr) {(n), (r), (uint8_t)(e), (uint8_t)(p), SAS_KEEP, SAS_KEEP, (int8_t)(v), 0, 0, \
                                      (int8_t)(b), (int8_t)(rs), (int8_t)(tr)}
#define SG(n, r, e, p, gl, v, b, rs, tr) {(n), (r), (uint8_t)(e), (uint8_t)(p), SAS_KEEP, (int8_t)(gl), (int8_t)(v), 0, 0, \
                                          (int8_t)(b), (int8_t)(rs), (int8_t)(tr)}
#define SO(n, r, e, own, gl, v, b, rs, tr) {(n), (r), (uint8_t)(e), 0, SAS_KEEP, (int8_t)(gl), (int8_t)(v), &(own), 0, \
                                            (int8_t)(b), (int8_t)(rs), (int8_t)(tr)}
/* an ambient sound: its spread, reverb and delay sends its own */
#define SA(n, r, e, own, gl, v, b, rs, tr, w, rv, dl) {(n), (r), (uint8_t)(e), 0, SAS_KEEP, (int8_t)(gl), (int8_t)(v), &(own), \
                                                      0, (int8_t)(b), (int8_t)(rs), (int8_t)(tr), (w), (rv), (dl)}
/* (0.8.23) a lead of the styles: its glide, CUTOFF and RESO's E, trim, spread, reverb and delay, vibrato */
#define SL(n, e, own, gl, b, rs, tr, w, rv, dl, vb) {(n), SAS_R_LEAD, (uint8_t)(e), 0, SAS_KEEP, (int8_t)(gl), SAS_LEGATO, \
                                                     &(own), 0, (int8_t)(b), (int8_t)(rs), (int8_t)(tr), (w), (rv), (dl), (vb)}
/* (0.8.24) a RAVE lead: as SL, and its movement (0: none) */
#define SR(n, e, own, gl, b, rs, tr, w, rv, dl, mo) {(n), SAS_R_LEAD, (uint8_t)(e), 0, SAS_KEEP, (int8_t)(gl), SAS_LEGATO, \
                                                     &(own), 0, (int8_t)(b), (int8_t)(rs), (int8_t)(tr), (w), (rv), (dl), 0, (mo)}
/* (0.8.41) a style's own bass or chord: its role and voice, glide, CUTOFF and RESO's E, trim, spread, reverb, delay,
 * vibrato and movement */
#define SX(n, r, e, own, gl, v, b, rs, tr, w, rv, dl, vb, mo) {(n), (r), (uint8_t)(e), 0, SAS_KEEP, (int8_t)(gl), \
                                                              (int8_t)(v), &(own), 0, (int8_t)(b), (int8_t)(rs), \
                                                              (int8_t)(tr), (w), (rv), (dl), (vb), (mo)}
#define SF(n, r, patch, gl, v, tr) {(n), (r), (uint8_t)SAS_FM6, 0, SAS_KEEP, (int8_t)(gl), (int8_t)(v), 0, (patch), 2, -1, \
                                    (int8_t)(tr)}
#define B SAS_R_BASS
#define K SAS_R_KEYS
#define P SAS_R_PAD
#define L SAS_R_LEAD
#define F SAS_R_FX
/* the synth sounds, in the SOUND chip's order (0 and 1: the first groove's bass and stab, sa_layer.c). (Overfall FM)
 * Overfall's first: its built-in sounds, the SOUND page's hundred and its made library, on the OVERFALL engine (EDIT 1
 * the sound, EDIT 2 its BRIGHT: CUTOFF); then Sardine's, those Overfall has no sound of the same name for */
enum { SAS_OFS_BASE = __COUNTER__ };
#define OFS(n, r, ...) {(n), (r), (uint8_t)SAS_OF, 0, 0, SAS_KEEP, (int8_t)((r) == B ? SAS_MONO : SAS_POLY), 0, 0, 1, -1, 0, \
                        0, 0, 0, 0, 0, (uint16_t)(__COUNTER__ - SAS_OFS_BASE - 1)},
static const sas_sound SAS_SOUND[] = {
#include "sa_ofsounds.inc"
#undef OFS
    SO("TECH BASS", B, SAS_ANALOG, SAS_TECHBASS, SAS_KEEP, SAS_MONO, 4, 5, 2),
    SO("DUB CHORD", K, SAS_ANALOG, SAS_DUBCHORD, SAS_KEEP, SAS_POLY, 4, 5, 6),
    /* BASS */
    S("SUB", B, SAS_ANALOG, 7, 4, 5, SAS_MONO, -13),
    S("SQUARE", B, SAS_ANALOG, 2, 4, 5, SAS_MONO, -1),
    SG("ACID", B, SAS_ANALOG, 4, 18, SAS_LEGATO, 4, 5, 6),
    SO("OCTAVE", B, SAS_ANALOG, SAS_OCTAVE, SAS_KEEP, SAS_MONO, 4, 5, -1),
    SO("SINE BASS", B, SAS_ANALOG, SAS_SINEBASS, SAS_KEEP, SAS_MONO, -1, -1, -14),
    S("FAT BASS", B, SAS_TRIO, 0, 5, 6, SAS_MONO, 2),
    S("WAVE BASS", B, SAS_LOFI, 1, 7, -1, SAS_MONO, -4),   /* (LOFI: E7 TONE, its low-pass; E6 is its ARP) */
    SF("SLAP", B, SA_FM6_SLAPBASS, SAS_KEEP, SAS_MONO, 0),
    SF("FRETLESS", B, SA_FM6_FRETLESS, 22, SAS_LEGATO, -5),
    SF("GROWL", B, SA_FM6_GROWL, SAS_KEEP, SAS_MONO, -6),
    SG("WOW BASS", B, SAS_VOICE, 2, 24, SAS_LEGATO, -1, -1, -3),
    SG("ORGAN BASS", B, SAS_WHEEL, 1, SAS_KEEP, SAS_MONO, 3, -1, -4),
    /* KEYS */
    S("PIANO", K, SAS_SAMPLE, 0, 4, -1, SAS_POLY, -10),
    S("FULL ORGAN", K, SAS_WHEEL, 0, 3, -1, SAS_POLY, 0),
    SF("TECH STAB", K, SA_FM6_TECHSTAB, SAS_KEEP, SAS_POLY, 12),
    SO("SUPER", K, SAS_ANALOG, SAS_SUPER, SAS_KEEP, SAS_POLY, 4, 5, -6),
    SO("TRANCE", K, SAS_ANALOG, SAS_TRANCESTAB, SAS_KEEP, SAS_POLY, 4, 5, 6),
    S("E-PIANO", K, SAS_FM6, 0, 2, -1, SAS_POLY, -7),
    S("HORNS", K, SAS_PHASE, 0, 2, -1, SAS_POLY, -17),
    S("RAVE", K, SAS_ANALOG, 6, 4, 5, SAS_POLY, -5),
    S("SINE KEY", K, SAS_ANALOG, 5, 4, 5, SAS_POLY, -4),
    S("GOSPEL", K, SAS_WHEEL, 2, 3, -1, SAS_POLY, -2),
    /* PADS */
    S("STRINGS", P, SAS_ANALOG, 11, 4, 5, SAS_POLY, -11),
    S("PWM STR", P, SAS_ANALOG, 3, 4, 5, SAS_POLY, -9),
    S("CLOUD", P, SAS_GRAIN, 0, 7, -1, SAS_POLY, 10),
    S("SHIMMER", P, SAS_GRAIN, 3, 7, -1, SAS_POLY, 6),
    S("FROZEN", P, SAS_GRAIN, 2, 7, -1, SAS_POLY, 12),
    S("VIOLINS", P, SAS_PHASE, 2, 2, -1, SAS_POLY, -14),
    S("DRONE", P, SAS_PHYS, 7, 2, -1, SAS_POLY, 8),
    S("BOWED", P, SAS_PHYS, 3, 2, -1, SAS_POLY, 1),
    /* LEADS */
    S("SAW LEAD", L, SAS_ANALOG, 0, 4, 5, SAS_MONO, -6),
    SO("SUPER LEAD", L, SAS_ANALOG, SAS_SUPERLEAD, 6, SAS_UNISON, 4, 5, -8),
    S("ARP LEAD", L, SAS_TRIO, 1, 5, 6, SAS_MONO, -2),
    S("PULSE", L, SAS_LOFI, 0, 7, -1, SAS_MONO, -7),
    S("CHIP", L, SAS_LOFI, 2, 7, -1, SAS_MONO, -8),
    SG("VOX LEAD", L, SAS_VOICE, 1, 10, SAS_LEGATO, -1, -1, -22),
    SO("ROBOT", L, SAS_VOICE, SAS_ROBOT, SAS_KEEP, SAS_LEGATO, -1, -1, -24),
    S("BRASS", L, SAS_ANALOG, 9, 4, 5, SAS_MONO, 1),
    S("WIRE", L, SAS_PHASE, 5, 2, -1, SAS_MONO, -4),
    S("RESO", L, SAS_PHASE, 3, 2, -1, SAS_MONO, 9),
    /* FX */
    S("WIND", F, SAS_NOISE, 0, 2, 3, SAS_POLY, 0),
    S("ARCADE", F, SAS_NOISE, 2, 2, 3, SAS_POLY, 0),
    S("METAL", F, SAS_NOISE, 3, 2, 3, SAS_POLY, 0),
    S("GLITCH", F, SAS_GRAIN, 1, 7, -1, SAS_POLY, 0),
    S("WHISPER", F, SAS_VOICE, 3, -1, -1, SAS_POLY, -6),
    /* AMBIENT (0.3, after the others: the saved layers keep their sounds) */
    SA("WIDE PAD", P, SAS_ANALOG, SAS_WIDEPAD, SAS_KEEP, SAS_POLY, 4, 5, -16, 127, 90, 20),
    SA("DARK PAD", P, SAS_ANALOG, SAS_DARKPAD, SAS_KEEP, SAS_POLY, 4, 5, -2, 110, 95, 10),
    SA("GLASS", P, SAS_ANALOG, SAS_GLASS, SAS_KEEP, SAS_POLY, 4, 5, -16, 120, 100, 35),
    SA("VAPOR", P, SAS_ANALOG, SAS_VAPOR, SAS_KEEP, SAS_POLY, 4, 5, -16, 127, 110, 20),
    SA("SWELL", P, SAS_ANALOG, SAS_SWELL, SAS_KEEP, SAS_POLY, 4, 5, 0, 110, 95, 25),
    SA("NIGHT", P, SAS_ANALOG, SAS_NIGHT, SAS_KEEP, SAS_POLY, 4, 5, -11, 100, 90, 30),
    SA("DRONE PAD", P, SAS_ANALOG, SAS_DRONEPAD, SAS_KEEP, SAS_POLY, 4, 5, -13, 127, 105, 10),
    SA("SKY", P, SAS_ANALOG, SAS_SKY, SAS_KEEP, SAS_POLY, 4, 5, -28, 127, 115, 30),
    SA("TAPE PAD", P, SAS_ANALOG, SAS_TAPEPAD, SAS_KEEP, SAS_POLY, 4, 5, -10, 90, 85, 10),
    SA("CHOIR AIR", P, SAS_VOICE, SAS_CHOIRAIR, SAS_KEEP, SAS_POLY, -1, -1, -19, 120, 110, 15),
    SA("DUB STAB", K, SAS_ANALOG, SAS_DUBSTAB, SAS_KEEP, SAS_POLY, 4, 5, 2, 90, 80, 90),
    SA("SPACE STAB", K, SAS_ANALOG, SAS_SPACESTAB, SAS_KEEP, SAS_POLY, 4, 5, 1, 110, 110, 60),
    SA("ECHO CHORD", K, SAS_ANALOG, SAS_ECHOCHORD, SAS_KEEP, SAS_POLY, 4, 5, 13, 80, 60, 110),
    SA("RUMBLE", B, SAS_ANALOG, SAS_RUMBLE, SAS_KEEP, SAS_MONO, 4, 5, -14, 1, 70, 1),
    SA("DEEP SUB", B, SAS_ANALOG, SAS_DEEPSUB, SAS_KEEP, SAS_MONO, -1, -1, -21, 1, 4, 1),
    SA("AIR LEAD", L, SAS_ANALOG, SAS_AIRLEAD, 10, SAS_LEGATO, -1, -1, -16, 60, 80, 70),
    /* LEADS of the styles (0.8.23, after the others: the saved layers keep their sounds) */
    SL("FILTER LEAD", SAS_ANALOG, SAS_FILTERLEAD, 6, 4, 5, -1, 30, 0, 0, 1),
    SL("BLIP", SAS_ANALOG, SAS_BLIP, SAS_KEEP, 4, 5, 8, 40, 0, 60, 0),
    SL("DARK SAW", SAS_ANALOG, SAS_DARKSAW, 6, 4, 5, 0, 20, 0, 0, 0),
    SL("ACID LEAD", SAS_ANALOG, SAS_ACIDLEAD, 18, 4, 5, 9, 10, 0, 45, 0),
    SL("RUBBER", SAS_TRIO, SAS_TRIOACID, 18, 5, 6, 12, 10, 0, 45, 0),
    SL("PLUCK LEAD", SAS_ANALOG, SAS_PLUCKLEAD, SAS_KEEP, 4, 5, 8, 50, 0, 60, 0),
    SL("RAVE LEAD", SAS_ANALOG, SAS_RAVELEAD, 4, 4, 5, -4, 40, 0, 0, 0),
    SL("SCREECH", SAS_ANALOG, SAS_SCREECH, 4, 4, 5, -11, 20, 0, 0, 0),
    SL("DUB LEAD", SAS_ANALOG, SAS_DUBLEAD, 10, 4, 5, 8, 70, 90, 100, 1),
    SL("STRING LEAD", SAS_ANALOG, SAS_STRINGLEAD, 6, 4, 5, -6, 80, 0, 0, 1),
    SL("VOX CHOP", SAS_VOICE, SAS_VOXCHOP, SAS_KEEP, -1, -1, -3, 40, 0, 50, 0),
    /* RAVE (0.8.24) */
    SR("STORM", SAS_ANALOG, SAS_STORM, SAS_KEEP, 4, 5, 12, 60, 0, 70, &SAM_STORM),
    SR("TWISTER", SAS_ANALOG, SAS_TWISTER, SAS_KEEP, 4, 5, 2, 60, 0, 50, &SAM_TWISTER),
    SR("BUZZSAW", SAS_ANALOG, SAS_BUZZSAW, 4, 4, 5, -7, 40, 0, 0, &SAM_BUZZSAW),
    SR("SIREN", SAS_ANALOG, SAS_SIREN, 10, 4, 5, -9, 40, 0, 0, &SAM_SIREN),
    SR("ZAPPER", SAS_ANALOG, SAS_ZAPPER, SAS_KEEP, 4, 5, 12, 50, 0, 70, &SAM_ZAPPER),
    SR("WOBBLER", SAS_ANALOG, SAS_WOBBLER, 6, 4, 5, -1, 30, 0, 0, &SAM_WOBBLER),
    SR("POWER", SAS_TRIO, SAS_POWER, 4, 5, 6, 4, 40, 0, 0, 0),
    SR("HYPERSAW", SAS_TRIO, SAS_HYPERSAW, 4, 5, 6, -1, 110, 0, 0, 0),
    SR("TORNADO", SAS_ANALOG, SAS_TORNADO, 6, 4, 5, 10, 60, 0, 0, &SAM_TORNADO),
    SR("STROBE", SAS_ANALOG, SAS_STROBE, SAS_KEEP, 4, 5, 6, 60, 0, 0, &SAM_STROBE),
    /* the STYLES' own (0.8.41) */
    SX("VELVET SUB", B, SAS_ANALOG, SAS_VELVETSUB, SAS_KEEP, SAS_MONO, 4, 5, -15, 0, 0, 0, 0, 0),
    SX("DISCO BASS", B, SAS_ANALOG, SAS_DISCOBASS, SAS_KEEP, SAS_MONO, 4, 5, -4, 0, 0, 0, 0, 0),
    SX("WARM BASS", B, SAS_ANALOG, SAS_WARMBASS, SAS_KEEP, SAS_MONO, 4, 5, -8, 0, 0, 0, 0, 0),
    SX("TECH PLUCK", B, SAS_ANALOG, SAS_TECHPLUCK, SAS_KEEP, SAS_MONO, 4, 5, 1, 0, 0, 0, 0, 0),
    SX("CLICK BASS", B, SAS_ANALOG, SAS_CLICKBASS, SAS_KEEP, SAS_MONO, 4, 5, -5, 0, 0, 0, 0, 0),
    SX("DARK ROLL", B, SAS_ANALOG, SAS_DARKROLL, SAS_KEEP, SAS_MONO, 4, 5, -4, 0, 0, 0, 0, 0),
    SX("HARD BASS", B, SAS_ANALOG, SAS_HARDBASS, SAS_KEEP, SAS_MONO, 4, 5, -10, 0, 0, 0, 0, 0),
    SX("BUZZ BASS", B, SAS_ANALOG, SAS_BUZZBASS, SAS_KEEP, SAS_MONO, 4, 5, -8, 0, 0, 0, 0, 0),
    SX("ACID SQUARE", B, SAS_ANALOG, SAS_ACIDSQ, 18, SAS_LEGATO, 4, 5, -1, 0, 0, 0, 0, 0),
    SX("ROLLING", B, SAS_ANALOG, SAS_ROLLING, SAS_KEEP, SAS_MONO, 4, 5, 0, 0, 0, 0, 0, 0),
    SX("PROG BASS", B, SAS_ANALOG, SAS_PROGBASS, SAS_KEEP, SAS_MONO, 4, 5, -6, 0, 0, 0, 0, 0),
    SX("FUNK BASS", B, SAS_ANALOG, SAS_FUNKBASS, SAS_KEEP, SAS_MONO, 4, 5, -3, 0, 0, 0, 0, 0),
    SX("LOG DRUM", B, SAS_ANALOG, SAS_LOGDRUM, SAS_KEEP, SAS_MONO, 4, 5, -2, 0, 0, 0, 0, &SAM_LOGDRUM),
    SX("WARP BASS", B, SAS_ANALOG, SAS_WARPBASS, SAS_KEEP, SAS_MONO, 4, 5, -5, 0, 0, 0, 0, &SAM_WARP),
    SX("NEURO", B, SAS_ANALOG, SAS_NEURO, SAS_KEEP, SAS_MONO, 4, 5, -8, 0, 0, 0, 0, &SAM_NEURO),
    SX("DUB SUB", B, SAS_ANALOG, SAS_DUBSUB, 10, SAS_LEGATO, 4, 5, -14, 0, 0, 0, 0, 0),
    SX("BOWED BASS", B, SAS_ANALOG, SAS_BOWEDBASS, SAS_KEEP, SAS_MONO, 4, 5, -10, 0, 0, 0, 0, 0),
    SX("ZAP BASS", B, SAS_ANALOG, SAS_ZAPBASS, SAS_KEEP, SAS_MONO, 4, 5, -2, 0, 0, 0, 0, &SAM_ZAPBASS),
    SX("DONK", B, SAS_ANALOG, SAS_DONK, SAS_KEEP, SAS_MONO, 4, 5, 8, 0, 0, 0, 0, &SAM_DONK),
    SX("LOFI BASS", B, SAS_ANALOG, SAS_LOFIBASS, SAS_KEEP, SAS_MONO, 4, 5, -7, 0, 0, 0, 0, 0),
    SX("MIST PAD", P, SAS_ANALOG, SAS_MISTPAD, SAS_KEEP, SAS_POLY, 4, 5, 0, 110, 95, 10, 0, 0),
    SX("FILTER STAB", K, SAS_ANALOG, SAS_FILTERSTAB, SAS_KEEP, SAS_POLY, 4, 5, 13, 60, 0, 30, 0, 0),
    SX("DEEP CHORD", K, SAS_ANALOG, SAS_DEEPCHORD, SAS_KEEP, SAS_POLY, 4, 5, 7, 70, 80, 50, 0, 0),
    SX("HOUSE STAB", K, SAS_ANALOG, SAS_HOUSESTAB, SAS_KEEP, SAS_POLY, 4, 5, 11, 50, 0, 40, 0, 0),
    SX("BLIP CHORD", K, SAS_ANALOG, SAS_BLIPCHORD, SAS_KEEP, SAS_POLY, 4, 5, 8, 60, 0, 90, 0, 0),
    SX("HYPNO STAB", K, SAS_ANALOG, SAS_HYPNOSTAB, SAS_KEEP, SAS_POLY, 4, 5, 17, 70, 70, 80, 0, &SAM_HYPNO),
    SX("HARD STAB", K, SAS_ANALOG, SAS_HARDSTAB, SAS_KEEP, SAS_POLY, 4, 5, 10, 40, 0, 0, 0, 0),
    SX("ALARM", K, SAS_ANALOG, SAS_ALARM, SAS_KEEP, SAS_POLY, 4, 5, 11, 50, 0, 0, 0, &SAM_ALARM),
    SX("ACID CHORD", K, SAS_ANALOG, SAS_ACIDCHORD, SAS_KEEP, SAS_POLY, 4, 5, 14, 40, 0, 50, 0, 0),
    SX("GATED SUPER", K, SAS_ANALOG, SAS_GATEDSUPER, SAS_KEEP, SAS_POLY, 4, 5, -5, 100, 70, 40, 0, &SAM_GATED),
    SX("PROG PAD", P, SAS_ANALOG, SAS_PROGPAD, SAS_KEEP, SAS_POLY, 4, 5, -11, 100, 90, 30, 0, &SAM_PROGPAD),
    SX("DISCO STRINGS", P, SAS_ANALOG, SAS_DISCOSTR, SAS_KEEP, SAS_POLY, 4, 5, -14, 100, 60, 0, 0, 0),
    SX("SOFT KEYS", K, SAS_ANALOG, SAS_SOFTKEYS, SAS_KEEP, SAS_POLY, 4, 5, 0, 50, 60, 30, 0, &SAM_SOFTKEYS),
    SX("STAB ORGAN", K, SAS_ANALOG, SAS_STABORGAN, SAS_KEEP, SAS_POLY, 4, 5, 2, 40, 0, 0, 0, 0),
    SX("BREAK STAB", K, SAS_ANALOG, SAS_BREAKSTAB, SAS_KEEP, SAS_POLY, 4, 5, 11, 70, 0, 40, 0, 0),
    SX("DUB SKANK", K, SAS_ANALOG, SAS_DUBSKANK, SAS_KEEP, SAS_POLY, 4, 5, 6, 60, 80, 120, 0, 0),
    SX("AURORA", P, SAS_ANALOG, SAS_AURORA, SAS_KEEP, SAS_POLY, 4, 5, 8, 120, 120, 40, 0, &SAM_AURORA),
    SX("ROBOT CHOIR", K, SAS_VOICE, SAS_ROBOTCHOIR, SAS_KEEP, SAS_POLY, -1, -1, -12, 60, 0, 30, 0, 0),
    SX("HAPPY STAB", K, SAS_ANALOG, SAS_HAPPYSTAB, SAS_KEEP, SAS_POLY, 4, 5, 9, 70, 0, 30, 0, 0),
    SX("DUSTY KEYS", K, SAS_ANALOG, SAS_DUSTYKEYS, SAS_KEEP, SAS_POLY, 4, 5, 7, 50, 70, 0, 1, 0),
    /* (0.8.45) */
    SR("DUB WOB", SAS_ANALOG, SAS_DUBWOB, 6, 4, 5, 0, 30, 60, 90, &SAM_DUBWOB),
};
#undef S
#undef SG
#undef SO
#undef SF
#undef SA
#undef SL
#undef SR
#undef SX
#undef B
#undef K
#undef P
#undef L
#undef F
#define SAS_NSOUNDS ((int)(sizeof SAS_SOUND / sizeof SAS_SOUND[0]))
static const char *const SAS_ROLE_NAMES[SAS_ROLES] = {"BASS", "KEYS", "PAD", "LEAD", "FX"};

static inline const sas_sound *sas_of(int i) { return &SAS_SOUND[(unsigned)i % (unsigned)SAS_NSOUNDS]; }
static inline const char *sas_name(int type, int i)
{
    return type == SA_T_DRUM ? sa_dv_name(i) : sas_of(i)->name;
}

/* ---- a fresh groove's sounds (sa_random): the ones that glue in a club mix, by name (a name not found is left out) */
/* (Overfall FM: Overfall's sounds first, then those of Sardine that glue in a club mix) */
static const char *const SAS_POOL_BASS[] = {"SUB BASS", "ROUND BASS", "SQUARE BASS", "FM BASS", "BASIC BASS", "DIRTY BASS",
                                            "PICK BASS", "MOOG ROUND", "SUEDE BASS", "WARM BASS SAW", "DARK BASS FM",
                                            "TECH BASS", "REESE", "SINE BASS", "OCTAVE", "ACID"};
static const char *const SAS_POOL_KEYS[] = {"POLY STAB", "E PIANO", "GLASS STAB", "WARM KEYS", "PPG KEYS", "GRAND PIANO",
                                            "DIGI PLUCK", "FM PLUCK", "PLUCK", "VIBES", "NYLON", "CLEAN GUITAR",
                                            "DX ELECTRIC", "DUB CHORD", "TECH STAB", "RAVE STAB"};
static const char *const SAS_POOL_LEAD[] = {"BRIGHT LEAD", "VOWEL LEAD", "SYNC LEAD", "SOFT LEAD", "CS BRASS", "FM BRASS",
                                            "FLUTE", "PAN FLUTE", "REEL FLUTE", "LEAD GUITAR", "SUPERSAW LEAD",
                                            "MIAMI LEAD", "HOOVER", "SUPER LEAD", "AIR LEAD", "DUB LEAD"};
static const char *const SAS_POOL_PAD[] = {"WARM PAD", "GLASS PAD", "HALO PAD", "CLOUD PAD", "SWEEP PAD", "STRING MACHINE",
                                           "REEL STRINGS", "REEL CHOIR", "FM PAD", "SOFT PAD", "JUNO PAD",
                                           "TRANCE ANTHEM", "WARM BLANKET", "WIDE PAD", "DARK PAD", "TAPE PAD"};
static inline int sas_find(const char *name)
{
    for (int i = 0; i < SAS_NSOUNDS; ++i) {
        const char *a = SAS_SOUND[i].name, *b = name;
        while (*a && *a == *b) { a++; b++; }
        if (*a == *b) return i;
    }
    return -1;
}
static inline uint8_t sas_pool_list(uint16_t *out, const char *const *names, int n)
{
    uint8_t k = 0;
    for (int i = 0; i < n; ++i) {
        int s = sas_find(names[i]);
        if (s >= 0) out[k++] = (uint16_t)s;
    }
    return k;
}
static inline void sas_pool_make(sa_pool *p)
{
    static uint16_t b[sizeof SAS_POOL_BASS / sizeof SAS_POOL_BASS[0]], k[sizeof SAS_POOL_KEYS / sizeof SAS_POOL_KEYS[0]],
        d[sizeof SAS_POOL_PAD / sizeof SAS_POOL_PAD[0]], e[sizeof SAS_POOL_LEAD / sizeof SAS_POOL_LEAD[0]];
    p->lead = e;
    p->nlead = sas_pool_list(e, SAS_POOL_LEAD, (int)(sizeof e / sizeof e[0]));
    p->bass = b;
    p->keys = k;
    p->pad = d;
    p->nbass = sas_pool_list(b, SAS_POOL_BASS, (int)(sizeof b / sizeof b[0]));
    p->nkeys = sas_pool_list(k, SAS_POOL_KEYS, (int)(sizeof k / sizeof k[0]));
    p->npad = sas_pool_list(d, SAS_POOL_PAD, (int)(sizeof d / sizeof d[0]));
}

/* a groove into the fixed layers (a set of 0.6, a record from anywhere): each synth layer to the part of its role
 * (BASS to BASS; KEYS and PADS to CHORD; LEADS and FX to LEAD; a clash: the part left), then the engine's fix (the
 * layers into their slots); a layer left OFF without a sound of its role gets the first of its list */
/* a synth layer's PUMP DEPTH by its sound's type: PADS 100 %, KEYS 80 %, BASS 50 %, LEADS 10 %, FX 0 */
static inline uint8_t sas_pump_of(int sound)
{
    static const uint8_t D[SAS_ROLES] = {50, 80, 100, 10, 0};   /* (SAS_R_BASS KEYS PAD LEAD FX) */
    return D[sas_of(sound)->role % SAS_ROLES];
}
/* (Overfall FM) the types of sound a synth part takes (a bit a SAS_R_*): BASS the basses, CHORD keys and pads, LEAD leads
 * keys and pads, ARP keys and leads, SFX the FX (an FX sound nowhere else) */
static inline uint8_t sas_roles_of(int part)
{
    static const uint8_t R[SA_SYNTHS] = {1u << SAS_R_LEAD | 1u << SAS_R_KEYS | 1u << SAS_R_PAD, 1u << SAS_R_KEYS | 1u << SAS_R_PAD,
                                         1u << SAS_R_BASS, 0, 1u << SAS_R_KEYS | 1u << SAS_R_LEAD, 1u << SAS_R_FX};
    return (unsigned)part < SA_SYNTHS ? R[part] : 0;
}
/* (Overfall FM) Overfall's sounds that are physical models (PHYS: rain, thunder, bells ...), by its patch: the heavy
 * ones, never on SFX (it holds its notes for bars) */
#define SAS_PHYS_OFE_AN 0
#define SAS_PHYS_OFE_FM 0
#define SAS_PHYS_OFE_PM 1
#define SAS_PHYS_OFE_WT 0
#define SAS_PHYS_OFE_ME 0
static const uint8_t SAS_OF_PHYS[] = {
#define OFS(n, r, e, ...) SAS_PHYS_##e,
#include "sa_ofsounds.inc"
#undef OFS
};
static inline bool sas_fits(int part, int sound)   /* (ARP, SFX: the side plays Overfall's sounds only; SFX no PHYS) */
{
    const sas_sound *o = sas_of(sound);
    if (!((sas_roles_of(part) >> (o->role % SAS_ROLES)) & 1u)) return false;
    if (SA_IS_SIDE(part) && o->engine != SAS_OF) return false;
    return part != SA_PART_SFX || !SAS_OF_PHYS[o->ofs % sizeof SAS_OF_PHYS];
}
static inline int sas_default(int part)            /* a part's sound when it has none of its own */
{
    static const char *const DEF[SA_SYNTHS] = {"SAW LEAD", "DUB CHORD", "TECH BASS", "", "DIGI PLUCK", "AIR"};
    int k = (unsigned)part < SA_SYNTHS ? sas_find(DEF[part]) : -1;
    for (int i = 0; k < 0 && i < SAS_NSOUNDS; ++i)  /* (not found: the first that fits) */
        if (sas_fits(part, i)) k = i;
    return k < 0 ? 0 : k;
}
static inline int sas_nstyles(void);
/* a groove's sounds put right: the layers into their slots (sa_settings_fix), an FX sound only on SFX (one elsewhere:
 * to SFX, if SFX is not in the groove, and the track its default sound), SFX only an FX one; a track out with a sound
 * that does not fit, its default */
static inline void sas_fix(sa_settings *s)
{
    for (int l = 0; l < SA_LAYERS; ++l)               /* 0.6's PUMP OFF: the layer's own pump off */
        if (s->code[l].type == SA_T_SYNTH && SA_IS_SYN(s->code[l].part) && s->live[l].nopump) {
            s->pl[s->code[l].part].on = 0;
            s->live[l].nopump = 0;
        }
    sa_settings_fix(s);
    s->style = (uint8_t)(s->style % sas_nstyles());   /* (a style, a sound past the tables: the first, the track's own) */
    for (int l = 0; l < SA_LAYERS; ++l)
        if (s->code[l].type == SA_T_SYNTH && s->code[l].sound >= SAS_NSOUNDS)
            s->code[l].sound = (uint16_t)sas_default(s->code[l].part);
    sa_code *x = &s->code[SA_L_SFX];
    for (int p = 0; p < SA_SYNTHS; ++p) {
        int l = sa_part_layer(p);
        if (l < 0 || p == SA_PART_SFX) continue;
        sa_code *c = &s->code[l];
        if (sas_of(c->sound)->role != SAS_R_FX) continue;
        if (x->pat == SA_PAT_OFF && c->pat != SA_PAT_OFF) x->sound = c->sound;
        c->sound = (uint16_t)sas_default(p);
        s->pl[p].on = 2;
    }
    for (int p = 0; p < SA_SYNTHS; ++p) {
        int l = sa_part_layer(p);
        if (l < 0) continue;
        sa_code *c = &s->code[l];
        if ((p == SA_PART_SFX || c->pat == SA_PAT_OFF) && !sas_fits(p, c->sound)) {
            c->sound = (uint16_t)sas_default(p);
            s->pl[p].on = 2;
        }
    }
    for (int p = 0; p < SA_SYNTHS; ++p)                /* a groove without its own pump: DEPTH by type */
        if (SA_IS_SYN(p) && s->pl[p].on == 2) {
            s->pl[p].depth = sas_pump_of(s->code[sa_part_layer(p)].sound);
            s->pl[p].on = 1;
        }
}

/* ---- the STYLEs (0.7): a groove's recipe. A fresh groove (sa_random) made over in it: its tempo, kit, scale, swing,
 * pump, room, filter; its BASS CHORD LEAD (a sound and a pattern each, by name; LEAD on now and then, or never); its
 * drum rows (the kick, the hats and their drum, the clap or the snare, one more). Names not found are left as they were */
typedef struct {
    const char *name, *say;
    uint8_t bpm_lo, bpm_hi, kit[2], scale, feel, pump, space, filter, reso;
    const char *bass[2], *bpat[2], *chord[2], *cpat[2], *lead[2], *lpat[2];
    uint8_t lead_pct;
    const char *kick, *hats, *hat_dv, *clap, *xrow, *xpat;   /* hat_dv: HAT OPEN SHAKER; clap: "S" snare, "C" clap */
} sas_style;
static const sas_style SAS_STYLE[] = {
    {"HOUSE", "WARM, BRIGHT KEYS, A FOUR", 123, 125, {SA_KIT_OF0 + 2, SA_KIT_OF0 + 0}, SA_SC_DORIAN, 6, 50, 60, 100, 10,
     {"WARM BASS SAW", "ROUND BASS"}, {"OFFBEAT", "ROLLER"}, {"BRIGHT KEYS FM", "E PIANO"}, {"HOUSE", "STAB 2"}, {"WARM PAD SAW", "BRIGHT LEAD"},
     {"WASH", "SWING HOOK"}, 50, "4 FLOOR", "OFFBEAT", "OPEN", "C", "RIM", "SYNCO"},
    {"TECH HOUSE", "ROLLING, DARK FM BASS", 125, 127, {SA_KIT_OF0 + 5, SA_KIT_OF0 + 0}, SA_SC_PHRYGIAN, 4, 55, 50, 90, 20,
     {"DARK BASS FM", "DARK BASS SAW"}, {"ROLLER", "SYNCO"}, {"HARD KEYS DIGI", "GLASS STAB"}, {"STAB 1", "STAB 2"}, {"COLD DRONE GLASS", "VOWEL LEAD"},
     {"HOLD NOTE", "QUESTION"}, 40, "4 FLOOR", "OFFBEAT", "HAT", "C", "RIM", "SYNCO"},
    {"DEEP HOUSE", "SOFT, SWUNG, WARM KEYS", 119, 121, {SA_KIT_OF0 + 3, SA_KIT_OF0 + 2}, SA_SC_DORIAN, 14, 40, 80, 85, 0,
     {"WARM BASS SOFT", "SUB BASS"}, {"OFFBEAT", "SYNCO"}, {"WARM KEYS FM", "E PIANO"}, {"STAB 2", "DOTTED"}, {"DREAMY PAD SOFT", "WARM PLUCK FM"},
     {"WASH", "SIGH"}, 50, "4 FLOOR", "SKIP", "HAT", "C", "RIM", "SYNCO"},
    {"FRENCH DISCO", "FILTERED, FUNKY, BRIGHT", 117, 119, {SA_KIT_OF0 + 7, SA_KIT_OF0 + 2}, SA_SC_MAJOR, 5, 50, 60, 95, 10,
     {"WARM BASS SQUARE", "FM BASS"}, {"OCTAVE", "WALK"}, {"BRIGHT KEYS SAW", "POLY STAB"}, {"CHARLESTON", "HOUSE"}, {"WARM MELODY VOWEL", "WARM PAD TAPE"},
     {"SWING HOOK", "DISCO RUN"}, 60, "4 FLOOR", "OFFBEAT", "OPEN", "C", 0, 0},
    {"EURODANCE", "HANDS UP, BIG HOOKS", 135, 137, {SA_KIT_OF0 + 0, SA_KIT_OF0 + 2}, SA_SC_MINOR, 0, 60, 60, 100, 10,
     {"HARD BASS SAW", "BRIGHT BASS SAW"}, {"OCTAVE", "OFFBEAT"}, {"BRIGHT KEYS SQUARE", "GRAND PIANO"}, {"OFFBEATS", "HOUSE"}, {"BRIGHT MELODY SAW", "BRIGHT PAD SAW"},
     {"ANTHEM", "RISE"}, 75, "4 FLOOR", "OFFBEAT", "OPEN", "C", "RIM", "SYNCO"},
    {"TRANCE", "UPLIFTING, WIDE", 137, 139, {SA_KIT_OF0 + 2, SA_KIT_OF0 + 0}, SA_SC_MINOR, 0, 55, 90, 100, 0,
     {"COLD BASS SAW", "BRIGHT BASS SAW"}, {"ROLLER", "OFFBEAT"}, {"TRANCE ANTHEM", "BRIGHT PLUCK DIGI"}, {"OFFBEATS", "PLUCKS"}, {"SUPERSAW LEAD", "BRIGHT PLUCK DIGI"},
     {"SKYLINE", "LADDER"}, 75, "4 FLOOR", "OFFBEAT", "OPEN", "C", "RIM", "SYNCO"},
    {"AMBIENT TECHNO", "DEEP, GLASSY, SPACIOUS", 116, 120, {SA_KIT_OF0 + 1, SA_KIT_OF0 + 3}, SA_SC_DORIAN, 0, 40, 100, 80, 10,
     {"DARK BASS SOFT", "SUB BASS"}, {"SUB HOLD", "HALF"}, {"DREAMY PAD GLASS", "DREAMY PAD TAPE"}, {"WASH", "TWO HALVES"}, {"COLD PLUCK DIGI", "COLD DRONE VOWEL"},
     {"ECHOES", "FLOAT"}, 50, "HALF", "SPARSE", "HAT", "C", 0, 0},
    {"OLDSKOOL", "RAVE, BREAKS, HOOVERS", 124, 126, {SA_KIT_OF0 + 6, SA_KIT_OF0 + 0}, SA_SC_MINOR, 0, 50, 60, 100, 30,
     {"ACID LINE", "ACID"}, {"ACID", "OCTAVE"}, {"RAVE STAB", "BRIGHT PAD VOWEL"}, {"STAB 1", "PUSH"}, {"HOOVER", "HARD PLUCK SQUARE"},
     {"SAW HYMN", "RISE"}, 70, "BROKEN", "8THS", "HAT", "S", "RIM", "SYNCO"},
    {"80S POP", "BRIGHT, GATED, DX KEYS", 106, 110, {SA_KIT_OF0 + 9, SA_KIT_OF0 + 1}, SA_SC_MAJOR, 0, 20, 70, 100, 0,
     {"BRIGHT BASS FM", "FM BASS"}, {"OCTAVE", "ROOT 8THS"}, {"DX ELECTRIC", "WARM PAD SAW"}, {"PUSH", "HOLD CHORD"}, {"WARM MELODY SQUARE", "BRIGHT PLUCK MALLET"},
     {"HOOK", "CALL"}, 70, "HALF", "8THS", "HAT", "S", "TOMS", "ROLL END"},
    {"SYNTHWAVE", "NIGHT DRIVE, NEON", 98, 102, {SA_KIT_OF0 + 1, SA_KIT_OF0 + 9}, SA_SC_MINOR, 0, 25, 80, 90, 10,
     {"DARK BASS SAW", "MOOG ROUND"}, {"ROLLER", "ROOT 8THS"}, {"JUNO PAD", "DARK KEYS SQUARE"}, {"WASH", "PUSH"}, {"MIAMI LEAD", "BRIGHT LEAD"},
     {"SKYLINE", "LONG TONES"}, 75, "HALF", "8THS", "HAT", "S", "TOMS", "ROLL END"},
    {"LO-FI", "DUSTY, SWUNG, MELLOW", 82, 86, {SA_KIT_OF0 + 6, SA_KIT_OF0 + 3}, SA_SC_DORIAN, 28, 15, 70, 70, 10,
     {"WARM BASS SOFT", "WARM BASS PLUCKED"}, {"SYNCO", "HALF"}, {"WARM KEYS FM", "E PIANO"}, {"DOTTED", "STAB 2"}, {"WARM PLUCK PLUCKED", "DREAMY DRONE TAPE"},
     {"SIGH", "DREAM"}, 50, "BROKEN", "8THS", "HAT", "S", "RIM", "SYNCO"},
    {"LATIN", "CLAVE, BRASS, NYLON", 98, 102, {SA_KIT_OF0 + 7, SA_KIT_OF0 + 14}, SA_SC_MAJOR, 0, 15, 60, 100, 0,
     {"WARM BASS PLUCKED", "PICK BASS"}, {"SYNCO", "OCTAVE"}, {"WARM KEYS FM", "NYLON"}, {"CHARLESTON", "PUSH"}, {"FM BRASS", "REEL BRASS"},
     {"CALL", "HOOK"}, 70, "TRESILLO", "8THS", "SHAKER", 0, "RIM", "CLAVE"},
    {"JAZZ", "SWUNG, WALKING, BRUSHES", 116, 124, {SA_KIT_OF0 + 10, SA_KIT_OF0 + 14}, SA_SC_DORIAN, 36, 0, 60, 90, 0,
     {"WARM BASS PLUCKED", "PICK BASS"}, {"WALK", "WALK"}, {"E PIANO", "GRAND PIANO"}, {"PUSH", "DOTTED"}, {"WARM MELODY FM", "FLUTE"},
     {"SWING HOOK", "QUESTION"}, 60, "ONE", "SHUFFLE", "HAT", 0, "RIM", "LAST BEAT"},
    {"CHAMBER", "STRINGS, PIANO, NO DRUMS", 72, 80, {SA_KIT_OF0 + 3, SA_KIT_OF0 + 3}, SA_SC_MINOR, 0, 0, 90, 85, 0,
     {"DARK BASS SOFT", "SUB BASS"}, {"SUB HOLD", "HALF"}, {"REEL STRINGS", "GRAND PIANO"}, {"HOLD CHORD", "DOTTED"}, {"FLUTE", "HARP"},
     {"LONG TONES", "SIGH"}, 80, 0, 0, "HAT", 0, 0, 0},
    {"DRUM & BASS", "FAST, REESE, DARK PADS", 170, 174, {SA_KIT_OF0 + 5, SA_KIT_OF0 + 2}, SA_SC_MINOR, 0, 40, 70, 90, 20,
     {"REESE", "DARK BASS GROWL"}, {"SUB HOLD", "GROWL"}, {"DARK PAD GLASS", "COLD KEYS DIGI"}, {"WASH", "STAB 2"}, {"COLD DRONE VOWEL", "VOWEL LEAD"},
     {"FLOAT", "ECHOES"}, 40, "BROKEN", "16THS", "HAT", "S", "RIM", "SYNCO"},
    {"SURPRISE ME", "ANY STYLE, ROLLED", 120, 120, {SA_KIT_OF0, SA_KIT_OF0}, SA_SC_MINOR, 0, 0, 0, 0, 0},   /* (sas_style_apply: another style) */
    {"BIG BAND", "SWUNG HARD, THE HORNS", 146, 154, {SA_KIT_OF0 + 11, SA_KIT_OF0 + 10}, SA_SC_MAJOR, 40, 0, 60, 100, 0,
     {"WARM BASS PLUCKED", "PICK BASS"}, {"WALK", "WALK"}, {"FM BRASS", "REEL BRASS"}, {"PUSH", "CHARLESTON"}, {"REEL BRASS", "GRAND PIANO"},
     {"SWING HOOK", "CALL"}, 80, "ONE", "SHUFFLE", "HAT", "S", "RIM", "LAST BEAT"},
    {"FANFARE", "A STREET BAND, A MARCH", 110, 114, {SA_KIT_OF0 + 12, SA_KIT_OF0 + 12}, SA_SC_MAJOR, 0, 0, 50, 100, 0,
     {"FM BASS", "BASIC BASS"}, {"HALF", "OCTAVE"}, {"REEL BRASS", "FM BRASS"}, {"DOWNBEAT", "PUSH"}, {"FM BRASS", "REEL BRASS"},
     {"CALL", "HOOK"}, 90, "HALF", "SPARSE", "HAT", "S", "TOMS", "ROLL END"},
    {"LOUNGE", "PARIS DEEP HOUSE, JAZZY", 121, 123, {SA_KIT_OF0 + 14, SA_KIT_OF0 + 3}, SA_SC_DORIAN, 18, 30, 70, 85, 0,
     {"WARM BASS PLUCKED", "SUB BASS"}, {"WALK", "OFFBEAT"}, {"E PIANO", "DREAMY PAD SOFT"}, {"DOTTED", "STAB 2"}, {"FM BRASS", "FLUTE"},
     {"QUESTION", "SWING HOOK"}, 50, "4 FLOOR", "SKIP", "HAT", "C", "RIM", "SYNCO"},
    {"AMBIENT", "NO BEAT, LONG TAILS", 64, 72, {SA_KIT_OF0 + 13, SA_KIT_OF0 + 3}, SA_SC_MAJOR, 0, 0, 100, 80, 0,
     {"DEEP DRONE", "SUB BASS"}, {"SUB HOLD", "HALF"}, {"HALO PAD", "CLOUD PAD"}, {"WASH", "TWO HALVES"}, {"HARP", "AIR"},
     {"LONG TONES", "FLOAT"}, 60, 0, 0, "HAT", 0, 0, 0},
    {"COSMIC SYNTH", "70S SYNTHS, A SEQUENCER", 102, 106, {SA_KIT_OF0 + 4, SA_KIT_OF0 + 4}, SA_SC_MINOR, 0, 30, 80, 95, 15,
     {"MOOG ROUND", "SEQ SQUARE"}, {"ROLLER", "OCTAVE"}, {"STRING MACHINE", "CS BRASS"}, {"HOLD CHORD", "SWELL"}, {"CS BRASS", "BRIGHT PLUCK SQUARE"},
     {"SKYLINE", "LONG TONES"}, 80, "4 FLOOR", "8THS", "HAT", "C", 0, 0},
    {"BOSSA NOVA", "BRUSHES, NYLON, VIBES", 94, 98, {SA_KIT_OF0 + 14, SA_KIT_OF0 + 10}, SA_SC_DORIAN, 8, 0, 60, 90, 0,
     {"WARM BASS PLUCKED", "PICK BASS"}, {"HALF", "SYNCO"}, {"NYLON", "E PIANO"}, {"DOTTED", "PUSH"}, {"FLUTE", "VIBES"},
     {"QUESTION", "SIGH"}, 60, "HALF", "8THS", "SHAKER", 0, "RIM", "CLAVE"},
    {"DOWNTEMPO", "WIDE, SLOW, WARM", 86, 90, {SA_KIT_OF0 + 13, SA_KIT_OF0 + 3}, SA_SC_DORIAN, 10, 5, 90, 80, 0,
     {"SUEDE BASS", "SUB BASS"}, {"SUB HOLD", "SYNCO"}, {"WARM BLANKET", "TINE PIANO"}, {"WASH", "DOTTED"}, {"BREATHY FLUTE", "NYLON PLUCK"},
     {"FLOAT", "SIGH"}, 60, "BROKEN", "8THS", "SHAKER", "S", "RIM", "SYNCO"},
    {"NU-METAL", "DROP-TUNED RIFFS, HEAVY", 98, 102, {SA_KIT_OF0 + 15, SA_KIT_OF0 + 15}, SA_SC_MINOR, 0, 0, 40, 100, 0,
     {"DIRTY BASS", "PICK BASS"}, {"RIFF", "ROOT 8THS"}, {"DIST GUITAR", "CLEAN GUITAR"}, {"RIFF", "STAB 1"}, {"GRAND PIANO", "STRING MACHINE"},
     {"HOOK", "LONG TONES"}, 70, "GALLOP", "8THS", "HAT", "S", "TOMS", "ROLL END"},
    {"NU-METAL BALLAD", "SLOW, A GRAND, STRINGS", 68, 72, {SA_KIT_OF0 + 15, SA_KIT_OF0 + 9}, SA_SC_MINOR, 0, 0, 60, 90, 0,
     {"PICK BASS", "DIRTY BASS"}, {"HALF", "SUB HOLD"}, {"GRAND PIANO", "CLEAN GUITAR"}, {"HOLD CHORD", "PLUCKS"}, {"REEL STRINGS", "CLEAN GUITAR"},
     {"LONG TONES", "SIGH"}, 70, "HALF", "8THS", "HAT", "S", "TOMS", "ROLL END"},
    /* Sardine's club styles Overfall has none like */
    {"NIGHT", "SLOW, DARK, FILTERED", 98, 104, {SA_KIT_HYPNO, SA_KIT_SOFT}, SA_SC_MINOR, 12, 20, 90, 62, 30,
     {"VELVET SUB", "DEEP SUB"}, {"SUB HOLD", "HALF"}, {"MIST PAD", "DARK PAD"}, {"WASH", "TWO HALVES"}, {"AIR LEAD", "DUB LEAD"},
     {"LONG TONES", "FLOAT"}, 35, "HALF", "SPARSE", "HAT", "C", "RIM", "SYNCO"},
    {"FILTER", "FRENCH TOUCH, FILTERED DISCO", 122, 126, {SA_KIT_DISCO, SA_KIT_HOUSE}, SA_SC_DORIAN, 18, 50, 60, 55, 45,
     {"DISCO BASS", "FAT BASS"}, {"OCTAVE", "ROOT 8THS"}, {"FILTER STAB", "E-PIANO"}, {"HOUSE", "CHARLESTON"}, {"FILTER LEAD", "VOX CHOP"},
     {"SWING HOOK", "HOOK"}, 50, "4 FLOOR", "OFFBEAT", "OPEN", "C", "HATS", 0},
    {"MINIMAL", "SPARSE, CLICKY", 124, 126, {SA_KIT_MINIMAL, SA_KIT_PUNCH}, SA_SC_PHRYGIAN, 10, 30, 50, 90, 20,
     {"CLICK BASS", "SUB"}, {"SYNCO", "2-STEP"}, {"BLIP CHORD", "PLUCK"}, {"STAB 1", "PUSH"}, {"PULSE", "BLIP"},
     {"HEARTBEAT", "BLIPS"}, 50, "4 FLOOR", "SKIP", "HAT", "C", "RIM", "CLAVE"},
    {"TECHNO", "DARK, DRIVING", 128, 132, {SA_KIT_RUMBLE, SA_KIT_HYPNO}, SA_SC_MINOR, 0, 45, 70, 100, 30,
     {"DARK ROLL", "REESE"}, {"PUMP 16", "ROLLER"}, {"HYPNO STAB", "DUB STAB"}, {"STAB 2", "OFFBEATS"}, {"DARK SAW", "ACID LEAD"},
     {"PULSE RIFF", "TWO NOTES"}, 50, "4 FLOOR", "16THS", "HAT", "C", "RIM", "SYNCO"},
    {"HARD", "HARD TECHNO, PUNISHING", 140, 148, {SA_KIT_RUMBLE, SA_KIT_HARD}, SA_SC_PHRYGIAN, 0, 55, 50, 100, 40,
     {"HARD BASS", "GROWL"}, {"ROLLER", "PUMP 16"}, {"HARD STAB", "TECH STAB"}, {"OFFBEATS", "STAB 1"}, {"SCREECH", "HOOVER"},
     {"SAW HYMN", "PULSE RIFF"}, 40, "4 FLOOR", "16THS", "HAT", "C", "RIM", "SYNCO"},
    {"GABBER", "HARDCORE, DISTORTED", 170, 180, {SA_KIT_IRON, SA_KIT_HARD}, SA_SC_MINOR, 0, 30, 40, 100, 20,
     {"BUZZ BASS", "DEEP SUB"}, {"HALF", "OFFBEAT"}, {"ALARM", "RAVE"}, {"STAB 1", "OFFBEATS"}, {"HOOVER", "SCREECH"},
     {"SAW HYMN", "RISE"}, 70, "4 FLOOR", "OFFBEAT", "HAT", "S", 0, 0},
    {"ACID", "A 303 LINE, SQUELCHING", 128, 134, {SA_KIT_ACID, SA_KIT_TECH}, SA_SC_MINOR, 14, 40, 60, 80, 70,
     {"ACID SQUARE", "ACID"}, {"ACID", "ACID"}, {"ACID CHORD", "DUB STAB"}, {"STAB 1", "PUSH"}, {"ACID LEAD", "RUBBER"},
     {"GLIDE", "SQUELCH"}, 50, "4 FLOOR", "16THS", "HAT", "C", "HATS", 0},
    {"PROG", "PROGRESSIVE, BUILDING", 122, 124, {SA_KIT_HYPNO, SA_KIT_SOFT}, SA_SC_MINOR, 10, 40, 80, 90, 20,
     {"PROG BASS", "TECH BASS"}, {"ROLLER", "OFFBEAT"}, {"PROG PAD", "SWELL"}, {"SWELL", "WASH"}, {"PLUCK LEAD", "SOFT LEAD"},
     {"LADDER", "ANSWER"}, 50, "4 FLOOR", "SKIP", "HAT", "C", "RIM", "SYNCO"},
    {"AFRO", "AFRO HOUSE, PERCUSSIVE", 120, 124, {SA_KIT_AFRO, SA_KIT_DEEP}, SA_SC_DORIAN, 24, 30, 70, 95, 0,
     {"LOG DRUM", "SUB"}, {"SYNCO", "ROLLER"}, {"SOFT KEYS", "MARIMBA"}, {"DOTTED", "HOUSE"}, {"PAN FLUTE", "WHISTLE"},
     {"NIGHT BIRD", "ANSWER"}, 25, "4 FLOOR", "SHAKE", "SHAKER", "C", "TOMS", "TRESILLO"},
    {"GARAGE", "2-STEP, SWUNG", 130, 134, {SA_KIT_GARAGE, SA_KIT_TIGHT}, SA_SC_MINOR, 36, 35, 60, 100, 0,
     {"WARP BASS", "WOW BASS"}, {"2-STEP", "SYNCO"}, {"STAB ORGAN", "ORGAN"}, {"STAB 2", "PUSH"}, {"VOX CHOP", "SOFT LEAD"},
     {"QUESTION", "SIGH"}, 50, "2-STEP", "SHUFFLE", "HAT", "C", "RIM", "SYNCO"},
    {"BREAKS", "BROKEN BEATS, RAVE", 128, 132, {SA_KIT_BREAKS, SA_KIT_DUSTY}, SA_SC_MINOR, 14, 30, 60, 100, 20,
     {"NEURO", "REESE"}, {"SYNCO", "GROWL"}, {"BREAK STAB", "RAVE"}, {"STAB 1", "PUSH"}, {"RAVE LEAD", "HYPERSAW"},
     {"ANSWER", "RATTLE"}, 50, "BROKEN", "8THS", "HAT", "S", "RIM", "SYNCO"},
    {"DUB", "DUB TECHNO, ECHOES", 118, 122, {SA_KIT_SOFT, SA_KIT_RUMBLE}, SA_SC_MINOR, 12, 30, 100, 80, 20,
     {"DUB SUB", "RUMBLE"}, {"HALF", "SUB HOLD"}, {"DUB SKANK", "DUB STAB"}, {"STAB 2", "OFFBEATS"}, {"DUB WOB", "DUB LEAD"},
     {"FLOAT", "SIGH"}, 50, "4 FLOOR", "SKIP", "HAT", "C", "RIM", "SYNCO"},
    {"ELECTRO", "ROBOTIC, BROKEN", 126, 130, {SA_KIT_VOLT, SA_KIT_BOOM}, SA_SC_MINOR, 10, 30, 50, 100, 30,
     {"ZAP BASS", "FM BASS"}, {"SYNCO", "OCTAVE"}, {"ROBOT CHOIR", "FM PLUCK"}, {"STAB 1", "PUSH"}, {"VOX LEAD", "ROBOT"},
     {"ELECTRIC", "QUESTION"}, 50, "BROKEN", "16THS", "HAT", "S", "TOMS", "SYNCO"},
    {"HAPPY", "BRIGHT, EURO, HANDS UP", 138, 142, {SA_KIT_VINTAGE, SA_KIT_CLASSIC}, SA_SC_MAJOR, 0, 50, 70, 100, 0,
     {"DONK", "OCTAVE"}, {"OCTAVE", "OFFBEAT"}, {"HAPPY STAB", "PIANO"}, {"HOUSE", "OFFBEATS"}, {"RAVE LEAD", "STORM"},
     {"RISE", "SKYLINE"}, 70, "4 FLOOR", "OFFBEAT", "OPEN", "C", "RIM", "SYNCO"},
};
#define SAS_NSTYLES ((int)(sizeof SAS_STYLE / sizeof SAS_STYLE[0]))
static inline int sas_nstyles(void) { return SAS_NSTYLES; }
static inline int sas_pat(int type, const char *name)        /* a pattern by name; -1 none */
{
    int n = type == SA_T_DRUM ? sa_drum_pats() : sa_synth_pats();
    for (int i = 0; name && i < n; ++i) {
        const char *a = sa_pat_name(type, i), *b = name;
        while (*a && *a == *b) { a++; b++; }
        if (*a == *b) return i;
    }
    return -1;
}
/* (0.8.43) the leads that don't hold a note (a pluck, a blip, a chop; measured: a held note's level falls away) */
static inline bool sas_short(const char *name)
{
    static const char *const SHORT[] = {"BLIP", "PLUCK LEAD", "ACID LEAD", "STORM", "ZAPPER", "RESO", "STROBE",
                                        "TWISTER", "VOX CHOP"};
    for (int i = 0; name && i < (int)(sizeof SHORT / sizeof SHORT[0]); ++i) {
        const char *a = SHORT[i], *b = name;
        while (*a && *a == *b) { a++; b++; }
        if (*a == *b) return true;
    }
    return false;
}
/* (Overfall FM) each style's BEAT and BASS LINE for the composer: Overfall's styles as Overfall's table has them
 * (of_style.h), Sardine's as they play (AUTO: the composer's own, by FEEL) */
static const struct { const char *name; uint8_t ds, bs; } SAS_BEAT[] = {
    {"HOUSE", SA_DS_FOUR, SA_BS_OFFBEAT}, {"TECH HOUSE", SA_DS_FOUR, SA_BS_ROLL}, {"DEEP HOUSE", SA_DS_FOUR, SA_BS_OFFBEAT},
    {"FRENCH DISCO", SA_DS_DISCO, SA_BS_OCTAVE}, {"EURODANCE", SA_DS_FOUR, SA_BS_OCTAVE}, {"TRANCE", SA_DS_FOUR, SA_BS_ROLL},
    {"AMBIENT TECHNO", SA_DS_SPARSE, SA_BS_SUSTAIN}, {"OLDSKOOL", SA_DS_BREAK, SA_BS_OCTAVE}, {"80S POP", SA_DS_80S, SA_BS_OCTAVE},
    {"SYNTHWAVE", SA_DS_80S, SA_BS_ROLL}, {"LO-FI", SA_DS_BREAK, SA_BS_AUTO}, {"LATIN", SA_DS_LATIN, SA_BS_TUMBAO},
    {"JAZZ", SA_DS_SWING, SA_BS_WALK}, {"CHAMBER", SA_DS_AUTO, SA_BS_SUSTAIN}, {"DRUM & BASS", SA_DS_DNB, SA_BS_SUSTAIN},
    {"BIG BAND", SA_DS_SWING, SA_BS_WALK}, {"FANFARE", SA_DS_MARCH, SA_BS_OOMPAH}, {"LOUNGE", SA_DS_FOUR, SA_BS_WALK},
    {"AMBIENT", SA_DS_SPARSE, SA_BS_SUSTAIN}, {"COSMIC SYNTH", SA_DS_FOUR, SA_BS_ROLL}, {"BOSSA NOVA", SA_DS_BOSSA, SA_BS_BOSSA},
    {"DOWNTEMPO", SA_DS_BREAK, SA_BS_SUSTAIN}, {"NU-METAL", SA_DS_METAL, SA_BS_RIFF}, {"NU-METAL BALLAD", SA_DS_METAL, SA_BS_RIFF},
    /* (Sardine's) */
    {"NIGHT", SA_DS_SPARSE, SA_BS_SUSTAIN}, {"FILTER", SA_DS_DISCO, SA_BS_OCTAVE}, {"MINIMAL", SA_DS_FOUR, SA_BS_OFFBEAT},
    {"TECHNO", SA_DS_FOUR, SA_BS_ROLL}, {"HARD", SA_DS_FOUR, SA_BS_ROLL}, {"GABBER", SA_DS_FOUR, SA_BS_OFFBEAT},
    {"ACID", SA_DS_FOUR, SA_BS_ROLL}, {"PROG", SA_DS_FOUR, SA_BS_ROLL}, {"AFRO", SA_DS_LATIN, SA_BS_AUTO},
    {"GARAGE", SA_DS_BREAK, SA_BS_AUTO}, {"BREAKS", SA_DS_BREAK, SA_BS_OCTAVE}, {"DUB", SA_DS_SPARSE, SA_BS_SUSTAIN},
    {"ELECTRO", SA_DS_BREAK, SA_BS_AUTO}, {"HAPPY", SA_DS_FOUR, SA_BS_OCTAVE}};
static inline void sas_beat_set(sa_settings *s, const char *style)
{
    SA_BEAT_SET(s, SA_DS_AUTO, SA_BS_AUTO);
    for (unsigned i = 0; i < sizeof SAS_BEAT / sizeof SAS_BEAT[0]; ++i)
        if (!strcmp(SAS_BEAT[i].name, style)) SA_BEAT_SET(s, SAS_BEAT[i].ds, SAS_BEAT[i].bs);
}

/* tracks: the tracks the groove gets (a bit a SA_TK_*), the others out */
static inline void sas_style_apply(sa_settings *s, int st, uint32_t seed, const sa_pool *pool, uint8_t tracks)
{
    const sas_style *y = &SAS_STYLE[(unsigned)st % (unsigned)SAS_NSTYLES];
    if (!y->bass[0]) {                                 /* (Overfall FM) SURPRISE ME: another style, rolled */
        int o = (int)((unsigned)st % (unsigned)SAS_NSTYLES);
        st = (int)((seed * 2654435761u >> 8) % (unsigned)(SAS_NSTYLES - 1));
        if (st >= o) st++;
        y = &SAS_STYLE[st];
    }
    uint32_t r = seed * 2246822519u + 0x165667B1u;
#define SAS_R(n) ((int)((r = r * 1664525u + 1013904223u) >> 16) % (n))
    sa_random(s, seed, pool);
    s->style = (uint8_t)st;
    sas_beat_set(s, y->name);                          /* (Overfall FM) the style's BEAT and BASS LINE, the composer's */
    s->bpm = (uint8_t)(y->bpm_lo + SAS_R(y->bpm_hi - y->bpm_lo + 1));
    s->kit = y->kit[SAS_R(2)];
    if (SAS_R(10) < 8) s->harm.scale = y->scale;
    s->feel = y->feel;
    s->pump = y->pump;
    s->reverb = s->delay = y->space;
    s->filter = y->filter;
    s->mreso = y->reso;
    struct { int slot; const char *const *snd, *const *pat; } L3[3] = {
        {SA_L_BASS, y->bass, y->bpat}, {SA_L_CHORD, y->chord, y->cpat}, {SA_L_LEAD, y->lead, y->lpat}};
    int b_alt[3];
    for (int k = 0; k < 3; ++k) {
        sa_code *c = &s->code[L3[k].slot];
        int a = SAS_R(2), pi = SAS_R(2);
        if (L3[k].slot == SA_L_LEAD && sas_short(L3[k].snd[a]) && !sas_short(L3[k].snd[1 - a]) && SAS_R(10) < 8)
            a = 1 - a;                                /* (0.8.43) LEAD: mostly the sound that holds its notes */
        int snd = sas_find(L3[k].snd[a] ? L3[k].snd[a] : ""),
            pat = sas_pat(SA_T_SYNTH, L3[k].pat[pi]), alt = sas_pat(SA_T_SYNTH, L3[k].pat[1 - pi]);
        if (snd >= 0) c->sound = (uint16_t)snd;
        c->own = 0;
        c->amode = SA_AR_OFF;
        if (pat >= 0 || L3[k].slot != SA_L_LEAD)     /* (a style with no lead line: sa_random's, a song has a lead) */
            c->pat = pat >= 0 ? (uint8_t)pat : (uint8_t)SA_PAT_OFF;
        b_alt[k] = alt >= 0 && alt != pat ? alt : -1;
        s->gate[L3[k].slot].pat = 0;
        s->gate[L3[k].slot].own = 0;
        s->pl[L3[k].slot].on = 2;                    /* (the pump by the sound's type: sas_fix) */
    }
    {   /* (Overfall FM) ARP: the style's other chord sound (else keys), its chord held, arpeggiated */
        static const uint8_t MODE[5] = {SA_AR_UP, SA_AR_UPDOWN, SA_AR_DOWN, SA_AR_CONVERGE, SA_AR_PINKY};
        sa_code *c = &s->code[SA_L_ARP];
        int a = SAS_R(2), k = y->chord[a] ? sas_find(y->chord[a]) : -1;
        if (k < 0 || !sas_fits(SA_PART_ARP, k)) k = pool->nkeys ? pool->keys[SAS_R(pool->nkeys)] : sas_default(SA_PART_ARP);
        c->sound = (uint16_t)k;
        c->own = 0;
        c->pat = (uint8_t)sas_pat(SA_T_SYNTH, SAS_R(3) ? "HOLD CHORD" : "TWO HALVES");
        c->amode = MODE[SAS_R(5)];
        c->arate = (uint8_t)(SAS_R(3) ? SA_RATE_16 : SA_RATE_8);
        c->arange = (uint8_t)(1 + SAS_R(2));
        c->agate = (uint8_t)(40 + SAS_R(4) * 10);
        s->pl[SA_PART_ARP].on = 2;
    }
    {   /* (Overfall FM) SFX: one of the FX sounds, on the 1 every four bars */
        sa_code *c = &s->code[SA_L_SFX];
        int n = 0, k = -1;
        for (int i = 0; i < SAS_NSOUNDS; ++i) n += sas_fits(SA_PART_SFX, i);
        for (int i = 0, w = n ? SAS_R(n) : 0; i < SAS_NSOUNDS && k < 0; ++i)
            if (sas_fits(SA_PART_SFX, i) && !w--) k = i;
        c->sound = (uint16_t)(k < 0 ? sas_default(SA_PART_SFX) : k);
        c->own = 0;
        c->pat = (uint8_t)sas_pat(SA_T_SYNTH, "HOLD NOTE");
        c->amode = SA_AR_OFF;
        for (int i = 0; i < SA_MODS; ++i) c->mod[i].type = SA_M_OFF;
        c->mod[0].type = SA_M_SLOW;
        c->mod[0].val = 4;
        s->pl[SA_PART_SFX].on = 2;
    }
    for (int row = 0; row < SA_DROWS; ++row) {         /* the drums: every row OFF, then the style's */
        sa_code *c = &s->code[SA_L_DRUM0 + row];
        c->pat = SA_PAT_OFF;
        c->own = 0;
        c->amode = 0;
        for (int i = 0; i < SA_MODS; ++i) c->mod[i].type = SA_M_OFF;
    }
    int p = sas_pat(SA_T_DRUM, y->kick);
    if (p >= 0) s->code[SA_L_DRUM0 + SA_DR_KICK].pat = (uint8_t)p;
    p = sas_pat(SA_T_DRUM, y->hats);
    if (p >= 0) {
        s->code[SA_L_DRUM0 + SA_DR_HATS].pat = (uint8_t)p;
        s->code[SA_L_DRUM0 + SA_DR_HATS].sound = (uint8_t)(y->hat_dv[0] == 'O' ? SA_DV_OPEN : y->hat_dv[0] == 'S' ? SA_DV_SHAKER
                                                                                                     : SA_DV_HAT);
    }
    if (y->clap) s->code[SA_L_DRUM0 + (y->clap[0] == 'S' ? SA_DR_SNARE : SA_DR_CLAP)].pat = (uint8_t)sas_pat(SA_T_DRUM, "2 + 4");
    if (y->xrow && y->xpat) {
        static const char *const ROWS[SA_DROWS] = {"KICK", "SNARE", "CLAP", "HATS", "TOMS", "RIM", "PERC"};
        for (int row = 0; row < SA_DROWS; ++row) {
            const char *a = ROWS[row], *b = y->xrow;
            while (*a && *a == *b) { a++; b++; }
            if (*a == *b && (p = sas_pat(SA_T_DRUM, y->xpat)) >= 0) {
                s->code[SA_L_DRUM0 + row].pat = (uint8_t)p;
                if (row == SA_DR_TOMS) s->code[SA_L_DRUM0 + row].sound = SA_DV_CONGA;
                if (row == SA_DR_PERC) s->code[SA_L_DRUM0 + row].sound = SA_DV_TAMB;
                if (row == SA_DR_RIM && y->xpat[0] == 'C') s->code[SA_L_DRUM0 + row].sound = SA_DV_CLAVE;
            }
        }
    }
    (void)b_alt;                                       /* (Overfall FM: PART A/B gone) */
    for (int t = 0; t < SA_TRACKS; ++t) {              /* (Overfall FM) the tracks not wanted: out */
        if ((tracks >> t) & 1u) continue;
        int l = sa_track_layer(t);
        if (t == SA_TK_DRUMS) for (int row = 0; row < SA_DROWS; ++row) s->code[SA_L_DRUM0 + row].pat = SA_PAT_OFF;
        else s->code[l].pat = SA_PAT_OFF;
    }
#undef SAS_R
    sa_compose_settings(s, seed, tracks);              /* (Overfall FM) every track it has written by the composer, as
                                                        * Overfall's: the style's sounds, its parts the composer's */
    sas_fix(s);
}

/* ---- the kits: the DRUM engine's {KIT, TUNE, TONE, DECY, SNAP, ACC, KICK, DRV} (eng_drum.c DK_*: STD 0, the model
 * kits 4..8, DEEP 9, TIGHT 10, PERC 11) ---- */
static const uint8_t SAS_KIT[SA_KITS][8] = {
    {5, 60, 72, 48, 72, 100, 0, 26},     /* TECH: the punchy machine kit, a little drive */
    {5, 64, 64, 60, 64, 100, 0, 8},      /* HOUSE */
    {9, 60, 50, 66, 50, 100, 0, 0},      /* DEEP */
    {5, 50, 84, 38, 92, 110, 0, 72},     /* HARD: tuned down, bright, short, driven */
    {4, 58, 60, 92, 60, 100, 1, 10},     /* BOOM: the long round kick */
    {10, 64, 64, 56, 64, 100, 0, 16},    /* TIGHT */
    {11, 64, 64, 64, 64, 100, 0, 0},     /* AFRO: the hand percussion kit */
    {6, 60, 44, 60, 50, 100, 0, 32},     /* DUSTY: the small box, dark and driven */
    {8, 64, 64, 64, 64, 100, 0, 0},      /* CLASSIC */
    /* 0.7 */
    {0, 64, 64, 64, 64, 100, 0, 0},      /* ROOM: the standard kit, plain */
    {7, 62, 58, 64, 60, 100, 0, 10},     /* VINTAGE: the 55 */
    {10, 70, 70, 34, 80, 96, 0, 12},     /* MINIMAL: tight, short, clicky */
    {4, 66, 84, 40, 90, 110, 0, 48},     /* VOLT: electro, bright, snappy, driven */
    {5, 68, 74, 44, 78, 104, 0, 14},     /* GARAGE: crisp, a short kick */
    {8, 62, 66, 74, 58, 100, 1, 6},      /* DISCO: open and warm, longer hats, a round kick */
    {6, 60, 70, 56, 88, 112, 1, 30},     /* BREAKS: a punchy snare, a round kick */
    {9, 50, 40, 90, 46, 96, 1, 8},       /* DUB: low, long, dark */
    {6, 58, 36, 58, 50, 100, 0, 64},     /* LOFI: dark, driven hard */
    {5, 46, 92, 30, 100, 118, 0, 96},    /* IRON: hard, very driven, short */
    {4, 64, 76, 50, 74, 104, 0, 36},     /* ACID: the 80, for a 303 line */
    /* 0.8, loosely after the kits of two other FM-1 firmwares (HYP-1's and DUB-1's): their kicks tuned to the key's root
     * (SA_KIT_INKEY: sa_fw.c) */
    {9, 58, 70, 70, 58, 100, 1, 14},     /* HYPNO: a deep kick, long, a little click; metallic hats */
    {5, 48, 80, 46, 90, 112, 0, 84},     /* RUMBLE: a hard kick, driven, its tail long and dark (sa_fw.c): a techno rumble */
    {5, 60, 76, 30, 100, 110, 0, 60},    /* PUNCH: short and hard, the click up */
    {9, 56, 30, 64, 28, 92, 1, 0},       /* SOFT: a muffled thump, darker hats */
    /* Overfall's kits: its own drums (sa_ofdrum.c); here only the knobs' middle and the accent */
#define SAS_OFK {0, 64, 64, 64, 64, 100, 0, 0}
    SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK,
    SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK, SAS_OFK,
#undef SAS_OFK
};
static inline int16_t sas_clamp(int v, int lo, int hi) { return (int16_t)(v < lo ? lo : v > hi ? hi : v); }
/* a knob 0..100 around a kit's own value v (50: v itself) */
static inline int16_t sas_around(int v, int knob) { return sas_clamp(v + (knob - 50) * 127 / 100, 0, 127); }

/* the drum part's track from the kit and the cards (main loop, the audio held off) */
static inline void sas_drums(track_t *t, const sa_settings *s)
{
    const uint8_t *k = SAS_KIT[s->kit % SA_KITS];
    t->p[P_E0] = k[0];
    t->p[P_E1] = sas_around(k[1], s->ktune);
    t->p[P_E2] = sas_clamp((sas_around(k[2], s->ktone) + s->fl[3][SA_FL_BRIGHT] * 40 / 50) * (40 + s->filter * 60 / 100) / 100, 0, 127);   /* (+ FEEL's BRIGHT) */
    t->p[P_E3] = sas_around(k[3], s->kdecay);
    t->p[P_E4] = k[4];
    t->p[P_E5] = k[5];
    t->p[P_E6] = k[6];
    t->p[P_E7] = k[7];
    t->p[P_LEVEL] = s->dmute ? 0 : sas_clamp(110 * s->dvol / 80, 0, 127);   /* (the MIXER's DRUMS) */
    t->p[P_VOICE] = V_POLY;
    t->p[P_DIST] = 0;
    t->p[P_ITYPE] = 0;
    t->p[P_PAN] = 0;
    t->p[P_REV] = sas_clamp(10 * s->reverb / 70, 0, 127);
    t->p[P_DLY] = 0;
    t->p[P_M2SRC] = MS_OFF;                      /* (the drums never duck) */
}

/* what a synth part's preset left (sa_fw.c keeps it on loading the sound): CUTOFF, ENV and DRIVE move from there */
typedef struct { int16_t bright, fenv, dist; } sas_base;

/* a synth layer's part from its sound and its cards (main loop, the audio held off) */
static inline void sas_synth(track_t *t, const sas_sound *snd, const sas_base *b, const sa_live *v, const sa_settings *s,
                             const sa_3d *d, int part)
{
    int br = 100 + s->fl[part % SA_PARTS][SA_FL_BRIGHT] * 60 / 50;   /* (Overfall FM) FEEL's BRIGHT: 40 .. 160 % */
    /* 3D: behind (back 0..127) a touch darker and softer (0.7.1: it was -20 % level and the filter down 40 %, which
     * all but lost it); above brighter, below darker; far quieter, darker, wetter */
    int back = d->on ? (127 - sa_sin5(d->az + 18)) / 2 : 0, far = d->on ? d->dist : 0, up = d->on ? d->el : 0;
    int lvl = 100 - back * 6 / 127 - far * 55 / 100, dark = 100 - back * 14 / 127 - far * 35 / 100 + up * 40 / 100;
    t->p[P_LEVEL] = sas_clamp((108 + snd->trim) * v->level / 80 * lvl / 100, 0, 127);   /* (MIX's LEVEL: 80 as it is) */
    if (snd->bright >= 0) {
        int f = v->cut * (20 + s->filter * 80 / 100) / 100 * dark / 100 * br / 100;   /* 0..100 (BRIGHT: past it, open) */
        int base = b->bright < 24 ? 24 : b->bright;
        t->p[P_E0 + snd->bright] = sas_clamp(base * f / 100, 0, 127);
    }
    if (snd->reso >= 0)
        t->p[P_E0 + snd->reso] = sas_clamp((v->reso + s->mreso * (100 - v->reso) / 100) * 120 / 100, 0, 127);   /* (+ HOME's) */
    /* (ENV>FLT runs -64..63: ENV 50 the preset's own, 0 none, 100 twice it; a preset without one gets up to 40) */
    t->p[P_ED_FLT] = sas_clamp(b->fenv > 0 ? b->fenv * v->env / 50 : v->env * 40 / 100, 0, 63);
    t->p[P_DIST] = sas_clamp(b->dist + v->drive * 70 / 100, 0, 127);
    if (snd->glide >= 0)
        t->p[P_GLIDE] = snd->glide;
    if (snd->role == SAS_R_LEAD)                       /* LEAD: POLY always (0.7.1), so a chord on the keys is there; its
                                                     * patterns are single lines and play as they did */
        t->p[P_VOICE] = V_POLY;
    else if (snd->voice >= 0)
        t->p[P_VOICE] = (int16_t)(snd->voice == SAS_UNISON ? V_UNISON : snd->voice == SAS_LEGATO ? V_LEGATO
                                  : snd->voice == SAS_MONO ? V_MONO : V_POLY);
    static const uint8_t REV[SAS_ROLES] = {6, 30, 55, 35, 45}, DLY[SAS_ROLES] = {0, 20, 15, 30, 25},
                         WIDE[SAS_ROLES] = {0, 40, 80, 20, 60};
    /* SPACE's REVERB DELAY WIDTH: 70 the sound's own, 0 none, 100 about half as much again */
    t->p[P_REV] = sas_clamp((snd->rev ? snd->rev : REV[snd->role % SAS_ROLES]) * s->reverb / 70 * (100 + far * 2) / 100 +
                            far * 30 / 100, 0, 127);
    t->p[P_DLY] = sas_clamp((snd->dly ? snd->dly : DLY[snd->role % SAS_ROLES]) * s->delay / 70, 0, 127);
    t->p[P_SPRD] = sas_clamp((snd->wide ? snd->wide : WIDE[snd->role % SAS_ROLES]) * s->width / 70 * (d->on ? 35 : 100) / 100,
                             0, 127);   /* (3D: a point, not spread) */
    /* the pump: the matrix's slot 2, EXPR -> AMP (sas_block sets t->ex_off to the duck: the gain is 1 - duck) */
    t->p[P_M2SRC] = MS_EXPR;
    t->p[P_M2DST] = MD_AMP;
    t->p[P_M2AMT] = 64;
    t->p[P_ITYPE] = 0;                           /* (P_PAN: each block, sas_block, the layer's panning) */
    if (snd->engine == SAS_SAMPLE) {             /* the piano: its velocity (the SAMPLE engine has none of its own) */
        t->p[P_M4SRC] = MS_VEL;
        t->p[P_M4DST] = MD_AMP;
        t->p[P_M4AMT] = 64;
    } else {
        t->p[P_M4SRC] = MS_OFF;
    }
}

/* the block's pump and gate into the synth parts (the audio ISR, after the layers): a layer with PUMP off stays up */
static inline void sas_block(const sa_groove *g)
{
    for (int p = 0; p < SA_SYNTHS; ++p) {         /* the pump and the gate together: the gains multiply */
        int up = (127 - g->duck[p]) * (127 - g->gate_off[p]) / 127 * (127 - g->mx_off[p]) / 127;   /* (STYLE MIX) */
        trk[p].ex_off = (uint8_t)(127 - up);
        trk[p].p[P_PAN] = g->pan_now[p];          /* the layer's panning */
    }
}

/* the song's own: the tempo for the delay and the LFOs, the delay, the room */
static inline void sas_song(const sa_settings *s)
{
    song.g[G_BPM] = s->bpm;
    song.g[G_DTIME] = 10;                         /* 1/8 dotted (params.c N_DTIME) */
    song.g[G_DFDBK] = 45;
    song.g[G_DMIX] = 100;
    song.g[G_RSIZE] = sas_clamp(92 + s->room_size, 0, 127);   /* (0.3: a big hall; Overfall FM: ROOM's SIZE round it) */
    song.g[G_RDAMP] = sas_clamp(42 - s->room_tone, 0, 127);   /* (ROOM's TONE: brighter, less damped) */
    song.g[G_RTYPE] = 2;                          /* HALL (params.c N_RTYPE) */
}

#endif
