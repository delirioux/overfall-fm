/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 delirioux */
/* MIDI LEARN, by Overfall's rules (its of_learn.h): up to ML_N of a controller's CCs, each on one control of one track,
 * whatever channel it comes on. MENU > MIDI, KNOB 3 arms it; the next knob turned that can be learned is the control,
 * the next CC is its. A learned CC no longer reaches the standard ones. The table is the main loop's, packed, kept with
 * the preferences; the audio's interrupt only reads it and notes what came (sa_fw.c sa_ml_in), the main loop turns the
 * setting (sv_ml_apply), so the screen, the saving and UNDO go by it as by a knob. Part of sa_ui.c */
enum { ML_NONE, ML_LEVEL, ML_MUTE, ML_CUT, ML_RESO, ML_DRIVE, ML_ENV, ML_GLIDE, ML_EF1, ML_EF2, ML_EF3, ML_PX, ML_PARAMS };

/* the CCs with a meaning of their own are never learned: bank select, mod, GLIDE (5, 65), data entry, expression, the
 * pedal, (N)RPN, the channel modes */
static bool ml_free_cc(int cc)
{
    return cc > 0 && cc < 120 && cc != 1 && cc != 5 && cc != 6 && cc != 11 && cc != 32 && cc != 38 && cc != 64 &&
           cc != 65 && (cc < 96 || cc > 101);
}
static bool sv_ml_ok(const sv_ml *m)               /* an entry that can be (a kept one read back, a control picked) */
{
    if (m->param == ML_NONE || m->param >= ML_PARAMS || m->part >= SA_PARTS) return false;
    bool dr = m->part == SA_PART_DRUMS, syn = m->part < SA_SYNTHS && !dr;
    if (m->param == ML_LEVEL || m->param == ML_MUTE) return true;
    if (m->param >= ML_EF1 && m->param <= ML_EF3) return m->part < SA_EFP;
    if (dr) return false;
    if (m->param == ML_GLIDE) return syn;
    if (m->param == ML_DRIVE) return m->part != SA_PART_ARP && m->part != SA_PART_SFX;
    if (m->param == ML_PX) {
        int nd = 0;
        return SA_PX_SLOT(m->part) >= 0 && sa_px_list(m->pid >> 8, &nd) && (m->pid & 255) < nd;
    }
    return true;
}
/* the table as kept: what is not a possible entry left out, the rest packed */
void sv_ml_load(sa_ui *u, const sv_ml *t)
{
    int n = 0;
    memset(u->ml, 0, sizeof u->ml);
    for (int i = 0; i < ML_N; ++i)
        if (sv_ml_ok(&t[i]) && ml_free_cc(t[i].cc)) u->ml[n++] = t[i];
}
static int sv_ml_count(const sa_ui *u) { int n = 0; while (n < ML_N && u->ml[n].param != ML_NONE) ++n; return n; }
static void sv_ml_cut(sa_ui *u, int i)             /* entry i out, the others up */
{
    SV_LOCK();
    for (int k = i; k < ML_N - 1; ++k) { u->ml[k] = u->ml[k + 1]; u->ml_last[k] = u->ml_last[k + 1]; }
    memset(&u->ml[ML_N - 1], 0, sizeof u->ml[0]);
    u->ml_last[ML_N - 1] = 0;
    u->ml_pend = u->ml_press = 0;                  /* (what came for the old places: gone) */
    SV_UNLOCK();
    u->ml_sel = sv_clampi(u->ml_sel, -1, sv_ml_count(u) - 1);
    u->changed = true;
    u->force = true;
}
/* track l's instrument changed by hand, or the track out (eng -1): the CCs on another engine's SOUND EDIT knobs go */
void sv_ml_drop(sa_ui *u, int part, int eng)
{
    for (int i = 0; i < ML_N;)
        if (u->ml[i].param == ML_PX && u->ml[i].part == part && u->ml[i].pid >> 8 != eng) sv_ml_cut(u, i); else ++i;
}
/* "BASS CUTOFF"; a SOUND EDIT knob whose name is there twice (an ENV's ATTACK, an OP): its page's name too */
static void sv_ml_name(const sa_ui *u, const sv_ml *m, char *o, int max)
{
    static const char *const N[ML_PARAMS] = {"-", "LEVEL", "MUTE", "CUTOFF", "RESO", "DRIVE", "ENV", "GLIDE",
                                             "EFFECT KNOB 2", "EFFECT KNOB 3", "EFFECT KNOB 4", ""};
    sv_cpy(o, sv_pname(u, m->part), max);
    sv_cat(o, " ", max);
    if (m->param != ML_PX) { sv_cat(o, N[m->param % ML_PARAMS], max); return; }
    int nd = 0, nr = 0, at = m->pid & 255, same = 0;
    const sa_pxd *d = sa_px_list(m->pid >> 8, &nd);
    const sa_pxrow *r = sa_px_rows(m->pid >> 8, &nr);
    if (!d || at >= nd) return;
    for (int i = 0; i < nd; ++i) same += sv_streq(d[i].name, d[at].name);
    for (int k = 0; same > 1 && k < nr; ++k)
        for (int j = 0; j < 4; ++j) if (r[k].p[j] == at) { sv_cat(o, r[k].title, max); sv_cat(o, " ", max); }
    sv_cat(o, d[at].name, max);
}
static void sv_ml_text(const sa_ui *u, int i, char *o, int max)   /* "CC 21  BASS CUTOFF" */
{
    char a[40];
    sv_cpy(o, "CC ", max);
    sv_fmt_int(a, u->ml[i].cc);
    sv_cat(o, a, max);
    sv_cat(o, "  ", max);
    sv_ml_name(u, &u->ml[i], a, sizeof a);
    sv_cat(o, a, max);
}
static void sv_ml_arm(sa_ui *u)                    /* MENU > MIDI's KNOB 3: HOME, for the control */
{
    sv_view(u, SV_V_HOME);
    u->ml_heard = 0;
    u->ml_state = ML_PICK;
    u->ml_sel = -1;
    u->force = true;
    sv_msg(u, "LEARN: TURN A KNOB");
}
static void sv_ml_off(sa_ui *u, const char *m) { u->ml_state = ML_OFF; u->ml_heard = 0; u->force = true; if (m) sv_msg(u, m); }
/* armed: KNOB i of the page open, the control learned (its card is there: the caller's); a track's only */
static void sv_ml_pick(sa_ui *u, int i)
{
    sv_ml m = {0, 0, ML_NONE, 0, 0};
    const sa_settings *s = &u->g->s;
    if (u->page == SV_PG_MAIN && u->hsel > 0 && !sv_add_on(u) && i == 1) {   /* (HOME, the track picked: LEVEL) */
        int v = sv_hview(u);
        m.part = (uint8_t)(v == SV_V_DRUMS ? (int)SA_PART_DRUMS : (int)s->code[sv_slot_of_view(v)].part);
        m.param = ML_LEVEL;
    } else if (u->page == SV_PG_MIXER && u->mixmute < 3 && (i == 0 || i == 3)) {
        int p = sv_mix_part(u);
        if (p >= 0) { m.part = (uint8_t)p; m.param = i ? ML_MUTE : ML_LEVEL; }
    } else if (u->page == SV_PG_LAYER && u->layer >= 0) {
        int pg = sv_page_now(u);
        bool dr = u->view == SV_V_DRUMS;
        m.part = (uint8_t)(dr ? (int)SA_PART_DRUMS : (int)s->code[u->layer].part);
        if (pg == SVP_EFFECT && i > 0) m.param = (uint8_t)(ML_EF1 + i - 1);
        else if (dr) ;                             /* (one drum's knobs: no) */
        else if (pg >= SVP_PX0) {
            int e = sv_px_eng(u), nr = 0;
            const sa_pxrow *r = sa_px_rows(e, &nr);
            if (r && pg - SVP_PX0 < nr && r[pg - SVP_PX0].p[i] >= 0) {
                m.param = ML_PX;
                m.pid = (uint16_t)(e << 8 | r[pg - SVP_PX0].p[i]);
            }
        } else if (pg == SVP_HOME) m.param = (uint8_t)(i == 0 ? ML_CUT : i == 1 ? ML_RESO : i == 2 ? ML_DRIVE : ML_ENV);
        else if (pg == SVP_TRACK && i == 1) m.param = ML_LEVEL;
        else if (pg == SVP_HAND && i == 2) m.param = ML_MUTE;
        else if (pg == SVP_INSTR && i == 3) m.param = ML_GLIDE;
    }
    if (!sv_ml_ok(&m)) { sv_msg(u, "THAT KNOB CAN'T BE LEARNED"); return; }
    bool again = u->ml_state == ML_WAIT && !memcmp(&m, &u->ml_new, sizeof m);
    u->ml_new = m;
    u->ml_heard = 0;
    u->ml_state = ML_WAIT;
    u->force = true;
    if (again) return;                             /* (the same one turned on: said already) */
    char t[40];
    sv_ml_name(u, &m, t, sizeof t);
    sv_cat(t, ": MOVE IT", sizeof t);             /* (the foot says LEARN) */
    sv_msg(u, t);
}
/* the CC that came while it waited: on the control picked */
void sv_ml_bind(sa_ui *u, int cc, int v)
{
    int at = -1, n = sv_ml_count(u);
    if (u->ml_state != ML_WAIT || !ml_free_cc(cc)) return;
    u->ml_new.cc = (uint8_t)cc;
    for (int i = 0; i < n; ++i) if (!memcmp(&u->ml[i], &u->ml_new, sizeof u->ml[0])) at = i;   /* (that one again) */
    if (at < 0 && n < ML_N) at = n;
    if (at < 0) { sv_ml_off(u, "16 LEARNED: CLEAR ONE FIRST"); return; }
    SV_LOCK();
    u->ml[at] = u->ml_new;
    u->ml_last[at] = (uint8_t)v;
    u->ml_pend &= (uint16_t)~(1u << at);
    u->ml_press &= (uint16_t)~(1u << at);
    SV_UNLOCK();
    char t[40];
    sv_ml_text(u, at, t, sizeof t);
    sv_ml_off(u, t);
    u->changed = true;
}
/* control m to v (0..127; MUTE: flipped). A track that is not there, a knob that does nothing on its sound: nothing */
static void sv_ml_set(sa_ui *u, const sv_ml *m, int v)
{
    sa_groove *g = u->g;
    sa_settings *s = &g->s;
    int p = m->part, l = p == SA_PART_DRUMS ? SA_L_DRUM0 : sa_part_layer(p), x = (v * 100 + 63) / 127;
    if (l < 0 || (p != SA_PART_DRUMS && s->code[l].type != SA_T_SYNTH)) return;
    sa_live *lv = &s->live[l];
    uint8_t *f = 0;
    switch (m->param) {
    case ML_LEVEL: f = sv_ch_level(s, p); break;
    case ML_MUTE:
        if (p == SA_PART_DRUMS) s->dmute = (uint8_t)!s->dmute; else sa_mute(g, l, !lv->mute);
        u->changed = u->force = true;
        return;
    case ML_CUT: if (sv_kn_on(s, l, SA_KN_CUT)) f = &lv->cut; break;
    case ML_RESO: if (sv_kn_on(s, l, SA_KN_RESO)) f = &lv->reso; break;
    case ML_DRIVE: f = &lv->drive; break;
    case ML_ENV: if (sv_kn_on(s, l, SA_KN_ENV)) f = &lv->env; break;
    case ML_GLIDE:                                 /* (SOLO and POLY: OFF in the middle, as on the screen; one: from 0) */
        if (!sa_glides(s, p)) return;
        x = sa_glide_as(s, p, !sa_glide_hi(s, p) ? -x : !sa_glide_lo(s, p) ? x : (v - 64) * 100 / 63);
        f = &s->glide[p];
        break;
    case ML_EF1: case ML_EF2: case ML_EF3:
        if (sa_ef(s, p) && (m->param == ML_EF3 || s->efv[p][2])) f = &s->efv[p][m->param - ML_EF1];
        break;
    case ML_PX: {
        int nd = 0, i = m->pid & 255, k = SA_PX_SLOT(p);
        const sa_pxd *d = sa_px_list(m->pid >> 8, &nd);
        if (k < 0 || !d || i >= nd || sas_of_engine(s->code[l].sound) != m->pid >> 8 || !sv_kn_on(s, l, i)) return;
        sv_px_own(s, l);
        x = 1 + (v * (sa_px_top(&d[i]) - 1) + 63) / 127;
        f = &s->px[k].v[i];
        break; }
    default: break;
    }
    if (!f || *f == x) return;
    *f = (uint8_t)x;
    u->changed = u->force = true;
}
/* from the main loop: entry i's controller at v (its MUTE: pressed) */
void sv_ml_turn(sa_ui *u, const sv_ml *m, int v)
{
    sv_snap w;
    sv_un_begin(u, false);
    sv_snap_take(&u->g->s, &w);
    sv_ml_set(u, m, v);
    sv_snap_note(u, &w);
    sv_un_note(u);
}
