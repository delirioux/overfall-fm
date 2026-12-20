/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* What happens between two rendered blocks, in the audio ISR: engine switches, notes off, MIDI in. (Overfall FM: the
 * groove, the keys and the arpeggio are its layer engine's, sa_layer.c and sa_fw.c; Felucca's keyboard, arpeggiator,
 * step sequencer, song chain, automation and metronome are gone) */
static volatile uint8_t panic_req;       /* bit per track: release every sounding note (preset / engine change) */

static uint32_t trk_index(const track_t *t) { return (uint32_t)(t - trk); }

static int drum_track(const track_t *t) { return ENGINES[eng_idx(t->eng_req)] == &ENG_DRUM; }

/* a MIDI note no track of the groove takes (sa_midi_in_note): straight to the part */
static int midi_note_held(const track_t *t, uint32_t note);
static void input_on(track_t *t, uint32_t note, uint32_t vel) { trk_note_on(t, note, vel); }
static void input_off(track_t *t, uint32_t note)
{
    if (!midi_note_held(t, note))
        trk_note_off(t, note);
}

static int sa_midi_part(uint32_t ch);            /* (sa_fw.c: the part channel ch plays, -1 none) */
static track_t *midi_track(uint32_t ch)          /* (Overfall FM: the channel's own track, or the one picked, as the keys) */
{
    int p = sa_midi_part(ch);
    return p >= 0 && p < (int)NPART ? &trk[p] : TSEL;
}
static uint8_t midi_ev_src;                      /* the message being taken came by: 1 USB, 2 the TRS input */

#include "midi_control.c"

static void sa_midi_rt(uint32_t status, uint32_t ms);   /* (sa_fw.c) */
/* everything that happens between two rendered blocks */
static void events_block(uint32_t n)
{
    uint32_t i, pr;
    (void)n;
    pr = panic_req;
    panic_req = 0;
    if (midi_in_overflow) {                            /* a lost note-off must never leave a held note */
        mi_r = mi_w;
        memset(midi_sel_on, 0, sizeof midi_sel_on);
        memset(midi_ch, 0, sizeof midi_ch);
        memset(midi_owners, 0, sizeof midi_owners);
        pr |= (1u << NTRK) - 1u;
        RING_PUBLISH();
        midi_in_overflow = 0;
    }
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        if ((pr >> i) & 1u) {
            midi_forget_track(i);
            trk_all_off(t);
        }
        engine_block(t);                              /* engine switch: fade, then switch (voice.c) */
    }
    while (mi_r != mi_w) {                            /* USB-MIDI (and TRS) in */
        uint32_t at = mi_r % MQ, pkt = midi_in_q[at], status = (pkt >> 8) & 0xFFu;
        uint32_t st = status & 0xF0u, ch = status & 0x0Fu;
        uint32_t d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        uint32_t source = midi_in_source[at] ? midi_in_source[at] : 1u, ms = midi_in_ms[at];
        mi_r++;
        if (status >= 0xF8u) {
            sa_midi_rt(status, ms);                 /* (Overfall FM's MIDI clock: CLOCK EXT follows it) */
            continue;
        } else {
            midi_ev_src = (uint8_t)source;
            midi_event(st, ch, d1, d2);
        }
    }
}
