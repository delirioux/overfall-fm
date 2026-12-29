/* Overfall FM's GLIDE (sa_layer.h sa_glide, sa_sounds.h, voice.c glide_near) in the emulator: SOLO one note at a time,
 * POLY chords, each note from the nearest one of the chord before; every sound slides, and lands on its pitch */
#include "../web/emu/sa_web.c"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
#define KEEP 60000
static float rec[KEEP];
static int nrec;
static void run(int halves)
{
    for (int i = 0; i < halves; ++i) {
        web_render(HALF_FRAMES);
        for (int k = 0; k < HALF_FRAMES; ++k) if (nrec < KEEP) rec[nrec++] = out_l[k] + out_r[k];
    }
}
static int gates(int p) { int n = 0; for (int i = 0; i < NVOICE; ++i) n += trk[p].v[i].active && trk[p].v[i].gate; return n; }
static voice_t *of(int p, int note)
{
    for (int i = 0; i < NVOICE; ++i) if (trk[p].v[i].active && trk[p].v[i].gate && trk[p].v[i].note == note) return &trk[p].v[i];
    return 0;
}
static void quiet(int p) { trk_all_off(&trk[p]); for (int i = 0; i < NVOICE; ++i) trk[p].v[i].active = trk[p].v[i].gate = 0; run(20); }
static float tone(const float *x, int n, float hz)              /* its fundamental, a Hann window */
{
    float a = 0, b = 0;
    for (int i = 0; i < n; ++i) {
        float w = 0.5f - 0.5f * cosf(6.2831853f * (float)i / (float)n), q = 6.2831853f * hz * (float)i / 44100.0f;
        a += w * x[i] * cosf(q); b += w * x[i] * sinf(q);
    }
    return sqrtf(a * a + b * b) / (float)n * 4;
}
static void set(int p, int l, int snd, int role, int g)
{
    sa_g.s.code[l].sound = sa_g.ed[l].sound = (uint16_t)snd;
    sa_role_set(&sa_g.s, p, role);
    sa_g.s.glide[p] = sa_glide_as(&sa_g.s, p, g);
    sa_u.changed = sa_u.force = true;
    run(24);
}
int main(void)
{
    web_nor_erase();
    web_boot();
    run(400);
    sa_settings *s = &sa_g.s;
    s->reverb = s->delay = 0;
    static const int LO[3] = {-100, 0, -100}, HI[3] = {100, 100, 0}, RO[3] = {SA_RO_LEAD, SA_RO_CHORDS, SA_RO_BASS};
    for (int p = 0; p < 3; ++p) {                            /* each role's range, and what is not its own: OFF */
        sa_role_set(s, p, RO[p]);
        CHECK(sa_glide_lo(s, p) == LO[p] && sa_glide_hi(s, p) == HI[p], "part %d: %d..%d", p, sa_glide_lo(s, p), sa_glide_hi(s, p));
        for (int g = -120; g <= 120; ++g) {
            int want = g < LO[p] ? LO[p] : g > HI[p] ? HI[p] : g;
            s->glide[p] = sa_glide_as(s, p, g);
            CHECK(sa_glide(s, p) == want, "part %d: %d is %d", p, g, sa_glide(s, p));
        }
    }
    s->glide[1] = 40; s->glide[2] = 140;
    CHECK(!sa_glide(s, 1) && !sa_glide(s, 2), "SOLO on CHORDS, POLY on BASS: OFF");
    s->glide[0] = 40;
    CHECK(sa_glide(s, 0) == -40, "a groove of before: SOLO, as it was");
    int l = sa_part_layer(0), nsnd = 0, quietn = 0;
    for (int snd = 0; snd < SAS_NSOUNDS; ++snd) {
        int r = sas_of(snd)->role;
        if (sas_hidden(snd) || (r != SAS_R_KEYS && r != SAS_R_PAD && r != SAS_R_LEAD)) continue;
        nsnd++;
        float lvl[2] = {0, 0}, jump[2] = {0, 0}, near[2] = {0, 0}, rms[2] = {0, 0};
        for (int on = 0; on < 2; ++on) {
            set(0, l, snd, SA_RO_LEAD, on * 40);
            quiet(0);
            trk_note_on(&trk[0], 60, 100); run(100);
            trk_note_off(&trk[0], 60); run(1);
            nrec = 0;
            trk_note_on(&trk[0], 67, 100); run(260);         /* (POLY 40: 0.23 s) */
            for (int i = 1; i < nrec; ++i) { float d = fabsf(rec[i] - rec[i - 1]); if (d > jump[on]) jump[on] = d; }
            for (int i = 17000; i < 33000; ++i) rms[on] += rec[i] * rec[i];
            rms[on] = sqrtf(rms[on] / 16000);
            for (int c = -60; c <= 60; c += 5) {             /* the loudest near its pitch: how high */
                float a = tone(rec + 17000, 16000, 391.995f * powf(2, (float)c / 1200));
                if (a > lvl[on]) { lvl[on] = a; near[on] = (float)c; }
            }
            voice_t *v = of(0, 67);
            CHECK(!v || v->pitch_cur == 67 * 16, "%s: ends at %d", sas_of(snd)->name, v ? v->pitch_cur : 0);
        }
        const ofs_patch *pp = ofs_patch_of(&trk[0]);         /* (chorus and voices beat: their pitch by pitch_cur alone) */
        if (lvl[0] < 1e-4f && lvl[1] < 1e-4f) quietn++;
        else if (pp->engine == OFE_PM) CHECK(fabsf(near[1] - near[0]) <= 5, "%s: after the slide at %+.0f ct, without at %+.0f", sas_of(snd)->name, near[1], near[0]);
        if (rms[0] > 1e-4f || rms[1] > 1e-4f) CHECK(rms[1] > rms[0] * 0.2f && rms[1] < rms[0] * 5, "%s: after the slide %.5f, without %.5f", sas_of(snd)->name, rms[1], rms[0]);
        CHECK(jump[1] < jump[0] * 2 + 0.02f, "%s: a click, %.3f (%.3f without)", sas_of(snd)->name, jump[1], jump[0]);
        float mv[2];                                         /* and is heard to: not at its pitch yet, a slow one */
        for (int on = 0; on < 2; ++on) {
            set(0, l, snd, SA_RO_LEAD, on * 100);
            quiet(0);
            trk_note_on(&trk[0], 60, 100); run(100);
            trk_note_off(&trk[0], 60); run(1);
            nrec = 0;
            trk_note_on(&trk[0], 72, 100); run(80);
            mv[on] = 0;
            for (int h = 1; h <= 9; h += 2) mv[on] += tone(rec + 1500, 8000, 523.251f * (float)h);
        }
        if (mv[0] > 1e-4f && strcmp(sas_of(snd)->name, "MOTHERSHIP")) CHECK(   /* (that one: a wash, no clear pitch) */
            mv[1] < mv[0] * 0.75f, "%s: does not slide, %.5f (%.5f)", sas_of(snd)->name, mv[1], mv[0]);
        set(0, l, snd, SA_RO_LEAD, 40);
        quiet(0);                                            /* a chord into a chord: C E G, F A C */
        trk_note_on(&trk[0], 48, 100); trk_note_on(&trk[0], 52, 100); trk_note_on(&trk[0], 55, 100); run(150);
        trk_note_off(&trk[0], 48); trk_note_off(&trk[0], 52); trk_note_off(&trk[0], 55);
        static const int TO[3] = {53, 57, 60}, FROM[3] = {52, 55, 48};
        for (int i = 0; i < 3; ++i) trk_note_on(&trk[0], (uint32_t)TO[i], 100);
        CHECK(gates(0) == 3, "%s: %d notes of three", sas_of(snd)->name, gates(0));
        for (int i = 0; i < 3; ++i) { voice_t *v = of(0, TO[i]); CHECK(v && v->pitch_cur == FROM[i] * 16, "%s: %d from %d", sas_of(snd)->name, TO[i], v ? v->pitch_cur / 16 : 0); }
        run(20);
        for (int i = 0; i < 3; ++i) { voice_t *v = of(0, TO[i]); CHECK(v && v->pitch_cur > (FROM[i] < TO[i] ? FROM[i] : TO[i]) * 16 && v->pitch_cur < TO[i] * 16, "%s: %d under way", sas_of(snd)->name, TO[i]); }
        run(130);
        for (int i = 0; i < 3; ++i) { voice_t *v = of(0, TO[i]); CHECK(!v || v->pitch_cur == TO[i] * 16, "%s: %d there", sas_of(snd)->name, TO[i]); }
        quiet(0);
        for (int hand = 0; hand < 2; ++hand) {               /* ten by hand, then ten more */
            ofs_hand = 1;
            for (int i = 0; i < 10; ++i) trk_note_on(&trk[0], (uint32_t)(48 + 3 * i + hand), 100);
            ofs_hand = 0;
            run(40);
            if (!hand) for (int i = 0; i < 10; ++i) trk_note_off(&trk[0], (uint32_t)(48 + 3 * i));
        }
        for (int i = 0; i < NVOICE; ++i) if (trk[0].v[i].active && trk[0].v[i].gate) CHECK(abs((int)trk[0].v[i].pitch16 - trk[0].v[i].pitch_cur) <= 16 * 3, "%s: ten: %d from %d", sas_of(snd)->name, trk[0].v[i].note, trk[0].v[i].pitch_cur / 16);
        quiet(0);
        set(0, l, snd, SA_RO_LEAD, -40);                     /* SOLO: one */
        trk_note_on(&trk[0], 48, 100); trk_note_on(&trk[0], 52, 100); run(4);
        CHECK(gates(0) == 1, "%s: SOLO, %d notes", sas_of(snd)->name, gates(0));
        quiet(0);
    }
    int l1 = sa_part_layer(1);                               /* the CHORDS track */
    set(1, l1, s->code[l1].sound, SA_RO_CHORDS, 100);
    quiet(1);
    trk_note_on(&trk[1], 48, 100); trk_note_on(&trk[1], 52, 100); run(150);
    trk_note_off(&trk[1], 48); trk_note_off(&trk[1], 52);
    trk_note_on(&trk[1], 50, 100); trk_note_on(&trk[1], 60, 100); run(20);
    CHECK(gates(1) == 2 && of(1, 60) && of(1, 60)->pitch_cur < 60 * 16, "CHORDS: slides");
    {   /* (0.9.4) the USB cable out with keys and the pedal down: those notes let go, the TRS input's stay */
        web_usb_host(1);
        sa_u.started = true;
        sv_view(&sa_u, SV_V_LEAD);
        set(0, l, s->code[l].sound, SA_RO_LEAD, 0);
        quiet(0);
        web_midi(0x90, 60, 100); web_midi(0xB0, 64, 127); web_midi(0x90, 64, 100); web_midi(0x80, 64, 0);
        web_midi_trs(0x91, 67, 100);
        run(20);
        CHECK(gates(0) == 3, "held: %d of 3", gates(0));
        web_usb_host(0);
        run(20);
        CHECK(gates(0) == 1 && of(0, 67), "the cable out: %d held, the TRS one", gates(0));
        web_midi_trs(0x81, 67, 0);
        run(20);
        CHECK(!gates(0), "its release");
        web_usb_host(1);
        web_midi(0x90, 62, 100); run(10); web_midi(0x80, 62, 0); run(10);
        CHECK(!gates(0), "back in: no pedal left down");
    }
    gln_t = 0xFFFFFFF0u;                                     /* its clock past the end: chords as before */
    set(0, l, s->code[l].sound, SA_RO_LEAD, 40);
    quiet(0);
    trk_note_on(&trk[0], 60, 100); run(100); trk_note_off(&trk[0], 60);
    trk_note_on(&trk[0], 64, 100);
    CHECK(of(0, 64) && of(0, 64)->pitch_cur == 60 * 16, "over the clock's end: from 60");
    printf("%d sounds, %d of them without a fundamental\n", nsnd, quietn);
    puts(fails ? "GLIDE: FAILED" : "GLIDE: all pass");
    return fails != 0;
}
