/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM on the FM-1: the glue between Overfall FM (the layer engine and its screen) and Felucca's firmware (the engines,
 * voices and effects, the panel, the screen driver, USB MIDI, the flash). Included by felucca.c after Felucca's own
 * sources when FELUCCA_SARDINE is 1; the layer engine (sa_layer.c) and the maths (tuna_libm.c, from Tuna) are their
 * own translation units, linked beside felucca.o (tools/build.py). Shaped as Sill's glue.
 *
 * Who runs what:
 *   the audio ISR (audio.c audio_block -> sa_audio_pre): the layers in time, their notes straight into Felucca's
 *     tracks (trk_note_on / off) and out as USB MIDI;
 *   the main loop (main.c -> sa_frame, sa_input): the panel into the controls (the audio held off while one acts), a
 *     synth part's sound loaded when its layer's changed, the cards into the tracks, the LEDs, the sets read and
 *     written (written while stopped), the screen.
 * Tracks: 1..3 the synth layers' parts, 4 the kit (DRUM engine). */
#include "sa_layer.h"
#include "sa_sounds.h"
#define SV_LOCK() fm1_irq_off()                    /* (the screen's previews share the engine's buffers) */
#define SV_UNLOCK() fm1_irq_on()
#include "sa_ui.h"
#include "sa_ui.c"
#include "sa_version.h"

static sa_groove sa_g;
static sa_ui sa_u;

/* what the parts were last set to */
static int16_t sa_loaded[SA_SYNTHS] = {-1, -1, -1, -1, -1, -1};    /* the sound loaded on each synth part */
static sas_base sa_base[SA_SYNTHS];
static uint32_t sa_applied_sig;
static uint8_t sa_drums_ready;

/* ---- the audio ISR --------------------------------------------------------------------------------------------- */
/* each synth part's sound as it renders (fx.c mix_part): every 4th sample, the last 256 (23 ms); and when it last
 * sounded */
#define SA_SCOPE 256u
#define SA_SCP 3u                                            /* (the rings: LEAD CHORD BASS, then the drums' or the mix's) */
#define SA_RINGS (SA_SCP + 3u)                               /* (+1: the whole mix, SA_SCOPE_MIX, or (0.8.47) on HOME's
                                                              * VIEW the drums' part: never both on one screen; then ARP's
                                                              * and SFX's, VIEW only) */
static int16_t sa_scope[SA_RINGS][SA_SCOPE];
static uint16_t sa_scope_w[SA_RINGS];
static uint32_t sa_scope_ms[SA_RINGS];
static volatile uint8_t sa_scope_drums;                      /* (VIEW open: the last ring the drums') */
static void sa_scope_take(uint32_t part, const int32_t *b, uint32_t n)
{
    if (part == SA_SCP && !sa_scope_drums) return;           /* (the drums' part: only for VIEW) */
    if (part == SA_SCP + 1u) {                               /* (the mix: only when not) */
        if (sa_scope_drums) return;
        part = SA_SCP;
    }
    if (part > SA_SCP) return;
    uint32_t w = sa_scope_w[part];
    for (uint32_t i = 0; i < n; i += 4u)
        sa_scope[part][w++ & (SA_SCOPE - 1u)] = (int16_t)clamp(b[i] >> 2, -32767, 32767);
    sa_scope_w[part] = (uint16_t)w;
    sa_scope_ms[part] = fm1_ms;
}
/* (Overfall FM) ARP's and SFX's sound for HOME's VIEW (rings 4 and 5), as it is mixed in */
static void sa_scope_side(int sd, const float *y, float g, uint32_t n)
{
    if (!sa_scope_drums || sd < 0 || sd > 1) return;
    uint32_t r = SA_SCP + 1u + (uint32_t)sd, w = sa_scope_w[r];
    for (uint32_t i = 0; i < n; i += 4u) {
        float x = y[i] * g * 0.25f;
        sa_scope[r][w++ & (SA_SCOPE - 1u)] = (int16_t)(x > 32767.0f ? 32767 : x < -32767.0f ? -32767 : (int)x);
    }
    sa_scope_w[r] = (uint16_t)w;
    sa_scope_ms[r] = fm1_ms;
}
static void sa_wave(void)
{
    sa_u.wave_n = 0;
    sa_scope_drums = false;                                  /* (Overfall FM: HOME's VIEW gone) */
    bool mix = sa_u.page == SV_PG_MIXER && sa_u.mixmute < 3;    /* (the MIXER: the whole mix, longer) */
    if (!mix && ((sa_u.page != SV_PG_LAYER && sa_u.page != SV_PG_EDIT) || sa_u.view < SV_V_LEAD ||
                 sa_u.view > SV_V_BASS))
        return;
    if (!mix && sa_g.s.code[sa_u.layer].part >= SA_SCP) return;   /* (ARP, SFX: no ring) */
    uint32_t p = mix ? SA_SCP : sa_g.s.code[sa_u.layer].part % SA_SCP;
    uint32_t st = mix ? 2u : sa_u.view == SV_V_BASS ? 2u : 1u;   /* (the bass: twice as long) */
    if (fm1_ms - sa_scope_ms[p] > 120u) return;                 /* (silent) */
    int16_t s[SA_SCOPE];
    uint32_t w = sa_scope_w[p];
    for (uint32_t i = 0; i < SA_SCOPE; ++i) s[i] = sa_scope[p][(w + i) & (SA_SCOPE - 1u)];
    uint32_t at = 0;
    for (uint32_t i = 1; i + 96u * st < SA_SCOPE; ++i)
        if (s[i - 1] < 0 && s[i] >= 0) { at = i; break; }
    int pk = 1;
    for (uint32_t i = 0; i < 96u; ++i) { int a = s[at + i * st] < 0 ? -s[at + i * st] : s[at + i * st]; if (a > pk) pk = a; }
    if (pk < 8) return;
    if (mix && pk < 2048) pk = 2048;                          /* (the mix: quiet stays small) */
    for (uint32_t i = 0; i < 96u; ++i) sa_u.wave[i] = (int8_t)(s[at + i * st] * 120 / pk);
    sa_u.wave_n = 96;
}
/* (0.8.35) an in-key kit's kick on the chord's root, each kick (about E1 .. D#2): it follows the progression. The
 * row's variation's own tuning under it (sa_apply keeps it) */
static int8_t sa_kick_semi0;
static inline __attribute__((always_inline)) int sa_kick_off(int pc)
{
    int k = ((pc - 4) % 12 + 12) % 12;
    return k > 6 ? k - 12 : k;
}
static int8_t sa_trans_now[SA_SYNTHS];             /* (Overfall FM) TRANSPOSE as it sounds (a change: the part's notes off) */
static void sa_midi_note(uint32_t p, const sa_event *e);
OFS_FN static void sa_bar_hook(void *ctx) { (void)ctx; lm_bar = 1; voice_bar_clear(); }
OFS_FN static void sa_sound(void *ctx, const sa_event *e)   /* (Overfall FM, CPU: from RAM, as the note's way on) */
{
    (void)ctx;
    uint32_t p = e->part % SA_PARTS;
    sa_event t;
    if (p < SA_SYNTHS && sa_trans_now[p]) {            /* (Overfall FM) TRANSPOSE: on and off alike, MIDI out too */
        int n = (int)e->note + sa_trans_now[p];
        t = *e;
        t.note = (uint8_t)(n < 0 ? 0 : n > 127 ? 127 : n);
        e = &t;
    }
    if (SA_IS_SIDE(p)) {                               /* (Overfall FM) ARP, SFX: the side's voices (no MIDI out) */
        if (e->on) OFS_FAR(ofs_side_on)((int)p - SA_PART_ARP, e->note, e->vel);
        else OFS_FAR(ofs_side_off)((int)p - SA_PART_ARP, e->note);
        sa_midi_note(p, e);                            /* (ARP, SFX: MIDI out too, on their channels) */
        return;
    }
    if (e->on && p == SA_PART_DRUMS && e->note == 36 && SA_KIT_INKEY(sa_g.s.kit))
        drum_lane_ov[SA_PART_DRUMS][0].semi = (int8_t)({ int ks = sa_kick_semi0 + sa_kick_off(sa_g.chord_pc[0]); ks < -12 ? -12 : ks > 12 ? 12 : ks; });   /* (RAM: no call out) */
    if (e->on) {
        ofs_hand = e->hand;                            /* (by key or MIDI: up to ten at once, voice.c voice_alloc) */
        trk_note_on_r(&trk[p], e->note, e->vel);
        ofs_hand = 0;
    } else
        trk_note_off_r(&trk[p], e->note);
    /* MIDI out: each layer on its channel (MENU, MIDI: LEAD 1, CHORD 2, BASS 3, DRUMS 10 out of the box; OFF: nothing),
     * the kit's notes General MIDI's (PERC's own 82..87 as their GM ones) */
    sa_midi_note(p, e);
}
/* (Overfall FM) the notes just sent: one of them coming in over USB shortly after is its echo (a DAW's thru) */
#define SA_MO_N 32u
#define SA_MO_MS 150u
static uint32_t sa_mo_ms[SA_MO_N];
static uint16_t sa_mo_key[SA_MO_N];                          /* 0x8000 | channel << 7 | note; 0 none */
static uint8_t sa_mo_w, sa_mo_mute;                          /* (mute: a note played in over USB is not sent back) */
/* MIDI out: a track's note on its channel (by part); the drums' as General MIDI's */
OFS_FN static void sa_midi_note(uint32_t p, const sa_event *e)
{
    uint32_t ch = p < SA_PARTS ? sa_u.midi_ch[p] : 0u, note = e->note;
    if (!ch || sa_mo_mute) return;
    if (p == SA_PART_DRUMS && note >= 82u && note <= 87u) {
        static const uint8_t GM[6] = {54, 60, 76, 56, 69, 80};   /* TAMB BONGO WOOD COWBELL CABASA ZAP */
        note = GM[note - 82u];
    }
    if (e->on) {
        uint32_t w = sa_mo_w++ % SA_MO_N;
        sa_mo_key[w] = (uint16_t)(0x8000u | (ch - 1u) << 7 | (note & 127u));
        sa_mo_ms[w] = fm1_ms;
    }
    uint32_t st = (e->on ? 0x90u : 0x80u) | (ch - 1u), cin = st >> 4;
    OFS_FAR(midi_out_event)(cin | st << 8 | note << 16 | (uint32_t)(e->on ? e->vel : 0u) << 24);
}

/* (0.8.29) MIDI OUT's controllers, on each layer's channel, as the layer sounds: CC7 its volume (LEVEL, mute, SOLO,
 * a STYLE MIX's fade; DRUMS the MIXER's DRUMS), CC74 a synth layer's cutoff (CUTOFF, FILTER, SWEEP, WOBBLE, the fills'
 * dip, 3D), CC10 its pan (PAN, 3D). Sent when one changes, at most every 10 ms, from the main loop; all again when a
 * host connects or a channel changes. The pump is not sent (a DAW's sidechain does that) */
static uint8_t sa_cc_last[SA_PARTS][3], sa_cc_ch[SA_PARTS];   /* (ARP and SFX too: 4, 5) */
static uint32_t sa_cc_ms, sa_cc_link;
static void sa_midi_cc(void)
{
    static const uint8_t CC[3] = {7, 74, 10};
    if (fm1_ms - sa_cc_ms < 10u)
        return;
    sa_cc_ms = fm1_ms;
    if (midi_out_link() != sa_cc_link) {                     /* (a host anew: everything again) */
        sa_cc_link = midi_out_link();
        memset(sa_cc_last, 0xFF, sizeof sa_cc_last);
    }
    const sa_settings *s = &sa_g.s;
    for (int l = 0; l < SA_PARTS; ++l) {
        uint8_t ch = sa_u.midi_ch[l];
        if (ch != sa_cc_ch[l]) {
            sa_cc_ch[l] = ch;
            memset(sa_cc_last[l], 0xFF, sizeof sa_cc_last[l]);
        }
        if (!ch || ch > 16)
            continue;
        int v[3] = {-1, -1, -1};
        bool solo_out = sa_g.solo && !((sa_g.solo >> l) & 1u);
        if (l < 3) {
            const sa_code *c = &s->code[l];
            if (c->type != SA_T_SYNTH || c->part >= SA_SYNTHS)
                continue;
            int p = c->part;
            float gn = 1.0f;
            v[0] = s->live[l].mute || solo_out ? 0 : (int)((float)(s->live[l].level * 127 / 100) * gn + 0.5f);
            const sas_sound *snd = sas_of(c->sound);
            if (snd->bright >= 0 && sa_loaded[p] == c->sound) {
                int base = sa_base[p].bright < 24 ? 24 : sa_base[p].bright;
                v[1] = trk[p].p[P_E0 + snd->bright] * 127 / base;
            }
            v[2] = trk[p].p[P_PAN] + 64;
        } else if (l == SA_PART_DRUMS) {
            v[0] = s->dmute || solo_out ? 0 : s->dvol * 127 / 100;
        } else {                                             /* (ARP, SFX: their LEVEL) */
            const sa_live *lv = &s->live[sa_part_layer(l)];
            v[0] = lv->mute || solo_out ? 0 : lv->level * 127 / 100;
        }
        for (int k = 0; k < 3; ++k) {
            if (v[k] < 0)
                continue;
            uint8_t x = (uint8_t)(v[k] > 127 ? 127 : v[k]);
            if (x == sa_cc_last[l][k])
                continue;
            if (midi_out_room() < 16u)                       /* (the notes first: tried again next time) */
                return;
            fm1_irq_off();
            int ok = midi_out_try(0x0Bu | (0xB0u | (ch - 1u)) << 8 | (uint32_t)CC[k] << 16 | (uint32_t)x << 24);
            fm1_irq_on();
            if (ok)
                sa_cc_last[l][k] = x;
        }
    }
}

/* (1.0.2) MIDI clock. CLOCK INT: Overfall FM's own, sent out over USB (START as it starts, a clock each tick, 24 to a
 * beat, STOP as it stops). CLOCK EXT: it follows the clock coming in (USB or TRS; seq.c events_block hands over the
 * realtime bytes): START plays from the 1 on the next clock, CONTINUE as START (Overfall FM keeps no song position),
 * STOP stops; each clock a tick; the tempo from the last 24 (a beat), on the screen too; a second without a clock
 * while playing stops it (a cable pulled). Nothing goes out on EXT: a DAW's thru would come back as its own clock */
static uint32_t sa_clk_ms[25], sa_clk_n, sa_clk_last;   /* (25: the last 24 pulses' spans, a beat) */
static void sa_midi_rt(uint32_t status, uint32_t ms)
{
    if (!sa_u.clock_ext) return;
    if (status == 0xF8u) {
        sa_clk_ms[sa_clk_n % 25u] = ms;
        if (++sa_clk_n > 25u) {
            uint32_t dt = ms - sa_clk_ms[sa_clk_n % 25u];       /* (24 pulses ago: a beat) */
            if (dt >= 240u && dt <= 1200u) {                    /* (250 .. 50 BPM; a gap or a burst left out) */
                sa_g.ext_tf = sa_g.sr * (float)dt / 24000.0f;
                sa_g.s.bpm = (uint8_t)sv_clampi((int)((60000u + dt / 2u) / dt), 60, 200);
            }
        }
        sa_clk_last = ms ? ms : 1u;
        if (sa_g.playing && sa_g.ext_credit < 1000) sa_g.ext_credit++;
    } else if (status == 0xFAu || (status == 0xFBu && !sa_g.paused)) {   /* START: from the 1 (CONTINUE, not paused: too) */
        sa_play(&sa_g, false);
        sa_play(&sa_g, true);
    } else if (status == 0xFBu) {                           /* (Overfall FM) CONTINUE: on from where STOP paused it */
        sa_play(&sa_g, true);
    } else if (status == 0xFCu) {                           /* (Overfall FM) STOP: a pause, as a tap of PLAY */
        sa_pause(&sa_g);
    }
}
static void sa_clock_out(uint32_t st) { midi_out_event(0x0Fu | st << 8); }
static uint8_t sa_moves_on;                                  /* the moves playing (sa_moves) */
/* (Overfall FM) ARP's and SFX's mix for this block (fx.c sa_side_mix): as sas_synth sets a part's (LEVEL, the pump, the
 * gate, a STYLE MIX's fade; CUTOFF, FILTER, SWEEP and FEEL's BRIGHT on Overfall's BRIGHT; the sends by the sound's
 * type). MUTE or SOLO elsewhere: silent at once, the tails too */
/* (Overfall FM) SOUND's edits (sa_px.h): each slot's, when its track plays the sound they were made on, into the
 * synth's patch for that slot (sa_ofsynth.c ofs_px_set); only when they or the sound changed */
float sv_px_preset(int sound, int i)                         /* (the screen's SOUND pages: a value as made) */
{
    const sas_sound *o = sas_of(sound);
    return o->engine == SAS_OF ? ofs_px_get((int)o->ofs, i) : 0.0f;
}
static void sa_px_apply(void)
{
    static const uint8_t L[5] = {SA_L_LEAD, SA_L_CHORD, SA_L_BASS, SA_L_ARP, SA_L_SFX};
    static int16_t was_pid[5] = {-2, -2, -2, -2, -2};
    static uint8_t was_v[5][SA_PX_N];
    static const uint8_t none[SA_PX_N];
    const sa_settings *s = &sa_g.s;
    for (int k = 0; k < 5; ++k) {
        const sa_code *c = &s->code[L[k]];
        const sas_sound *o = sas_of(c->sound);
        int pid = c->type == SA_T_SYNTH && o->engine == SAS_OF ? (int)o->ofs : -1;
        const uint8_t *v = pid >= 0 && s->px[k].snd == c->sound ? s->px[k].v : none;
        if (pid == was_pid[k] && !memcmp(v, was_v[k], SA_PX_N)) continue;
        was_pid[k] = (int16_t)pid;
        memcpy(was_v[k], v, SA_PX_N);
        ofs_px_set(k, pid < 0 ? 0 : pid, pid < 0 ? 0 : v);
    }
}
/* (0.9) the LFO a track, a half at a time, in time with the groove; stopped, on at its tempo (the keys). LEVEL: the pump's
 * and the gate's way (sas_block, sa_side_set). A jump (SQUARE, a saw's edge, RANDOM) over some 15 ms: no click */
static uint8_t sa_lfo_off[SA_PARTS];                         /* (0..127: how far LEVEL has it down) */
static void sa_lfo_set(void)
{
    static float now[SA_PARTS], idle;
    const sa_settings *s = &sa_g.s;
    float bars = idle, wh = idle;
    if (sa_g.playing && sa_g.bar >= 0) {
        bars = sa_bar_pos(&sa_g);
        wh = bars * (float)(sa_g.tpb > 0 ? sa_g.tpb : SA_TPB) * (1.0f / (float)SA_TPB);
        idle = 0.0f;
    } else {
        idle += (float)HALF_FRAMES / 44100.0f * (float)s->bpm * (1.0f / 240.0f);
        if (idle >= 64.0f) idle -= 64.0f;
    }
    for (int p = 0; p < SA_PARTS; ++p) {
        int k = sa_lfo_slot(p), to = sa_lfo_to(s, p);
        float cut = 0.0f, pit = 0.0f, off = 0.0f;
        if (to) {
            float v = sa_lfo_val(s->lfo[k].shape, sa_lfo_at(s->lfo[k].rate, bars, wh), p), d = (float)s->lfo[k].depth * 0.01f;
            float st = v - now[p];
            now[p] += st > 0.4f ? 0.4f : st < -0.4f ? -0.4f : st;
            v = now[p] * d;
            if (to == SA_LF_CUT) cut = 0.5f * v;
            else if (to == SA_LF_LEVEL) off = 63.5f * (d - v);
            else if (sa_role(s, p) == SA_RO_SFX) {           /* (SFX: an octave each way, the others a semitone) */
                float e = v * 0.69314718f;
                pit = e * (1.0f + e * (0.5f + e * (1.0f / 6.0f + e * (1.0f / 24.0f))));
            } else pit = v * 0.0577623f * (1.0f + v * 0.0288811f);
        } else now[p] = 0.0f;
        ofs_lfo_cut[p] = cut;
        ofs_lfo_pit[p] = pit;
        sa_lfo_off[p] = (uint8_t)sv_clampi((int)(off + 0.5f), 0, 127);
    }
}
static void sa_side_set(void)
{
    static const uint8_t REV[SAS_ROLES] = {6, 30, 55, 35, 45}, DLY[SAS_ROLES] = {0, 20, 15, 30, 25};
    const sa_settings *s = &sa_g.s;
    for (int sd = 0; sd < 2; ++sd) {
        int p = SA_PART_ARP + sd, l = sa_part_layer(p);
        const sa_code *c = &s->code[l];
        const sa_live *v = &s->live[l];
        const sas_sound *snd = sas_of(c->sound);
        bool out = c->type != SA_T_SYNTH || v->mute || (sa_g.solo && !((sa_g.solo >> p) & 1u)) || snd->engine != SAS_OF;
        int lvl = sv_clampi((108 + snd->trim) * v->level / 80, 0, 127);
        int up = (127 - sa_g.duck[p]) * (127 - sa_g.gate_off[p]) / 127 * (127 - sa_lfo_off[p]) / 127;
        sa_side_k[sd].gain = out ? 0.0f : (float)LEVEL_Q12[lvl] * (1.0f / 4096.0f) * (float)up * (1.0f / 127.0f);
        float f = (float)v->cut * (0.2f + (float)s->filter * 0.008f) * (1.0f - 0.85f * sa_g.sweep) *
                  (1.0f + (float)s->fl[p][SA_FL_BRIGHT] * 0.012f);   /* (0..160: 100 the sound as made) */
        sa_side_k[sd].fb = f < 0.0f ? 0.0f : f > 199.0f ? 1.0f : f * (64.0f / 127.0f / 100.0f);
        sa_side_k[sd].reso = (uint8_t)sv_clampi(v->reso, 0, 100);   /* (RESO, ENV: on its engine, sa_ofsynth.c) */
        sa_side_k[sd].env = (uint8_t)sv_clampi(v->env, 0, 100);
        sa_side_k[sd].rev = (float)sv_clampi((snd->rev ? snd->rev : REV[snd->role % SAS_ROLES]) * s->reverb / 70, 0, 127) / 127.0f;
        sa_side_k[sd].dly = (float)sv_clampi((snd->dly ? snd->dly : DLY[snd->role % SAS_ROLES]) * s->delay / 70, 0, 127) / 127.0f;
    }
}
static uint32_t sa_now_ticks(void) { return SA_TICKS(); }
/* (Overfall FM) the next tick a bar line, and within a half (audio.c: LIFEGUARD makes room before it) */
static int sa_bar_soon(void)
{
    return sa_g.playing && !sa_g.ext && sa_g.tick >= 0 && sa_g.tick + 1 >= (int)sa_g.tpb && sa_g.wait < (float)HALF_FRAMES;
}
static void sa_audio_pre(uint32_t n)
{
    ofm_glue = sa_u.glue;                                    /* (the mix bus, sa_master.c) */
    static bool was;
    static uint32_t sent;
    bool ext = sa_u.clock_ext != 0;
    if (sa_g.ext != ext) {                                   /* (CLOCK changed: from the next pulse, or its own) */
        sa_g.ext = ext;
        sa_g.ext_credit = 0;
        sa_clk_n = 0;
        sa_clk_last = 0;
    }
    if (ext && sa_g.playing && sa_clk_last && fm1_ms - sa_clk_last > 1000u) {
        sa_play(&sa_g, false);                               /* (the clock gone: stopped) */
        sa_clk_n = 0;
        sa_clk_last = 0;
    }
    sa_u.clock_in = ext && sa_clk_last && fm1_ms - sa_clk_last < 1000u;
    if (!ext && sa_g.playing && !was) {                      /* INT: START, then the clocks as it ticks */
        sa_clock_out(sa_g.resumed ? 0xFBu : 0xFAu);         /* (Overfall FM) on after a pause: CONTINUE */
        sent = sa_g.tick_n;
    }
    sa_g.now = sa_diag ? sa_now_ticks : 0;                   /* (Overfall FM) DIAG: the sequencer's tick, split */
    sa_process(&sa_g, (int)n);
    dg_ln += sa_g.t_line; dg_sl += sa_g.t_slice; dg_nt += sa_g.t_note;
    sa_g.t_line = sa_g.t_slice = sa_g.t_note = 0;
    dg_pos = (uint32_t)sa_g.bar << 8 | (uint32_t)(sa_g.tick & 255);   /* (Overfall FM) DIAG: where the worst half was */
    /* (Overfall FM) ARC's WASH (0.8.49: a reverb throw on the build's last bar) gone: it sent every track far away for a
     * bar, the fill drowned in it. A WASH held by hand (OCT-) as ever */
    sas_block(&sa_g, sa_lfo_off);                            /* the pump, the gate, the LFO's LEVEL */
    static uint32_t blk;                                     /* (Overfall FM, CPU) the rest once a half, not a block:
                                                              * DIAG on THE DEMO: SEQ 21-26 % of a half, its code from
                                                              * the flash cold each block; nothing in it moves faster */
    if ((blk++ & (HALF_FRAMES / CTL - 1u)) != 0u) goto clocks;
    sa_lfo_set();
    sa_side_set();                                           /* (Overfall FM) ARP and SFX: their level, tone, sends */
    for (int p = 0; p < 3; ++p) {                            /* (Overfall FM, CPU) BASS's and PAD's voices at half rate */
        int ro = sa_role(&sa_g.s, p);
        ofs_half[p] = (uint8_t)(ro == SA_RO_BASS || ro == SA_RO_PAD);
    }
    sa_px_apply();                                           /* (Overfall FM) SOUND's edits into the voices' patches */
    {   /* (Overfall FM) Siren Space: each part's place for this block (sa_space.c), moving with the bars */
        const sa_settings *ss = &sa_g.s;
        float bars = sa_bar_pos(&sa_g);                      /* (between ticks too: a fast turn smooth) */
        for (uint32_t p = 0; p < SA_PARTS; ++p)
            sa_space_prepare(p, (float)ss->sp[p].az * 5.0f, (float)ss->sp[p].dist * 0.01f, 0.0f /* (HEIGHT gone) */,
                             ss->sp[p].move, ss->sp[p].speed, (float)ss->sp[p].depth * 0.01f,
                             (float)(80 + ss->sp_amt) * 0.01f, bars);
        sa_space_speakers_set();                             /* (the virtual speakers: their places, set once) */
    }
clocks:
    if (!ext && sa_g.playing)
        for (; sent != sa_g.tick_n; ++sent) sa_clock_out(0xF8u);
    if (!ext && !sa_g.playing && was) sa_clock_out(0xFCu);
    was = sa_g.playing;
}

/* (0.8.38) FADE: the whole mix by the fade's gain, eased across the block */
static void sa_audio_post(int32_t *out, uint32_t n)
{
    static float gain = 1.0f;
    float to = sa_g.fade_gain;
    if (gain >= 0.9999f && to >= 0.9999f) {
        gain = 1.0f;
        return;
    }
    float step = n ? (to - gain) / (float)n : 0.0f;
    for (uint32_t i = 0; i < n; i++) {
        gain += step;
        int32_t q = (int32_t)(gain * 32768.0f);
        out[2u * i] = (int32_t)(((int64_t)out[2u * i] * q) >> 15);
        out[2u * i + 1u] = (int32_t)(((int64_t)out[2u * i + 1u] * q) >> 15);
    }
    gain = to;
}

/* ---- the flash: the preferences (the look, a count of the starts: each start's fresh groove) in Felucca's first
 * project object; the eight sets and LAST (the groove as it was last left, stopped), three to an object, in the other
 * three. Written only while stopped (the flash is
 * the code's: XIP, writing it while playing would stall the audio); read at any time (storage_hw.c reads in short
 * windows, the audio keeps up) ---- */
#define SA_PREF_MAGIC 0x31504153u                            /* "SAP1" */
#define SA_SET_MAGIC 0x34534153u                             /* "SAS4" (Overfall FM: MY CHORDS, a step's own chord: two sets an
                                                              * object; SAS1..SAS3 ones are not read) */
#define SA_REC_MAGIC 0x32524153u                             /* "SAR2": 0.2..0.5's groove, moved into set 1 once */
typedef struct { uint32_t magic, boots; uint8_t look, pad[3]; sv_song song; uint8_t midi_ch[4], midi_ok, snap, clock, play;
                 uint8_t midi_ch2[2], midi_in[6], demo, glue, prog, rec; sv_ml ml[ML_N]; } sa_prefs;   /* (song, then MIDI: appended, 0 in older ones; midi_ch2 ARP's and SFX's, midi_ok 3) */
#define SA_PREFS_OLD 12u                                     /* (0.7's: no song) */
typedef struct { uint32_t magic; uint16_t size, ver; sa_settings s; } sa_record;
#define SA_SET_PER 2u                                        /* sets to an object (Overfall FM 0.6: two, a set's room
                                                              * 1920; the sets in five objects, the last two where
                                                              * Felucca's user presets were: Overfall FM has none) */
#define SA_SET_STRIDE 1920u                                  /* the room a set has (sa_settings may grow into it) */
#define SA_SET_LEN (SA_SET_PER * SA_SET_STRIDE)
#define SA_SET_OBJ(k) (OBJ_PROJECT0 + 1u + (uint32_t)(k) / SA_SET_PER)
#define SA_SET_OFF(k) ((uint32_t)(k) % SA_SET_PER * SA_SET_STRIDE)
_Static_assert(sizeof(sa_record) <= SA_SET_STRIDE && SA_SET_LEN <= ST_PAYLOAD_MAX, "the sets' room in the flash");
_Static_assert(OBJ_PROJECT0 + 1u + (SV_SLOTS - 1u) / SA_SET_PER < OBJ_UPRESET0 + 2u, "the sets in their objects");
#define SA_LAST_MS 3000u                                     /* LAST: kept this long after the last change, stopped */
static uint32_t sa_last_sig;                                 /* the groove LAST holds (0: not written this start) */
static sa_prefs sa_pref;
static uint8_t sa_pref_look;                                 /* the look as last written */
/* (Overfall FM: the groove's copies here in the pool, not RAM; the build keeps 4 KB of RAM free) */
static sa_settings sa_next __attribute__((section(".pool")));   /* a groove armed for the bar line (a set, a fresh one) */
static sa_record sa_wait __attribute__((section(".pool")));  /* a set stored while playing, written once stopped */
/* (Overfall FM) PATTERNS: the eight sets are the groove's patterns, all of them here (the pool: not RAM), saved at once
 * by SAVE, playing or not; the flash gets them once stopped (sa_bank_dirty) */
static sa_settings sa_bank[SV_SETS] __attribute__((section(".pool")));
static uint8_t sa_bank_ok[SV_SETS];
static uint16_t sa_bank_dirty;
static int sa_wait_slot = -1;
static bool sa_wait_clear;
static sa_pool sa_pl;
static uint32_t sa_save_ms;
static bool sa_dirty;

#if FELUCCA_FLASH
/* st_buf as it is into copy `to` of obj, sequence seq (st_save_to's steps, without its reload of the current copy into
 * st_buf: the caller has read it and changed one set in it) */
static int sa_st_commit(uint32_t obj, uint32_t len, uint32_t to, uint32_t seq)
{
    uint32_t base = st_sector(obj, to), off;
    st_hdr_t h, chk;
    int rc;
    if ((rc = st_erase(base)) != 0)
        return rc;
    for (off = 0; off < len; off += 256u) {
        uint32_t n = len - off > 256u ? 256u : len - off;
        if ((rc = st_prog(base + ST_PAYLOAD_OFF + off, st_buf + off, n)) != 0)
            return rc;
    }
    h.magic = ST_MAGIC;
    h.type = (uint16_t)obj;
    h.slot = (uint16_t)to;
    h.seq = seq;
    h.len = len;
    h.crc = st_crc32(st_buf, len);
    h.rsv[0] = h.rsv[1] = 0xFFFFFFFFu;
    h.hcrc = st_crc32(&h, sizeof h - 4u);
    if ((rc = st_prog(base, &h, sizeof h)) != 0)
        return rc;
    if (st_head(obj, to, &chk) || memcmp(&chk, &h, sizeof h) || st_body(obj, to, &chk))
        return -7;
    return 0;
}
#endif

/* (Overfall FM) a groove loaded, checked: every field in its range, the tracks in their slots, the sounds the right
 * kind (sas_fix: sa_settings_fix, then the sounds); what is not, put right. The blob itself the storage checks (each
 * object a header and a body CRC-32, two copies: a bad one, the other) and sa_set_read its record (magic, size).
 * true: something had to be put right */
static uint16_t sa_repaired, sa_corrupt;                     /* (the patterns put right, the ones past it, at the last scan) */
enum { SA_RD_EMPTY, SA_RD_OK, SA_RD_OLD, SA_RD_CORRUPT };
static uint8_t sa_rd;                                        /* (what the last sa_set_read found) */
#if FELUCCA_FLASH
static bool sa_set_check(sa_settings *s)
{
    uint32_t was = st_crc32(s, sizeof *s);
    sas_fix(s);
    return st_crc32(s, sizeof *s) != was;
}
#endif

/* set k from the flash into *s (an older, shorter record: the new fields their defaults); false: empty */
static bool sa_set_read(int k, sa_settings *s)
{
#if FELUCCA_FLASH
    st_hdr_t h;
    uint32_t off = SA_SET_OFF(k), obj = SA_SET_OBJ(k);
    sa_record r;
    sa_rd = SA_RD_EMPTY;
    if (!flash_ok)
        return false;
    if (st_current(obj, &h) < 0) {                           /* (a header there but no body with its CRC: corrupt; none:
                                                              * never written) */
        if (st_head(obj, 0, &h) == 0 || st_head(obj, 1, &h) == 0) sa_rd = SA_RD_CORRUPT;
        return false;
    }
    if (h.len != SA_SET_LEN || h.len < off + 8u)             /* (another firmware's project there: empty to us) */
        return false;
    memcpy(&r, st_buf + off, 8u);
    if (r.magic == 0u)                                       /* (cleared) */
        return false;
    if (r.magic == 0x31534153u || r.magic == 0x32534153u) {  /* SAS1, SAS2: an older Overfall FM's */
        sa_rd = SA_RD_OLD;
        return false;
    }
    if (r.magic != SA_SET_MAGIC || r.size < 16u || r.size > SA_SET_STRIDE - 8u || h.len < off + 8u + r.size) {
        sa_rd = SA_RD_CORRUPT;                               /* (not to be put right: not read) */
        return false;
    }
    sa_rd = SA_RD_OK;
    sa_defaults(s);
    memcpy(s, st_buf + off + 8u, r.size < sizeof *s ? r.size : sizeof *s);
    if (sa_set_check(s) && (unsigned)k < 16u) sa_repaired |= (uint16_t)(1u << k);
    return true;
#else
    (void)k;
    (void)s;
    return false;
#endif
}

/* set k into the flash (s 0: cleared); stopped only */
static bool sa_set_write(int k, const sa_settings *s)
{
#if FELUCCA_FLASH
    st_hdr_t h;
    uint32_t obj = SA_SET_OBJ(k), off = SA_SET_OFF(k);
    int cur = flash_ok ? st_current(obj, &h) : -1;           /* (its payload, the other sets, now in st_buf) */
    if (!flash_ok)
        return false;
    if (cur < 0) {
        memset(st_buf, 0, SA_SET_LEN);
        h.seq = 0;
        cur = 1;                                             /* (the first write: copy A) */
    } else if (h.len != SA_SET_LEN) {                        /* another firmware's project there (Felucca's, Sill's
                                                              * slot): its sequence kept, so the sets win over it */
        memset(st_buf, 0, SA_SET_LEN);
    }
    memset(st_buf + off, 0, SA_SET_STRIDE);
    if (s) {
        sa_record r;
        r.magic = SA_SET_MAGIC;
        r.size = (uint16_t)sizeof r.s;
        r.ver = 1;
        r.s = *s;
        memcpy(st_buf + off, &r, sizeof r);
    }
    return sa_st_commit(obj, SA_SET_LEN, cur == 0 ? 1u : 0u, h.seq + 1u) == 0;
#else
    (void)k;
    (void)s;
    return false;
#endif
}

/* what set k holds, for SETS */
static void sa_set_info_of(int k, const sa_settings *s)
{
    sv_set_info *si = &sa_u.sets[k];
    memset(si, 0, sizeof *si);
    if (!s)
        return;
    si->used = 1;
    si->bpm = s->bpm;
    si->key = s->harm.key;
    si->scale = s->harm.scale;
    si->kit = s->kit;
    si->own_bpm = s->pad[0] & 1u;
    for (int l = 0; l < SA_LAYERS && si->nsyn < SA_SYNTHS; ++l)
        if (s->code[l].type == SA_T_SYNTH)
            si->snd[si->nsyn++] = s->code[l].sound;
}
static void sa_sets_scan(void)
{
    sa_repaired = sa_corrupt = 0;
    for (int k = 0; k < SV_SLOTS; ++k) {
        bool ok = sa_set_read(k, &sa_next);
        if (sa_rd == SA_RD_CORRUPT && (unsigned)k < 16u) sa_corrupt |= (uint16_t)(1u << k);
        if (k < SV_SETS) { sa_bank_ok[k] = ok; if (ok) sa_bank[k] = sa_next; }
        sa_set_info_of(k, ok ? &sa_next : 0);
    }
    if (sa_corrupt) {                                        /* (past putting right: said, the first of them) */
        int k = 0;
        while (!((sa_corrupt >> k) & 1u)) ++k;
        char t[28] = "PATTERN 0: FILE CORRUPT";
        t[8] = (char)('1' + (k > 8 ? 8 : k));
        sv_msg(&sa_u, t);
    } else if (sa_repaired) {                                /* (said once; the flash keeps them as they were till saved) */
        int n = 0;
        for (uint16_t m = sa_repaired; m; m &= (uint16_t)(m - 1u)) ++n;
        char t[24] = "PATTERNS REPAIRED: ";
        t[19] = (char)('0' + (n > 9 ? 9 : n));
        t[20] = 0;
        sv_msg(&sa_u, t);
    }
}
/* (Overfall FM) the patterns saved while playing, to the flash once stopped */
/* ---- (Overfall FM, as Overfall's MENU > SESSIONS) eight sessions in the flash the user samples had (0xA0000..0xCFFFF): a
 * session = the groove playing, the eight PATTERNS and the CHAIN's song. Two copies each (A, B, 12 KB apiece): a save writes
 * the older, its header last; the newer whole one (its CRC right) is the session, so a power cut loses nothing. Written
 * only while stopped (the flash is the code's), read at any time ---- */
#define SA_SS_BASE 0xA0000u
#define SA_SS_COPY 0x3000u                                   /* (three sectors) */
#define SA_SS_MAGIC 0x3153464Fu                              /* "OFS1" */
#define SA_SS_DATA 64u
/* (0.8.2) From 0.7 to 0.8.1 a session was longer than its copy's 12 KB: its last 44 bytes over the start of the next copy,
 * so a save could undo another session. Now ("OFS2") its zeros are packed and it never leaves its room. Its header stands
 * 64 bytes on: the start is left to the end of an older session just before it, put back after the erase */
#define SA_SS_MAGIC2 0x3253464Fu                             /* "OFS2" */
#define SA_SS_HDR2 64u
#define SA_SS_DATA2 128u
typedef struct { uint32_t magic, seq, len, crc; uint16_t ssz, nsets; uint8_t bpm, key, scale, style; uint32_t pad[8]; } sa_ss_hdr;
static uint32_t sa_ss_off(int k, int c) { return SA_SS_BASE + (uint32_t)(k * 2 + c) * SA_SS_COPY; }
static uint32_t sa_ss_len_of(uint32_t ssz) { return (uint32_t)(sizeof(sv_song) + SV_SETS + (SV_SETS + 1) * ssz); }
#define SA_SS_OLDSZ 1140u                                    /* (0.2 before SOUND's edits: the grooves without them, read) */
static bool sa_song_resume;                                  /* (Overfall FM) the CHAIN was on at power-off */
static uint8_t sa_demo_resume;                               /* (Overfall FM) THE DEMO was on at power-off: its part + 1 */
static void sa_demo_from(int k);
static uint8_t sa_demo_byte(void);
static int8_t sa_ss_copy[SV_SESS];                           /* the newer whole copy (-1: none) */
static uint32_t sa_ss_seq[SV_SESS];
/* (0.9) MINE (sa_ui.h sv_mine_t) in the flash: the object Felucca's FM6 patches were in, two copies, the old one whole
 * till the new one is (storage.c). Another's bytes there: none of ours */
#define SA_MINE_MAGIC 0x314E494Du                            /* "MIN1" */
#define SA_MINE_LEN ((uint32_t)(sizeof sv_mine_box - SV_MINE_NEW * sizeof(sv_mine_t)))   /* (the plain ones: not kept) */
_Static_assert(sizeof sv_mine_box <= ST_PAYLOAD_MAX, "MINE in its sector");
static void sa_mine_load(void)
{
    memset(&sv_mine_box, 0, sizeof sv_mine_box);
#if FELUCCA_FLASH
    if (flash_ok && (st_load(OBJ_UPFM6, &sv_mine_box, SA_MINE_LEN) != (int)SA_MINE_LEN || sv_mine_box.magic != SA_MINE_MAGIC ||
                     sv_mine_box.n != SV_MINE || sv_mine_box.size != sizeof(sv_mine_t)))
        memset(&sv_mine_box, 0, sizeof sv_mine_box);
#endif
    for (int i = 0; i < SV_MINE; ++i) {                      /* (what cannot be: gone) */
        sv_mine_t *m = &sv_mine[i];
        if (m->used != 1 || m->snd >= SAS_NSOUNDS || sas_of_engine(m->snd) < 0) { memset(m, 0, sizeof *m); continue; }
        for (int k = 0; k < 4; ++k) if (m->live[k] > 100) m->live[k] = 100;
        for (int k = 0; k < SV_MINE_NAME; ++k) if (m->name[k] && (m->name[k] < ' ' || m->name[k] > 'Z')) m->name[k] = '-';
        m->name[SV_MINE_NAME] = 0;
    }
    sv_mine_plain();
}
static bool sa_mine_save(void)
{
#if FELUCCA_FLASH
    sv_mine_box.magic = SA_MINE_MAGIC; sv_mine_box.n = SV_MINE; sv_mine_box.size = sizeof(sv_mine_t);
    return flash_ok && st_save(OBJ_UPFM6, &sv_mine_box, SA_MINE_LEN) == 0;
#else
    return false;
#endif
}
/* (0.9.1) SAVE stops the band and writes at once: the flash cannot be written while it plays, and one that waited for STOP was
 * lost at power-off */
void fx_clear(void);                                         /* (fx.c) */
static void sa_stop_to_save(void)
{
    if (!sa_g.playing) return;
    fm1_irq_off();
    sa_play(&sa_g, false);
    fm1_irq_on();
    fx_clear();
}
#if FELUCCA_FLASH
/* packed: a byte 1..127: as many bytes follow as they are; 128 + n: n + 1 zeros. off 0: only counted */
typedef struct { uint32_t off, n, crc; uint8_t lit[128]; uint8_t nl, bad; uint32_t z; } sa_ss_pk;
static void sa_ss_out(sa_ss_pk *w, const uint8_t *b, uint32_t n)
{
    if (w->off && !w->bad && st_prog(w->off + w->n, b, n)) w->bad = 1;
    w->crc = st_crc32_add(w->crc, b, n);
    w->n += n;
}
static void sa_ss_lit(sa_ss_pk *w)
{
    if (!w->nl) return;
    w->lit[0] = w->nl;
    sa_ss_out(w, w->lit, 1u + w->nl);
    w->nl = 0;
}
static void sa_ss_zeros(sa_ss_pk *w)                         /* (one or two in a row stay among the others) */
{
    if (w->z > 2u) {
        sa_ss_lit(w);
        while (w->z) {
            uint32_t n = w->z > 128u ? 128u : w->z;
            uint8_t b = (uint8_t)(127u + n);
            sa_ss_out(w, &b, 1);
            w->z -= n;
        }
        return;
    }
    for (; w->z; --w->z) {
        w->lit[1 + w->nl++] = 0;
        if (w->nl == 127) sa_ss_lit(w);
    }
}
static void sa_ss_put(sa_ss_pk *w, const void *p, uint32_t n)
{
    for (const uint8_t *b = p; n--; ++b) {
        if (!*b) { w->z++; continue; }
        sa_ss_zeros(w);
        w->lit[1 + w->nl++] = *b;
        if (w->nl == 127) sa_ss_lit(w);
    }
}
static void sa_ss_pack(sa_ss_pk *w, uint32_t off)            /* the session as it is now */
{
    memset(w, 0, sizeof *w);
    w->off = off;
    w->crc = 0xFFFFFFFFu;
    sa_ss_put(w, &sa_u.song, sizeof(sv_song));
    sa_ss_put(w, sa_bank_ok, SV_SETS);
    sa_ss_put(w, &sa_g.s, sizeof(sa_settings));
    sa_ss_put(w, sa_bank, SV_SETS * sizeof(sa_settings));
    sa_ss_zeros(w);
    sa_ss_lit(w);
}
typedef struct { uint32_t off, end; uint8_t w[64], n, i, run, zero, packed; } sa_ss_rd;
static bool sa_ss_byte(sa_ss_rd *r, uint8_t *b)
{
    if (r->i == r->n) {
        uint32_t n = r->end - r->off;
        if (!n) return false;
        if (n > sizeof r->w) n = sizeof r->w;
        if (st_read(r->off, r->w, n)) return false;
        r->off += n;
        r->n = (uint8_t)n;
        r->i = 0;
    }
    *b = r->w[r->i++];
    return true;
}
static bool sa_ss_get(sa_ss_rd *r, void *p, uint32_t n)
{
    for (uint8_t *b = p; n--; ++b) {
        if (r->packed && !r->run) {
            uint8_t t;
            if (!sa_ss_byte(r, &t) || !t) return false;
            r->zero = t > 127;
            r->run = (uint8_t)(r->zero ? t - 127 : t);
        }
        if (r->packed) r->run--;
        if (r->packed && r->zero) *b = 0;
        else if (!sa_ss_byte(r, b)) return false;
    }
    return true;
}
#endif
/* a copy: its header, then its CRC through a short window. 0: none; 2: whole; 1: from 0.7 to 0.8.1 and hurt, by the
 * save of the next one: its header, written last, says all of it was there, so only its end is gone (sa_ss_load) */
static uint32_t sa_ss_over(const sa_ss_hdr *h)               /* (how much of an old one stands past its copy's room) */
{
    return h->magic == SA_SS_MAGIC && h->len + SA_SS_DATA > SA_SS_COPY ? h->len + SA_SS_DATA - SA_SS_COPY : 0;
}
static int sa_ss_check(int k, int c, sa_ss_hdr *h)
{
#if FELUCCA_FLASH
    uint8_t w[256];
    uint32_t off = sa_ss_off(k, c), n, crc = 0xFFFFFFFFu, data = SA_SS_DATA2;
    if (!flash_ok || st_read(off + SA_SS_HDR2, h, sizeof *h)) return 0;
    if (h->magic == SA_SS_MAGIC2) {
        if (h->len > SA_SS_COPY - SA_SS_DATA2) return 0;
    } else {
        data = SA_SS_DATA;
        if (st_read(off, h, sizeof *h) || h->magic != SA_SS_MAGIC || h->len != sa_ss_len_of(h->ssz)) return 0;
    }
    if (h->ssz < SA_SS_OLDSZ || h->ssz > sizeof(sa_settings) || h->nsets != SV_SETS) return 0;
    for (uint32_t i = 0; i < h->len; i += n) {
        n = h->len - i > sizeof w ? (uint32_t)sizeof w : h->len - i;
        if (st_read(off + data + i, w, n)) return 0;
        crc = st_crc32_add(crc, w, n);
    }
    return ~crc == h->crc ? 2 : sa_ss_over(h) ? 1 : 0;
#else
    (void)k; (void)c; (void)h;
    return 0;
#endif
}
static void sa_ss_scan(void)
{
    for (int k = 0; k < SV_SESS; ++k) {
        sa_ss_hdr h[2];
        int ok[2] = {sa_ss_check(k, 0, &h[0]), sa_ss_check(k, 1, &h[1])};   /* (the newer, hurt too: little is gone) */
        int c = ok[0] && ok[1] ? (h[1].seq > h[0].seq ? 1 : 0) : ok[0] ? 0 : ok[1] ? 1 : -1;
        sv_ss_info *si = &sa_u.sess[k];
        memset(si, 0, sizeof *si);
        sa_ss_copy[k] = (int8_t)c;
        sa_ss_seq[k] = c < 0 ? 0 : h[c].seq;
        if (c < 0) continue;
        si->used = 1;
        si->bpm = h[c].bpm; si->key = h[c].key; si->scale = h[c].scale; si->style = h[c].style;
    }
}
static bool sa_ss_save(int k)                                /* (stopped) */
{
#if FELUCCA_FLASH
    if (k < 0 || k >= SV_SESS || !flash_ok) return false;
    int c = sa_ss_copy[k] == 0 ? 1 : 0;                      /* (the other copy than the whole one) */
    uint32_t off = sa_ss_off(k, c), tail = 0;
    static sa_ss_hdr h;
    static sa_ss_pk w;
    uint8_t end[SA_SS_HDR2];
    sa_ss_pack(&w, 0);                                       /* (counted first: too long, nothing touched) */
    if (w.n > SA_SS_COPY - SA_SS_DATA2) return false;
    int at = k * 2 + c - 1;                                  /* the copy before this one, 0.7's or 0.8's: its end is here */
    if (at >= 0 && sa_ss_check(at / 2, at & 1, &h) == 2 && sa_ss_over(&h)) {
        tail = sa_ss_over(&h);
        if (tail > sizeof end || st_read(off, end, tail)) return false;
    }
    for (uint32_t s = 0; s < SA_SS_COPY; s += 0x1000u) {
        if (st_erase(off + s)) return false;
        if (!s && tail && st_prog(off, end, tail)) return false;
    }
    sa_ss_pack(&w, off + SA_SS_DATA2);
    if (w.bad) return false;
    memset(&h, 0, sizeof h);
    h.magic = SA_SS_MAGIC2; h.seq = sa_ss_seq[k] + 1u; h.len = w.n; h.crc = ~w.crc;
    h.ssz = sizeof(sa_settings); h.nsets = SV_SETS;
    h.bpm = sa_g.s.bpm; h.key = sa_g.s.harm.key; h.scale = sa_g.s.harm.scale; h.style = sa_g.s.style;
    if (st_prog(off + SA_SS_HDR2, &h, sizeof h)) return false;   /* (the header last: until then the other copy counts) */
    sa_ss_scan();
    return sa_ss_copy[k] == c;
#else
    (void)k;
    return false;
#endif
}
static bool sa_ss_mended;                                    /* (the session loaded last had lost its end) */
static bool sa_ss_load(int k)                                /* (the band stopped first, as Overfall's) */
{
#if FELUCCA_FLASH
    sa_ss_hdr h;
    int ok = k < 0 || k >= SV_SESS || sa_ss_copy[k] < 0 ? 0 : sa_ss_check(k, sa_ss_copy[k], &h);
    sa_ss_mended = ok == 1;
    if (!ok) return false;
    uint32_t z = h.ssz;                                      /* (an older session's grooves shorter: each read as it was,
                                                              * what came after it its default) */
    static sa_ss_rd r;
    memset(&r, 0, sizeof r);
    r.packed = h.magic == SA_SS_MAGIC2;
    r.off = sa_ss_off(k, sa_ss_copy[k]) + (r.packed ? SA_SS_DATA2 : SA_SS_DATA);
    r.end = r.off + h.len;
    if (!sa_ss_get(&r, &sa_u.song, sizeof(sv_song)) || !sa_ss_get(&r, sa_bank_ok, SV_SETS)) return false;
    for (int j = -1; j < SV_SETS; ++j) {
        sa_settings *d = j < 0 ? &sa_next : &sa_bank[j];
        if (z < sizeof(sa_settings)) memset((uint8_t *)d + z, 0, sizeof(sa_settings) - z);
        if (!sa_ss_get(&r, d, z)) return false;
    }
    if (sa_ss_mended) memset((uint8_t *)&sa_bank[SV_SETS - 1] + z - sa_ss_over(&h), 0, sa_ss_over(&h));   /* (the end of
                                                              * pattern 8: SFX's SOUND edits, DRUM EDIT's, GLIDE: none) */
    for (int j = 0; j < SV_SETS; ++j) {
        if (sa_bank_ok[j]) sa_settings_fix(&sa_bank[j]);
        sa_bank_ok[j] = sa_bank_ok[j] ? 1 : 0;
        sa_set_info_of(j, sa_bank_ok[j] ? &sa_bank[j] : 0);
    }
    sa_settings_fix(&sa_next);
    sa_bank_dirty = (uint16_t)((1u << SV_SETS) - 1u);       /* (the patterns kept as this session's, over power-off) */
    return true;
#else
    (void)k;
    return false;
#endif
}

static void sa_bank_flush(void)
{
    for (int k = 0; k < SV_SETS && sa_bank_dirty; ++k) {
        if (!((sa_bank_dirty >> k) & 1u)) continue;
        sa_bank_dirty &= (uint16_t)~(1u << k);
        sa_u.sets[k].wait = 0;
        if (!sa_set_write(k, sa_bank_ok[k] ? &sa_bank[k] : 0)) sv_msg(&sa_u, "THE FLASH FAILED");
    }
}

/* (1.0.4) EVOLVE, kept over power-off: bit 7 kept at all (0: a pad byte before), EVOLVE in 2..3 (0..1: A/B's, gone) */
static uint8_t sa_play_bits(void)
{
    return (uint8_t)(0x80u | (sa_g.s.evolve & 3u) << 2);
}
static uint8_t sa_rec_byte(void) { return (uint8_t)(sa_g.rec_q | sa_g.rec_cnt << 2 | sa_g.rec_stop << 4 | sa_g.rec_add << 6); }
static void sa_prefs_save(void)
{
#if FELUCCA_FLASH
    sa_pref.magic = SA_PREF_MAGIC;
    sa_pref.look = sa_g.s.look;
    if (sa_u.g) {                                            /* (the screen up: its SONG and MIDI channels; at boot,
                                                              * before it, the ones kept stay) */
        sa_pref.song = sa_u.song;
        if (!sa_u.started) sa_pref.song.on = sa_song_resume;   /* (still on the start page: CONTINUE's CHAIN stays noted) */
        memcpy(sa_pref.midi_ch, sa_u.midi_ch, sizeof sa_pref.midi_ch);
        memcpy(sa_pref.midi_ch2, sa_u.midi_ch + 4, sizeof sa_pref.midi_ch2);
        memcpy(sa_pref.midi_in, sa_u.midi_in, sizeof sa_pref.midi_in);
        memcpy(sa_pref.ml, sa_u.ml, sizeof sa_pref.ml);      /* (MIDI LEARN) */
        sa_pref.snap = sa_g.snap;                            /* (0.8.37: was a pad byte, 0: OFF) */
        sa_pref.pad[0] = sa_u.loadm;                         /* (Overfall FM: the tracks' LOAD meters; 0: OFF) */
        sa_pref.pad[1] = (uint8_t)(sa_u.msg_s + 1u);         /* (MESSAGES' time + 1; 0: never set, 1.5 s) */
        sa_pref.demo = sa_u.started ? sa_demo_byte() : sa_demo_resume;   /* (Overfall FM: THE DEMO on, its part + 1; 0: off.
                                                              * Was in pad[2], CORE 1's: every start seemed THE DEMO's) */
        sa_pref.clock = sa_u.clock_ext;                      /* (1.0.2: was a pad byte, 0: INT) */
        sa_pref.play = sa_play_bits();                       /* (1.0.4: A/B and EVOLVE over power-off; was a pad) */
        sa_pref.rec = sa_rec_byte();                         /* (0.9: MENU > REC; 0: as it always was) */
        sa_pref.prog = sa_u.prog_tk;                         /* (PROG; 0, never set too: INSTR) */
        sa_pref.glue = (uint8_t)(sa_u.glue + 1u);            /* (GLUE + 1; 0: never set, SOFT) */
        sa_pref.midi_ok = 3;                                 /* (3: ARP's and SFX's too; 2: four channels; 0.8.6 .. 0.8.20 kept 1 with every channel OFF,
                                                              * saved at boot before the screen was up: not read) */
    }
    if (flash_ok && st_save(OBJ_PROJECT0, &sa_pref, sizeof sa_pref) == 0)
        sa_pref_look = sa_pref.look;
#endif
}
/* the preferences; once, 0.5's groove (the one record in the first project object) moved into set 1 */
static void sa_prefs_load(void)
{
#if FELUCCA_FLASH
    memset(&sa_pref, 0, sizeof sa_pref);
    if (!flash_ok)
        return;
    int n = st_load(OBJ_PROJECT0, &sa_wait, sizeof sa_wait);
    if (n >= (int)SA_PREFS_OLD && sa_wait.magic == SA_PREF_MAGIC) {
        memcpy(&sa_pref, &sa_wait, (uint32_t)n < sizeof sa_pref ? (uint32_t)n : sizeof sa_pref);
    } else if (n >= (int)(sizeof sa_wait - sizeof sa_wait.s) && sa_wait.magic == SA_REC_MAGIC &&
               !sa_set_read(0, &sa_next)) {
        uint32_t k = sa_wait.size < sizeof sa_next ? sa_wait.size : sizeof sa_next;
        sa_defaults(&sa_next);
        memcpy(&sa_next, &sa_wait.s, k);
        sa_set_check(&sa_next);
        sa_pref.look = sa_next.look;
        sa_set_write(0, &sa_next);
    }
    sa_pref_look = sa_pref.look;
#endif
}

/* SETS' action (REC there), in the main loop */
/* (0.8.42) a fresh groove keeps which layers are MANUAL (their lines are the new groove's, but nothing automatic on
 * them); (1.0.2) and how it plays by itself: A/B, EVOLVE, PHRASE, INTRO and ARC, set once, kept till turned off. A
 * loaded set has its own */
static void sa_keep_hand(sa_settings *n)
{
    for (int l = 0; l < SA_LAYERS; ++l) n->live[l].hand = sa_g.s.live[l].hand;
    n->evolve = sa_g.s.evolve;
    n->phrase = sa_g.s.phrase;
    n->intro = sa_g.s.intro;
    n->arc = sa_g.s.arc;
}
/* (Overfall FM) a song from a groove: INTRO VERSE CHORUS BREAK OUTRO into patterns 1..5 (each written by the composer,
 * a FEEL of its own) and the CHAIN through them, on (STEP BY STEP; a new style while the CHAIN plays) */
static void sa_song_sections(const sa_settings *base, uint32_t seed);
/* the CHAIN playing, its song written again in the new style (sa_next), the groove to go into the new version of the
 * section playing now */
static void sa_chain_restyle(void)
{
    static sa_settings base __attribute__((section(".pool")));
    base = sa_next;
    base.intro = 0;
    base.arc = 0;
    sa_song_sections(&base, sa_pref.boots * 104729u + fm1_ms * 17u + sa_u.frame);
    int st = sa_u.song_step >= 0 && sa_u.song_step < SV_STEPS ? sa_u.song_step : 0;
    int k = sa_u.song.set[st] >= 1 && sa_u.song.set[st] <= 5 ? sa_u.song.set[st] - 1 : 0;
    sa_next = sa_bank[k];
    sa_next.arc = sa_g.s.arc;
}
static void sa_song_sections(const sa_settings *base, uint32_t seed)
{
    /* the sections: INTRO VERSE CHORUS BREAK OUTRO into patterns 1..5, each a FEEL of its own over the style's */
    static const int8_t EN[5] = {-30, -10, 25, -40, -25}, DN[5] = {-30, -5, 15, -30, -30};
    uint32_t r = seed | 1u, intro_seed = 0;
    uint8_t tracks = sa_tracks_of(base);                 /* (the style's tracks; none: some picked) */
    if (!tracks) tracks = sa_tracks_pick(seed);
    int tk = sas_trk_of(SAS_STYLE[base->style % SAS_NSTYLES].name);
    bool hold = tk >= 0 && SAS_TRK[tk].hold;             /* (SCIFI: its drone under the INTRO and the BREAK too) */
    uint8_t chorus_prog = (uint8_t)((base->harm.prog + 3u) % SA_PROGS);
    /* the Trugschluss, one a song at most: 75 % the BREAK (before the last CHORUS), else 50 % the last CHORUS (before the
     * OUTRO); with CHORD or ARP to carry it */
    uint32_t h = (seed ^ seed >> 15) * 0x2C1B3C6Du;
    h ^= h >> 12;
    int trug = !(tracks & 0x14u) ? -1 : h % 100u < 75u ? 3 : (h >> 16) % 100u < 50u ? 2 : -1;
    for (int i = 0; i < 5; ++i) {
        sa_settings *sec = &sa_bank[i];
        *sec = *base;
        for (int p = 0; p < SA_PARTS; ++p) {
            sec->fl[p][SA_FL_ENERGY] = (int8_t)(EN[i] < -50 ? -50 : EN[i]);
            sec->fl[p][SA_FL_DENSITY] = DN[i];
        }
        if (i == 2) sec->harm.prog = chorus_prog;        /* (the chorus: chords of its own) */
        r = r * 1664525u + 1013904223u;
        if (i == 0) intro_seed = r;
        sa_compose_settings(sec, i == 4 ? intro_seed : r, tracks);   /* (the outro: the intro's parts again, as a close) */
        if (i == 0 || i == 4) { sec->live[SA_L_LEAD].mute = 1; sec->live[SA_L_BASS].mute = i == 0 && !hold; }
        if (i == 3) { sec->dmute = 1; if (!hold) sec->live[SA_L_BASS].mute = 1; }
        sec->pad[0] &= (uint8_t)~1u;                     /* (TEMPO SAME: the song's) */
        SA_TRUG_SET(sec, i == trug);
        sa_bank_ok[i] = 1;
        sa_bank_dirty |= (uint16_t)(1u << i);
        sa_set_info_of(i, sec);
    }
    /* the chain: INTRO 4, VERSE 8, CHORUS 8, VERSE 8, CHORUS 8, BREAK 4, CHORUS 8, OUTRO 4 (bars) */
    static const uint8_t CH[SV_STEPS] = {1, 2, 3, 2, 3, 4, 3, 5}, BR[SV_STEPS] = {0, 1, 1, 1, 1, 0, 1, 0};
    for (int k2 = 0; k2 < SV_STEPS; ++k2) { sa_u.song.set[k2] = CH[k2]; sa_u.song.bars[k2] = BR[k2]; }
    sa_u.song.on = 1;
}

static void sa_set_do(int act, int k)
{
    char m[32];
    if (act == SV_SA_UNDO) {                                 /* (Overfall FM) SCL held: the groove before your last change */
        if (!sv_un_take(&sa_u, &sa_next)) { sv_msg(&sa_u, "NOTHING TO UNDO"); return; }
        fm1_irq_off();
        sa_g.set_keep = false;
        sa_set_arm(&sa_g, &sa_next);
        sa_u.arm_chain = false;
        fm1_irq_on();
        sv_msg(&sa_u, sa_g.playing ? "UNDO: ON THE 1" : "UNDONE");   /* (not "changed": UNDO again goes forward) */
        sa_u.force = true;
        return;
    }
    if (act != SV_SA_STYLE && act != SV_SA_LIVE) k = k < 0 ? 0 : k >= SV_SLOTS ? SV_SLOTS - 1 : k;
    else k = 0;
    sv_cpy(m, "PATTERN ", sizeof m);
    m[8] = (char)('1' + k);
    m[9] = 0;
    if (k == SV_LAST) {
        if (act == SV_SA_STORE || act == SV_SA_CLEAR) { sv_msg(&sa_u, "LAST KEEPS ITSELF"); return; }
        sv_cpy(m, "LAST", sizeof m);
    }
    /* (Overfall FM) a new style while the CHAIN plays: the whole song written again in it (patterns 1..5 and the
     * CHAIN, as STEP BY STEP), the groove going into the new version of the section playing; else the CHAIN's next
     * pattern took the old song back in on its bar line (STYLE MIX went back). LIVE builds from nothing: CHAIN off */
    bool chain_new = sa_u.song.on && act == SV_SA_STYLE;
    bool chain_off = sa_u.song.on && act == SV_SA_LIVE;
    if (chain_off) sa_u.song.on = 0;
    switch (act) {
    case SV_SA_STYLE: {                                      /* a fresh groove in a STYLE, INTRO and ARC kept */
        int k = sa_u.req_slot;
        { uint32_t sd = sa_pref.boots * 7919u + fm1_ms * 31u + sa_u.frame;
          sas_style_apply(&sa_next, k, sd, &sa_pl, sa_tracks_pick(sd)); }
        sa_keep_hand(&sa_next);
        sa_next.intro = sa_g.s.intro;
        sa_next.arc = sa_g.s.arc;
        if (chain_new) sa_chain_restyle();
        fm1_irq_off();
        sa_g.set_keep = true;                                /* (1.0.3: kept as it comes in, not as asked) */
        sa_set_arm(&sa_g, &sa_next);
        sa_u.arm_chain = false;
        fm1_irq_on();
        sv_cpy(m, SAS_STYLE[k % SAS_NSTYLES].name, sizeof m);
        sv_cat(m, sa_g.playing ? ": ON THE 1" : " IN", sizeof m);
        break;
    }
    case SV_SA_LIVE: {                                       /* LIVE: a fresh groove in a STYLE, only its START in */
        int k = sa_u.req_slot, st = sa_u.live_start;
        { uint32_t sd = sa_pref.boots * 7919u + fm1_ms * 31u + sa_u.frame;
          sas_style_apply(&sa_next, k, sd, &sa_pl, sa_tracks_pick(sd)); }
        sa_next.intro = 0;                                   /* (built by hand, or by BUILD) */
        sa_next.arc = sa_g.s.arc;
        if (st == SA_START_PAD) {                            /* PAD: CHORD a soft pad, its filter low */
            sa_code *c = &sa_next.code[SA_L_CHORD];
            int pad = sas_find("SOFT PAD");
            if (sas_of(c->sound)->role != SAS_R_PAD && pad >= 0) c->sound = (uint16_t)pad;
            sa_next.live[SA_L_CHORD].cut = 45;
            sas_fix(&sa_next);
        }
        sa_keep_hand(&sa_next);
        sa_next.intro = 0;                                   /* (LIVE: no INTRO, whatever was kept) */
        fm1_irq_off();
        sa_g.build_cue = (uint8_t)st;
        sa_g.set_keep = true;
        sa_set_arm(&sa_g, &sa_next);
        sa_u.arm_chain = false;
        fm1_irq_on();
        sv_cpy(m, "LIVE: ", sizeof m);
        sv_cat(m, SAS_STYLE[k % SAS_NSTYLES].name, sizeof m);
        sv_cat(m, sa_g.playing ? ", ON THE 1" : ", PLAY", sizeof m);
        break;
    }
    case SV_SA_LOAD:
        if (k < SV_SETS) {                            /* (Overfall FM) a pattern: from the bank */
            if (!sa_bank_ok[k]) { sv_msg(&sa_u, "THAT PATTERN IS EMPTY"); return; }
            sa_next = sa_bank[k];
            if (!(sa_next.pad[0] & 1u)) sa_next.bpm = sa_g.s.bpm;   /* TEMPO SAME: the tempo as it is */
            sa_next.palette = sa_g.s.palette;               /* (the screen's colour is not the pattern's) */
            sa_next.look = sa_g.s.look;
        } else if (!sa_set_read(k, &sa_next)) {
            sv_msg(&sa_u, sa_rd == SA_RD_CORRUPT ? "FILE CORRUPT" : sa_rd == SA_RD_OLD ? "OLD FORMAT: NOT READ"
                                                                                       : "THAT SET IS EMPTY");
            return;
        }
        fm1_irq_off();
        sa_g.set_keep = false;                               /* (a pattern: its own) */
        sa_set_arm(&sa_g, &sa_next);
        sa_u.arm_chain = false;
        fm1_irq_on();
        sv_cat(m, sa_g.playing ? ": ON THE 1" : " IN", sizeof m);
        if (sa_u.resume_chain) {                             /* (Overfall FM) CONTINUE LAST GROOVE: the CHAIN on again
                                                              * if it was at power-off, from its first step */
            sa_u.resume_chain = 0;
            if (sa_song_resume) { sa_u.song.on = 1; sa_song_resume = false; }
            else if (sa_demo_resume > 0) sa_demo_from(sa_demo_resume - 1);   /* (Overfall FM) THE DEMO on again, from
                                                              * the part it was in (LAST: that part's groove) */
            sa_demo_resume = 0;
        }
        break;
    case SV_SA_STORE:
    case SV_SA_CLEAR:                                        /* (Overfall FM) into the bank at once; the flash: now
                                                              * when stopped, else once stopped */
        if (act == SV_SA_STORE) {
            uint8_t own = sa_bank_ok[k] ? (uint8_t)(sa_bank[k].pad[0] & 1u) : 0u;
            fm1_irq_off();
            sa_bank[k] = sa_g.s;
            fm1_irq_on();
            sa_bank[k].pad[0] = (uint8_t)((sa_bank[k].pad[0] & ~1u) | own);   /* (its TEMPO as it was) */
            sa_bank_ok[k] = 1;
        } else {
            sa_bank_ok[k] = 0;
        }
        sa_bank_dirty |= (uint16_t)(1u << k);
        sa_set_info_of(k, sa_bank_ok[k] ? &sa_bank[k] : 0);
        if (sa_g.playing) {
            sa_u.sets[k].wait = (uint8_t)(act == SV_SA_CLEAR ? 2 : 1);
            sv_cat(m, act == SV_SA_CLEAR ? " CLEARED" : " SAVED", sizeof m);
        } else {
            sa_bank_flush();
            sv_cat(m, act == SV_SA_CLEAR ? " CLEARED" : " SAVED", sizeof m);
        }
        break;
    case SV_SA_SONG:                                         /* (Overfall FM) STEP BY STEP: a song, intro to outro */
    case SV_SA_EMPTY:                                        /* (Overfall FM) NEW EMPTY GROOVE: every track empty */
    case SV_SA_COMPOSE: {                                    /* (Overfall FM) COMPOSE: a groove written, growing, evolving */
        static sa_settings base __attribute__((section(".pool")));
        uint32_t seed = sa_pref.boots * 7919u + fm1_ms * 31u + sa_u.frame;
        /* (the tracks: a SONG the wizard's three and the drums, now and then ARP or SFX too; COMPOSE some; EMPTY none) */
        sas_style_apply(&base, sa_u.wz_style, seed, &sa_pl,
                        act == SV_SA_EMPTY ? 0 : act == SV_SA_SONG ? (uint8_t)(0x0Fu | (sa_tracks_pick(seed) & 0x30u))
                                                                   : sa_tracks_pick(seed));
        base.harm.key = (uint8_t)(sa_u.wz_key % 12);
        base.harm.scale = (uint8_t)(sa_u.wz_scale % SA_SCALES);   /* (Overfall FM) STEP BY STEP's steps */
        base.harm.prog = (uint8_t)sa_u.wz_prog;
        if (sa_u.wz_prog >= SA_PROGS) {                      /* (0.9.3) MY CHORDS: the groove's, in the new key */
            const sa_harm *h = &sa_g.s.harm;
            base.harm.prog = SA_PROG_MY;
            base.harm.myn = h->myn;
            for (int i = 0; i < 8; ++i)
                base.harm.my[i] = (uint8_t)((h->my[i] & 0xF0u) | ((h->my[i] & 15u) + 12u + base.harm.key - h->key % 12u) % 12u);
        }
        base.ch_grow = 0;
        if (act == SV_SA_EMPTY) { base.harm.prog = 0; base.ch_grow = 1; }   /* (Overfall FM) a new empty groove: CHORDS OFF,
                                                              * until you or EVOLVE MORE bring some */
        if (sa_u.wz_ds || sa_u.wz_bs)                        /* (Overfall's BEAT and BASS LINE, the wizard's) */
            SA_BEAT_SET(&base, sa_u.wz_ds ? sa_u.wz_ds : (int)SA_BEAT_OF(&base), sa_u.wz_bs ? sa_u.wz_bs : (int)SA_BASS_OF(&base));
        if (act != SV_SA_EMPTY) {                            /* its TRACKS: the sounds and the kit */
            static const uint8_t SL[3] = {SA_L_BASS, SA_L_CHORD, SA_L_LEAD};
            for (int i = 0; i < 3; ++i)
                if (sa_u.wz_snd[i] >= 0 && sa_u.wz_snd[i] < SAS_NSOUNDS) {
                    base.code[SL[i]].type = SA_T_SYNTH;
                    base.code[SL[i]].sound = (uint16_t)sa_u.wz_snd[i];
                }
            base.kit = (uint8_t)(sa_u.wz_kit % SA_KITS);
            sas_fix(&base);
        }
        base.bpm = (uint8_t)sa_u.wz_bpm;
        base.meter = (uint8_t)(sa_u.wz_meter % SA_METERS);
        base.intro = 0;
        base.arc = 0;
        base.palette = sa_g.s.palette;
        base.look = sa_g.s.look;
        if (act == SV_SA_COMPOSE) {                          /* as Overfall's COMPOSE A GROOVE: its tracks written, an
                                                              * ARC from an intro (32 bars), EVOLVE on */
            sa_compose_settings(&base, seed, sa_tracks_of(&base));
            base.arc = 2;
            base.evolve = 1;
            fm1_irq_off();
            sa_g.set_keep = false;
            sa_set_arm(&sa_g, &base);
            sa_u.arm_chain = false;
            fm1_irq_on();
            sa_u.song.on = 0;
            sv_cpy(m, "COMPOSED: IT GROWS, EVOLVES", sizeof m);
            break;
        }
        if (act == SV_SA_EMPTY) {                            /* every track empty: added one by one */
            for (int l = 0; l < SA_LAYERS; ++l) {
                sa_code *c = &base.code[l];
                if (c->type == SA_T_SYNTH) { c->pat = SA_PAT_OFF; c->own = 0; }
                else if (c->type == SA_T_DRUM) c->type = SA_T_NONE;
            }
            sas_fix(&base);
            fm1_irq_off();
            sa_g.set_keep = false;
            sa_set_arm(&sa_g, &base);
            sa_u.arm_chain = false;
            fm1_irq_on();
            sa_u.song.on = 0;
            sv_cpy(m, "EMPTY: TRACK BY TRACK", sizeof m);
            break;
        }
        sa_song_sections(&base, seed);
        fm1_irq_off();
        sa_g.s.bpm = base.bpm;                               /* (the song's tempo, which every section keeps) */
        sa_g.set_keep = false;
        sa_set_arm(&sa_g, &sa_bank[0]);
        sa_u.arm_chain = false;
        fm1_irq_on();                                    /* (saved once it is quiet: the main loop) */
        sv_cpy(m, "A SONG: PATTERNS 1-5, CHAIN ON", sizeof m);
        break;
    }
    case SV_SA_SSAVE: {                                      /* (Overfall FM) MENU > SESSIONS: SAVE, at once */
        int ss = k % SV_SESS;
        char a[4];
        sa_stop_to_save();
        sv_cpy(m, "SESSION ", sizeof m);
        sv_fmt_int(a, ss + 1);
        sv_cat(m, a, sizeof m);
        sa_bank_flush();
        sv_cat(m, sa_ss_save(ss) ? " SAVED" : ": THE FLASH FAILED", sizeof m);
        break;
    }
    case SV_SA_SLOAD: {                                      /* .. LOAD: the band stopped, the session in, from the 1 */
        int ss = k % SV_SESS;
        char a[4];
        if (!sa_u.sess[ss].used) { sv_msg(&sa_u, "THAT SESSION IS EMPTY"); return; }
        fm1_irq_off();
        sa_play(&sa_g, false);
        fm1_irq_on();
        sv_cpy(m, "SESSION ", sizeof m);
        sv_fmt_int(a, ss + 1);
        sv_cat(m, a, sizeof m);
        if (!sa_ss_load(ss)) { sv_cat(m, " DID NOT LOAD", sizeof m); break; }
        fm1_irq_off();
        sa_g.set_keep = false;
        sa_set_arm(&sa_g, &sa_next);
        sa_u.arm_chain = false;
        fm1_irq_on();
        sa_bank_flush();
        sv_cat(m, sa_ss_mended ? " MENDED: PLAY" : " IN: PLAY", sizeof m);
        break;
    }
    case SV_SA_TEMPO:                                        /* (Overfall FM) the pattern's TEMPO: its own or SAME */
        if (!sa_bank_ok[k]) { sv_msg(&sa_u, "THAT PATTERN IS EMPTY"); return; }
        sa_bank[k].pad[0] ^= 1u;
        sa_bank[k].bpm = (sa_bank[k].pad[0] & 1u) ? sa_g.s.bpm : sa_bank[k].bpm;   /* (its own: the tempo now) */
        sa_bank_dirty |= (uint16_t)(1u << k);
        sa_set_info_of(k, &sa_bank[k]);                  /* (saved once it is quiet: the main loop) */
        sv_cat(m, (sa_bank[k].pad[0] & 1u) ? ": ITS OWN TEMPO" : ": TEMPO SAME", sizeof m);
        break;
    default:
        return;
    }
    if (chain_off) sv_cat(m, ", CHAIN OFF", sizeof m);
    if (chain_new) sv_cat(m, ", NEW SONG", sizeof m);
    sv_msg(&sa_u, m);
}

/* ---- the sounds into the tracks (main loop) ---------------------------------------------------------------------- */
static void sa_apply_own(int16_t *p, const preset_t *pr)
{
    static const uint8_t FX_DEF[4] = {0, 24, 28, 36};
    for (int i = 0; i < 8; i++)
        p[P_E0 + i] = pr->e[i];
    p[P_ATK] = pr->env[0];
    p[P_DEC] = pr->env[1];
    p[P_SUS] = pr->env[2];
    p[P_REL] = pr->env[3];
    p[P_ED_FLT] = pr->fenv;
    p[P_VOICE] = pr->mono ? V_LEGATO : V_POLY;
    for (int i = 0; i < 4; i++)
        p[P_DIST + i] = (int16_t)(pr->fx[i] ? pr->fx[i] - 1 : FX_DEF[i]);
}
/* a synth part's sound: the engine, its preset, Overfall FM's own over it; what CUTOFF, ENV and DRIVE move from */
static void sa_load_synth(uint32_t part, int sound)
{
    const sas_sound *snd = sas_of(sound);
    {   /* (Overfall FM) the load model: this part's engine */
        int e = sas_of_engine(sound);
        if (part < NPART) { lm_eng[part] = (uint8_t)(e >= 0 && e < LM_DR ? e : LM_AN); lm_vr[part] = sas_cost(sound); }
    }
    set_engine_of(&trk[part], snd->engine);
    apply_preset_to(&trk[part], snd->preset);
    fm1_irq_off();
    if (snd->engine == SAS_OF)                               /* (Overfall FM) OVERFALL: which of Overfall's sounds */
        trk[part].p[P_E0] = (int16_t)snd->ofs;
    if (snd->own)
        sa_apply_own(trk[part].p, snd->own);
    if (snd->engine == SAS_ANALOG) {                         /* (0.7.1) the engine presets detuned 20..30 cents beat
                                                              * sourly in a chord: down to 12 (DTN, E1) */
        static const char *const TAME[] = {"RAVE", "STRINGS", "SOFT PAD"};
        for (unsigned k = 0; k < sizeof TAME / sizeof TAME[0]; ++k)
            if (sound == sas_find(TAME[k])) trk[part].p[P_E0 + 1] = 12;
    }
    int vib = snd->vib;                                      /* (0.8.23) a lead's vibrato: in after a third of a second */
    static const char *const VIB1[] = {"FLUTE", "WHISTLE", "AIR LEAD", "VOX LEAD"};
    for (unsigned k = 0; !vib && k < sizeof VIB1 / sizeof VIB1[0]; ++k)
        if (sound == sas_find(VIB1[k])) vib = 1;
    if (vib) {
        trk[part].p[P_LRATE] = 89;                           /* 5.4 Hz */
        trk[part].p[P_LWAVE] = 0;                            /* SIN */
        trk[part].p[P_LFADE] = 80;
        trk[part].p[P_LD_PIT] = (int16_t)vib;
    }
    if (snd->mo) {                                           /* (0.8.24) a RAVE sound's movement */
        const sas_motion *m = snd->mo;
        trk[part].p[P_ED_PIT] = m->epit;
        trk[part].p[P_ED_SHP] = m->eshp;
        trk[part].p[P_LSYNC] = m->lsync;
        trk[part].p[P_LWAVE] = m->lwave;
        trk[part].p[P_LD_FLT] = m->lflt;
        trk[part].p[P_LD_SHP] = m->lshp;
        trk[part].p[P_LD_AMP] = m->lamp;
        trk[part].p[P_LPHASE] = m->lamp ? 64 : 0;            /* (a gate starts open: the note's start heard) */
    }
    sa_base[part].bright = snd->bright >= 0 ? trk[part].p[P_E0 + snd->bright] : 0;
    sa_base[part].fenv = trk[part].p[P_ED_FLT];
    sa_base[part].dist = snd->dist >= 0 ? snd->dist : trk[part].p[P_DIST];
    fm1_irq_on();
}

static void sa_lanes(const sa_settings *s, drum_lane_ov_t *out, int8_t *k0)
{
    /* each drum row's variation onto its channel(s) of the drum engine (eng_drum.c drum_lane_ov) */
    static const drum_lane_ov_t VAR[SA_DVARS] = {{0, 0, 0, 0}, {0, 0, 10, -28}, {0, 0, -8, 30}, {0, 3, 6, -6},
                                                  {0, -3, -6, 6}, {2, 0, 0, 0}, {3, 0, 0, 0}, {7, 0, 0, 0}};
    static const uint8_t LANE[SA_DROWS] = {0, 1, 2, 3, 5, 6, 7};    /* (HATS: the open hat's channel 4 too) */
    /* CLAP: hands, short and dry with a little room, never the 10's long noise tail: each one from the short
     * claps (80 55 77 66), the hiss down (kit: 2 the 80, 4 the 66, 5 the 55, 6 the 77, 7 DEEP) */
    static const drum_lane_ov_t CLAP[SA_DVARS] = {{2, 0, -6, -10}, {5, 0, -8, -30}, {6, 0, -10, 0}, {4, 3, 0, -12},
                                                   {2, -3, -10, -6}, {2, 0, 0, 0}, {6, 0, 0, 0}, {7, 0, 0, 0}};
    /* PERC: the engine's own percussion on its channel (Overfall FM's notes 82..87: eng_drum.c SA_PERC), never a
     * model kit's; a variation tunes, colours and lengthens it */
    static const drum_lane_ov_t PERC[SA_DVARS] = {{0, 0, 0, 0}, {0, 0, 4, -30}, {0, 0, -6, 30}, {0, 4, 8, -6},
                                                   {0, -4, -6, 6}, {0, 0, -24, 0}, {0, 2, 22, -8}, {0, -7, -12, 12}};
    for (int r = 0; r < SA_DROWS; ++r) {
        const sa_code *c = &s->code[SA_L_DRUM0 + r];
        int vv = c->type == SA_T_DRUM ? c->amode % SA_DVARS : 0;
        drum_lane_ov_t ov = r == SA_DR_CLAP ? CLAP[vv] : r == SA_DR_PERC ? PERC[vv] : VAR[vv];
        ov.semi = (int8_t)sv_clampi(ov.semi + sa_dk(s, r, 0), -24, 24);   /* (Overfall FM) DRUM EDIT's KIT: the drum's own */
        ov.tone = (int8_t)sv_clampi(ov.tone + sa_dk(s, r, 1) * 6, -64, 64);
        ov.decay = (int8_t)sv_clampi(ov.decay + sa_dk(s, r, 2) * 6, -64, 64);
        if (r == SA_DR_KICK && SA_KIT_INKEY(s->kit)) {   /* the kick on the chord's root (sa_sound, each
                                                          * kick); till the first, the key's */
            *k0 = ov.semi;
            ov.semi = (int8_t)sv_clampi(ov.semi + sa_kick_off(sa_g.playing ? sa_g.chord_pc[0] : s->harm.key),
                                        -12, 12);
        }
        if (r == SA_DR_KICK && s->kit == SA_KIT_RUMBLE) {   /* RUMBLE: the tail long and dark */
            ov.decay = (int8_t)sv_clampi(ov.decay + 40, -64, 64);
            ov.tone = (int8_t)sv_clampi(ov.tone - 16, -64, 64);
        }
        out[LANE[r]] = ov;
        if (r == SA_DR_HATS) out[4] = ov;
    }
}

static sa_settings sa_swept;   /* (SWEEP held: the settings with the filter closing; sa_nx_make's scratch too: both the
                                * main loop's, one after the other) */
static void sa_sweep_into(sa_settings *x, int sw)        /* SWEEP held: the filter closing */
{
    x->filter = (uint8_t)(x->filter * (100 - sw * 2 * 85 / 100) / 100);
    if (x->mreso < 20 + sw * 2 * 50 / 100)                   /* (and resonant as it closes: up to 70) */
        x->mreso = (uint8_t)(20 + sw * 2 * 50 / 100);
}

static void sa_apply(void)
{
    if (sa_bench) return;                                    /* (Overfall FM) DIAG's BENCH: its own sounds on */
    const sa_settings *s = &sa_g.s;
    int sw = (int)(sa_g.sweep * 50.0f);                      /* (in 2 % steps: the parts set again as it moves) */
    if (sw > 0) {
        sa_swept = sa_g.s;
        sa_sweep_into(&sa_swept, sw);
        s = &sa_swept;
    }
    if (!sa_drums_ready) {
        set_engine_of(&trk[SA_PART_DRUMS], SAS_DRUM);
        apply_preset_to(&trk[SA_PART_DRUMS], 0u);
        sa_drums_ready = 1;
        sa_applied_sig = 0;
    }
    for (int l = 0; l < SA_LAYERS; ++l) {                    /* a synth layer's sound changed (a drop): load it */
        const sa_code *c = &s->code[l];
        if (c->type == SA_T_SYNTH && SA_IS_SIDE(c->part) && sa_loaded[c->part] != c->sound) {
            const sas_sound *snd = sas_of(c->sound);   /* (Overfall FM) ARP, SFX: Overfall's sounds only */
            if (snd->engine == SAS_OF) OFS_FAR(ofs_side_sound)(c->part - SA_PART_ARP, snd->ofs);
            {
                int e = sas_of_engine(c->sound);          /* (the load model: its engine) */
                lm_eng[c->part] = (uint8_t)(e >= 0 && e < LM_DR ? e : LM_AN);
                lm_vr[c->part] = sas_cost(c->sound);
            }
            sa_loaded[c->part] = c->sound;
        } else if (c->type == SA_T_SYNTH && c->part < 3 && sa_loaded[c->part] != c->sound) {
            sa_load_synth(c->part, c->sound);
            sa_loaded[c->part] = c->sound;
            sa_applied_sig = 0;
        }
    }
    uint32_t sig = sv_hashb(2166136261u, s, sizeof *s);
    sig = sv_hashb(sig, sa_g.az_now, sizeof sa_g.az_now);
    sig = sv_hashb(sig, &sw, sizeof sw);
    sig = sv_hashb(sig, sa_g.el_now, sizeof sa_g.el_now);
    for (int p = 0; p < SA_SYNTHS; ++p) sig = sv_hashb(sig, &sa_loaded[p], sizeof sa_loaded[p]);
    if (sig != sa_applied_sig || !sig) {
        /* (Overfall FM) each part with the interrupts off on its own, not all at once: a new pattern's whole apply held
         * the audio's interrupt off long enough, its flash code cold, to make a half late (a crack at the pattern's 1) */
        for (int l = 0; l < SA_LAYERS; ++l) {
            const sa_code *c = &s->code[l];
            if (c->type == SA_T_SYNTH && c->part < 3 && sa_loaded[c->part] == c->sound)
            {
                sa_3d now = s->d3[c->part];                  /* (3D where it is now: moving with ORBIT RANDOM FLY) */
                now.az = sa_g.az_now[c->part];
                now.el = sa_g.el_now[c->part];
                now.on = SA_3D_OFF;                          /* (Overfall FM: Siren Space places it, not PAN 3D) */
                fm1_irq_off();
                sas_synth(&trk[c->part], sas_of(c->sound), &sa_base[c->part], &s->live[l], s, &now, c->part);
                fm1_irq_on();
            }
        }
        fm1_irq_off();
        sa_lanes(s, drum_lane_ov[SA_PART_DRUMS], &sa_kick_semi0);
        for (int p = 0; p < SA_SYNTHS; ++p)          /* (Overfall FM) TRANSPOSE moved: the part's notes off, then on anew */
            if (SA_IS_SYN(p) && sa_trans_now[p] != s->trans[p]) {
                if (p < 3) trk_all_off(&trk[p]);
                else OFS_FAR(ofs_side_all_off)(p - SA_PART_ARP);
                sa_trans_now[p] = s->trans[p];
            }
        sas_drums(&trk[SA_PART_DRUMS], s, true);
        ofd_kit = SA_KIT_OF(s->kit) ? (uint8_t)(s->kit - SA_KIT_OF0 + 1) : 0u;   /* Overfall's kits (sa_ofdrum.c) */
        sas_song(s);
        fm1_irq_on();
        sa_applied_sig = sig ? sig : 1u;
    }
    if (s->palette != settings.palette % NPALETTES) {        /* (the menu's colour, kept as Felucca keeps its own) */
        settings.palette = s->palette;
        settings_save();
    }
}

/* ---- (Overfall FM) the next pattern's settings, a bar ahead: a back buffer. While the bar before plays, the main loop
 * works out what sa_apply would set for the pattern armed (each part's values that change, the drum lanes, the room,
 * the kit); the audio puts them in at the bar line itself (set_now -> sa_nx_swap), before the new pattern's first
 * notes, so all of it starts at once and sa_apply after it finds them there (nothing jumps a few ms into the pattern).
 * Made again when anything it comes from changes in that bar (a knob, a place moving, another arming); a sound to
 * load, TRANSPOSE and KIT TONE stay sa_apply's. Not ready at the bar line (being made): sa_apply as before ---- */
#define SA_NX_MAX 96u
typedef struct { uint8_t part, idx; int16_t v; } sa_nx_one;
static struct {
    volatile uint8_t ready;
    uint8_t gen, n, kit;
    int8_t k0;
    int16_t rsize, rdamp, bpm;
    uint32_t sig;
    drum_lane_ov_t lanes[DV_NLANE];
    sa_nx_one one[SA_NX_MAX];
} sa_nx;
static track_t sa_nx_t __attribute__((section(".pool")));

static void sa_nx_diff(int part)                         /* the values the next pattern changes on a part */
{
    for (int i = 0; i < P_COUNT; ++i)
        if (sa_nx_t.p[i] != trk[part].p[i] && sa_nx.n < SA_NX_MAX)
            sa_nx.one[sa_nx.n++] = (sa_nx_one){(uint8_t)part, (uint8_t)i, sa_nx_t.p[i]};
}

static void sa_nx_make(void)
{
    const sa_settings *n = sa_g.set_next;
    if (!n || !sa_g.playing) {
        sa_nx.ready = 0;
        return;
    }
    int sw = (int)(sa_g.sweep * 50.0f);
    uint32_t sig = sv_hashb(2166136261u, n, sizeof *n);
    sig = sv_hashb(sig, sa_g.az_now, sizeof sa_g.az_now);
    sig = sv_hashb(sig, sa_g.el_now, sizeof sa_g.el_now);
    sig = sv_hashb(sig, &sw, sizeof sw);
    sig = sv_hashb(sig, sa_loaded, sizeof sa_loaded);
    sig = sv_hashb(sig, &sa_g.set_gen, 1) | 1u;
    if (sa_nx.ready && sa_nx.sig == sig) return;
    sa_nx.ready = 0;                                         /* (the audio leaves it while it is made) */
    __asm__ volatile("" ::: "memory");
    sa_nx.gen = sa_g.set_gen;
    sa_swept = *n;
    sa_settings_fix(&sa_swept);
    if (sw > 0) sa_sweep_into(&sa_swept, sw);
    const sa_settings *s = &sa_swept;
    sa_nx.n = 0;
    for (int l = 0; l < SA_LAYERS; ++l) {
        const sa_code *c = &s->code[l];
        if (c->type == SA_T_SYNTH && c->part < 3 && sa_loaded[c->part] == c->sound) {
            sa_3d now = s->d3[c->part];
            now.az = sa_g.az_now[c->part];
            now.el = sa_g.el_now[c->part];
            now.on = SA_3D_OFF;
            for (int i = 0; i < P_COUNT; ++i) sa_nx_t.p[i] = trk[c->part].p[i];
            sas_synth(&sa_nx_t, sas_of(c->sound), &sa_base[c->part], &s->live[l], s, &now, c->part);
            sa_nx_diff(c->part);
        }
    }
    for (int i = 0; i < P_COUNT; ++i) sa_nx_t.p[i] = trk[SA_PART_DRUMS].p[i];
    sas_drums(&sa_nx_t, s, false);
    sa_nx_diff(SA_PART_DRUMS);
    sa_lanes(s, sa_nx.lanes, &sa_nx.k0);
    sa_nx.kit = SA_KIT_OF(s->kit) ? (uint8_t)(s->kit - SA_KIT_OF0 + 1) : 0u;
    sa_nx.bpm = s->bpm;                                      /* (as sas_song) */
    sa_nx.rsize = (int16_t)sas_clamp(92 + s->room_size, 0, 127);
    sa_nx.rdamp = (int16_t)sas_clamp(42 - s->room_tone, 0, 127);
    sa_nx.sig = sig;
    __asm__ volatile("" ::: "memory");
    sa_nx.ready = 1;
}

static const int16_t *sa_wt_frame(int t, int f) { return OFS_WT[t & 7][f & 7][0]; }   /* (SOUND EDIT's drawing) */

static void sa_nx_swap(void *ctx)                        /* the audio, at the bar line (set_now) */
{
    (void)ctx;
    if (sa_nx.ready && sa_nx.gen == sa_g.set_gen) {
        for (uint32_t i = 0; i < sa_nx.n; ++i) trk[sa_nx.one[i].part].p[sa_nx.one[i].idx] = sa_nx.one[i].v;
        for (uint32_t i = 0; i < DV_NLANE; ++i) drum_lane_ov[SA_PART_DRUMS][i] = sa_nx.lanes[i];
        sa_kick_semi0 = sa_nx.k0;
        ofd_kit = sa_nx.kit;
        song.g[G_BPM] = sa_nx.bpm;
        song.g[G_RSIZE] = sa_nx.rsize;
        song.g[G_RDAMP] = sa_nx.rdamp;
    }
    sa_nx.ready = 0;
}

/* ---- (Overfall FM) DIAG's BENCH: fixed cases, each measured on its own, the same on every FM-1 (and the emulator):
 * nothing; one and four notes of each engine (ANALOG FM PHYSICAL WAVETABLE TAPE) on CHORDS; the drums hitting; twelve
 * ANALOG notes over the three synth tracks; those and the drums; ten notes of ANALOG, of FM, on CHORDS. Each: 32
 * halves to settle, 128 measured (the notes
 * struck again every 64: a ringing one not ended); the time a half, average and worst. The groove stopped, the output
 * silent, no gate, no SHED; after it the tracks' sounds loaded again ---- */
#define SA_BN_N SV_BN_N
static struct { uint8_t ph; uint32_t t0, hit, dr; } sa_bn;
static void sa_bn_notes(bool on)                         /* the case's notes, struck (or let go) */
{
    static const uint8_t N[10] = {48, 55, 60, 64, 67, 72, 76, 79, 84, 88};
    int c = sa_u.bn_step, nv = c >= 1 && c <= 10 ? ((c - 1) % 2 ? 4 : 1) : c >= 14 ? 10 : c >= 12 ? 4 : 0;
    fm1_irq_off();
    ofs_hand = nv > OFS_POLY;
    for (int p = 0; p < 3; ++p) {
        if (!(p == 1 || c == 12 || c == 13)) continue;
        for (int k = 0; k < nv; ++k) {
            if (on) trk_note_on(&trk[p], N[k] + (uint32_t)p * 2u, 100);
            else trk_note_off(&trk[p], N[k] + (uint32_t)p * 2u);
        }
    }
    ofs_hand = 0;
    fm1_irq_on();
}
static void sa_bn_load(void)                             /* the case's sound on the tracks it plays */
{
    int c = sa_u.bn_step, e = c >= 1 && c <= 10 ? (c - 1) / 2 : c == 15;
    if (c < 1 || (c > 10 && c < 12)) return;
    int k = 0;
    for (int i = 0; i < SAS_NSOUNDS; ++i)
        if (sas_of_engine(i) == e) { k = i; break; }
    for (int p = 0; p < 3; ++p)
        if (p == 1 || c == 12 || c == 13) {
            sa_load_synth((uint32_t)p, k);
            sa_loaded[p] = -1;                               /* (after: the tracks' own again) */
        }
}
static void sa_bench_run(void)
{
    int c = sa_u.bn_step;
    if (c < 0 || c >= SA_BN_N) {
        if (sa_bench && c < 0) sa_bench = 0;
        return;
    }
    uint32_t h = audio_halves;
    if (sa_bn.ph == 0) {                                     /* a case: set up */
        if (c == 0) {
            if (sa_g.playing) sa_play(&sa_g, false);
            sa_bench = 1;
        }
        fm1_irq_off();                                       /* (the case before's voices cut, not let ring: in
                                                              * the settling, gone before the measuring) */
        for (int p = 0; p < NPART; ++p)
            for (int i = 0; i < NVOICE; ++i)
                if (trk[p].v[i].active && trk[p].v[i].stage != 4u) voice_kill(&trk[p].v[i]);
        fm1_irq_on();
        sa_bn_load();
        sa_bn.t0 = sa_bn.hit = sa_bn.dr = h;
        sa_bn_notes(true);
        sa_bn.ph = 1;
        return;
    }
    if ((c == 11 || c == 13) && (uint32_t)(h - sa_bn.dr) >= 16u) {   /* the drums: hit every 16 halves (~46 ms) */
        sa_bn.dr = h;
        fm1_irq_off();
        trk_note_on(&trk[SA_PART_DRUMS], 36, 110);
        trk_note_on(&trk[SA_PART_DRUMS], 42, 90);
        if ((h / 32u) & 1u) trk_note_on(&trk[SA_PART_DRUMS], 38, 100);
        fm1_irq_on();
    }
    if ((uint32_t)(h - sa_bn.hit) >= 64u) {                  /* struck again */
        sa_bn_notes(false);
        sa_bn.hit = h;
        sa_bn_notes(true);
    }
    if (sa_bn.ph == 1 && (uint32_t)(h - sa_bn.t0) >= 32u) {
        fm1_irq_off();
        bn_sum = bn_max = bn_n = 0;
        fm1_irq_on();
        sa_bn.t0 = h;
        sa_bn.ph = 2;
    } else if (sa_bn.ph == 2 && (uint32_t)(h - sa_bn.t0) >= 128u) {
        fm1_irq_off();
        uint32_t sum = bn_sum, mx = bn_max, n = bn_n ? bn_n : 1u;
        fm1_irq_on();
        uint32_t hu = HALF_FRAMES * 1000000u / FS;
        sa_u.bn_avg[c] = (int16_t)(sum / n / FM1_TICKS_PER_US * 1000u / hu);
        sa_u.bn_max[c] = (int16_t)(mx / FM1_TICKS_PER_US * 1000u / hu);
        sa_bn_notes(false);
        sa_bn.ph = 0;
        if (++sa_u.bn_step >= SA_BN_N) {                     /* done: the tracks' sounds back, heard again */
            fm1_irq_off();
            for (int p = 0; p < NPART; ++p) trk_all_off(&trk[p]);
            fm1_irq_on();
            sa_applied_sig = 0;
            sa_bench = 0;
        }
        sa_u.force = true;
    }
}

/* ---- the power-on screen: Overfall FM's logo (tools/sa_logo.py), the round logo and its name, nothing else (no version:
 * the same screen every update); main.c holds it 0.75 s ---- */
#include "sa_logo.inc"
#define SA_SPLASH_MS 750u
static void sa_splash(void)
{
    uint16_t row[2][SA_LOGO_SIZE];
    uint32_t y, x0 = (240u - SA_LOGO_SIZE) / 2u, y0 = (240u - SA_LOGO_SIZE) / 2u;
    lcd_fill(0, 0, 240, 240, SA_LOGO_BG);
    for (y = 0; y < SA_LOGO_SIZE; y++) {
        const uint8_t *p = SA_LOGO_RLE + SA_LOGO_ROW[y];
        uint16_t *r = row[y & 1u];
        uint32_t x = 0;
        while (x < SA_LOGO_SIZE) {
            uint32_t n = (*p >> 3) + 1u, c = SA_LOGO_PAL[*p & 7u];
            p++;
            while (n-- && x < SA_LOGO_SIZE)
                r[x++] = (uint16_t)c;
        }
        lcd_blit(x0, y0 + y, SA_LOGO_SIZE, 1, r);
    }
    lcd_sync();
}

/* (0.8.46) the LED test round under the logo: the buttons in turn, then (1.0.5) the keys from both ends to the middle
 * (a key from the left and its mirror from the right together, meeting on the middle one), PLAY's green last; a short
 * tail behind; then all of them at once to the end. A dead one shows as a gap. ms: since the logo */
static void sa_led_test(uint32_t ms)
{
    static uint8_t ready;
    uint8_t nl[FM1_NCOL] = {0};
    uint32_t c, steps = 14u + 14u + 1u, step = (SA_SPLASH_MS - 150u) / steps, at = ms / step;
    if (!ready) {
        led_pos_init();
        ready = 1;
    }
    for (uint32_t id = 0; id < 42u; id++) {
        uint32_t k = id - 14u, when = id < 14u ? id : id < 41u ? 14u + (k < 26u - k ? k : 26u - k) : 28u;
        bool on = at >= steps || (when <= at && at - when < 3u);   /* (its step: this one and two behind; then all) */
        if (!on) continue;
        if (id < 41u) led_put(nl, id, 1);
        else nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    }
    for (c = 0; c < FM1_NCOL; c++) {
        fm1_led_dim[c] = 0;
        fm1_led_breath[c] = 0;
        fm1_led[c] = nl[c];
    }
}

/* (1.0.6) OCT- and OCT+ held 5 s, stopped: the update mode (UBOOT, main.c); the seconds left on the screen */
static void sa_uboot_msg(int left)
{
    char m[24] = "UPDATE MODE IN ";
    sv_fmt_int(m + 15, left);
    sv_msg(&sa_u, m);
}

/* ---- start ------------------------------------------------------------------------------------------------------ */
static void sa_fw_init(void)
{
    uint32_t i;
    for (i = 0; i < G_COUNT; i++)
        song.g[i] = GP[i].def;
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        track_defaults(t);
        set_engine_of(t, i == SA_PART_DRUMS ? SAS_DRUM : SAS_ANALOG);
        apply_preset_to(t, 0u);
        t->engine = t->eng_req;
    }
    song.sel = 0;
    song.master_q12 = 2048;
    sa_init(&sa_g, (float)FS);
    sas_pool_make(&sa_pl);
    sa_mine_load();
    sa_prefs_load();
    sa_pref.boots++;                                         /* each start its own groove (the count kept) */
#if FELUCCA_CPU2 && FELUCCA_FLASH
    if (!(sa_pref.pad[2] & 2u)) {                            /* (bit 1: bit 0 spent while MENU's bits were not kept
                                                              * over power-off, CORE 1 lost again: once more) */                            /* (Overfall FM 0.2) CORE 2 ON out of the box: once on every
                                                              * FM-1 (main.c starts it right after, this boot); turned OFF
                                                              * after that, it stays OFF. A crash in a boot's first 30 s
                                                              * still turns it off (main.c) */
        sa_pref.pad[2] |= 3u;
        ui_prefs2 |= (uint8_t)(PREF_CPU2_ON >> 16);
        settings_save();
    }
#endif
    sa_prefs_save();
    sas_style_apply(&sa_g.s, (int)(sa_pref.boots * 2654435761u >> 8) % SAS_NSTYLES, sa_pref.boots * 7919u + 1u, &sa_pl,
                    sa_tracks_pick(sa_pref.boots));          /* (Overfall FM) power-on's groove: a style, the composer's */
    sa_g.s.look = sa_pref.look;
    sa_g.s.palette = (uint8_t)(settings.palette % NPALETTES);
    sa_edit_reset(&sa_g);
    sa_set_sound(&sa_g, sa_sound, 0);
    sa_g.on_set = sa_nx_swap;
    sa_g.on_bar = sa_bar_hook;                     /* (Overfall FM) the bar line: tails out if over (voice.c) */
    sa_u.wtab = sa_wt_frame;
    sv_init(&sa_u, &sa_g);
    sa_g.snap = sa_pref.snap == 1;                           /* SNAP as kept, OFF by default */
    sa_u.loadm = sa_pref.pad[0] == 1;                        /* (Overfall FM) the LOAD meters as kept, OFF by default */
    sa_u.msg_s = (uint8_t)(sa_pref.pad[1] >= 1 && sa_pref.pad[1] <= 5 ? sa_pref.pad[1] - 1 : 1);   /* (MESSAGES, 1.5 s) */
    if (sa_pref.midi_ok >= 2)                                /* (Overfall FM) the MIDI channels as kept (they were never read
                                                              * back: each start the defaults) */
        for (int k = 0; k < 4; ++k) sa_u.midi_ch[k] = (uint8_t)(sa_pref.midi_ch[k] > 16 ? 0 : sa_pref.midi_ch[k]);
    if (sa_pref.midi_ok == 3)
        for (int k = 0; k < 2; ++k) sa_u.midi_ch[4 + k] = (uint8_t)(sa_pref.midi_ch2[k] > 16 ? 0 : sa_pref.midi_ch2[k]);
    for (int k = 0; k < SA_PARTS; ++k) sa_u.midi_in[k] = (uint8_t)(sa_pref.midi_in[k] > 16 ? 0 : sa_pref.midi_in[k]);
    sv_ml_load(&sa_u, sa_pref.ml);                           /* MIDI LEARN's table, what is possible in it */
    sa_u.clock_ext = sa_pref.clock == 1;                     /* CLOCK as kept, INT by default */
    sa_g.rec_q = (uint8_t)((sa_pref.rec & 3u) % 3u);         /* REC as kept */
    sa_g.rec_cnt = (uint8_t)((sa_pref.rec >> 2 & 3u) % 3u);
    sa_g.rec_stop = (uint8_t)(sa_pref.rec >> 4 & 3u);
    sa_g.rec_add = (uint8_t)(sa_pref.rec >> 6 & 1u);
    sa_u.prog_tk = sa_pref.prog == 1;                        /* PROG as kept, INSTR by default */
    if (sa_pref.glue && sa_pref.glue <= SV_GLUES)            /* GLUE as kept, SOFT by default */
        sa_u.glue = (uint8_t)(sa_pref.glue - 1u);
    if (sa_pref.play & 0x80u) {                              /* (1.0.4) EVOLVE as it was at power-off */
        sa_g.s.evolve = (uint8_t)(((sa_pref.play >> 2) & 3u) % SA_EVOLVES);
    }
    {   /* SONG as kept (none kept, or all END: sets 1..4, sv_init's) */
        bool any = false;
        for (int k = 0; k < SV_STEPS; ++k) any |= sa_pref.song.set[k] != 0;
        if (any) {
            sa_u.song = sa_pref.song;
            for (int k = 0; k < SV_STEPS; ++k) {
                if (sa_u.song.set[k] > SV_SETS) sa_u.song.set[k] = 0;
                sa_u.song.bars[k] %= SV_SONG_BARS;
            }
            sa_song_resume = sa_u.song.on != 0;              /* (Overfall FM: CONTINUE LAST GROOVE turns it on again) */
            sa_demo_resume = sa_pref.demo;                 /* (and THE DEMO, at its part) */
            sa_u.song.on = 0;                                /* (SONG starts OFF: a start plays its own groove) */
        }
    }
    /* (MIDI OUT: every start on 1 2 3 10, sv_init's, whatever was set before: a channel turned OFF comes back) */
    sa_sets_scan();
    sa_ss_scan();                                            /* (Overfall FM) MENU > SESSIONS */
    if (!sa_u.sets[SV_LAST].used) sa_u.start_pick = 1;       /* (no LAST: NEW EMPTY GROOVE picked) */
    sa_apply();
}

/* ---- SONG: the steps' sets in turn, each armed a bar before its bar line ---- */
static sa_settings sa_song_set __attribute__((section(".pool")));   /* the step armed (kept until its bar line) */
static int sa_song_end, sa_song_next = -1;
static bool sa_song_primed;
static bool sa_song_ok(int k)
{
    int st = sa_u.song.set[k];
    return st >= 1 && st <= SV_SETS && (sa_u.sets[st - 1].used || sa_u.sets[st - 1].wait);
}
static int sa_song_after(int k)                              /* the next step with a set (round); -1: none */
{
    for (int i = 1; i <= SV_STEPS; ++i)
        if (sa_song_ok((k + i) % SV_STEPS)) return (k + i) % SV_STEPS;
    return -1;
}
static bool sa_song_arm(int k)
{
    int st = sa_u.song.set[k] - 1;                         /* (Overfall FM) CHAIN: a pattern, from the bank */
    if (st < 0 || st >= (int)SV_SETS || !sa_bank_ok[st]) return false;
    sa_song_set = sa_bank[st];
    if (!(sa_song_set.pad[0] & 1u)) sa_song_set.bpm = sa_g.s.bpm;   /* (TEMPO SAME) */
    for (int l = 0; l < SA_LAYERS; ++l)                      /* the sounds the band plays now, every pattern: as Overfall's,
                                                              * the song's, not a pattern's (a pattern never brings back a
                                                              * sound you left, however it got there) */
        if (sa_song_set.code[l].type == SA_T_SYNTH && sa_g.s.code[l].type == SA_T_SYNTH)
            sa_song_set.code[l].sound = sa_g.s.code[l].sound;
    memcpy(sa_song_set.px, sa_g.s.px, sizeof sa_song_set.px);   /* (and SOUND's edits) */
    sa_song_set.kit = sa_g.s.kit;
    sa_song_set.palette = sa_g.s.palette;
    sa_song_set.look = sa_g.s.look;
    fm1_irq_off();
    sa_g.set_keep = false;                                   /* (SONG: each set its own) */
    sa_set_arm(&sa_g, &sa_song_set);
    sa_u.arm_chain = true;                                   /* (no "IN ON THE 1" for it: nobody picked it) */
    fm1_irq_on();
    return true;
}
/* (Overfall FM) an instrument changed by hand while the CHAIN is on: the same in every pattern the CHAIN plays (and the
 * one already armed for the next bar line), as Overfall's sounds are the song's, not a section's. The bank goes to the
 * flash once stopped */
static void sa_instr_carry(void)
{
    uint16_t m = sa_u.instr_chg, mx = sa_u.mix_chg | sa_g.set_chg;
    uint8_t hm = sa_g.harm_chg;
    if (m | mx | hm) sa_evolve_stale(&sa_g);                 /* (you changed something: EVOLVE's next turn written with it) */
    for (int l = 0; l < SA_LAYERS; ++l)                      /* (another engine: the CCs learned on the old one's knobs go) */
        if (((m >> l) & 1u) && sa_g.s.code[l].type == SA_T_SYNTH)
            sv_ml_drop(&sa_u, sa_g.s.code[l].part, sas_of_engine(sa_g.s.code[l].sound));
    sa_u.instr_chg = sa_u.mix_chg = 0;
    sa_g.set_chg = 0;
    sa_g.harm_chg = 0;
    if (!(m | mx | hm) || !sa_u.song.on) return;
    for (int k = -1; k < (int)SV_SETS; ++k) {
        sa_settings *t = k < 0 ? &sa_song_set : &sa_bank[k];
        if (k >= 0) {
            bool used = false;
            for (int i = 0; i < SV_STEPS; ++i) used |= sa_u.song.set[i] == k + 1;
            if (!used || !sa_bank_ok[k]) continue;
        }
        fm1_irq_off();                                       /* (the armed one: read on the bar line) */
        for (int l = 0; l < SA_LAYERS; ++l) {
            if (!((m >> l) & 1u) || t->code[l].type != sa_g.s.code[l].type) continue;
            t->code[l].sound = sa_g.s.code[l].sound;
            if (t->code[l].type == SA_T_DRUM) t->code[l].amode = sa_g.s.code[l].amode;   /* (a drum's variation) */
        }
        if (m & 0x8000u) t->kit = sa_g.s.kit;
        for (int l = 0; l < SA_LAYERS; ++l) {                /* (a track's settings too: its mixer (LEVEL, MUTE, CUT ..),
                                                              * GATE, arpeggiator, its part's SPACE, PUMP, FEEL) */
            if (!((mx >> l) & 1u)) continue;
            t->live[l] = sa_g.s.live[l];                     /* (MANUAL with it: it went off at the next section) */
            t->gate[l] = sa_g.s.gate[l];
            t->pan[l] = sa_g.s.pan[l];
            if (t->code[l].type == sa_g.s.code[l].type) memcpy(&t->code[l].amode, &sa_g.s.code[l].amode, 4);
            int p = sa_g.s.code[l].part;
            if (sa_g.s.code[l].type == SA_T_SYNTH && p < SA_PARTS) {
                t->sp[p] = sa_g.s.sp[p];
                memcpy(t->fl[p], sa_g.s.fl[p], sizeof t->fl[p]);
                if (p < SA_SYNTHS) { t->pl[p] = sa_g.s.pl[p]; t->trans[p] = sa_g.s.trans[p]; t->glide[p] = sa_g.s.glide[p]; }
                if (p < SA_EFP) memcpy(t->efv[p], sa_g.s.efv[p], sizeof t->efv[p]);
                if (sa_lfo_slot(p) >= 0) t->lfo[sa_lfo_slot(p)] = sa_g.s.lfo[sa_lfo_slot(p)];
            }
        }
        if (hm & 1u) t->harm.key = sa_g.s.harm.key;          /* (the KEY page's, each as you changed it: the song in it) */
        if (hm & 2u) t->harm.scale = sa_g.s.harm.scale;
        if (hm & 4u) { t->harm.prog = sa_g.s.harm.prog; t->ch_grow = sa_g.s.ch_grow; }
        if (hm & 8u) t->harm.bars = sa_g.s.harm.bars;
        if (mx & 0x4000u) {                                  /* (the whole groove's: FILTER, SWING, RESO, PUMP, REVERB ..) */
            t->filter = sa_g.s.filter; t->feel = sa_g.s.feel; t->mreso = sa_g.s.mreso; t->pump = sa_g.s.pump;
            t->reverb = sa_g.s.reverb; t->delay = sa_g.s.delay; t->width = sa_g.s.width;
            t->sp_amt = sa_g.s.sp_amt; t->room_size = sa_g.s.room_size; t->room_tone = sa_g.s.room_tone;
            t->evolve = sa_g.s.evolve;
            t->ktune = sa_g.s.ktune; t->ktone = sa_g.s.ktone; t->kdecay = sa_g.s.kdecay; t->kdrive = sa_g.s.kdrive;
        }
        if (mx & 0x8000u) {
            t->dvol = sa_g.s.dvol;
            t->dmute = sa_g.s.dmute;
            t->sp[SA_PART_DRUMS] = sa_g.s.sp[SA_PART_DRUMS];
            memcpy(t->fl[SA_PART_DRUMS], sa_g.s.fl[SA_PART_DRUMS], sizeof t->fl[0]);
            memcpy(t->efv[SA_PART_DRUMS], sa_g.s.efv[SA_PART_DRUMS], sizeof t->efv[0]);
        }
        fm1_irq_on();
        if (k >= 0) sa_bank_dirty |= (uint16_t)(1u << k);
    }
}
/* (Overfall FM) the Trugschluss of CHAIN step st, the section over at bar end: its pattern's last time in the CHAIN */
static void sa_trug_push(int st, int end)
{
    int k = sa_u.song.set[st], at = end - 4;
    if (k < 1 || k > SV_SETS || !sa_bank_ok[k - 1] || !SA_TRUG(&sa_bank[k - 1])) at = SA_NO_TRUG;
    for (int j = st + 1; j < SV_STEPS; ++j) if (sa_u.song.set[j] == k) at = SA_NO_TRUG;
    if (at <= sa_g.bar) at = SA_NO_TRUG;                     /* (begun already: not from its middle) */
    sa_g.trug[0] = sa_g.trug[1];
    sa_g.trug[1] = at;
}
static void sa_song(void)
{
    if (!sa_u.song.on || !sa_g.playing || sa_g.freeze)       /* (FREEZE: the section goes on, its end unknown) */
        if (!sa_g.paused) sa_g.trug[0] = sa_g.trug[1] = SA_NO_TRUG;
    if (!sa_u.song.on) {
        sa_u.song_step = -1;
        sa_song_primed = false;
        sa_song_next = -1;
        return;
    }
    if (!sa_g.playing) {                                     /* stopped: the first step's set in, ready for PLAY */
        if (sa_g.paused) return;                             /* (Overfall FM) paused: its step kept, on from there */
        sa_u.song_step = -1;
        sa_song_next = -1;
        if (!sa_song_primed) {
            int f = sa_song_after(SV_STEPS - 1);
            if (f >= 0 && sa_song_arm(f)) sv_msg(&sa_u, "CHAIN: PLAY");
            sa_song_primed = true;
        }
        return;
    }
    int bar = sa_g.bar;
    if (sa_g.freeze && sa_u.song_step >= 0 && sa_song_next < 0) {   /* (Overfall FM) FREEZE: the CHAIN stays on this
                                                                    * step, its end kept a bar ahead */
        if (bar >= sa_song_end - 1) sa_song_end = bar + 2;
        return;
    }
    if (sa_u.song_step < 0) {                                /* SONG on while playing, or PLAY after the first */
        int f = sa_song_after(SV_STEPS - 1);
        if (f < 0) return;
        sa_u.song_step = f;
        if (sa_song_primed && bar <= 0) {
            sa_song_end = sv_song_bars(sa_u.song.bars[f]);
        } else {
            sa_song_arm(f);
            sa_song_end = bar + 1 + sv_song_bars(sa_u.song.bars[f]);
        }
        sa_trug_push(f, sa_song_end);
        sa_song_primed = false;
        sa_song_next = -1;
        return;
    }
    if (sa_song_next < 0 && bar >= sa_song_end - 1) {       /* the next one, for the bar line */
        int n = sa_song_after(sa_u.song_step);
        if (n < 0) return;
        if (sa_u.song.set[n] != sa_u.song.set[sa_u.song_step] || n != sa_u.song_step) sa_song_arm(n);
        sa_song_next = n;
        sa_trug_push(n, sa_song_end + sv_song_bars(sa_u.song.bars[n]));
    }
    if (sa_song_next >= 0 && bar >= sa_song_end) {
        sa_u.song_step = sa_song_next;
        sa_song_end += sv_song_bars(sa_u.song.bars[sa_song_next]);
        sa_song_next = -1;
    }
}

/* (Overfall FM) THE DEMO: Overfall's (of_mkdemo.h, songs/README.md) made again on the FM-1, its parts in its order, keys,
 * tempos and meters, each composed by the composer from a fixed seed as it comes (a bar ahead, into sa_song_set; the
 * PATTERNS untouched) and dressed as Overfall dresses it: PUMP, Siren Space, ARP, DRIVE, the sounds; its LFOs on the
 * filter played here (the track's CUT, over 4 bars); its FLANGER, CHORUS, TAPE and CRUSH as near as the FM-1 has
 * (a little SWAY for a chorus, a darker CUT and a warm kit for tape, the kit's DRIVE for crush). Round and round; STOP,
 * or anything loaded, ends it. Plain chords throughout (TRIADS): smooth, easy on the ears */
enum { DSP_STILL, DSP_ORBIT, DSP_SWAY, DSP_FLYBY };     /* (sa_space.c SP_*) */
enum { DM_NONE, DM_COSMIC, DM_AMBIENT, DM_HOUSE, DM_TRANCE, DM_TECH, DM_DISCO, DM_LOFI, DM_DNB, DM_POP, DM_JARRE };
typedef struct { const char *style; uint8_t key, scale, meter, bpm, bars, dress, tracks, chx; } sa_demo_part;
static const sa_demo_part SA_DEMO[] = {
    {"COSMIC SYNTH", 1, SA_SC_LYDIAN, SA_MT_54, 100, 16, DM_COSMIC, 0x0F, SA_CX_TRIADS},   /* the opening, C# (lydian), 5/4 */
    {"DOWNTEMPO", 2, SA_SC_DORIAN, SA_MT_44, 88, 8, DM_AMBIENT, 0x0F, SA_CX_TRIADS},
    {"HOUSE", 9, SA_SC_DORIAN, SA_MT_44, 124, 16, DM_HOUSE, 0x0F, SA_CX_TRIADS},
    {"TRANCE", 4, SA_SC_MINOR, SA_MT_44, 138, 16, DM_TRANCE, 0x1F, SA_CX_TRIADS},
    {"TECH HOUSE", 5, SA_SC_PHRYGIAN, SA_MT_78A, 126, 16, DM_TECH, 0x0F, SA_CX_TRIADS},
    {"FRENCH DISCO", 10, SA_SC_DORIAN, SA_MT_44, 118, 16, DM_DISCO, 0x0F, SA_CX_TRIADS},
    {"LO-FI", 7, SA_SC_DORIAN, SA_MT_44, 86, 16, DM_LOFI, 0x0F, SA_CX_TRIADS},
    {"DRUM & BASS", 6, SA_SC_MINOR, SA_MT_44, 172, 16, DM_DNB, 0x0F, SA_CX_TRIADS},
    {"80S POP", 0, SA_SC_MAJOR, SA_MT_44, 118, 8, DM_POP, 0x0F, SA_CX_TRIADS},
    {"80S POP", 2, SA_SC_MAJOR, SA_MT_44, 118, 8, DM_POP, 0x0F, SA_CX_TRIADS},       /* the KEY CHANGE: a tone up, the same groove */
    {"NU-METAL", 2, SA_SC_MINOR, SA_MT_44, 100, 16, DM_NONE, 0x0F, SA_CX_TRIADS},
    {"COSMIC SYNTH", 9, SA_SC_MINOR, SA_MT_44, 116, 16, DM_JARRE, 0x1F, SA_CX_TRIADS},   /* the way out: Jarre's */
};
#define SA_DEMO_N ((int)(sizeof SA_DEMO / sizeof SA_DEMO[0]))
static uint8_t sa_dm_out;                                    /* THE DEMO: the tracks deleted, a bit a track */
static struct { bool on; int8_t part, next; int start, end; uint8_t bl, bd, bc; } sa_dm;   /* bl bd bc: the breathing
                                                              * track's layer, depth (0: none), CUT at rest */
static uint8_t sa_dm_bl, sa_dm_bd;                           /* (the next part's, till its bar line) */
static int sa_dm_style(const char *n)
{
    for (int i = 0; i < SAS_NSTYLES; ++i) {
        const char *a = SAS_STYLE[i].name, *b = n;
        while (*a && *a == *b) { ++a; ++b; }
        if (!*a && !*b) return i;
    }
    return 0;
}
/* (parts: LEAD 0, CHORD 1, BASS 2, ARP SA_PART_ARP) */
static void sa_dm_snd(sa_settings *s, int l, int part, const char *n)
{
    int k = sas_find(n);
    if (k >= 0 && (part < SA_PART_ARP || sas_of(k)->engine == SAS_OF)) s->code[l].sound = (uint16_t)k;   /* (a side voice: an
                                                              * Overfall sound, of any role: SEQ SQUARE is a bass) */
}
static void sa_dm_space(sa_settings *s, int part, int move, int bars, int depth, int dist)
{
    s->sp[part].move = (uint8_t)move;
    s->sp[part].speed = (uint8_t)(bars >= 8 ? 1 : bars >= 4 ? 2 : bars >= 2 ? 3 : 4);   /* (a turn in that many bars) */
    s->sp[part].depth = (uint8_t)depth;
    s->sp[part].dist = (uint8_t)dist;
}
static void sa_dm_pump(sa_settings *s, int part, int depth)
{
    s->pl[part].on = 1;
    s->pl[part].depth = (uint8_t)depth;
    s->pl[part].src = SA_PS_KICK;
    if (s->pump < 60) s->pump = 60;
}
static void sa_dm_arp(sa_settings *s)                        /* UP, 1/16, 2 octaves */
{
    sa_code *c = &s->code[SA_L_ARP];
    c->amode = SA_AR_UP; c->arate = SA_RATE_16; c->arange = 2; c->agate = 60;
}
/* each part's band, as Overfall's demo has it (its song file's lanes, by part): LEAD CHORD BASS ARP SFX sounds (0: the
 * track out), their levels (Overfall's faders, its drums' at 80), the kit, the CHORD track a PAD or not, the SFX track
 * the PAD beside the chords (or a drone). The styles themselves untouched */
typedef struct { const char *snd[5]; uint8_t lv[5], kit, cpad; } sa_demo_band;
static const sa_demo_band SA_DEMO_BAND[] = {
    {{"CS BRASS", "CS BRASS", "GLIDE BASS", "BRIGHT PLUCK SQUARE", "STRING MACHINE"}, {57, 54, 60, 45, 47}, 4, 0},
    {{"BREATHY FLUTE", "TINE PIANO", "SUEDE BASS", "NYLON PLUCK", "WARM BLANKET"}, {57, 54, 72, 45, 47}, 13, 0},
    {{"SOFT LEAD", "BRIGHT KEYS FM", "WARM BASS SAW", 0, "WARM PAD SAW"}, {57, 54, 72, 0, 47}, 2, 0},
    {{"BRIGHT LEAD", "HARD PAD SAW", "COLD BASS SAW", "PLUCK", 0}, {57, 47, 72, 45, 0}, 2, 1},
    {{0, "HARD PLUCK FM", "DARK BASS FM", 0, "COLD DRONE GLASS"}, {0, 54, 72, 0, 35}, 5, 0},
    {{"WARM MELODY VOWEL", "BRIGHT KEYS SAW", "WARM BASS SQUARE", 0, "WARM PAD TAPE"}, {57, 54, 72, 0, 47}, 7, 0},
    {{"SOFT LEAD", "SILK STRINGS", "WARM BASS SOFT", "WARM PLUCK PLUCKED", "DREAMY DRONE TAPE"}, {57, 54, 72, 45, 35}, 6, 0},
    {{"SYNC LEAD", "E PIANO", "HARD BASS GROWL", 0, "DARK PAD GLASS"}, {57, 54, 72, 0, 47}, 5, 0},
    {{"WARM MELODY SQUARE", "BRIGHT KEYS FM", "BRIGHT BASS FM", "BRIGHT PLUCK MALLET", "WARM PAD SAW"}, {57, 54, 72, 45, 47}, 9, 0},
    {{"WARM MELODY SQUARE", "BRIGHT KEYS FM", "BRIGHT BASS FM", "BRIGHT PLUCK MALLET", "WARM PAD SAW"}, {57, 54, 72, 45, 47}, 9, 0},
    {{"GRAND PIANO", "DIST GUITAR", "VELVET SUB", "CLEAN GUITAR", "STRING MACHINE"}, {57, 54, 72, 45, 47}, 15, 0},
    {{"SYNC LEAD", "CS BRASS", "SEQ SQUARE", "SEQ SQUARE", "STRING MACHINE"}, {57, 54, 72, 45, 47}, 4, 0},
};
static void sa_dm_snd(sa_settings *s, int l, int part, const char *n);
static void sa_demo_make(int k, sa_settings *s)
{
    const sa_demo_part *d = &SA_DEMO[k];
    uint32_t seed = 0x0DE30u + (uint32_t)(k == 9 ? 8 : k) * 7919u;   /* (fixed: the same demo every time; the key change
                                                              * its part again) */
    const sa_demo_band *bd = &SA_DEMO_BAND[k];
    static const uint8_t L[5] = {SA_L_LEAD, SA_L_CHORD, SA_L_BASS, SA_L_ARP, SA_L_SFX};
    static const uint8_t TB[5] = {0x08, 0x04, 0x02, 0x10, 0x20};   /* (the composer's track bits: DRUMS 1, BASS 2 ..) */
    uint8_t tracks = 0x01;
    for (int t = 0; t < 5; ++t) if (bd->snd[t]) tracks |= TB[t];
    sas_style_apply(s, sa_dm_style(d->style), seed, &sa_pl, tracks);
    s->harm.key = d->key;
    s->harm.scale = d->scale;
    s->meter = d->meter;
    s->bpm = d->bpm;
    sa_role_set(s, 1, bd->cpad ? SA_RO_PAD : SA_RO_CHORDS);   /* (the band's roles: what the composer writes) */
    sa_role_set(s, SA_PART_SFX, SA_RO_PAD);
    sa_compose_settings(s, seed, tracks);                    /* (again: in its key, scale, meter, the roles) */
    for (int t = 0; t < 5; ++t)
        if (bd->snd[t]) {
            sa_dm_snd(s, L[t], t < 3 ? t : t == 3 ? SA_PART_ARP : SA_PART_SFX, bd->snd[t]);
            s->live[L[t]].level = bd->lv[t];
        }
    s->kit = (uint8_t)(SA_KIT_OF0 + bd->kit);
    s->pad[0] |= 1u;                                         /* (its own tempo) */
    s->intro = s->arc = 0;
    s->evolve = 0;
    s->chx = d->chx;
    s->palette = sa_g.s.palette;
    s->look = sa_g.s.look;
    sa_dm_bl = 0; sa_dm_bd = 0;
    int pad = bd->cpad || !bd->snd[4] ? 1 : SA_PART_SFX;     /* (the part the PAD plays in) */
    switch (d->dress) {
    case DM_COSMIC:
        sa_dm_space(s, pad, DSP_FLYBY, 4, 90, 50);  /* the pad flies by */
        sa_dm_space(s, 0, DSP_SWAY, 2, 25, 30);    /* (the light FLANGER: a little movement) */
        break;
    case DM_AMBIENT:
        sa_dm_space(s, pad, DSP_ORBIT, 4, 50, 50);  /* the pad slowly round you, gently opening */
        sa_dm_bl = SA_L_CHORD; sa_dm_bd = 25;
        break;
    case DM_HOUSE:
        sa_dm_pump(s, pad, 80);
        sa_dm_pump(s, 2, 35);
        sa_dm_bl = SA_L_CHORD; sa_dm_bd = 60;                      /* the filter breathing */
        sa_dm_space(s, 0, DSP_SWAY, 2, 35, 30);
        break;
    case DM_TRANCE:
        sa_dm_arp(s);
        sa_dm_space(s, 0, DSP_SWAY, 2, 30, 30);    /* (its CHORUS) */
        sa_dm_space(s, 1, DSP_SWAY, 4, 40, 40);
        sa_dm_pump(s, 1, 60);
        break;
    case DM_TECH:
        s->live[SA_L_BASS].drive = 30;
        s->kdrive = (uint8_t)(s->kdrive + 20 > 100 ? 100 : s->kdrive + 20);   /* (the CRUSH on the percussion) */
        sa_dm_pump(s, 1, 60);
        break;
    case DM_DISCO:
        sa_dm_bl = SA_L_CHORD; sa_dm_bd = 50;                      /* the filtered loop */
        sa_dm_pump(s, 1, 55);
        break;
    case DM_LOFI:
        s->harm.prog = 9;                                    /* (a chord a bar round i iv VII III, not one all along) */
        s->harm.bars = 1;
        s->live[SA_L_CHORD].cut = 70;                        /* (worn TAPE: darker, a warm kit) */
        s->ktone = 35;
        sa_dm_space(s, SA_PART_SFX, DSP_ORBIT, 8, 50, 60);   /* (the drone slowly round you) */
        break;
    case DM_DNB:
        sa_dm_pump(s, pad, 70);
        sa_dm_space(s, 0, DSP_FLYBY, 2, 50, 30);
        s->live[SA_L_BASS].drive = 25;
        break;
    case DM_POP:
        sa_dm_pump(s, pad, 40);
        sa_dm_space(s, 0, DSP_SWAY, 2, 30, 30);    /* (its CHORUS) */
        break;
    case DM_JARRE:
        sa_dm_arp(s);
        sa_dm_space(s, SA_PART_ARP, DSP_FLYBY, 4, 70, 40);
        sa_dm_space(s, pad, DSP_SWAY, 8, 40, 50);   /* (slowly phasing) */
        sa_dm_bl = SA_L_BASS; sa_dm_bd = 50;                       /* the bass sequence's filter sweeping */
        sa_dm_space(s, 0, DSP_SWAY, 2, 40, 30);
        break;
    default: break;
    }
}
static void sa_demo_arm(int k)
{
    sa_demo_make(k, &sa_song_set);
    for (int t = 0; t < SA_TRACKS; ++t)                      /* (a track deleted stays out of the parts to come; UNDO: in) */
        if ((sa_dm_out >> t) & 1u) {
            if (sa_track_in(&sa_g, t)) sa_dm_out &= (uint8_t)~(1u << t);
            else sa_set_track(&sa_song_set, &sa_g.s, t, false, 0);
        }
    fm1_irq_off();
    sa_g.set_keep = false;
    sa_set_arm(&sa_g, &sa_song_set);
    sa_u.arm_chain = true;                                   /* (no "IN ON THE 1") */
    fm1_irq_on();
}
static void sa_demo_from(int k)                              /* part k armed, the demo there (PLAY: on) */
{
    k = k >= 0 && k < SA_DEMO_N ? k : 0;
    sa_demo_arm(k);
    sa_dm.on = true;
    sa_dm.part = (int8_t)k;
    sa_dm.next = -1;
    sa_dm.end = -1;
    sa_dm.bl = sa_dm_bl; sa_dm.bd = sa_dm_bd; sa_dm.bc = sa_song_set.live[sa_dm_bl].cut;
}
static void sa_demo_rewind(void) { sa_demo_from(0); }       /* the opening armed, the demo at its start */
static uint8_t sa_demo_byte(void) { return sa_dm.on ? (uint8_t)(sa_dm.part + 1) : 0u; }
static void sa_demo_start(void)
{
    sa_u.song.on = 0;
    sa_dm_out = 0;
    if (sa_g.playing) sa_play(&sa_g, false);
    sa_demo_rewind();
    fm1_irq_off();
    sa_play(&sa_g, true);
    fm1_irq_on();
}
static void sa_demo(void)
{
    if (!sa_dm.on) return;
    if (sa_u.song.on) { sa_dm.on = false; return; }          /* the CHAIN on: the demo over (its steps play) */
    if (!sa_g.playing) { if (sa_dm.end >= 0 && !sa_g.paused) sa_demo_rewind(); return; }   /* STOP: back to the opening,
                                                              * for PLAY (paused: its place kept) */
    int bar = sa_g.bar < 0 ? 0 : sa_g.bar;
    if (sa_dm.end < 0) { sa_dm.start = bar; sa_dm.end = bar + SA_DEMO[sa_dm.part].bars; }
    if (sa_dm.next < 0 && bar >= sa_dm.end - 1) {           /* the next part, for the bar line */
        sa_dm.next = (int8_t)((sa_dm.part + 1) % SA_DEMO_N);
        sa_demo_arm(sa_dm.next);
    }
    if (sa_dm.next >= 0 && bar >= sa_dm.end) {
        sa_dm.part = sa_dm.next;
        sa_dm.next = -1;
        sa_dm.start = sa_dm.end;
        sa_dm.end += SA_DEMO[sa_dm.part].bars;
        sa_dm.bl = sa_dm_bl; sa_dm.bd = sa_dm_bd; sa_dm.bc = sa_g.s.live[sa_dm_bl].cut;
    }
    if (sa_dm.bd && bar >= sa_dm.start && sa_g.tpb > 0) {    /* the filter breathing: over 4 bars, from open */
        int ph = (((bar - sa_dm.start) & 3) * sa_g.tpb + (sa_g.tick < 0 ? 0 : sa_g.tick)) * SA_AZ_STEPS / (4 * sa_g.tpb);
        int c = 127 - sa_sin5(ph + SA_AZ_STEPS / 4);         /* (1 - cos: 0 .. 254) */
        int v = (int)sa_dm.bc - c * (int)sa_dm.bd * 55 / (254 * 100);
        sa_g.s.live[sa_dm.bl].cut = (uint8_t)(v < 5 ? 5 : v);
    }
}

/* MIDI in over USB: CC7, 10, 74 on a channel Overfall FM sends a layer on are its own coming back: dropped */
static int sa_midi_ours(uint32_t ch)
{
    for (int k = 0; k < SA_PARTS; ++k)
        if (sa_u.midi_ch[k] && sa_u.midi_ch[k] == ch + 1u) return 1;
    return 0;
}

/* (Overfall FM) EDIT from MIDI: a note in, on EDIT, as a key there (a synth track: its note on the step picked; a drum:
 * the step its key is); 1: taken, not played on */
static int sa_midi_edit(uint32_t note, uint32_t vel) { return sa_u.g && sv_edit_midi(&sa_u, (int)note, vel != 0); }

/* (Overfall FM) REC from MIDI: a note in on a part goes into the layer playing that part (the drums: the row whose drum
 * the note is, as General MIDI numbers it) */
static void sa_midi_rec(uint32_t part, uint32_t note, uint32_t vel)
{
    if (sa_g.rec_state != SA_REC_ON || part >= SA_PARTS) return;
    int layer = -1;
    for (int l = 0; l < SA_LAYERS && layer < 0; ++l) {
        const sa_code *c = &sa_g.s.code[l];
        if (part == SA_PART_DRUMS ? (c->type == SA_T_DRUM && (uint32_t)sa_dv_gm(c->sound) == note)
                                  : (c->type == SA_T_SYNTH && c->part == part))
            layer = l;
    }
    if (layer >= 0) sa_rec_note(&sa_g, layer, (int)note, (int)vel, vel != 0);
}

/* (Overfall FM) a note in over USB that was just sent: its echo, once */
static int sa_midi_echo(uint32_t ch, uint32_t note)
{
    uint32_t key = 0x8000u | ch << 7 | note;
    for (uint32_t k = 0; k < SA_MO_N; ++k)
        if (sa_mo_key[k] == key && fm1_ms - sa_mo_ms[k] < SA_MO_MS) {
            sa_mo_key[k] = 0;
            return 1;
        }
    return 0;
}

/* (Overfall FM) MIDI IN: a channel with a track of its own (MENU > MIDI, IN) plays that one, any other the track picked.
 * A note keeps the layer it started on, whatever is picked since, till its key is up and its channel's pedal too */
enum { SA_MH_KEY = 1, SA_MH_PEDAL };
typedef struct { uint8_t st, ch, note, layer; } sa_mheld;    /* st 0: free; layer bit 7: came over USB */
static sa_mheld sa_mh[32];
static uint16_t sa_midi_ped;                                 /* the pedal, a bit a channel */
static uint8_t sa_mh_next;                                   /* (all taken: the next to go) */
static int sa_midi_layer_of(uint32_t ch)
{
    if (!sa_u.g) return -1;
    int f = sv_midi_fixed(&sa_u, (int)ch);
    return f >= 0 ? f : sv_midi_layer(&sa_u);
}
static int sa_layer_part(int l)
{
    if (l < 0 || l >= SA_LAYERS) return -1;
    return sa_g.s.code[l].type == SA_T_DRUM ? SA_PART_DRUMS : sa_g.s.code[l].type == SA_T_SYNTH ? (int)sa_g.s.code[l].part : -1;
}
static int sa_midi_part(uint32_t ch) { return sa_layer_part(sa_midi_layer_of(ch)); }
/* the channel's own track is not the one EDIT is open on: its notes play, EDIT does not take them */
static int sa_midi_away(uint32_t ch)
{
    return sa_u.g && sv_midi_fixed(&sa_u, (int)ch) >= 0 && sa_midi_part(ch) != sa_layer_part(sv_midi_layer(&sa_u));
}
static void sa_midi_send(int layer, int by_usb, uint32_t note, uint32_t vel)
{
    sa_mo_mute = (uint8_t)by_usb;
    sa_midi_play(&sa_g, layer, (int)note, (int)vel);
    sa_mo_mute = 0;
    int p = sa_layer_part(layer);
    if (p >= 0) sa_midi_rec((uint32_t)p, note, vel);         /* (REC: into the track) */
}
static void sa_mh_off(sa_mheld *h)
{
    if (h->st) sa_midi_send(h->layer & 127, h->layer >> 7, h->note, 0);
    h->st = 0;
}
/* a note: 1 taken; 0 with nothing picked, or the release of one not played here */
static int sa_midi_in_note(uint32_t ch, uint32_t note, uint32_t vel)
{
    sa_mheld *h = 0, *fr = 0;
    if (!sa_u.g || note > 127u || ch > 15u) return 0;
    for (uint32_t k = 0; k < 32u; ++k) {
        if (!sa_mh[k].st) { if (!fr) fr = &sa_mh[k]; }
        else if (sa_mh[k].ch == ch && sa_mh[k].note == note) h = &sa_mh[k];
    }
    if (!vel) {
        if (!h) return 0;
        if (sa_midi_ped >> ch & 1u) h->st = SA_MH_PEDAL;
        else sa_mh_off(h);
        return 1;
    }
    int layer = sa_midi_layer_of(ch);
    if (h) { sa_mh_off(h); fr = h; }                         /* (pressed again) */
    if (layer < 0 || layer >= SA_LAYERS) return 0;
    if (!fr) { fr = &sa_mh[sa_mh_next++ % 32u]; sa_mh_off(fr); }
    int by_usb = midi_ev_src == 1u;
    fr->st = SA_MH_KEY;
    fr->ch = (uint8_t)ch;
    fr->note = (uint8_t)note;
    fr->layer = (uint8_t)(layer | by_usb << 7);
    sa_midi_send(layer, by_usb, note, vel);
    return 1;
}
/* (0.7) Program Change: the channel's track takes that instrument of the list INSTRUMENT shows (KIND, MOOD); Bank Select
 * (0 or 32) the next 128. Noted here, done in the main loop (sa_midi_pc_poll): the last one wins */
static uint8_t sa_midi_bank[16];
static volatile uint8_t sa_midi_pt;                          /* (PROG TRACK: the number + 1; 0 none) */
static volatile uint16_t sa_midi_pc[SA_SYNTHS];              /* (by part: the number + 1; 0 none) */
static void sa_midi_in_pc(uint32_t ch, uint32_t n)
{
    if (sa_u.prog_tk) { sa_midi_pt = (uint8_t)((n & 127u) + 1u); return; }   /* (any channel) */
    int p = sa_midi_part(ch);
    if (p >= 0 && p < SA_SYNTHS) sa_midi_pc[p] = (uint16_t)(sa_midi_bank[ch & 15u] * 128u + (n & 127u) + 1u);
}
static void sa_midi_pc_poll(void)
{
    int tk = sa_midi_pt;
    if (tk) {
        sa_midi_pt = 0;
        sv_program_track(&sa_u, tk - 1);
    }
    for (int p = 0; p < SA_SYNTHS; ++p) {
        int n = sa_midi_pc[p];
        if (!n) continue;
        sa_midi_pc[p] = 0;
        sv_program(&sa_u, p, n - 1);
    }
}
/* MIDI LEARN (sa_learn.h), and the standard CC 7 (LEVEL) and 74 (CUTOFF): noted here, in the audio's interrupt; the main
 * loop turns the setting (sa_ml_poll), so the screen, the saving and UNDO go by it. 1: taken */
static volatile uint8_t sa_cc_in[SA_PARTS][2];               /* (by part: LEVEL, CUTOFF: the value | 0x80; 0 none) */
static int sa_ml_in(uint32_t ch, uint32_t cc, uint32_t v)
{
    int hit = 0;
    if (sa_u.ml_state && ml_free_cc((int)cc)) {              /* (LEARN armed: it moves nothing meanwhile) */
        if (sa_u.ml_state == ML_WAIT) sa_u.ml_heard = (uint16_t)(v << 8 | (cc + 1u));
        return 1;
    }
    for (uint32_t i = 0; i < ML_N && sa_u.ml[i].param; ++i) {
        uint16_t bit = (uint16_t)(1u << i);
        if (sa_u.ml[i].cc != cc) continue;
        hit = 1;
        if (sa_u.ml[i].param != ML_MUTE) sa_u.ml_pend |= bit;
        else if (v >= 64u && sa_u.ml_last[i] < 64u) sa_u.ml_press ^= bit;   /* (a press flips it, the release nothing) */
        sa_u.ml_last[i] = (uint8_t)v;
    }
    if (hit || (cc != 7u && cc != 74u)) return hit;
    int p = sa_midi_part(ch);
    if (p < 0 || p >= SA_PARTS || (cc == 74u && p == SA_PART_DRUMS)) return 0;
    sa_cc_in[p][cc == 74u] = (uint8_t)(v | 0x80u);
    return 1;
}
static void sa_ml_poll(void)
{
    uint8_t last[ML_N], in[SA_PARTS][2];
    fm1_irq_off();
    uint16_t pend = sa_u.ml_pend, press = sa_u.ml_press, heard = sa_u.ml_heard;
    sa_u.ml_pend = sa_u.ml_press = sa_u.ml_heard = 0;
    for (int i = 0; i < ML_N; ++i) last[i] = sa_u.ml_last[i];
    for (int p = 0; p < SA_PARTS; ++p)
        for (int k = 0; k < 2; ++k) { in[p][k] = sa_cc_in[p][k]; sa_cc_in[p][k] = 0; }
    fm1_irq_on();
    if (heard) sv_ml_bind(&sa_u, (heard & 255) - 1, heard >> 8);
    for (int i = 0; i < ML_N; ++i)
        if (((pend | press) >> i) & 1u) sv_ml_turn(&sa_u, &sa_u.ml[i], last[i]);
    for (int p = 0; p < SA_PARTS; ++p)
        for (int k = 0; k < 2; ++k) {
            const sv_ml m = {0, (uint8_t)p, (uint8_t)(k ? ML_CUT : ML_LEVEL), 0, 0};
            if (in[p][k]) sv_ml_turn(&sa_u, &m, in[p][k] & 127);
        }
}
/* a controller: the pedal (64), all sound off (120), reset (121), all notes off (123: the keys', the pedal keeps its own);
 * 1: taken (123: Felucca's would end the groove's notes on the track too) */
static int sa_midi_in_cc(uint32_t ch, uint32_t cc, uint32_t v)
{
    uint16_t bit = (uint16_t)(1u << ch);
    if (cc == 64u && v >= 64u) { sa_midi_ped |= bit; return 1; }
    if (cc == 0u || cc == 32u) {                             /* (a keyboard sends either or both: the one that says something) */
        if (v || cc == 0u) sa_midi_bank[ch & 15u] = (uint8_t)v;
        return 1;
    }
    if (cc == 5u || cc == 65u) {                             /* portamento: its time, the switch: the track's GLIDE */
        static int8_t was[SA_SYNTHS];                        /* (its last, SOLO or POLY: that one again) */
        int p = sa_midi_part(ch);
        if (p < 0 || p >= SA_SYNTHS || !sa_glides(&sa_g.s, p)) return 1;
        uint8_t *gl = &sa_g.s.glide[p], to;
        int now = sa_glide(&sa_g.s, p);
        if (now) was[p] = (int8_t)now;
        bool poly = !sa_glide_lo(&sa_g.s, p) || (was[p] > 0 && sa_glide_hi(&sa_g.s, p));
        int len = cc == 5u ? (int)(v * 100u / 127u) : v < 64u ? 0 : was[p] ? (was[p] < 0 ? -was[p] : was[p]) : 40;
        to = sa_glide_as(&sa_g.s, p, poly ? len : -len);
        if (to != *gl) { *gl = to; sa_u.changed = true; sa_u.force = true; }
        return 1;
    }
    if (cc != 64u && cc != 120u && cc != 121u && cc != 123u) return 0;
    if (cc != 123u) sa_midi_ped &= (uint16_t)~bit;
    for (uint32_t k = 0; k < 32u; ++k) {
        sa_mheld *h = &sa_mh[k];
        if (!h->st || h->ch != ch) continue;
        if (cc == 123u && (sa_midi_ped & bit)) h->st = SA_MH_PEDAL;
        else if (cc == 120u || cc == 123u || h->st == SA_MH_PEDAL) sa_mh_off(h);
    }
    return cc == 64u || cc == 123u;
}
/* (0.9.4) the USB cable out (or the host asleep) with keys down: their releases never come. The notes that came over USB
 * let go, no pedal down */
static void sa_midi_unplug(void)
{
    static bool was;
    bool is = usb.config && !usb.suspended;
    if (was && !is) {
        fm1_irq_off();
        sa_midi_ped = 0;
        for (uint32_t k = 0; k < 32u; ++k) if (sa_mh[k].layer >> 7) sa_mh_off(&sa_mh[k]);
        fm1_irq_on();
    }
    was = is;
}

/* ---- MOVES: the UI's held moves onto Felucca's PERFORM effects (perform.c) and the groove ---- */
static int sa_wash_bar = -1;                                 /* WASH let go: off on the next 1 (this bar) */
static void sa_perf(uint32_t e, int down) { fm1_irq_off(); perf_press(e, down); fm1_irq_on(); }
static void sa_moves(void)
{
    static const uint8_t PF[SV_MOVES] = {PF_RTHR, PF_ETHR, PF_TAPE, PF_N};
    uint8_t want = sa_u.moves;
    if (sa_wash_bar >= 0 && (!sa_g.playing || sa_g.bar != sa_wash_bar)) {   /* WASH: dry again on the 1 */
        sa_perf(PF_RTHR, 0);
        sa_wash_bar = -1;
        sa_moves_on &= (uint8_t)~(1u << SV_MV_WASH);
    }
    for (int mv = 0; mv < SV_MOVES; ++mv) {
        uint8_t bit = (uint8_t)(1u << mv);
        bool w = want & bit, on = sa_moves_on & bit;
        if (mv == SV_MV_WASH && w && sa_wash_bar >= 0) sa_wash_bar = -1;   /* (held again before the 1: on) */
        if (w == on || (mv == SV_MV_WASH && !w && sa_wash_bar >= 0)) continue;
        if (mv == SV_MV_WOBBLE) {
            sa_g.wobble = w;
        } else if (mv == SV_MV_WASH && !w && sa_g.playing) {
            sa_wash_bar = sa_g.bar;                         /* (held to the next 1) */
            continue;
        } else {
            sa_perf(PF[mv], w);
        }
        sa_moves_on = (uint8_t)(w ? sa_moves_on | bit : sa_moves_on & ~bit);
    }
}

/* ---- the main loop ----------------------------------------------------------------------------------------------- */
static uint32_t sa_notes_prev;
static void sa_input(void)
{
    uint32_t released = 0, pressed = fm1_input_edges(&released), b, k;
    static const uint8_t KNOB[NE] = {SV_K_SELECT, SV_K_ALGO, SV_K_PRESETS, SV_K1, SV_K2, SV_K3, SV_K4};
    fm1_input_note_edges();
    for (b = 0; b < NB; b++) {                               /* (Felucca's B_* are Overfall FM's SV_B_*, in the same order) */
        uint32_t bit = 1u << panel.btn[b];
        if (pressed & bit) {
            fm1_irq_off();
            sv_button(&sa_u, (int)b, true);
            fm1_irq_on();
        }
        if (released & bit) {
            fm1_irq_off();
            sv_button(&sa_u, (int)b, false);
            fm1_irq_on();
        }
    }
    for (k = 0; k < NE; k++) {
        int32_t s = panel_enc(k);
        if (s) {
            fm1_irq_off();
            sv_knob(&sa_u, KNOB[k], s);
            fm1_irq_on();
        }
    }
    uint32_t notes = fm1_in.notes, ch = notes ^ sa_notes_prev;
    for (k = 0; ch && k < 27u; k++)
        if ((ch >> k) & 1u) {
            fm1_irq_off();
            sv_key(&sa_u, SV_KEY_LO + (int)k, (notes >> k) & 1u);
            fm1_irq_on();
        }
    sa_notes_prev = notes;
}

/* the LEDs: the page's button (FX past a layer's home page); SEQ while something waits for it (blinking once armed);
 * REC while step recording (on SETS: blinking, it does the action); on a synth layer the notes it sounds; PLAY green while playing; the keys held, else the chord's tones dim */
static void sa_leds(void)
{
    static uint8_t ready;
    uint8_t nl[FM1_NCOL] = {0}, nd[FM1_NCOL] = {0};
    uint32_t k, c;
    if (!ready) {
        led_pos_init();
        ready = 1;
    }
    int pb = sv_page_button(&sa_u);
    if (pb >= 0)
        led_put(nl, panel.btn[pb], 1);
    bool pend = sa_pending(&sa_g) > 0;
    led_put(nl, panel.btn[B_SEQ], pend && (!sa_g.drop_armed || (fm1_ms / 125u) % 2u));   /* SEQ: what waits */
    led_put(nl, panel.btn[B_REC], sa_u.rec || (sa_u.page == SV_PG_SETS && (fm1_ms / 500u) % 2u));
    led_put(nl, panel.btn[B_ENV], sa_g.fill_held && (sa_g.fill_on || (fm1_ms / 125u) % 2u));   /* (the fill: lit; waiting
                                                                                                 * for the beat: blinking) */
    led_put(nl, panel.btn[B_ARP], sa_g.brk_on && (sa_g.brk_held || (fm1_ms / 125u) % 2u));   /* BREAK (let go: blinking
                                                                                               * until the 1) */
    led_put(nl, panel.btn[B_LFO], sa_g.sweep_held);                                       /* SWEEP */
    led_put(nl, panel.btn[B_OCTDN], sa_u.oct < 0);                  /* the keys' octave moved down, or up */
    led_put(nl, panel.btn[B_OCTUP], sa_u.oct > 0);
    uint32_t efull = 0, edim = 0;
    bool editing = sv_key_leds(&sa_u, &efull, &edim);   /* DRUMS, STEPS: the keys show what they edit */
    for (k = 0; k < NB; k++)
        led_put(nd, panel.btn[k], 1);
    uint32_t lit = editing ? 0u : sv_play_dim(&sa_u);   /* (Overfall FM) the synth track selected: the notes that fit
                                                         * the chord playing, half lit (stopped: the first bar's) */
    uint32_t plays = editing ? 0u : sv_play_keys(&sa_u);   /* the layer open: the notes it sounds, lit */
    for (k = 0; k < 27u; k++) {
        led_put(nl, 14u + k, (int)(((fm1_in.notes | plays) >> k) & 1u));
        led_put(nd, 14u + k, (int)((lit >> k) & 1u) || !((fm1_in.notes >> k) & 1u));
    }
    if (sa_g.playing)
        led_clear(nd, panel.btn[B_PLAY]);
    for (c = 0; c < FM1_NCOL; c++)
        nd[c] = settings_leds == LEDS_DIM || settings_leds == LEDS_DIM_LO ? (uint8_t)(nd[c] & ~nl[c]) : 0u;
    for (k = 0; k < 27u; k++) {
        if (lit && !((lit >> k) & 1u))
            led_clear(nd, 14u + k);                          /* (Overfall FM) a chord shown: only its keys half lit, not
                                                              * every key (the LEDS DIM look's glow) */
        if ((lit >> k) & 1u && !((fm1_in.notes >> k) & 1u))
            led_put(nd, 14u + k, 1);
    }
    if (editing)                                             /* the step keys dim, the steps set full (always: they
                                                              * are the editor, not decoration) */
        for (k = 0; k < 27u; k++) {
            bool f = ((efull >> k) & 1u) || ((fm1_in.notes >> k) & 1u);
            led_clear(nd, 14u + k);                          /* (only the editing keys glow: the rest dark) */
            led_put(nl, 14u + k, f);
            if (((edim >> k) & 1u) && !f) led_put(nd, 14u + k, 1);
        }
    if ((sa_g.playing && (!sa_g.fade_on || (fm1_ms / 100u) % 2u)) || (sa_g.paused && (fm1_ms / 500u) % 2u))
                                                             /* (FADE: blinking; paused: slow) */
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    fm1_led_dim_level(settings_leds == LEDS_DIM_LO);
    for (c = 0; c < FM1_NCOL; c++) {
        fm1_led_dim[c] = nd[c];
        fm1_led_breath[c] = 0;
        fm1_led[c] = nl[c];
    }
}

/* a frame: SETS' action, the settings into the tracks, a set stored while playing written once stopped, the look
 * kept a while after the last change (stopped), the LEDs, the screen */
static uint32_t sa_last_ms;
static void sa_frame(void)
{
    uint32_t now = fm1_ms, dt = now - sa_last_ms;
    static uint8_t first = 1;
    static uint8_t sig_seen;
    sa_last_ms = now;
    if (sa_u.changed || sig_seen != sa_g.sound_sig) {
        sa_u.changed = false;
        sig_seen = sa_g.sound_sig;
        sa_dirty = true;
        sa_save_ms = now;
    }
    {   /* (a groove taken up, or played: one to keep, also when nothing was turned (a CHAIN's, EVOLVE's); written only if
         * it is not what LAST holds) */
        static bool was;
        if (sa_g.playing || sa_u.started != was) sa_dirty = true;
        was = sa_u.started;
    }
    if (sa_u.trk_req) {                                      /* (Overfall FM) a track in or out: every pattern of the
                                                              * CHAIN with it, so what comes next has it or not too */
        int t = (sa_u.trk_req & 0x7F) - 1;
        bool in = (sa_u.trk_req & 0x80u) != 0;
        sa_u.trk_req = 0;
        if (sa_dm.on) {                                      /* (THE DEMO: the part armed, and the ones after it, too) */
            sa_dm_out = in ? (uint8_t)(sa_dm_out & ~(1u << t)) : (uint8_t)(sa_dm_out | 1u << t);
            fm1_irq_off();
            bool armed = sa_g.set_next == &sa_song_set;
            if (armed && !in) sa_set_track(&sa_song_set, &sa_g.s, t, false, 0);
            if (!sa_tracks_of(&sa_g.s)) {                    /* (the last one gone: an empty groove, the demo over) */
                if (armed) sa_g.set_next = 0;
                sa_dm.on = false;
            }
            fm1_irq_on();
        }
        if (sa_u.song.on) {
            uint16_t done = 0;
            for (int i = 0; i < SV_STEPS; ++i) {
                int st = sa_u.song.set[i] - 1;
                if (st < 0 || st >= (int)SV_SETS || !sa_bank_ok[st] || ((done >> st) & 1u)) continue;
                done |= (uint16_t)(1u << st);
                sa_set_track(&sa_bank[st], &sa_g.s, t, in, sa_u.take[1 + t] ^ (uint32_t)(st + 1) * 0x9E3779B9u);
                sa_set_info_of(st, &sa_bank[st]);
                sa_bank_dirty |= (uint16_t)(1u << st);
            }
            if (sa_song_next >= 0) {                         /* (the next one, armed already: as its pattern now) */
                int st = sa_u.song.set[sa_song_next] - 1;
                fm1_irq_off();
                if (sa_g.set_next == &sa_song_set)
                    sa_set_track(&sa_song_set, &sa_g.s, t, in, sa_u.take[1 + t] ^ (uint32_t)(st + 1) * 0x9E3779B9u);
                fm1_irq_on();
            }
        }
    }
    if (sa_u.req_act >= 0) {
        int act = sa_u.req_act;
        if (act == SV_SA_DEMO) sa_demo_start();
        else { if (act != SV_SA_UNDO) sa_dm.on = false; sa_set_do(sa_u.req_act, sa_u.req_slot); }
        sa_u.req_act = -1;
        if (act == SV_SA_STYLE || act == SV_SA_LIVE || act == SV_SA_COMPOSE || act == SV_SA_EMPTY || act == SV_SA_SONG)
            sa_u.restart = 1;                                /* (a new groove: the old one gone first) */
    }
    {   /* (Overfall FM) EVOLVE's next turn written ahead, here and not on the bar's line (again when you change something;
         * at most every 50 ms) */
        static uint32_t evo_at;
        if (now - evo_at >= 50u) { evo_at = now; sa_evolve_prep(&sa_g); }
    }
    {   /* (Overfall FM) a new groove while playing: stop, a clean slate (no tails, no voices), a pause, then from the 1 */
        static uint32_t at;
        static bool wait;
        if (sa_u.restart) {
            sa_u.restart = 0;
            if (sa_g.paused) {                               /* (Overfall FM) paused: from the new groove's 1, stopped */
                fm1_irq_off();
                sa_play(&sa_g, false);
                fm1_irq_on();
                fx_clear();
            } else if (sa_g.playing && (sa_g.set_next || sa_g.drop_armed)) {   /* (only with a new groove waiting) */
                fm1_irq_off();
                sa_play(&sa_g, false);
                fm1_irq_on();
                fx_clear();
                wait = true;
                at = now;
            }
        }
        if (wait && now - at >= 300u) {
            wait = false;
            fm1_irq_off();
            sa_play(&sa_g, true);
            fm1_irq_on();
        }
    }
    sa_midi_pc_poll();
    sa_ml_poll();
    sa_instr_carry();
    sa_song();
    sa_demo();
    sa_moves();
    sa_apply();
    sa_nx_make();
    sa_midi_cc();
    sa_midi_unplug();
    if (sa_wait_slot >= 0 && !sa_g.playing) {                /* a set stored while playing: now */
        int k = sa_wait_slot;
        sa_wait_slot = -1;
        sa_u.sets[k].wait = 0;
        if (sa_set_write(k, sa_wait_clear ? 0 : &sa_wait.s)) {
            sv_msg(&sa_u, sa_wait_clear ? "SET CLEARED" : "SET STORED");
        } else {
            sa_set_info_of(k, sa_set_read(k, &sa_next) ? &sa_next : 0);
            sv_msg(&sa_u, "THE FLASH FAILED");
        }
    }
#if FELUCCA_CPU2
    {   /* (Overfall FM) MENU > SYSTEM > 2ND CORE: Felucca's own bit (main.c starts core 1 from it at power-on) */
        static uint8_t cpu2_seen = 0xFFu;
        uint8_t on = (ui_prefs2 & (PREF_CPU2_ON >> 16)) != 0u;
        if (on != cpu2_seen) {                               /* (power-on, or main.c turned it off after a misread) */
            cpu2_seen = on;
            sa_u.cpu2 = on;
        } else if ((sa_u.cpu2 != 0) != on) {                 /* the card turned: kept for the next power-on */
            if (sa_u.cpu2) ui_prefs2 |= (uint8_t)(PREF_CPU2_ON >> 16);
            else ui_prefs2 &= (uint8_t)~(PREF_CPU2_ON >> 16);
            cpu2_seen = (uint8_t)(sa_u.cpu2 != 0);
            settings_save();
        }
        sa_u.cpu2_run = *(volatile uint8_t *)&fm1_cpu1_on;
    }
#endif
    if (sa_g.playing || out_pk > 64) sa_save_ms = out_loud_ms = now;        /* (Overfall FM) a flash write stalls the audio and the
                                                              * keys: only after a second of quiet (out_pk under
                                                              * -54 dB, the tails rung out), not a second after STOP:
                                                              * a long reverb cracked as the write froze it */
    out_pk = 0;
    /* (Overfall FM) the patterns saved while playing: once the tails have rung out (the flash stalls the audio) */
    if (sa_bank_dirty && !sa_g.playing && now - sa_save_ms > 1000u)
        sa_bank_flush();
    if (sa_u.mine_dirty == 2) sa_stop_to_save();             /* (0.9.1: a sound saved: at once; one deleted: once quiet) */
    if (sa_u.mine_dirty == 2 || (sa_u.mine_dirty && !sa_g.playing && now - sa_save_ms > 500u)) {   /* (0.9: MINE) */
        sa_u.mine_dirty = 0;
        if (!sa_mine_save()) sv_msg(&sa_u, "THE FLASH FAILED");
    }
    {   static uint8_t lm_seen;                                /* (a turn restarts the wait: one write, not one a step) */
        uint8_t lm = (uint8_t)(sa_u.loadm | sa_u.msg_s << 1);
        if (lm != lm_seen) { lm_seen = lm; sa_save_ms = now; }
    }
    if (sa_u.g && !sa_g.playing && now - sa_save_ms > SA_LAST_MS &&   /* (MENU's LOAD and MSG: not a groove change) */
        (sa_pref.pad[0] != sa_u.loadm || sa_pref.pad[1] != (uint8_t)(sa_u.msg_s + 1u)))
        sa_prefs_save();
    if (sa_dirty && !sa_g.playing && now - sa_save_ms > SA_LAST_MS) {   /* the look; LAST, when the groove changed */
        if (sa_g.s.look != sa_pref_look || memcmp(&sa_u.song, &sa_pref.song, sizeof sa_u.song) ||
            memcmp(sa_u.midi_ch, sa_pref.midi_ch, sizeof sa_pref.midi_ch) ||
            memcmp(sa_u.midi_ch + 4, sa_pref.midi_ch2, sizeof sa_pref.midi_ch2) || sa_pref.midi_ok != 3 ||
            memcmp(sa_u.midi_in, sa_pref.midi_in, sizeof sa_pref.midi_in) || memcmp(sa_u.ml, sa_pref.ml, sizeof sa_pref.ml) ||
            sa_g.snap != (sa_pref.snap == 1) ||
            sa_u.clock_ext != (sa_pref.clock == 1) || sa_play_bits() != sa_pref.play || sa_demo_byte() != sa_pref.demo ||
            sa_u.glue + 1u != sa_pref.glue || sa_u.prog_tk != sa_pref.prog || sa_rec_byte() != sa_pref.rec)
            sa_prefs_save();
        uint32_t sig = sv_hashb(2166136261u, &sa_g.s, sizeof sa_g.s) | 1u;
        if (sa_u.started && sig != sa_last_sig && sa_set_write(SV_LAST, &sa_g.s)) {   /* (not power-on's own groove, on
                                                              * the start page: it wrote over the one CONTINUE is for) */
            sa_last_sig = sig;
            sa_set_info_of(SV_LAST, &sa_g.s);
        }
        sa_dirty = false;
    }
    song.playing = sa_g.playing;
    sa_leds();
    sa_u.batt = (int)batt_shown();
    sa_diag = sa_u.loadm;                                    /* (Overfall FM) DIAG: the parts timed, or not */
    sa_bench_run();
    {   /* (Overfall FM) LIFEGUARD at work: the head's dot blinks for three quarters of a second after the last, in the colour
         * of the strongest step it took meanwhile: HOLD (a note held back), TAILS (a bar line's tails out), SHED (a
         * voice let go after a busy half), CUT (voices cut inside a half); MISS (a half late anyway) above them */
        static uint32_t seen[5];
        uint32_t now[5] = {lm_held, lm_tails, shed_count, lm_cuts, miss_count};   /* (and a MISS: a half late, a crack) */
        for (int k = 0; k < 5; ++k)
            if (now[k] != seen[k]) {
                if (sa_u.busy_ms <= 0 || k + 1 > sa_u.busy_kind) sa_u.busy_kind = (uint8_t)(k + 1);
                sa_u.busy_ms = 750;
                seen[k] = now[k];
            }
    }
    {   /* (Overfall FM) SOUND EDIT's dot: the track's newest note, where it is on its envelopes (a read: the audio's) */
        int8_t st[2] = {0, 0};
        float lv[2] = {0.0f, 0.0f};
        int l = sa_u.layer, p = l >= 0 && l < SA_LAYERS ? sa_g.s.code[l].part : -1;
        const ofs_voice_t *v = 0;
        int nv = 0;
        if (sa_u.sedit && p >= 0 && p < SA_SYNTHS && trk[p].engine == ENGI_OVERFALL) { v = (const ofs_voice_t *)ENG_MEM(p); nv = OFS_POLY; }
        else if (sa_u.sedit && p == SA_PART_ARP) { v = &ofs_side_v[0]; nv = OFS_SIDE_N[0]; }
        else if (sa_u.sedit && p == SA_PART_SFX) { v = &ofs_side_v[OFS_SIDE_N[0]]; nv = OFS_SIDE_N[1]; }
        const ofs_voice_t *nw = 0;
        for (int i = 0; i < nv; ++i)
            if (v[i].active && v[i].amp.stage && (!nw || (int32_t)(v[i].age - nw->age) > 0)) nw = &v[i];
        for (int i = OFS_POLY; nv == OFS_POLY && i < OFS_POLY10 && ofs_xon[p]; ++i) {   /* (voices 6..10) */
            const ofs_voice_t *x = ofs_extra((uint32_t)p, (uint32_t)i);
            if (x->active && x->amp.stage && (!nw || (int32_t)(x->age - nw->age) > 0)) nw = x;
        }
        if (nw) {
            const vd_env *ev[2] = {&nw->amp, &nw->fenv};
            for (int k = 0; k < 2; ++k) { st[k] = (int8_t)(ev[k]->stage > 3 ? 0 : ev[k]->stage); lv[k] = ev[k]->level; }
        }
        for (int k = 0; k < 2; ++k) { sa_u.edst[k] = st[k]; sa_u.edlv[k] = lv[k]; }
    }
    if (!sa_u.loadm) sa_u.wk_peak = sa_u.wk_seq = sa_u.wk_ev = 0;
    _Static_assert(SV_LD_N == SA_LD_N, "DIAG's load scope");
    sa_u.ld = sa_ld_ring;                                    /* (its scope: the ring as the audio writes it) */
    sa_u.ld_w = sa_ld_w;
    {   /* (Overfall FM) DIAG's PEAK: the worst half (all in) of the last second, as % of a half */
        static uint32_t pk_at;
        if (now - pk_at >= 1000u) {
            pk_at = now;
            uint32_t ln = dg_pk_ln, sl = dg_pk_sl, nt = dg_pk_nt;
            uint32_t pk = half_pk, sq = dg_pk_seq, ev = dg_pk_ev, pos = dg_pk_pos, hu = HALF_FRAMES * 1000000u / FS;
            half_pk = 0;
            sa_u.peak = (int)(pk / FM1_TICKS_PER_US * 100u / hu);
            sa_u.pk_seq = (int)(sq / FM1_TICKS_PER_US * 100u / hu);   /* (what the worst half spent it on) */
            sa_u.pk_ev = (int)(ev / FM1_TICKS_PER_US * 100u / hu);
            if (sa_u.loadm && sa_u.peak > sa_u.wk_peak) {     /* (WORST: held till DIAG goes off) */
                sa_u.wk_peak = sa_u.peak;
                sa_u.wk_seq = sa_u.pk_seq;
                sa_u.wk_ev = sa_u.pk_ev;
                sa_u.wk_pos = (int)pos;                        /* (where it was: the bar, the tick) */
                sa_u.wk_ln = (int)(ln / FM1_TICKS_PER_US * 100u / hu);   /* (its tick's: bar line, slices, notes) */
                sa_u.wk_sl = (int)(sl / FM1_TICKS_PER_US * 100u / hu);
                sa_u.wk_nt = (int)(nt / FM1_TICKS_PER_US * 100u / hu);
            }
        }
    }
    {   /* MENU's CPU: the audio's load (audio.c), read twice a second */
        static uint32_t cpu_at;
        if (now - cpu_at >= 500u) {
            cpu_at = now;
            sa_u.cpu = (int)(song.cpu_q8 * 100u / 256u);
            if (sa_u.cpu > sa_u.cpu_high) sa_u.cpu_high = sa_u.cpu;   /* (the highest so far, since power-on) */
#if FELUCCA_CPU2
            sa_u.cpu1 = sa_u.cpu2_run ? (int)(cpu1_q8 * 100u / 256u) : 0;   /* (Overfall FM) the second core's too */
            if (sa_u.cpu1 > sa_u.cpu1_high) sa_u.cpu1_high = sa_u.cpu1;
#endif
            sa_u.cpu_peak = (int)(audio_max_us * 100u / (HALF_FRAMES * 1000000u / FS));
            for (int k = 0; k < 6; ++k) {                    /* (Overfall FM) the tracks' load meters */
                uint32_t q = sa_part_q8[k] * 100u / 256u;
                sa_u.part_load[k] = (uint8_t)(q > 99u ? 99u : q);
            }
            sa_u.shed = (int)shed_count;
            sa_u.miss = (int)miss_count;
        }
    }
    sa_u.sp_live = true;                                     /* (Overfall FM) SPACE: where each part is now (sa_space.c) */
    for (int i = 0; i < SPC_N && i < 6; ++i) {               /* (ARP and SFX too: 4 and 5) */
        sa_u.sp_az_now[i] = (int16_t)sp_az_now[i];
        float d = sp_dist_now[i] * 100.0f;
        sa_u.sp_d_now[i] = (uint8_t)(d < 0.0f ? 0.0f : d > 100.0f ? 100.0f : d);
    }
    /* (Overfall FM) audio first: under load (the voices' gate reached) or a MISS in the last second, the screen draws ten
     * times a second at most and VIEW's scopes and EQ wait: the less the rest runs, the more of the flash's cache the
     * audio keeps */
    static uint32_t miss_seen, miss_ms, draw_ms;
    static bool missed;
    if (miss_count != miss_seen) { miss_seen = miss_count; miss_ms = now; missed = true; }
    bool busy = voice_load_q8 >= VOICE_LOAD_CAP || (missed && now - miss_ms < 1000u);
    if (!busy) sa_wave();
    sv_tick(&sa_u, dt > 100u ? 100 : (int)dt);
    if (first) {
        sv_draw_all(&sa_u);
        first = 0;
        draw_ms = now;
    } else if (!busy || now - draw_ms >= 100u || sa_u.force) {
        sv_draw(&sa_u);
        draw_ms = now;
    }
}
