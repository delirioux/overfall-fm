/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM screen and controls (sa_ui.h; 0.7: the fixed layers, FX's pages), drawn with Felucca's gfx.c in the family's frame. Included after gfx.c (the
 * firmware's felucca.c unit through sa_fw.c, or tests/sa_ui_test.c). Needs sa_sounds.h before it.
 *
 * The previews run the layer engine's query, which shares its buffers with the audio's bar line: SV_LOCK() and
 * SV_UNLOCK() hold the audio off around them (the glue defines them; the host leaves them empty). */
#include "sa_ui.h"
#include "sa_version.h"
#include "sa_px.h"
#include "ui_icons.h"

#ifndef SV_LOCK
#define SV_LOCK() ((void)0)
#define SV_UNLOCK() ((void)0)
#endif

#define SV_HEAD 24
#define SV_CARD_Y 28
#define SV_CARD_W 57
#define SV_CARD_H 44
#define SV_CARD_X(c) (3 + 59 * (int32_t)(c))
#define SV_PANEL_Y 76
#define SV_PANEL_H 122
#define SV_FOOT_Y 202
#define SV_FOOT_H 38
#define SV_MENU_HOLD_MS 600

static int sv_clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void sv_panel_diag(sa_ui *u);
/* (Overfall FM) the scales in the order the knobs turn them: MINOR, MAJOR, then the minor modes, darker, and LYDIAN */
static const uint8_t SV_SC_ORD[SA_SCALES] = {SA_SC_MINOR, SA_SC_MAJOR, SA_SC_DORIAN, SA_SC_PHRYGIAN, SA_SC_LYDIAN};
static int sv_sc_pos(int sc) { for (int i = 0; i < SA_SCALES; ++i) if (SV_SC_ORD[i] == sc) return i; return 0; }
static int sv_sc_turn(int sc, int d)
{
    int p = sv_sc_pos(sc) + d;
    return SV_SC_ORD[p < 0 ? 0 : p > SA_SCALES - 1 ? SA_SCALES - 1 : p];
}
static int sv_wrap(int v, int n) { return n > 0 ? ((v % n) + n) % n : 0; }
static void sv_cpy(char *d, const char *s, unsigned n)
{
    unsigned i = 0;
    for (; s[i] && i + 1 < n; ++i) d[i] = s[i];
    d[i] = 0;
}
static void sv_cat(char *d, const char *s, unsigned n)
{
    unsigned k = 0;
    while (d[k]) ++k;
    sv_cpy(d + k, s, n > k ? n - k : 0);
}
static void sv_fmt_int(char *d, int v)
{
    char b[12];
    int k = 0, neg = v < 0;
    unsigned uv = neg ? (unsigned)-v : (unsigned)v;
    do { b[k++] = (char)('0' + uv % 10); uv /= 10; } while (uv && k < 11);
    int j = 0;
    if (neg) d[j++] = '-';
    while (k) d[j++] = b[--k];
    d[j] = 0;
}
static uint32_t sv_hash(uint32_t h, const char *s)
{
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}
static uint32_t sv_hashb(uint32_t h, const void *p, unsigned n)
{
    const uint8_t *b = (const uint8_t *)p;
    while (n--) h = (h ^ *b++) * 16777619u;
    return h;
}
static int32_t sv_icon_cell(uint32_t *size, uint32_t id)
{
    const uint8_t *idx = *size == 24u ? AI24_IDX : *size == 16u ? AI16_IDX : AI12_IDX;
    if (id >= ICON_COUNT)
        return -1;
    if (idx[id] == 0xFFu) {
        if (*size == 12u || AI12_IDX[id] == 0xFFu)
            return -1;
        *size = 12u;
        idx = AI12_IDX;
    }
    return idx[id];
}
static int32_t sv_icon_mid(int32_t x, int32_t cy, uint32_t size, uint32_t id, uint16_t fg, uint16_t bg)
{
    uint32_t sz = size;
    int32_t k = sv_icon_cell(&sz, id), y0, y1;
    if (k < 0)
        return 0;
    if (sz == 24u) {
        uint32_t v = AI24_INK[k];
        y0 = (int32_t)(v >> 8 & 255u);
        y1 = (int32_t)(v >> 24 & 255u);
    } else {
        uint32_t v = sz == 16u ? AI16_INK[k] : AI12_INK[k];
        y0 = (int32_t)(v >> 4 & 15u);
        y1 = (int32_t)(v >> 12 & 15u) + 1;
    }
    int32_t y = cy - HALF_UP(y1 - y0) - y0;
    cv_alpha_hc(x, y, sz, sz, sz == 24u ? AI24_DATA + AI24_OFF[k] : sz == 16u ? AI16_DATA + AI16_OFF[k] :
                AI12_DATA + AI12_OFF[k], AI_HC, ramp(fg, bg));
    GFX_HOOK_TEXT(x, y + cv_oy, x + (int32_t)sz, y + cv_oy + (int32_t)sz, "icon", 4u);
    return (int32_t)sz;
}

/* ---- the cards ---------------------------------------------------------------------------------------------- */
typedef struct { char label[12], val[20]; int ratio; bool pend, off, name, dim; } sv_card;   /* name: a sound's name (cut if
                                                                                  * long); dim: greyed, not to be turned */
static void sv_card_num(sv_card *c, const char *label, int v, int lo, int hi)
{
    sv_cpy(c->label, label, sizeof c->label);
    sv_fmt_int(c->val, v);
    c->ratio = hi > lo ? (v - lo) * 1000 / (hi - lo) : -1;
    c->pend = c->off = c->name = c->dim = false;
}
static void sv_card_txt(sv_card *c, const char *label, const char *val, int ratio, bool pend)
{
    sv_cpy(c->label, label, sizeof c->label);
    sv_cpy(c->val, val, sizeof c->val);
    c->ratio = ratio;
    c->pend = pend;
    c->off = c->name = c->dim = false;
}
static void sv_card_off(sv_card *c)
{
    memset(c, 0, sizeof *c);
    c->off = true;
    c->ratio = -1;
}

static void sv_draw_card(sa_ui *u, int i, const sv_card *c)
{
    bool hot = u->hot == i && u->hot_ms > 0;
    uint16_t lc = c->dim ? T_DIM : hot || c->pend ? T_ACCENT : T_MID, vc = c->dim ? T_DIM : hot || c->pend ? T_ACCENT : T_THEME;
    uint32_t sig = sv_hash(sv_hash(2166136261u + (uint32_t)i * 7u + ux.gen * 131u + (uint32_t)hot * 3u +
                                   (uint32_t)c->pend * 5u + (uint32_t)c->off * 11u + (uint32_t)c->dim * 13u + (uint32_t)u->page * 977u,
                                   c->label),
                           c->val) + (uint32_t)(c->ratio + 1) * 31u;
    if (!u->force && sig == u->sig_card[i])
        return;
    u->sig_card[i] = sig;
    cv_begin(SV_CARD_W, SV_CARD_H, T_BG);
    cv_rrect(0, 0, SV_CARD_W, SV_CARD_H, 4, c->pend ? T_ACCENT : T_SURF, T_BG);
    if (c->pend)                                   /* waiting for REC: an outline in the second colour */
        cv_rrect(2, 2, SV_CARD_W - 4, SV_CARD_H - 4, 3, T_SURF, T_ACCENT);
    if (c->off) {
        cv_rect(0, 0, SV_CARD_W, SV_CARD_H, T_BG);  /* (Overfall FM) a setting that does nothing here: hidden */
    } else {
        cv_text_fit(5, 3, &AF_S, c->label, lc, T_SURF, SV_CARD_W - 8);
        const aafont_t *vf = text_w(&AF_M, c->val) <= SV_CARD_W - 8 ? &AF_M : &AF_S;
        if (c->name) cv_free_text(5, vf == &AF_M ? 17 : 19, vf, c->val, vc, T_SURF, SV_CARD_W - 8);
        else cv_text_fit(5, vf == &AF_M ? 17 : 19, vf, c->val, vc, T_SURF, SV_CARD_W - 8);
        if (c->ratio >= 0) {
            int32_t w = SV_CARD_W - 10, r = sv_clampi(c->ratio, 0, 1000) * w / 1000;
            cv_rect(5, 37, w, 3, T_LINE);
            cv_rect(5, 37, r > 0 ? r : 1, 3, vc);
        }
    }
    cv_blit((uint32_t)SV_CARD_X(i), SV_CARD_Y);
}

/* ---- the layers ------------------------------------------------------------------------------------------------ */
static const char *const SV_VIEW_NAME[SV_VIEWS + 1] = {"HOME", "LEAD", "CHORDS", "BASS", "ARP", "SFX", "DRUMS", "TRACKS"};
static const char *const SV_WZ_NAME[SV_WZ_N] = {"STYLE", "KEY+TEMPO", "TRACKS", "CHORDS", "DONE"};   /* (STEP BY STEP) */
/* its CHORDS: the progressions, and MY CHORDS if the groove has some */
static int sv_wz_progs(const sa_ui *u) { return SA_PROGS + (u->g->s.harm.myn ? 1 : 0); }
static int sv_wz_ok(const sa_ui *u, int st);
/* (Overfall FM) HOME's rows, in Overfall's order: GROOVE on top (HOME itself), then the tracks the groove has (DRUMS BASS
 * CHORDS LEAD ARP SFX, none of them always there: a groove is built up track by track, on the GROOVE's ADD TRACK page).
 * PRESETS turns through them, on HOME the row picked, on a track the tracks' pages */
#define SV_ROWS (1 + SA_TRACKS)
static const uint8_t SV_TK_VIEW[SA_TRACKS] = {SV_V_DRUMS, SV_V_BASS, SV_V_CHORD, SV_V_LEAD, SV_V_ARP, SV_V_SFX};
static const uint8_t SV_TK_PART[SA_TRACKS] = {SA_PART_DRUMS, 2, 1, 0, SA_PART_ARP, SA_PART_SFX};   /* (a track's part) */
static int sv_track_of_view(int v)
{
    for (int t = 0; t < SA_TRACKS; ++t) if (SV_TK_VIEW[t] == v) return t;
    return -1;
}
static int sv_rows(const sa_ui *u, int *out)
{
    int n = 0;
    out[n++] = SV_V_HOME;
    for (int t = 0; t < SA_TRACKS; ++t)
        if (sa_track_in(u->g, t)) out[n++] = SV_TK_VIEW[t];
    return n;
}
static int sv_nrows(const sa_ui *u) { int r[SV_ROWS]; return sv_rows(u, r); }
static int sv_row_view(const sa_ui *u, int i) { int r[SV_ROWS], n = sv_rows(u, r); return r[i < 0 ? 0 : i >= n ? n - 1 : i]; }
static int sv_ord_of(const sa_ui *u, int v)       /* a view's row (not there: 0) */
{
    int r[SV_ROWS], n = sv_rows(u, r);
    for (int i = 0; i < n; ++i)
        if (r[i] == v) return i;
    return 0;
}
static int sv_hview(const sa_ui *u) { return sv_row_view(u, u->hsel); }   /* HOME's row picked: its view */
/* (Overfall FM) HOME, DRUMS picked: the drum key k plays, a row of the kit each (k % SA_DROWS, whatever the octave) */
static int sv_key_dv(const sa_groove *g, int k)
{
    static const uint8_t DEF[SA_DROWS] = {SA_DV_KICK, SA_DV_SNARE, SA_DV_CLAP, SA_DV_HAT, SA_DV_TOM, SA_DV_RIM,
                                          SA_DV_CONGA};   /* (a row not in the groove: its usual drum) */
    const sa_code *c = &g->s.code[SA_L_DRUM0 + k % SA_DROWS];
    return c->type == SA_T_DRUM ? c->sound : DEF[k % SA_DROWS];
}
static bool sv_home_plain(const sa_ui *u) { return u->page == SV_PG_MAIN && u->home2 == 0; }
static bool sv_add_on(const sa_ui *u) { return u->page == SV_PG_MAIN && u->home2 == 4; }   /* the GROOVE's ADD TRACK */
static bool sv_htrack(const sa_ui *u)             /* HOME, a track's row picked (not the GROOVE, not TRACKS) */
{
    int v = sv_hview(u);
    return u->page == SV_PG_MAIN && u->home2 != 3 && u->home2 != 4 && v != SV_V_HOME;
}
static int sv_view_of_layer(int l)                /* (Overfall FM) a synth layer's view (a drum row: DRUMS) */
{
    return l == SA_L_LEAD ? SV_V_LEAD : l == SA_L_CHORD ? SV_V_CHORD : l == SA_L_BASS ? SV_V_BASS : l == SA_L_ARP ? SV_V_ARP
         : l == SA_L_SFX ? SV_V_SFX : SV_V_DRUMS;
}
static bool sv_midi_in_used(const sa_ui *u, int ch, int but)   /* a track's other than part but */
{
    for (int p = 0; p < SA_PARTS; ++p) if (p != but && u->midi_in[p] == ch) return true;
    return false;
}
static int sv_slot_of_view(int v)
{
    return v == SV_V_LEAD ? SA_L_LEAD : v == SV_V_CHORD ? SA_L_CHORD : v == SV_V_ARP ? SA_L_ARP : v == SV_V_SFX ? SA_L_SFX
                                                                                                      : SA_L_BASS;
}
static bool sv_on_layer(const sa_ui *u) { return u->page == SV_PG_LAYER || u->page == SV_PG_EDIT; }
static bool sv_synth_view(const sa_ui *u) { return sv_on_layer(u) && u->view >= SV_V_LEAD && u->view <= SV_V_SFX; }
static bool sv_drum_view(const sa_ui *u) { return sv_on_layer(u) && u->view == SV_V_DRUMS; }
/* (Overfall FM) the MIXER's channels: the parts, LEAD CHORD BASS DRUMS ARP SFX (a bit each in SOLO) */
/* (Overfall FM, as Overfall's) a synth track's ROLE: its name and colour (DRUMS: its own) */
static const char *const SV_RO_NAME[SA_ROS] = {"", "BASS", "CHORDS", "PAD", "LEAD", "PLUCK", "ARP", "SFX"};
#define SV_ADDS SA_ROS                            /* ADD TRACK's rows: DRUMS, then each ROLE (SA_RO_BASS ..) */
static int sv_add_slot(const sa_ui *u, int a);
static const uint16_t SV_RO_COL[SA_ROS] = {0xC3C6u, 0xC1C7u, 0x2D33u, 0x6B5Du, 0x4D2Bu, 0xED45u, 0x92DBu, 0x5D5Cu};
/* ... and on the looks for colour blindness (PROTAN DEUTAN TRITAN, 31 apart or more as each sees them; MONO greys) */
static const uint16_t SV_RO_CB[4][SA_ROS] = {
    {0xA300u, 0xC208u, 0x2514u, 0x431Cu, 0x6610u, 0xE608u, 0xC010u, 0x451Cu},
    {0xE710u, 0xC104u, 0x6618u, 0x631Cu, 0x6610u, 0xE500u, 0x630Cu, 0x651Cu},
    {0xE408u, 0xC104u, 0x671Cu, 0x8318u, 0xA60Cu, 0xE608u, 0xC21Cu, 0x4414u},
    {0xFFDFu, 0x6B4Du, 0xB596u, 0x8C51u, 0xDEDBu, 0xC618u, 0x9CD3u, 0x7BCFu}};
static uint16_t sv_ro_col(const sa_ui *u, int r)
{
    uint32_t p = u->g->s.palette % NPALETTES;
    return p >= UI_CVD_INDEX && p - UI_CVD_INDEX < 4u ? SV_RO_CB[p - UI_CVD_INDEX][r] : SV_RO_COL[r];
}
static int sv_view_part(int v)                     /* a view's part (-1: HOME, TRACKS) */
{
    return v == SV_V_LEAD ? 0 : v == SV_V_CHORD ? 1 : v == SV_V_BASS ? 2 : v == SV_V_DRUMS ? SA_PART_DRUMS :
           v == SV_V_ARP ? SA_PART_ARP : v == SV_V_SFX ? SA_PART_SFX : -1;
}
static const char *sv_pname(const sa_ui *u, int p)
{
    return p == SA_PART_DRUMS ? "DRUMS" : (unsigned)p < SA_PARTS ? SV_RO_NAME[sa_role(&u->g->s, p)] : "";
}
/* (the MIXER's columns, 38 px with six tracks: DRUMS and CHORDS whole when they fit, else short) */
static const char *sv_pshort(const sa_ui *u, int p, int32_t w)
{
    const char *n = sv_pname(u, p);
    return text_w(&AF_S, n) <= w ? n : n[0] == 'D' ? "DRM" : n[0] == 'C' ? "CHD" : n[0] == 'P' && n[1] == 'L' ? "PLK" : n;
}
static uint16_t sv_pcol(const sa_ui *u, int p)
{
    return p == SA_PART_DRUMS || (unsigned)p >= SA_PARTS ? sv_ro_col(u, 0) : sv_ro_col(u, sa_role(&u->g->s, p));
}
static const char *sv_vname(const sa_ui *u, int v)
{
    int p = sv_view_part(v);
    return p >= 0 ? sv_pname(u, p) : SV_VIEW_NAME[v];
}
static uint8_t *sv_ch_level(sa_settings *s, int p) { return p == SA_PART_DRUMS ? &s->dvol : &s->live[sa_part_layer(p)].level; }
static bool sv_ch_mute(const sa_settings *s, int p) { return p == SA_PART_DRUMS ? s->dmute : s->live[sa_part_layer(p)].mute; }
/* (Overfall FM) the MIXER, as Overfall's: a track a column, the tracks in the groove (HOME's order); the one picked, its part (-1: none) */
static int sv_mix_tracks(const sa_groove *g, uint8_t *tk)
{
    int n = 0;
    for (int t = 0; t < SA_TRACKS; ++t) if (sa_track_in(g, t)) tk[n++] = (uint8_t)t;
    return n;
}
static int sv_mix_part(sa_ui *u)
{
    uint8_t tk[SA_TRACKS];
    int n = sv_mix_tracks(u->g, tk);
    if (!n) return -1;
    for (int j = 0; j < n; ++j) if (tk[j] == u->mix_off) return SV_TK_PART[tk[j]];
    u->mix_off = tk[0];                            /* (the one picked gone: the first) */
    return SV_TK_PART[tk[0]];
}
static int sv_mix_state(const sa_groove *g, int p)   /* KNOB 4: 0 ON, 1 MUTE, 2 SOLO */
{
    return (g->solo >> p) & 1u ? 2 : sv_ch_mute(&g->s, p) ? 1 : 0;
}
/* the code the screen edits (the copy) and what plays */
static sa_code *sv_ed(sa_ui *u) { return &u->g->ed[sv_clampi(u->layer, 0, SA_LAYERS - 1)]; }
static const sa_code *sv_live(const sa_ui *u) { return &u->g->s.code[sv_clampi(u->layer, 0, SA_LAYERS - 1)]; }
static const char *sv_layer_name(const sa_ui *u, int l)
{
    const sa_groove *g = u->g;
    const sa_code *c = g->ed[l].type != SA_T_NONE ? &g->ed[l] : &g->s.code[l];
    if (c->type == SA_T_NONE) return "-";
    if (c->type == SA_T_DRUM && c->amode % SA_DVARS) {   /* a drum's variation: CLAP TIGHT */
        static char nb[4][24];
        static int at;
        char *b = nb[at++ & 3];
        sv_cpy(b, sa_dv_name(c->sound), 24);
        sv_cat(b, " ", 24);
        sv_cat(b, sa_dvar_name(sa_dv_row(c->sound), c->amode % SA_DVARS), 24);
        return b;
    }
    return sas_name(c->type, c->sound);
}

/* DRUMS' rows: seven, always there (KICK SNARE CLAP HATS TOMS RIM METAL), each on a drum channel of its own */
static int sv_drum_rows(const sa_ui *u, int *rows)
{
    (void)u;
    for (int r = 0; r < SA_DROWS; ++r) rows[r] = SA_L_DRUM0 + r;
    return SA_DROWS;
}
static int sv_drow_count(const sa_ui *u) { (void)u; return SA_DROWS; }
#define SV_STARTS 4                                /* (Overfall FM: GENERATE A GROOVE and LOAD A PATTERN gone; LOAD A
                                                    * GROOVE: MENU > SESSIONS; CONTINUE LAST GROOVE first) */
static void sv_msg(sa_ui *u, const char *m);
static void sv_edit_live(sa_ui *u);
/* a row's INSTR, turned: another drum of its channel, at once */
static void sv_instr_turn(sa_ui *u, int d)
{
    sa_groove *g = u->g;
    int l = u->layer;
    uint8_t list[SA_DVS];                          /* (each drum of the row, in its eight variations) */
    int n = sa_row_voices(l - SA_L_DRUM0, list), at = 0;
    for (int i = 0; i < n; ++i) if (list[i] == g->ed[l].sound) at = i * SA_DVARS + g->ed[l].amode % SA_DVARS;
    at = sv_clampi(at + d, 0, n * SA_DVARS - 1);
    g->ed[l].sound = g->s.code[l].sound = list[at / SA_DVARS];
    u->instr_chg |= (uint16_t)(1u << l);
    g->ed[l].amode = g->s.code[l].amode = (uint8_t)(at % SA_DVARS);
    sa_evolve_stale(g);                            /* (EVOLVE's turn written ahead: again, with this drum) */
    g->sound_sig++;                                /* (no message: the card names it) */
}
static void sv_drum_sync(sa_ui *u)               /* the row picked: its slot */
{
    int rows[SA_LAYERS], n = sv_drum_rows(u, rows), total = sv_drow_count(u);
    u->drow = sv_clampi(u->drow, 0, total > 0 ? total - 1 : 0);
    u->layer = u->drow < n ? rows[u->drow] : -1;
}

/* (Overfall FM) a FEEL setting the composer, for this track's ROLE, makes no difference a listener hears with
 * (tools/sa_sweep.c: under -30 dB on the mix, the part written again): not shown there (shown on the tracks where it
 * is heard). PAD's composer goes by none of DENSITY, ENERGY, SWING, CMPLX, MOOD */
/* (0.7) does SOUND's knob (SA_KN_CUT RESO ENV) or SOUND EDIT's parameter i do anything on layer l's sound as it is now? */
static bool sv_kn_on(const sa_settings *s, int l, int i)
{
    const sa_code *c = &s->code[sv_clampi(l, 0, SA_LAYERS - 1)];
    int k = SA_PX_SLOT(c->part), e = sas_of_engine(c->sound), nd = 0;
    if (c->type != SA_T_SYNTH || e < 0) return true;
    const sa_pxd *d = sa_px_list(e, &nd);
    /* (asked many times a frame: the values worked out once, till the sound or an edit changes) */
    static float v[SA_PX_N] __attribute__((section(".pool")));
    static uint8_t ed[SA_PX_N] __attribute__((section(".pool")));
    static int was;                                /* (the sound + 1) */
    bool same = was == c->sound + 1;
    for (int j = 0; j < SA_PX_N; ++j) {
        uint8_t b = k >= 0 && j < nd && s->px[k].snd == c->sound ? s->px[k].v[j] : 0;
        if (same && ed[j] == b) continue;
        ed[j] = b;
        v[j] = j >= nd ? 0.0f : b ? sa_px_val(&d[j], b) : sv_px_preset(c->sound, j);
    }
    was = c->sound + 1;
    return sa_px_on(e, v, s->live[sv_clampi(l, 0, SA_LAYERS - 1)].env, i);
}
static bool sv_px_row_on(const sa_settings *s, int l, const sa_pxrow *r)   /* a page of SOUND EDIT: any knob on it */
{
    for (int j = 0; j < 4; ++j) if (r->p[j] >= 0 && sv_kn_on(s, l, r->p[j])) return true;
    return false;
}
static bool sv_feel_heard(const sa_settings *s, int part, int f)
{
    if (f == SA_FL_BRIGHT && part != SA_PART_DRUMS)      /* (a bell, a mallet: nothing to brighten) */
        for (int l = 0; l < SA_LAYERS; ++l)
            if (s->code[l].type == SA_T_SYNTH && s->code[l].part == part) return sv_kn_on(s, l, SA_KN_CUT);
    int ro = part == SA_PART_DRUMS ? -1 : sa_role(s, part);
    switch (f) {
    case SA_FL_DENSITY: return ro != SA_RO_ARP && ro != SA_RO_PAD;
    case SA_FL_ENERGY: return ro != -1 && ro != SA_RO_ARP && ro != SA_RO_SFX && ro != SA_RO_PAD && ro != SA_RO_PLUCK;
    case SA_FL_SWING: return ro != SA_RO_LEAD && ro != SA_RO_SFX && ro != SA_RO_PAD && ro != SA_RO_PLUCK;
    case SA_FL_COMPLEX: return ro != SA_RO_CHORDS && ro != SA_RO_ARP && ro != SA_RO_PAD;
    case SA_FL_MOOD: return ro != -1 && ro != SA_RO_BASS && ro != SA_RO_CHORDS && ro != SA_RO_ARP && ro != SA_RO_PAD;
    default: return true;
    }
}
static int sv_track_part(const sa_ui *u);
/* (Overfall FM) FEEL: the feels heard on the track open, in order (the others not shown at all); the count. Four or
 * fewer: one page */
static int sv_feel_list(const sa_ui *u, int *out)
{
    int n = 0;
    for (int f = 0; f < 8; ++f)
        if (sv_feel_heard(&u->g->s, sv_track_part(u), f)) out[n++] = f;
    return n;
}

/* a layer's pages, in FX's order */
/* (Overfall FM) a track's pages in Overfall's order: TRACK, SOUND, ARP and GATE, the place (PAN, PAN 3D, PUMP), FEEL
 * (the modifiers), MANUAL (with TYPE and MUTE). DRUMS: TRACK (the row, its drum, its level and accent), SOUND (the
 * kit), FEEL, MANUAL */
/* (Overfall FM) SOUND's edits (sa_px.h): the engine of the track's sound (0 ANALOG .. 4 TAPE; -1 none: drums, another
 * kind), its slot (LEAD CHORD BASS ARP SFX) */
static int sv_px_eng(const sa_ui *u)
{
    const sa_code *c = &u->g->s.code[sv_clampi(u->layer, 0, SA_LAYERS - 1)];
    if (u->view == SV_V_DRUMS || c->type != SA_T_SYNTH || SA_PX_SLOT(c->part) < 0) return -1;
    return sas_of_engine(c->sound);
}
#define SV_MAXPAGES 22                            /* (a track has 11 pages now: every array sv_pages fills is this long) */
static const char *const SV_EF_NAME[SA_EFS] = {"OFF", "SOFT", "HARD", "FOLD", "FUZZ", "CRUSH", "PHASER", "FLANGE", "CHORUS"};
static int sv_ef_part(const sa_ui *u) { return u->view == SV_V_DRUMS ? SA_PART_DRUMS : sv_clampi(sv_live(u)->part, 0, SA_EFP - 1); }
static int sv_pages(const sa_ui *u, int *p)
{
    int n = 0, fls[8];
    if (u->view == SV_V_DRUMS && u->sedit) {       /* (Overfall FM) DRUM EDIT, as fm1-loom's: STEPS, KIT */
        p[n++] = SVP_DSTEPS;
        p[n++] = SVP_DKIT;
        return n;
    }
    if (u->view == SV_V_DRUMS) {
        p[n++] = SVP_HOME;
        p[n++] = SVP_KIT;                          /* (its SOUND; SEQ: DRUM EDIT) */
        p[n++] = SVP_EFFECT;
        p[n++] = SVP_SPACE;                        /* (no MOVE: a kit's movement hardly heard, -21..-23 dB) */
        p[n++] = SVP_FEEL;
        if (sv_feel_list(u, fls) > 4) p[n++] = SVP_FEEL2;
        p[n++] = SVP_HAND;
        return n;
    }
    if (u->sedit) {                                /* (Overfall FM) SOUND EDIT: the engine's own pages only */
        if (u->mine_sv) { p[0] = SVP_MINE; return 1; }   /* (0.9) SAVE */
        int nr = 0;
        const sa_pxrow *q = sa_px_rows(sv_px_eng(u), &nr);
        for (int r = 0; r < nr && r < 6; ++r)
            if (sv_px_row_on(&u->g->s, u->layer, &q[r])) p[n++] = SVP_PX0 + r;   /* (none of its knobs doing anything: no page) */
        if (n) return n;
    }
    p[n++] = SVP_TRACK;
    p[n++] = SVP_INSTR;                            /* (0.7) INSTRUMENT: by KIND and MOOD, as Overfall's SOUNDS */
    p[n++] = SVP_HOME;                             /* (SOUND; its engine's pages: SEQ, SOUND EDIT) */
    if (sv_live(u)->part < SA_EFP) p[n++] = SVP_EFFECT;   /* (ARP, SFX: none, no page) */
    p[n++] = SVP_ARP;
    p[n++] = SVP_GATE;
    p[n++] = SVP_LFO;                              /* (0.9) */
    p[n++] = SVP_SPACE;                            /* (Overfall FM: Siren Space, in place of PAN and PAN 3D; one page:
                                                    * MOVE and SPEED on it, DEPTH as each track has it) */
    p[n++] = SVP_PUMP;
    p[n++] = SVP_FEEL;
    if (sv_feel_list(u, fls) > 4) p[n++] = SVP_FEEL2;   /* (Overfall FM: the second only with more than four heard) */
    p[n++] = SVP_HAND;
    return n;
}
static int sv_page_now(const sa_ui *u)
{
    int p[SV_MAXPAGES], n = sv_pages(u, p);
    return p[sv_clampi(u->fx, 0, n - 1)];
}
static const char *const SV_LF_TO[SA_LFS] = {"OFF", "CUTOFF", "LEVEL", "PITCH"};
static const char *const SV_LF_RATE[SA_LFRS] = {"4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/8 T", "1/16"};
static const char *const SV_LF_SHAPE[SA_LFSS] = {"SINE", "TRI", "SAW UP", "SAW DN", "SQUARE", "RANDOM"};
static int sv_name_view;                           /* (the view sv_page_name names for: DRUMS' pages have their own) */
static int sv_name_eng = -1;                       /* (.. and the engine SOUND's rows are named by) */
static const char *sv_page_name(int pg)
{
    if (pg >= SVP_PX0) {
        int nr = 0;
        const sa_pxrow *r = sa_px_rows(sv_name_eng, &nr);
        return r && pg - SVP_PX0 < nr ? r[pg - SVP_PX0].title : "SOUND";
    }
    static const char *const N[] = {"SOUND", "SOUND", "ARP", "PAN", "GATE", "MOD", "MIX", "SOUND", "PAN 3D", "PUMP",
                                    "MANUAL", "TRACK", "FEEL", "FEEL 2", "SPACE", "MOVE", "STEPS", "KIT", "EFFECT", "INSTRUMENT",
                                    "LFO", "SAVE"};
    if (sv_name_view == SV_V_DRUMS && pg == SVP_HOME) return "TRACK";
    return N[sv_clampi(pg, 0, 21)];
}
/* REC on a synth layer, off GATE: the steps take the cards and the panel */
static bool sv_steps_on(const sa_ui *u)
{
    return sv_synth_view(u) && u->page == SV_PG_EDIT;   /* (the keys change a pattern only in EDIT) */
}

/* the sounds of a type (SAS_R_*) a part takes (sas_fits), in the table's order */
static const sa_settings *sv_roles_s;              /* (Overfall FM) the groove whose tracks' ROLEs pick the sounds (sv_init) */
/* (Overfall FM) the sounds in an order by how they sound: by engine (ANALOG, WAVETABLE, FM, PHYSICAL, TAPE, the
 * rest), within it from dark and soft to bright and hard (the filter or the brightness 70 %, the attack 30 %), from the
 * patches themselves; worked out once */
static float sv_log2f(float x);
static float sv_snd_key(int k)
{
    int e = sas_of_engine(k), fam = e == 0 ? 0 : e == 3 ? 1 : e == 1 ? 2 : e == 2 ? 3 : e == 4 ? 4 : 5;
    float br = 0.5f, att = -1.0f, hard;
    if (e == 0 || e == 3) {
        float fc = sv_px_preset(k, 7);
        br = sv_log2f((fc < 40.0f ? 40.0f : fc) / 40.0f) / 8.81f;   /* (40 Hz .. 18 kHz) */
        if (e == 0) br += 0.2f * sv_px_preset(k, 9);                 /* (DRIVE) */
        att = sv_px_preset(k, e == 0 ? 15 : 10);
    } else if (e == 1) {
        br = 0.8f * (sv_px_preset(k, 8) + sv_px_preset(k, 9) + sv_px_preset(k, 10)) / 3.0f + 0.2f * sv_px_preset(k, 1);
        att = sv_px_preset(k, 19);
    } else if (e == 2) br = sv_px_preset(k, 1);
    else if (e == 4) { br = sv_px_preset(k, 1); att = sv_px_preset(k, 4); }
    if (e == 2) hard = sv_px_preset(k, 3);
    else if (att >= 0.0f) hard = 1.0f - sv_log2f((att < 0.001f ? 0.001f : att) / 0.001f) / 11.97f;   /* (1 ms .. 4 s) */
    else hard = 0.5f;
    br = br < 0.0f ? 0.0f : br > 1.0f ? 1.0f : br;
    hard = hard < 0.0f ? 0.0f : hard > 1.0f ? 1.0f : hard;
    return (float)fam * 10.0f + br * 0.7f + hard * 0.3f;
}
static const uint16_t *sv_snd_order(void)
{
    static uint16_t ord[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1] __attribute__((section(".pool")));
    static bool ok;
    if (!ok) {
        float key[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1];
        for (int i = 0; i < SAS_NSOUNDS; ++i) {   /* (insertion: the same key keeps the table's order) */
            float k = sv_snd_key(i);
            int j = i;
            while (j > 0 && key[j - 1] > k) { key[j] = key[j - 1]; ord[j] = ord[j - 1]; --j; }
            key[j] = k;
            ord[j] = (uint16_t)i;
        }
        ok = true;
    }
    return ord;
}
static int sv_sounds_of(int role, uint16_t *out, int part)
{
    int n = 0;
    const uint16_t *ord = sv_snd_order();
    for (int o = 0; o < SAS_NSOUNDS; ++o) {
        int i = ord[o];
        bool in = !sas_hidden(i);                  /* (hidden: only while a track has it) */
        for (int l = 0; l < SA_LAYERS && !in && sv_roles_s; ++l) in = sv_roles_s->code[l].type == SA_T_SYNTH && sv_roles_s->code[l].sound == i;
        if (in && sas_of(i)->role == role && sas_fits_r(part, sv_roles_s ? sa_role(sv_roles_s, part) : sa_role_def(part), i))
            out[n++] = (uint16_t)i;
    }
    return n;
}
/* (Overfall FM) every sound a part takes, type by type (LEAD: the leads, then the keys, then the pads) */
static int sv_sounds_for(int part, uint16_t *out)
{
    static const uint8_t ORD[SAS_ROLES] = {SAS_R_LEAD, SAS_R_BASS, SAS_R_KEYS, SAS_R_PAD, SAS_R_FX};
    int n = 0;
    for (int k = 0; k < SAS_ROLES; ++k) n += sv_sounds_of(ORD[k], out + n, part);
    return n;
}

/* (0.7) the INSTRUMENT page: the sounds layer l takes of the KIND and the MOOD picked. None here of both (another track):
 * of the KIND; none of it either: all. The filters as they act: *kind, *mood */
static int sv_ins_pick(const uint16_t *a, int n, int kind, int mood, uint16_t *out)
{
    int m = 0;
    for (int i = 0; i < n; ++i)
        if ((!kind || sas_kind(a[i]) == kind) && (!mood || sas_mood(a[i]) == mood)) { if (out) out[m] = a[i]; ++m; }
    return m;
}
static int sv_ins_now(const sa_ui *u, int l, uint16_t *out, int *kind, int *mood)
{
    int n = sv_sounds_for(u->g->s.code[l].part, out);
    *kind = u->ins_kind % SAS_KINDS;
    *mood = u->ins_mood % SAS_MOODS;
    if (!sv_ins_pick(out, n, *kind, 0, 0)) *kind = 0;
    if (!sv_ins_pick(out, n, *kind, *mood, 0)) *mood = 0;
    return sv_ins_pick(out, n, *kind, *mood, out);
}
static int sv_ins_list(const sa_ui *u, int l, uint16_t *out)
{
    int k, m;
    return sv_ins_now(u, l, out, &k, &m);
}
/* ---- (0.9) MINE (sa_ui.h) ---- */
static bool sv_same(const char *a, const char *b) { while (*a && *a == *b) ++a, ++b; return *a == *b; }   /* (no libc) */
static struct { uint32_t magic; uint16_t n, size; sv_mine_t m[SV_MINE + SV_MINE_NEW]; } sv_mine_box __attribute__((section(".pool")));
#define sv_mine sv_mine_box.m                       /* (the head: sa_fw.c's, as it stands in the flash) */
/* the plain ones: a dry sound each engine, everything else off (values as SOUND EDIT shows them, in its order) */
static void sv_mine_plain(void)
{
    static const struct { const char *base, *name; float v[SA_PX_N]; } P[SV_MINE_NEW] = {
        {"SOFT KEYS", "NEW ANALOG", {0, 0, 0, 0, 0, 0, 0, 6000, 0.1f, 0, 0, 0.001f, 0.3f, 0.5f, 0.2f, 0.003f, 0.3f, 0.8f, 0.15f}},
        {"E PIANO", "NEW FM", {1, 0, 0.3f, 1, 1, 1, 1, 1, 0.3f, 0, 0, 2, 1, 1, 1, 0.8f, 0.6f, 0.5f, 0.5f, 0.003f, 0.2f}},
        {"DIGI PLUCK", "NEW WAVE", {0, 0.3f, 0, 0, 0.5f, 1, 0, 9000, 0.05f, 0, 0.003f, 0.3f, 0.8f, 0.15f}},
        {"NYLON", "NEW STRING", {0, 0.5f, 0.5f, 0.4f, 0, 0, 3, 0.2f}},
        {"REEL STRINGS", "NEW TAPE", {0, 0.6f, 0.15f, 0, 0.01f, 0, 0.2f, 1}}};
    for (int k = 0; k < SV_MINE_NEW; ++k) {
        sv_mine_t *m = &sv_mine[SV_MINE + k];
        int b = sas_find(P[k].base), nd = 0;
        memset(m, 0, sizeof *m);
        if (b < 0) continue;
        const sa_pxd *d = sa_px_list(sas_of_engine(b), &nd);
        m->snd = (uint16_t)b;
        m->used = 1;
        for (int i = 0; i < nd && i < SA_PX_N; ++i) m->v[i] = (uint8_t)sa_px_byte(&d[i], P[k].v[i]);
        m->live[0] = 100; m->live[3] = 50;         /* (CUTOFF open, ENV as made) */
        sv_cpy(m->name, P[k].name, sizeof m->name);
    }
}
/* does one go on layer l: any track, but the FX sounds on SFX alone and nothing else there (sas_fix keeps it so) */
static bool sv_mine_fits(const sa_settings *s, int l, int i)
{
    int p = s->code[l].part, ro = sa_role(s, p), snd = sv_mine[i].snd;
    if (!sv_mine[i].used || s->code[l].type != SA_T_SYNTH || SA_PX_SLOT(p) < 0) return false;
    return ro == SA_RO_SFX ? sas_fits_r(p, ro, snd) : sas_of(snd)->role != SAS_R_FX;
}
static int sv_mine_list(const sa_settings *s, int l, uint8_t *out)
{
    int n = 0;
    for (int i = 0; i < SV_MINE + SV_MINE_NEW; ++i) if (sv_mine_fits(s, l, i)) out[n++] = (uint8_t)i;
    return n;
}
/* the one layer l plays, as it was saved (turned further in SOUND EDIT: none); -1 none */
static int sv_mine_of(const sa_ui *u, int l)
{
    const sa_settings *s = &u->g->s;
    const sa_code *c = &s->code[l];
    int k = SA_PX_SLOT(c->part), at;
    if (c->type != SA_T_SYNTH || k < 0 || s->px[k].snd != c->sound) return -1;
    at = u->mine_at[k] - 1;
    if (at >= 0 && at < SV_MINE + SV_MINE_NEW && sv_mine[at].used && sv_mine[at].snd == c->sound && !memcmp(sv_mine[at].v, s->px[k].v, SA_PX_N))
        return at;
    bool ed = false;                               /* (nothing edited: the instrument itself) */
    for (int i = 0; i < SA_PX_N; ++i) ed |= s->px[k].v[i] != 0;
    for (int i = 0; ed && i < SV_MINE + SV_MINE_NEW; ++i)
        if (sv_mine[i].used && sv_mine[i].snd == c->sound && !memcmp(sv_mine[i].v, s->px[k].v, SA_PX_N)) return i;
    return -1;
}
static const char *sv_sname(const sa_ui *u, int l)
{
    int i = sv_mine_of(u, l);
    return i >= 0 ? sv_mine[i].name : sas_of(u->g->s.code[l].sound)->name;
}
static bool sv_mine_on(const sa_ui *u, int l)      /* INSTRUMENT on KIND MINE, and something of it for this track */
{
    uint8_t a[SV_MINE + SV_MINE_NEW];
    return u->ins_kind == SAS_KINDS && sv_mine_list(&u->g->s, l, a) > 0;
}
/* KIND (or MOOD) turned: the next one with sounds for this track; the instrument stays till INSTR turns */
static void sv_ins_turn(sa_ui *u, int l, bool mood, int d)
{
    uint16_t a[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1];
    int k, m, n, top = mood ? SAS_MOODS : SAS_KINDS;
    bool mine = sv_mine_on(u, l);
    if (mine && (mood || d > 0)) return;           /* (0.9: MINE, KIND's last) */
    if (mine) { u->ins_kind = SAS_KINDS - 1; ++d; }
    (void)sv_ins_now(u, l, a, &k, &m);
    if (mine && !k) {                              /* (none of the last KIND here: the one before it) */
        n = sv_sounds_for(u->g->s.code[l].part, a);
        for (k = SAS_KINDS - 1; k > 0 && !sv_ins_pick(a, n, k, 0, 0); --k) ;
    }
    n = sv_sounds_for(u->g->s.code[l].part, a);
    int s0 = d > 0 ? d : -d;
    for (int s = s0; s > 0; --s)
        for (int x = (mood ? m : k) + (d > 0 ? 1 : -1); x >= 0 && x < top; x += d > 0 ? 1 : -1)
            if (sv_ins_pick(a, n, mood ? k : x, mood ? x : 0, 0)) { if (mood) m = x; else k = x; s0--; break; }
    uint8_t mi[SV_MINE + SV_MINE_NEW];
    if (!mood && d > 0 && s0 > 0 && sv_mine_list(&u->g->s, l, mi) > 0) k = SAS_KINDS;   /* (past the last: MINE) */
    u->ins_kind = (uint8_t)k;
    u->ins_mood = (uint8_t)m;
    u->force = true;
}

static uint16_t sv_ed_bits(sa_ui *u, int l);         /* (below: the copy's bar of a layer) */
static int sv_fills(const sa_ui *u);                 /* (below: EDIT's FILLs) */
static const char *sv_fill_name(const sa_ui *u, int f);
static int sv_now(const sa_groove *g) { return g->playing && g->tick >= 0 ? g->tick / SA_TPS : -1; }

/* (Overfall FM) a synth track's TRACK cards: INSTR (its type's list), VOLUME, TRANSPOSE, DENSITY (the part written again;
 * waits for SEQ: shown in the second colour). The track's page and HOME (the track picked) both show them */
static void sv_track_cards(sa_ui *u, int l, sv_card *c)
{
    sa_groove *g = u->g;
    const sa_code *lc = &g->s.code[l], *e = &g->ed[l];
    char t[24];
    uint16_t list[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1];
    int n = sv_sounds_for(lc->part, list), at = 0;
    for (int k = 0; k < n; ++k) if (list[k] == lc->sound) at = k;
    sv_card_txt(&c[0], "INSTR", sv_sname(u, l), n > 1 ? at * 1000 / (n - 1) : -1, false);
    c[0].name = true;
    sv_card_num(&c[1], "LEVEL", g->s.live[l].level, 0, 100);
    int tr = g->s.trans[sv_clampi(lc->part, 0, SA_SYNTHS - 1)];
    if (tr > 0) { t[0] = '+'; sv_fmt_int(t + 1, tr); } else sv_fmt_int(t, tr);
    sv_card_txt(&c[2], "TRANSP", t, (tr + 24) * 1000 / 48, false);
    if (sa_role(&g->s, lc->part) == SA_RO_BASS) {   /* (Overfall's knob 4 on a bass) BASS LINE */
        int bs = (int)SA_BASS_OF(&g->s);
        sv_card_txt(&c[3], "BASS LN", SAS_BS_NAME[bs % SA_BSS], bs * 1000 / (SA_BSS - 1), false);
    } else {   /* (Overfall FM) DENSITY: how many notes the composer writes (FEEL's; the part written again) */
        int dn = g->s.fl[sv_clampi(lc->part, 0, SA_PARTS - 1)][SA_FL_DENSITY] + 50;
        sv_card_num(&c[3], "DENSITY", dn, 0, 100);
        c[3].pend = memcmp(e, lc, sizeof *e) != 0;   /* (the part waiting for the next bar: the second colour) */
        if (!sv_feel_heard(&g->s, lc->part, SA_FL_DENSITY)) sv_card_off(&c[3]);   /* (a PAD: its part goes by none) */
    }
}

/* (Overfall FM) the part of the track open: its FEEL's row (LEAD CHORD BASS DRUMS) */
static int sv_track_part(const sa_ui *u)
{
    if (u->view == SV_V_DRUMS) return SA_PART_DRUMS;
    return sv_clampi(u->g->s.code[sv_clampi(u->layer, 0, SA_LAYERS - 1)].part, 0, SA_SYNTHS - 1);
}

/* a parameter's value as the card shows it */
static void sv_px_txt(const sa_pxd *d, float f, char *t, int n)
{
    char a[12];
    int v;
    t[0] = 0;
    switch (d->unit) {
    case PXU_ENUM: sv_cpy(t, d->names ? d->names[sv_clampi((int)(f + 0.5f), 0, (int)d->hi)] : "-", n); return;
    case PXU_PCT: sv_fmt_int(t, (int)(f * 100.0f + 0.5f)); sv_cat(t, "%", n); return;
    case PXU_BI: v = (int)(f * 100.0f + (f < 0 ? -0.5f : 0.5f)); if (v > 0) sv_cpy(t, "+", n); sv_fmt_int(a, v); sv_cat(t, a, n);
        sv_cat(t, "%", n); return;
    case PXU_ST: v = (int)(f + (f < 0 ? -0.5f : 0.5f)); if (v > 0) sv_cpy(t, "+", n); sv_fmt_int(a, v); sv_cat(t, a, n);
        sv_cat(t, " ST", n); return;
    case PXU_CT: sv_fmt_int(t, (int)(f + 0.5f)); sv_cat(t, " CT", n); return;
    case PXU_S:
        if (f < 1.0f) { sv_fmt_int(t, (int)(f * 1000.0f + 0.5f)); sv_cat(t, " MS", n); return; }
        v = (int)(f * 10.0f + 0.5f); break;    /* (seconds, a decimal) */
    case PXU_HZ:
        if (f >= 1000.0f) { v = (int)(f / 100.0f + 0.5f); sv_fmt_int(t, v / 10); a[0] = '.'; a[1] = (char)('0' + v % 10);
                            a[2] = 'K'; a[3] = 0; sv_cat(t, a, n); return; }
        if (f >= 20.0f) { sv_fmt_int(t, (int)(f + 0.5f)); sv_cat(t, " HZ", n); return; }
        v = (int)(f * 10.0f + 0.5f); break;    /* (a slow LFO: a decimal) */
    case PXU_X: v = (int)(f * 100.0f + 0.5f); sv_fmt_int(t, v / 100); a[0] = '.'; a[1] = (char)('0' + v / 10 % 10);
        a[2] = (char)('0' + v % 10); a[3] = 'X'; a[4] = 0; sv_cat(t, a, n); return;
    default: v = (int)(f * 10.0f + 0.5f); break;   /* OCT, P: a decimal */
    }
    sv_fmt_int(t, v / 10);
    a[0] = '.'; a[1] = (char)('0' + v % 10); a[2] = 0;
    sv_cat(t, a, n);
    sv_cat(t, d->unit == PXU_S ? " S" : d->unit == PXU_HZ ? " HZ" : d->unit == PXU_OCT ? " OCT" : "%", n);
}
/* the track's edit of parameter i: its byte (0: as made) */
static int sv_px_b(const sa_ui *u, int i)
{
    const sa_settings *s = &u->g->s;
    const sa_code *c = &s->code[sv_clampi(u->layer, 0, SA_LAYERS - 1)];
    int k = SA_PX_SLOT(c->part);
    return k >= 0 && i >= 0 && i < SA_PX_N && s->px[k].snd == c->sound ? s->px[k].v[i] : 0;
}
static void sv_px_cards(sa_ui *u, int row, sv_card *c)
{
    int e = sv_px_eng(u), nd = 0, nr = 0;
    const sa_pxd *d = sa_px_list(e, &nd);
    const sa_pxrow *r = sa_px_rows(e, &nr);
    int snd = u->g->s.code[sv_clampi(u->layer, 0, SA_LAYERS - 1)].sound;
    for (int j = 0; j < 4; ++j) {
        int i = r && row < nr ? r[row].p[j] : -1;
        if (i < 0 || i >= nd || !sv_kn_on(&u->g->s, u->layer, i)) { sv_card_off(&c[j]); continue; }
        char t[16];
        int b = sv_px_b(u, i), top = sa_px_top(&d[i]);
        float f = b ? sa_px_val(&d[i], b) : sv_px_preset(snd, i);
        int at = b ? b : sa_px_byte(&d[i], f);
        sv_px_txt(&d[i], f, t, sizeof t);
        sv_card_txt(&c[j], d[i].name, t, top > 1 ? (at - 1) * 1000 / (top - 1) : 0, b != 0);   /* (edited: the second
                                                    * colour) */
        c[j].name = d[i].unit == PXU_ENUM;         /* (a MODEL's name: whole, in the smaller letters) */
    }
}
/* the edits of layer l's slot are this sound's (made on another one: this one's start as made) */
static void sv_px_own(sa_settings *s, int l)
{
    int k = SA_PX_SLOT(s->code[l].part);
    if (k < 0 || s->px[k].snd == s->code[l].sound) return;
    memset(s->px[k].v, 0, sizeof s->px[k].v);
    s->px[k].snd = s->code[l].sound;
}
static void sv_px_turn(sa_ui *u, int row, int j, int dd)
{
    int e = sv_px_eng(u), nd = 0, nr = 0;
    const sa_pxd *d = sa_px_list(e, &nd);
    const sa_pxrow *r = sa_px_rows(e, &nr);
    int i = r && row < nr && j >= 0 && j < 4 ? r[row].p[j] : -1;
    if (i < 0 || i >= nd || !sv_kn_on(&u->g->s, u->layer, i)) return;
    sa_settings *s = &u->g->s;
    sa_code *c = &s->code[sv_clampi(u->layer, 0, SA_LAYERS - 1)];
    int k = SA_PX_SLOT(c->part);
    if (k < 0) return;
    sv_px_own(s, sv_clampi(u->layer, 0, SA_LAYERS - 1));
    int b = s->px[k].v[i];
    if (!b) b = sa_px_byte(&d[i], sv_px_preset(c->sound, i));
    s->px[k].v[i] = (uint8_t)sv_clampi(b + dd, 1, sa_px_top(&d[i]));
    u->force = true;
}
static int sv_ml_count(const sa_ui *u);
static void sv_ml_text(const sa_ui *u, int i, char *o, int max);
static void sv_cards_of(sa_ui *u, sv_card *c)
{
    sa_groove *g = u->g;
    sa_settings *s = &g->s;
    char t[20];
    switch (u->page) {
    case SV_PG_MAIN:
        if (sv_add_on(u)) {                        /* (Overfall FM) ADD TRACK: KNOB 1 the track (SEQ adds it) */
            int a = sv_clampi(u->tk_pick, 0, SV_ADDS - 1);
            sv_card_txt(&c[0], "TRACK", sv_add_slot(u, a) < 0 ? "-" : a ? SV_RO_NAME[a] : "DRUMS", a * 1000 / (SV_ADDS - 1), false);
            for (int i = 1; i < 4; ++i) sv_card_off(&c[i]);
            return;
        }
        if (u->hsel > 0 && u->home2 != 3) {        /* (Overfall FM) a track picked: its TRACK knobs (DRUMS: KIT, VOLUME) */
            int v = sv_hview(u);
            if (v == SV_V_DRUMS) {
                sv_card_txt(&c[0], "KIT", sa_kit_name(s->kit), s->kit * 1000 / (SA_KITS - 1), false);
                sv_card_num(&c[1], "LEVEL", s->dvol, 0, 100);
                sv_card_off(&c[2]);
                sv_card_txt(&c[3], "BEAT", SAS_DS_NAME[SA_BEAT_OF(s) % SA_DSS], (int)SA_BEAT_OF(s) * 1000 / (SA_DSS - 1), false);
            } else {
                sv_track_cards(u, sv_slot_of_view(v), c);
            }
            return;
        }
        if (u->home2 == 1) {                       /* HOME, FX twice: SPACE, the whole mix's RESO; (Overfall FM) Siren
                                                    * Space's AMOUNT, the room's SIZE and TONE */
            sv_card_num(&c[0], "RESO", s->mreso, 0, 100);
            if (s->filter >= 100) sv_card_off(&c[0]);   /* (HOME's FILTER OPEN: its RESO not shown) */
            sv_card_num(&c[1], "CUES", 80 + s->sp_amt, 0, 100);   /* (Siren Space's AMOUNT) */
            sv_card_num(&c[2], "SIZE", 50 + s->room_size, 0, 100);
            sv_card_num(&c[3], "TONE", 50 + s->room_tone, 0, 100);
            return;
        }
        if (u->home2 == 2) {                       /* HOME, FX: PARTS: STYLE METER EVOLVE FREEZE */
            static const char *const EV[SA_EVOLVES] = {"OFF", "LIGHT", "MORE"};
            {   /* (Overfall FM) STYLE: what is added and written next follows it, the tracks there stay */
                int k = s->style % SAS_NSTYLES;
                sv_card_txt(&c[0], "STYLE", SAS_STYLE[k].name, k * 1000 / (SAS_NSTYLES - 1), false);
                c[0].name = true;
            }
            sv_card_txt(&c[1], "METER", sa_meter_name(s->meter), s->meter * 1000 / (SA_METERS - 1), false);
            c[1].name = true;                      /* (Overfall FM: the time signature, from the next bar) */
            sv_card_txt(&c[2], "EVOLVE", EV[s->evolve % SA_EVOLVES], s->evolve * 500, false);
            sv_card_txt(&c[3], "FREEZE", (g->freeze & 1u) ? "ON" : "OFF", (g->freeze & 1u) ? 1000 : 0, (g->freeze & 1u) != 0);
            return;
        }
        sv_card_txt(&c[0], "FILTER", s->filter >= 100 ? "OPEN" : "", s->filter * 10, false);
        if (s->filter < 100) sv_fmt_int(c[0].val, s->filter);
        sv_card_num(&c[1], "FEEL", s->feel, 0, 60);
        sv_card_num(&c[2], "PUMP", s->pump, 0, 100);
        sv_card_num(&c[3], "SPACE", s->reverb, 0, 100);
        return;
    case SV_PG_KEY: {
        const sa_harm *e = &g->ed_harm, *l = &s->harm;
        if (u->key3) {                             /* (Overfall FM) MY CHORDS: KNOB 1 the chord, 2 its root, 3 its type,
                                                    * 4 how many */
            int n = sv_clampi(e->myn, 1, 8), k = sv_clampi(u->myslot, 0, n - 1);
            sv_fmt_int(t, k + 1);
            sv_card_txt(&c[0], "CHORD", t, n > 1 ? k * 1000 / (n - 1) : 0, false);
            sv_card_txt(&c[1], "ROOT", sa_note_name(e->my[k] & 15), (e->my[k] & 15) * 1000 / 11, false);
            sv_card_txt(&c[2], "TYPE", sa_ctype_name(e->my[k] >> 4), (e->my[k] >> 4) * 1000 / (SA_CTYPES - 1), false);
            sv_fmt_int(t, n);
            sv_card_txt(&c[3], "COUNT", t, (n - 1) * 1000 / 7, false);
            return;
        }
        if (u->key2) {                             /* (Overfall FM) KEY 2: the whole chords' notes, at once */
            static const char *const CX[SA_CXS] = {"TRIADS", "7THS", "9THS"};
            sv_card_txt(&c[0], "CHORD", CX[s->chx % SA_CXS], s->chx * 1000 / (SA_CXS - 1), false);
            sv_card_off(&c[1]);
            sv_card_off(&c[2]);
            sv_card_off(&c[3]);
            return;
        }
        sv_card_txt(&c[0], "KEY", sa_note_name(e->key), e->key * 1000 / 11, e->key != l->key);
        sv_card_txt(&c[1], "SCALE", sa_scale_name(e->scale), sv_sc_pos(e->scale) * 1000 / (SA_SCALES - 1), e->scale != l->scale);
        sa_prog_name(e->prog, t, sizeof t);
        sv_card_txt(&c[2], "CHORDS", t, e->prog * 1000 / SA_PROG_MY, e->prog != l->prog);
        sv_fmt_int(t, e->bars);
        sv_cat(t, e->bars == 1 ? " BAR" : " BARS", sizeof t);
        sv_card_txt(&c[3], "BARS", t, e->bars == 1 ? 0 : e->bars == 2 ? 500 : 1000, e->bars != l->bars);
        return;
    }
    case SV_PG_START:                              /* (Overfall FM) the start page: KNOB 1 picks */
    {
        static const char *const N[SV_STARTS] = {"LAST", "EMPTY", "COMPOSE", "LOAD"};
        int k = sv_clampi(u->start_pick, 0, SV_STARTS - 1);
        sv_card_txt(&c[0], "START", N[k], k * 1000 / (SV_STARTS - 1), false);
    }
        for (int i = 1; i < 4; ++i) sv_card_off(&c[i]);
        return;
    case SV_PG_WIZ: {                              /* (Overfall FM) NEW SONG, step by step */
        for (int i = 0; i < 4; ++i) sv_card_off(&c[i]);
        switch (u->wz_step) {
        case SV_WZ_STYLE: {
            int k = sv_clampi(u->wz_style, 0, SAS_NSTYLES - 1);
            sv_card_txt(&c[0], "STYLE", SAS_STYLE[k].name, k * 1000 / (SAS_NSTYLES - 1), false);
            c[0].name = true;
            break; }
        case SV_WZ_TEMPO:
            sv_card_txt(&c[0], "KEY", sa_note_name(u->wz_key), u->wz_key * 1000 / 11, false);
            sv_card_txt(&c[1], "SCALE", sa_scale_name(u->wz_scale), sv_sc_pos(u->wz_scale) * 1000 / (SA_SCALES - 1), false);
            c[1].name = true;
            sv_fmt_int(t, u->wz_bpm);
            sv_card_txt(&c[2], "TEMPO", t, (u->wz_bpm - 60) * 1000 / 140, false);
            sv_card_txt(&c[3], "METER", sa_meter_name(u->wz_meter), u->wz_meter * 1000 / (SA_METERS - 1), false);
            c[3].name = true;
            break;
        case SV_WZ_TRACKS: {
            static const char *const L[3] = {"BASS", "CHORDS", "LEAD"};
            for (int i = 0; i < 3; ++i) {
                sv_card_txt(&c[i], L[i], sas_of(u->wz_snd[i])->name, -1, false);
                c[i].name = true;
            }
            sv_card_txt(&c[3], "KIT", sa_kit_name(u->wz_kit), u->wz_kit * 1000 / (SA_KITS - 1), false);
            c[3].name = true;
            break; }
        case SV_WZ_CHORDS: {
            sa_prog_name(u->wz_prog, t, sizeof t);
            sv_card_txt(&c[0], "CHORDS", t, u->wz_prog * 1000 / (sv_wz_progs(u) - 1), false);
            c[0].name = true;
            int ds = u->wz_ds ? u->wz_ds : sas_style_beat(u->wz_style, false);   /* (Overfall's, its TRACKS' knobs 3, 4: */
            int bs = u->wz_bs ? u->wz_bs : sas_style_beat(u->wz_style, true);    /* the style's until turned) */
            sv_card_txt(&c[2], "BEAT", SAS_DS_NAME[ds % SA_DSS], ds * 1000 / (SA_DSS - 1), u->wz_ds != 0);
            sv_card_txt(&c[3], "BASS LN", SAS_BS_NAME[bs % SA_BSS], bs * 1000 / (SA_BSS - 1), u->wz_bs != 0);
            break; }
        case SV_WZ_DONE:                           /* what it makes: A GROOVE (one, evolving) or A SONG (PATTERNS 1-5) */
            sv_card_txt(&c[0], "MAKE", u->wz_mode ? "A GROOVE" : "A SONG", u->wz_mode ? 0 : 1000, false);
            break;
        default: break;
        }
        return;
    }
    case SV_PG_SETS: {
        static const char *const ACT[SV_SA_ACTS] = {"LOAD", "SAVE", "CLEAR", "SONG", "COMPOSE"};   /* (Overfall FM: NEW,
                                                    * a generated groove, gone: COMPOSE writes one) */
        if (u->set_slot == SV_LAST) sv_cpy(t, "LAST", sizeof t);
        else sv_fmt_int(t, u->set_slot + 1);
        sv_card_txt(&c[0], "PATTERN", t, u->set_slot * 1000 / (SV_SLOTS - 1), false);
        sv_card_txt(&c[1], "ACTION", ACT[sv_wrap(u->set_act, SV_SA_ACTS)], -1, false);
        {   /* (Overfall FM) TEMPO: the pattern's own, or SAME (the tempo as it is when it comes in) */
            const sv_set_info *si = &u->sets[sv_clampi(u->set_slot, 0, SV_SLOTS - 1)];
            if (u->set_slot == SV_LAST || !si->used) sv_card_off(&c[2]);
            else if (si->own_bpm) { sv_fmt_int(t, si->bpm); sv_card_txt(&c[2], "TEMPO", t, -1, false); }
            else sv_card_txt(&c[2], "TEMPO", "SAME", -1, false);
        }
        sv_card_off(&c[3]);
        return;
    }
    case SV_PG_MIXER:
        if (u->mixmute == 4) {                     /* LIVE: STYLE START BUILD */
            static const char *const ST[SA_STARTS] = {"FULL", "KICK", "PAD", "EMPTY"}, *const BU[3] = {"HAND", "8 BARS",
                                                                                                  "16 BARS"};
            int k = sv_clampi(u->style_pick, 0, SAS_NSTYLES - 1);
            sv_card_txt(&c[0], "STYLE", SAS_STYLE[k].name, k * 1000 / (SAS_NSTYLES - 1), g->set_next != 0);
            c[0].name = true;
            sv_card_txt(&c[1], "START", ST[sv_clampi(u->live_start, 1, SA_STARTS - 1)], -1, false);
            sv_card_txt(&c[2], "BUILD", BU[sv_clampi(u->live_build, 0, 2)], u->live_build * 500, false);
            sv_card_off(&c[3]);
            return;
        }
        if (u->mixmute == 6) {                     /* MASTER: GLUE */
            static const char *const GL[SV_GLUES] = {"OFF", "SOFT", "FULL"};
            sv_card_txt(&c[0], "GLUE", GL[u->glue % SV_GLUES], u->glue * 500, false);
            for (int k = 1; k < 4; ++k) sv_card_off(&c[k]);
            return;
        }
        if (u->mixmute == 5) {                     /* SONG: STEP SET BARS ON */
            static const char *const BN[SV_SONG_BARS] = {"4 BARS", "8 BARS", "16 BARS", "32 BARS", "64 BARS"};
            int k = sv_clampi(u->song_pick, 0, SV_STEPS - 1), st = u->song.set[k];
            sv_fmt_int(t, k + 1);
            sv_card_txt(&c[0], "STEP", t, k * 1000 / (SV_STEPS - 1), false);
            if (st) { sv_cpy(t, "PAT ", sizeof t); t[4] = (char)('0' + st); t[5] = 0; }
            else sv_cpy(t, "END", sizeof t);
            sv_card_txt(&c[1], "PATTERN", t, st * 1000 / SV_SETS, false);
            sv_card_txt(&c[2], "BARS", BN[u->song.bars[k] % SV_SONG_BARS], u->song.bars[k] * 250, false);
            sv_card_txt(&c[3], "CHAIN", u->song.on ? "ON" : "OFF", u->song.on ? 1000 : 0, u->song.on);
            return;
        }
        if (u->mixmute == 3) {                     /* STYLE INTRO ARC */
            static const char *const IN[SA_INTROS] = {"OFF", "4 BARS", "8 BARS", "16 BARS"};
            static const char *const AR[SA_ARCS] = {"OFF", "16 BARS", "32 BARS", "64 BARS"};
            int k = sv_clampi(u->style_pick, 0, SAS_NSTYLES - 1);
            sv_card_txt(&c[0], "STYLE", SAS_STYLE[k].name, k * 1000 / (SAS_NSTYLES - 1), k != s->style || g->set_next);
            c[0].name = true;
            sv_card_txt(&c[1], "INTRO", IN[s->intro % SA_INTROS], s->intro * 1000 / (SA_INTROS - 1), false);
            sv_card_txt(&c[2], "ARC", AR[s->arc % SA_ARCS], s->arc * 1000 / (SA_ARCS - 1), false);
            sv_card_off(&c[3]);
            return;
        }
        {   /* (Overfall FM) the track picked: LEVEL, PUMP, ENERGY, ON / MUTE / SOLO (as Overfall's VOL PUMP ENERGY, K1 K2) */
            int p = sv_mix_part(u);
            if (p < 0) { for (int i = 0; i < 4; ++i) sv_card_off(&c[i]); return; }
            static const char *const MS[3] = {"ON", "MUTE", "SOLO"};
            int ms = sv_mix_state(g, p), e = s->fl[p][SA_FL_ENERGY] + 50;
            sv_card_num(&c[0], "LEVEL", *sv_ch_level(s, p), 0, 100);
            if (p == SA_PART_DRUMS) sv_card_txt(&c[1], "PUMP", "-", -1, false);   /* (the drums never duck) */
            else sv_card_num(&c[1], "PUMP", s->pl[p].on ? s->pl[p].depth : 0, 0, 100);
            sv_card_num(&c[2], "ENERGY", e, 0, 100);
            if (!sv_feel_heard(s, p, SA_FL_ENERGY)) sv_card_off(&c[2]);   /* (FEEL's ENERGY: not heard on this track) */
            sv_card_txt(&c[3], MS[ms], ms == 2 ? "ALONE" : ms ? "OUT" : sv_pname(u, p), ms * 500, ms > 0);
        }
        return;
    case SV_PG_MENU:
        if (u->menu4) {                            /* (Overfall FM, Overfall's) SESSIONS: which, LOAD or SAVE */
            char a[4];
            sv_fmt_int(a, sv_clampi(u->ss_slot, 0, SV_SESS - 1) + 1);
            sv_card_txt(&c[0], "SESSION", u->ss_slot < 0 ? "DEMO" : a, (u->ss_slot + 1) * 1000 / SV_SESS, false);
            sv_card_off(&c[1]);                    /* (no ACTION: MENU saves, the start page's LOAD A GROOVE loads) */
            sv_card_off(&c[2]);
            sv_card_off(&c[3]);
            return;
        }
        if (u->menu6) {                            /* (Overfall FM) CREDITS: no knobs */
            for (int k = 0; k < 4; ++k) sv_card_off(&c[k]);
            return;
        }
        if (u->menu5) {                            /* (Overfall FM) DIAG: on or off */
            sv_card_txt(&c[0], "DIAG", u->loadm ? "ON" : "OFF", u->loadm ? 1000 : 0, false);
            {   /* (Overfall FM) BENCH: KNOB 2 right runs it, left clears it */
                char b[12], a2[6];
                if (u->bn_step < 0) sv_cpy(b, "RUN >", sizeof b);
                else if (u->bn_step >= SV_BN_N) sv_cpy(b, "DONE", sizeof b);
                else { sv_fmt_int(b, u->bn_step + 1); sv_cat(b, "/", sizeof b); sv_fmt_int(a2, SV_BN_N); sv_cat(b, a2, sizeof b); }
                sv_card_txt(&c[1], "BENCH", b, u->bn_step < 0 ? 0 : u->bn_step * 1000 / SV_BN_N, u->bn_step >= 0 && u->bn_step < SV_BN_N);
            }
            sv_card_off(&c[2]);
            sv_card_off(&c[3]);
            return;
        }
        if (u->menu3) {                            /* (Overfall FM) SYSTEM: CORE 1 (Felucca's, BETA) */
            sv_card_txt(&c[0], "CORE 1", u->cpu2 ? "ON" : "OFF", u->cpu2 ? 1000 : 0, u->cpu2 != u->cpu2_run);
            sv_card_off(&c[1]);                    /* (LOAD: DIAG's now) */
            {   /* (Overfall's MESSAGES) how long a message stays on the screen */
                static const char *const MS[5] = {"1 S", "1.5 S", "2 S", "3 S", "5 S"};
                int k = u->msg_s < 5 ? u->msg_s : 1;
                sv_card_txt(&c[2], "MSG", MS[k], k * 250, false);
            }
            sv_card_off(&c[3]);
            return;
        }
        if (u->menu_rec) {                         /* (0.9) REC */
            static const char *const Q[3] = {"1/16", "1/8", "1/4"}, *const C[3] = {"OFF", "1 BAR", "2 BARS"},
                                     *const E[4] = {"HAND", "1 BAR", "2 BARS", "4 BARS"};
            int cn = g->rec_cnt == 1 ? 0 : g->rec_cnt == 2 ? 2 : 1;
            sv_card_txt(&c[0], "QUANT", Q[g->rec_q % 3], g->rec_q % 3 * 500, false);
            sv_card_txt(&c[1], "COUNT", C[cn], cn * 500, false);
            sv_card_txt(&c[2], "STOP", E[g->rec_stop & 3], (g->rec_stop & 3) * 1000 / 3, false);
            sv_card_txt(&c[3], "TAKE", g->rec_add ? "ADD" : "NEW", g->rec_add ? 1000 : 0, false);
            return;
        }
        if (u->menu2) {                            /* MIDI: the track picked (PRESETS): KNOB 1 the channel it sends on,
                                                    * KNOB 2 the one that always plays it */
            int p = SV_TK_PART[sv_clampi(u->midi_pick, 0, SA_TRACKS - 1)];
            if (u->midi_pick == SA_TRACKS) {       /* (0.9) KEYBOARD, the last row: PROG, what its program buttons pick */
                sv_card_txt(&c[0], "PROG", u->prog_tk ? "TRACK" : "INSTR", -1, false);
                sv_card_off(&c[1]);
            } else for (int i = 0; i < 2; ++i) {
                int ch = i ? u->midi_in[p] : u->midi_ch[p];
                char a[8] = "CH ";
                if (ch) sv_fmt_int(a + 3, ch);
                sv_card_txt(&c[i], i ? "IN" : "OUT", ch ? a : i ? "ANY" : "OFF", ch ? (ch - 1) * 1000 / 15 : 0, !i && !ch);
            }
            int n = sv_ml_count(u);                /* KNOB 3 LEARN, KNOB 4 what is learned (SEQ clears the one shown) */
            sv_card_txt(&c[2], "LEARN", "START >", -1, false);
            if (!n) { sv_card_off(&c[3]); return; }
            char a[8];
            sv_fmt_int(a, u->ml_sel >= 0 ? u->ml_sel + 1 : n);
            if (u->ml_sel >= 0) { char b[4]; sv_cat(a, "/", sizeof a); sv_fmt_int(b, n); sv_cat(a, b, sizeof a); }
            sv_card_txt(&c[3], "LINKS", a, u->ml_sel < 0 ? 0 : (u->ml_sel + 1) * 1000 / n, false);
            return;
        }
        {   /* Overfall's looks (tools/gen_ui_palettes.py), named short enough for the card */
            static const char *const LOOK[] = {"OVERFL", "DAY", "AMBER", "HI-CON", "NEON", "NIGHT", "DISCO", "LOVE", "XMAS",
                                               "THEONE", "PROTAN", "DEUTAN", "TRITAN", "MONO"};
            uint32_t pi = s->palette % NPALETTES;
            sv_card_txt(&c[0], "COLOR", pi < sizeof LOOK / sizeof LOOK[0] ? LOOK[pi] : UI_PALETTES[pi].name, -1, false);
        }
        sv_card_txt(&c[1], "LOOK", s->look ? "LINE" : "FLAT", -1, false);
        sv_card_txt(&c[2], "SNAP", u->g->snap ? "ON" : "OFF", u->g->snap ? 1000 : 0, false);   /* (0.8.37) */
        sv_card_txt(&c[3], "CLOCK", u->clock_ext ? "EXT" : "INT", -1, false);   /* (1.0.2) */
        return;
    default: break;
    }
    int l = u->layer;
    if (l < 0) {                                   /* DRUMS on + ADD */
        sv_card_txt(&c[0], "DRUM", "+ ADD", -1, false);
        for (int i = 1; i < 4; ++i) sv_card_off(&c[i]);
        return;
    }
    sa_live *v = &s->live[l];
    const sa_code *e = &g->ed[l], *lc = &g->s.code[l];
    if (u->page == SV_PG_LAYER && u->sedit && u->view == SV_V_DRUMS) {   /* (Overfall FM) DRUM EDIT */
        int r = sv_clampi(l - SA_L_DRUM0, 0, SA_DROWS - 1);
        if (sv_page_now(u) == SVP_DKIT) {          /* KIT: the drum's own TUNE, TONE, DECAY, and its LEVEL */
            int tu = sa_dk(s, r, 0), to = sa_dk(s, r, 1), de = sa_dk(s, r, 2);
            sv_fmt_int(t, tu);
            sv_card_txt(&c[0], "TUNE", t, (tu + 8) * 1000 / 15, tu != 0);
            sv_fmt_int(t, 50 + to * 6);
            sv_card_txt(&c[1], "TONE", t, (to + 8) * 1000 / 15, to != 0);
            sv_fmt_int(t, 50 + de * 6);
            sv_card_txt(&c[2], "DECAY", t, (de + 8) * 1000 / 15, de != 0);
            sv_fmt_int(t, v->level);
            sv_card_txt(&c[3], "LEVEL", t, v->level * 10, false);
            return;
        }
        int st = u->dhold;
        bool hit = st >= 0 && e->type == SA_T_DRUM && e->own && ((e->hits >> st) & 1u);
        if (st >= 0) {                             /* a step held: its tricks, as fm1-loom's */
            static const char *const RN[SA_ROLLS] = {"OFF", "X2", "X3", "X4", "X6"};
            static const char *const NN[SA_NUDGES] = {"0", "LATE", "LATER", "EARLY"};
            bool ac = hit && ((e->acc >> st) & 1u);
            int ch = hit ? sa_chance(e, st) : 0, rl = hit ? sa_roll(e, st) : 0, nd = hit ? sa_nudge(e, st) : 0;
            sv_card_txt(&c[0], "ACCENT", hit ? ac ? "ON" : "OFF" : "-", hit ? ac * 1000 : -1, ac);
            sv_fmt_int(t, SA_CHANCE_PCT[ch]);
            sv_cat(t, " %", sizeof t);
            sv_card_txt(&c[1], "CHANCE", hit ? t : "-", hit ? SA_CHANCE_PCT[ch] * 10 : -1, ch > 0);
            sv_card_txt(&c[2], "ROLL", hit ? RN[rl] : "-", hit ? rl * 1000 / (SA_ROLLS - 1) : -1, rl > 0);
            sv_card_txt(&c[3], "NUDGE", hit ? NN[nd] : "-", hit ? nd * 1000 / (SA_NUDGES - 1) : -1, nd > 0);
            return;
        }
        sv_card_txt(&c[0], "DRUM", sa_row_name(r), r * 1000 / (SA_DROWS - 1), false);
        sv_card_txt(&c[1], "SOLO", g->ed_solo == l + 1 ? "ON" : "OFF", g->ed_solo == l + 1 ? 1000 : 0, g->ed_solo == l + 1);
        sv_card_off(&c[2]);
        sv_card_txt(&c[3], "FILL", sv_fill_name(u, u->fill), u->fill * 1000 / (sv_fills(u) - 1), u->fill > 0);
        return;
    }
    if (sv_steps_on(u)) {
        sa_code o = *e;
        sa_own_make(g, &o);
        int st = sv_clampi(u->scur, 0, 15);
        bool chord = (o.chord >> st) & 1u, note = o.sn[st] != SA_NO_NOTE;
        sv_fmt_int(t, st + 1);
        sv_card_txt(&c[0], "STEP", t, st * 1000 / 15, false);
        if (chord || note) {
            sv_fmt_int(t, o.sl[st]);
            sv_cat(t, "/16", sizeof t);
            sv_card_txt(&c[1], "LENGTH", t, (o.sl[st] - 1) * 1000 / 15, false);
        } else {
            sv_card_txt(&c[1], "LENGTH", "-", -1, false);
        }
        if (sa_chord_can(&g->s, &o)) {             /* (Overfall FM) MODE: NOTE or CHORD (BASS, LEAD: the note) */
            bool cm = sa_chordy(&g->s, &o);
            sv_card_txt(&c[2], "MODE", cm ? "CHORD" : "NOTE", cm ? 1000 : 0, false);
        } else if (chord && o.cmode == SA_CM_NOTE && o.sn[st] > 2) {   /* (Overfall FM) its own chord */
            sa_chord_label(g->ed_harm.key + o.sn[st], sa_ft_get(&o, st), t, sizeof t);
            sv_card_txt(&c[2], "NOTE", t, -1, false);
        } else if (chord) {
            sv_card_txt(&c[2], "NOTE", "CHORD", -1, false);
        } else if (note) {
            int nn = g->ed_harm.key + o.sn[st];
            char a[4];
            sv_cpy(t, sa_note_name(nn), sizeof t);
            sv_fmt_int(a, nn / 12 - 1);
            sv_cat(t, a, sizeof t);
            sv_card_txt(&c[2], "NOTE", t, -1, false);
        } else {
            sv_card_txt(&c[2], "NOTE", "-", -1, false);
        }
        sv_card_off(&c[3]);
        if (u->page == SV_PG_EDIT)                 /* (0.8.48) EDIT: STEP LENGTH NOTE FILL */
            sv_card_txt(&c[3], "FILL", sv_fill_name(u, u->fill), u->fill * 1000 / (sv_fills(u) - 1), u->fill > 0);
        return;
    }
    if (sv_page_now(u) >= SVP_PX0) { sv_px_cards(u, sv_page_now(u) - SVP_PX0, c); return; }   /* (Overfall FM) SOUND */
    switch (sv_page_now(u)) {
    case SVP_HOME:
        if (u->view == SV_V_DRUMS) {
            sv_card_txt(&c[0], "DRUM", sa_row_name(l - SA_L_DRUM0), (l - SA_L_DRUM0) * 1000 / (SA_DROWS - 1), false);
            sv_card_txt(&c[1], "INSTR", sv_layer_name(u, l), -1, false);
            c[1].name = true;
            sv_card_num(&c[2], "LEVEL", v->level, 0, 100);
            sv_card_txt(&c[3], "BEAT", SAS_DS_NAME[SA_BEAT_OF(s) % SA_DSS], (int)SA_BEAT_OF(s) * 1000 / (SA_DSS - 1),
                        false);                    /* (Overfall's knob 4; SEQ held: another take) */
        } else {
            sv_card_num(&c[0], "CUTOFF", v->cut, 0, 100);
            sv_card_num(&c[1], "RESO", v->reso, 0, 100);
            sv_card_num(&c[2], "DRIVE", v->drive, 0, 100);
            sv_card_num(&c[3], "ENV", v->env, 0, 100);
            if (lc->part == SA_PART_ARP || lc->part == SA_PART_SFX) sv_card_off(&c[2]);   /* (ARP's, SFX's voices: no DRIVE
                                                    * on them, Felucca's insert not in their path) */
            for (int k = 0; k < 4; ++k)            /* (only what this sound hears: a bell has no CUTOFF RESO ENV) */
                if (k != 2 && !sv_kn_on(s, l, k == 0 ? SA_KN_CUT : k == 1 ? SA_KN_RESO : SA_KN_ENV)) sv_card_off(&c[k]);
        }
        break;
    case SVP_ARP: {
        static const char *const SHORT[SA_AR_MODES] = {"OFF", "UP", "DOWN", "UP-DN", "DN-UP", "CONVRG", "DIVERGE",
                                                       "RANDOM", "THUMB", "PINKY", "STRUM", "2+1", "3+1"};
        sv_card_txt(&c[0], "MODE", SHORT[e->amode % SA_AR_MODES], e->amode * 1000 / (SA_AR_MODES - 1),
                    e->amode != lc->amode);
        sv_card_txt(&c[1], "RATE", sa_rate_name(e->arate), e->arate * 1000 / (SA_RATES - 1), e->arate != lc->arate);
        sv_fmt_int(t, e->arange);
        sv_cat(t, " OCT", sizeof t);
        sv_card_txt(&c[2], "RANGE", t, (e->arange - 1) * 1000 / 3, e->arange != lc->arange);
        sv_card_num(&c[3], "GATE", e->agate, 10, 100);
        c[3].pend = e->agate != lc->agate;
        if (!e->amode) for (int k = 1; k < 4; ++k) sv_card_off(&c[k]);   /* (ARP OFF: its RATE, RANGE, GATE not shown) */
        break;
    }
    case SVP_GATE: {
        const sa_gate *ge = &g->ed_gate[l], *gl = &s->gate[l];
        static const char *const SHORT[SA_GATES] = {"OFF", "16THS", "8THS", "OFFBEAT", "PULSE", "TRNC A", "TRNC B",
                                                    "DOTTED", "SYNCO", "BREATH", "STUTTR", "HALVES", "SPARSE"};
        sv_cpy(t, ge->own && ge->pat == 0 ? "MINE" : SHORT[ge->pat % SA_GATES], sizeof t);
        sv_card_txt(&c[0], "GATE", t, ge->own ? -1 : ge->pat * 1000 / (SA_GATES - 1),
                    ge->pat != gl->pat || ge->own != gl->own || ge->mask != gl->mask);
        sv_card_num(&c[1], "DEPTH", ge->depth, 0, 100);
        c[1].pend = ge->depth != gl->depth;
        sv_card_num(&c[2], "WIDTH", ge->width, 10, 100);
        c[2].pend = ge->width != gl->width;
        sv_card_num(&c[3], "SMOOTH", ge->smooth, 0, 100);
        c[3].pend = ge->smooth != gl->smooth;
        if (!ge->pat && !ge->own) for (int k = 1; k < 4; ++k) sv_card_off(&c[k]);   /* (GATE OFF: the rest not shown) */
        break;
    }
    case SVP_MINE: {                               /* (0.9) SAVE in MINE: the place, the name; one in use: DELETE too */
        char no[4], ch[2] = {u->mine_name[u->mine_cur] ? u->mine_name[u->mine_cur] : ' ', 0};
        sv_fmt_int(no, u->mine_to + 1);
        sv_card_txt(&c[0], "PLACE", no, u->mine_to * 1000 / (SV_MINE - 1), false);
        sv_fmt_int(no, u->mine_cur + 1);
        sv_card_txt(&c[1], "MOVE", no, u->mine_cur * 1000 / (SV_MINE_NAME - 1), false);
        sv_card_txt(&c[2], "LETTER", ch[0] == ' ' ? "SPACE" : ch, -1, false);
        sv_card_txt(&c[3], "DO", u->mine_act ? "DELETE" : "SAVE", -1, false);
        if (u->mine_act) { sv_card_off(&c[1]); sv_card_off(&c[2]); }
        if (!sv_mine[u->mine_to % SV_MINE].used) sv_card_off(&c[3]);
        break;
    }
    case SVP_LFO: {                                /* (0.9) OFF: KNOB 1 alone; DEPTH 0: no RATE, no SHAPE */
        int p = sv_live(u)->part, q = sa_lfo_slot(p), to = sa_lfo_to(s, p), top = sa_role(s, p) == SA_RO_ARP ? 2 : 3;
        if (q < 0) { for (int k = 0; k < 4; ++k) sv_card_off(&c[k]); break; }
        sv_card_txt(&c[0], "TO", SV_LF_TO[to], to * 1000 / top, false);
        sv_card_txt(&c[1], "RATE", SV_LF_RATE[s->lfo[q].rate % SA_LFRS], s->lfo[q].rate * 1000 / (SA_LFRS - 1), false);
        sv_card_num(&c[2], "DEPTH", s->lfo[q].depth, 0, 100);
        sv_card_txt(&c[3], "SHAPE", SV_LF_SHAPE[s->lfo[q].shape % SA_LFSS], s->lfo[q].shape * 1000 / (SA_LFSS - 1), false);
        if (!to) for (int k = 1; k < 4; ++k) sv_card_off(&c[k]);
        else if (!s->lfo[q].depth) { sv_card_off(&c[1]); sv_card_off(&c[3]); }
        break;
    }
    case SVP_EFFECT: {                             /* (Overfall FM) OFF: KNOB 1 alone, nothing else does anything */
        int p = sv_ef_part(u), ef = sa_ef(s, p);
        sv_card_txt(&c[0], "EFFECT", SV_EF_NAME[ef], ef * 1000 / (SA_EFS - 1), false);
        sv_card_num(&c[1], "DEPTH", s->efv[p][0], 0, 100);
        sv_card_num(&c[2], ef >= SA_EF_PHASER ? "SPEED" : "TONE", s->efv[p][1], 0, 100);
        sv_card_num(&c[3], "MIX", s->efv[p][2], 0, 100);
        if (!ef) for (int k = 1; k < 4; ++k) sv_card_off(&c[k]);
        else if (!s->efv[p][2]) { sv_card_off(&c[1]); sv_card_off(&c[2]); }   /* (MIX 0: not heard) */
        break;
    }
    case SVP_PUMP: {
        const sa_pumpl *q = &s->pl[sv_clampi(lc->part, 0, SA_SYNTHS - 1)];
        sv_fmt_int(t, q->depth);
        sv_cat(t, " %", sizeof t);
        sv_card_txt(&c[0], "DEPTH", t, q->depth * 10, false);
        sv_card_num(&c[1], "RELEASE", q->rel, 0, 100);
        {
            static const char *const SRC[SA_PSRCS] = {"KICK", "BEAT", "8THS", "OFFBEAT"};
            sv_card_txt(&c[2], "SOURCE", SRC[q->src % SA_PSRCS], q->src * 1000 / (SA_PSRCS - 1), false);
        }
        sv_card_txt(&c[3], "PUMP", q->on ? "ON" : "OFF", -1, false);
        {   /* (Overfall FM) a LEAD, PLUCK or SFX: ON/OFF, RELEASE, SOURCE not heard (its DEPTH is): not shown */
            int ro = sa_role(s, sv_clampi(lc->part, 0, SA_SYNTHS - 1));
            if (ro == SA_RO_LEAD || ro == SA_RO_SFX || ro == SA_RO_PLUCK) for (int k = 1; k < 4; ++k) sv_card_off(&c[k]);
        }
        break;
    }
    case SVP_TRACK:
        sv_track_cards(u, l, c);
        break;
    case SVP_INSTR: {                              /* (0.7) INSTRUMENT: INSTR through the ones KIND and MOOD leave */
        uint16_t list[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1];
        int kd, md, n = sv_ins_now(u, l, list, &kd, &md), at = -1;
        bool mine = sv_mine_on(u, l);
        if (mine) {                                /* (0.9) MINE */
            uint8_t mi[SV_MINE + SV_MINE_NEW];
            int now = sv_mine_of(u, l);
            n = sv_mine_list(s, l, mi);
            for (int k = 0; k < n; ++k) if (mi[k] == now) at = k;
        } else for (int k = 0; k < n; ++k) if (list[k] == lc->sound) at = k;
        sv_card_txt(&c[0], "INSTR", sv_sname(u, l), at >= 0 && n > 1 ? at * 1000 / (n - 1) : -1, false);
        c[0].name = true;
        sv_card_txt(&c[1], "KIND", mine ? "MINE" : SAS_KIND[kd], mine ? 1000 : kd * 1000 / SAS_KINDS, false);
        if (mine) sv_card_off(&c[2]);
        else sv_card_txt(&c[2], "MOOD", SAS_MOOD[md], md * 1000 / (SAS_MOODS - 1), false);
        sv_card_off(&c[3]);
        if (u->view != SV_V_DRUMS && sa_glides(s, lc->part)) {   /* (Overfall FM) GLIDE */
            int gl = sa_glide(s, lc->part);              /* (SOLO to the left of OFF, POLY to the right) */
            char gv[12] = "OFF";
            if (gl) { sv_cpy(gv, gl < 0 ? "SOLO " : "POLY ", sizeof gv); sv_fmt_int(gv + 5, gl < 0 ? -gl : gl); }
            sv_card_txt(&c[3], "GLIDE", gv, (gl + 100) * 5, false);
        }
        break;
    }
    case SVP_SPACE: case SVP_MOVE: {               /* (Overfall FM) Siren Space: the place, the movement */
        static const char *const MV[4] = {"STILL", "ORBIT", "SWAY", "FLY-BY"};
        static const char *const SP[8] = {"16 BARS", "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2 BAR", "1/4 BAR", "1/8 BAR"};
        int p = sv_track_part(u);
        {
            int az = s->sp[p].az * 5;
            if (az > 0) { t[0] = '+'; sv_fmt_int(t + 1, az); } else sv_fmt_int(t, az);
            sv_card_txt(&c[0], "ANGLE", t, (s->sp[p].az + 36) * 1000 / 72, false);
            sv_card_num(&c[1], "DIST", s->sp[p].dist, 0, 100);
            sv_card_txt(&c[2], "SPEED", SP[s->sp[p].speed % 8], s->sp[p].speed * 1000 / 7, false);   /* (HEIGHT's
                                                     * place: the orbit's speed beside MOVE; STILL: none) */
            if (!s->sp[p].move) sv_card_off(&c[2]);
            sv_card_txt(&c[3], "MOVE", MV[s->sp[p].move % 4], s->sp[p].move * 1000 / 3, false);
            if (p == SA_PART_DRUMS || p == 2) { sv_card_off(&c[2]); sv_card_off(&c[3]); }   /* (BASS, DRUMS: MOVE hardly
                                                     * heard) */
        }
        break;
    }
    case SVP_FEEL: case SVP_FEEL2: {               /* (Overfall FM) FEEL: ENERGY DENSITY SWING GROOVE, BRIGHT MOOD COMPLEX HUMANIZE */
        static const char *const FN[8] = {"ENERGY", "DENSITY", "SWING", "GROOVE", "BRIGHT", "MOOD", "CMPLX", "HUMAN"};
        const int8_t *fl = s->fl[sv_track_part(u)];
        int fls[8], nf = sv_feel_list(u, fls), lo = sv_page_now(u) == SVP_FEEL2 ? 4 : 0;
        for (int i = 0; i < 4; ++i) {              /* (only the ones heard on this track) */
            if (lo + i >= nf) { sv_card_off(&c[i]); continue; }
            int f = fls[lo + i];
            sv_card_num(&c[i], FN[f], SA_FL_FROM0(f) ? fl[f] : 50 + fl[f], 0, 100);
        }
        break;
    }
    case SVP_HAND:                                 /* MANUAL, (Overfall FM) TYPE and MUTE */
        sv_card_txt(&c[0], "MANUAL", v->hand ? "ON" : "OFF", -1, false);
        if (u->view == SV_V_DRUMS) {
            sv_card_num(&c[1], "ACCENT", v->env, 0, 100);
        } else sv_card_off(&c[1]);                 /* (TYPE: the INSTRUMENT page's KIND) */
        sv_card_txt(&c[2], "MUTE", v->mute ? "ON" : "OFF", -1, false);
        sv_card_off(&c[3]);
        break;
    case SVP_KIT:
        sv_card_txt(&c[0], "KIT", sa_kit_name(s->kit), s->kit * 1000 / (SA_KITS - 1), false);
        sv_card_num(&c[1], "TUNE", s->ktune, 0, 100);
        sv_card_num(&c[2], "TONE", s->ktone, 0, 100);
        sv_card_num(&c[3], "DECAY", s->kdecay, 0, 100);
        break;
    default:
        for (int i = 0; i < 4; ++i) sv_card_off(&c[i]);
        break;
    }
}

/* ---- the header: playing, the tempo, where you are, the drop's badge, the battery ---- */
static void sv_head_title(const sa_ui *u, char *t, unsigned n)
{
    t[0] = 0;
    if (sv_home_plain(u) && u->hot_ms > 0 && u->hot >= 0 && u->hot < 4) {   /* (Overfall FM) HOME has no cards: the knob
                                                    * turned, its name and value up here */
        sv_card c[4];
        sv_cards_of((sa_ui *)u, c);
        if (!c[u->hot].off) {
            sv_cpy(t, c[u->hot].label, n);
            sv_cat(t, " ", n);
            sv_cat(t, c[u->hot].val, n);
            return;
        }
    }
    switch (u->page) {
    case SV_PG_MAIN:
        sv_cpy(t, u->home2 == 1 ? "GROOVE  SPACE" : u->home2 == 2 ? "GROOVE  PARTS" : u->home2 == 3 ? "HOME  VIEW" :
                  u->home2 == 4 ? "ADD TRACK" : u->g->playing ? u->g->chord_name : "HOME", n);
        break;
    case SV_PG_KEY: sv_cpy(t, u->key3 ? "MY CHORDS" : "KEY", n); break;
    case SV_PG_SETS: sv_cpy(t, "PATTERNS", n); break;
    case SV_PG_WIZ:
        sv_cpy(t, "COMPOSE: ", n);
        sv_cat(t, SV_WZ_NAME[sv_clampi(u->wz_step, 0, SV_WZ_N - 1)], n);
        break;
    case SV_PG_START: sv_cpy(t, "START", n); break;
    case SV_PG_MIXER: sv_cpy(t, u->mixmute == 6 ? "MASTER" : u->mixmute == 5 ? "CHAIN" : u->mixmute == 4 ? "LIVE" : u->mixmute == 3 ? "STYLE" : "MIXER", n); break;
    case SV_PG_EDIT:
        sv_cpy(t, sv_vname(u, u->view), n);
        sv_cat(t, "  EDIT", n);
        break;
    case SV_PG_MENU: sv_cpy(t, u->menu4 ? "SESSIONS" : u->menu6 ? "CREDITS" : u->menu5 ? "DIAG" : u->menu3 ? "SYSTEM" : u->menu_rec ? "REC" : u->menu2 ? "MIDI" : "MENU", n); break;
    default:
        sv_cpy(t, sv_vname(u, u->view), n);
        sv_cat(t, "  ", n);
        sv_name_view = u->view; sv_name_eng = sv_px_eng(u);
        sv_cat(t, sv_steps_on(u) ? "STEPS" : sv_page_name(sv_page_now(u)), n);
        if (u->rec) sv_cat(t, "  REC", n);
        break;
    }
}
static void sv_draw_head(sa_ui *u)
{
    const sa_groove *g = u->g;
    char b[16], m[40], bd[16];
    bool hot = u->hot == 8 && u->hot_ms > 0;
    int pend = sa_pending(g);
    sv_head_title(u, m, sizeof m);
    bd[0] = 0;
    if (g->drop_armed || (g->set_next && !u->arm_chain)) {   /* (the CHAIN's own next pattern: no badge) */
        sv_cpy(bd, "ON THE 1", sizeof bd);
    } else if (pend) {
        sv_fmt_int(bd, pend);
        sv_cat(bd, " TO DROP", sizeof bd);
    } else if (g->freeze) {
        sv_cpy(bd, "FREEZE", sizeof bd);           /* (Overfall FM) nothing moves on by itself */
    }
    bool dot = u->busy_ms > 0 && (u->busy_ms / 125) % 2 == 0;   /* (Overfall FM) LIFEGUARD at work (notes held back,
                                                    * voices let go: the load): a red dot top centre, blinking */
    uint32_t sig = (uint32_t)(u->busy_ms > 0) * 40503u + (uint32_t)dot * 977u + (uint32_t)u->busy_kind * 131u +
                   sv_hash(sv_hash((uint32_t)g->playing * 3u + (uint32_t)g->s.bpm * 101u + ux.gen * 13u +
                                   (uint32_t)u->batt * 7777u + (uint32_t)hot * 23u +
                                   (uint32_t)sv_clampi(u->cpu, 0, 999) * 65537u +
                                   (uint32_t)sv_clampi(u->cpu1, 0, 999) * 7919u + (uint32_t)u->cpu2_run * 31u, m), bd);
    if (!u->force && sig == u->sig_head)
        return;
    u->sig_head = sig;
    cv_begin(240, SV_HEAD, T_BG);
    sv_icon_mid(8, SV_HEAD / 2, 16, g->playing ? ICON_X_PLAY : ICON_X_STOP, g->playing ? T_THEME : T_MID, T_BG);
    sv_fmt_int(b, g->s.bpm);
    cv_text_on(28, CAP_IN(M, SV_HEAD), &AF_M, b, hot ? T_ACCENT : T_TEXT, T_BG);
    int32_t right = 208;
    if (u->loadm) {   /* (Overfall FM) the CPU, beside the battery (DIAG on): the audio's load now, in % (85 and up: the
         * accent, voices go); CORE 1 running: both cores, the first's / the second's */
        char c[12], a[6];
        int cp = sv_clampi(u->cpu, 0, 999), c1 = sv_clampi(u->cpu1, 0, 999);
        sv_fmt_int(c, cp);
        if (u->cpu2_run) { sv_cat(c, "/", sizeof c); sv_fmt_int(a, c1); sv_cat(c, a, sizeof c); if (c1 > cp) cp = c1; }
        sv_cat(c, "%", sizeof c);
        int32_t w = text_w(&AF_S, c);
        cv_text_on(199 - w, CAP_IN(S, SV_HEAD), &AF_S, c, cp >= 85 ? T_ACCENT : cp >= 70 ? T_TEXT : T_MID, T_BG);
        right = 199 - w - 6;
    }
    if (bd[0] && !(u->msg_ms > 0 && m[0])) {     /* (a message just now: it gets the room, the badge back after it) */
        int32_t w = text_w(&AF_S, bd) + 6;
        cv_rrect(right - w, 4, w, SV_HEAD - 8, 3, T_ACCENT, T_BG);
        cv_text_in(right - w, 4 + CAP_IN(S, SV_HEAD - 8), w, &AF_S, bd, T_INK, T_ACCENT);
        right -= w + 4;
    }
    if (u->busy_ms > 0 && right > 114) right = 114;   /* (the dot's room: the title up to it) */
    if (m[0])
        cv_free_text(62, CAP_IN(S, SV_HEAD), &AF_S, m, u->msg_ms > 0 ? T_TEXT : T_THEME, T_BG, right - 62);
    if (dot) {                                     /* (the step's colour, the same on every LOOK) */
        static const uint16_t LG_COL[6] = {RGB(255, 220, 0), RGB(255, 220, 0), RGB(60, 150, 255), RGB(255, 120, 0),
                                           RGB(170, 80, 255), RGB(240, 40, 40)};   /* (yellow, blue, orange, purple; red a
                                                                                    * MISS) */
        static const char *const LG_CH[6] = {"H", "H", "T", "S", "C", "M"};   /* (HOLD TAILS SHED CUT MISS) */
        int k = u->busy_kind < 6 ? u->busy_kind : 5;
        if (u->g->s.palette % NPALETTES >= UI_CVD_INDEX)   /* (a look for colour blindness: its letter, no colour) */
            cv_free_text(116, CAP_IN(S, SV_HEAD), &AF_S, LG_CH[k], T_ACCENT, T_BG, 14);
        else
            cv_rrect(116, SV_HEAD / 2 - 4, 8, 8, 4, LG_COL[k], T_BG);
    }
    {
        static const uint8_t BAT[5] = {ICON_X_BAT0, ICON_X_BAT1, ICON_X_BAT3, ICON_X_BAT4, ICON_X_BAT_CHG};
        int lv = sv_clampi(u->batt, 0, 4);
        sv_icon_mid(214, SV_HEAD / 2, 24, BAT[lv], lv == 1 ? T_ACCENT : lv == 0 ? T_MID : T_THEME, T_BG);
    }
    cv_blit(0, 0);
}

/* ---- the footer: the bar as 16 dashes, where you are (a layer: a dot a page), what the next press does ---- */
static void sv_draw_foot(sa_ui *u)
{
    const sa_groove *g = u->g;
    int now = sv_now(g);
    char l[24], r[24];
    int pg[SV_MAXPAGES], np = 0;
    l[0] = r[0] = 0;
    if (u->page == SV_PG_LAYER) {
        np = sv_pages(u, pg);
        sv_cpy(l, sv_vname(u, u->view), sizeof l);
    } else {
        sv_cpy(l, u->page == SV_PG_MAIN ? (u->home2 == 4 ? "ADD TRACK" : "HOME") : u->page == SV_PG_KEY ? "KEY" : u->page == SV_PG_SETS ? "PATTERNS" : u->page == SV_PG_WIZ ? "COMPOSE" : u->page == SV_PG_START ? "START" :
                  u->page == SV_PG_MIXER ? (u->mixmute == 6 ? "MASTER" : u->mixmute == 5 ? "CHAIN" : "MIXER") : u->page == SV_PG_EDIT ? sv_vname(u, u->view) : "MENU", sizeof l);
    }
    if (g->rec_state) {                            /* (Overfall FM) REC */
        sv_cpy(r, g->rec_state == SA_REC_COUNT ? "REC: COUNT-IN" : "REC: RECORDING", sizeof r);
    } else if (u->page == SV_PG_START) {
        sv_cpy(r, "SEQ: START", sizeof r);
    } else if (u->page == SV_PG_MENU && u->menu4) {
        sv_cpy(r, u->ss_act ? "SEQ: SAVE" : "SEQ: LOAD", sizeof r);
    } else if (u->page == SV_PG_WIZ) {
        sv_cpy(r, u->wz_mode ? "SEQ: START" : "SEQ: WRITE IT", sizeof r);
    } else if (u->page == SV_PG_SETS) {
        static const char *const ACT[SV_SA_ACTS] = {"SEQ: PLAY IT", "SEQ: SAVE INTO IT", "SEQ: CLEAR", "SEQ: NEW SONG", "SEQ: COMPOSE"};
        sv_cpy(r, g->set_next && !u->arm_chain ? "IN ON THE 1" : ACT[sv_wrap(u->set_act, SV_SA_ACTS)], sizeof r);
    } else if (u->page == SV_PG_MENU && u->menu2 && !u->menu_rec && !u->menu3 && u->ml_sel >= 0) {
        sv_cpy(r, "SEQ: CLEAR IT", sizeof r);
    } else if (sv_add_on(u)) {                     /* (Overfall FM) SEQ enters: here it adds, armed it deletes */
        sv_cpy(r, "SEQ: ADD", sizeof r);
    } else if (u->del_arm) {
        sv_cpy(r, "SEQ: DELETE", sizeof r);
    } else if (u->page == SV_PG_EDIT) {            /* (Overfall FM) EDIT is live: SEQ keeps it, FILL's CURR takes it back */
        sv_cpy(r, "SEQ: DONE", sizeof r);
    } else if (u->page == SV_PG_LAYER && u->sedit && u->mine_sv) {   /* (0.9) */
        sv_cpy(r, u->mine_ask ? "SEQ: YES" : u->mine_act ? "SEQ: DELETE" : "SEQ: SAVE", sizeof r);
    } else if (sa_pending(g)) {
        sv_cpy(r, g->drop_armed ? "DROPS ON THE 1" : "SEQ: DROP", sizeof r);
    } else if (u->rec) {
        sv_cpy(r, "KEYS: THE GATE", sizeof r);
    } else if (u->page == SV_PG_LAYER) {
        sv_cpy(r, "FX: ", sizeof r);
        sv_name_view = u->view; sv_name_eng = sv_px_eng(u);
        sv_cat(r, sv_page_name(pg[(sv_clampi(u->fx, 0, np - 1) + 1) % np]), sizeof r);
    } else if (u->page == SV_PG_MAIN) {
        sv_cpy(r, u->home2 == 3 ? "HOME: BACK" : u->home2 == 4 ? "SEQ: ADD" : u->hsel > 0 ? "FX: OPEN" : u->home2 == 1 ? "FX: ADD TRACK" : u->home2 == 2 ? "FX: SPACE" : "FX: STYLE", sizeof r);
    } else if (u->page == SV_PG_MIXER) {
        sv_cpy(r, u->mixmute == 6 ? "GLO: BACK" : u->mixmute == 5 ? "GLO: MASTER" : u->mixmute == 4 ? (u->g->set_next && !u->arm_chain ? "IN ON THE 1" : u->g->playing && sa_build_peek(u->g) >= 0 ? "SEQ: NEXT IN" : "SEQ: SET IT UP") : u->mixmute == 3 ? (u->g->set_next && !u->arm_chain ? "IN ON THE 1" : "SEQ: A NEW GROOVE") : "GLO: STYLE", sizeof r);
    }
    if (u->ml_state) sv_cpy(r, u->ml_state == ML_PICK ? "LEARN: TURN A KNOB" : "LEARN: MOVE IT", sizeof r);
    uint32_t sig = sv_hash(sv_hash((uint32_t)(now + 1) * 7u + (uint32_t)g->playing * 3u + ux.gen * 11u +
                                   (uint32_t)u->fx * 101u + (uint32_t)np * 1009u, l), r);
    if (!u->force && sig == u->sig_foot)
        return;
    u->sig_foot = sig;
    cv_begin(240, SV_FOOT_H, T_BG);
    for (int i = 0; i < 16; ++i)
        cv_rect(10 + i * 14, 6, 10, 2, i < now ? T_THEME : i == now ? T_ACCENT : T_LINE);
    cv_free_text(10, 17, &AF_M, l, T_THEME, T_BG, 90);
    int32_t lw = 10 + text_w(&AF_M, l);
    for (int i = 0; i < np; ++i)                   /* the layer's pages: the one open lit */
        cv_rect(6 + lw + i * 7, 22, 4, 4, i == u->fx ? T_ACCENT : T_LINE);
    int32_t yb = 17 + AF_M_CAP_Y + AF_M_CAP_H - AF_S_CAP_Y - AF_S_CAP_H;
    if (r[0]) cv_text_r(230, yb, &AF_S, r, sa_pending(g) || g->set_next || u->rec || u->ml_state ? T_ACCENT : T_MID, T_BG);
    cv_blit(0, SV_FOOT_Y);
}

/* ---- the panels ----------------------------------------------------------------------------------------------- */
static void sv_panel_begin(void)
{
    cv_begin(240, SV_PANEL_H, T_BG);
    cv_rrect(3, 0, 234, SV_PANEL_H, 4, T_SURF, T_BG);
}
static uint16_t sv_well(void) { return ux_mix(T_SURF, T_LINE, 100); }
static void sv_label(int32_t x, int32_t y, const char *s, uint16_t c) { cv_text_on(x, y, &AF_S, s, c, T_SURF); }

/* a bar as 16 cells: on, the one playing lit */
static void sv_strip(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t bits, int now, uint16_t on, bool muted)
{
    int32_t cw = w / 16;
    for (int i = 0; i < 16; ++i) {
        bool b = (bits >> i) & 1u;
        uint16_t c = b ? (muted ? T_DIM : on) : sv_well();
        if (i == now && !muted) c = b ? T_TEXT : ux_mix(T_SURF, T_TEXT, 30);
        cv_rect(x + i * cw + 1, y, cw - 2 > 1 ? cw - 2 : 1, h, c);
    }
}


static void sv_panel_steps(sa_ui *u)
{
    sa_groove *g = u->g;
    sa_code o = *sv_ed(u);
    sa_own_make(g, &o);                            /* (a ready pattern as its steps: the first key makes it own) */
    bool pend = sa_layer_pending(g, u->layer);
    int now = g->playing && g->tick >= 0 ? g->tick / SA_TPS : -1, lo = 127, hi = 0;
    for (int k = 0; k < 16; ++k)
        if (o.sn[k] != SA_NO_NOTE && !((o.chord >> k) & 1u)) {
            if (o.sn[k] < lo) lo = o.sn[k];
            if (o.sn[k] > hi) hi = o.sn[k];
        }
    if (lo > hi) { lo = 36; hi = 48; }
    if (hi - lo < 12) { int m = (lo + hi) / 2; lo = m - 6; hi = m + 6; }
    char t[32];
    sa_pat_label(sv_ed(u), t, sizeof t);
    cv_free_text(10, 3, &AF_S, t, pend ? T_ACCENT : T_THEME, T_SURF, 150);
    cv_text_r(230, 3, &AF_S, sa_chordy(&u->g->s, &o) ? "KEYS: CHORDS" : "KEYS: NOTES", T_ACCENT, T_SURF);
    int32_t y0 = 18, h = 80;
    for (int k = 0; k < 16; ++k) {
        int32_t x = 8 + k * 14;
        cv_rect(x, y0, 1, h, k % 4 ? ux_mix(T_SURF, T_LINE, 60) : T_LINE);
        if (k == now) cv_rect(x + 6, y0, 1, h, T_ACCENT);
        bool chord = (o.chord >> k) & 1u, note = o.sn[k] != SA_NO_NOTE;
        int32_t w = o.sl[k] * 14 - 2;
        if (x + w > 232) w = 232 - x;
        uint16_t c = pend ? T_ACCENT : T_THEME;
        if (chord) {
            for (int r = 0; r < 3; ++r) cv_rrect(x + 1, y0 + h / 2 - 12 + r * 9, w, 6, 2, c, T_SURF);
        } else if (note) {
            int32_t y = y0 + h - 8 - (o.sn[k] - lo) * (h - 10) / (hi - lo);
            cv_rrect(x + 1, y, w, 6, 2, c, T_SURF);
        }
    }
    int st = sv_clampi(u->scur, 0, 15);
    cv_rrect(8 + st * 14 - 1, y0 - 2, 15, h + 4, 2, T_TEXT, T_SURF);
    cv_rrect(8 + st * 14, y0 - 1, 13, h + 2, 2, T_SURF, T_TEXT);
    for (int k = 0; k < 16; ++k) {                 /* (the cursor's frame redrawn over: its notes on top) */
        if (k != st) continue;
        bool chord = (o.chord >> k) & 1u, note = o.sn[k] != SA_NO_NOTE;
        int32_t x = 8 + k * 14, w = o.sl[k] * 14 - 2;
        if (x + w > 232) w = 232 - x;
        uint16_t c = pend ? T_ACCENT : T_THEME;
        if (chord) for (int r = 0; r < 3; ++r) cv_rrect(x + 1, y0 + h / 2 - 12 + r * 9, w, 6, 2, c, T_SURF);
        else if (note) cv_rrect(x + 1, y0 + h - 8 - (o.sn[k] - lo) * (h - 10) / (hi - lo), w, 6, 2, c, T_SURF);
    }
    if (!sa_chord_can(&g->s, &o)) {
        cv_text_on(10, 104, &AF_S, "KNOB 1: STEP. KEY OR KNOB 3: NOTE", T_DIM, T_SURF);
    } else if (sa_chordy(&g->s, &o)) {             /* (Overfall FM) MODE: what a key does */
        cv_text_on(10, 104, &AF_S, "A LIT KEY: ITS CHORD. KNOB 3: MODE", T_DIM, T_SURF);
    } else if (((o.chord >> st) & 1u) && o.sn[st] > 2) {   /* (a step's own chord: its name) */
        char a[12], b[40];
        sa_chord_label(g->ed_harm.key + o.sn[st], sa_ft_get(&o, st), a, sizeof a);
        sv_cpy(b, "THIS STEP: ", sizeof b);
        sv_cat(b, a, sizeof b);
        sv_cat(b, ". KEYS TOGETHER: A CHORD", sizeof b);
        cv_text_on(10, 104, &AF_S, b, T_DIM, T_SURF);
    } else {
        cv_text_on(10, 104, &AF_S, "A KEY: A NOTE. KEYS TOGETHER: A CHORD", T_DIM, T_SURF);
    }
}

static void sv_panel_gate(sa_ui *u)
{
    sa_groove *g = u->g;
    int l = sv_clampi(u->layer, 0, SA_LAYERS - 1);
    const sa_gate *e = &g->ed_gate[l];
    bool pend = memcmp(e, &g->s.gate[l], sizeof *e) != 0;
    int now = g->playing && g->tick >= 0 ? g->tick / SA_TPS : -1;
    uint16_t m = sa_gate_on(e) ? sa_gate_mask(e) : 0;
    char t[32];
    sa_gate_label(e, t, sizeof t);
    cv_text_on(10, 36, &AF_S, t, pend ? T_ACCENT : T_THEME, T_SURF);
    cv_text_r(230, 36, &AF_S, "NO NEW ATTACK", T_DIM, T_SURF);
    /* the gain over the bar: each step open for WIDTH, down by DEPTH between */
    int32_t y0 = 52, h = 30, closed = h * e->depth / 100;
    for (int k = 0; k < 16; ++k) {
        int32_t x = 8 + k * 14, ow = 14 * e->width / 100;
        bool on = (m >> k) & 1u;
        uint16_t c = pend ? T_ACCENT : T_THEME;
        cv_rect(x, y0 + h - 2, 14, 2, sv_well());
        if (on) cv_rect(x, y0, ow > 1 ? ow : 1, h, k == now ? T_TEXT : c);
        if (on && ow < 14) cv_rect(x + ow, y0 + closed, 14 - ow, h - closed, ux_mix(T_SURF, c, 30));
        if (!on) cv_rect(x, y0 + closed, 14, h - closed, ux_mix(T_SURF, c, 30));
    }
    for (int k = 0; k < 16; ++k) {                 /* the 16 step keys */
        int32_t x = 8 + k * 14;
        bool on = (m >> k) & 1u;
        cv_rrect(x, 88, 12, 12, 2, on ? (pend ? T_ACCENT : T_THEME) : sv_well(), T_SURF);
        if (k % 4 == 0) cv_rect(x, 102, 12, 2, T_DIM);
    }
    cv_text_on(10, 108, &AF_S, u->rec ? "KEYS: ITS STEPS" : "REC: ITS STEPS ON THE KEYS", T_DIM, T_SURF);
}


static void sv_panel_arp(sa_ui *u)
{
    sa_groove *g = u->g;
    const sa_code *e = sv_ed(u);
    int32_t Y = 36;
    char t[24];
    sv_cpy(t, "CHORD ", sizeof t);
    sv_cat(t, g->chord_name, sizeof t);
    sv_label(10, Y, t, T_MID);
    if (e->amode == SA_AR_OFF) {
        sv_label(10, Y + 24, "OFF: TURN MODE TO START IT", T_MID);
        return;
    }
    /* the order over the chord's tones and the octaves, a bar's worth of the rate (up to 32) */
    static const uint8_t RT[SA_RATES] = {24, 12, 8, 6, 4, 3};
    int ns = 3 * sv_clampi(e->arange, 1, 4), steps = 96 / RT[e->arate % SA_RATES];
    if (steps > 32) steps = 32;
    int32_t cw = 224 / steps, h = 64;
    for (int i = 0; i < steps; ++i) {
        int k;
        switch (e->amode) {                        /* (as sa_layer.c arp_pick, for the picture) */
        case SA_AR_DOWN: k = ns - 1 - i % ns; break;
        case SA_AR_UPDOWN: { int p = i % (2 * ns - 2); k = p < ns ? p : 2 * ns - 2 - p; break; }
        case SA_AR_DOWNUP: { int p = i % (2 * ns - 2); k = ns - 1 - (p < ns ? p : 2 * ns - 2 - p); break; }
        case SA_AR_CONVERGE: { int q = i % ns; k = q % 2 ? ns - 1 - q / 2 : q / 2; break; }
        case SA_AR_DIVERGE: { int q = ns - 1 - i % ns; k = q % 2 ? ns - 1 - q / 2 : q / 2; break; }
        case SA_AR_RANDOM: k = (int)((uint32_t)(i * 2654435761u) >> 28) % ns; break;
        case SA_AR_THUMB: { int q = i % (2 * ns - 2); k = q % 2 ? 1 + q / 2 : 0; break; }
        case SA_AR_PINKY: { int q = i % (2 * ns - 2); k = q % 2 ? q / 2 : ns - 1; break; }
        case SA_AR_STRUM: k = -1; break;
        case SA_AR_P21: case SA_AR_P31: {          /* (Overfall FM: as sa_layer.c layer_bar) */
            int j = i / 2, a = e->amode == SA_AR_P21 ? 3 * j % ns : 3 * (j / 3) % ns, n = e->amode == SA_AR_P21 ? 2 : 3;
            int32_t x = 8 + i * cw;
            if (!(i & 1)) {
                for (int s = 0; s < n; ++s)
                    cv_rect(x + 1, Y + 16 + h - 6 - (a + s) % ns * (h - 8) / ns, cw - 2 > 1 ? cw - 2 : 1, 4, T_ACCENT);
            } else {
                int s1 = e->amode == SA_AR_P21 ? (a + 2) % ns : (a + j % 3) % ns;
                cv_rect(x + 1, Y + 16 + h - 6 - s1 * (h - 8) / ns, cw - 2 > 1 ? cw - 2 : 1, 4, T_ACCENT);
            }
            continue;
        }
        default: k = i % ns; break;
        }
        int32_t x = 8 + i * cw;
        if (k < 0) {
            for (int s = 0; s < ns; ++s)
                cv_rect(x + 1, Y + 16 + h - 6 - s * (h - 8) / ns, cw - 2 > 1 ? cw - 2 : 1, 4, T_ACCENT);
        } else {
            cv_rect(x + 1, Y + 16 + h - 6 - k * (h - 8) / ns, cw - 2 > 1 ? cw - 2 : 1, 4, T_ACCENT);
        }
    }
}

static void sv_panel_key(sa_ui *u)
{
    sa_groove *g = u->g;
    const sa_harm *e = &g->ed_harm;
    char t[32];
    sv_cpy(t, sa_note_name(e->key), sizeof t);
    sv_cat(t, " ", sizeof t);
    sv_cat(t, sa_scale_name(e->scale), sizeof t);
    cv_text_on(10, 6, &AF_M, t, memcmp(e, &g->s.harm, sizeof *e) ? T_ACCENT : T_THEME, T_SURF);
    sa_prog_name(e->prog, t, sizeof t);
    sv_label(10, 34, t, T_TEXT);
    if (u->key3) {                                 /* (Overfall FM) MY CHORDS: the chords in a row, the one picked lit */
        int n = sv_clampi(e->myn, 1, 8);
        for (int k = 0; k < n; ++k) {
            char a[12];
            sa_chord_label(e->my[k] & 15, e->my[k] >> 4, a, sizeof a);
            int x = 10 + (k % 4) * 55, y = 56 + (k / 4) * 18;
            cv_text_on(x, y, &AF_S, a, k == sv_clampi(u->myslot, 0, n - 1) ? T_ACCENT : T_TEXT, T_SURF);
        }
        sv_label(10, 96, "A KEY: THE CHORD'S ROOT. SEQ: DROP IT.", T_DIM);
        return;
    }
    if (u->key2) {                                 /* (Overfall FM) KEY 2 */
        static const char *const CX[SA_CXS] = {"ROOT, THIRD AND FIFTH.", "AND THE SEVENTH: SOFTER.",
                                               "AND THE NINTH ON TOP: OPEN."};
        sv_label(10, 56, "A WHOLE CHORD'S NOTES, AT ONCE.", T_MID);
        sv_label(10, 72, CX[u->g->s.chx % SA_CXS], T_MID);
        sv_label(10, 92, "SCL: BACK.", T_DIM);
        return;
    }
    sv_label(10, 56, "THE SYNTH LAYERS FOLLOW THE", T_MID);
    sv_label(10, 72, "CHORD, THE DRUMS DO NOT.", T_MID);
    sv_label(10, 92, "IT DROPS WITH REC, ON THE 1.", T_MID);
    sv_label(10, 106, "SCL: CHORD (TRIADS, 7THS, 9THS)", T_DIM);
    if (g->playing) {
        sv_cpy(t, "NOW ", sizeof t);
        sv_cat(t, g->chord_name, sizeof t);
        cv_text_r(230, 10, &AF_S, t, T_ACCENT, T_SURF);
    }
}

/* SETS: the eight sets and LAST, a row each (its tempo and key), the one picked lit; beside them what it holds (its
 * kit, its synth sounds) */
static void sv_panel_sets(sa_ui *u)
{
    for (int i = 0; i < SV_SLOTS; ++i) {
        const sv_set_info *si = &u->sets[i];
        int32_t y = 4 + i * 13;
        bool on = i == u->set_slot;
        char t[24], a[8];
        if (on) cv_rect(6, y - 1, 108, 13, sv_well());
        uint16_t bg = on ? sv_well() : T_SURF;
        if (i == SV_LAST) sv_cpy(a, "L", sizeof a);
        else sv_fmt_int(a, i + 1);
        cv_text_on(10, y + 1, &AF_S, a, on ? T_ACCENT : i == SV_LAST ? T_THEME : T_MID, bg);
        if (si->wait) {
            sv_cpy(t, "WAITS", sizeof t);
        } else if (!si->used) {
            sv_cpy(t, i == SV_LAST ? "LAST: NONE" : "EMPTY", sizeof t);
        } else {
            sv_fmt_int(t, si->bpm);
            sv_cat(t, " ", sizeof t);
            sv_cat(t, sa_note_name(si->key % 12), sizeof t);
            sv_cat(t, si->scale == SA_SC_MAJOR ? " MAJ" : si->scale == SA_SC_DORIAN ? " DOR" :
                      si->scale == SA_SC_PHRYGIAN ? " PHR" : si->scale == SA_SC_LYDIAN ? " LYD" : " MIN", sizeof t);
        }
        cv_text_fit(26, y + 1, &AF_S, t, si->wait ? T_ACCENT : on ? T_ACCENT : si->used ? T_TEXT : T_DIM, bg, 86);
    }
    cv_rect(120, 6, 1, 110, T_LINE);
    int k = sv_clampi(u->set_slot, 0, SV_SLOTS - 1);
    const sv_set_info *si = &u->sets[k];
    if (si->wait) {
        sv_label(128, 6, si->wait == 2 ? "CLEARS WHEN" : "SAVES WHEN", T_ACCENT);
        sv_label(128, 22, "STOPPED", T_ACCENT);
        return;
    }
    if (k == SV_LAST) {
        sv_label(128, 6, "LAST", T_THEME);
        if (!si->used) {
            sv_label(128, 26, "KEPT BY ITSELF", T_MID);
            sv_label(128, 42, "WHEN STOPPED", T_MID);
            return;
        }
    } else if (!si->used) {
        sv_label(128, 6, "EMPTY", T_DIM);
        sv_label(128, 26, "STORE KEEPS", T_MID);
        sv_label(128, 42, "WHAT PLAYS", T_MID);
        return;
    }
    int32_t y0 = k == SV_LAST ? 22 : 6;
    cv_text_fit(128, y0, &AF_S, sa_kit_name(si->kit), T_MID, T_SURF, 104);
    for (int n = 0; n < si->nsyn && n < SA_SYNTHS; ++n)
        cv_text_fit(128, y0 + 20 + n * 16, &AF_S, sas_of(si->snd[n])->name, T_TEXT, T_SURF, 104);
}

/* MIDI OUT: what went out, the newest on top (the layer, its channel, the note or the drum, the velocity) */
/* (Overfall FM) MIDI OUT: every track, its channel behind it (the ones not in the groove dim: the channel is kept for
 * when it is); PRESETS picks, KNOB 1 the channel, OFF: it sends nothing */
static void sv_panel_midi(sa_ui *u)
{
    int k = sv_clampi(u->midi_pick, 0, SA_TRACKS);
    uint16_t raise = ux_mix(T_SURF, T_TEXT, 10);
    for (int t = 0; t < SA_TRACKS; ++t) {
        int32_t y = 2 + t * 14, ch = u->midi_ch[SV_TK_PART[t]];
        bool lit = t == k, in = sa_track_in(u->g, t);
        uint16_t bg = lit ? raise : T_SURF;
        char a[8] = "CH ";
        if (lit) cv_rrect(6, y - 1, 228, 14, 3, raise, T_SURF);
        cv_rect(10, y + 1, 3, 10, lit ? T_ACCENT : T_DIM);
        cv_free_text(18, y - 3, &AF_M, sv_vname(u, SV_TK_VIEW[t]), lit ? T_TEXT : in ? T_MID : T_DIM, bg, 84);
        for (int i = 0; i < 2; ++i) {              /* OUT, then IN */
            int n = i ? u->midi_in[SV_TK_PART[t]] : ch;
            sv_cpy(a, i ? "IN " : "OUT ", sizeof a);
            if (n) sv_fmt_int(a + (i ? 3 : 4), n);
            else sv_cat(a, i ? "ANY" : "OFF", sizeof a);
            cv_text_r(i ? 226 : 164, y - 3, &AF_M, a, !n ? T_DIM : lit ? T_ACCENT : in ? T_THEME : T_DIM, bg);
        }
    }
    {   /* (0.9) KEYBOARD: what its program buttons pick */
        int32_t y = 2 + SA_TRACKS * 14;
        bool lit = k == SA_TRACKS;
        uint16_t bg = lit ? raise : T_SURF;
        if (lit) cv_rrect(6, y - 1, 228, 14, 3, raise, T_SURF);
        cv_rect(10, y + 1, 3, 10, lit ? T_ACCENT : T_DIM);
        cv_free_text(18, y - 3, &AF_M, "KEYBOARD", lit ? T_TEXT : T_MID, bg, 84);
        cv_text_r(226, y - 3, &AF_M, u->prog_tk ? "PROG TRACK" : "PROG INSTR", lit ? T_ACCENT : T_THEME, bg);
    }
    if (u->ml_sel >= 0 && u->ml_sel < sv_ml_count(u)) {
        char t[40];
        sv_ml_text(u, u->ml_sel, t, sizeof t);
        sv_label(10, 104, t, T_ACCENT);
    } else if (k == SA_TRACKS) sv_label(10, 104, u->prog_tk ? "ITS PROGRAM BUTTONS: A TRACK" : "ITS PROGRAM BUTTONS: AN INSTRUMENT", T_DIM);
    else sv_label(10, 104, "IN ANY: PLAYS WHILE PICKED", T_DIM);
}

static void sv_panel_sessions(sa_ui *u)         /* (Overfall FM, as Overfall's MENU > SESSIONS) a row each */
{
    int k = sv_clampi(u->ss_slot, -1, SV_SESS - 1);
    uint16_t raise = ux_mix(T_SURF, T_TEXT, 10);
    if (!u->ss_act) {                              /* (Overfall FM) LOAD: THE DEMO first, as Overfall's */
        bool lit = k < 0;
        if (lit) cv_rrect(6, 1, 228, 11, 3, raise, T_SURF);
        cv_free_text(28, 2, &AF_S, "THE DEMO", lit ? T_TEXT : T_MID, lit ? raise : T_SURF, 204);
    }
    for (int i = 0; i < SV_SESS; ++i) {
        const sv_ss_info *si = &u->sess[i];
        int32_t y = 13 + i * 11;
        char t[40];
        bool lit = i == k;
        if (lit) cv_rrect(6, y - 1, 228, 11, 3, raise, T_SURF);
        sv_fmt_int(t, i + 1);
        cv_free_text(10, y, &AF_S, t, lit ? T_ACCENT : T_MID, lit ? raise : T_SURF, 14);
        if (si->used) {
            sv_fmt_int(t, si->bpm);
            sv_cat(t, " ", sizeof t);
            sv_cat(t, sa_note_name(si->key), sizeof t);
            sv_cat(t, " ", sizeof t);
            sv_cat(t, sa_scale_name(si->scale), sizeof t);
            sv_cat(t, "  ", sizeof t);
            sv_cat(t, SAS_STYLE[si->style % SAS_NSTYLES].name, sizeof t);
        } else sv_cpy(t, "EMPTY", sizeof t);
        cv_free_text(28, y, &AF_S, t, !si->used ? T_DIM : lit ? T_TEXT : T_MID, lit ? raise : T_SURF, 204);
    }
    sv_label(10, 104, u->ss_act ? "PRESETS OR KNOB 1, SEQ SAVES" : "PRESETS OR KNOB 1, SEQ LOADS", T_DIM);
}
/* (Overfall FM) MENU > CREDITS: who it is built on, rolling up the panel (back to the start at the end) */
static const char *const SV_CREDITS[] = {
    "OVERFALL FM " SA_VERSION, "FOR THE M-VAVE FM-1", "",
    "FELUCCA 1.8.4", "HUGELTON", "THE FIRMWARE UNDERNEATH", "",
    "OVERFALL", "ITS SYNTHS, SOUNDS, STYLES", "AND WORKFLOW", "",
    "FM1-LOOM", "CHARLES VESTAL", "DRUM EDIT AFTER ITS STEPS", "",
    "FM1-BASE", "CHARLES VESTAL", "THE FM-1'S PLATFORM LAYER", "",
    "FELUCCA-BSP", "THE UPDATE SCREEN", "CHARLES VESTAL", "HENRI DAVID", "KAROLGRALEWSKI", "DREW ROBINSON", "",
    "VIBE FM SDK", "SVEN TROGUS", "THE MATHS OF THE SYNTHS", "",
    "SARDINE", "THE EXPERIENCE IT GREW FROM", "",
    "INTER TIGHT", "THE INTER PROJECT AUTHORS", "THE TYPEFACE (OFL)", "",
    "AC79 SDK", "ZHUHAI JIELI TECHNOLOGY", "",
    "THANK YOU FOR PLAYING",
};
static void sv_panel_credits(sa_ui *u)
{
    const int n = (int)(sizeof SV_CREDITS / sizeof SV_CREDITS[0]), lh = 14, top = 4, bot = SV_PANEL_H - 16;
    int span = SV_PANEL_H + n * lh, off = (int)((uint32_t)u->cred_ms / 40u % (uint32_t)span);   /* (25 px a second) */
    for (int i = 0; i < n; ++i) {
        int y = SV_PANEL_H - off + i * lh;
        if (y < top || y > bot || !SV_CREDITS[i][0]) continue;
        int w = text_w(&AF_S, SV_CREDITS[i]);
        bool name = i == 0 || (i > 0 && !SV_CREDITS[i - 1][0]);   /* (a block's first line: the name) */
        sv_label(120 - w / 2, y, SV_CREDITS[i], name ? T_TEXT : T_DIM);
    }
}
static void sv_panel_menu(sa_ui *u)
{
    if (u->menu4) { sv_panel_sessions(u); return; }
    if (u->menu6) { sv_panel_credits(u); return; }
    if (u->menu5) { sv_panel_diag(u); return; }
    if (u->menu3) {                                /* (Overfall FM) SYSTEM */
        sv_label(10, 8, "CORE 1: FELUCCA'S SECOND", T_TEXT);
        sv_label(10, 24, "PROCESSOR TAKES SOME TRACKS.", T_TEXT);
        sv_label(10, 44, "BETA. FROM THE NEXT POWER-ON;", T_MID);
        sv_label(10, 60, "IF IT MISREADS IT TURNS ITSELF", T_MID);
        sv_label(10, 76, "OFF AND ONE CORE PLAYS ON.", T_MID);
        sv_label(10, 92, u->cpu2_run ? "RUNNING NOW: TWO CORES" : "RUNNING NOW: ONE CORE", T_THEME);
        return;
    }
    if (u->menu_rec) {                             /* (0.9) REC: what it will do */
        const sa_groove *g = u->g;
        cv_free_text(10, 8, &AF_M, "REC, THEN:", T_THEME, T_SURF, 220);
        sv_label(10, 36, g->rec_cnt == 1 ? "IT STARTS ON THE NEXT 1" : g->rec_cnt == 2 ? "TWO BARS OF CLICKS" : "A BAR OF CLICKS", T_TEXT);
        sv_label(10, 54, g->rec_add ? "YOUR NOTES GO ON TOP" : "THE TRACK'S BAR IS EMPTIED", T_TEXT);
        sv_label(10, 72, g->rec_q == 2 ? "EACH ONTO THE NEAREST BEAT" : g->rec_q ? "EACH ONTO THE NEAREST 8TH" : "EACH ONTO THE NEAREST 16TH", T_TEXT);
        sv_label(10, 90, !g->rec_stop ? "REC AGAIN ENDS IT" : g->rec_stop == 1 ? "IT ENDS AFTER 1 BAR" : g->rec_stop == 2 ?
                 "ENDS AFTER 2 TIMES ROUND" : "ENDS AFTER 4 TIMES ROUND", T_TEXT);
        return;
    }
    if (u->menu2) { sv_panel_midi(u); return; }
    cv_text_on(10, 6, &AF_M, "OVERFALL FM " SA_VERSION, T_TEXT, T_SURF);
    cv_text_on(150, 10, &AF_S, "BUILD " SA_BUILD, T_MID, T_SURF);   /* (the commit, as the package's name has it) */
    cv_text_on(10, 28, &AF_S, "BASE: " SA_BASE " (HUGELTON)", T_MID, T_SURF);   /* (what it is built on) */
    cv_text_on(10, 42, &AF_S, "OVERFALL: SOUNDS, STYLES, WORKFLOW", T_MID, T_SURF);
    if (u->clock_ext) {                            /* (1.0.2) CLOCK EXT: the clock coming in, or none */
        char t[32], a[8];
        bool in = u->clock_in != 0;
        sv_cpy(t, "CLOCK IN: ", sizeof t);
        if (in) { sv_fmt_int(a, u->g->s.bpm); sv_cat(t, a, sizeof t); sv_cat(t, " BPM", sizeof t); }
        else sv_cat(t, "NONE YET", sizeof t);
        cv_text_on(10, 56, &AF_S, t, in ? T_THEME : T_DIM, T_SURF);
    } else {
        cv_text_on(10, 56, &AF_S, "DSP MATHS: VIBE FM SDK (TROGUS)", T_MID, T_SURF);
    }
}

/* (Overfall FM) MENU > DIAG: the cores' load now and the highest, PEAK (the worst half of the last second), BLOCK or
 * SHED, MISS */
static void sv_panel_diag(sa_ui *u)
{
    {   /* the CPU: the audio's load, its average over a tenth of a second, and its worst since the start (0.8.33: the
         * peak on a line of its own, under CPU: beside it, it ran into the percentage) */
        char t[40], a[8];
        if (u->bn_step >= 0) {                     /* (Overfall FM) BENCH: each case, average / worst, % of a half */
            static const char *const N[SV_BN_N] = {"IDLE", "AN 1", "AN 4", "FM 1", "FM 4", "PHYS 1", "PHYS 4", "WAVE 1",
                                              "WAVE 4", "TAPE 1", "TAPE 4", "DRUMS", "AN 12", "ALL", "AN 10", "FM 10"};
            for (int k = 0; k < SV_BN_N; ++k) {
                int32_t x = (k / 8) * 120 + 6, y = 4 + (k % 8) * 14;
                bool done = k < u->bn_step, now = k == u->bn_step;
                cv_text_on(x, y, &AF_S, N[k], now ? T_ACCENT : done ? T_TEXT : T_DIM, T_SURF);
                if (!done) continue;
                for (int m = 0; m < 2; ++m) {
                    int v = m ? u->bn_max[k] : u->bn_avg[k];
                    sv_fmt_int(t, v / 10);
                    a[0] = '.'; a[1] = (char)('0' + v % 10); a[2] = 0;
                    sv_cat(t, a, sizeof t);
                    cv_text_r(x + (m ? 110 : 76), y, &AF_S, t, m ? (v >= 1000 ? T_ACCENT : T_MID) : T_TEXT, T_SURF);
                }
            }
            return;
        }
        if (!u->loadm) {                           /* (Overfall FM) DIAG off: nothing measured */
            cv_text_on(10, 30, &AF_M, "DIAG OFF", T_MID, T_SURF);
            sv_label(10, 56, "KNOB 1: ON. OFF SPARES THE CPU", T_DIM);
            sv_label(10, 70, "THE MEASURING.", T_DIM);
            return;
        }
        if (u->ld) {                               /* the load scope: ~9 s, the worst half of each 46 ms, 0 .. 150 %;
                                                    * a line at 100 % (over it: a crack) and at 70 % (the voices' gate) */
            const int32_t x0 = 24, y0 = 4, h = 42;
            cv_rect(x0, y0 + h - h * 100 / 150, SV_LD_N, 1, T_ACCENT);
            cv_rect(x0, y0 + h - h * 70 / 150, SV_LD_N, 1, T_LINE);
            cv_text_r(x0 - 3, y0 + h - h * 100 / 150 - 4, &AF_S, "100", T_DIM, T_SURF);
            for (int i = 0; i < SV_LD_N; ++i) {
                int v = u->ld[(u->ld_w + i) % SV_LD_N], bh = (v > 150 ? 150 : v) * h / 150;
                if (bh > 0) cv_rect(x0 + i, y0 + h - bh, 1, bh, v >= 100 ? T_ACCENT : v >= 85 ? T_TEXT : T_THEME);
            }
        }
        for (int w = 0; w < 2; ++w) {              /* PEAK (the worst half of the last second, all in: a crack over 100)
                                                    * and WORST (the highest since DIAG went on, held to be read) */
            int pk = w ? u->wk_peak : u->peak, sq = w ? u->wk_seq : u->pk_seq, ev = w ? u->wk_ev : u->pk_ev;
            int32_t y = 52 + w * 12;
            sv_cpy(t, w ? "WORST " : "PEAK ", sizeof t);
            sv_fmt_int(a, sv_clampi(pk, 0, 999));
            sv_cat(t, a, sizeof t);
            sv_cat(t, " %", sizeof t);
            cv_text_on(6, y, &AF_S, t, pk >= 100 ? T_ACCENT : pk >= 85 ? T_TEXT : T_THEME, T_SURF);
            sv_cpy(t, "SEQ ", sizeof t);       /* (Overfall FM) of it: the sequencer, the notes started, the rest the voices */
            sv_fmt_int(a, sv_clampi(sq, 0, 999));
            sv_cat(t, a, sizeof t);
            sv_cat(t, " NOTE ", sizeof t);
            sv_fmt_int(a, sv_clampi(ev, 0, 999));
            sv_cat(t, a, sizeof t);
            sv_cat(t, " VOICE ", sizeof t);
            sv_fmt_int(a, sv_clampi(pk - sq - ev, 0, 999));
            sv_cat(t, a, sizeof t);
            cv_text_on(90, y, &AF_S, t, T_MID, T_SURF);
        }
        if (u->wk_peak > 0) {                      /* (Overfall FM) where WORST was: its bar and tick (the scope's top) */
            sv_cpy(t, "WORST ", sizeof t);             /* (bar:tick, then its tick's LINE SLICE NOTES, % of a half) */
            sv_fmt_int(a, u->wk_pos >> 8);
            sv_cat(t, a, sizeof t);
            sv_cat(t, ":", sizeof t);
            sv_fmt_int(a, u->wk_pos & 255);
            sv_cat(t, a, sizeof t);
            sv_cat(t, " L", sizeof t);
            sv_fmt_int(a, u->wk_ln);
            sv_cat(t, a, sizeof t);
            sv_cat(t, " S", sizeof t);
            sv_fmt_int(a, u->wk_sl);
            sv_cat(t, a, sizeof t);
            sv_cat(t, " N", sizeof t);
            sv_fmt_int(a, u->wk_nt);
            sv_cat(t, a, sizeof t);
            cv_text_r(232, 4, &AF_S, t, T_TEXT, T_SURF);
        }
        cv_rect(30, 77, 180, 1, T_LINE);
        for (int k = 0; k < 2; ++k) {              /* (Overfall FM) each core: now, and the highest so far */
            int now = k ? u->cpu1 : u->cpu, hi = k ? u->cpu1_high : u->cpu_high;
            bool off = k && !u->cpu2_run;
            int32_t y = 81 + k * 13;
            cv_text_on(30, y, &AF_S, k ? "CORE 1" : "CORE 0", off ? T_DIM : T_TEXT, T_SURF);
            if (off) { cv_text_on(80, y, &AF_S, "OFF (SYSTEM: CORE 1)", T_DIM, T_SURF); continue; }
            sv_fmt_int(t, sv_clampi(now, 0, 100));
            sv_cat(t, " %", sizeof t);
            cv_text_on(80, y, &AF_S, t, now >= 85 ? T_ACCENT : T_THEME, T_SURF);
            sv_cpy(t, "HIGHEST ", sizeof t);       /* (the highest load shown so far) */
            sv_fmt_int(a, sv_clampi(hi, 0, 100));
            sv_cat(t, a, sizeof t);
            sv_cat(t, " %", sizeof t);
            cv_text_r(210, y, &AF_S, t, hi >= 85 ? T_ACCENT : T_MID, T_SURF);
        }
        if (u->shed) { sv_cpy(t, "SHED ", sizeof t); sv_fmt_int(a, u->shed); }   /* (voices dropped: that first) */
        else { sv_cpy(t, "BLOCK ", sizeof t); sv_fmt_int(a, sv_clampi(u->cpu_peak, 0, 999)); }
        sv_cat(t, a, sizeof t);
        if (!u->shed) sv_cat(t, " %", sizeof t);
        cv_text_r(210, 107, &AF_S, t, u->shed ? T_ACCENT : T_DIM, T_SURF);
        sv_cpy(t, "MISS ", sizeof t);              /* (Overfall FM) halves not finished in time: a crack each */
        sv_fmt_int(a, u->miss);
        sv_cat(t, a, sizeof t);
        cv_text_on(30, 107, &AF_S, t, u->miss ? T_ACCENT : T_DIM, T_SURF);   /* (under the cores, left of SHED) */
    }
}
/* the copy's bar of a layer, worked out again when it changed */
static uint16_t sv_code_bits(sa_ui *u, int l, const sa_code *c);
static uint16_t sv_ed_bits(sa_ui *u, int l) { return sv_code_bits(u, l, &u->g->ed[l]); }
static uint16_t sv_code_bits(sa_ui *u, int l, const sa_code *c)   /* (cached: a layer's last) */
{
    if (u->force || memcmp(&u->ed_code[l], c, sizeof *c)) {
        SV_LOCK();
        u->ed_bits[l] = c->type == SA_T_NONE ? 0 : sa_preview(u->g, c, l, 0);
        SV_UNLOCK();
        u->ed_code[l] = *c;
    }
    return u->ed_bits[l];
}
/* what a layer played this bar so far, and the bar before after that (playing); stopped: its code's bar */
static uint16_t sv_play_bits(sa_ui *u, int l)
{
    const sa_groove *g = u->g;
    int now = sv_now(g);
    if (!g->playing) return u->main_bits[l];
    uint32_t m = (2u << (now < 0 ? 0 : now)) - 1u;
    /* (Overfall FM) the rest of the bar: what its pattern will play (not the last bar's hits: after a fill, held ENV,
     * those were the fill's, the pattern looked empty till it played again); an arpeggio's as its RATE plays it */
    const sa_code *c = &g->s.code[l];
    uint16_t ahead = g->hits_last[l] ? g->hits_last[l] : u->main_bits[l];   /* (its first bar: worked out) */
    if (c->type == SA_T_SYNTH && c->amode != SA_AR_OFF) ahead = u->main_bits[l];
    else if (c->own && c->pat != SA_PAT_OFF) {
        ahead = c->type == SA_T_DRUM ? c->hits : c->chord;
        for (int st = 0; c->type == SA_T_SYNTH && st < 16; ++st) if (c->sn[st] != SA_NO_NOTE) ahead |= (uint16_t)(1u << st);
    }
    if (!g->hits_last[l]) return (uint16_t)(g->hits[l] | ahead);   /* (its first bar, or just added: all of it at once) */
    return (uint16_t)((g->hits[l] & m) | (ahead & ~m));
}
/* a track on its way in, on the 1: its bar as composed, to be seen before it plays */
static uint16_t sv_wait_bits(sa_ui *u, int l)
{
    const sa_code *e = &u->g->ed[l];
    return e->type == SA_T_NONE || (e->pat == SA_PAT_OFF && !e->own) ? 0 : sv_ed_bits(u, l);
}

/* (Overfall FM) a level as dB (80: 0 dB, square law as the mix plays it), "-INF" at 0 */
static void sv_db(char *t, int level)
{
    if (level <= 0) { sv_cpy(t, "-INF", 8); return; }
    union { float f; uint32_t i; } b;
    b.f = (float)level / 80.0f;
    float m, e = (float)((int)((b.i >> 23) & 255u) - 127);
    b.i = (b.i & 0x007FFFFFu) | 0x3F800000u;
    m = b.f;
    float l2 = e + (-1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m) * 1.4426950f;
    int d10 = (int)(l2 * 0.30103f * 400.0f + (l2 < 0.0f ? -0.5f : 0.5f));   /* 20 log10, in tenths of a dB */
    char *o = t;
    if (d10 < 0) { *o++ = '-'; d10 = -d10; }
    else if (d10 > 0) *o++ = '+';
    char n[8];
    sv_fmt_int(n, d10 / 10);
    sv_cpy(o, n, 6);
    sv_cat(t, ".", 8);
    n[0] = (char)('0' + d10 % 10);
    n[1] = 0;
    sv_cat(t, n, 8);
}

/* (Overfall FM) a track's bar as Overfall draws it: 16 slim cells, the one playing lit */
static void sv_mini_strip(int32_t x, int32_t y, uint16_t bits, int now, uint16_t on, bool muted)
{
    for (int i = 0; i < 16; ++i) {
        bool b = (bits >> i) & 1u;
        uint16_t c = b ? (muted ? T_DIM : on) : sv_well();
        if (i == now && !muted) c = b ? T_TEXT : ux_mix(T_SURF, T_TEXT, 30);
        cv_rect(x + i * 3, y, 2, 10, c);
    }
}

/* ---- (0.9) the notes themselves: a track's last 32, their place from this bar's 1 (before it: less than 0) ---- */
#define SV_RN 32
static struct { int16_t t; uint8_t note, d2; } sv_rn[5][SV_RN] __attribute__((section(".pool")));   /* (d2 0: none) */
static uint8_t sv_rn_at[5], sv_rn_seen;
static int sv_rn_bar;
static void sv_roll_take(sa_ui *u)                 /* a frame: the new ones in, a bar gone by: all of them back by it */
{
    const sa_groove *g = u->g;
    int tpb = g->tpb > 0 ? g->tpb : SA_TPB;
    if (!g->playing) { sv_rn_bar = g->bar; sv_rn_seen = g->roll_n; return; }
    SV_LOCK();
    int by = g->bar - sv_rn_bar;
    sv_rn_bar = g->bar;
    uint8_t to = g->roll_n;
    if ((uint8_t)(to - sv_rn_seen) > 64) sv_rn_seen = (uint8_t)(to - 64);
    if (by < 0 || by > 2) memset(sv_rn, 0, sizeof sv_rn);
    else if (by)
        for (int k = 0; k < 5; ++k) for (int i = 0; i < SV_RN; ++i) {
            if (!sv_rn[k][i].d2) continue;
            int t = sv_rn[k][i].t - by * tpb;
            if (t < -tpb && t + sv_rn[k][i].d2 * 2 <= 0) sv_rn[k][i].d2 = 0;
            sv_rn[k][i].t = (int16_t)t;
        }
    int now = g->tick < 0 ? 0 : g->tick;
    for (; sv_rn_seen != to; ++sv_rn_seen) {
        int q = sv_rn_seen & 63, l = g->roll[q].layer, k = l < SA_LAYERS ? SA_PX_SLOT(g->s.code[l].part) : -1, t = g->roll[q].tick;
        if (k < 0) continue;
        int i = sv_rn_at[k]++ % SV_RN;
        sv_rn[k][i].t = (int16_t)(t > now ? t - tpb : t);   /* (the last of the bar before, taken after its line) */
        sv_rn[k][i].note = g->roll[q].note;
        sv_rn[k][i].d2 = g->roll[q].d2;
    }
    SV_UNLOCK();
}
/* layer l's bar, a sixteenth px pixels: what it played, then (dim) what it played there the bar before; the notes
 * sounding now lit. Nothing kept yet: false (the steps are drawn instead) */
static bool sv_roll(sa_ui *u, int l, int32_t x0, int32_t y0, int32_t px, int32_t h, uint16_t on, uint16_t bg, bool dull)
{
    const sa_groove *g = u->g;
    int k = SA_PX_SLOT(g->s.code[l].part), lo = 127, hi = 0, tpb = g->tpb > 0 ? g->tpb : SA_TPB;
    int now = g->playing ? (g->tick < 0 ? 0 : g->tick) : tpb;
    if (k < 0 || !g->playing) return false;
    for (int i = 0; i < SV_RN; ++i) if (sv_rn[k][i].d2) {
        if (sv_rn[k][i].note < lo) lo = sv_rn[k][i].note;
        if (sv_rn[k][i].note > hi) hi = sv_rn[k][i].note;
    }
    if (hi < lo) return false;
    int span = hi - lo + 1, min = h < 14 ? 5 : 12, nh;
    if (span < min) { lo -= (min - span) / 2; span = min; }
    nh = sv_clampi(h / span, 2, 5);
    for (int pass = 0; pass < 2; ++pass)           /* (what is to come first: under what has been) */
        for (int i = 0; i < SV_RN; ++i) {
            int d = sv_rn[k][i].d2 * 2, t = sv_rn[k][i].t, a = t, b = t + d;
            if (!d) continue;
            bool is = b > 0 && t <= now;           /* (this bar's, or held into it) */
            if (pass != is) continue;
            if (!is) { a = t + tpb; b = a + d; if (a <= now) continue; }
            if (a < 0) a = 0;
            if (b > SA_TPB) b = SA_TPB;
            if (a >= b) continue;
            int32_t xa = x0 + a * px / SA_TPS, xb = x0 + b * px / SA_TPS;
            if (xb - xa > 2) --xb;                 /* (the same note again: two of them) */
            else if (xb <= xa + 1) xb = xa + 2;
            int32_t y = y0 + (h - nh) - (sv_rn[k][i].note - lo) * (h - nh) / (span - 1);
            bool lit = is && now < b && g->playing;
            cv_rect(xa, y, xb - xa, nh, dull ? T_DIM : lit ? T_TEXT : is ? on : ux_mix(bg, on, 45));
        }
    return true;
}
/* the notes layer l has sounding, low to high: C3 D#3 G3 */
static bool sv_roll_names(sa_ui *u, int l, char *t, int n)
{
    const sa_groove *g = u->g;
    int k = SA_PX_SLOT(g->s.code[l].part), now = g->tick < 0 ? 0 : g->tick, was = -1, cnt = 0;
    t[0] = 0;
    if (k < 0 || !g->playing) return false;
    for (;;) {
        int best = 128;
        for (int i = 0; i < SV_RN; ++i)
            if (sv_rn[k][i].d2 && sv_rn[k][i].t <= now && sv_rn[k][i].t + sv_rn[k][i].d2 * 2 > now && sv_rn[k][i].note > was &&
                sv_rn[k][i].note < best) best = sv_rn[k][i].note;
        if (best > 127 || ++cnt > 5) break;
        char o[4];
        if (t[0]) sv_cat(t, " ", (uint32_t)n);
        sv_cat(t, sa_note_name(best), (uint32_t)n);
        sv_fmt_int(o, best / 12 - 1);
        sv_cat(t, o, (uint32_t)n);
        was = best;
    }
    return cnt > 0;
}

/* HOME, as Overfall's: the GROOVE on top (its style, key and tempo), then a row per track: its number and colour, its
 * name, its instrument, its bar and its level. PRESETS picks a row (lit), FX opens it. VIEW (HOME again): as before */
/* (Overfall FM) the GROOVE's ADD TRACK page, as Overfall's ADD: the six tracks, what each plays; the ones in the groove
 * dim. PRESETS or KNOB 1 picks, ENV adds (the composer writes its part, from the next bar) */
/* (Overfall FM, as Overfall's) ADD TRACK: DRUMS (one), or a ROLE (SA_RO_BASS .. SA_RO_SFX: a = the role) on a slot free:
 * the slot made for it first, then the synth parts, then the side's (ARP's, SFX's: Overfall's sounds). -1: no room */
/* (Overfall FM) ROLE a is CHORDS and a CHORDS track is in already: one only, as ARP (a chord's three or four voices
 * and its track's own work, twice: the FM-1 over its time, DIAG's BENCH) */
static bool sv_chords_in(const sa_ui *u, int a)
{
    if (a != SA_RO_CHORDS) return false;
    for (int t = 0; t < SA_TRACKS; ++t)
        if (t != SA_TK_DRUMS && sa_track_in(u->g, t) && sa_role(&u->g->s, SV_TK_PART[t]) == SA_RO_CHORDS) return true;
    return false;
}
static int sv_add_slot(const sa_ui *u, int a)
{
    const sa_groove *g = u->g;
    if (a <= 0) return sa_track_in(g, SA_TK_DRUMS) ? -1 : SA_TK_DRUMS;
    if (sv_chords_in(u, a)) return -1;             /* (Overfall FM) one CHORDS track, as one ARP */
    for (int t = 0; t < SA_TRACKS; ++t)
        if (t != SA_TK_DRUMS && !sa_track_in(g, t) && sa_role_def(SV_TK_PART[t]) == a) return t;
    for (int t = 0; t < SA_TRACKS; ++t)
        if (t != SA_TK_DRUMS && !sa_track_in(g, t)) return t;
    return -1;
}
static void sv_panel_add(sa_ui *u)
{
    static const char *const WHAT[SV_ADDS] = {"KICK, SNARE, HATS", "THE LOW END", "CHORDS IN RHYTHM", "LONG CHORDS UNDER",
                                              "A MELODY ON TOP", "A SHORT FIGURE", "CHORDS ARPEGGIATED", "RISERS AND HITS"};
    int k = sv_clampi(u->tk_pick, 0, SV_ADDS - 1);
    uint16_t raise = ux_mix(T_SURF, T_TEXT, 10);
    for (int a = 0; a < SV_ADDS; ++a) {            /* (Overfall FM, as Overfall's ADD: DRUMS, then the ROLEs) */
        int32_t y = 2 + a * 12;
        bool ok = sv_add_slot(u, a) >= 0, lit = a == k && ok;
        uint16_t bg = lit ? raise : T_SURF;
        if (lit) cv_rrect(6, y - 1, 228, 12, 3, raise, T_SURF);
        cv_rect(10, y + 1, 3, 8, ok ? sv_ro_col(u, a) : T_DIM);
        cv_free_text(18, y, &AF_S, a ? SV_RO_NAME[a] : "DRUMS", !ok ? T_DIM : lit ? T_TEXT : T_MID, bg, 60);
        cv_free_text(80, y, &AF_S, ok ? WHAT[a] : a ? "NO ROOM: FIVE ARE IN" : "IN THE GROOVE", lit ? T_MID : T_DIM, bg, 150);
    }
    sv_label(10, 104, "PRESETS OR KNOB 1 PICKS, SEQ ADDS", T_DIM);
}

/* (Overfall FM) HOME without its cards: the tracks get the room, the panel from under the header to the foot (drawn as
 * two halves: the canvas is smaller; each draws all of it, offset, so what crosses between them shows whole) */
static bool sv_home_tall;
#define SV_TALL_Y (SV_HEAD + 2)
#define SV_TALL_H (SV_FOOT_Y - 2 - SV_TALL_Y)
static void sv_panel_home(sa_ui *u);
static void sv_draw_home_tall(sa_ui *u)
{
    int32_t half = SV_TALL_H / 2;
    for (int k = 0; k < 2; ++k) {
        int32_t top = k * half, h = k ? SV_TALL_H - half : half;
        cv_begin(240, (uint32_t)h, T_BG);
        cv_scroll = 1;                             /* (the lint: what crosses the halves is cut on purpose) */
        cv_oy = -top;
        cv_rrect(3, 0, 234, SV_TALL_H, 4, T_SURF, T_BG);
        sv_home_tall = true;
        sv_panel_home(u);
        sv_home_tall = false;
        cv_oy = 0;
        cv_scroll = 0;
        uint32_t sig = sv_hashb(2166136261u, cv_px, cv_w * cv_h * 2u);
        if (!u->force && sig == u->sig_view[k]) continue;
        u->sig_view[k] = sig;
        cv_blit(0, (uint32_t)(SV_TALL_Y + top));
    }
}

/* (Overfall FM) the GROOVE, gone into (FX on its row): a page of its own, as a track's: its pages along the top (FX the
 * next), the style big, the key, tempo and time, the chords (the one playing lit), what plays by itself */
static void sv_panel_groove(sa_ui *u)
{
    const sa_groove *g = u->g;
    const sa_settings *s = &g->s;
    static const char *const TAB[3] = {"PARTS", "SPACE", "ADD TRACK"};
    int at = u->home2 == 2 ? 0 : u->home2 == 1 ? 1 : 2;
    for (int i = 0, x = 10; i < 3; ++i) {
        cv_text_on(x, 4, &AF_S, TAB[i], i == at ? T_ACCENT : T_DIM, T_SURF);
        x += (int)text_w(&AF_S, TAB[i]) + 12;
    }
    cv_rect(10, 17, 220, 1, T_LINE);
    cv_rect(10, 24, 3, 22, T_ACCENT);
    cv_free_text(18, 24, &AF_M, SAS_STYLE[s->style % SAS_NSTYLES].name, T_THEME, T_SURF, 210);
    char t[48], b[12];
    sv_cpy(t, sa_note_name(s->harm.key), sizeof t);
    sv_cat(t, " ", sizeof t);
    sv_cat(t, sa_scale_name(s->harm.scale), sizeof t);
    sv_cat(t, "  ", sizeof t);
    sv_fmt_int(b, s->bpm);
    sv_cat(t, b, sizeof t);
    sv_cat(t, " BPM  ", sizeof t);
    sv_cat(t, sa_meter_name(s->meter), sizeof t);
    cv_free_text(18, 50, &AF_S, t, T_TEXT, T_SURF, 210);
    sa_prog_name(s->harm.prog, t, sizeof t);       /* the chords; the one playing */
    cv_free_text(18, 66, &AF_S, t, T_MID, T_SURF, 150);
    if (g->playing) cv_text_r(230, 66, &AF_S, g->chord_name, T_ACCENT, T_SURF);
    static const char *const EV[SA_EVOLVES] = {"EVOLVE OFF", "EVOLVE LIGHT", "EVOLVE MORE"};
    sv_cpy(t, EV[s->evolve % SA_EVOLVES], sizeof t);
    if (s->arc) {
        sv_cat(t, ", ARC ", sizeof t);
        sv_fmt_int(b, sa_arc_bars(s->arc));
        sv_cat(t, b, sizeof t);
    }
    cv_free_text(18, 82, &AF_S, t, T_MID, T_SURF, 150);
    if (g->playing) {
        sv_cpy(t, "BAR ", sizeof t);
        sv_fmt_int(b, g->bar + 1);
        sv_cat(t, b, sizeof t);
        cv_text_r(230, 82, &AF_S, t, T_MID, T_SURF);
    }
    sv_label(10, 104, "FX: NEXT PAGE   HOME: BACK", T_DIM);
}

/* (Overfall FM) MENU > SYSTEM > LOAD: track tk's share of the CPU, "12%" */
static void sv_load_txt(const sa_ui *u, char *d, int tk)
{
    int p = SV_TK_PART[tk < 0 ? 0 : tk % SA_TRACKS];
    sv_fmt_int(d, u->part_load[p % 6]);
    sv_cat(d, "%", 8);
}
/* a slim row's bar: its notes, small; DRUMS, or nothing kept yet: the steps */
static void sv_mini(sa_ui *u, int v, bool off, int32_t x, int32_t y, uint16_t bits, int now, uint16_t on, bool dull, uint16_t bg)
{
    (void)bg;
    if (v != SV_V_DRUMS && !off && u->g->playing) {
        cv_rect(x, y, 48, 10, sv_well());
        if (now >= 0 && now < 16) cv_rect(x + now * 3, y, 2, 10, ux_mix(T_SURF, T_TEXT, 30));
        if (sv_roll(u, sv_slot_of_view(v), x, y, 3, 10, on, sv_well(), dull)) return;
    }
    sv_mini_strip(x, y, bits, now, on, dull);
}
static void sv_panel_home(sa_ui *u)
{
    if (u->home2 == 4) { sv_panel_add(u); return; }
    if (u->home2 == 1 || u->home2 == 2) { sv_panel_groove(u); return; }
    sa_groove *g = u->g;
    const sa_settings *s = &g->s;
    int rv[SV_ROWS], nr = sv_rows(u, rv);
    int now = sv_now(g), sel = sv_clampi(u->hsel, 0, nr - 1);
    if (u->main_ms <= 0) {                         /* (stopped: the code's bars, worked out a few times a second) */
        for (int l = 0; l < SA_LAYERS; ++l)
            if (memcmp(&u->main_code[l], &g->s.code[l], sizeof g->s.code[l])) {
                SV_LOCK();
                u->main_bits[l] = sa_preview(g, &g->s.code[l], l, 0);
                SV_UNLOCK();
                u->main_code[l] = g->s.code[l];
            }
        u->main_ms = 250;
    }
    uint16_t raise = ux_mix(T_SURF, T_TEXT, 10);
    /* the GROOVE (a track picked: one line, so the picked track gets the room, as on Overfall) */
    if (sel > 0) {
        char t[40], b[8];
        cv_rect(8, 4, 3, 13, T_ACCENT);
        cv_free_text(16, 4, &AF_S, SAS_STYLE[s->style % SAS_NSTYLES].name, T_ACCENT, T_SURF, 80);
        sv_cpy(t, sa_note_name(s->harm.key), sizeof t);
        sv_cat(t, " ", sizeof t);
        sv_cat(t, sa_scale_name(s->harm.scale), sizeof t);
        sv_cat(t, "  ", sizeof t);
        sv_fmt_int(b, s->bpm);
        sv_cat(t, b, sizeof t);
        cv_free_text(100, 4, &AF_S, t, T_MID, T_SURF, 90);
        if (g->playing) {
            sv_cpy(t, "BAR ", sizeof t);
            sv_fmt_int(b, g->bar + 1);
            sv_cat(t, b, sizeof t);
            cv_text_r(230, 4, &AF_S, t, T_MID, T_SURF);
        }
    } else {
        char t[40], b[8];
        if (sel == 0) cv_rrect(6, 1, 228, 31, 3, raise, T_SURF);
        cv_rect(8, 4, 3, 25, T_ACCENT);
        cv_free_text(16, 2, &AF_M, SAS_STYLE[s->style % SAS_NSTYLES].name, T_ACCENT, sel == 0 ? raise : T_SURF, 150);
        sv_cpy(t, sa_note_name(s->harm.key), sizeof t);
        sv_cat(t, " ", sizeof t);
        sv_cat(t, sa_scale_name(s->harm.scale), sizeof t);
        sv_cat(t, "  ", sizeof t);
        sv_fmt_int(b, s->bpm);
        sv_cat(t, b, sizeof t);
        sv_cat(t, " BPM", sizeof t);
        cv_free_text(16, 17, &AF_S, t, T_MID, sel == 0 ? raise : T_SURF, 150);
        if (g->playing) {
            sv_cpy(t, "BAR ", sizeof t);
            sv_fmt_int(b, g->bar + 1);
            sv_cat(t, b, sizeof t);
            cv_text_r(230, 17, &AF_S, t, T_MID, sel == 0 ? raise : T_SURF);
        }
    }
    /* the tracks the groove has (DRUMS BASS CHORDS LEAD ARP SFX), then TRACKS; four rows at a time, the picked one in
     * them */
    int rows[SA_LAYERS], n = sv_drum_rows(u, rows);
    int vis = sv_home_tall ? SA_TRACKS : 4;        /* (Overfall FM: HOME tall, no cards: every track) */
    int first = sel > vis ? sel - vis + 1 : 1;
    int32_t y = sel > 0 ? 20 : 33;                 /* (a track picked: it two rows tall, the others 18 px) */
    if (first > 1) cv_free_text(0, y, &AF_S, "^", T_DIM, T_SURF, 6);   /* (rows above, rows below) */
    if (first + vis < nr) cv_free_text(0, sv_home_tall ? 162 : 108, &AF_S, "v", T_DIM, T_SURF, 6);
    for (int i = first; i < nr && i < first + vis; y += sel == 0 ? 22 : sel == i ? 47 : 18, ++i) {
        int v = rv[i], tk = sv_track_of_view(v);
        bool lit = sel == i;
        uint16_t bg = lit ? raise : T_SURF;
        char t[8], d[8];
        uint16_t bits = 0;
        const char *ins;
        bool mute, off, pend = false;
        int lvl;
        if (v == SV_V_DRUMS) {
            for (int k = 0; k < n; ++k) {
                const sa_code *c = &g->s.code[rows[k]];
                if (!g->s.live[rows[k]].mute) bits |= c->pat == SA_PAT_OFF && !c->own ? sv_wait_bits(u, rows[k]) : sv_play_bits(u, rows[k]);
                pend = pend || sa_layer_pending(g, rows[k]);
            }
            ins = sa_kit_name(s->kit);
            mute = s->dmute;
            off = n == 0;
            lvl = s->dmute ? 0 : s->dvol;
        } else {
            int l = sv_slot_of_view(v);
            const sa_code *c = &g->s.code[l];
            mute = s->live[l].mute;
            off = c->pat == SA_PAT_OFF && !c->own;
            pend = sa_layer_pending(g, l);
            ins = sv_sname(u, l);
            bits = off ? sv_wait_bits(u, l) : sv_play_bits(u, l);
            lvl = mute ? 0 : s->live[l].level;
        }
        uint16_t col = sv_pcol(u, SV_TK_PART[tk < 0 ? 0 : tk]);   /* (by its ROLE) */
        t[0] = '0';
        t[1] = (char)('1' + (tk < 0 ? 0 : tk));    /* (the track's own number, as Overfall's) */
        t[2] = 0;
        if (lit) {                                 /* the picked track, as Overfall's: what it is, what it plays */
            cv_rrect(6, y, 228, 46, 3, raise, T_SURF);
            cv_text_on(10, y + 5, &AF_S, t, T_DIM, bg);
            cv_rect(26, y + 3, 3, 40, mute || off ? T_DIM : col);
            cv_free_text(33, y + 2, &AF_M, sv_vname(u, v), mute || off ? T_DIM : T_TEXT, bg, 64);
            cv_free_text(33, y + 28, &AF_S, off ? "WAITS" : ins, mute || off ? T_DIM : pend ? T_ACCENT : T_MID, bg, 64);
            /* its bar: drums a row per drum (kick below, as Overfall), the rest the steps that play */
            const int32_t X0 = 100, Y0 = y + 4, H = v == SV_V_DRUMS ? 38 : 27;   /* (0.9: a synth's notes, their names below) */
            bool rolled = false;
            cv_rect(X0 - 2, Y0 - 1, 16 * 6 + 3, H + 2, sv_well());
            for (int k = 4; k < 16; k += 4) cv_rect(X0 + k * 6 - 1, Y0, 1, H, ux_mix(T_SURF, T_TEXT, 20));
            if (g->playing && now >= 0 && now < 16) cv_rect(X0 + now * 6, Y0, 5, H, ux_mix(T_SURF, T_TEXT, 25));
            uint16_t on = mute || off ? T_DIM : col;
            if (v == SV_V_DRUMS) {
                int rh = n > 0 ? H / n : H;
                for (int k = 0; k < n; ++k) {
                    const sa_code *c = &g->s.code[rows[k]];
                    if (g->s.live[rows[k]].mute) continue;
                    bool w = c->type == SA_T_NONE || (c->pat == SA_PAT_OFF && !c->own);   /* (on its way in: dim) */
                    uint16_t rb = w ? sv_wait_bits(u, rows[k]) : sv_play_bits(u, rows[k]);
                    for (int st = 0; st < 16; ++st)
                        if (rb >> st & 1u)
                            cv_rect(X0 + st * 6, Y0 + H - (k + 1) * rh + 1, 5, rh - 1, w ? T_DIM : st == now ? T_TEXT : on);
                }
            } else if (!(rolled = !off && sv_roll(u, sv_slot_of_view(v), X0, Y0, 6, H, on, sv_well(), mute))) {
                for (int st = 0; st < 16; ++st)
                    if (bits >> st & 1u) cv_rect(X0 + st * 6, Y0 + H / 2 - 6, 5, 12, st == now && !off ? T_TEXT : on);
            }
            if (mute) sv_cpy(d, "MUTE", sizeof d);
            else if (u->loadm) sv_load_txt(u, d, tk);
            else sv_db(d, lvl);
            cv_text_r(232, y + 5, &AF_S, d, mute ? T_ACCENT : T_MID, bg);
            char nn[28];
            if (rolled && !mute && !pend) {
                if (sv_roll_names(u, sv_slot_of_view(v), nn, (int)sizeof nn)) cv_free_text(X0, y + 31, &AF_S, nn, T_TEXT, bg, 132);
            } else cv_text_r(232, y + (v == SV_V_DRUMS ? 28 : 31), &AF_S, off ? "SEQ" : pend ? "WAITS" : bits ? "PLAYS" : "EMPTY",
                      pend || off ? T_ACCENT : bits && !mute ? T_THEME : T_DIM, bg);
            continue;
        }
        if (sel > 0) {                             /* (another track picked: a slim row) */
            cv_text_on(10, y + 3, &AF_S, t, T_DIM, bg);
            cv_rect(26, y + 2, 3, 13, mute || off ? T_DIM : col);
            cv_free_text(33, y + 3, &AF_S, sv_vname(u, v), mute || off ? T_DIM : T_TEXT, bg, 47);
            cv_free_text(82, y + 3, &AF_S, off ? "WAITS" : ins, mute || off ? T_DIM : pend ? T_ACCENT : T_MID, bg, 70);
            sv_mini(u, v, off, 154, y + 4, bits, now, T_THEME, mute || off, bg);
            if (mute) sv_cpy(d, "MUTE", sizeof d);
            else if (u->loadm) sv_load_txt(u, d, tk);
            else sv_db(d, lvl);
            cv_text_r(232, y + 3, &AF_S, d, mute ? T_ACCENT : T_MID, bg);
            continue;
        }
        cv_text_on(10, y + 5, &AF_S, t, T_DIM, bg);
        cv_rect(26, y + 3, 3, 15, mute || off ? T_DIM : col);
        cv_free_text(33, y + 2, &AF_M, sv_vname(u, v), mute || off ? T_DIM : T_TEXT, bg, 64);
        cv_free_text(100, y + 5, &AF_S, off ? "WAITS" : ins, mute || off ? T_DIM : pend ? T_ACCENT : T_MID, bg, 50);
        sv_mini(u, v, off, 154, y + 6, bits, now, lit ? T_ACCENT : T_THEME, mute || off, bg);
        if (mute) sv_cpy(d, "MUTE", sizeof d);
        else if (u->loadm) sv_load_txt(u, d, tk);
        else sv_db(d, lvl);
        cv_text_r(232, y + 5, &AF_S, d, mute ? T_ACCENT : T_MID, bg);
    }
    if (nr == 1)                                   /* (no track yet) */
        cv_text_fit(10, 60, &AF_S, "NO TRACKS: ENV, THEN SEQ ADDS ONE", T_DIM, T_SURF, 222);
}

/* a layer's top: its sound now, as a wave (silent: a flat line); its pattern, and what SEQ drops when it differs */

/* a code's bar (a bit a sixteenth), worked out again when it changed (slot 0: what plays, 1: what waits) */
static uint16_t sv_pv(sa_ui *u, int slot, const sa_code *c, int l)
{
    if (u->force || u->pv_layer != l || memcmp(&u->pv_code[slot], c, sizeof *c)) {
        if (u->pv_layer != l) memset(u->pv_code, 0xFF, sizeof u->pv_code);
        u->pv_layer = l;
        SV_LOCK();
        u->pv_bits[slot] = c->type == SA_T_NONE ? 0 : sa_preview(u->g, c, l, 0);
        SV_UNLOCK();
        u->pv_code[slot] = *c;
    }
    return u->pv_bits[slot];
}

/* a layer's top: its pattern's name and bar (the step playing lit); what SEQ drops below it, in the accent */
static void sv_layer_top(sa_ui *u, int l)
{
    sa_groove *g = u->g;
    const sa_code *e = &g->ed[l], *lv = &g->s.code[l];
    bool pend = sa_layer_pending(g, l), mute = g->s.live[l].mute;
    bool off = lv->type == SA_T_NONE || (lv->pat == SA_PAT_OFF && !lv->own);
    int now = sv_now(g);
    char t[24];
    sa_pat_label(lv, t, sizeof t);
    cv_free_text(10, 4, &AF_S, mute ? "MUTED" : off ? "OFF" : t, mute ? T_ACCENT : off ? T_DIM : T_TEXT, T_SURF, 66);
    sv_strip(80, 5, 152, 9, off ? 0 : sv_pv(u, 0, lv, l), now, T_THEME, mute || off);
    if (pend) {
        bool gone = e->type == SA_T_NONE || (e->pat == SA_PAT_OFF && !e->own);
        if (e->type == SA_T_NONE) sv_cpy(t, "GOES", sizeof t);
        else sa_pat_label(e, t, sizeof t);
        cv_free_text(10, 19, &AF_S, gone ? "OFF" : t, T_ACCENT, T_SURF, 66);
        sv_strip(80, 20, 152, 9, gone ? 0 : sv_pv(u, 1, e, l), now, T_ACCENT, gone);
    }
}

/* the scope: the layer's sound now, a cycle or two, across the bottom */
static void sv_scope(sa_ui *u, int32_t x0, int32_t cy, int32_t w, int32_t h, uint16_t c)
{
    cv_rect(x0, cy, w, 1, ux_mix(T_SURF, T_LINE, 60));
    if (u->wave_n < 2) return;
    int32_t py = cy - u->wave[0] * h / 120;
    for (int i = 1; i < u->wave_n; ++i) {
        int32_t x = x0 + i * (w - 1) / (u->wave_n - 1), y = cy - u->wave[i] * h / 120;
        cv_line_t(x0 + (i - 1) * (w - 1) / (u->wave_n - 1), py, x, y, c, 2);
        py = y;
    }
}



/* PUMP: the layer's gain over a beat, down on the kick (or the beat) and back over RELEASE */
/* (Overfall FM) SOUND, a row of the engine's (Overfall's SOUND pages): the sound, its engine, how much is edited */
static bool sv_streq(const char *a, const char *b)   /* (no libc on the FM-1) */
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static int sv_dot_st;                              /* (Overfall FM) sv_env_draw's dot, for its next drawing (1..3; 0 none) */
static float sv_dot_lv;
static float sv_sqrtf(float x)                     /* (no libc: Newton from the exponent's half) */
{
    if (x <= 0.0f) return 0.0f;
    union { float f; uint32_t i; } v = {x};
    v.i = (v.i >> 1) + 0x1FC00000u;
    float r = v.f;
    for (int k = 0; k < 3; ++k) r = 0.5f * (r + x / r);
    return r;
}
static float sv_log2f(float x)                     /* (~0.01: for drawing) */
{
    union { float f; uint32_t i; } v = {x > 1e-20f ? x : 1e-20f};
    float e = (float)((int)((v.i >> 23) & 255u) - 128);
    v.i = (v.i & 0x7FFFFFu) | 0x3F800000u;
    return e + (-0.34484843f * v.f + 2.02466578f) * v.f - 0.67487759f;
}
static float sv_exp2f(float x)
{
    x = x < -30.0f ? -30.0f : x > 30.0f ? 30.0f : x;
    int i = (int)(x + 31.0f) - 31;                 /* (floor) */
    float f = x - (float)i;
    union { float f; uint32_t i; } v = {1.0f + f * (0.6565f + f * 0.3435f)};
    v.i += (uint32_t)i << 23;
    return v.f;
}
static float sv_sin1(float ph)                     /* a sine, ph in turns (a parabola each half: for drawing) */
{
    float x = ph - (float)(int)ph;
    if (x < 0.0f) x += 1.0f;
    return x < 0.5f ? 16.0f * x * (0.5f - x) : -16.0f * (x - 0.5f) * (1.0f - x);
}
static void sv_env_draw(int32_t x0, int32_t y0, int32_t w, int32_t h, float a, float dc, float su, float rl, int hi,
                        bool has_d, bool has_s, bool has_r);
/* (Overfall FM) DRUM EDIT's keys: the white keys from F3 the steps 1..16, the black ones the drums (KICK first) */
static int sv_white_of(int k)                      /* key k's place among the white keys, -1 a black one */
{
    static const int8_t BL[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
    int w = -1;
    for (int i = 0; i <= k; ++i) if (!BL[(SV_KEY_LO + i) % 12]) ++w;
    return BL[(SV_KEY_LO + k) % 12] ? -1 : w;
}
static int sv_black_of(int k)
{
    static const int8_t BL[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
    int b = -1;
    for (int i = 0; i <= k; ++i) if (BL[(SV_KEY_LO + i) % 12]) ++b;
    return BL[(SV_KEY_LO + k) % 12] ? b : -1;
}
static int sv_drum_dv(const sa_groove *g, int row)  /* the drum a row plays (not in the groove: its usual one) */
{
    const sa_code *c = &g->ed[SA_L_DRUM0 + row];
    if (c->type == SA_T_DRUM) return c->sound;
    uint8_t dv[SA_DVS];
    return sa_row_voices(row, dv) ? dv[0] : SA_DV_KICK;
}
static void sv_dedit_key(sa_ui *u, int k, int note, bool down)
{
    sa_groove *g = u->g;
    (void)note;
    int w = sv_white_of(k), b = sv_black_of(k), row = u->layer - SA_L_DRUM0;
    if (b >= 0) {                                  /* a drum: picked, heard */
        if (b >= SA_DROWS) return;
        if (down) { u->layer = SA_L_DRUM0 + b; u->force = true; }
        sa_key_drum(g, k, sv_drum_dv(g, b), down);
        return;
    }
    if (w < 0 || w > 15) return;
    if (down) {                                    /* a step: held, its tricks on the knobs; heard */
        u->dhold = (int8_t)w, u->dhold_used = false, u->dhold_ms = 0;
        if (g->ed[u->layer].type == SA_T_DRUM && !g->ed[u->layer].own) {   /* (a ready pattern: its own steps now,
                                                    * as it plays) */
            SV_LOCK();
            sa_own_make(g, &g->ed[u->layer]);
            SV_UNLOCK();
        }
        sa_key_drum(g, k, sv_drum_dv(g, row), true);
        u->force = true;
        return;
    }
    sa_key_drum(g, k, sv_drum_dv(g, row), false);
    if (u->dhold != w) return;
    if (!u->dhold_used && u->dhold_ms < 400) {     /* a tap: the hit on or off */
        if (g->ed[u->layer].type != SA_T_DRUM) sa_drum_row_add(g, row);
        const sa_code *c = &g->ed[u->layer];
        SV_LOCK();
        sa_step_press(g, u->layer, w, 60, c->own && ((c->hits >> w) & 1u));
        SV_UNLOCK();
        u->changed = true;
        sv_edit_live(u);
    }
    u->dhold = -1;
    u->force = true;
}
/* (Overfall FM) DRUM EDIT's panel, after fm1-loom's: STEPS 16 cells in two rows, the picked drum's hits filled (an
 * accent bright, a ROLL split, a CHANCE lower, a NUDGE a notch), the other drums' a tick each, the playhead lit; KIT the
 * seven drums, the picked one framed, its decay drawn */
static void sv_panel_dedit(sa_ui *u, int pg)
{
    sa_groove *g = u->g;
    int l = u->layer, r = sv_clampi(l - SA_L_DRUM0, 0, SA_DROWS - 1), now = sv_now(g);
    const sa_code *e = &g->ed[l];
    char t[40];
    sv_cpy(t, sa_row_name(r), sizeof t);
    cv_text_on(8, 4, &AF_S, t, T_THEME, T_SURF);
    cv_free_text(80, 4, &AF_S, e->type == SA_T_DRUM ? sa_dv_name(e->sound) : "NOT IN: A STEP ADDS IT", T_MID, T_SURF, 150);
    if (pg == SVP_DSTEPS) {
        for (int k = 0; k < 16; ++k) {
            int32_t x = 4 + (k % 8) * 29, y = 20 + (k / 8) * 44, w = 27, h = 40;
            bool on = e->type == SA_T_DRUM && ((sv_ed_bits(u, l) >> k) & 1u), ac = on && e->own && ((e->acc >> k) & 1u);
            uint16_t bg = on ? (ac ? T_ACCENT : T_THEME) : ux_mix(T_SURF, T_TEXT, k == now ? 30 : 10);
            if (on && k == now) bg = T_TEXT;
            int ch = on && e->own ? sa_chance(e, k) : 0;
            int32_t fh = on ? h * SA_CHANCE_PCT[ch] / 100 : h;
            if (on && ch) cv_rrect(x, y, w, h, 3, ux_mix(T_SURF, T_TEXT, 10), T_SURF);
            cv_rrect(x, y + h - fh, w, fh, 3, bg, T_SURF);
            if (k == u->dhold) cv_rect(x, y + h + 1, w, 2, T_TEXT);
            char n[4];
            sv_fmt_int(n, k + 1);
            cv_text_on(x + 3, y + 2, &AF_S, n, on ? T_SURF : T_DIM, on && fh >= h - 2 ? bg : ux_mix(T_SURF, T_TEXT, 10));
            if (on && e->own && sa_roll(e, k)) {
                int nr = SA_ROLL_N[sa_roll(e, k)];
                for (int q = 1; q < nr; ++q) cv_rect(x + q * w / nr, y + h - fh + 2, 1, fh - 4, T_SURF);
            }
            if (on && e->own && sa_nudge(e, k)) {
                int nd = SA_NUDGE_T[sa_nudge(e, k)];
                cv_rect(x + w / 2 + nd * 4 - 1, y + h - 5, 3, 3, T_SURF);
            }
            for (int o = 0; o < SA_DROWS; ++o) {   /* the other drums' hits: a tick each */
                const sa_code *c = &g->ed[SA_L_DRUM0 + o];
                if (o == r || c->type != SA_T_DRUM || !((sv_ed_bits(u, SA_L_DRUM0 + o) >> k) & 1u)) continue;
                cv_rect(x + 3 + o * 3, y + h - 8, 2, 2, on ? T_SURF : T_MID);
            }
        }
        sv_label(8, 108, u->dhold >= 0 ? "KNOBS: ITS TRICKS" : "WHITE STEPS, BLACK DRUMS", T_DIM);
        return;
    }
    for (int o = 0; o < SA_DROWS; ++o) {           /* KIT: the drums */
        int32_t x = 4 + (o % 4) * 58, y = 20 + (o / 4) * 26;
        bool in = g->ed[SA_L_DRUM0 + o].type == SA_T_DRUM;
        cv_rrect(x, y, 54, 22, 3, o == r ? T_THEME : ux_mix(T_SURF, T_TEXT, in ? 14 : 6), T_SURF);
        cv_free_text(x + 4, y + 5, &AF_S, sa_row_name(o), o == r ? T_SURF : in ? T_TEXT : T_DIM,
                     o == r ? T_THEME : ux_mix(T_SURF, T_TEXT, in ? 14 : 6), 48);
    }
    const sa_settings *s = &g->s;                  /* its decay: an envelope's shape, longer as DECAY goes up */
    sv_env_draw(10, 72, 220, 26, 0.0f, 0.5f + 0.06f * (float)sa_dk(s, r, 2), 0.0f, 0.0f, 1, true, false, false);
}
/* (Overfall FM) SOUND EDIT's graphs: parameter i's place over its range, 0..1 (as its card's bar) */
static float sv_px_pos(const sa_ui *u, int i)
{
    int nd = 0;
    const sa_pxd *d = sa_px_list(sv_px_eng(u), &nd);
    if (!d || i < 0 || i >= nd) return 0.0f;
    int snd = u->g->s.code[sv_clampi(u->layer, 0, SA_LAYERS - 1)].sound, b = sv_px_b(u, i), top = sa_px_top(&d[i]);
    int at = b ? b : sa_px_byte(&d[i], sv_px_preset(snd, i));
    return top > 1 ? (float)(at - 1) / (float)(top - 1) : 0.0f;
}
/* an envelope's shape: attack, decay (or RING, TAPE END) to the sustain level, held, release; each time's width by its
 * knob (its range's curve), the stage hi (0..3, -1 none) in the accent, the area under it filled */
static void sv_env_draw(int32_t x0, int32_t y0, int32_t w, int32_t h, float a, float dc, float su, float rl, int hi,
                        bool has_d, bool has_s, bool has_r)
{
    int32_t seg = w * 22 / 100;
    int32_t wa = 3 + (int32_t)(a * (float)seg), wd = has_d ? 3 + (int32_t)(dc * (float)seg) : 0;
    int32_t wr = has_r ? 3 + (int32_t)(rl * (float)seg) : 0, ws = w - wa - wd - wr;
    float sl = has_s ? su : has_d ? 0.0f : 1.0f;    /* (no SUSTAIN: a decay dies away; neither: held full) */
    int32_t base = y0 + h, py = -1;
    uint16_t fill = ux_mix(T_SURF, T_THEME, 22);
    for (int32_t x = 0; x < w; ++x) {
        float lv;
        int st;
        if (x < wa) { lv = (float)x / (float)wa; st = 0; }
        else if (x < wa + wd) { float k = (float)(x - wa) / (float)wd; lv = sl + (1.0f - sl) * (1.0f - k) * (1.0f - k); st = 1; }
        else if (x < wa + wd + ws) { lv = sl; st = 2; }
        else { float k = (float)(x - wa - wd - ws) / (float)(wr > 0 ? wr : 1); lv = sl * (1.0f - k) * (1.0f - k); st = 3; }
        int32_t y = base - (int32_t)(lv * (float)h);
        if (y < base) cv_rect(x0 + x, y, 1, base - y, st == hi ? ux_mix(T_SURF, T_ACCENT, 30) : fill);
        if (py >= 0) cv_line_t(x0 + x - 1, py, x0 + x, y, st == hi ? T_ACCENT : T_THEME, 2);
        py = y;
    }
    if (sv_dot_st > 0) {                           /* (Overfall FM) the note playing now: where it is on the shape */
        float lv = sv_dot_lv < 0.0f ? 0.0f : sv_dot_lv > 1.0f ? 1.0f : sv_dot_lv, k;
        int32_t x;
        if (sv_dot_st == 1) x = (int32_t)(lv * (float)wa);
        else if (sv_dot_st == 2 && lv > sl + 0.01f && sl < 0.99f) {
            k = 1.0f - sv_sqrtf((lv - sl) / (1.0f - sl));
            x = wa + (int32_t)(k * (float)wd);
        } else if (sv_dot_st == 2) x = wa + wd + ws / 2;
        else {
            k = 1.0f - sv_sqrtf(sl > 0.01f ? lv / sl : lv);
            x = wa + wd + ws + (int32_t)((k < 0.0f ? 0.0f : k) * (float)wr);
        }
        int32_t y = base - (int32_t)(lv * (float)h);
        cv_rrect(x0 + x - 5, y - 5, 11, 11, 5, ux_mix(T_SURF, T_TEXT, 35), T_SURF);
        cv_rrect(x0 + x - 3, y - 3, 7, 7, 3, T_TEXT, ux_mix(T_SURF, T_TEXT, 35));
        sv_dot_st = 0;
    }
    static const char *const L[4] = {"A", "D", "S", "R"};
    const int32_t at[4] = {wa / 2, wa + wd / 2, wa + wd + ws / 2, wa + wd + ws + wr / 2};
    const bool on[4] = {true, has_d, has_s || !has_d, has_r};   /* (a drum: A and D only) */
    for (int k = 0; w >= 100 && k < 4; ++k)   /* (the small ones: no letters) */
        if (on[k]) cv_text_on(x0 + at[k] - 3, base + 4, &AF_S, L[k], k == hi ? T_ACCENT : T_DIM, T_SURF);
}
/* FM's ALGO: the operators as boxes, who modulates whom, the ones heard filled, OP 4's FEEDBACK a loop */
static void sv_fm_algo(int algo, float fb, const float *lv, const float *ra, int hot)   /* (Overfall FM) lv, ra: the
                                                    * operators' levels (filling their boxes) and ratios (in them) */
{
    /* (each algo: the boxes' places, then its arrows: from, to; 0 the out) */
    static const int16_t PX[4][4][2] = {{{176, 50}, {124, 50}, {72, 50}, {20, 50}},
                                        {{60, 76}, {60, 30}, {150, 76}, {150, 30}},
                                        {{105, 76}, {45, 30}, {105, 30}, {165, 30}},
                                        {{45, 76}, {105, 76}, {165, 76}, {105, 30}}};
    static const int8_t AR[4][3][2] = {{{4, 3}, {3, 2}, {2, 1}}, {{2, 1}, {4, 3}, {0, 0}}, {{2, 1}, {3, 1}, {4, 1}},
                                       {{4, 1}, {4, 2}, {4, 3}}};
    static const uint8_t CAR[4] = {0x1, 0x5, 0x1, 0x7};   /* (the ones heard: bit 0 OP 1) */
    const int32_t bw = 30, bh = 18;
    algo = sv_clampi(algo, 0, 3);
    for (int k = 0; k < 3; ++k) {
        int f = AR[algo][k][0], t = AR[algo][k][1];
        if (!f) continue;
        int32_t fx = PX[algo][f - 1][0], fy = PX[algo][f - 1][1], tx = PX[algo][t - 1][0], ty = PX[algo][t - 1][1];
        if (fy == ty) cv_line_t(fx, fy + bh / 2, tx + bw, ty + bh / 2, T_MID, 2);   /* (side by side: right to left) */
        else cv_line_t(fx + bw / 2, fy + bh, tx + bw / 2, ty, T_MID, 2);
    }
    for (int o = 0; o < 4; ++o) {
        int32_t x = PX[algo][o][0], y = PX[algo][o][1];
        bool car = (CAR[algo] >> o) & 1u;
        if (car) cv_line_t(x + bw / 2, y + bh, x + bw / 2, 100, T_THEME, 2);
        if (lv) {                                  /* (its level: the box filled that far; its ratio in it; lit: turned) */
            uint16_t on = o == hot ? T_ACCENT : car ? T_THEME : ux_mix(T_SURF, T_TEXT, 45), off = ux_mix(T_SURF, T_TEXT, 12);
            float f = lv[o] < 0.0f ? 0.0f : lv[o] > 1.0f ? 1.0f : lv[o];
            int32_t fw = 4 + (int32_t)(f * (float)(bw - 4));
            cv_rrect(x, y, bw, bh, 3, off, T_SURF);
            cv_rrect(x, y, fw, bh, 3, on, T_SURF);
            char t[8], b2[4];
            int h = (int)(ra[o] * 100.0f + 0.5f);
            sv_fmt_int(t, h / 100);
            if (h < 1000) { b2[0] = '.'; b2[1] = (char)('0' + h / 10 % 10); b2[2] = (char)('0' + h % 10); b2[3] = 0; }
            else { b2[0] = '.'; b2[1] = (char)('0' + h / 10 % 10); b2[2] = 0; }
            sv_cat(t, b2, sizeof t);
            cv_text_in(x, y + 4, bw, &AF_S, t, T_TEXT, fw > bw / 2 ? on : off);
            char n1[2] = {(char)('1' + o), 0};
            cv_text_on(x - 8, y + 4, &AF_S, n1, o == hot ? T_ACCENT : T_DIM, T_SURF);
            continue;
        }
        cv_rrect(x, y, bw, bh, 3, car ? T_THEME : ux_mix(T_SURF, T_TEXT, 18), T_SURF);
        char t[3] = {'0' + (char)(o + 1), 0, 0};
        cv_text_on(x + bw / 2 - 3, y + 4, &AF_S, t, car ? T_SURF : T_TEXT, car ? T_THEME : ux_mix(T_SURF, T_TEXT, 18));
    }
    cv_rect(14, 100, 178, 2, T_THEME);
    cv_text_on(198, 95, &AF_S, "OUT", T_THEME, T_SURF);
    {   /* OP 4's FEEDBACK: a loop over its box, as bright as it is strong */
        int32_t x = PX[algo][3][0], y = PX[algo][3][1];
        uint16_t c = fb > 0.02f ? ux_mix(T_SURF, T_ACCENT, 30 + (int)(fb * 70.0f)) : T_LINE;
        cv_rect(x + bw, y + bh / 2, 6, 2, c);
        cv_rect(x + bw + 4, y - 6, 2, bh / 2 + 8, c);
        cv_rect(x + bw / 2, y - 6, bw / 2 + 6, 2, c);
        cv_rect(x + bw / 2, y - 6, 2, 6, c);
    }
}
/* ---- (Overfall FM) SOUND EDIT drawn as Overfall's SOUND pages (of_layerui.h): the pages as a chain, each one's
 * drawing: the oscillators' waves, the filter's curve, the character, the FM operators, the envelopes with the playing
 * note's dot, knobs for the rest ---- */
static float sv_px_v(const sa_ui *u, int i)        /* a parameter's value (its unit's), edited or the sound's */
{
    int nd = 0;
    const sa_pxd *d = sa_px_list(sv_px_eng(u), &nd);
    if (!d || i < 0 || i >= nd) return 0.0f;
    int b = sv_px_b(u, i);
    return b ? sa_px_val(&d[i], b) : sv_px_preset(u->g->s.code[sv_clampi(u->layer, 0, SA_LAYERS - 1)].sound, i);
}
static int sv_px_named(const sa_pxd *d, int nd, const sa_pxrow *r, const char *nm)   /* the row's parameter so named */
{
    for (int j = 0; j < 4; ++j)
        if (r->p[j] >= 0 && r->p[j] < nd && sv_streq(d[r->p[j]].name, nm)) return r->p[j];
    return -1;
}
static float sv_wv(int w, float ph)                /* SAW SQUARE TRIANGLE SINE, ph in turns; 4: nothing */
{
    float x = ph - (float)(int)ph;
    switch (w) {
    case 0: return 2.0f * x - 1.0f;
    case 1: return x < 0.5f ? 0.8f : -0.8f;
    case 2: return x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x;
    case 3: return sv_sin1(x);
    default: return 0.0f;
    }
}
static void sv_card_px(int32_t x, int32_t y, int32_t w, int32_t h, bool lit)
{
    cv_rrect(x, y, w, h, 4, lit ? T_ACCENT : T_LINE, T_SURF);
    cv_rrect(x + 1, y + 1, w - 2, h - 2, 3, T_SURF, lit ? T_ACCENT : T_LINE);
}
/* a wave's box: w1 (and w2 at ratio, mixed in), noise over it, through a low pass (cut 0..1); filled to its middle */
static void sv_wave_box(int32_t x, int32_t y, int32_t w, int32_t h, int w1, int w2, float mix2, float ratio, float off,
                        float noise, float cut, uint16_t col)
{
    static float ys[240];
    int n = w < 240 ? (int)w : 240;
    float lp = 0.0f, a = cut < 0.02f ? 0.02f : cut > 1.0f ? 1.0f : cut, mx = 0.25f;
    uint32_t q = 2463534242u;
    for (int pass = 0; pass < 2; ++pass)           /* (twice: the low pass settled) */
        for (int i = 0; i < n; ++i) {
            float ph = 2.0f * (float)i / (float)n;
            float v = sv_wv(w1, ph) * (1.0f - mix2 * 0.5f) + sv_wv(w2, ph * ratio + off) * mix2 * 0.75f;
            if (noise > 0.0f) {
                q ^= q << 13; q ^= q >> 17; q ^= q << 5;
                v += noise * ((float)(q >> 22) / 512.0f - 1.0f) * 0.6f;
            }
            lp += (v - lp) * a;
            ys[i] = lp;
        }
    for (int i = 0; i < n; ++i) { float m = ys[i] < 0.0f ? -ys[i] : ys[i]; if (m > mx) mx = m; }
    float k = (float)h * 0.42f / mx;
    int32_t cy = y + h / 2, py = cy;
    uint16_t fill = ux_mix(T_SURF, col, 22);
    for (int i = 0; i < n; ++i) {
        int32_t yy = cy - (int32_t)(ys[i] * k);
        if (yy < cy) cv_rect(x + i, yy, 1, cy - yy, fill); else if (yy > cy) cv_rect(x + i, cy, 1, yy - cy, fill);
        if (i) cv_line_t(x + i - 1, py, x + i, yy, col, 1);
        py = yy;
    }
    cv_rect(x, cy, w, 1, T_LINE);
}
/* OSC: a card each, its wave; TOGETHER: the two as the sound makes them (TUNE 2's ratio, BLEND, NOISE, the cutoff) */
static void sv_px_osc(const sa_ui *u, int hot)
{
    int w1 = sv_clampi((int)(sv_px_v(u, 0) + 0.5f), 0, 3), w2 = sv_clampi((int)(sv_px_v(u, 1) + 0.5f), 0, 3);
    float mix = sv_px_v(u, 2), ratio = sv_exp2f(sv_px_v(u, 3) / 12.0f), cut = sv_px_v(u, 7) / 6000.0f;
    for (int o = 0; o < 2; ++o) {
        bool lit = hot == o || (o == 1 && hot == 3);
        int32_t x = 4 + o * 72;
        sv_card_px(x, 20, 68, 84, lit);
        cv_text_on(x + 5, 23, &AF_S, o ? "OSC 2" : "OSC 1", lit ? T_ACCENT : T_DIM, T_SURF);
        cv_text_on(x + 5, 90, &AF_S, PX_WAVE[o ? w2 : w1], lit ? T_TEXT : T_MID, T_SURF);
        sv_wave_box(x + 5, 38, 58, 48, o ? w2 : w1, 4, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, lit ? T_ACCENT : T_THEME);
    }
    sv_card_px(148, 20, 88, 84, hot == 2 || hot == 3);
    cv_text_on(153, 23, &AF_S, "TOGETHER", T_DIM, T_SURF);
    sv_wave_box(153, 38, 78, 60, w1, w2, mix < 0.5f ? 0.5f : mix, ratio, sv_px_v(u, 4) * 0.004f, sv_px_v(u, 5), cut, T_TEXT);
}
/* CHARACTER: DETUNE two waves apart, NOISE (GLIDE, which never sounded, is the track's: MANUAL) */
static void sv_px_char(const sa_ui *u, int hot)
{
    static const char *const N[2] = {"DETUNE", "NOISE"};
    int w1 = sv_clampi((int)(sv_px_v(u, 0) + 0.5f), 0, 3);
    for (int k = 0; k < 2; ++k) {
        if (!sv_kn_on(&u->g->s, u->layer, 4 + k)) continue;
        int32_t x = 4 + k * 117;
        bool lit = hot == k;
        uint16_t c = lit ? T_ACCENT : T_THEME;
        sv_card_px(x, 20, 113, 84, lit);
        cv_text_on(x + 5, 23, &AF_S, N[k], lit ? T_ACCENT : T_DIM, T_SURF);
        if (k == 0) {
            float dt = sv_px_v(u, 4);
            sv_wave_box(x + 5, 40, 103, 56, w1, 4, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, ux_mix(T_SURF, c, 55));
            if (dt > 0.5f) sv_wave_box(x + 5 + (int32_t)(dt * 0.25f), 40, 103 - (int32_t)(dt * 0.25f), 56, w1, 4, 0.0f,
                                       1.0f, 0.0f, 0.0f, 1.0f, c);
        } else sv_wave_box(x + 5, 40, 103, 56, 4, 4, 0.0f, 1.0f, 0.0f, sv_px_v(u, 5) * 2.0f, 1.0f, c);
    }
}
/* FILTER: its curve over the frequencies (30 Hz .. 19 kHz), the cutoff a dot on the peak, DRIVE warming it, ENV > CUT
 * an arrow as far as a note lifts it */
static void sv_px_filter(const sa_ui *u, const sa_pxd *d, int nd, const sa_pxrow *r, int hot)
{
    int ic = sv_px_named(d, nd, r, "CUTOFF"), ir = sv_px_named(d, nd, r, "RESO"), idr = sv_px_named(d, nd, r, "DRIVE"),
        ie = sv_px_named(d, nd, r, "ENV>F");
    float fc = ic >= 0 ? sv_px_v(u, ic) : 1000.0f, res = ir >= 0 ? sv_px_v(u, ir) : 0.0f,
          drive = idr >= 0 ? sv_px_v(u, idr) : 0.0f, env = ie >= 0 ? sv_px_v(u, ie) : 0.0f;
    const int32_t X0 = 6, Y0 = 20, W = 228, H = 84;
    sv_card_px(X0 - 2, Y0, W + 4, H, false);
    static const int FQ[3] = {100, 1000, 10000};
    static const char *const FQN[3] = {"100", "1K", "10K"};
    for (int i = 0; i < 3; ++i) {
        int32_t xx = X0 + (int32_t)(sv_log2f((float)FQ[i] / 30.0f) / 9.3f * (float)W);
        for (int32_t y = Y0 + 4; y < Y0 + H - 2; y += 6) cv_rect(xx, y, 1, 2, T_LINE);
    }
    float Q = 0.6f + res * 9.0f;
    uint16_t c = ux_mix(T_THEME, T_ACCENT, (int)(drive * 80.0f));
    uint16_t fill = ux_mix(T_SURF, c, 18);
    int32_t py = -1;
    for (int32_t i = 0; i <= W; ++i) {
        float f = 30.0f * sv_exp2f(9.3f * (float)i / (float)W), rr = f / fc, a = 1.0f - rr * rr, bq = rr / Q;
        float db = -10.0f * sv_log2f(a * a + bq * bq + 1e-9f) * 0.30103f;
        db = db < -48.0f ? -48.0f : db > 24.0f ? 24.0f : db;
        int32_t y = Y0 + 14 + (int32_t)((24.0f - db) / 72.0f * (float)(H - 18));
        if (y < Y0 + H - 2) cv_rect(X0 + i, y, 1, Y0 + H - 2 - y, fill);
        if (py >= 0) cv_line_t(X0 + i - 1, py, X0 + i, y, c, 2 + (drive > 0.5f));
        py = y;
    }
    for (int i = 0; i < 3; ++i)                    /* (the frequencies' names over the curve's fill) */
        cv_text_on(X0 + (int32_t)(sv_log2f((float)FQ[i] / 30.0f) / 9.3f * (float)W) + 3, Y0 + H - 13, &AF_S, FQN[i], T_DIM,
                   fill);
    float pk = Q > 1.0f ? 20.0f * sv_log2f(Q) * 0.30103f : 0.0f;
    int32_t dx = X0 + (int32_t)(sv_log2f(fc / 30.0f) / 9.3f * (float)W);
    int32_t dy = Y0 + 14 + (int32_t)((24.0f - pk) / 72.0f * (float)(H - 18));
    bool lit = hot == 0 || hot == 1;
    if (dx >= X0 && dx <= X0 + W) {
        cv_rrect(dx - 5, dy - 5, 11, 11, 5, lit ? T_ACCENT : T_TEXT, T_SURF);
        char t[12];
        if (fc >= 1000.0f) {
            int k = (int)(fc / 100.0f + 0.5f);
            sv_fmt_int(t, k / 10);
            char a2[4] = {'.', (char)('0' + k % 10), 'K', 0};
            sv_cat(t, a2, sizeof t);
        } else sv_fmt_int(t, (int)fc);
        int32_t tx = dx > X0 + W - 50 ? dx - 44 : dx + 9;
        cv_text_on(tx, dy - 14 < Y0 + 2 ? Y0 + 2 : dy - 14, &AF_S, t, T_TEXT, T_SURF);
    }
    if (env > 0.01f) {                             /* ENV > CUT: how far a note lifts it */
        float top = fc * sv_exp2f(env);
        int32_t x1 = X0 + (int32_t)(sv_log2f((top < 19000.0f ? top : 19000.0f) / 30.0f) / 9.3f * (float)W), y = Y0 + 8;
        uint16_t ec = hot == 3 ? T_ACCENT : T_MID;
        for (int32_t xx = dx; xx < x1 - 6; xx += 7) cv_rect(xx, y, 4, 2, ec);
        cv_line_t(x1 - 6, y - 4, x1, y + 1, ec, 2);
        cv_line_t(x1 - 6, y + 5, x1, y + 1, ec, 2);
    }
}
/* WAVETABLE: TONE the wave as the table makes it at POSITION (DETUNE its second copy over it), the table's eight
 * frames under it, the place lit; MOTION the frames, the stretch ENV > POS and LFO > POS move it over */
static float sv_wt_at(const sa_ui *u, int t, float pos, float ph)   /* the table at pos (0..1), ph in turns */
{
    float fp = (pos < 0.0f ? 0.0f : pos > 1.0f ? 1.0f : pos) * 7.0f;
    int f0 = (int)fp > 6 ? 6 : (int)fp;
    float ff = fp - (float)f0, x = ph - (float)(int)ph;
    const int16_t *a = u->wtab(t, f0), *b = u->wtab(t, f0 + 1);
    int i = (int)(x * 256.0f) & 255;
    return ((float)a[i] * (1.0f - ff) + (float)b[i] * ff) / 32768.0f;
}
static void sv_px_wt(const sa_ui *u, int row, int hot)
{
    if (!u->wtab) return;
    int t = sv_clampi((int)(sv_px_v(u, 0) + 0.5f), 0, 7);
    float pos = sv_px_v(u, 1);
    if (row == 0) {                                /* TONE: the wave */
        float dt = sv_px_v(u, 2);
        const int32_t X0 = 6, W = 228, cy = 50, A = 26;
        sv_card_px(X0 - 2, 20, W + 4, 62, hot >= 0 && hot <= 2);
        cv_rect(X0, cy, W, 1, T_LINE);
        uint16_t c = hot == 1 || hot == 0 ? T_ACCENT : T_THEME, fill = ux_mix(T_SURF, c, 22);
        int32_t py = cy, qy = cy;
        for (int32_t i = 0; i <= W; ++i) {
            float ph = 2.0f * (float)i / (float)W;
            int32_t y = cy - (int32_t)(sv_wt_at(u, t, pos, ph) * (float)A);
            if (dt > 0.5f) {                       /* (DETUNE: the second one, slipping) */
                int32_t q = cy - (int32_t)(sv_wt_at(u, t, pos, ph + dt * 0.003f) * (float)A);
                if (i) cv_line(X0 + i - 1, qy, X0 + i, q, hot == 2 ? T_ACCENT : T_MID);
                qy = q;
            }
            if (y < cy) cv_rect(X0 + i, y, 1, cy - y, fill); else if (y > cy) cv_rect(X0 + i, cy, 1, y - cy, fill);
            if (i) cv_line_t(X0 + i - 1, py, X0 + i, y, c, 2);
            py = y;
        }
    }
    {   /* the eight frames, the place (and on MOTION what moves it) */
        float lo = pos, hi = pos;
        if (row == 1) {
            float ep = sv_px_v(u, 3), lp = sv_px_v(u, 6);
            lo = pos + (ep < 0.0f ? ep : 0.0f) - lp;
            hi = pos + (ep > 0.0f ? ep : 0.0f) + lp;
        }
        int32_t y0 = row == 1 ? 34 : 86, fh = row == 1 ? 50 : 16, fw = 26;
        for (int f = 0; f < 8; ++f) {
            int32_t x = 6 + f * 29;
            float fp = (float)f / 7.0f;
            bool in = fp >= lo - 0.07f && fp <= hi + 0.07f;
            cv_rrect(x, y0, fw, fh, 3, in ? ux_mix(T_SURF, T_THEME, 30) : ux_mix(T_SURF, T_TEXT, 10), T_SURF);
            const int16_t *w = u->wtab(t, f);
            int32_t cy = y0 + fh / 2, py = cy;
            for (int32_t i = 0; i < fw - 4; ++i) {
                int32_t y = cy - (int32_t)((float)w[i * 256 / (fw - 4)] / 32768.0f * (float)(fh / 2 - 2));
                if (i) cv_line(x + 2 + i - 1, py, x + 2 + i, y, in ? T_TEXT : T_DIM);
                py = y;
            }
        }
        int32_t px = 6 + (int32_t)((pos < 0.0f ? 0.0f : pos > 1.0f ? 1.0f : pos) * 7.0f * 29.0f) + 12;
        cv_rect(px, y0 - 4, 2, fh + 8, hot == 1 || row == 1 ? T_ACCENT : T_TEXT);
        if (row == 1) {                            /* (the stretch it moves over, an arrow each way) */
            float a = lo < 0.0f ? 0.0f : lo, b = hi > 1.0f ? 1.0f : hi;
            int32_t xa = 6 + (int32_t)(a * 7.0f * 29.0f) + 12, xb = 6 + (int32_t)(b * 7.0f * 29.0f) + 12;
            if (xb > xa + 2) {
                cv_rect(xa, y0 + fh + 8, xb - xa, 2, T_ACCENT);
                cv_rect(xa, y0 + fh + 5, 2, 8, T_ACCENT);
                cv_rect(xb - 2, y0 + fh + 5, 2, 8, T_ACCENT);
            }
            cv_text_on(6, 20, &AF_S, PX_WT[t], T_MID, T_SURF);
        }
    }
}
/* the rest: a knob each, as far round as its value */
static void sv_px_knobs(const sa_ui *u, const sa_pxd *d, int nd, const sa_pxrow *r, int hot)
{
    for (int j = 0; j < 4; ++j) {
        int i = r->p[j];
        if (i < 0 || i >= nd || !sv_kn_on(&u->g->s, u->layer, i)) continue;
        int32_t cx = 30 + j * 60, cy = 60;
        float f = sv_px_pos(u, i);
        bool lit = hot == j;
        for (int s = 0; s <= 36; ++s) {            /* (from 7 to 5 o'clock, the value's part lit) */
            float a = 0.375f + 0.75f * (float)s / 36.0f, a2 = 0.375f + 0.75f * (float)(s + 1) / 36.0f;
            if (s == 36) break;
            uint16_t c = (float)s / 36.0f < f ? (lit ? T_ACCENT : T_THEME) : T_LINE;
            cv_line_t(cx + (int32_t)(22.0f * sv_sin1(a + 0.25f)), cy + (int32_t)(22.0f * sv_sin1(a)),
                      cx + (int32_t)(22.0f * sv_sin1(a2 + 0.25f)), cy + (int32_t)(22.0f * sv_sin1(a2)), c, 4);
        }
        float a = 0.375f + 0.75f * f;
        cv_line_t(cx, cy, cx + (int32_t)(13.0f * sv_sin1(a + 0.25f)), cy + (int32_t)(13.0f * sv_sin1(a)), lit ? T_ACCENT : T_TEXT, 3);
        cv_text_in(cx - 30, 90, 60, &AF_S, d[i].name, lit ? T_ACCENT : T_MID, T_SURF);
    }
}
/* the pages as a chain, the one shown lit (short names: they always fit) */
static void sv_px_map(const sa_ui *u, const sa_pxrow *r, int nr, int row)
{
    int on = 0, n = 0, was = -1;
    for (int k = 0; k < nr; ++k) if (sv_px_row_on(&u->g->s, u->layer, &r[k])) { on |= 1 << k; ++n; }
    if (n < 1) return;
    int32_t gap = 7, w = (236 - gap * (n - 1)) / n, x = 2;
    for (int k = 0; k < nr; ++k) {
        if (!((on >> k) & 1)) continue;
        const char *t = r[k].title;
        const char *sh = sv_streq(t, "CHARACTER") ? "CHAR" : sv_streq(t, "FILTER ENV") ? "F ENV" :
                         sv_streq(t, "AMP ENV") ? "AMP" : sv_streq(t, "SUSTAINS") ? "SUST" : sv_streq(t, "ENVELOPE") ? "ENV" :
                         sv_streq(t, "RATIOS") ? "RATIO" : sv_streq(t, "LEVELS") ? "LEVEL" : sv_streq(t, "DECAYS") ? "DECAY" :
                         sv_streq(t, "POSITION") ? "POS" : t;
        bool sel = k == row;
        if (was >= 0) {
            uint16_t ac = sel || was == row ? T_THEME : T_LINE;
            cv_line(x - 5, 4, x - 2, 8, ac);
            cv_line(x - 5, 12, x - 2, 8, ac);
        }
        cv_rrect(x, 2, w, 13, 6, sel ? T_THEME : ux_mix(T_SURF, T_TEXT, 14), T_SURF);
        cv_text_in(x, 3, w, &AF_S, sh, sel ? T_SURF : T_DIM, sel ? T_THEME : ux_mix(T_SURF, T_TEXT, 14));
        x += w + gap;
        was = k;
    }
}
static void sv_panel_px(sa_ui *u, int row)
{
    static const char *const EN[5] = {"ANALOG", "FM", "PHYSICAL", "WAVETABLE", "TAPE"};
    int e = sv_px_eng(u), nd = 0, nr = 0, ne = 0;
    const sa_pxd *d = sa_px_list(e, &nd);
    const sa_pxrow *r = sa_px_rows(e, &nr);
    char t[40], a[8];
    for (int i = 0; i < nd; ++i) ne += sv_px_b(u, i) != 0;
    sv_px_map(u, r, nr, row);
    sv_cpy(t, e >= 0 && e < 5 ? EN[e] : "", sizeof t);   /* (under it: the engine, the sound; lit: edited) */
    cv_text_on(6, 108, &AF_S, t, T_DIM, T_SURF);
    cv_free_text(84, 108, &AF_S, sv_sname(u, sv_clampi(u->layer, 0, SA_LAYERS - 1)), ne ? T_ACCENT : T_MID, T_SURF, 150);
    if (!r || row >= nr) return;
    int hot = u->hot_ms > 0 && u->hot >= 0 && u->hot < 4 ? u->hot : -1;
    /* an envelope's row: its parameters by name (ATTACK, DECAY / RING / TAPE END, SUSTAIN, RELEASE) */
    int ia = -1, idc = -1, isu = -1, irl = -1, hs = -1;
    for (int j = 0; j < 4; ++j) {
        int i = r[row].p[j];
        if (i < 0 || i >= nd) continue;
        const char *n = d[i].name;
        int st = sv_streq(n, "ATTACK") ? 0 : sv_streq(n, "DECAY") || sv_streq(n, "RING") || sv_streq(n, "TAPE END") ? 1 :
                 sv_streq(n, "SUSTAIN") ? 2 : sv_streq(n, "RELEASE") ? 3 : -1;
        if (st == 0) ia = i; else if (st == 1) idc = i; else if (st == 2) isu = i; else if (st == 3) irl = i;
        if (j == hot) hs = st;
    }
    bool envrow = (ia >= 0 || idc >= 0) && irl >= 0;
    if (e == 1 && row == 0) {                      /* FM: ALGO */
        sv_fm_algo((int)(sv_px_v(u, 0) + 0.5f), sv_px_pos(u, 1), 0, 0, -1);
    } else if (e == 1 && row >= 1 && row <= 2) {   /* FM: RATIOS, LEVELS: the operators in their algo, each as loud
                                                    * as its level, its ratio under it; the one turned lit */
        float lv[4], ra[4];
        for (int k = 0; k < 4; ++k) { ra[k] = sv_px_v(u, 3 + k); lv[k] = sv_px_v(u, 7 + k); }
        sv_fm_algo((int)(sv_px_v(u, 0) + 0.5f), sv_px_pos(u, 1), lv, ra, hot);
    } else if (e == 1 && (row == 3 || row == 4)) { /* FM: DECAYS, SUSTAINS: each operator's own envelope */
        for (int k = 0; k < 4; ++k) {
            if (!sv_kn_on(&u->g->s, u->layer, 15 + k)) continue;   /* (an operator not heard) */
            float dc = sv_px_pos(u, 11 + k), su = sv_px_pos(u, 15 + k);
            sv_env_draw(10 + k * 56, 32, 48, 56, 0.0f, dc, su, 0.15f, k == hot ? (row == 3 ? 1 : 2) : -1, true, true, true);
            sv_cpy(t, "OP ", sizeof t);
            sv_fmt_int(a, k + 1);
            sv_cat(t, a, sizeof t);
            cv_text_on(16 + k * 56, 20, &AF_S, t, k == hot ? T_ACCENT : T_MID, T_SURF);
        }
    } else if (envrow) {                           /* an envelope: its shape, the playing note a dot on it */
        int k = sv_streq(r[row].title, "FILTER ENV") ? 1 : 0;
        sv_dot_st = u->edst[k];
        sv_dot_lv = u->edlv[k];
        sv_env_draw(14, 24, 212, 64, ia >= 0 ? sv_px_pos(u, ia) : 0.0f, idc >= 0 ? sv_px_pos(u, idc) : 0.0f,
                    isu >= 0 ? sv_px_pos(u, isu) : 0.0f, sv_px_pos(u, irl), hs, idc >= 0, isu >= 0, true);
    } else if (e == 0 && row == 0) sv_px_osc(u, hot);
    else if (e == 0 && row == 1) sv_px_char(u, hot);
    else if (e == 3 && row <= 1) sv_px_wt(u, row, hot);
    else if (sv_px_named(d, nd, &r[row], "CUTOFF") >= 0) sv_px_filter(u, d, nd, &r[row], hot);
    else sv_px_knobs(u, d, nd, &r[row], hot);
}
static void sv_panel_pump(sa_ui *u)
{
    const sa_groove *g = u->g;
    const sa_pumpl *q = &g->s.pl[sv_clampi(sv_live(u)->part, 0, SA_SYNTHS - 1)];
    bool master0 = g->s.pump == 0;                 /* (HOME's PUMP at 0: nothing pumps; the track's own curve dim, said) */
    float depth = q->on ? (float)(master0 ? 100 : g->s.pump) / 100.0f * 0.85f * (float)q->depth / 100.0f : 0.0f;
    float back = 0.25f + (float)q->rel * 0.009f;
    int32_t x0 = 12, w = 216, y0 = 40, h = 52, py = -1;
    for (int32_t x = 0; x < w; ++x) {
        float t = (float)x / (float)w, dd;
        if (t < 0.02f) dd = depth * t / 0.02f;
        else { float k = (t - 0.02f) / back; dd = k < 1.0f ? depth * (1.0f - k) * (1.0f - k) : 0.0f; }
        int32_t y = y0 + (int32_t)(dd * (float)h);
        if (py >= 0) cv_line_t(x0 + x - 1, py, x0 + x, y, q->on && !master0 ? T_ACCENT : T_DIM, 2);
        py = y;
    }
    cv_rect(x0, y0 - 2, 2, h + 4, T_THEME);
    sv_label(10, 100, master0 ? "HOME'S PUMP AT 0: NOTHING PUMPS" : q->src == SA_PS_BEAT ? "ON EVERY BEAT" : q->src == SA_PS_8THS ? "ON EVERY 8TH: FAST" :
             q->src == SA_PS_OFF ? "ON THE OFF-BEATS: THE BOUNCE" : "UNDER THE KICK LAYER'S HITS",
             master0 ? T_ACCENT : T_DIM);
}

/* (Overfall FM) EFFECT: what the knobs do to the sound, drawn (from the settings, not the audio: it moves while stopped
 * too). Dim: the track as it is; bright: with the effect, MIX bringing it in */
#define SV_EF_W 216
#define SV_EF_P 108                                /* (the wave's period: two drawn, one worked out) */
static float sv_ef_wave(float x) { return 0.75f * sv_sin1(x) + 0.25f * sv_sin1(2.0f * x); }
static float sv_ef_abs(float x) { return x < 0.0f ? -x : x; }
/* (0.9) LFO: two turns of it, as deep as it goes, and where it is */
static void sv_panel_lfo(sa_ui *u)
{
    const sa_settings *s = &u->g->s;
    int p = sv_live(u)->part, q = sa_lfo_slot(p), to = sa_lfo_to(s, p);
    const int32_t x0 = 12, w = 216, mid = 58;
    const char *say = !to ? "KNOB 1 PICKS WHAT MOVES" : to == SA_LF_CUT ? "BRIGHTER AND DARKER" : to == SA_LF_LEVEL ?
                      "LOUDER AND SOFTER" : sa_role(s, p) == SA_RO_SFX ? "DEPTH 100: AN OCTAVE EACH WAY" :
                      "DEPTH 100: A SEMITONE EACH WAY";
    sv_label(10, 100, say, T_DIM);
    cv_rect(x0, mid, w, 1, T_DIM);
    if (!to || q < 0) return;
    float a = 33.0f * (float)s->lfo[q].depth * 0.01f, at = 0.0f;
    if (u->g->playing) {
        float b = sa_bar_pos(u->g);
        at = sa_lfo_at(s->lfo[q].rate, b, b * (float)(u->g->tpb > 0 ? u->g->tpb : SA_TPB) * (1.0f / (float)SA_TPB));
    }
    float base = (float)((int)at & ~1);            /* (the pair of turns it is in: RANDOM's own steps) */
    int32_t was = mid;
    for (int x = 0; x < w; ++x) {
        int32_t y = mid - (int32_t)(a * sa_lfo_val(s->lfo[q].shape, base + (float)x * 2.0f / (float)w, p));
        int32_t lo = !x || y < was ? y : was, hi = !x || y > was ? y : was;
        cv_rect(x0 + x, lo, 1, hi - lo + 2, T_THEME);
        was = y;
    }
    if (u->g->playing) {
        int32_t x = (int32_t)((at - base) * 0.5f * (float)w);
        cv_rrect(x0 + sv_clampi(x, 0, w - 1) - 3, mid - (int32_t)(a * sa_lfo_val(s->lfo[q].shape, at, p)) - 3, 7, 7, 3, T_ACCENT, T_SURF);
    }
}
static void sv_panel_effect(sa_ui *u)
{
    static const char *const SAY[SA_EFS] = {"KNOB 1 PICKS ONE", "ROUNDED OFF: WARM", "CUT FLAT: EDGY", "FOLDED BACK: METALLIC",
                                            "LOPSIDED: RAW", "IN STEPS: AN OLD SAMPLER", "DIPS SWEEPING THROUGH",
                                            "A COMB SWEEPING: A JET", "A COPY DRIFTING: THICK"};
    const sa_settings *s = &u->g->s;
    int p = sv_ef_part(u), ef = sa_ef(s, p);
    float a = (float)s->efv[p][0] * 0.01f, tn = (float)s->efv[p][1] * 0.01f, mx = (float)s->efv[p][2] * 0.01f;
    const int32_t x0 = 12, mid = 61;
    const float amp = 27.0f;
    static int16_t w[SV_EF_P];                     /* (x 4096) */
    sv_label(10, 100, SAY[ef], T_DIM);
    if (!ef) mx = 0.0f;
    float ph = 0.0f;
    if (ef >= SA_EF_PHASER) {                      /* (SPEED: turns a frame, wrapped in whole numbers) */
        uint32_t k = (uint32_t)(150.0f + 4200.0f * tn * tn);
        ph = (float)((u->frame * k) & 0xFFFFu) / 65536.0f;
    }
    if (ef == SA_EF_PHASER || ef == SA_EF_FLANGER) {   /* the sound low to high: the line dips where the effect takes out */
        int nd = ef == SA_EF_PHASER ? 2 : 5;
        float sw = sv_sin1(ph) * a, dip = mx * (0.6f + 0.4f * a), half = ef == SA_EF_PHASER ? 13.0f : 7.0f;
        int32_t py = 0;
        cv_rect(x0, 38, SV_EF_W, 1, T_DIM);
        for (int x = 0; x < SV_EF_W; ++x) {
            float g = 1.0f;
            for (int i = 0; i < nd; ++i) {
                float c = ef == SA_EF_PHASER ? 72.0f + 72.0f * (float)i + 50.0f * sw : 36.0f * ((float)i + 1.0f) * (1.0f + 0.45f * sw);
                float q = ((float)x - c) / half;
                g *= 1.0f - dip / (1.0f + q * q);
            }
            int32_t y = 38 + (int32_t)((1.0f - g) * 52.0f);
            if (x) cv_line_t(x0 + x - 1, py, x0 + x, y, T_ACCENT, 2);
            py = y;
        }
        return;
    }
    float top = 0.0001f;
    if (ef == SA_EF_CHORUS) {
        float off = 0.04f + 0.16f * a * (0.5f + 0.5f * sv_sin1(ph));
        for (int x = 0; x < SV_EF_P; ++x) w[x] = (int16_t)(4096.0f * sv_ef_wave((float)x / SV_EF_P + 1.0f - off));
        top = 1.0f;
    } else if (ef == SA_EF_CRUSH) {                /* steps in time and in height */
        int hold = 2 + (int)(a * 16.0f);
        float n = 8.0f - 6.0f * a, h = 0.0f;
        for (int x = 0; x < SV_EF_P; ++x) {
            if (x % hold == 0) {
                float v = sv_ef_wave((float)x / SV_EF_P) * n;
                h = (float)(int32_t)(v + (v < 0.0f ? -0.5f : 0.5f)) / n;
            }
            w[x] = (int16_t)(4096.0f * h);
        }
        top = 1.0f;
    } else if (ef) {                               /* the shape of fx.c's curves */
        float g = 0.4f * (1.0f + 11.8f * a * a);
        for (int x = 0; x < SV_EF_P; ++x) {
            float v = sv_ef_wave((float)x / SV_EF_P) * g, y;
            float so = v > 3.0f ? 1.0f : v < -3.0f ? -1.0f : v * (27.0f + v * v) / (27.0f + 9.0f * v * v);   /* (tanh, near) */
            if (ef == SA_EF_SOFT) y = so;
            else if (ef == SA_EF_HARD) y = v > 0.73f ? 0.73f : v < -0.73f ? -0.73f : v;
            else if (ef == SA_EF_FUZZ) y = v > 0.61f ? 0.61f : v > 0.0f ? v : 0.5f * so;
            else {                                 /* FOLD: a triangle, up and back */
                float q = (v + 0.5f) * 0.5f;
                q -= (float)(int32_t)q;
                if (q < 0.0f) q += 1.0f;
                y = q < 0.5f ? 2.0f * q - 0.5f : 1.5f - 2.0f * q;
            }
            w[x] = (int16_t)(4096.0f * y);
        }
    }
    if (ef && ef <= SA_EF_CRUSH) {                 /* TONE: the edges rounded (the first run round settles it) */
        float k = ef == SA_EF_CRUSH ? 0.3f + 0.7f * tn : 0.08f + 0.92f * tn * tn, l1 = 0.0f, l2 = 0.0f, hi = 0.0f;
        for (int x = 0; x < 2 * SV_EF_P; ++x) {
            l1 += ((float)w[x % SV_EF_P] / 4096.0f - l1) * k;
            l2 += (l1 - l2) * k;
            if (x >= SV_EF_P) {
                w[x - SV_EF_P] = (int16_t)(4096.0f * l2);
                if (sv_ef_abs(l2) > hi) hi = sv_ef_abs(l2);
            }
        }
        if (ef <= SA_EF_FUZZ && hi > top) top = hi;
        if (ef == SA_EF_CRUSH) top = 1.0f;
    }
    int32_t pd = 0, pw = 0;
    for (int x = 0; x < SV_EF_W; ++x) {
        float dry = sv_ef_wave((float)x / SV_EF_P);
        int32_t yd = mid - (int32_t)(dry * amp);
        if (x) cv_line(x0 + x - 1, pd, x0 + x, yd, T_DIM);
        pd = yd;
    }
    if (ef)
        for (int x = 0; x < SV_EF_W; ++x) {
            float dry = sv_ef_wave((float)x / SV_EF_P), wet = (float)w[x % SV_EF_P] / (4096.0f * top);
            float v = ef == SA_EF_CHORUS ? wet * mx : dry + (wet - dry) * mx;   /* (CHORUS: the copy beside it, MIX its size) */
            int32_t y = mid - (int32_t)(v * amp);
            if (x) cv_line_t(x0 + x - 1, pw, x0 + x, y, T_ACCENT, 2);
            pw = y;
        }
}

static void sv_panel_hand(sa_ui *u)          /* (0.8.42) MANUAL: what it means */
{
    bool on = u->g->s.live[sv_clampi(u->layer, 0, SA_LAYERS - 1)].hand;
    cv_free_text(10, 40, &AF_M, on ? "BY HAND" : "OVERFALL FM PLAYS ALONG", on ? T_THEME : T_DIM, T_SURF, 220);
    sv_label(10, 72, on ? "PLAYS AS IT IS: NO PHRASE, NO B," : "IT MAY CHANGE: PHRASE, A/B, EVOLVE,", T_MID);
    sv_label(10, 88, on ? "NO EVOLVE, INTRO, ARC, LIVE" : "INTRO, ARC AND LIVE", T_DIM);
}


static void sv_panel_synth_home(sa_ui *u)
{
    const sa_code *lc = sv_live(u);
    bool mute = u->g->s.live[u->layer].mute, off = lc->pat == SA_PAT_OFF && !lc->own;
    cv_free_text(10, 40, &AF_M, sv_sname(u, sv_clampi(u->layer, 0, SA_LAYERS - 1)), mute || off ? T_DIM : T_THEME, T_SURF, 220);
    if (sv_px_eng(u) >= 0) sv_label(10, 66, "SEQ: SOUND EDIT", T_DIM);   /* (Overfall FM) its engine's pages */
    sv_scope(u, 8, 92, 224, 26, mute || off ? T_DIM : T_THEME);   /* (the bottom, the whole width) */
}

/* (0.9) TRACK: the notes across the panel, the ones sounding by name; its scope */
static void sv_panel_track(sa_ui *u)
{
    const sa_groove *g = u->g;
    const sa_code *lc = sv_live(u);
    int l = sv_clampi(u->layer, 0, SA_LAYERS - 1), now = sv_now(g);
    bool mute = g->s.live[l].mute, off = lc->pat == SA_PAT_OFF && !lc->own;
    const int32_t X0 = 8, Y0 = 32, H = 50, W = 14;
    uint16_t on = sv_pcol(u, lc->part % SA_PARTS);
    char t[28];
    if (off || !g->playing) { sv_panel_synth_home(u); return; }
    cv_rect(X0 - 2, Y0 - 2, 16 * W + 4, H + 4, sv_well());
    for (int k = 4; k < 16; k += 4) cv_rect(X0 + k * W - 1, Y0, 1, H, ux_mix(T_SURF, T_TEXT, 20));
    if (now >= 0 && now < 16) cv_rect(X0 + now * W, Y0, W - 1, H, ux_mix(T_SURF, T_TEXT, 18));
    sv_roll(u, l, X0, Y0, W, H, on, sv_well(), mute);
    if (!mute && sv_roll_names(u, l, t, (int)sizeof t)) cv_free_text(10, 85, &AF_M, t, T_TEXT, T_SURF, 222);
    sv_scope(u, 8, 110, 224, 12, mute ? T_DIM : T_THEME);
}
/* (0.7) INSTRUMENT: the list KIND and MOOD leave, the track's own lit in its middle, its place in it */
static void sv_mine_rows(const uint8_t *a, int n, int at, int y0, int vis)
{
    int first = sv_clampi((at < 0 ? 0 : at) - vis / 2, 0, n > vis ? n - vis : 0);
    for (int i = first; i < n && i < first + vis; ++i) {
        const sv_mine_t *m = &sv_mine[a[i]];
        char no[4];
        int32_t y = y0 + (i - first) * 16;
        uint16_t bg = i == at ? ux_mix(T_SURF, T_THEME, 22) : T_SURF;
        if (i == at) cv_rrect(5, y - 2, 226, 15, 3, bg, T_SURF);
        sv_fmt_int(no, a[i] + 1);
        if (a[i] < SV_MINE) cv_free_text(10, y - 1, &AF_S, no, T_DIM, bg, 18);
        cv_free_text(30, y - 1, &AF_S, m->used ? m->name : "-", i == at ? T_TEXT : T_MID, bg, 100);
        if (m->used) cv_free_text(138, y - 1, &AF_S, a[i] < SV_MINE ? sas_of(m->snd)->name : "START HERE", T_DIM, bg, 90);
    }
}
/* (0.9) SAVE: the name, its letter marked, over the places */
static void sv_panel_mine(sa_ui *u)
{
    uint8_t a[SV_MINE];
    int32_t x = 10;
    for (int i = 0; i < SV_MINE; ++i) a[i] = (uint8_t)i;
    for (int i = 0; i < SV_MINE_NAME; ++i) {
        char c[2] = {u->mine_name[i] ? u->mine_name[i] : ' ', 0};
        bool lit = i == u->mine_cur && !u->mine_act;
        cv_free_text(x + (20 - text_w(&AF_M, c)) / 2, 2, &AF_M, c, lit ? T_ACCENT : T_TEXT, T_SURF, 24);
        cv_rect(x + 2, 22, 16, lit ? 2 : 1, lit ? T_ACCENT : T_LINE);
        x += 22;
    }
    sv_mine_rows(a, SV_MINE, u->mine_to, 34, 5);
}
static void sv_panel_instr(sa_ui *u)
{
    if (sv_mine_on(u, sv_clampi(u->layer, 0, SA_LAYERS - 1))) {   /* (0.9) MINE */
        uint8_t mi[SV_MINE + SV_MINE_NEW];
        int nm = sv_mine_list(&u->g->s, u->layer, mi), is = sv_mine_of(u, u->layer), k = -1;
        for (int i = 0; i < nm; ++i) if (mi[i] == is) k = i;
        sv_mine_rows(mi, nm, k, 5, 7);
        return;
    }
    uint16_t a[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1];
    int kd, md, l = sv_clampi(u->layer, 0, SA_LAYERS - 1), n = sv_ins_now(u, l, a, &kd, &md), at = -1;
    int cur = u->g->s.code[l].sound;
    for (int i = 0; i < n; ++i) if (a[i] == cur) at = i;
    int vis = 7, first = sv_clampi((at < 0 ? 0 : at) - vis / 2, 0, n > vis ? n - vis : 0);
    for (int i = first; i < n && i < first + vis; ++i) {
        int32_t y = 5 + (i - first) * 16;
        uint16_t bg = i == at ? ux_mix(T_SURF, T_THEME, 22) : T_SURF;
        if (i == at) cv_rrect(5, y - 2, 226, 15, 3, bg, T_SURF);
        cv_free_text(10, y - 1, &AF_S, sas_of(a[i])->name, i == at ? T_TEXT : T_MID, bg, 130);
        if (!kd) cv_free_text(150, y - 1, &AF_S, SAS_KIND[sas_kind(a[i])], T_DIM, bg, 78);   /* (one KIND picked: all the same) */
        else cv_free_text(150, y - 1, &AF_S, SAS_MOOD[sas_mood(a[i])], T_DIM, bg, 78);
    }
    if (n > vis) {                                 /* (how far down the list) */
        int32_t h = 112 * vis / n < 8 ? 8 : 112 * vis / n;
        cv_rect(235, 4, 2, 112, T_LINE);
        cv_rect(235, 4 + (112 - h) * first / (n - vis), 2, h, T_THEME);
    }
}

/* DRUMS: every row (its drum, its bar, the bar playing through it; OFF dimmed), KNOB 1's pick lit */
static void sv_panel_drums(sa_ui *u)
{
    sa_groove *g = u->g;
    int rows[SA_LAYERS], total = sv_drow_count(u), now = sv_now(g);
    (void)sv_drum_rows(u, rows);
    int vis = 7, first = u->drow >= vis ? u->drow - vis + 1 : 0;
    cv_rrect(5, 5 + (u->drow - first) * 16 - 2, 230, 15, 3, ux_mix(T_SURF, T_THEME, 22), T_SURF);   /* (first: under it all) */
    for (int i = first; i < total && i < first + vis; ++i) {
        int32_t y = 5 + (i - first) * 16;
        bool sel = i == u->drow;
        uint16_t bg = sel ? ux_mix(T_SURF, T_THEME, 22) : T_SURF;
        int l = rows[i];
        const sa_code *e = &g->ed[l];
        bool pend = sa_layer_pending(g, l), mute = g->s.live[l].mute, gone = e->type == SA_T_NONE;
        bool off = e->pat == SA_PAT_OFF && !e->own;
        cv_free_text(10, y + 1, &AF_S, sv_layer_name(u, l), mute || gone || off ? T_DIM : sel ? T_TEXT : T_MID, bg, 64);
        uint16_t bits = gone || off ? 0 : sv_code_bits(u, l, e);
        bool out = mute || ((g->build_out >> l) & 1u);   /* (muted, or a LIVE build's not in yet) */
        sv_strip(80, y + 2, 152, 8, bits, now, pend ? T_ACCENT : sel ? T_THEME : ux_mix(T_SURF, T_THEME, 70),
                 (out && !pend) || gone);              /* (a new pattern waiting shows lit: SEQ brings it in) */
        if (mute && !pend) cv_rect(80, y + 5, 152, 2, T_ACCENT);
    }
}

/* (Overfall FM) FEEL: the track's eight as Overfall draws them, a slider each; the four the knobs turn lit, the other
 * page's dim; ENERGY DENSITY COMPLEX MOOD shape the part the composer writes, the rest the part as it plays */
static void sv_panel_feel(sa_ui *u)
{
    static const char *const AB[8] = {"ENR", "DNS", "SWG", "GRV", "BRT", "MOD", "CPX", "HUM"};
    const int8_t *fl = u->g->s.fl[sv_track_part(u)];
    int lo = sv_page_now(u) == SVP_FEEL2 ? 4 : 0, fls[8], nf = sv_feel_list(u, fls);
    for (int j = 0; j < nf; ++j) {                 /* (Overfall FM: only the ones heard on this track, spread out) */
        int f = fls[j];
        int32_t x = 120 - nf * 14 + j * 28, y = 8, h = 78;
        int v = SA_FL_FROM0(f) ? fl[f] : 50 + fl[f];
        bool lit = j >= lo && j < lo + 4;
        cv_rect(x + 6, y, 8, h, sv_well());
        int32_t fh = v * h / 100;
        cv_rect(x + 6, y + h - fh, 8, fh > 0 ? fh : 1, lit ? T_THEME : T_DIM);
        if (!SA_FL_FROM0(f)) cv_rect(x + 3, y + h / 2, 14, 1, T_MID);   /* (the middle: as it is) */
        cv_text_in(x - 4, y + h + 6, 28, &AF_S, AB[f], lit ? T_TEXT : T_DIM, T_SURF);   /* (centred under its slider) */
    }
    (void)lo;
}

/* (Overfall FM) SPACE: Siren Space from above, as Overfall draws it: you in the middle, each track where it is (this one
 * lit), its movement as a ring or an arc */
static void sv_panel_space(sa_ui *u)
{
    const sa_settings *s = &u->g->s;
    int32_t cx = 76, cy = 56, R = 46, me = sv_track_part(u);
    uint16_t well = ux_mix(T_SURF, T_BG, 70);
    for (int32_t y = -R; y <= R; ++y) {            /* the floor: a disc */
        int32_t w = 0;
        while ((w + 1) * (w + 1) + y * y <= R * R) ++w;
        cv_rect(cx - w, cy + y, 2 * w + 1, 1, well);
    }
    cv_rect(cx - R, cy, 2 * R + 1, 1, ux_mix(well, T_TEXT, 10));
    cv_rect(cx, cy - R, 1, 2 * R + 1, ux_mix(well, T_TEXT, 10));
    cv_rect(cx - 2, cy - 2, 5, 5, T_TEXT);         /* you */
    cv_rect(cx, cy - 5, 1, 3, T_TEXT);             /* (your nose: the front is up) */
    {   /* (only this track: where it is now, moving or not) */
        int p = me;
        float a = (u->sp_live ? (float)u->sp_az_now[p] : (float)s->sp[p].az * 5.0f) / 360.0f;
        float r = 10.0f + (float)(u->sp_live ? u->sp_d_now[p] : s->sp[p].dist) * 0.34f, rr = 10.0f + (float)s->sp[p].dist * 0.34f;
        float sn = 0.0f, cs = 1.0f;
        {   /* (sine and cosine of a turn, small series: the screen's) */
            float x = a * 6.2831853f;
            while (x > 3.1415927f) x -= 6.2831853f;
            while (x < -3.1415927f) x += 6.2831853f;
            float x2 = x * x;
            sn = x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
            cs = 1.0f - x2 / 2.0f * (1.0f - x2 / 12.0f * (1.0f - x2 / 30.0f * (1.0f - x2 / 56.0f)));
        }
        int32_t px = cx + (int32_t)(sn * r), py = cy - (int32_t)(cs * r), sz = p == me ? 7 : 5;
        uint16_t c = p == me ? sv_pcol(u, p) : ux_mix(well, sv_pcol(u, p), 55);
        if (s->sp[p].move && p == me) {            /* moving: its ring of places */
            for (int q = 0; q < 24; ++q) {
                float b = (float)q / 24.0f * 6.2831853f;
                float b2 = b > 3.1415927f ? b - 6.2831853f : b, bb = b2 * b2;
                float ss = b2 * (1.0f - bb / 6.0f * (1.0f - bb / 20.0f * (1.0f - bb / 42.0f))),
                      cc = 1.0f - bb / 2.0f * (1.0f - bb / 12.0f * (1.0f - bb / 30.0f));
                cv_rect(cx + (int32_t)(ss * rr), cy - (int32_t)(cc * rr), 1, 1, ux_mix(well, sv_pcol(u, p), 40));
            }
        }
        cv_rect(px - sz / 2, py - sz / 2, sz, sz, c);
    }
    static const char *const MV[4] = {"STILL", "ORBIT", "SWAY", "FLY-BY"};
    cv_text_on(134, 8, &AF_M, sv_pname(u, me), sv_pcol(u, me), T_SURF);
    sv_label(134, 32, MV[s->sp[me].move % 4], T_TEXT);
    sv_label(134, 50, "FRONT IS UP", T_MID);
    sv_label(134, 66, "ON SPEAKERS", T_MID);
    sv_label(134, 80, "AND HEADPHONES", T_MID);
}

static void sv_panel_layer(sa_ui *u)
{
    if (u->layer < 0) { sv_panel_drums(u); return; }
    if (sv_steps_on(u)) {
        sv_panel_steps(u);
        return;
    }
    int pg = sv_page_now(u);
    if (u->view == SV_V_DRUMS && pg == SVP_HOME) {
        sv_panel_drums(u);
        return;
    }
    if (pg == SVP_SPACE || pg == SVP_MOVE) {       /* (Overfall FM) SPACE: the whole panel from above */
        sv_panel_space(u);
        return;
    }
    if (pg == SVP_FEEL || pg == SVP_FEEL2) {       /* (Overfall FM) FEEL: the whole panel its sliders */
        sv_panel_feel(u);
        return;
    }
    if (pg == SVP_MINE) { sv_panel_mine(u); return; }
    if (pg >= SVP_PX0) { sv_panel_px(u, pg - SVP_PX0); return; }   /* (Overfall FM) SOUND EDIT: the whole panel */
    if (pg == SVP_DSTEPS || pg == SVP_DKIT) { sv_panel_dedit(u, pg); return; }   /* (Overfall FM) DRUM EDIT */
    if (pg == SVP_INSTR) { sv_panel_instr(u); return; }   /* (the whole panel: the list) */
    sv_layer_top(u, u->layer);
    switch (pg) {
    case SVP_HOME: sv_panel_synth_home(u); break;
    case SVP_TRACK: sv_panel_track(u); break;      /* (Overfall FM) its pattern; (0.9) its notes */
    case SVP_ARP: sv_panel_arp(u); break;
    case SVP_PUMP: sv_panel_pump(u); break;
    case SVP_EFFECT: sv_panel_effect(u); break;
    case SVP_GATE: sv_panel_gate(u); break;
    case SVP_LFO: sv_panel_lfo(u); break;
    case SVP_HAND: sv_panel_hand(u); break;
    default:                                       /* KIT */
        cv_free_text(10, 42, &AF_M, sa_kit_name(u->g->s.kit), T_THEME, T_SURF, 220);
        sv_label(10, 72, "TUNE TONE DECAY: THE WHOLE KIT", T_MID);
        sv_label(10, 88, "(EVERY DRUM PLAYS ON IT)", T_DIM);
        break;
    }
}

/* (0.8.44) ARC on the STYLE page: the INTRO (if on) and one cycle drawn as its energy, the groove full, the break low,
 * the build rising to the drop; where the groove is now (playing) a line through it, and the part and the bars to the
 * drop under it */
static float sv_arc_energy(int n, int len, float b)   /* 0..1 at bar b (from PLAY) */
{
    if (b < (float)n) return 0.2f + 0.8f * b / (float)n;
    float p = b - (float)n, q = (float)len / 4.0f;
    p -= (float)len * (float)(int)(p / (float)len);
    return p < 2.0f * q ? 1.0f : p < 3.0f * q ? 0.3f : 0.3f + 0.7f * (p - 3.0f * q) / q;
}
static void sv_arc_draw(sa_ui *u, int32_t x0, int32_t y0, int32_t w, int32_t h, int32_t ty)
{
    const sa_groove *g = u->g;
    int n = sa_intro_bars(g->s.intro), len = sa_arc_bars(g->s.arc), total = n + len;
    float now = -1.0f;
    if (g->playing && g->bar >= 0) {
        now = (float)g->bar + (float)g->tick / (float)(g->tpb > 0 ? g->tpb : SA_TPB);
        if (now >= (float)n) now = (float)n + (now - (float)n) - (float)len * (float)(int)((now - (float)n) / (float)len);
    }
    int32_t nx = now < 0.0f ? -1 : (int32_t)(now * (float)w / (float)total);
    for (int32_t x = 0; x < w; ++x) {
        float b = ((float)x + 0.5f) * (float)total / (float)w, p = b - (float)n;
        float q = (float)len / 4.0f;
        uint16_t col = b < (float)n ? T_MID : p < 2.0f * q ? T_THEME : p < 3.0f * q ? T_DIM : T_ACCENT;
        int32_t e = (int32_t)(sv_arc_energy(n, len, b) * (float)h + 0.5f);
        if (e < 2) e = 2;
        bool past = nx >= 0 && x <= nx;
        cv_rect(x0 + x, y0 + h - e, 1, e, ux_mix(T_SURF, col, past ? 55 : 28));
        cv_rect(x0 + x, y0 + h - e, 1, 2, col);
    }
    cv_rect(x0 + w - 2, y0 - 4, 2, h + 4, T_ACCENT);   /* the drop */
    if (n) cv_rect(x0 + n * w / total, y0, 1, h, T_RULE);   /* INTRO's end */
    if (nx >= 0) cv_rect(x0 + (nx < w - 1 ? nx : w - 1), y0 - 4, 1, h + 8, T_TEXT);
    char t[40], a[8];
    if (now < 0.0f) {                              /* stopped: what a cycle is */
        sv_cpy(t, "ARC ", sizeof t);
        sv_fmt_int(a, len);
        sv_cat(t, a, sizeof t);
        sv_cat(t, ": GROOVE, BREAK, BUILD, DROP", sizeof t);
    } else if (now < (float)n) {
        sv_cpy(t, "INTRO, THE ARC IN ", sizeof t);
        sv_fmt_int(a, n - (int)now);
        sv_cat(t, a, sizeof t);
    } else {
        int p = (int)(now - (float)n), q = len / 4;
        sv_cpy(t, p < 2 * q ? "GROOVE" : p < 3 * q ? "BREAK" : "BUILD", sizeof t);
        sv_cat(t, ", THE DROP IN ", sizeof t);
        sv_fmt_int(a, len - p);
        sv_cat(t, a, sizeof t);
    }
    sv_label(10, ty, t, T_MID);
}
static void sv_arc_graph(sa_ui *u) { sv_arc_draw(u, 10, 58, 220, 34, 100); }

/* (0.8.47) HOME's VIEW (HOME again on HOME): a scope for each layer (LEAD CHORD BASS, the drums together), and under
 * them what comes by itself: ARC drawn small; else the next 16 bars (the phrases, where PART turns) and a line on
 * what is under way (STYLE MIX, INTRO, a LIVE build, A/B and EVOLVE, the phrase) */
/* (Overfall FM) HOME's VIEW, full screen under the header, as Overfall's: a row per track in the groove (only those, the
 * rows shared out between them), each its colour, its EQ behind it (its bands now, falling back slowly, a cap on each)
 * and its scope over it; muted or silent, dim. The bars to come along the bottom. Eye candy: no knobs here, the GROOVE's
 * on HOME. Drawn as two halves of 240 x 108 (the canvas is smaller than the screen); a name stays off the seam */
#define SV_VIEW_Y SV_HEAD
#define SV_VIEW_H (240 - SV_HEAD)
#define SV_VIEW_HALF (SV_VIEW_H / 2)

/* the STYLE page: the style KNOB 1 picks, its tempo; INTRO and ARC */
static void sv_panel_style(sa_ui *u)
{
    const sa_settings *s = &u->g->s;
    int k = sv_clampi(u->style_pick, 0, SAS_NSTYLES - 1);
    char t[40], a[8];
    cv_free_text(10, 6, &AF_M, SAS_STYLE[k].name, T_THEME, T_SURF, 220);
    cv_free_text(10, 30, &AF_S, SAS_STYLE[k].say, T_TEXT, T_SURF, 220);
    sv_fmt_int(t, SAS_STYLE[k].bpm_lo);
    sv_cat(t, "-", sizeof t);
    sv_fmt_int(a, SAS_STYLE[k].bpm_hi);
    sv_cat(t, a, sizeof t);
    sv_cat(t, " BPM", sizeof t);
    sv_label(10, 46, t, T_MID);
    if (s->arc) { sv_arc_graph(u); return; }
    sv_label(10, 66, "SEQ: A FRESH GROOVE IN IT, ON THE 1", T_DIM);
    sv_label(10, 86, s->intro ? "INTRO: THE LAYERS COME IN FROM PLAY" : "INTRO OFF: ALL IN FROM PLAY", T_DIM);
    sv_label(10, 102, "ARC OFF: THE GROOVE AS IT IS", T_DIM);
}

void sv_song_default(sv_song *s)                   /* sets 1..4, 16 bars each */
{
    memset(s, 0, sizeof *s);
    for (int k = 0; k < 4; ++k) {
        s->set[k] = (uint8_t)(k + 1);
        s->bars[k] = 2;
    }
}
int sv_song_bars(int i) { static const uint8_t B[SV_SONG_BARS] = {4, 8, 16, 32, 64}; return B[sv_clampi(i, 0, SV_SONG_BARS - 1)]; }


/* LIVE: the build, in its order: the layers in lit, the next in the accent, the rest dim; before one, how it goes */
/* MASTER: what GLUE does to the whole mix */
static void sv_panel_master(sa_ui *u)
{
    sv_label(10, 8, "THE WHOLE MIX", T_MID);
    sv_label(10, 26, u->glue == SV_GLUE_OFF ? "GLUE OFF: AS IT IS" : u->glue == SV_GLUE_SOFT ? "LOUD AND SOFT A LITTLE CLOSER" : "LOUD AND SOFT CLOSER", T_TEXT);
}

static void sv_panel_live(sa_ui *u)
{
    const sa_groove *g = u->g;
    if (!g->build_n) {
        sv_label(10, 8, "A MIX BUILT BY HAND:", T_MID);
        sv_label(10, 26, "SEQ HERE SETS IT UP: THE START IN,", T_DIM);
        sv_label(10, 40, "THE REST WAITING. PLAY, THEN SEQ", T_DIM);
        sv_label(10, 54, "ON ANY PAGE: THE NEXT LAYER IN,", T_DIM);
        sv_label(10, 68, "ON THE 1 (OR BUILD: BY ITSELF)", T_DIM);
        return;
    }
    int next = sa_build_peek(g);
    for (int i = 0; i < g->build_n && i < 10; ++i) {
        int l = g->build_order[i];
        int32_t x = 10 + (i / 5) * 112, y = 6 + (i % 5) * 16;
        bool in = !((g->build_out >> l) & 1u);
        char t[4];
        sv_fmt_int(t, i + 1);
        cv_text_on(x, y, &AF_S, t, T_DIM, T_SURF);
        cv_text_on(x + 18, y, &AF_S, sa_build_name(g, l), l == next ? T_ACCENT : in ? T_THEME : T_DIM, T_SURF);
        if (in) cv_rrect(x + 92, y + 1, 7, 7, 3, T_THEME, T_SURF);
    }
    sv_label(10, 92, next < 0 ? "ALL IN" : "SEQ: THE NEXT IN, ON THE 1", next < 0 ? T_THEME : T_DIM);
}

/* CHAIN (Sardine's SONG): the eight steps, two columns; the one picked lit, the one playing in the accent */
static void sv_panel_song(sa_ui *u)
{
    for (int k = 0; k < SV_STEPS; ++k) {
        int32_t x = 6 + (k / 4) * 116, y = 6 + (k % 4) * 20;
        bool sel = k == u->song_pick, play = k == u->song_step && u->song.on;
        uint16_t bg = sel ? ux_mix(T_SURF, T_THEME, 18) : T_SURF;
        if (sel) cv_rrect(x - 2, y - 2, 112, 18, 2, bg, T_SURF);
        char t[16], a[8];
        sv_fmt_int(t, k + 1);
        cv_text_on(x + 2, y + 2, &AF_S, t, T_DIM, bg);
        int st = u->song.set[k];
        if (st) {
            sv_cpy(t, "PAT ", sizeof t);
            t[4] = (char)('0' + st);
            t[5] = 0;
            bool used = u->sets[st - 1].used || u->sets[st - 1].wait;
            cv_text_on(x + 18, y + 2, &AF_S, used ? t : "EMPTY", play ? T_ACCENT : used ? T_TEXT : T_DIM, bg);
            sv_fmt_int(a, sv_song_bars(u->song.bars[k]));
            cv_text_on(x + 78, y + 2, &AF_S, a, play ? T_ACCENT : T_MID, bg);
        } else {
            cv_text_on(x + 18, y + 2, &AF_S, "END", T_DIM, bg);
        }
    }
    sv_label(10, 92, u->song.on ? "PLAY: THE STEPS IN TURN, ROUND" : "CHAIN ON: THE PATTERNS IN TURN", T_DIM);
    sv_label(10, 108, "EMPTY AND END ONES ARE PASSED", T_DIM);
}

static void sv_panel_mixer(sa_ui *u)
{
    if (u->mixmute == 6) { sv_panel_master(u); return; }
    if (u->mixmute == 5) { sv_panel_song(u); return; }
    if (u->mixmute == 4) { sv_panel_live(u); return; }
    if (u->mixmute == 3) { sv_panel_style(u); return; }
    sa_ui *uu = u;
    const sa_groove *g = u->g;
    const sa_settings *s = &g->s;
    uint8_t tk[SA_TRACKS];
    int now = sv_now(g), n = sv_mix_tracks(g, tk), sel = sv_mix_part(uu);
    if (!n) { cv_free_text(80, 44, &AF_M, "NO TRACKS", T_DIM, T_SURF, 120); return; }
    /* (Overfall FM) as Overfall's MIXER: a track a column, the tracks in the groove, HOME's order; the one picked framed (PRESETS) */
    int32_t x0 = 6, wall = 228, top = 4, h = 88;
    for (int j = 0; j < n; ++j) {
        int p = SV_TK_PART[tk[j]];
        int32_t x = x0 + j * wall / n, w = (j + 1) * wall / n - j * wall / n;
        bool m = sv_ch_mute(s, p) || (g->solo && !((g->solo >> p) & 1u)), so = (g->solo >> p) & 1u, pk = p == sel;
        int v = *sv_ch_level((sa_settings *)s, p);
        bool hit = false;
        if (now >= 0 && p != SA_PART_DRUMS) hit = (g->hits[sa_part_layer(p)] >> now) & 1u;
        for (int l = SA_L_DRUM0; p == SA_PART_DRUMS && now >= 0 && l < SA_L_DRUM0 + SA_DROWS; ++l) hit |= (g->hits[l] >> now) & 1u;
        if (pk) cv_rrect(x, top, w - 2, h, 3, ux_mix(T_SURF, T_TEXT, 10), T_SURF);
        cv_free_text(x + 3, top + 2, &AF_S, so ? "SOLO" : m ? "MUTE" : sv_pshort(u, p, w - 5), so || m ? T_ACCENT : pk ? T_TEXT : T_MID,
                     pk ? ux_mix(T_SURF, T_TEXT, 10) : T_SURF, w - 5);
        int32_t bx = x + w / 2 - 4, by = top + 16, bh = h - 30, f = v * bh / 100;   /* the level, upright; 80: as it is */
        cv_rect(bx, by, 6, bh, sv_well());
        cv_rect(bx, by + bh - (f > 0 ? f : 1), 6, f > 0 ? f : 1, m ? T_DIM : p == SA_PART_DRUMS ? T_THEME : T_ACCENT);
        cv_rect(bx - 2, by + bh - 80 * bh / 100, 10, 1, T_MID);
        cv_rrect(x + w / 2 - 4, top + h - 11, 8, 8, 4, hit && !m ? T_TEXT : sv_well(), pk ? ux_mix(T_SURF, T_TEXT, 10) : T_SURF);
    }
    sv_scope(u, 8, 102, 224, 14, T_THEME);         /* the whole mix */
}


/* (Overfall FM) NEW SONG: what STEP BY STEP writes, or what COMPOSE starts */
static void sv_panel_wiz(sa_ui *u)
{
    int k = sv_clampi(u->wz_style, 0, SAS_NSTYLES - 1);
    char t[40], a[8];
    /* the steps, as Overfall's tabs: the one here lit, the ones done in the text colour */
    for (int st = 0, x = 4; st < SV_WZ_N; ++st) {   /* (KEY+TEMPO: closer together) */
        if (!sv_wz_ok(u, st)) continue;
        uint16_t c = st == u->wz_step ? T_ACCENT : st < u->wz_step ? T_TEXT : T_DIM;
        cv_text_on(x, 4, &AF_S, SV_WZ_NAME[st], c, T_SURF);
        x += (int)text_w(&AF_S, SV_WZ_NAME[st]) + 3;
    }
    cv_rect(10, 20, 220, 1, T_LINE);
    switch (u->wz_step) {
    case SV_WZ_STYLE:
        cv_free_text(10, 28, &AF_M, SAS_STYLE[k].name, T_THEME, T_SURF, 220);
        cv_free_text(10, 52, &AF_S, SAS_STYLE[k].say, T_MID, T_SURF, 220);
        sv_label(10, 70, "EVERY STEP STARTS FILLED IN", T_TEXT);
        sv_label(10, 86, "FROM THE STYLE. PRESETS: NEXT", T_TEXT);
        break;
    case SV_WZ_TEMPO:
        sv_cpy(t, sa_note_name(u->wz_key), sizeof t);
        sv_cat(t, " ", sizeof t);
        sv_cat(t, sa_scale_name(u->wz_scale), sizeof t);
        cv_text_on(10, 28, &AF_M, t, T_THEME, T_SURF);
        sv_fmt_int(a, u->wz_bpm);
        sv_cpy(t, a, sizeof t);
        sv_cat(t, " BPM, ", sizeof t);
        sv_cat(t, sa_meter_name(u->wz_meter), sizeof t);
        sv_label(10, 54, t, T_TEXT);
        sv_fmt_int(a, SAS_STYLE[k].bpm_lo);
        sv_cpy(t, "THE STYLE PLAYS ", sizeof t);
        sv_cat(t, a, sizeof t);
        sv_fmt_int(a, SAS_STYLE[k].bpm_hi);
        sv_cat(t, "-", sizeof t);
        sv_cat(t, a, sizeof t);
        sv_label(10, 76, t, T_MID);
        break;
    case SV_WZ_TRACKS: {
        static const char *const L[4] = {"BASS", "CHORDS", "LEAD", "DRUMS"};
        for (int i = 0; i < 4; ++i) {
            int32_t y = 28 + i * 18;
            sv_label(10, y, L[i], T_MID);
            cv_free_text(80, y, &AF_S, i < 3 ? sas_of(u->wz_snd[i])->name : sa_kit_name(u->wz_kit), T_TEXT, T_SURF, 150);
        }
        sv_label(10, 104, "THE COMPOSER MAY ADD MORE TRACKS", T_MID);   /* (an ARP, now and then) */
        break; }
    case SV_WZ_CHORDS:
        sa_prog_name(u->wz_prog, t, sizeof t);
        cv_text_on(10, 28, &AF_M, t, T_THEME, T_SURF);
        sv_label(10, 54, "THE VERSES PLAY THESE, THE", T_TEXT);
        sv_label(10, 70, "CHORUS ITS OWN. KNOB 1: OTHERS", T_TEXT);
        break;
    default:
        if (u->wz_mode) {
            sv_label(10, 30, "A GROOVE, EVERY TRACK WRITTEN,", T_TEXT);
            sv_label(10, 46, "THAT GROWS FROM AN INTRO AND", T_TEXT);
            sv_label(10, 62, "KEEPS EVOLVING AS IT PLAYS.", T_TEXT);
            sv_label(10, 78, "KNOB 1: A SONG INSTEAD", T_DIM);
        } else {
            sv_label(10, 30, "PATTERNS 1-5: INTRO VERSE CHORUS", T_TEXT);
            sv_label(10, 46, "BREAK OUTRO; THE CHAIN FROM THE", T_TEXT);
            sv_label(10, 62, "INTRO TO THE OUTRO. 6-8 STAY.", T_TEXT);
            sv_label(10, 78, "KNOB 1: ONE GROOVE INSTEAD", T_DIM);
        }
        break;
    }
}

static void sv_goto(sa_ui *u, int page);
static void sv_view(sa_ui *u, int v);
/* (Overfall FM) the start page: what the session starts as */
static const char *const SV_START_NAME[SV_STARTS] = {"CONTINUE LAST GROOVE", "NEW EMPTY GROOVE", "COMPOSE A GROOVE",
                                                     "LOAD A GROOVE"};   /* (COMPOSE: a groove or a song, on its DONE) */
/* (Overfall FM) STEP BY STEP, as Overfall's: STYLE, TEMPO (key, scale, tempo, time), TRACKS (the sounds and the kit),
 * CHORDS, DONE; every step filled in from the style (a style picked: its tempo, scale, kit and first sounds), COMPOSE's
 * as STEP BY STEP's. PRESETS steps through them, SEQ writes it from any step */
static int sv_wz_ok(const sa_ui *u, int st) { (void)u; return st >= 0 && st < SV_WZ_N; }
static void sv_wiz_style(sa_ui *u)                 /* a style picked: what it brings */
{
    const sas_style *y = &SAS_STYLE[sv_clampi(u->wz_style, 0, SAS_NSTYLES - 1)];
    u->wz_bpm = (y->bpm_lo + y->bpm_hi) / 2;
    if (!y->bass[0]) return;                       /* (SURPRISE ME: the rest as it is) */
    u->wz_scale = y->scale;
    u->wz_kit = y->kit[0];
    const char *const *n[3] = {y->bass, y->chord, y->lead};
    for (int i = 0; i < 3; ++i) {
        int k = sas_find(n[i][0]);
        if (k >= 0) u->wz_snd[i] = k;
    }
}
static void sv_wiz_open(sa_ui *u, int mode)
{
    const sa_settings *s = &u->g->s;
    u->wz_mode = mode;
    u->wz_step = SV_WZ_STYLE;
    u->wz_style = s->style;
    u->wz_ds = u->wz_bs = 0;
    u->wz_key = s->harm.key;
    u->wz_scale = s->harm.scale;
    u->wz_bpm = s->bpm;
    u->wz_meter = s->meter;
    u->wz_kit = s->kit;
    u->wz_prog = s->harm.prog ? s->harm.prog : 5;  /* (OFF: I V VI IV, not one chord all along unseen) */
    u->wz_snd[0] = s->code[SA_L_BASS].sound;
    u->wz_snd[1] = s->code[SA_L_CHORD].sound;
    u->wz_snd[2] = s->code[SA_L_LEAD].sound;
    sv_goto(u, SV_PG_WIZ);
}
/* a TRACKS sound turned: BASS through the basses, CHORDS the keys and pads, LEAD the leads, keys and pads */
static void sv_wz_snd_turn(sa_ui *u, int i, int d)
{
    int cur = u->wz_snd[i], step = d > 0 ? 1 : -1;
    for (int n = d > 0 ? d : -d; n > 0; --n) {
        int k = cur;
        for (int tries = 0; tries < SAS_NSOUNDS; ++tries) {
            k = (k + step + SAS_NSOUNDS) % SAS_NSOUNDS;
            if (!sas_hidden(k) && sas_fits(i == 0 ? SA_L_BASS : i == 1 ? SA_L_CHORD : SA_L_LEAD, k)) break;   /* (the track's own: sas_fits) */
        }
        cur = k;
    }
    u->wz_snd[i] = cur;
}
static void sv_start_go(sa_ui *u)
{
    switch (sv_clampi(u->start_pick, 0, SV_STARTS - 1)) {
    case 0:                                        /* CONTINUE LAST GROOVE: the one going (HOME held), else LAST's */
        if (!u->started) {
            if (!u->sets[SV_LAST].used) { sv_msg(u, "NO LAST GROOVE"); return; }
            u->req_act = SV_SA_LOAD;
            u->req_slot = SV_LAST;
            u->resume_chain = 1;
        }
        u->started = true;
        sv_view(u, SV_V_HOME);
        break;
    case 1:                                        /* every track empty, in the groove's style, key, tempo, time */
        u->wz_mode = 1;
        u->wz_style = 0;                           /* (the most standard: HOUSE, C MAJOR, I V VI IV, 120 BPM, 4/4) */
        u->wz_ds = u->wz_bs = 0;
        u->wz_key = 0;
        u->wz_bpm = 120;
        u->wz_meter = SA_MT_44;
        u->wz_scale = SA_SC_MAJOR;
        u->wz_prog = 5;                            /* (I V VI IV in MAJOR) */
        u->req_act = SV_SA_EMPTY;                  /* (every track empty) */
        u->req_slot = 0;
        u->started = true;
        sv_view(u, SV_V_HOME);
        break;
    case 2: u->started = true; sv_wiz_open(u, 1); break;   /* COMPOSE A GROOVE (DONE: A GROOVE or A SONG) */
    case 3:                                        /* (Overfall FM) LOAD A GROOVE: MENU > SESSIONS, LOAD */
        sv_goto(u, SV_PG_MENU);
        u->menu2 = u->menu3 = u->menu4 = true;
        u->menu5 = u->menu6 = false;
        u->ss_start = true;
        u->ss_act = 0;
        u->ss_slot = -1;                           /* (THE DEMO, first, as Overfall's; else the first session kept) */
        for (int k = 0; k < SV_SESS; ++k) if (u->sess[k].used) { u->ss_slot = k; break; }
        u->force = true;
        break;
    default: break;
    }
}

/* the start page: the ways in, the one picked lit */
static void sv_panel_start(sa_ui *u)
{
    int k = sv_clampi(u->start_pick, 0, SV_STARTS - 1);
    for (int i = 0; i < SV_STARTS; ++i) {
        int32_t y = 6 + i * 20;
        bool lit = i == k;
        if (lit) cv_rrect(6, y - 2, 228, 18, 3, ux_mix(T_SURF, T_TEXT, 10), T_SURF);
        cv_rect(10, y + 1, 3, 12, lit ? T_ACCENT : T_DIM);
        cv_free_text(20, y, &AF_M, SV_START_NAME[i], lit ? T_TEXT : T_MID, lit ? ux_mix(T_SURF, T_TEXT, 10) : T_SURF, 210);
    }
    sv_label(10, 106, "PRESETS OR KNOB 1 PICKS, SEQ STARTS", T_DIM);
}

static void sv_draw_panel(sa_ui *u)
{
    sv_panel_begin();
    switch (u->page) {
    case SV_PG_MAIN: sv_panel_home(u); break;
    case SV_PG_LAYER: sv_panel_layer(u); break;
    case SV_PG_KEY: sv_panel_key(u); break;
    case SV_PG_SETS: sv_panel_sets(u); break;
    case SV_PG_WIZ: sv_panel_wiz(u); break;
    case SV_PG_START: sv_panel_start(u); break;
    case SV_PG_MIXER: sv_panel_mixer(u); break;
    case SV_PG_EDIT: sv_panel_steps(u); break;
    default: sv_panel_menu(u); break;
    }
    uint32_t sig = sv_hashb(2166136261u, cv_px, cv_w * cv_h * 2u);   /* (the same as on the screen: not sent again) */
    if (!u->force && sig == u->sig_panel)
        return;
    u->sig_panel = sig;
    cv_blit(0, SV_PANEL_Y);
}

static void sv_background(void)
{
    void (*hook)(uint32_t, uint32_t, uint32_t) = cv_pre_blit;
    cv_pre_blit = 0;                               /* (one canvas blitted six times: a message drawn into it where it
                                                    * crosses the message would go along to the strips below, a line of
                                                    * its colour left in the rows only the background covers) */
    cv_begin(240, 40, T_BG);
    for (int y = 0; y < 240; y += 40)
        cv_blit(0, (uint32_t)y);
    cv_pre_blit = hook;
    if (ux.style == ST_LINE) {
        cv_begin(240, 1, T_RULE);
        cv_blit(0, SV_HEAD + 1);
        cv_blit(0, SV_CARD_Y + SV_CARD_H + 1);
        cv_blit(0, SV_FOOT_Y - 3);
        cv_begin(1, SV_CARD_H, T_RULE);
        for (int c = 1; c < 4; ++c)
            cv_blit((uint32_t)(SV_CARD_X(c) - 2), SV_CARD_Y);
    }
}

static void sv_draw_toast(sa_ui *u);
void sv_draw(sa_ui *u)
{
    if (u->page == SV_PG_LAYER && u->view == SV_V_DRUMS && !u->sedit) sv_drum_sync(u);   /* (DRUM EDIT: its own pick) */
    {   /* (a layout of its own in or out: HOME's tall panel, VIEW's full screen; the background, all of it again) */
        uint8_t lay = sv_home_plain(u) ? 1 : u->page == SV_PG_MAIN && u->home2 == 3 ? 2 : 0;
        if (lay != u->home_was) {
            u->home_was = lay;
            u->bg_gen = 0;
        }
    }
    if (u->bg_gen != ux.gen * 2u + ux.style + 1u) {   /* the background only for a new look: a page change draws its
                                                      * parts over what was there, no blank in between */
        sv_background();
        u->bg_gen = ux.gen * 2u + ux.style + 1u;
        u->force = true;
    }
    sv_draw_head(u);
    if (sv_home_plain(u)) {                        /* (Overfall FM) HOME: no cards, the tracks the room */
        sv_draw_home_tall(u);
        sv_draw_foot(u);
        sv_draw_toast(u);
        u->force = false;
        u->frame++;
        return;
    }

    sv_card c[4];
    sv_cards_of(u, c);
    for (int i = 0; i < 4; ++i)
        sv_draw_card(u, i, &c[i]);
    sv_draw_panel(u);
    sv_draw_foot(u);
    sv_draw_toast(u);
    u->force = false;
    u->frame++;
}

void sv_draw_all(sa_ui *u)
{
    u->force = true;
    sv_draw(u);
}

int sv_page_button(const sa_ui *u)
{
    switch (u->page) {
    case SV_PG_MAIN: return SV_B_HOME;
    case SV_PG_KEY: return SV_B_SCL;
    case SV_PG_SETS: return SV_B_SAVE;
    case SV_PG_MENU: return u->menu4 && !u->ss_start ? SV_B_SAVE : -1;
    case SV_PG_MIXER: return SV_B_GLO;
    case SV_PG_EDIT: return SV_B_EDIT;
    case SV_PG_LAYER: return u->fx > 0 ? SV_B_FX : -1;
    default: return -1;
    }
}

/* ---- input ------------------------------------------------------------------------------------------------------ */
/* (Overfall FM, as Overfall's toast) a message on the screen, over the page, MENU > SYSTEM > MESSAGES its time */
static const uint16_t SV_MSG_S[5] = {1000, 1500, 2000, 3000, 5000};
static void sv_msg(sa_ui *u, const char *m)
{
    sv_cpy(u->msg, m, sizeof u->msg);
    u->msg_ms = SV_MSG_S[u->msg_s < 5 ? u->msg_s : 1];
}
#define SV_TOAST_Y 110
static sa_ui *sv_toast_u;                       /* (the one whose message goes over every blit) */
static int32_t sv_toast_w(const sa_ui *u)
{
    int32_t w = text_w(&AF_S, u->msg) + 20;
    return w > 232 ? 232 : w;
}
static void sv_toast_paint(const sa_ui *u, int32_t x, int32_t y, int32_t w)
{
    cv_rrect(x, y, w, 22, 5, T_ACCENT, T_BG);
    cv_text_in(x, y + CAP_IN(S, 22), w, &AF_S, u->msg, T_INK, T_ACCENT);
}
/* (cv_pre_blit) a page's part blitted where the message is: the message drawn into it first, so the screen never
 * shows the part without it (it flickered: the part, then the message over it) */
static void sv_toast_over(uint32_t x, uint32_t y, uint32_t r0)
{
    const sa_ui *u = sv_toast_u;
    if (!u || u->msg_ms <= 0 || !u->msg[0]) return;
    int32_t w = sv_toast_w(u), tx = 120 - w / 2;
    if ((int32_t)x >= tx + w || (int32_t)(x + cv_w) <= tx || (int32_t)(y + cv_h) <= SV_TOAST_Y ||
        (int32_t)(y + r0) >= SV_TOAST_Y + 22)
        return;
    int32_t oy = cv_oy;
    int16_t c0 = cv_cy0, c1 = cv_cy1;
    cv_oy = 0, cv_cy0 = 0, cv_cy1 = (int16_t)cv_h;
    sv_toast_paint(u, tx - (int32_t)x, SV_TOAST_Y - (int32_t)y, w);
    cv_oy = oy, cv_cy0 = c0, cv_cy1 = c1;
}
static void sv_draw_toast(sa_ui *u)             /* (the screen's middle, last: over whatever the page draws) */
{
    sv_toast_u = u;
    cv_pre_blit = GFX_HOOKS ? 0 : sv_toast_over;   /* (the host's lint: a part's text out of its canvas; not there) */
    if (u->msg_ms <= 0 || !u->msg[0]) return;
    int32_t w = sv_toast_w(u);
    cv_begin((uint32_t)w, 22, T_BG);
    sv_toast_paint(u, 0, 0, w);
    cv_pre_blit = 0;                            /* (its own blit: drawn already) */
    cv_blit((uint32_t)(120 - w / 2), SV_TOAST_Y);
    cv_pre_blit = GFX_HOOKS ? 0 : sv_toast_over;
}

static void sv_goto(sa_ui *u, int page)
{
    if (page != u->page) {
        u->page = page;
        u->force = true;
    }
}
/* a layer (or HOME), on its home page, step recording off */
static void sv_view(sa_ui *u, int v)
{
    v = sv_clampi(v, 0, SV_VIEWS - 1);
    u->view = v;
    u->fx = 0;
    u->sedit = false;
    u->mine_sv = 0;
    u->rec = false;
    u->force = true;
    u->home2 = 0;
    if (v == SV_V_HOME) {
        u->page = SV_PG_MAIN;
        u->layer = -1;
        return;
    }
    u->page = SV_PG_LAYER;
    if (v == SV_V_DRUMS) sv_drum_sync(u);
    else u->layer = sv_slot_of_view(v);
}

/* (Overfall FM) EDIT: a page a track, the drums a page each drum of the kit; PRESETS turns through them in the tracks'
 * order (at either end: nothing) */
static void sv_edit_open(sa_ui *u)
{
    u->page = SV_PG_EDIT;
    u->rec = false;
    u->scur = 0;
    u->fill = 0;
    u->fill_orig = u->g->ed[u->layer];             /* (CURR: the pattern as it is now) */
    u->force = true;
}
static void sv_edit_walk(sa_ui *u, int d)
{
    int r[SV_ROWS], n = sv_rows(u, r), pv[SV_ROWS * SA_DROWS], pr[SV_ROWS * SA_DROWS], np = 0, at = 0;
    for (int i = 1; i < n; ++i) {
        if (r[i] != SV_V_DRUMS) pv[np] = r[i], pr[np++] = -1;   /* (Overfall FM) the drums: DRUM EDIT, EDIT on DRUMS */
    }
    for (int i = 0; i < np; ++i)
        if (pv[i] == u->view && (pv[i] != SV_V_DRUMS || pr[i] == u->drow)) at = i;
    int to = sv_clampi(at + d, 0, np - 1);
    if (!np || to == at) return;
    if (pv[to] == SV_V_DRUMS) u->drow = pr[to];
    sv_view(u, pv[to]);
    u->hsel = sv_ord_of(u, pv[to]);
    if (u->layer >= 0) sv_edit_open(u);
}

static void sv_apply_style(sa_ui *u)
{
    ux.style = (uint8_t)(u->g->s.look ? ST_LINE : ST_FLAT);
    palette_set((uint32_t)u->g->s.palette % NPALETTES);
    u->force = true;
}

void sv_init(sa_ui *u, sa_groove *g)
{
    memset(u, 0, sizeof *u);
    u->msg_s = 1;                                  /* (MESSAGES: 1.5 s, as Overfall's) */
    u->glue = SV_GLUE_SOFT;
    u->g = g;
    sv_roles_s = &g->s;
    u->page = SV_PG_START;                         /* (Overfall FM) power-on: the start page, as Overfall's */
    u->layer = -1;
    u->dhold = -1;                                 /* (DRUM EDIT: no step held) */
    u->bn_step = -1;                               /* (DIAG's BENCH: none) */
    u->ml_sel = -1;
    u->hot = -1;
    u->batt = 3;
    u->pv_layer = -1;
    u->req_act = -1;
    u->song_step = -1;
    u->live_start = SA_START_KICK;
    u->midi_ch[0] = 1, u->midi_ch[1] = 2, u->midi_ch[2] = 3, u->midi_ch[3] = 10, u->midi_ch[4] = 4, u->midi_ch[5] = 5;
    sv_song_default(&u->song);
    for (int k = 0; k < 27; ++k)
        u->key_sent[k] = -1, u->key_home[k] = -1;
    memset(u->main_code, 0xFF, sizeof u->main_code);
    sv_apply_style(u);
}

/* EDIT's FILLs: ready steps the pattern becomes (in the copy, waits for SEQ). A drum: hits over the bar as it was
 * (OR: its own kept) or in place of it; a line: notes on scale degrees (7: the octave up); CHORD: the chord's steps */
typedef struct { const char *name; uint16_t mask; uint8_t keep; } sv_dfill;
static const sv_dfill SV_DFILL[] = {
    {"ROLL", 0xF000, 1},                  /* the last beat in sixteenths */
    {"BUILD", 0xF511, 0},                 /* 1 5 9 11 13 14 15 16: closing in */
    {"SNARE", 0xE110, 0},                 /* 5 9 13 14 15 16 */
    {"BREAK", 0x00FF, 2},                 /* the first half only */
    {"STUTTER", 0x0F00, 1},               /* the third beat in sixteenths */
    {"GALLOP", 0xDDDD, 0},                /* 1 3 4 per beat */
    {"FLAM", 0x8000, 1},                  /* one more on the last sixteenth */
    {"DOUBLE", 0xFFFF, 3},                /* every hit twice: on the next sixteenth too */
};
#define SV_NDFILL ((int)(sizeof SV_DFILL / sizeof SV_DFILL[0]))
typedef struct { const char *name; uint8_t n; struct { uint8_t st, len; int8_t deg; } s[16]; } sv_mfill;
static const sv_mfill SV_MFILL[] = {
    {"ROOT 8THS", 8, {{0, 2, 0}, {2, 2, 0}, {4, 2, 0}, {6, 2, 0}, {8, 2, 0}, {10, 2, 0}, {12, 2, 0}, {14, 2, 0}}},
    {"ARP UP", 8, {{0, 2, 0}, {2, 2, 2}, {4, 2, 4}, {6, 2, 7}, {8, 2, 0}, {10, 2, 2}, {12, 2, 4}, {14, 2, 7}}},
    {"ARP DOWN", 8, {{0, 2, 7}, {2, 2, 4}, {4, 2, 2}, {6, 2, 0}, {8, 2, 7}, {10, 2, 4}, {12, 2, 2}, {14, 2, 0}}},
    {"OCTAVES", 8, {{0, 2, 0}, {2, 2, 7}, {4, 2, 0}, {6, 2, 7}, {8, 2, 0}, {10, 2, 7}, {12, 2, 0}, {14, 2, 7}}},
    {"WALK", 4, {{0, 4, 0}, {4, 4, 1}, {8, 4, 2}, {12, 4, 4}}},
    {"RIFF", 6, {{0, 2, 0}, {3, 1, 0}, {6, 2, 2}, {8, 2, 4}, {11, 1, 3}, {14, 2, 2}}},
    {"CALL", 4, {{0, 3, 4}, {4, 2, 2}, {6, 2, 0}, {12, 3, 1}}},
    {"PULSE 16", 16, {{0, 1, 0}, {1, 1, 0}, {2, 1, 0}, {3, 1, 0}, {4, 1, 0}, {5, 1, 0}, {6, 1, 0}, {7, 1, 0},
                     {8, 1, 0}, {9, 1, 0}, {10, 1, 0}, {11, 1, 0}, {12, 1, 0}, {13, 1, 0}, {14, 1, 0}, {15, 1, 0}}},
};
#define SV_NMFILL ((int)(sizeof SV_MFILL / sizeof SV_MFILL[0]))
typedef struct { const char *name; uint16_t mask; uint8_t len; } sv_cfill;
static const sv_cfill SV_CFILL[] = {
    {"STABS", 0x0408, 2}, {"OFFBEATS", 0x4444, 2}, {"PUSH", 0x4001, 3}, {"PULSE", 0x1111, 2}, {"8THS", 0x5555, 1},
    {"16THS", 0xFFFF, 1}, {"DOTTED", 0x1249, 2}, {"HOLD", 0x0001, 16},
};
#define SV_NCFILL ((int)(sizeof SV_CFILL / sizeof SV_CFILL[0]))
static int sv_fills(const sa_ui *u) { return 1 + (u->view == SV_V_DRUMS ? SV_NDFILL : u->view == SV_V_CHORD ? SV_NCFILL : SV_NMFILL); }
static const char *sv_fill_name(const sa_ui *u, int f)
{
    if (f <= 0) return "CURR";
    return u->view == SV_V_DRUMS ? SV_DFILL[(f - 1) % SV_NDFILL].name : u->view == SV_V_CHORD ? SV_CFILL[(f - 1) % SV_NCFILL].name
                                                                    : SV_MFILL[(f - 1) % SV_NMFILL].name;
}
static void sv_fill_apply(sa_ui *u)
{
    sa_groove *g = u->g;
    int l = u->layer;
    sa_code *e = &g->ed[l];
    *e = u->fill_orig;                             /* (CURR: as it was) */
    if (u->fill <= 0) return;
    sa_code o = u->fill_orig;
    sa_own_make(g, &o);                            /* (its steps as they were) */
    if (u->view == SV_V_DRUMS) {
        const sv_dfill *f = &SV_DFILL[(u->fill - 1) % SV_NDFILL];
        uint16_t h = o.hits;
        if (f->keep == 1) h |= f->mask;
        else if (f->keep == 2) h &= f->mask;
        else if (f->keep == 3) h |= (uint16_t)(h << 1);
        else h = f->mask;
        o.hits = h;
        o.acc &= h;
    } else if (u->view == SV_V_CHORD) {
        const sv_cfill *f = &SV_CFILL[(u->fill - 1) % SV_NCFILL];
        for (int k = 0; k < 16; ++k) { o.sn[k] = SA_NO_NOTE; o.sl[k] = f->len; }
        o.chord = f->mask;
        o.acc = 0;
    } else {
        const sv_mfill *f = &SV_MFILL[(u->fill - 1) % SV_NMFILL];
        int base = 12 * ((u->view == SV_V_BASS ? 2 : 5) + 1);   /* (above the key's C: bass in 2, lead in 5) */
        for (int k = 0; k < 16; ++k) { o.sn[k] = SA_NO_NOTE; o.sl[k] = 1; }
        o.chord = o.acc = 0;
        for (int i = 0; i < f->n; ++i) {
            o.sn[f->s[i].st] = (int8_t)(base + sa_degree(&g->ed_harm, f->s[i].deg));
            o.sl[f->s[i].st] = f->s[i].len;
        }
    }
    o.own = 1;
    *e = o;
}

/* (Overfall FM) TRACKS' pick: d steps through the tracks not in the groove (all in: as it is) */
static void sv_tk_next(sa_ui *u, int d)          /* (ADD TRACK) the next row that can go in */
{
    int a = sv_clampi(u->tk_pick, 0, SV_ADDS - 1), step = d < 0 ? -1 : 1;
    if (sv_add_slot(u, a) >= 0 && !d) return;
    for (int n = d ? (d < 0 ? -d : d) : 1; n > 0; --n) {
        int k = a;
        for (int j = 1; j <= SV_ADDS; ++j) {
            int c = ((a + step * j) % SV_ADDS + SV_ADDS) % SV_ADDS;
            if (sv_add_slot(u, c) >= 0) { k = c; break; }
        }
        a = k;
    }
    u->tk_pick = a;
    u->force = true;
}
/* (Overfall FM) ENV: the GROOVE's ADD TRACK page (every track in: said) */
static void sv_add_open(sa_ui *u)
{
    if (sv_add_slot(u, 0) < 0 && sv_add_slot(u, 1) < 0) { sv_msg(u, "EVERY TRACK IS IN"); return; }
    sv_view(u, SV_V_HOME);
    u->hsel = 0;
    u->home2 = 4;
    sv_tk_next(u, 0);
    u->force = true;
}
/* (Overfall FM, as Overfall's) track t takes ROLE r: a sound for it (the style's of that kind, else the role's own) */
static void sv_role_put(sa_ui *u, int t, int r)
{
    sa_groove *g = u->g;
    sa_settings *s = &g->s;
    int p = SV_TK_PART[t], l = sa_track_layer(t);
    const sas_style *y = &SAS_STYLE[s->style % SAS_NSTYLES];
    const char *nm = r == SA_RO_BASS ? y->bass[0] : r == SA_RO_CHORDS ? y->chord[0] : r == SA_RO_PAD || r == SA_RO_ARP ? y->chord[1] :
                     r == SA_RO_LEAD ? y->lead[0] : r == SA_RO_PLUCK ? y->lead[1] : 0;
    int k = nm ? sas_find(nm) : -1;
    if (k < 0 || !sas_fits_r(p, r, k)) k = sas_default_r(p, r);
    for (int n = 0; n < SAS_NSOUNDS; ++n) {         /* (another track of this ROLE has it: the next one that fits) */
        bool used = false;
        for (int o = 0; o < SA_TRACKS; ++o)
            if (o != t && o != SA_TK_DRUMS && sa_track_in(g, o) && g->s.code[sa_track_layer(o)].sound == k) used = true;
        if (!used) break;
        int guard = SAS_NSOUNDS;
        do k = (k + 1) % SAS_NSOUNDS; while ((sas_hidden(k) || !sas_fits_r(p, r, k)) && --guard > 0);
    }
    SV_LOCK();
    sa_role_set(s, p, r);
    s->code[l].sound = g->ed[l].sound = (uint16_t)k;
    s->code[l].amode = g->ed[l].amode = SA_AR_OFF;   /* (ARP: the composer sets it) */
    s->pl[p].depth = (uint8_t)sas_pump_of(k);
    s->pl[p].on = 1;
    SV_UNLOCK();
    u->instr_chg |= (uint16_t)(1u << l);
}
/* (Overfall FM) a new take's seed: random (a running number stirred by the time it is asked at) */
static uint32_t sv_rand(sa_ui *u)
{
    uint32_t x = u->rng ^ (u->frame * 2654435761u) ^ ((uint32_t)u->g->tick_n << 7) ^ 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return u->rng = x ? x : 1u;
}

/* (Overfall FM) a track in (written by the composer, from the next bar) or out (at once) */
static void sv_track_inout(sa_ui *u, int t, bool in)
{
    sa_groove *g = u->g;
    char m[32];
    if (sa_track_in(g, t) == in) return;
    u->take[1 + t] = sv_rand(u);
    SV_LOCK();
    if (in) {
        sa_track_add(g, t, u->take[1 + t]);
        int l = sa_track_layer(t);                 /* (a synth track: a sound it takes) */
        if (sa_syn_layer(l) && !sas_fits_r(g->s.code[l].part, sa_role(&g->s, g->s.code[l].part), g->s.code[l].sound))
            g->s.code[l].sound = g->ed[l].sound = (uint16_t)sas_default_r(g->s.code[l].part, sa_role(&g->s, g->s.code[l].part));
        sa_evolve_stale(g);
    } else {
        sa_track_remove(g, t);
    }
    SV_UNLOCK();
    if (!in) sv_ml_drop(u, SV_TK_PART[t], -1);
    u->trk_req = (uint8_t)((in ? 0x80u : 0u) | (unsigned)(t + 1));   /* (the glue: the CHAIN's patterns as well) */
    sv_cpy(m, sv_vname(u, SV_TK_VIEW[t]), sizeof m);
    sv_cat(m, in ? (g->playing ? " IN, ON THE 1" : " IN") : " OUT", sizeof m);
    sv_msg(u, m);
    if (in) {                                      /* (as Overfall's: HOME, the new track picked) */
        u->home2 = 0;
        u->hsel = sv_ord_of(u, SV_TK_VIEW[t]);
    } else {                                       /* (the row after it picked: the next track, or the GROOVE) */
        u->hsel = sv_clampi(u->hsel, 0, sv_nrows(u) - 1);
        u->tk_pick = t;
    }
    u->changed = true;
    u->force = true;
}

/* (Overfall FM) GENERATE (SEQ held), as Overfall's: the composer writes the track's part new, from the next bar; on the
 * GROOVE new chords and every track's part. A new take is random (nothing remembered: a take liked, saved as a
 * pattern); again (DENSITY turned) the same take written once more */
static void sv_generate(sa_ui *u, int v, bool again)
{
    sa_groove *g = u->g;
    int t = v == SV_V_HOME ? 0 : 1 + sv_clampi(sv_track_of_view(v), 0, SA_TRACKS - 1);
    if (t > 0 && !sa_track_in(g, t - 1)) return;
    if (!again || !u->take[t]) u->take[t] = sv_rand(u);
    uint32_t seed = u->take[t];
    char m[32];
    SV_LOCK();
    if (t == 0) { sa_compose_groove(g, seed); u->restart = 1; }   /* (a new groove: the old one gone first) */
    else sa_compose(g, v == SV_V_DRUMS ? SA_L_DRUM0 : sv_slot_of_view(v), seed);
    sa_drop(g);                                    /* (from the next bar: no SEQ to press) */
    g->msg_new = 0;                                /* (its DROPPED not shown: the TAKE says it) */
    SV_UNLOCK();
    if (t == 0) sv_cpy(m, "NEW CHORDS, EVERY TRACK", sizeof m);
    else {
        sv_cpy(m, sv_vname(u, v), sizeof m);
        sv_cat(m, again ? ": DENSITY" : ": NEW TAKE", sizeof m);
    }
    if (!again) sv_msg(u, m);
    u->changed = true;
    u->force = true;
}

/* SOUND's TYPE and SOUND: at once */
static void sv_sound_turn(sa_ui *u, int knob, int d)
{
    sa_groove *g = u->g;
    int l = u->layer, cur = g->s.code[l].sound, role = sas_of(cur)->role % SAS_ROLES, part = g->s.code[l].part;
    uint16_t list[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1];
    /* (2: through every sound the track takes; 3: those the INSTRUMENT page's KIND and MOOD leave) */
    int n = knob == 3 ? sv_ins_list(u, l, list) : knob == 2 ? sv_sounds_for(part, list) : sv_sounds_of(role, list, part), at = -1;
    for (int i = 0; i < n; ++i) if (list[i] == cur) at = i;
    at = at < 0 ? (knob == 3 ? 0 : sv_clampi(d, 0, n - 1)) : sv_clampi(at + d, 0, n - 1);   /* (not among them: their first) */
    if (n > 0 && list[at] != cur) { sa_sound_now(g, l, list[at]); u->instr_chg |= (uint16_t)(1u << l); }
    if (g->s.code[l].sound != cur && g->s.code[l].part < SA_SYNTHS) {   /* another sound: its type's pump */
        g->s.pl[g->s.code[l].part].depth = sas_pump_of(g->s.code[l].sound);
        g->s.pl[g->s.code[l].part].on = 1;
    }
}

/* (Overfall FM) a synth track's TRACK knobs (its page, or HOME with it picked) */
static void sv_sound_turn(sa_ui *u, int knob, int d);
/* (0.9) MINE's one i on layer l: the instrument, the edits, SOUND's knobs */
static void sv_mine_put(sa_ui *u, int l, int i)
{
    sa_groove *g = u->g;
    const sv_mine_t *m = &sv_mine[i];
    int p = g->s.code[l].part, k = SA_PX_SLOT(p);
    if (k < 0 || !sv_mine_fits(&g->s, l, i)) return;
    if (g->s.code[l].sound != m->snd) {
        sa_sound_now(g, l, m->snd);
        g->s.pl[p].depth = sas_pump_of(m->snd);
        g->s.pl[p].on = 1;
    }
    SV_LOCK();
    g->s.px[k].snd = m->snd;
    memcpy(g->s.px[k].v, m->v, SA_PX_N);
    SV_UNLOCK();
    g->s.live[l].cut = m->live[0]; g->s.live[l].reso = m->live[1]; g->s.live[l].drive = m->live[2]; g->s.live[l].env = m->live[3];
    u->mine_at[k] = (uint8_t)(i + 1);
    u->instr_chg |= (uint16_t)(1u << l);
    u->changed = true;
    u->force = true;
}
static void sv_mine_turn(sa_ui *u, int l, int d)
{
    uint8_t a[SV_MINE + SV_MINE_NEW];
    int n = sv_mine_list(&u->g->s, l, a), is = sv_mine_of(u, l), at = -1;
    for (int i = 0; i < n; ++i) if (a[i] == is) at = i;
    int to = at < 0 ? 0 : sv_clampi(at + d, 0, n - 1);
    if (n && to != at) sv_mine_put(u, l, a[to]);
}
static void sv_mine_place(sa_ui *u, int d)
{
    u->mine_to = (uint8_t)sv_clampi(u->mine_to + d, 0, SV_MINE - 1);
    u->mine_ask = 0;
    if (!sv_mine[u->mine_to].used) u->mine_act = 0;
    u->force = true;
}
/* SEQ in SOUND EDIT: SAVE opens. One of MINE picked here and turned since: its place, its name; else the first free
 * place and the instrument's name with a number none of them has */
static void sv_mine_open(sa_ui *u)
{
    int l = sv_clampi(u->layer, 0, SA_LAYERS - 1), k = SA_PX_SLOT(u->g->s.code[l].part), snd = u->g->s.code[l].sound;
    if (k < 0) return;
    int at = u->mine_at[k] - 1;
    if (at >= SV_MINE + SV_MINE_NEW || (at >= 0 && (!sv_mine[at].used || sv_mine[at].snd != snd))) at = -1;
    memset(u->mine_name, 0, sizeof u->mine_name);
    u->mine_sv = 1;
    u->mine_act = u->mine_ask = u->mine_cur = 0;
    u->fx = 0;
    u->force = true;
    if (at >= 0 && at < SV_MINE) {
        u->mine_to = (uint8_t)at;
        sv_cpy(u->mine_name, sv_mine[at].name, sizeof u->mine_name);
        return;
    }
    u->mine_to = 0;
    for (int i = SV_MINE - 1; i >= 0; --i) if (!sv_mine[i].used) u->mine_to = (uint8_t)i;
    char base[SV_MINE_NAME + 1], no[4];
    sv_cpy(base, at >= 0 ? sv_mine[at].name + 4 : sas_of(snd)->name, SV_MINE_NAME - 1);   /* (a plain one: without its NEW) */
    int bl = 0;
    while (base[bl]) ++bl;
    while (bl > 0 && base[bl - 1] == ' ') base[--bl] = 0;
    for (int n = at >= 0 ? 1 : 2; n < 100; ++n) {
        bool there = false;
        if (n == 10) base[SV_MINE_NAME - 3] = 0;   /* (room for two figures) */
        sv_cpy(u->mine_name, base, sizeof u->mine_name);
        sv_cat(u->mine_name, " ", sizeof u->mine_name);
        sv_fmt_int(no, n);
        sv_cat(u->mine_name, no, sizeof u->mine_name);
        for (int i = 0; i < SV_MINE; ++i) there |= sv_mine[i].used && sv_same(sv_mine[i].name, u->mine_name);
        if (!there) break;
    }
}
static void sv_mine_do(sa_ui *u)                   /* SEQ there: SAVE, DELETE; a place in use asks once */
{
    sa_groove *g = u->g;
    int l = sv_clampi(u->layer, 0, SA_LAYERS - 1), k = SA_PX_SLOT(g->s.code[l].part);
    sv_mine_t *m = &sv_mine[u->mine_to % SV_MINE];
    if (k < 0) return;
    u->force = true;
    if (m->used && !u->mine_ask) {
        u->mine_ask = 1;
        sv_msg(u, u->mine_act ? "SEQ AGAIN: DELETED" : "IN USE. SEQ AGAIN: REPLACED");
        return;
    }
    u->mine_ask = 0;
    u->mine_dirty = 1;
    if (u->mine_act) {
        memset(m, 0, sizeof *m);
        for (int q = 0; q < 5; ++q) if (u->mine_at[q] == u->mine_to + 1) u->mine_at[q] = 0;
        u->mine_act = 0;
        sv_msg(u, "DELETED");
        return;
    }
    int n = SV_MINE_NAME;
    while (n > 0 && (!u->mine_name[n - 1] || u->mine_name[n - 1] == ' ')) u->mine_name[--n] = 0;
    if (!n) sv_cpy(u->mine_name, "NO NAME", sizeof u->mine_name);
    memset(m, 0, sizeof *m);
    m->snd = g->s.code[l].sound;
    sv_px_own(&g->s, l);
    memcpy(m->v, g->s.px[k].v, SA_PX_N);
    m->live[0] = g->s.live[l].cut; m->live[1] = g->s.live[l].reso; m->live[2] = g->s.live[l].drive; m->live[3] = g->s.live[l].env;
    sv_cpy(m->name, u->mine_name, sizeof m->name);
    m->used = 1;
    u->mine_at[k] = (uint8_t)(u->mine_to + 1);
    u->mine_sv = 0;                                /* (back in SOUND EDIT) */
    u->changed = true;
    u->mine_dirty = 2;                             /* (sa_fw.c: the band stopped, written now) */
    sv_msg(u, "SAVED IN MINE");
}
/* (Overfall FM, as Overfall's knob 4) a drum track's BEAT, a bass's BASS LINE: the track written anew from the next bar */
static void sv_generate(sa_ui *u, int v, bool again);
static void sv_beat_turn(sa_ui *u, bool bass, int d)
{
    sa_settings *s = &u->g->s;
    int ds = (int)SA_BEAT_OF(s), bs = (int)SA_BASS_OF(s);
    if (bass) bs = sv_clampi(bs + d, 0, SA_BSS - 1);
    else ds = sv_clampi(ds + d, 0, SA_DSS - 1);
    if (ds == (int)SA_BEAT_OF(s) && bs == (int)SA_BASS_OF(s)) return;
    SA_BEAT_SET(s, ds, bs);
    if (!bass) { sv_generate(u, SV_V_DRUMS, true); return; }
    static const uint8_t SV[5] = {SV_V_LEAD, SV_V_CHORD, SV_V_BASS, SV_V_ARP, SV_V_SFX};   /* (every BASS track) */
    for (int k = 0; k < 5; ++k)
        if (sa_role(s, sv_view_part(SV[k])) == SA_RO_BASS) sv_generate(u, SV[k], true);
}
static void sv_track_knob(sa_ui *u, int l, int i, int d)
{
    sa_groove *g = u->g;
    int keep = u->layer;
    u->layer = l;
    if (i == 0) sv_sound_turn(u, 2, d);            /* INSTR: at once, through the sounds the track takes */
    else if (i == 1) g->s.live[l].level = (uint8_t)sv_clampi(g->s.live[l].level + d * 2, 0, 100);
    else if (i == 2) {
        int8_t *t = &g->s.trans[sv_clampi(g->s.code[l].part, 0, SA_SYNTHS - 1)];
        *t = (int8_t)sv_clampi(*t + d, -24, 24);
    } else if (sa_role(&g->s, g->s.code[l].part) == SA_RO_BASS) sv_beat_turn(u, true, d);   /* (Overfall's) BASS LINE (SEQ held: another take) */
    else {                                         /* (Overfall FM) DENSITY: the same take, sparser or busier, from
                                                    * the next bar */
        int8_t *x = &g->s.fl[sv_clampi(g->s.code[l].part, 0, SA_PARTS - 1)][SA_FL_DENSITY];
        int was = *x;
        *x = (int8_t)sv_clampi(*x + d * 5, -50, 50);
        if (*x != was) sv_generate(u, sv_view_of_layer(l), true);
    }
    u->layer = keep;
    u->changed = true;
}

/* (Overfall FM) a track's settings as they were before a knob or a button: what changed is noted for the CHAIN's patterns
 * (sa_fw.c carries it into them, as the instruments) */
typedef struct {
    sa_live live[SA_LAYERS];
    sa_gate gate[SA_LAYERS];
    sa_pan pan[SA_LAYERS];
    uint8_t ar[SA_LAYERS][4], dv, dm, gl[16];
    uint8_t sp[SA_PARTS][sizeof ((sa_settings *)0)->sp[0]], pl[SA_SYNTHS][sizeof ((sa_settings *)0)->pl[0]];
    int8_t fl[SA_PARTS][8], tr[SA_SYNTHS];
    uint8_t lf[5][4];                              /* (0.9) the LFOs */
    uint8_t efv[SA_EFP][3], gld[SA_SYNTHS];        /* (0.7) EFFECT's knobs, GLIDE */
} sv_snap;
static void sv_snap_glob(const sa_settings *s, uint8_t *gl)
{
    const uint8_t v[16] = {s->filter, s->feel, s->mreso, s->pump, s->reverb, s->delay, s->width, (uint8_t)s->sp_amt,
                           (uint8_t)s->room_size, (uint8_t)s->room_tone, s->evolve, s->ktune, s->ktone, s->kdecay, s->kdrive, 0};
    memcpy(gl, v, 16);
}
static void sv_snap_take(const sa_settings *s, sv_snap *w)
{
    memcpy(w->live, s->live, sizeof w->live);
    memcpy(w->gate, s->gate, sizeof w->gate);
    memcpy(w->pan, s->pan, sizeof w->pan);
    memcpy(w->sp, s->sp, sizeof w->sp);
    memcpy(w->pl, s->pl, sizeof w->pl);
    memcpy(w->fl, s->fl, sizeof w->fl);
    memcpy(w->tr, s->trans, sizeof w->tr);
    memcpy(w->efv, s->efv, sizeof w->efv);
    memcpy(w->gld, s->glide, sizeof w->gld);
    memcpy(w->lf, s->lfo, sizeof w->lf);
    for (int l = 0; l < SA_LAYERS; ++l) memcpy(w->ar[l], &s->code[l].amode, 4);
    w->dv = s->dvol;
    w->dm = s->dmute;
    sv_snap_glob(s, w->gl);
}
static void sv_snap_note(sa_ui *u, const sv_snap *w)
{
    const sa_settings *s = &u->g->s;
    uint8_t gn[16];
    uint16_t was = u->mix_chg;
    for (int l = 0; l < SA_LAYERS; ++l)            /* (LEVEL, MUTE, CUT .., its GATE, PAN, arpeggiator) */
        if (memcmp(&w->live[l], &s->live[l], sizeof w->live[l]) || memcmp(&w->gate[l], &s->gate[l], sizeof w->gate[l]) ||
            memcmp(w->ar[l], &s->code[l].amode, 4) || memcmp(&w->pan[l], &s->pan[l], sizeof w->pan[l]))
            u->mix_chg |= (uint16_t)(1u << l);
    for (int p = 0; p < SA_PARTS; ++p) {           /* (its part's: SPACE, PUMP, FEEL, TRANSPOSE) */
        bool ch = memcmp(w->sp[p], &s->sp[p], sizeof w->sp[p]) || memcmp(w->fl[p], s->fl[p], sizeof w->fl[p]) ||
                  (p < SA_EFP && memcmp(w->efv[p], s->efv[p], sizeof w->efv[p])) ||
                  (p < SA_SYNTHS && w->gld[p] != s->glide[p]) ||
                  (sa_lfo_slot(p) >= 0 && memcmp(w->lf[sa_lfo_slot(p)], &s->lfo[sa_lfo_slot(p)], 4)) ||
                  (p < SA_SYNTHS && (memcmp(w->pl[p], &s->pl[p], sizeof w->pl[p]) || w->tr[p] != s->trans[p]));
        int l = p == SA_PART_DRUMS ? -1 : sa_part_layer(p);
        if (ch) u->mix_chg |= (uint16_t)(l < 0 ? 0x8000u : 1u << l);
    }
    if (w->dv != s->dvol || w->dm != s->dmute) u->mix_chg |= 0x8000u;
    sv_snap_glob(s, gn);
    if (memcmp(w->gl, gn, sizeof gn)) u->mix_chg |= 0x4000u;   /* (the whole groove's: HOME's FILTER, SWING, RESO, PUMP; the
                                                    * SPACE's REVERB DELAY WIDTH, the room; EVOLVE; the kit's TUNE ..) */
    int n = 0;
    for (uint16_t m = (uint16_t)(u->mix_chg & ~was & 0x0FFFu); m; m &= (uint16_t)(m - 1u)) n++;
    if (n > 3) u->mix_chg = was;                   /* (many tracks at once: another groove came in, not a change of yours) */
}
static void sv_knob_i(sa_ui *u, int k, int d);
/* (Overfall FM) UNDO: the groove before your last change. A gesture is knobs and buttons less than 1.5 s apart: the groove
 * as it was before it is kept, and once it has changed something and the next one starts, that is what UNDO brings back */
#define SV_UN_GAP 1500
static sa_settings sv_un_prev __attribute__((section(".pool"))), sv_un_cand __attribute__((section(".pool")));
static bool sv_un_has, sv_un_on;                   /* (a step back there; a gesture kept) */
static void sv_un_begin(sa_ui *u, bool now)
{
    if (sv_un_on && !now && u->un_ms < SV_UN_GAP) { u->un_ms = 0; return; }
    if (sv_un_on && u->un_dirty) { sv_un_prev = sv_un_cand; sv_un_has = true; }
    SV_LOCK();
    sv_un_cand = u->g->s;
    SV_UNLOCK();
    sv_un_on = true;
    u->un_dirty = false;
    u->un_ms = 0;
}
static void sv_un_note(sa_ui *u)                   /* something is being changed */
{
    if (u->changed || u->req_act >= 0 || u->g->rec_state == SA_REC_ON) { u->un_dirty = true; return; }
    for (int l = 0; l < SA_LAYERS; ++l) if (sa_layer_pending(u->g, l)) { u->un_dirty = true; return; }
}
/* the glue: UNDO into n (false: nothing), the groove now kept in its place (UNDO again: forward) */
static bool sv_un_take(sa_ui *u, sa_settings *n)
{
    if (!sv_un_has) return false;
    *n = sv_un_prev;
    SV_LOCK();
    sv_un_prev = u->g->s;
    sv_un_cand = *n;
    SV_UNLOCK();
    u->un_dirty = false;
    u->un_ms = SV_UN_GAP;
    return true;
}

/* (0.7) MIDI's Program Change: part's track takes number n of the INSTRUMENT page's list (its KIND and MOOD), without the
 * near twins a track happens to have: a number stays the same instrument. A bank past the list: its first 128 */
/* (0.9) PROG TRACK: MIDI's program n picks HOME's track n (0 the first), as PRESETS turned there; past the last: nothing.
 * On HOME and a track's own pages; elsewhere PRESETS means something else */
void sv_program_track(sa_ui *u, int n)
{
    if (n < 0 || n + 1 >= sv_nrows(u) || sv_add_on(u)) return;
    int at = u->page == SV_PG_MAIN ? u->hsel : u->page == SV_PG_LAYER ? sv_ord_of(u, u->view) : -1;
    if (at >= 0 && at != n + 1) sv_knob(u, SV_K_PRESETS, n + 1 - at);
}
void sv_program(sa_ui *u, int part, int n)
{
    uint16_t a[SAS_NSOUNDS > 0 ? SAS_NSOUNDS : 1];
    sa_groove *g = u->g;
    int l = sa_part_layer(part), m = 0;
    if (l < 0 || g->s.code[l].type != SA_T_SYNTH) return;
    int all = sv_ins_list(u, l, a);
    for (int i = 0; i < all; ++i) if (!sas_hidden(a[i])) a[m++] = a[i];
    if (n / 128 * 128 >= m) n %= 128;
    if (n < 0 || n >= m || a[n] == g->s.code[l].sound) return;
    sv_un_begin(u, false);
    sa_sound_now(g, l, a[n]);
    if (part < SA_SYNTHS) {                        /* (its type's pump, as INSTR turned) */
        g->s.pl[part].depth = sas_pump_of(a[n]);
        g->s.pl[part].on = 1;
    }
    u->instr_chg |= (uint16_t)(1u << l);
    u->changed = true;
    u->force = true;
    sv_un_note(u);
}
void sv_knob(sa_ui *u, int k, int d)
{
    sv_un_begin(u, false);
    sv_snap w;
    sv_snap_take(&u->g->s, &w);
    sv_knob_i(u, k, d);
    sv_snap_note(u, &w);
    sv_un_note(u);
}
#include "sa_learn.h"
static void sv_knob_i(sa_ui *u, int k, int d)
{
    sa_groove *g = u->g;
    sa_settings *s = &g->s;
    if (k == SV_K_SELECT) {                        /* the tempo, everywhere */
        s->bpm = (uint8_t)sv_clampi(s->bpm + d, 60, 200);
        u->hot = 8;
        u->hot_ms = 700;
        u->changed = true;
        return;
    }
    if (k == SV_K_PRESETS) {
        if (u->page == SV_PG_SETS) {
            u->set_slot = sv_clampi(u->set_slot + d, 0, SV_SLOTS - 1);
            return;
        }
        /* (Overfall FM) the tracks in Overfall's order: on HOME the row picked (FX opens it), on a track the next
         * track's page (past DRUMS up: HOME, GROOVE picked); elsewhere HOME, the row picked */
        if (u->page == SV_PG_WIZ) {                /* (Overfall FM) STEP BY STEP: its steps */
            for (int n = d > 0 ? d : -d; n > 0; --n) {   /* (a detent a step) */
                int st = u->wz_step;
                do st += d > 0 ? 1 : -1; while (st > 0 && st < SV_WZ_N - 1 && !sv_wz_ok(u, st));
                if (st < 0 || st >= SV_WZ_N) break;
                u->wz_step = st;
            }
            u->force = true;
            return;
        }
        if (u->page == SV_PG_START) {              /* (Overfall FM) the start page: PRESETS picks too */
            u->start_pick = sv_clampi(u->start_pick + d, 0, SV_STARTS - 1);
            u->force = true;
            return;
        }
        if (u->page == SV_PG_MENU && u->menu4) {   /* (Overfall FM) SESSIONS (LOAD A GROOVE's list too): PRESETS picks,
                                                    * as on the start page it came from */
            u->ss_slot = sv_clampi(u->ss_slot + d, u->ss_act ? 0 : -1, SV_SESS - 1);
            u->force = true;
            return;
        }
        if (u->page == SV_PG_LAYER && u->sedit && u->mine_sv) { sv_mine_place(u, d); return; }   /* (0.9) SAVE: the place */
        int nr = sv_nrows(u);
        if (sv_add_on(u)) { sv_tk_next(u, d); return; }   /* (Overfall FM) ADD TRACK: PRESETS picks too */
        if (u->page == SV_PG_MENU && u->menu2 && !u->menu_rec && !u->menu3) {   /* (Overfall FM) MIDI OUT: PRESETS picks the track */
            u->midi_pick = sv_clampi(u->midi_pick + d, 0, SA_TRACKS);   /* (the last: KEYBOARD) */
            u->force = true;
            return;
        }
        if (u->page == SV_PG_MIXER && u->mixmute < 3) {   /* (Overfall FM) the MIXER: PRESETS picks the track */
            uint8_t tk[SA_TRACKS];
            int n = sv_mix_tracks(g, tk), at = 0;
            sv_mix_part(u);
            for (int j = 0; j < n; ++j) if (tk[j] == u->mix_off) at = j;
            if (n) u->mix_off = tk[sv_clampi(at + d, 0, n - 1)];
            u->force = true;
            return;
        }
        if (u->page == SV_PG_MAIN) {
            int to = sv_clampi(u->hsel + d, 0, nr - 1);
            if (to != u->hsel) { u->hsel = to; u->force = true; }   /* (at either end: nothing, no redraw) */
            return;
        }
        if (u->page == SV_PG_LAYER) {
            int at = sv_ord_of(u, u->view), to = sv_clampi(at + d, 0, nr - 1);
            if (to == at) return;
            int v = sv_row_view(u, to);
            sv_view(u, v);
            u->hsel = to;
            return;
        }
        if (u->page == SV_PG_EDIT) { sv_edit_walk(u, d); return; }
        sv_view(u, SV_V_HOME);
        u->hsel = sv_clampi(u->hsel + d, 0, nr - 1);
        return;
    }
    if (k == SV_K_ALGO) return;                    /* (Overfall FM) ALGORITHM: nothing (GENERATE is SEQ held; the
                                                    * pattern lists and the modifiers are gone) */
    if (k < SV_K1 || k > SV_K4) return;
    int i = k - SV_K1;
    {   /* (0.8.34) a knob over an empty card (a dash) does nothing: no card lit, no redraw */
        sv_card c[4];
        sv_cards_of(u, c);
        if (c[i].off) return;
    }
    if (u->ml_state) {                             /* (LEARN armed: the knob is picked, not turned) */
        if (u->page == SV_PG_MENU || u->page == SV_PG_START) sv_ml_off(u, "LEARN: OFF");
        else { sv_ml_pick(u, i); return; }
    }
    u->hot = i;
    u->hot_ms = 700;
    switch (u->page) {
    case SV_PG_MAIN:
        u->changed = true;
        if (sv_add_on(u)) {                        /* (Overfall FM) ADD TRACK: KNOB 1 picks (only the tracks not in) */
            if (i == 0) sv_tk_next(u, d);
            u->force = true;
            return;
        }
        if (u->hsel > 0 && u->home2 != 3) {        /* (Overfall FM) the track picked */
            int v = sv_hview(u);
            if (v != SV_V_DRUMS) sv_track_knob(u, sv_slot_of_view(v), i, d);
            else if (i == 0) { s->kit = (uint8_t)sv_clampi(s->kit + d, 0, SA_KITS - 1); u->instr_chg |= 0x8000u; }
            else if (i == 1) s->dvol = (uint8_t)sv_clampi(s->dvol + d * 2, 0, 100);
            else if (i == 3) sv_beat_turn(u, false, d);   /* (Overfall's) BEAT */
            return;
        }
        if (u->home2 == 1) {
            if (i == 0) s->mreso = (uint8_t)sv_clampi(s->mreso + d * 2, 0, 100);
            else if (i == 1) s->sp_amt = (int8_t)sv_clampi(s->sp_amt + d * 2, -80, 20);
            else if (i == 2) s->room_size = (int8_t)sv_clampi(s->room_size + d * 2, -50, 50);
            else s->room_tone = (int8_t)sv_clampi(s->room_tone + d * 2, -50, 50);
            return;
        }
        if (u->home2 == 2) {
            if (i == 0) {                          /* STYLE (past SURPRISE ME, which is none itself) */
                int k = s->style;
                for (int q = d < 0 ? -d : d; q > 0; --q) {
                    int nx = k;
                    do nx += d > 0 ? 1 : -1; while (nx >= 0 && nx < SAS_NSTYLES && !SAS_STYLE[nx].bass[0]);
                    if (nx < 0 || nx >= SAS_NSTYLES) break;
                    k = nx;
                }
                if (k == s->style) return;
                SV_LOCK();
                sas_style_set(s, k);
                sa_evolve_stale(g);
                SV_UNLOCK();
                u->changed = true;
            } else if (i == 1) s->meter = (uint8_t)sv_clampi(s->meter + d, 0, SA_METERS - 1);
            else if (i == 2) s->evolve = (uint8_t)sv_clampi(s->evolve + d, 0, SA_EVOLVES - 1);
            else if (d) g->freeze = (uint8_t)((g->freeze & ~1u) | (d > 0 ? 1u : 0u));   /* (Overfall FM) FREEZE */
            return;
        }
        if (i == 0) s->filter = (uint8_t)sv_clampi(s->filter + d * 2, 0, 100);
        else if (i == 1) s->feel = (uint8_t)sv_clampi(s->feel + d * 2, 0, 60);
        else if (i == 2) s->pump = (uint8_t)sv_clampi(s->pump + d * 2, 0, 100);
        else s->reverb = s->delay = (uint8_t)sv_clampi(s->reverb + d * 2, 0, 100);
        return;
    case SV_PG_KEY: {
        sa_harm *h = &g->ed_harm;
        if (u->key3) {                             /* (Overfall FM) MY CHORDS */
            int n = sv_clampi(h->myn, 1, 8);
            u->myslot = sv_clampi(u->myslot, 0, n - 1);
            uint8_t *m = &h->my[u->myslot];
            if (i == 0) u->myslot = sv_clampi(u->myslot + d, 0, n - 1);
            else if (i == 1) *m = (uint8_t)((*m & 0xF0) | sv_wrap((*m & 15) + d, 12));
            else if (i == 2) *m = (uint8_t)((*m & 15) | sv_clampi((*m >> 4) + d, 0, SA_CTYPES - 1) << 4);
            else {
                int nn = sv_clampi(n + d, 1, 8);
                for (int j = n; j < nn; ++j) h->my[j] = h->my[j - 1];   /* (a new one as the one before it) */
                h->myn = (uint8_t)nn;
                u->myslot = sv_clampi(u->myslot, 0, nn - 1);
            }
            u->changed = true;
            return;
        }
        if (u->key2) {
            if (i == 0) s->chx = (uint8_t)sv_clampi(s->chx + d, 0, SA_CXS - 1);
            return;
        }
        u->changed = true;
        if (i == 0) h->key = (uint8_t)sv_wrap(h->key + d, 12);
        else if (i == 1) h->scale = (uint8_t)sv_sc_turn(h->scale, d);
        else if (i == 2) {
            int was = h->prog;
            s->ch_grow = 0;                        /* (yours now: OFF stays OFF) */
            h->prog = (uint8_t)sv_wrap(h->prog + d, SA_PROG_MY + 1);
            if (h->prog == SA_PROG_MY && !h->myn) sa_my_from(h, was);   /* (Overfall FM) MY CHORDS, its first time:
                                                    * the progression's chords, to change */
        }
        else { static const uint8_t BARS[3] = {1, 2, 4}; int b = h->bars >= 4 ? 2 : h->bars >= 2 ? 1 : 0;
               h->bars = BARS[sv_clampi(b + d, 0, 2)]; }
        return;
    }
    case SV_PG_START:
        if (i == 0) { u->start_pick = sv_clampi(u->start_pick + d, 0, SV_STARTS - 1); u->force = true; }
        return;
    case SV_PG_WIZ:
        switch (u->wz_step) {
        case SV_WZ_STYLE:
            if (i == 0) {
                int was = u->wz_style;
                u->wz_style = sv_clampi(u->wz_style + d, 0, SAS_NSTYLES - 1);
                u->wz_ds = u->wz_bs = 0;                   /* (another style: its own BEAT, BASS LINE) */
                if (u->wz_style != was) sv_wiz_style(u);   /* (its tempo, scale, kit and sounds) */
            }
            break;
        case SV_WZ_TEMPO:
            if (i == 0) u->wz_key = (u->wz_key + d % 12 + 12) % 12;
            else if (i == 1) u->wz_scale = sv_sc_turn(u->wz_scale, d);
            else if (i == 2) u->wz_bpm = sv_clampi(u->wz_bpm + d, 60, 200);
            else u->wz_meter = sv_clampi(u->wz_meter + d, 0, SA_METERS - 1);
            break;
        case SV_WZ_TRACKS:
            if (i < 3) sv_wz_snd_turn(u, i, d);
            else u->wz_kit = sv_clampi(u->wz_kit + d, 0, SA_KITS - 1);
            break;
        case SV_WZ_CHORDS:
            if (i == 0) u->wz_prog = sv_wrap(u->wz_prog + d, sv_wz_progs(u));
            else if (i == 2) u->wz_ds = sv_clampi((u->wz_ds ? u->wz_ds : sas_style_beat(u->wz_style, false)) + d, 1, SA_DSS - 1);
            else if (i == 3) u->wz_bs = sv_clampi((u->wz_bs ? u->wz_bs : sas_style_beat(u->wz_style, true)) + d, 1, SA_BSS - 1);
            break;
        case SV_WZ_DONE:
            if (i == 0) u->wz_mode = d > 0 ? 0 : 1;   /* (right: A SONG, left: A GROOVE) */
            break;
        default: break;
        }
        u->force = true;
        return;
    case SV_PG_SETS:
        if (i == 0) u->set_slot = sv_clampi(u->set_slot + d, 0, SV_SLOTS - 1);
        else if (i == 1) u->set_act = sv_clampi(u->set_act + d, 0, SV_SA_ACTS - 1);
        else if (i == 2 && u->set_slot < SV_LAST && (d > 0) != (u->sets[u->set_slot].own_bpm != 0)) {
            u->req_act = SV_SA_TEMPO;              /* (Overfall FM) right: its own tempo; left: SAME */
            u->req_slot = u->set_slot;
        }
        return;
    case SV_PG_MIXER:
        u->changed = true;
        if (u->mixmute == 4) {                     /* LIVE */
            if (i == 0) u->style_pick = sv_clampi(u->style_pick + d, 0, SAS_NSTYLES - 1);
            else if (i == 1) u->live_start = sv_clampi(u->live_start + d, 1, SA_STARTS - 1);
            else if (i == 2) {
                u->live_build = sv_clampi(u->live_build + d, 0, 2);
                g->build_auto = (uint8_t)(u->live_build == 1 ? 8 : u->live_build == 2 ? 16 : 0);
            }
            return;
        }
        if (u->mixmute == 6) {                     /* MASTER */
            if (i == 0) u->glue = (uint8_t)sv_clampi(u->glue + (d > 0) - (d < 0), 0, SV_GLUES - 1);
            return;
        }
        if (u->mixmute == 5) {                     /* SONG */
            int k = sv_clampi(u->song_pick, 0, SV_STEPS - 1);
            if (i == 0) u->song_pick = sv_clampi(k + d, 0, SV_STEPS - 1);
            else if (i == 1) u->song.set[k] = (uint8_t)sv_clampi(u->song.set[k] + d, 0, SV_SETS);
            else if (i == 2) u->song.bars[k] = (uint8_t)sv_clampi(u->song.bars[k] + d, 0, SV_SONG_BARS - 1);
            else u->song.on = (uint8_t)(d > 0);
            return;
        }
        if (u->mixmute == 3) {                     /* STYLE (SEQ makes it), INTRO, ARC */
            if (i == 0) u->style_pick = sv_clampi(u->style_pick + d, 0, SAS_NSTYLES - 1);
            else if (i == 1) s->intro = (uint8_t)sv_clampi(s->intro + d, 0, SA_INTROS - 1);
            else if (i == 2) s->arc = (uint8_t)sv_clampi(s->arc + d, 0, SA_ARCS - 1);
            return;
        }
        {   /* (Overfall FM) the track picked: KNOB 1 LEVEL, 2 PUMP, 3 ENERGY, 4 ON / MUTE / SOLO (SOLO not kept: a live
             * move) */
            int p = sv_mix_part(u);
            if (p < 0) return;
            if (i == 0) {
                uint8_t *f = sv_ch_level(s, p);
                *f = (uint8_t)sv_clampi(*f + d * 2, 0, 100);
            } else if (i == 1 && p != SA_PART_DRUMS) {
                int v = sv_clampi((s->pl[p].on ? s->pl[p].depth : 0) + d * 2, 0, 100);
                s->pl[p].depth = (uint8_t)v;
                s->pl[p].on = (uint8_t)(v > 0);
            } else if (i == 2) {
                s->fl[p][SA_FL_ENERGY] = (int8_t)sv_clampi(s->fl[p][SA_FL_ENERGY] + d * 2, -50, 50);
            } else if (i == 3) {
                int ms = sv_clampi(sv_mix_state(g, p) + d, 0, 2);
                if (ms == 2) g->solo |= (uint8_t)(1u << p);
                else g->solo &= (uint8_t)~(1u << p);
                if (p != SA_PART_DRUMS) sa_mute(g, sa_part_layer(p), ms == 1);
                else s->dmute = (uint8_t)(ms == 1);
            }
        }
        return;
    case SV_PG_MENU:
        if (u->menu6) return;                      /* (Overfall FM) CREDITS: no knobs */
        if (u->menu4) {                            /* (Overfall FM) SESSIONS: KNOB 1 which, KNOB 2 LOAD / SAVE */
            if (i == 0) u->ss_slot = sv_clampi(u->ss_slot + d, u->ss_act ? 0 : -1, SV_SESS - 1);   /* (-1: THE DEMO, LOAD's) */

            u->force = true;
            return;
        }
        if (u->menu5) {                            /* (Overfall FM) DIAG: KNOB 1 on or off */
            if (i == 0 && (d > 0) != (u->loadm != 0)) {
                u->loadm = d > 0;
                u->changed = true;
                u->force = true;
            }
            if (i == 1 && d > 0 && (u->bn_step < 0 || u->bn_step >= SV_BN_N)) {   /* BENCH: (again) from the first case */
                for (int k = 0; k < SV_BN_N; ++k) u->bn_avg[k] = u->bn_max[k] = 0;
                u->bn_step = 0;
                sv_msg(u, "BENCH: THE GROOVE STOPS A WHILE");
                u->force = true;
            } else if (i == 1 && d < 0 && (u->bn_step < 0 || u->bn_step >= SV_BN_N)) {
                u->bn_step = -1;
                u->force = true;
            }
            return;
        }
        if (u->menu3) {
            if (i == 2) {                          /* (Overfall's) MESSAGES: how long one stays, shown at once */
                u->msg_s = (uint8_t)sv_clampi((u->msg_s < 5 ? u->msg_s : 1) + d, 0, 4);
                u->changed = true;
                sv_msg(u, "A MESSAGE STAYS THIS LONG");
            }
            if (i == 0 && (d > 0) != (u->cpu2 != 0)) {
                u->cpu2 = d > 0;
                sv_msg(u, u->cpu2 ? "CORE 1 ON: RESTART" : "CORE 1 OFF: RESTART");
                u->changed = true;
            }
            return;
        }
        if (u->menu_rec) {                         /* (0.9) REC */
            int cn = g->rec_cnt == 1 ? 0 : g->rec_cnt == 2 ? 2 : 1;
            if (i == 0) g->rec_q = (uint8_t)sv_clampi(g->rec_q + d, 0, 2);
            else if (i == 1) { cn = sv_clampi(cn + d, 0, 2); g->rec_cnt = cn == 0 ? 1 : cn == 1 ? 0 : 2; }
            else if (i == 2) g->rec_stop = (uint8_t)sv_clampi(g->rec_stop + d, 0, 3);
            else g->rec_add = d > 0;
            u->changed = true;
            return;
        }
        if (u->menu2) {                            /* (Overfall FM) KNOB 1: the picked track's channel */
            if (i == 0 && u->midi_pick == SA_TRACKS) {   /* (0.9) KEYBOARD: PROG */
                u->prog_tk = d > 0;
                u->changed = true;
            } else if (i == 0) {
                uint8_t *ch = &u->midi_ch[SV_TK_PART[sv_clampi(u->midi_pick, 0, SA_TRACKS - 1)]];
                *ch = (uint8_t)sv_clampi(*ch + d, 0, 16);
                u->changed = true;
            } else if (i == 1) {                   /* KNOB 2: IN, past the channels other tracks have */
                int p = SV_TK_PART[sv_clampi(u->midi_pick, 0, SA_TRACKS - 1)], v = u->midi_in[p], st = d < 0 ? -1 : 1;
                for (int q = d * st; q > 0; --q) {
                    int n = v + st;
                    while (n > 0 && n <= 16 && sv_midi_in_used(u, n, p)) n += st;
                    if (n < 0 || n > 16) break;
                    v = n;
                }
                u->midi_in[p] = (uint8_t)v;
                u->changed = true;
            } else if (i == 2) {
                if (d > 0) sv_ml_arm(u);
            } else u->ml_sel = sv_clampi(u->ml_sel + d, -1, sv_ml_count(u) - 1);
            u->force = true;
            return;
        }
        if (i == 0) {
            static const char *const CB[] = {"FOR RED-BLIND EYES", "FOR GREEN-BLIND EYES", "FOR BLUE-BLIND EYES", "NO COLORS NEEDED"};
            s->palette = (uint8_t)sv_wrap(s->palette + d, (int)NPALETTES);
            if (s->palette >= UI_CVD_INDEX && s->palette - UI_CVD_INDEX < 4u) sv_msg(u, CB[s->palette - UI_CVD_INDEX]);
        } else if (i == 1) s->look = (uint8_t)!s->look;
        else if (i == 2) {                         /* SNAP: the keys to the scale, or as pressed */
            u->g->snap = d > 0;
            sv_msg(u, u->g->snap ? "KEYS SNAP TO THE SCALE" : "KEYS AS PRESSED");
            u->changed = true;
            return;
        } else if (i == 3) {                       /* (1.0.2) CLOCK: Overfall FM's own (sent out), or MIDI in's */
            u->clock_ext = d > 0;
            sv_msg(u, u->clock_ext ? "CLOCK: FOLLOWS MIDI IN" : "CLOCK: OWN, SENT OUT");
            u->changed = true;
            return;
        }
        u->changed = true;
        sv_apply_style(u);
        return;
    default: break;
    }
    /* a layer */
    if (u->page == SV_PG_LAYER && u->view == SV_V_DRUMS && i == 0 && sv_page_now(u) == SVP_HOME) {   /* DRUM: which row */
        u->drow = sv_clampi(u->drow + d, 0, sv_drow_count(u) - 1);
        sv_drum_sync(u);
        return;
    }
    int l = u->layer;
    if (l < 0) return;
    sa_live *v = &s->live[l];
    sa_code *e = &g->ed[l];
    u->changed = true;
#define SV_ADJ(f, step, lo, hi) (f) = (uint8_t)sv_clampi((f) + d * (step), (lo), (hi))
    if (u->page == SV_PG_EDIT && i == 3) {         /* EDIT: KNOB 4 FILL (CURR: the pattern as EDIT found it, the
                                                    * cancel; the ready fills), drums and synths alike (Overfall FM) */
        u->fill = sv_clampi(u->fill + d, 0, sv_fills(u) - 1);
        sv_fill_apply(u);
        sv_edit_live(u);
        return;
    }
    if (u->page == SV_PG_LAYER && u->sedit && u->view == SV_V_DRUMS) {   /* (Overfall FM) DRUM EDIT */
        int r = sv_clampi(l - SA_L_DRUM0, 0, SA_DROWS - 1);
        if (sv_page_now(u) == SVP_DKIT) {
            if (i < 3) sa_dk_set(s, r, i, sa_dk(s, r, i) + d);
            else SV_ADJ(v->level, 2, 0, 100);
            u->mix_chg |= (uint16_t)(1u << l);
            return;
        }
        if (u->dhold >= 0) {                       /* a step held: its tricks */
            int st = u->dhold;
            bool ok = i == 0 ? sa_step_acc(g, l, st, d) : i == 1 ? sa_step_chance(g, l, st, d) :
                      i == 2 ? sa_step_roll(g, l, st, d) : sa_step_nudge(g, l, st, d);
            u->dhold_used = true;
            if (!ok) sv_msg(u, "A STEP WITH A HIT");
            sv_edit_live(u);
            return;
        }
        if (i == 0) {
            u->layer = SA_L_DRUM0 + sv_clampi(r + d, 0, SA_DROWS - 1);
            u->fill = 0;                           /* (another drum: its FILL from CURR) */
            u->fill_orig = g->ed[u->layer];
            u->force = true;
        } else if (i == 3) {                       /* FILL, as EDIT's was (CURR: the drum as found, the cancel) */
            if (u->fill == 0) u->fill_orig = g->ed[l];
            u->fill = sv_clampi(u->fill + d, 0, sv_fills(u) - 1);
            sv_fill_apply(u);
            sv_edit_live(u);
        } else if (i == 1) {
            g->ed_solo = d > 0 ? (uint8_t)(l + 1) : 0;
            sv_msg(u, g->ed_solo ? "SOLO: THIS DRUM ALONE" : "SOLO OFF");
            sv_edit_live(u);
        }
        return;
    }
    if (sv_steps_on(u)) {                          /* (0.8.48) KNOB 1 the step, KNOB 2 its length, KNOB 3 its note */
        if (i == 0) u->scur = sv_wrap(u->scur + d, 16);
        else if (i == 1) sa_step_len(g, l, sv_clampi(u->scur, 0, 15), d);
        else if (i == 2 && sa_chord_can(&g->s, &g->ed[l])) {   /* (Overfall FM) MODE: right CHORD, left NOTE */
            sa_chord_mode(g, l, d > 0);
            sv_msg(u, sa_chordy(&g->s, &g->ed[l]) ? "CHORD: A LIT KEY RECORDS ITS CHORD" : "NOTE: A KEY A NOTE");
        } else if (i == 2) sa_step_turn(g, l, sv_clampi(u->scur, 0, 15), d);   /* NOTE */
        u->changed = true;
        sv_edit_live(u);
        return;
    }
    if (sv_page_now(u) >= SVP_PX0) { sv_px_turn(u, sv_page_now(u) - SVP_PX0, i, d); return; }   /* (Overfall FM) SOUND */
    switch (sv_page_now(u)) {
    case SVP_HOME:
        if (u->view == SV_V_DRUMS) {
            if (i == 1) sv_instr_turn(u, d);
            else if (i == 2) SV_ADJ(v->level, 2, 0, 100);
            else if (i == 3) sv_beat_turn(u, false, d);   /* (Overfall's) BEAT (SEQ held: another take) */
        } else {
            int pt = sv_live(u)->part;
            if (i == 2 ? pt == SA_PART_ARP || pt == SA_PART_SFX :
                !sv_kn_on(s, u->layer, i == 0 ? SA_KN_CUT : i == 1 ? SA_KN_RESO : SA_KN_ENV)) break;   /* (its card is off) */
            uint8_t *f = i == 0 ? &v->cut : i == 1 ? &v->reso : i == 2 ? &v->drive : &v->env;
            SV_ADJ(*f, 2, 0, 100);
        }
        break;
    case SVP_ARP:
        if (i == 0) {                              /* (Overfall FM) MODE goes round: past 3+1 OFF, then UP again */
            bool was_off = e->amode == SA_AR_OFF;
            e->amode = (uint8_t)sv_wrap(e->amode + d, SA_AR_MODES);
            if (was_off && e->amode != SA_AR_OFF) {   /* ARP on: the mode turned to, 1/8, one octave, gate 70 */
                e->arate = SA_RATE_8;
                e->arange = 1;
                e->agate = 70;
            }
        }
        else if (i == 1) e->arate = (uint8_t)sv_clampi(e->arate + d, 0, SA_RATES - 1);
        else if (i == 2) e->arange = (uint8_t)sv_clampi(e->arange + d, 1, 4);
        else SV_ADJ(e->agate, 5, 10, 100);
        break;
    case SVP_MINE:
        if (i == 0) sv_mine_place(u, d);
        else if (i == 1) u->mine_cur = (uint8_t)sv_clampi(u->mine_cur + d, 0, SV_MINE_NAME - 1);
        else if (i == 2) {
            static const char CH[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
            int at = 0, n = (int)sizeof CH - 1;
            for (int q = 0; q < n; ++q) if (CH[q] == u->mine_name[u->mine_cur]) at = q;
            for (int q = 0; q < u->mine_cur; ++q) if (!u->mine_name[q]) u->mine_name[q] = ' ';
            u->mine_name[u->mine_cur] = CH[sv_wrap(at + d, n)];
        } else u->mine_act = d > 0;
        u->mine_ask = 0;
        break;
    case SVP_LFO: {                                /* (0.9, at once) picked the first time: heard, not at DEPTH 0 */
        int p = sv_clampi(e->part, 0, SA_PARTS - 1), q = sa_lfo_slot(p), to = sa_lfo_to(s, p);
        if (q < 0) break;
        if (i == 0) {
            int n = sv_clampi(to + d, 0, sa_role(s, p) == SA_RO_ARP ? 2 : 3);
            if (n && !to && !s->lfo[q].depth) { s->lfo[q].depth = 50; s->lfo[q].rate = 4; }
            s->lfo[q].to = (uint8_t)n;
        } else if (i == 1) s->lfo[q].rate = (uint8_t)sv_clampi(s->lfo[q].rate + d, 0, SA_LFRS - 1);
        else if (i == 2) SV_ADJ(s->lfo[q].depth, 2, 0, 100);
        else s->lfo[q].shape = (uint8_t)sv_clampi(s->lfo[q].shape + d, 0, SA_LFSS - 1);
        break;
    }
    case SVP_EFFECT: {                             /* (at once; a knob not shown turns nothing) */
        int p = sv_ef_part(u), ef = sa_ef(s, p);
        if (i == 0) sa_ef_set(s, p, sv_clampi(ef + d, 0, SA_EFS - 1));
        else if (ef && (i == 3 || s->efv[p][2])) SV_ADJ(s->efv[p][i - 1], 2, 0, 100);
        break;
    }
    case SVP_PUMP: {
        sa_pumpl *q = &s->pl[sv_clampi(e->part, 0, SA_SYNTHS - 1)];
        if (i == 0) SV_ADJ(q->depth, 5, 0, 100);
        else if (i == 1) SV_ADJ(q->rel, 5, 0, 100);
        else if (i == 2) q->src = (uint8_t)sv_clampi(q->src + d, 0, SA_PSRCS - 1);
        else q->on = (uint8_t)(d > 0);
        if (i < 2) q->on = 1;
        break;
    }
    case SVP_GATE: {
        sa_gate *gt = &g->ed_gate[l];
        if (i == 0) sa_gate_pick(g, l, d);
        else if (i == 1) SV_ADJ(gt->depth, 5, 0, 100);
        else if (i == 2) SV_ADJ(gt->width, 5, 10, 100);
        else SV_ADJ(gt->smooth, 5, 0, 100);
        break;
    }
    case SVP_TRACK:
        sv_track_knob(u, l, i, d);
        break;
    case SVP_INSTR:                                /* (KIND, MOOD: the list only) */
        if (i == 0 && sv_mine_on(u, l)) sv_mine_turn(u, l, d);
        else if (i == 0) sv_sound_turn(u, 3, d);
        else if (i < 3) sv_ins_turn(u, l, i == 2, d);
        else if (u->view != SV_V_DRUMS && sa_glides(s, sv_live(u)->part)) {
            int p = sv_live(u)->part;
            s->glide[p] = sa_glide_as(s, p, sa_glide(s, p) + d * 2);
        }
        break;
    case SVP_SPACE: case SVP_MOVE: {               /* (Overfall FM) Siren Space, at once */
        int p = sv_track_part(u);
        {
            if (i == 0) s->sp[p].az = (int8_t)(sv_wrap(s->sp[p].az + 35 + d, 72) - 35);   /* (round and round:
                                                     * -175 .. +180, past +180 to -175) */
            else if (i == 1) s->sp[p].dist = (uint8_t)sv_clampi(s->sp[p].dist + d * 2, 0, 100);
            else if (i == 2 && s->sp[p].move && p != SA_PART_DRUMS && p != 2)
                s->sp[p].speed = (uint8_t)sv_clampi(s->sp[p].speed + d, 0, 7);
            else if (i == 3) s->sp[p].move = (uint8_t)sv_clampi(s->sp[p].move + d, 0, 3);
        }
        u->changed = true;
        break;
    }
    case SVP_FEEL: case SVP_FEEL2: {               /* (Overfall FM) FEEL, at once (the ones heard on this track) */
        int fls[8], nf = sv_feel_list(u, fls), k = (sv_page_now(u) == SVP_FEEL2 ? 4 : 0) + i;
        if (k >= nf) break;
        int f = fls[k];
        int8_t *x = &s->fl[sv_track_part(u)][f];
        *x = (int8_t)(SA_FL_FROM0(f) ? sv_clampi(*x + d * 2, 0, 100) : sv_clampi(*x + d * 2, -50, 50));
        u->changed = true;
        break;
    }
    case SVP_HAND:                                 /* MANUAL, (Overfall FM) TYPE and MUTE */
        if (i == 0) v->hand = (uint8_t)(d > 0);
        else if (i == 1 && u->view == SV_V_DRUMS) SV_ADJ(v->env, 2, 0, 100);   /* (a drum: ACCENT) */
        else if (i == 2) sa_mute(g, l, d > 0);
        break;
    case SVP_KIT:
        if (i == 0) { s->kit = (uint8_t)sv_clampi(s->kit + d, 0, SA_KITS - 1); u->instr_chg |= 0x8000u; }
        else if (i == 1) SV_ADJ(s->ktune, 2, 0, 100);
        else if (i == 2) SV_ADJ(s->ktone, 2, 0, 100);
        else SV_ADJ(s->kdecay, 2, 0, 100);
        break;
    default: break;
    }
#undef SV_ADJ
}

/* (Overfall FM) SOUND EDIT / DRUM EDIT left: back to SOUND (KIT on DRUMS) */
static void sv_sedit_leave(sa_ui *u)
{
    u->sedit = false;
    u->fx = u->view == SV_V_DRUMS ? u->dfx : 2;   /* (SOUND: after TRACK, INSTRUMENT; DRUM EDIT: the page EDIT opened it on) */
    u->dhold = -1;
    u->g->ed_solo = 0;                 /* (DRUM EDIT's SOLO: off on leaving it) */
    if (u->view == SV_V_DRUMS) {       /* (the drum DRUM EDIT left on: DRUMS' pick) */
        int rows[SA_LAYERS], n = sv_drum_rows(u, rows);
        for (int q = 0; q < n; ++q) if (rows[q] == u->layer) u->drow = q;
        sv_drum_sync(u);
    }
    u->force = true;
}
/* (Overfall FM) DRUMS: DRUM EDIT, the drum picked (else the first in) */
static void sv_dedit_open(sa_ui *u)
{
    sa_groove *g = u->g;
    if (u->layer < 0) {
        u->layer = SA_L_DRUM0;
        for (int r = 0; r < SA_DROWS; ++r)
            if (g->s.code[SA_L_DRUM0 + r].type == SA_T_DRUM) { u->layer = SA_L_DRUM0 + r; break; }
    }
    u->dfx = u->fx;
    u->sedit = true; u->fx = 0; u->dhold = -1; u->force = true;
    u->fill = 0;                                   /* (FILL: CURR, the drum as found) */
    u->fill_orig = g->ed[u->layer];
}
static void sv_button_i(sa_ui *u, int b, bool down);
void sv_button(sa_ui *u, int b, bool down)         /* (Overfall FM) a setting a button changed (a MUTE ..): noted, as a knob's */
{
    sv_snap w;
    if (down) sv_un_begin(u, b == SV_B_SAVE || b == SV_B_SCL || b == SV_B_SEQ || b == SV_B_REC);
    sv_snap_take(&u->g->s, &w);
    sv_button_i(u, b, down);
    sv_snap_note(u, &w);
    sv_un_note(u);
}
static void sv_button_i(sa_ui *u, int b, bool down)
{
    sa_groove *g = u->g;
    if (b == SV_B_SAVE || b == SV_B_SCL) {         /* (Overfall FM) a tap acts as ever, let go; held: CATCH, UNDO (sv_tick) */
        int h = b == SV_B_SCL;
        uint8_t bit = (uint8_t)(1u << h);
        if (down) {
            u->ho_down |= bit;
            u->ho_fired &= (uint8_t)~bit;
            u->ho_ms[h] = 0;
            return;
        }
        if (!(u->ho_down & bit)) return;
        u->ho_down &= (uint8_t)~bit;
        if (u->ho_fired & bit) return;
        down = true;
    }
    if (b == SV_B_SEQ) {                           /* (held a second: GENERATE, sv_tick; a tap acts as ever) */
        if (down) {                                /* (Overfall FM: only on HOME and a track's pages; where SEQ does
                                                    * a page's own thing, the start, ADD, a delete, held does nothing) */
            u->seq_down = true;
            u->seq_ms = 0;
            u->seq_fired = !((u->page == SV_PG_MAIN && !sv_add_on(u) && !u->del_arm) || (u->page == SV_PG_LAYER && !(u->sedit && u->mine_sv)) ||
                             u->page == SV_PG_EDIT);
            if (!u->seq_fired) return;             /* (where it can be held: the tap acts when let go, as FX's) */
        } else {
            bool tap = u->seq_down && !u->seq_fired;   /* (let go before GENERATE: the tap's action, now) */
            u->seq_down = false;
            u->seq_ms = 0;
            if (!tap) return;
            u->seq_fired = true;
            down = true;
        }
    }
    if (b == SV_B_PLAY) {                          /* (0.8.38) stopped: PLAY at once; (Overfall FM) playing: a tap pauses
                                                    * (on letting go), paused: a tap goes on from there; held half a
                                                    * second (sv_tick): FADE out over a bar, then stopped, from the 1
                                                    * (paused: stopped at once) */
        if (down) {
            if (!g->playing && !g->paused) {
                sa_play(g, true);
                u->play_down = false;
            } else {
                u->play_down = true;
                u->play_ms = 0;
            }
            return;
        }
        if (u->play_down) {
            u->play_down = false;
            if (g->playing) sa_pause(g);
            else sa_play(g, true);
            sv_msg(u, g->playing ? "PLAYING ON" : "PAUSED");
        }
        return;
    }
    if (b == SV_B_GLO) {                           /* (0.8.25) held: STYLE MIX (sv_tick); a tap on letting go */
        if (down) {
            u->glo_down = true;
            u->glo_ms = 0;
            return;
        }
        if (!u->glo_down) return;
        u->glo_down = false;
        down = true;
    }
    if (b == SV_B_HOME) {
        if (down) {
            u->home_down = true;
            u->home_ms = 0;
        } else if (u->home_down) {
            u->home_down = false;
            if (u->ml_state && u->home_ms < SV_MENU_HOLD_MS) { sv_ml_off(u, "LEARN: OFF"); return; }
            if (u->home_ms < SV_MENU_HOLD_MS && u->page == SV_PG_START && u->start_held) {   /* (Overfall FM) then MENU */
                u->start_held = false;
                sv_goto(u, SV_PG_MENU);
                u->menu_rec = u->menu2 = u->menu3 = u->menu4 = u->menu5 = u->menu6 = false;
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->page == SV_PG_MENU && !u->menu2) {   /* MENU: HOME its next page */
                u->menu2 = true;
                u->ml_sel = -1;
                u->force = true;
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->page == SV_PG_MENU && !u->menu_rec && !u->menu3) {   /* (0.9) REC */
                u->menu_rec = true;
                u->force = true;
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->page == SV_PG_MENU && !u->menu3) {   /* (Overfall FM) SYSTEM */
                u->menu3 = true;
                u->force = true;
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->page == SV_PG_MENU && !u->menu4 && !u->menu5) {   /* (Overfall FM)
                                                    * DIAG */
                u->menu5 = true;
                u->force = true;
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->page == SV_PG_MENU && u->menu5 && !u->menu6) {   /* (Overfall FM)
                                                    * CREDITS, after DIAG */
                u->menu6 = true;
                u->cred_ms = 0;
                u->force = true;
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->page == SV_PG_LAYER && u->sedit) {   /* (Overfall FM) SOUND
                                                    * EDIT: back to SOUND (SAVE: to SOUND EDIT) */
                if (u->mine_sv && u->view != SV_V_DRUMS) { u->mine_sv = 0; u->fx = 0; u->force = true; }
                else sv_sedit_leave(u);
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->page != SV_PG_MAIN) {
                int from = u->page == SV_PG_LAYER || u->page == SV_PG_EDIT ? sv_ord_of(u, u->view) : u->hsel;
                sv_view(u, SV_V_HOME);
                u->hsel = from;                    /* (Overfall FM) back home on the track you were on */
            } else if (u->home_ms < SV_MENU_HOLD_MS && u->home2) {   /* (Overfall FM) on a GROOVE page or ADD TRACK:
                                                    * back HOME (VIEW, the scopes and EQs, gone: too slow) */
                u->home2 = 0;
                u->force = true;
                u->bg_gen = 0;
            }
        }
        return;
    }
    {   /* MOVES: OCT- OCT+ EDIT REC act on a tap (let go before SV_MOVE_MS); held longer, a move (sv_tick) */
        int mv = b == SV_B_OCTDN ? SV_MV_WASH : b == SV_B_OCTUP ? SV_MV_THROW : b == SV_B_EDIT ? SV_MV_STOP :
                 b == SV_B_REC ? SV_MV_WOBBLE : -1;
        if (mv >= 0) {
            uint8_t bit = (uint8_t)(1u << mv);
            if (down) {
                u->hb_down |= bit;
                u->hb_ms[mv] = 0;
                return;
            }
            if (!(u->hb_down & bit)) return;
            u->hb_down &= (uint8_t)~bit;
            if (u->moves & bit) {                  /* a move: over */
                u->moves &= (uint8_t)~bit;
                return;
            }
            down = true;                           /* a tap: the button's own job, now */
        }
    }
    if (b == SV_B_ENV) {                           /* (Overfall FM) a tap: a track in (TRACKS); held: the drum fill,
                                                    * from the next beat (sv_tick), till let go */
        if (down) {
            u->env_down = true;
            u->env_fired = false;
            u->env_ms = 0;
            return;
        }
        if (!u->env_down) return;
        u->env_down = false;
        if (u->env_fired) { sa_fill(g, false); return; }
        if (sv_add_on(u)) {                        /* ADD TRACK open: closed again (SEQ adds, as it enters everywhere) */
            u->home2 = 0;
            u->force = true;
        } else {                                   /* elsewhere: the GROOVE's ADD TRACK page */
            sv_add_open(u);
        }
        return;
    }
    if (b == SV_B_FX) {                            /* (Overfall FM) a tap on letting go; held on a track's row: it out */
        if (down) {
            u->fx_down = true;
            u->fx_fired = false;
            u->fx_ms = 0;
            return;
        }
        if (!u->fx_down || u->fx_fired) { u->fx_down = false; return; }
        u->fx_down = false;
        down = true;
    }
    if (b == SV_B_ARP) {                           /* BREAK: held, the drums and the bass out; back on the 1 */
        sa_break(g, down);
        return;
    }
    if (b == SV_B_LFO) {                           /* SWEEP: held, the filter closes; let go: open */
        sa_sweep(g, down);
        if (down) sv_msg(u, "SWEEP");
        return;
    }
    if (!down)
        return;
    switch (b) {
    case SV_B_SEQ:                                 /* drop what waits; on STYLE: a fresh groove in it */
        if (u->page == SV_PG_START) { sv_start_go(u); break; }   /* (Overfall FM) the start page: go */
        if (u->page == SV_PG_MENU && u->menu2 && !u->menu_rec && !u->menu3) {   /* MIDI: SEQ clears the learned one shown */
            if (u->ml_sel >= 0 && u->ml_sel < sv_ml_count(u)) { sv_ml_cut(u, u->ml_sel); sv_msg(u, "CLEARED"); }
            break;
        }
        if (u->page == SV_PG_MENU && u->menu4) {   /* (Overfall FM) SESSIONS: SEQ loads or saves the one picked */
            if (!u->ss_act && u->ss_slot < 0) {    /* (Overfall FM) THE DEMO: Overfall's, made again (sa_fw.c) */
                u->req_act = SV_SA_DEMO;
                u->req_slot = 0;
                u->started = true;
                u->ss_start = false;
                sv_view(u, SV_V_HOME);
                break;
            }
            int k = sv_clampi(u->ss_slot, 0, SV_SESS - 1);
            if (!u->ss_act && !u->sess[k].used) { sv_msg(u, "THAT SESSION IS EMPTY"); break; }
            u->req_act = u->ss_act ? SV_SA_SSAVE : SV_SA_SLOAD;
            if (!u->ss_act) u->started = true;
            u->req_slot = k;
            if (!u->ss_act) { u->ss_start = false; sv_view(u, SV_V_HOME); }   /* (loaded: HOME, PLAY plays it) */
            break;
        }
        if (sv_add_on(u)) {                        /* (Overfall FM) ADD TRACK: the track picked in (SEQ: ENTER) */
            int a = sv_clampi(u->tk_pick, 0, SV_ADDS - 1), t = sv_add_slot(u, a);
            if (t < 0) sv_msg(u, sv_chords_in(u, a) ? "ONE CHORDS TRACK ONLY" : "EVERY TRACK IS IN");
            else {
                if (a) sv_role_put(u, t, a);      /* (its ROLE, a sound for it: the style's) */
                sv_track_inout(u, t, true);
            }
            break;
        }
        if (u->del_arm && sv_htrack(u) && sv_track_of_view(sv_hview(u)) == u->del_arm - 1) {   /* (Overfall FM) FX held
                                                    * armed it: SEQ deletes */
            int t = u->del_arm - 1;
            u->del_arm = 0;
            sv_track_inout(u, t, false);
            break;
        }
        if (u->page == SV_PG_EDIT) {               /* (Overfall FM) EDIT: SEQ is ENTER, done: kept (it is in the loop
                                                    * already), back to the track's page */
            sv_edit_live(u);
            u->page = SV_PG_LAYER;
            u->rec = false;
            u->force = true;
            /* (no message: what EDIT wrote is always kept) */
            break;
        }
        if (u->page == SV_PG_WIZ) {                /* (Overfall FM) NEW SONG: COMPOSE STEP BY STEP writes a song (PATTERNS
                                                    * 1-5, the CHAIN), COMPOSE A GROOVE one groove that grows, evolves */
            u->req_act = u->wz_mode ? SV_SA_COMPOSE : SV_SA_SONG;
            u->req_slot = 0;
            sv_view(u, SV_V_HOME);                 /* (both: HOME, what was made, to play) */
            break;
        }
        if (u->page == SV_PG_SETS) {               /* (Overfall FM) PATTERNS: SEQ is ENTER, the ACTION picked on the
                                                    * pattern picked (LOAD: it plays from the next bar); the glue does it */
            const sv_set_info *si = &u->sets[sv_clampi(u->set_slot, 0, SV_SLOTS - 1)];
            if (u->set_slot == SV_LAST && (u->set_act == SV_SA_STORE || u->set_act == SV_SA_CLEAR)) {
                sv_msg(u, "LAST KEEPS ITSELF");
                break;
            }
            if ((u->set_act == SV_SA_LOAD || u->set_act == SV_SA_CLEAR) && !si->used && !si->wait) {
                sv_msg(u, "THAT PATTERN IS EMPTY");
                break;
            }
            if (u->set_act == SV_SA_SONGW || u->set_act == SV_SA_COMPW) {   /* (Overfall FM) NEW SONG's page */
                sv_wiz_open(u, u->set_act == SV_SA_COMPW);
                break;
            }
            u->req_act = u->set_act;
            u->req_slot = u->set_slot;
            break;
        }
        if (u->page == SV_PG_MIXER && u->mixmute == 4 && !(g->playing && sa_build_peek(g) >= 0)) {
            /* LIVE: the mix set up, its START in, the rest waiting (a build playing: SEQ brings the next in) */
            u->req_act = SV_SA_LIVE;
            u->req_slot = sv_clampi(u->style_pick, 0, SAS_NSTYLES - 1);
            u->hot = 0, u->hot_ms = 700;
            break;
        }
        if (u->page == SV_PG_MIXER && u->mixmute == 3) {
            u->req_act = SV_SA_STYLE;
            u->req_slot = sv_clampi(u->style_pick, 0, SAS_NSTYLES - 1);
            u->hot = 0, u->hot_ms = 700;
            break;
        }
        if (u->page == SV_PG_LAYER && u->layer >= 0 && !u->sedit && sv_page_now(u) == SVP_HOME && !sa_pending(g)) {
            int nr = 0;                            /* (Overfall FM) SOUND: SEQ opens SOUND EDIT, its engine's pages (what
                                                    * waits to drop: SEQ drops it first, as anywhere) */
            sa_px_rows(sv_px_eng(u), &nr);
            if (nr) { u->sedit = true; u->fx = 0; u->mine_sv = 0; u->force = true; sv_msg(u, "SEQ: SAVE IT IN MINE"); break; }
        }
        if (u->page == SV_PG_LAYER && u->sedit && u->view != SV_V_DRUMS && (u->mine_sv || !sa_pending(g))) {   /* (0.9) SAVE */
            if (u->mine_sv) sv_mine_do(u); else sv_mine_open(u);
            break;
        }
        sa_drop(g);
        u->changed = true;
        break;
    case SV_B_REC:
        if (u->page == SV_PG_LAYER && u->layer >= 0 && sv_page_now(u) == SVP_GATE) {   /* GATE: its steps on the keys */
            u->rec = !u->rec;
            u->force = true;
            sv_msg(u, u->rec ? "REC: THE GATE ON THE KEYS" : "REC OFF: THE KEYS PLAY");
        } else if (g->rec_state) {                 /* (Overfall FM) REC again: the take ends */
            SV_LOCK();
            sa_rec(g, -1, false);
            SV_UNLOCK();
            u->force = true;
        } else if (sv_htrack(u) || (u->page == SV_PG_LAYER && u->layer >= 0)) {
            /* (Overfall FM) REC, as Overfall's: the track picked (HOME) or open, from the keys or MIDI, after a bar's
             * count-in; the drums on HOME every row (the kit across the keys), on a drum's page that row */
            int v = u->page == SV_PG_MAIN ? sv_hview(u) : u->view;
            int l = v == SV_V_DRUMS ? (u->page == SV_PG_MAIN ? SA_L_DRUM0 + SA_DROWS : u->layer) : sv_slot_of_view(v);
            SV_LOCK();
            sa_rec(g, l, true);
            SV_UNLOCK();
            u->force = true;
        } else if (u->page == SV_PG_EDIT) {
            sv_msg(u, "EDIT: THE KEYS WRITE");
        } else {
            sv_msg(u, "REC: PICK A TRACK FIRST");
        }
        break;
    case SV_B_EDIT:                                /* a layer's pattern editor, again: back to its page */
        if (u->page == SV_PG_LAYER && u->view == SV_V_DRUMS) {   /* (Overfall FM) DRUMS: DRUM EDIT in, and out */
            if (u->sedit) sv_sedit_leave(u); else sv_dedit_open(u);
            break;
        }
        if (u->page == SV_PG_EDIT) { u->page = SV_PG_LAYER; u->rec = false; u->force = true; }
        else if (u->page == SV_PG_LAYER && u->layer >= 0) sv_edit_open(u);
        break;
    case SV_B_GLO:                                 /* GLOBAL: MIXER, STYLE, LIVE, PATTERNS, CHAIN, MASTER, each press the next */
        if (u->page == SV_PG_MIXER && u->mixmute < 4) {   /* (Overfall FM: MUTE and SOLO on the MIXER's KNOB 4) */
            u->mixmute = u->mixmute < 3 ? 3 : u->mixmute + 1;
            if (u->mixmute == 3) u->style_pick = g->s.style;
            u->force = true;
        } else if (u->page == SV_PG_MIXER && u->mixmute == 4) {   /* (Overfall FM) after LIVE: PATTERNS (SONG retired) */
            u->sback = u->mback;
            sv_goto(u, SV_PG_SETS);
        } else if (u->page == SV_PG_SETS) {        /* PATTERNS, GLO: CHAIN (Sardine's SONG page) */
            u->mback = u->sback;
            u->mixmute = 5;
            sv_goto(u, SV_PG_MIXER);
        } else if (u->page == SV_PG_MIXER && u->mixmute == 5) {   /* CHAIN, GLO: MASTER */
            u->mixmute = 6;
            u->force = true;
        } else if (u->page == SV_PG_MIXER) {
            if (u->mback == SV_PG_LAYER) { u->page = SV_PG_LAYER; u->force = true; }
            else sv_view(u, SV_V_HOME);
        } else {
            u->mback = u->page == SV_PG_LAYER ? SV_PG_LAYER : SV_PG_MAIN;
            u->mixmute = 0;
            sv_goto(u, SV_PG_MIXER);
        }
        break;
    case SV_B_FX:
        u->del_arm = 0;
        if (sv_htrack(u)) {                        /* (Overfall FM) a track picked: open it */
            sv_view(u, sv_hview(u));
            break;
        }
        if (u->page == SV_PG_MAIN) {               /* HOME, the GROOVE picked: its pages, PARTS and SPACE */
            u->home2 = u->home2 == 0 ? 2 : u->home2 == 2 ? 1 : u->home2 == 1 ? 4 : 0;   /* (FILTER .., PARTS, SPACE, ADD TRACK;
                                                    * VIEW: back to FILTER FEEL PUMP SPACE) */
            if (u->home2 == 4) sv_tk_next(u, 0);
            u->force = true;
            break;
        }
        if (u->page == SV_PG_MIXER) break;         /* (GLO turns its pages) */
        if (u->page == SV_PG_LAYER) {
            int p[SV_MAXPAGES], n = sv_pages(u, p);
            u->fx = (u->fx + 1) % n;
            u->force = true;
        }
        break;
    case SV_B_SCL:                                 /* SCL's pages: KEY, KEY 2 (CHORD), then back (a button turns its own) */
        if (u->page == SV_PG_KEY && !u->key2 && !u->key3 && u->g->ed_harm.prog == SA_PROG_MY) {
            u->key3 = true;                        /* (Overfall FM) MY CHORDS: between KEY and KEY 2 */
            u->force = true;
        } else if (u->page == SV_PG_KEY && !u->key2) {
            u->key3 = false;
            u->key2 = true;
            u->force = true;
        } else if (u->page == SV_PG_KEY) {
            u->key2 = false;
            if (u->back == SV_PG_LAYER) { u->page = SV_PG_LAYER; u->force = true; }
            else sv_view(u, SV_V_HOME);
        } else {
            u->back = u->page == SV_PG_LAYER ? SV_PG_LAYER : SV_PG_MAIN;
            u->key2 = u->key3 = false;
            sv_goto(u, SV_PG_KEY);
        }
        break;
    case SV_B_SAVE:                                /* (Overfall FM) SAVE: SESSIONS (SEQ saves the whole groove into the
                                                    * one picked); again: PATTERNS on STORE (SEQ: the groove as it sounds
                                                    * into the pattern picked); again: SESSIONS */
        if (u->page == SV_PG_MENU && u->menu4 && !u->ss_start) {
            u->set_act = SV_SA_STORE;
            if (u->set_slot >= SV_LAST) u->set_slot = 0;
            sv_goto(u, SV_PG_SETS);
        } else {
            sv_goto(u, SV_PG_MENU);
            u->menu2 = u->menu3 = u->menu4 = true;
            u->menu5 = u->menu6 = false;
        u->menu5 = u->menu6 = false;
            u->ss_start = false;
            u->ss_act = 1;                         /* (SAVE's SESSIONS: SAVE only; LOAD is the start page's) */
            if (u->ss_slot < 0) u->ss_slot = 0;
            u->force = true;
        }
        break;
    case SV_B_OCTDN: case SV_B_OCTUP: {
        char m[16], a[8];
        u->oct = sv_clampi(u->oct + (b == SV_B_OCTUP ? 1 : -1), -2, 2);
        sv_cpy(m, "KEYS OCT ", sizeof m);
        if (u->oct > 0) sv_cat(m, "+", sizeof m);
        sv_fmt_int(a, u->oct);
        sv_cat(m, a, sizeof m);
        sv_msg(u, m);
        break;
    }
    default: break;
    }
}

/* (Overfall FM) EDIT's keys, as Overfall's: a key (or a MIDI note) on a step, heard as it goes down; let go, the step's
 * note (a drum's hit), the same again a sixteenth longer up to the bar's end; held SV_EDIT_HOLD, the step's note off.
 * A drum: the 16 lowest keys are the steps; a synth track: the key is the note, on the step KNOB 1 picked */
/* (Overfall FM) EDIT is live, as Overfall's and every step sequencer's: what the page changes is in the loop at once
 * (heard the next time round), nothing waits for SEQ; FILL's CURR takes it back */
static void sv_edit_live(sa_ui *u)
{
    sa_groove *g = u->g;
    int l = u->layer;
    bool de = u->page == SV_PG_LAYER && u->sedit && u->view == SV_V_DRUMS;   /* (Overfall FM) DRUM EDIT: live too */
    if ((u->page != SV_PG_EDIT && !de) || l < 0 || l >= SA_LAYERS) return;
    if (!memcmp(&g->ed[l], &g->s.code[l], sizeof g->ed[l])) return;
    SV_LOCK();
    g->s.code[l] = g->ed[l];
    sa_evolve_stale(g);                            /* (EVOLVE's turn written ahead: again, with it) */
    SV_UNLOCK();
    u->changed = true;
}
static void sv_edit_down(sa_ui *u, int id, bool midi, int st, int pitch)
{
    for (int i = 0; i < SV_EH; ++i) {
        if (u->eh[i].on) continue;
        if (u->eh[i].wait) continue;              /* (Overfall FM: a note kept for a chord) */
        u->eh[i].on = 1, u->eh[i].done = 0, u->eh[i].midi = midi, u->eh[i].id = (int16_t)id, u->eh[i].ms = 0;
        u->eh[i].st = (int8_t)st, u->eh[i].layer = (int8_t)u->layer, u->eh[i].pitch = (uint8_t)sv_clampi(pitch, 0, 127);
        return;
    }
}
static bool sv_edit_up(sa_ui *u, int id, bool midi)
{
    for (int i = 0; i < SV_EH; ++i) {
        if (!u->eh[i].on || u->eh[i].id != id || u->eh[i].midi != midi) continue;
        u->eh[i].on = 0;
        int el = u->eh[i].layer;
        if (!u->eh[i].done && el >= 0 && el < SA_LAYERS && sa_chord_can(&u->g->s, &u->g->ed[el])) {
            bool more = false;                     /* (Overfall FM) keys together on a step: written as the last goes up
                                                    * (MODE CHORD: the chord from the lowest; MODE NOTE: their chord) */
            for (int j = 0; j < SV_EH; ++j)
                if (j != i && u->eh[j].on && !u->eh[j].done && u->eh[j].layer == el && u->eh[j].st == u->eh[i].st)
                    more = true;
            if (more) { u->eh[i].wait = 1; return true; }   /* (kept: its note, for the chord) */
            int nn[SV_EH], n = 0;
            for (int j = 0; j < SV_EH; ++j)
                if (u->eh[j].wait && u->eh[j].layer == el && u->eh[j].st == u->eh[i].st) {
                    nn[n++] = u->eh[j].pitch;
                    u->eh[j].wait = 0;
                }
            nn[n++] = u->eh[i].pitch;
            if (n > 1) {
                if (sa_chordy(&u->g->s, &u->g->ed[el])) {
                    int lo = nn[0];
                    for (int j = 1; j < n; ++j) if (nn[j] < lo) lo = nn[j];
                    sa_step_press(u->g, el, u->eh[i].st, lo, false);
                } else {
                    sa_step_chord(u->g, el, u->eh[i].st, nn, n);
                }
                u->changed = true;
                sv_edit_live(u);
                return true;
            }
        }
        if (!u->eh[i].done) sa_step_press(u->g, u->eh[i].layer, u->eh[i].st, u->eh[i].pitch, false);
        u->changed = true;
        sv_edit_live(u);
        return true;
    }
    return false;
}
static void sv_edit_held(sa_ui *u, int ms)
{
    if (u->page != SV_PG_EDIT) {                   /* (EDIT left with a key down: nothing written) */
        for (int i = 0; i < SV_EH; ++i) u->eh[i].on = u->eh[i].wait = 0;
        return;
    }
    for (int i = 0; i < SV_EH; ++i) {
        if (!u->eh[i].on || u->eh[i].done || (u->eh[i].ms += (int16_t)ms) < SV_EDIT_HOLD) continue;
        u->eh[i].done = 1;
        sa_step_press(u->g, u->eh[i].layer, u->eh[i].st, u->eh[i].pitch, true);
        u->changed = true;
        sv_edit_live(u);
    }
}
/* a key on EDIT (k: the key, pitch: what it sounds; MIDI: k from the note) */
static bool sv_edit_key(sa_ui *u, int k, int pitch, bool down, bool midi)
{
    sa_groove *g = u->g;
    int id = midi ? pitch : k;
    if (!down) {
        bool had = sv_edit_up(u, id, midi);
        if (u->key_sent[k] >= 0) { sa_key_chord(g, k, u->key_sent[k], false, u->layer); u->key_sent[k] = -1; }
        return had;
    }
    if (u->layer >= 0 && u->layer < SA_LAYERS && sa_chordy(&g->s, &g->ed[u->layer]) && sa_chord_inv(g, pitch) < 0)
        return true;                               /* (Overfall FM) MODE CHORD: a key not in the chord, nothing */
    sv_edit_down(u, id, midi, sv_clampi(u->scur, 0, 15), pitch);   /* (Overfall FM: a synth's; the drums: DRUM EDIT) */
    u->key_sent[k] = pitch;
    if (midi) sa_key(g, k, pitch, true, u->layer); /* (MIDI: the notes as played; a key: MODE CHORD its chord) */
    else sa_key_chord(g, k, pitch, true, u->layer);
    u->changed = true;
    return true;
}
bool sv_edit_midi(sa_ui *u, int note, bool down)
{
    if (!down) {                                   /* (a note down on EDIT: its release too, wherever) */
        for (int i = 0; i < SV_EH; ++i)
            if (u->eh[i].on && u->eh[i].midi && u->eh[i].id == note)
                return sv_edit_key(u, ((note - SV_KEY_LO) % 27 + 27) % 27, note, false, true);
        return false;
    }
    if (u->page != SV_PG_EDIT || u->layer < 0) return false;
    return sv_edit_key(u, ((note - SV_KEY_LO) % 27 + 27) % 27, note, true, true);
}

/* (Overfall FM) the layer MIDI IN plays, as the keys would: HOME's picked track (DRUMS: the kit), a track's open page;
 * -1 none (HOME with nothing picked, the start page, STEP BY STEP, MENU) */
int sv_midi_layer(sa_ui *u)
{
    if (u->page == SV_PG_START || u->page == SV_PG_WIZ || u->page == SV_PG_MENU) return -1;
    if (u->page == SV_PG_MAIN) {
        if (!sv_htrack(u)) return -1;
        int v = sv_hview(u);
        return v == SV_V_DRUMS ? SA_L_DRUM0 : sv_slot_of_view(v);
    }
    if (sv_on_layer(u) && u->layer >= 0) return u->layer;
    return sv_on_layer(u) && sv_drum_view(u) ? SA_L_DRUM0 : -1;
}

int sv_midi_fixed(const sa_ui *u, int ch)
{
    for (int t = 0; t < SA_TRACKS; ++t)            /* (a track not in the groove: none, the channel as any other) */
        if (u->midi_in[SV_TK_PART[t]] == ch + 1 && sa_track_in(u->g, t))
            return t == SA_TK_DRUMS ? SA_L_DRUM0 : sv_slot_of_view(SV_TK_VIEW[t]);
    return -1;
}

void sv_key(sa_ui *u, int note, bool down)
{
    if (note < SV_KEY_LO || note > SV_KEY_HI)
        return;
    int k = note - SV_KEY_LO;
    if (!down && u->key_home[k] != -1) {          /* (Overfall FM) a key HOME's picked track played, let go */
        int h = u->key_home[k];
        u->key_home[k] = -1;
        if (h <= -2) sa_key_drum(u->g, k, -2 - h, false);
        else if (u->key_sent[k] >= 0) {
            SV_LOCK();
            sa_rec_note(u->g, h, u->g->key_note[k], 0, false);
            SV_UNLOCK();
            sa_key_chord(u->g, k, u->key_sent[k], false, h);
        }
        u->key_sent[k] = -1;
        return;
    }
    if (down && u->page == SV_PG_MAIN && u->home2 != 3 && !sv_htrack(u))
        return;                                    /* (Overfall FM) HOME, the GROOVE or TRACKS picked: the keys play nothing */
    if (down && (u->page == SV_PG_START || u->page == SV_PG_WIZ || u->page == SV_PG_MENU))
        return;                                    /* (Overfall FM) the start page (where it boots), STEP BY STEP, MENU:
                                                    * the keys quiet */
    if (down && u->page == SV_PG_KEY && u->key3) { /* (Overfall FM) MY CHORDS: a key the chord's root */
        sa_harm *h = &u->g->ed_harm;
        int n = sv_clampi(h->myn, 1, 8), j = sv_clampi(u->myslot, 0, n - 1);
        h->my[j] = (uint8_t)((h->my[j] & 0xF0) | ((note % 12 + 12) % 12));
        u->changed = true;
        return;
    }
    if (down && sv_htrack(u)) {
        /* (Overfall FM) HOME, a track picked: the keys play along on it, or try its sound when stopped, as Overfall's */
        int v = sv_hview(u);                       /* (no message: the key's sound is heard) */
        if (v == SV_V_DRUMS) {                     /* DRUMS: the kit's drums across the keys, kick lowest */
            int dv = sv_key_dv(u->g, k);
            u->key_home[k] = (int8_t)(-2 - dv);
            sa_key_drum(u->g, k, dv, true);
            SV_LOCK();
            sa_rec_note(u->g, SA_L_DRUM0 + k % SA_DROWS, 60, 104, true);   /* (REC: into the row the key plays) */
            SV_UNLOCK();
            return;
        }
        int layer = sv_slot_of_view(v);
        u->key_home[k] = (int8_t)layer;
        u->key_sent[k] = note + 12 * u->oct;
        sa_key_chord(u->g, k, u->key_sent[k], true, layer);
        SV_LOCK();
        sa_rec_note(u->g, layer, u->g->key_note[k], 104, true);   /* (REC: the note as it sounds) */
        SV_UNLOCK();
        return;
    }
    if (u->page == SV_PG_LAYER && u->sedit && u->view == SV_V_DRUMS && u->layer >= 0) {
        sv_dedit_key(u, k, note, down);           /* (Overfall FM) DRUM EDIT: black keys the drums, white the steps */
        return;
    }
    bool lay = sv_on_layer(u) && u->layer >= 0;
    if (!lay && sv_drum_view(u)) {                 /* DRUMS with no drum picked: silent, never LEAD (a held key let go) */
        if (!down && u->key_sent[k] >= 0) {
            sa_key_chord(u->g, k, u->key_sent[k], false, SA_L_LEAD);
            u->key_sent[k] = -1;
        }
        return;
    }
    int layer = lay ? u->layer : SA_L_LEAD;
    if (lay && u->rec && u->page == SV_PG_LAYER) {   /* (outside EDIT the keys play; only GATE's REC sets its steps) */
        if (sv_page_now(u) == SVP_GATE && k < 16) {  /* the gate's steps */
            if (down) {
                sa_gate_step(u->g, u->layer, k);
                u->changed = true;
            }
            return;
        }
    }
    if (lay && sv_steps_on(u)) {
        /* EDIT, a synth track: the key's note on the step KNOB 1 picked (CHORD: the chord), heard as it is pressed */
        sv_edit_key(u, k, note + 12 * u->oct, down, false);
        return;
    }
    if (lay && u->view == SV_V_DRUMS) {            /* DRUMS: every key plays the drum picked (nothing else, ever) */
        if (u->g->ed[u->layer].type != SA_T_DRUM) return;
        int dv = u->g->ed[u->layer].sound;
        if (down) {
            SV_LOCK();
            sa_rec_note(u->g, u->layer, 60, 104, true);   /* (Overfall FM) REC: a hit on this row */
            SV_UNLOCK();
        }
        sa_key_drum(u->g, k, dv, down);
        return;
    }
    if (down) {
        u->key_sent[k] = note + 12 * u->oct;
        sa_key_chord(u->g, k, u->key_sent[k], true, layer);
        SV_LOCK();
        sa_rec_note(u->g, layer, u->g->key_note[k], 104, true);   /* (Overfall FM) REC: the note as it sounds */
        SV_UNLOCK();
    } else {
        SV_LOCK();
        sa_rec_note(u->g, layer, u->g->key_note[k], 0, false);
        SV_UNLOCK();
        sa_key_chord(u->g, k, u->key_sent[k], false, layer);
        u->key_sent[k] = -1;
    }
}

/* (Overfall FM) the melodic (synth) track picked on HOME or open: its slot; else -1 */
static int sv_mel_layer(const sa_ui *u)
{
    int v = u->page == SV_PG_MAIN ? (sv_htrack(u) ? sv_hview(u) : -1) : sv_on_layer(u) ? u->view : -1;
    if (v < 0 || v == SV_V_HOME || v == SV_V_DRUMS) return -1;
    int l = sv_slot_of_view(v);
    return l >= 0 && l < SA_LAYERS && u->g->s.code[l].type == SA_T_SYNTH ? l : -1;
}
bool sv_key_leds(const sa_ui *u, uint32_t *full, uint32_t *dim)
{
    *full = *dim = 0;
    if (u->page == SV_PG_LAYER && u->sedit && u->view == SV_V_DRUMS && u->layer >= 0) {   /* (Overfall FM) DRUM EDIT: the
                                                    * picked drum's steps and key full, the other drums' keys dim */
        const sa_groove *g = u->g;
        for (int k = 0; k < 27; ++k) {
            int w = sv_white_of(k), b = sv_black_of(k);
            if (w >= 0 && w < 16) {
                if (g->ed[u->layer].type == SA_T_DRUM && ((sv_ed_bits(u, u->layer) >> w) & 1u)) *full |= 1u << k;
                else *dim |= w % 4 == 0 ? 1u << k : 0u;
            } else if (b >= 0 && b < SA_DROWS) {
                if (SA_L_DRUM0 + b == u->layer) *full |= 1u << k;
                else if (g->ed[SA_L_DRUM0 + b].type == SA_T_DRUM) *dim |= 1u << k;
            }
        }
        return true;
    }
    if (!sv_on_layer(u) || u->layer < 0) return false;
    if (u->page != SV_PG_EDIT && !(u->rec && sv_page_now(u) == SVP_GATE)) return false;   /* (EDIT; GATE's REC) */
    const sa_groove *g = u->g;
    int l = u->layer;
    if (u->view == SV_V_DRUMS) return false;        /* (Overfall FM: DRUM EDIT's own, above) */
    if (sv_page_now(u) == SVP_GATE) {
        const sa_gate *e = &g->ed_gate[l];
        *dim = 0xFFFFu;
        *full = sa_gate_on(e) ? sa_gate_mask(e) : 0;
        return true;
    }
    sa_code o = g->ed[l];                          /* (a composed note, relative to the chord: the note it is now) */
    sa_own_make((sa_groove *)g, &o);
    const sa_code *e = &o;
    int st = sv_clampi(u->scur, 0, 15);
    for (int k = 0; k < 27; ++k) {                 /* (Overfall FM) the chord's notes half lit, the step's note full */
        int nn = SV_KEY_LO + k + 12 * u->oct, pc = nn % 12;
        if (pc == g->chord_pc[0] || pc == g->chord_pc[1] || pc == g->chord_pc[2]) *dim |= 1u << k;
        if (e->own && e->sn[st] != SA_NO_NOTE && !((e->chord >> st) & 1u) && g->ed_harm.key + e->sn[st] == nn)
            *full |= 1u << k;
        if (((e->chord >> st) & 1u) && e->cmode == SA_CM_NOTE && e->sn[st] > 2) {   /* (Overfall FM) its own chord:
                                                    * its notes full */
            if (sa_ft_has(e, st, g->ed_harm.key, nn)) *full |= 1u << k;
        } else if (((e->chord >> st) & 1u) && pc == g->chord_pc[sa_step_inv(e, st)])   /* (a chord step: the keys of
                                                    * its lowest note full) */
            *full |= 1u << k;
    }
    return true;
}

uint32_t sv_play_keys(const sa_ui *u)
{
    const sa_groove *g = u->g;
    if (!g->playing && !(sv_on_layer(u) && u->view == SV_V_DRUMS)) return 0;
    if (u->page == SV_PG_MAIN && u->home2 != 3 && u->home2 != 4 && !sv_htrack(u)) {   /* (0.9.2) the GROOVE picked: its keys
                                                    * play nothing, so they show the chord playing, all over */
        uint32_t m = 0;
        for (int k = 0; k < 27; ++k) {
            int pc = (SV_KEY_LO + k) % 12;
            if (pc == g->chord_pc[0] || pc == g->chord_pc[1] || pc == g->chord_pc[2]) m |= 1u << k;
        }
        return m;
    }
    if (sv_on_layer(u) && u->view == SV_V_DRUMS && u->layer >= 0) {                   /* the drum picked: its own note (General MIDI), on the keys */
        const sa_code *e = &g->ed[u->layer];
        if (e->type != SA_T_DRUM) return 0;
        int k = sa_dv_gm(e->sound);
        while (k < SV_KEY_LO) k += 12;
        while (k > SV_KEY_HI) k -= 12;
        return 1u << (k - SV_KEY_LO);
    }
    if (u->page == SV_PG_MAIN && sv_htrack(u) && sv_hview(u) == SV_V_DRUMS) {   /* (Overfall FM) HOME, DRUMS picked: the
                                                    * keys of the drums hitting light up, each key that plays that drum */
        if (g->s.dmute || !g->s.dvol || (g->solo && !(g->solo & (1u << SA_PART_DRUMS)))) return 0;
        uint32_t m = 0;
        for (int i = 0; i < g->nheld && i < SA_HELD; ++i) {   /* (the audio's list, read as it is: only lights) */
            if (g->held[i].part != SA_PART_DRUMS) continue;
            for (int k = 0; k < 27; ++k)
                if (sa_dv_gm(sv_key_dv(g, k)) == g->held[i].note) m |= 1u << k;
        }
        return m;
    }
    int l = sv_mel_layer(u);                       /* (Overfall FM) the melodic track picked (HOME) or open, as the half
                                                    * lit chord; muted or out by a SOLO: only the chord, to play along */
    if (l < 0) return 0;
    int part = g->s.code[l].part, n = g->nheld;
    if (g->s.live[l].mute || (g->solo && part < 8 && !(g->solo & (1u << part)))) return 0;
    uint32_t m = 0;
    for (int i = 0; i < n && i < SA_HELD; ++i) {   /* (the audio's list, read as it is: only lights) */
        if (g->held[i].part != part) continue;
        int k = g->held[i].note - 12 * u->oct;
        while (k < SV_KEY_LO) k += 12;
        while (k > SV_KEY_HI) k -= 12;
        m |= 1u << (k - SV_KEY_LO);
    }
    return m;
}

/* (Overfall FM) the synth track selected (picked on HOME, or open): the notes that fit the chord playing half lit on
 * the keys, its TRANSPOSE counted (a key sounds that much higher); the drums, the GROOVE, other pages: none */
uint32_t sv_play_dim(const sa_ui *u)
{
    const sa_groove *g = u->g;
    int l = sv_mel_layer(u);
    if (l < 0) return 0;
    int p = g->s.code[l].part, tr = p < SA_SYNTHS ? g->s.trans[p] : 0;
    uint32_t m = 0;
    for (int k = 0; k < 27; ++k) {
        int pc = ((SV_KEY_LO + k + tr) % 12 + 12) % 12;
        if (pc == g->chord_pc[0] || pc == g->chord_pc[1] || pc == g->chord_pc[2]) m |= 1u << k;
    }
    return m;
}

void sv_tick(sa_ui *u, int ms)
{
    sv_roll_take(u);                               /* (0.9) */
    sa_groove *g = u->g;
    g->freeze = (uint8_t)((g->freeze & 1u) | (u->page == SV_PG_EDIT || u->sedit ? 2u : 0u));   /* (Overfall FM) FREEZE:
                                                    * on by itself while an edit page is open (EDIT, DRUM EDIT, SOUND EDIT) */
    if (u->dhold >= 0 && u->dhold_ms < 10000) u->dhold_ms = (int16_t)(u->dhold_ms + ms);   /* (DRUM EDIT's held step) */
    if (g->playing || (u->page != SV_PG_START && u->page != SV_PG_MENU))
        u->started = true;                         /* (Overfall FM) a groove played, or worked on (any page past the
                                                    * start page but MENU: GENERATE, a track, an edit): it is the one
                                                    * CONTINUE goes back to, LAST not loaded over it */
    if (g->msg_new) {
        g->msg_new = 0;
        sv_msg(u, g->msg);
    }
    if (u->hot_ms > 0) u->hot_ms -= ms;
    if (u->msg_ms > 0 && (u->msg_ms -= ms) <= 0) u->force = true;   /* (the message gone: the page under it again) */
    if (u->busy_ms > 0) u->busy_ms -= ms;           /* (the head's sig sees it blink and go) */
    if (u->page == SV_PG_MENU && u->menu6) {        /* (Overfall FM) CREDITS: scrolling */
        u->cred_ms += ms;
        u->force = true;
    }
    sv_edit_held(u, ms);
    sv_edit_live(u);                               /* (EDIT: GENERATE, a fill: in the loop too) */
    if (u->main_ms > 0) u->main_ms -= ms;
    if (u->un_ms < 10000) u->un_ms = (uint16_t)(u->un_ms + ms);
    sv_un_note(u);
    for (int h = 0; h < 2; ++h) {                  /* (Overfall FM) SAVE held: CATCH; SCL held: UNDO */
        uint8_t bit = (uint8_t)(1u << h);
        if (!(u->ho_down & bit) || (u->ho_fired & bit)) continue;
        u->ho_ms[h] = (uint16_t)(u->ho_ms[h] + ms);
        if (u->ho_ms[h] < SV_NEW_MS) continue;
        u->ho_fired |= bit;
        if (h) { if (u->req_act < 0) u->req_act = SV_SA_UNDO; continue; }
        int l = 0;
        SV_LOCK();
        int r = sa_catch(g, &l);
        SV_UNLOCK();
        if (r == SA_CATCH_DONE) {
            char m[24] = "CAUGHT: ";
            sv_cat(m, sv_pname(u, g->s.code[l].type == SA_T_DRUM ? SA_PART_DRUMS : g->s.code[l].part), sizeof m);
            sv_msg(u, m);
            u->changed = true;
            u->un_dirty = true;
            u->force = true;
        } else {
            sv_msg(u, r == SA_CATCH_STOPPED ? "CATCH: PRESS PLAY FIRST" : "NOTHING TO CATCH");
        }
    }
    if (u->seq_down && !u->seq_fired && (u->seq_ms += ms) >= SV_NEW_MS && u->req_act < 0) {   /* SEQ held: NEW */
        u->seq_fired = true;
        /* (Overfall FM) SEQ held: GENERATE, as Overfall's F4: the track picked (HOME) or open; on the GROOVE new chords
         * and every track */
        int v = u->page == SV_PG_MAIN ? (u->home2 == 3 ? SV_V_HOME : sv_hview(u)) : u->view;
        sv_generate(u, v, false);
    }
    for (int mv = 0; mv < SV_MOVES; ++mv)          /* MOVES: held long enough */
        if ((u->hb_down >> mv) & 1u && !((u->moves >> mv) & 1u) && (u->hb_ms[mv] += ms) >= SV_MOVE_MS) {
            static const char *const N[SV_MOVES] = {"WASH", "THROW", "TAPE STOP", "WOBBLE"};
            u->moves |= (uint8_t)(1u << mv);
            sv_msg(u, N[mv]);
        }
    if (u->g->ed_solo) {                           /* EDIT's SOLO: only in a drum's EDIT; another drum picked: it */
        int l = u->layer;
        if (!(u->page == SV_PG_LAYER && u->sedit) || u->view != SV_V_DRUMS || l < SA_L_DRUM0 || l >= SA_LAYERS)   /* ((Overfall FM)
                                                    * DRUM EDIT's) */
            u->g->ed_solo = 0;
        else u->g->ed_solo = (uint8_t)(l + 1);
    }
    if (u->env_down && !u->env_fired && (u->env_ms += ms) >= SV_MOVE_MS) {   /* (Overfall FM) ENV held: the fill */
        u->env_fired = true;
        sa_fill(u->g, true);
    }
    if (u->fx_down && !u->fx_fired && (u->fx_ms += ms) >= SV_MENU_HOLD_MS) {   /* (Overfall FM) FX held on a track: out */
        u->fx_fired = true;
        if (sv_htrack(u)) {                        /* (as Overfall's: armed, then FX again within 2 s) */
            int t = sv_clampi(sv_track_of_view(sv_hview(u)), 0, SA_TRACKS - 1);
            char m[32] = "SEQ: DELETE ";
            sv_cat(m, sv_vname(u, SV_TK_VIEW[t]), sizeof m);
            u->del_arm = t + 1;
            u->del_ms = 2000;
            sv_msg(u, m);
        } else {
            sv_msg(u, "FX HELD ON A TRACK: DELETE IT");
        }
    }
    if (u->del_arm && (u->del_ms -= ms) <= 0) u->del_arm = 0;   /* (Overfall FM) DELETE armed: two seconds */
    if (u->play_down && (u->play_ms += ms) >= 500) {   /* PLAY held: FADE (paused: stopped, from the 1) */
        u->play_down = false;
        if (u->g->playing) {
            sa_fade_out(u->g);
            sv_msg(u, "FADING OUT");
        } else {
            sa_play(u->g, false);
            sv_msg(u, "STOPPED: FROM THE 1");
        }
    }
    if (u->home_down) {
        u->home_ms += ms;
        if (u->home_ms >= SV_MENU_HOLD_MS && !(u->page == SV_PG_START && u->start_held)) {
            sv_goto(u, SV_PG_START);               /* (Overfall FM) HOME held: the start page first; HOME then: MENU,
                                                    * MIDI OUT, SYSTEM, and back (SESSIONS: SAVE's) */
            u->start_pick = 0;
            u->start_held = true;
            u->menu_rec = u->menu2 = false;
            u->menu3 = false;
            u->menu4 = false;
            u->menu5 = u->menu6 = false;
            u->rec = false;
            u->home_down = false;
        }
    }
}
