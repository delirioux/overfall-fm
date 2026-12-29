/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM's screen and controls on the host: firmware/src/sa_ui.c drawn by Felucca's gfx.c into a 240 x 240 frame,
 * the layers running (their notes counted, no sound), the controls driven as a player would, every page in every
 * palette written out, and the layout lint (from Tuna's and Flyfish's UI tests): every text inside its canvas, not
 * cut, not ellipsised unless it is a name, no two texts of one canvas overlapping.
 *   tests/sa_ui_test.sh [OUTDIR]     (exit 0: all passed; PNGs and a GIF of MAIN under OUTDIR) */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        checks++;                                                          \
        if (!(cond)) {                                                     \
            fails++;                                                       \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                    \
            printf(__VA_ARGS__);                                           \
            printf("\n");                                                  \
        }                                                                  \
    } while (0)

/* ---- the layout lint: the ink boxes of one canvas, checked when it is blitted -------------------------- */
typedef struct { int x0, y0, x1, y1, flags; char s[24]; } box;
static box boxes[256];
static int nbox;
static const char *lint_where = "";
static int lint_findings;
static void hook_text(int x0, int y0, int x1, int y1, const char *s, int flags)
{
    if (nbox < 256) {
        box *b = &boxes[nbox++];
        b->x0 = x0; b->y0 = y0; b->x1 = x1; b->y1 = y1; b->flags = flags;
        strncpy(b->s, s, sizeof b->s - 1);
        b->s[sizeof b->s - 1] = 0;
    }
}
#define GFX_HOOK_TEXT(x0, y0, x1, y1, s, flags) hook_text((x0), (y0), (x1), (y1), (s), (flags))
#define GFX_HOOK_BLIT(x, y, r0) ((void)0)
#define GFX_HOOK_BEGIN() (nbox = 0)
#define GFX_HOOK_PIXELS(n) ((void)0)

static uint16_t fb[240 * 240];
static void lint_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    for (int i = 0; i < nbox; ++i) {
        box *b = &boxes[i];
        if (b->x1 <= b->x0)
            continue;
        bool name = (b->flags & 8) != 0;            /* free text (a name, a message) may be ellipsised */
        if (b->x0 < 0 || b->y0 < 0 || b->x1 > (int)w || b->y1 > (int)h) {
            printf("LINT %s: \"%s\" leaves its canvas (%d,%d..%d,%d of %ux%u at %u,%u)\n", lint_where, b->s, b->x0,
                   b->y0, b->x1, b->y1, w, h, x, y);
            lint_findings++;
        }
        if ((int)x + b->x1 > 240 || (int)y + b->y1 > 240) {
            printf("LINT %s: \"%s\" off the screen\n", lint_where, b->s);
            lint_findings++;
        }
        if ((b->flags & 1) && !name) {
            printf("LINT %s: \"%s\" ellipsised\n", lint_where, b->s);
            lint_findings++;
        }
        for (int j = i + 1; j < nbox; ++j) {
            box *c = &boxes[j];
            if (c->x1 <= c->x0)
                continue;
            if (b->x0 < c->x1 && c->x0 < b->x1 && b->y0 < c->y1 && c->y0 < b->y1) {
                printf("LINT %s: \"%s\" overlaps \"%s\" (%d,%d..%d,%d / %d,%d..%d,%d)\n", lint_where, b->s, c->s, b->x0,
                       b->y0, b->x1, b->y1, c->x0, c->y0, c->x1, c->y1);
                lint_findings++;
            }
        }
    }
    nbox = 0;
}
static void lcd_sync(void) {}
static uint32_t blits;
static uint32_t sv_draws_total(void) { return blits; }
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    blits++;
    lint_blit(x, y, w, h);
    for (uint32_t j = 0; j < h && y + j < 240; j++)
        for (uint32_t i = 0; i < w && x + i < 240; i++)
            fb[(y + j) * 240 + x + i] = p[j * w + i];
}
#define main hostsim_main
#include "hostsim.c"                               /* (core.h, the matrix: sa_sounds.h's track settings) */
#undef main
#include "gfx.c"
#include "sa_layer.h"
#include "sa_sounds.h"
#include "sa_ui.c"
/* (the firmware's glue, sa_fw.c, is not in this test: what the shared sources call of it, nothing) */
static int sa_midi_ours(uint32_t ch) { (void)ch; return 0; }
static void sa_midi_rec(uint32_t part, uint32_t note, uint32_t vel) { (void)part; (void)note; (void)vel; }
static int sa_midi_in_note(uint32_t ch, uint32_t note, uint32_t vel) { (void)ch; (void)note; (void)vel; return 0; }
static int sa_midi_in_cc(uint32_t ch, uint32_t cc, uint32_t v) { (void)ch; (void)cc; (void)v; return 0; }
static void sa_midi_in_pc(uint32_t ch, uint32_t n) { (void)ch; (void)n; }
static int sa_midi_echo(uint32_t ch, uint32_t note) { (void)ch; (void)note; return 0; }
static int sa_midi_away(uint32_t ch) { (void)ch; return 0; }
static int sa_midi_part(uint32_t ch) { (void)ch; return 0; }
float sv_px_preset(int sound, int i)          /* (the glue's: here a value halfway, the synth not linked) */
{ int n; const sa_pxd *d = sa_px_list(sas_of_engine(sound), &n); return d && i >= 0 && i < n ? (d[i].lo + d[i].hi) * 0.5f : 0.0f; }
static int sa_midi_edit(uint32_t note, uint32_t vel) { (void)note; (void)vel; return 0; }
static void sa_midi_rt(uint32_t status, uint32_t ms) { (void)status; (void)ms; }
static void sa_scope_take(uint32_t part, const int32_t *b, uint32_t n) { (void)part; (void)b; (void)n; }
static void sa_scope_side(int sd, const float *y, float g, uint32_t n) { (void)sd; (void)y; (void)g; (void)n; }

static const char *outdir;
static int frames_written;
static void write_ppm(const char *name)
{
    if (!outdir) return;
    char path[512];
    snprintf(path, sizeof path, "%s/ppm/%s.ppm", outdir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6 240 240 255\n");
    for (int i = 0; i < 240 * 240; i++) {
        uint16_t c = (uint16_t)((fb[i] >> 8) | (fb[i] << 8));
        uint8_t px[3] = {(uint8_t)((c >> 11) << 3 | (c >> 13)), (uint8_t)(((c >> 5) & 63) << 2 | ((c >> 9) & 3)),
                         (uint8_t)((c & 31) << 3 | ((c >> 2) & 7))};
        fwrite(px, 1, 3, f);
    }
    fclose(f);
    frames_written++;
}

static int notes_on, notes_off;
static int part_on[SA_PARTS];
static void sound(void *ctx, const sa_event *e)
{
    (void)ctx;
    if (e->on) { notes_on++; part_on[e->part % SA_PARTS]++; }
    else notes_off++;
}

static sa_groove g;
static sa_ui ui;
static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 16) {
        sa_process(&g, 44100 * 16 / 1000);
        sv_tick(&ui, 16);
        sv_draw(&ui);
    }
}
static void press(int b) { sv_button(&ui, b, true); sv_button(&ui, b, false); }
static void shot(const char *name)
{
    lint_where = name;
    sv_draw_all(&ui);
    write_ppm(name);
}
static void all_palettes(const char *page)
{
    int keep = g.s.palette, keep_st = g.s.look;
    for (int p = 0; p < (int)NPALETTES; ++p)
        for (int st = 0; st < 2; ++st) {
            char name[64];
            g.s.palette = (uint8_t)p;
            g.s.look = (uint8_t)st;
            sv_apply_style(&ui);
            snprintf(name, sizeof name, "%s%s_%s", st ? "LINE_" : "", UI_PALETTES[p].name, page);
            shot(name);
        }
    g.s.palette = (uint8_t)keep;
    g.s.look = (uint8_t)keep_st;
    sv_apply_style(&ui);
}
static void bars(int n)
{
    int b = g.bar + n;
    for (int k = 0; k < 4000 && g.bar < b; ++k)
        run_ms(16);
}
static void open_track(int v)                     /* (Overfall FM) HOME, PRESETS to the track's row, FX opens it */
{
    int at = sv_ord_of(&ui, v);                    /* (the rows: the tracks the groove has) */
    if (ui.page != SV_PG_MAIN) press(SV_B_HOME);
    if (ui.page != SV_PG_MAIN) press(SV_B_HOME);
    if (ui.home2 == 3) press(SV_B_HOME);           /* (VIEW: back to HOME) */
    sv_knob(&ui, SV_K_PRESETS, -9);
    sv_knob(&ui, SV_K_PRESETS, at);
    if (at) press(SV_B_FX);
}
static void to_view(int v) { open_track(v); }     /* (a layer, from HOME) */
static bool sv_pages_has(int pg)                   /* (Overfall FM) pg in the FX loop of the track open */
{
    int p[SV_MAXPAGES], n = sv_pages(&ui, p);
    for (int k = 0; k < n; ++k) if (p[k] == pg) return true;
    return false;
}
static void fx_to(int pg)                         /* FX until the page */
{
    for (int k = 0; k < SV_MAXPAGES && sv_page_now(&ui) != pg; ++k) press(SV_B_FX);
}

static const int16_t *test_wtab(int t, int f)    /* (SOUND EDIT's wavetable drawing: saw to sine over the frames) */
{
    static int16_t w[8][256];
    (void)t;
    for (int i = 0; i < 256; ++i) {
        float x = (float)i / 256.0f, saw = 2.0f * x - 1.0f, tri = x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x;
        w[f & 7][i] = (int16_t)((saw * (float)(7 - (f & 7)) + tri * (float)(f & 7)) / 7.0f * 30000.0f);
    }
    return w[f & 7];
}
int main(int argc, char **argv)
{
    outdir = argc > 1 ? argv[1] : 0;
    sa_init(&g, 44100.0f);
    sa_compose_settings(&g.s, 1, (uint8_t)((1u << SA_TK_DRUMS) | (1u << SA_TK_BASS) | (1u << SA_TK_CHORD) | (1u << SA_TK_LEAD)));
    sa_edit_reset(&g);                             /* (the first groove: the composer's, as the firmware's at power-on) */
    sa_set_sound(&g, sound, 0);
    g.s.palette = (uint8_t)UI_SHOAL_INDEX;
    sv_init(&ui, &g);
    CHECK(!strcmp(UI_PALETTES[UI_SHOAL_INDEX].name, "OVERFALL") && UI_SHOAL_INDEX == 0u && UI_NPALETTES == 14u, "OVERFALL is Overfall FM's palette, the first of Overfall's ten");
    CHECK(SAS_NSOUNDS >= 60, "a ton of synth sounds (%d)", SAS_NSOUNDS);
    /* (Overfall FM) power-on: the start page; PRESETS picks, SEQ goes */
    CHECK(ui.page == SV_PG_START && ui.start_pick == 0, "power-on: the start page, CONTINUE LAST GROOVE first");
    shot("00_start");
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_START && ui.req_act < 0, "CONTINUE LAST GROOVE without a LAST: nothing (it says so)");
    ui.sets[SV_LAST].used = 1;
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_MAIN && ui.req_act == SV_SA_LOAD && ui.req_slot == SV_LAST && ui.started, "CONTINUE LAST GROOVE: LAST loaded, HOME");
    ui.req_act = -1;
    sv_goto(&ui, SV_PG_START);
    ui.start_pick = 0;
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_MAIN && ui.req_act < 0, "CONTINUE once going: back to the groove, nothing loaded");
    sv_init(&ui, &g);                              /* (power-on, PLAY on the start page, no choice made) */
    ui.sets[SV_LAST].used = 1;
    g.playing = true;
    sv_tick(&ui, 16);
    g.playing = false;
    press(SV_B_SEQ);
    CHECK(ui.req_act < 0 && ui.page == SV_PG_MAIN, "CONTINUE after a groove played: that one, LAST not loaded over it");
    sv_init(&ui, &g);                              /* (power-on, off the start page to HOME, a groove GENERATEd, back) */
    ui.sets[SV_LAST].used = 1;
    ui.page = SV_PG_MAIN;
    sv_tick(&ui, 16);
    ui.page = SV_PG_START;
    press(SV_B_SEQ);
    CHECK(ui.req_act < 0 && ui.page == SV_PG_MAIN, "CONTINUE after working on a groove (stopped): that one, LAST not loaded");
    sv_init(&ui, &g);
    sv_knob(&ui, SV_K_PRESETS, 3);
    CHECK(ui.start_pick == SV_STARTS - 1 && SV_STARTS == 4, "(Overfall FM) four ways in: LAST, EMPTY, COMPOSE A GROOVE, LOAD");
    shot("00b_start_load");
    {   sa_ui d;                                   /* (Overfall FM) LOAD A GROOVE: THE DEMO first (no session kept) */
        sv_init(&d, &g);
        sv_knob(&d, SV_K_PRESETS, 3);
        sv_button(&d, SV_B_SEQ, true); sv_button(&d, SV_B_SEQ, false);
        CHECK(d.menu4 && d.ss_slot == -1, "LOAD A GROOVE: THE DEMO picked");
        sv_knob(&d, SV_K_PRESETS, 1);
        CHECK(d.page == SV_PG_MENU && d.menu4 && d.ss_slot == 0, "LOAD A GROOVE: PRESETS picks, as on the start page");
        sv_knob(&d, SV_K_PRESETS, -1);
        sv_button(&d, SV_B_SEQ, true); sv_button(&d, SV_B_SEQ, false);
        CHECK(d.req_act == SV_SA_DEMO && d.started && d.view == SV_V_HOME, "THE DEMO: asked for, HOME");
    }
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_MENU && ui.menu4 && ui.ss_start && ui.ss_act == 0, "LOAD A GROOVE: MENU > SESSIONS, LOAD");
    shot("00c_sessions");
    sv_knob(&ui, SV_K1, 1);                        /* (past THE DEMO: session 1) */
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_MENU && ui.req_act < 0, "SEQ on an empty session: nothing (it says so)");
    sv_init(&ui, &g);
    sv_knob(&ui, SV_K1, 2);
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_WIZ && ui.wz_mode, "COMPOSE A GROOVE: its page, A GROOVE");
    ui.wz_step = SV_WZ_DONE;
    sv_knob(&ui, SV_K1, 1);
    CHECK(!ui.wz_mode, "COMPOSE A GROOVE, DONE: KNOB 1 right, A SONG");
    shot("00d_compose_song");
    sv_knob(&ui, SV_K1, -1);
    CHECK(ui.wz_mode, "COMPOSE A GROOVE, DONE: KNOB 1 left, A GROOVE");
    sv_init(&ui, &g);
    sv_knob(&ui, SV_K1, 1);
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_EMPTY && ui.page == SV_PG_MAIN && ui.wz_bpm == 120 && ui.wz_key == 0 && ui.wz_scale == SA_SC_MAJOR && ui.wz_style == 0 && ui.wz_prog == 5 && !strcmp(SAS_STYLE[0].name, "HOUSE"), "NEW EMPTY GROOVE: an empty groove asked (HOUSE, C MAJOR, I V VI IV, 120 BPM), HOME");
    ui.req_act = -1;
    sv_init(&ui, &g);
    sv_view(&ui, SV_V_HOME);                       /* (Overfall FM: GENERATE A GROOVE gone; the fresh groove, HOME) */
    CHECK(ui.page == SV_PG_MAIN && ui.req_act == -1, "HOME: the fresh groove");
    shot("01_home_stopped");
    press(SV_B_PLAY);
    CHECK(g.playing, "PLAY plays");
    bars(2);
    CHECK(part_on[SA_PART_DRUMS] && part_on[SA_L_CHORD] && part_on[SA_L_BASS] && !part_on[SA_L_LEAD],
          "the first groove: drums, chord, bass; LEAD not in yet (%d %d %d %d)", part_on[0], part_on[1], part_on[2], part_on[3]);
    shot("02_home");
    bars(7);
    CHECK(part_on[SA_L_LEAD] > 0, "the LEAD in after a pattern (%d notes by bar 9)", part_on[SA_L_LEAD]);
    all_palettes("home");
    for (int f = 0; f < 40; ++f) {                 /* HOME as it plays, a frame every 48 ms */
        char nm[32];
        run_ms(48);
        snprintf(nm, sizeof nm, "anim_%03d", f);
        lint_where = nm;
        write_ppm(nm);
    }
    /* SELECT is the tempo everywhere; HOME's knobs act at once */
    sv_knob(&ui, SV_K_SELECT, 2);
    CHECK(g.s.bpm == 128, "SELECT: the tempo +2 (%d)", g.s.bpm);
    sv_knob(&ui, SV_K4, -5);
    CHECK(g.s.reverb == 60 && g.s.delay == 60, "SPACE: reverb and delay (%d %d)", g.s.reverb, g.s.delay);
    sv_knob(&ui, SV_K3, 5);
    CHECK(g.s.pump == 45, "PUMP (%d)", g.s.pump);
    {   /* HOME, FX: PARTS, KNOB 1 STYLE: the tracks, their sounds, the key, the tempo stay; the composer's beat follows */
        press(SV_B_FX);
        CHECK(ui.home2 == 2, "HOME, FX: PARTS first");
        sa_settings w = g.s;
        bool sur = false;
        for (int k = 0; k < SAS_NSTYLES; ++k) {
            sv_knob(&ui, SV_K1, 1);
            sur |= !SAS_STYLE[g.s.style].bass[0];
        }
        CHECK(g.s.style == SAS_NSTYLES - 1 && !sur, "STYLE: to the last, past SURPRISE ME (%d)", g.s.style);
        CHECK(!memcmp(w.code, g.s.code, sizeof w.code) && w.bpm == g.s.bpm && w.kit == g.s.kit && !memcmp(&w.harm, &g.s.harm, sizeof w.harm),
              "STYLE: the tracks, the kit, the key and the tempo as they were");
        CHECK(SA_BHOLD(&g.s) && SA_CHELD(&g.s), "STYLE SCIFI: its drone and its held chords from here");
        sv_knob(&ui, SV_K1, -100);
        CHECK(g.s.style == 0 && !SA_BHOLD(&g.s), "STYLE: back to the first");
        sa_settings e = w;
        for (int l = 0; l < SA_LAYERS; ++l) { if (e.code[l].type == SA_T_DRUM) e.code[l].type = SA_T_NONE; e.code[l].pat = SA_PAT_OFF; e.code[l].own = 0; }
        int tn = 0;
        while (strcmp(SAS_STYLE[tn].name, "TECHNO")) tn++;
        sas_style_set(&e, tn);
        CHECK(!sa_tracks_of(&e) && e.kit == SAS_STYLE[tn].kit[0] && e.bpm == w.bpm, "STYLE on an empty groove: its kit waiting, still empty");
        g.s = w;
        sa_edit_reset(&g);
    }
    /* .. FX again: RESO and WIDTH of the whole mix */
    press(SV_B_FX);
    int reso0 = g.s.mreso;
    sv_knob(&ui, SV_K1, 20);
    CHECK(ui.home2 && g.s.mreso == reso0, "HOME, FX: RESO not shown with the FILTER OPEN: the knob does nothing (%d)", g.s.mreso);
    int filt = g.s.filter;
    g.s.filter = 60;
    sv_knob(&ui, SV_K1, 20);
    CHECK(ui.home2 && g.s.mreso == reso0 + 40, "HOME, FX: RESO, the FILTER closing (%d)", g.s.mreso);
    g.s.filter = (uint8_t)filt;
    shot("02c_home_reso");
    press(SV_B_HOME);
    press(SV_B_FX);                                /* PARTS: STYLE METER EVOLVE FREEZE */
    CHECK(ui.home2 == 2, "HOME, FX: PARTS");
    sv_knob(&ui, SV_K3, 2);
    CHECK(g.s.evolve == 2, "EVOLVE: MORE");
    shot("02d_home_parts");
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MAIN && ui.home2 == 0, "(Overfall FM) HOME on a GROOVE page: back HOME");
    press(SV_B_FX);
    press(SV_B_FX);
    CHECK(ui.home2 == 1, "...FX twice: GROOVE SPACE");
    press(SV_B_HOME);
    press(SV_B_FX);
    sv_knob(&ui, SV_K3, -2);
    press(SV_B_FX);
    press(SV_B_FX);
    CHECK(ui.home2 == 4 && sv_add_on(&ui), "FX again: ADD TRACK, the GROOVE's last page");
    shot("02e_add_track");
    press(SV_B_FX);
    CHECK(!ui.home2, "FX again: FILTER FEEL PUMP SPACE");
    sv_knob(&ui, SV_K1, 0);
    g.s.mreso = 0;
    /* PRESETS at the ends: nothing to redraw */
    sv_draw(&ui);
    sv_knob(&ui, SV_K_PRESETS, -1);
    CHECK(ui.page == SV_PG_MAIN && !ui.force, "PRESETS down on HOME: no redraw");
    press(SV_B_HOME);                              /* (Overfall FM) HOME on HOME: nothing (VIEW gone) */
    CHECK(ui.page == SV_PG_MAIN && ui.home2 == 0, "HOME on HOME: HOME stays (VIEW gone)");
    /* (Overfall FM) PRESETS on HOME: the rows GROOVE DRUMS BASS CHORDS LEAD, FX opens the one picked */
    {   /* (Overfall FM) the GROOVE picked: the keys play nothing */
        int was = g.keys;
        sv_key(&ui, 60, true);
        CHECK(ui.hsel == 0 && g.keys == was && ui.key_home[60 - SV_KEY_LO] == -1, "HOME, GROOVE picked: the keys off");
        sv_key(&ui, 60, false);
    }
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(ui.page == SV_PG_MAIN && ui.hsel == 1, "PRESETS on HOME: DRUMS picked, still HOME");
    shot("02e_home_drums_picked");
    sv_key(&ui, SV_KEY_LO, true);                  /* (Overfall FM) the keys play the picked track */
    CHECK(ui.page == SV_PG_MAIN && ui.key_home[0] == -2 - SA_DV_KICK && strncmp(ui.msg, "KEYS", 4),
          "HOME, DRUMS picked: the lowest key a kick, no message (%s)", ui.msg);
    sv_key(&ui, SV_KEY_LO, false);
    sv_knob(&ui, SV_K_PRESETS, 1);
    sv_key(&ui, 57, true);
    CHECK(strncmp(ui.msg, "KEYS", 4) && ui.key_home[57 - SV_KEY_LO] == SA_L_BASS, "HOME, BASS picked: the keys play it, no message (%s)", ui.msg);
    sv_knob(&ui, SV_K_PRESETS, 1);                 /* (picked another while held: the key lets go on BASS) */
    sv_key(&ui, 57, false);
    CHECK(ui.key_home[57 - SV_KEY_LO] == -1 && ui.key_sent[57 - SV_KEY_LO] == -1, "let go on the track it played");
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(ui.page == SV_PG_MAIN && ui.hsel == 4, "PRESETS: LEAD picked");
    press(SV_B_FX);
    CHECK(ui.page == SV_PG_LAYER && ui.view == SV_V_LEAD && ui.layer == SA_L_LEAD && ui.fx == 0, "FX: LEAD opens");
    shot("03_lead_off");
    sv_knob(&ui, SV_K_PRESETS, -1);
    CHECK(ui.view == SV_V_CHORD && ui.layer == SA_L_CHORD, "PRESETS on LEAD, back: CHORDS");
    for (int i = 0; i < 96; ++i)                   /* (the glue's wave: here a sine and its octave) */
        ui.wave[i] = (int8_t)(80.0 * sin(i * 6.2832 / 32.0) + 30.0 * sin(i * 6.2832 / 16.0));
    ui.wave_n = 96;
    shot("04_chord");
    all_palettes("chord");
    sv_knob(&ui, SV_K_PRESETS, -1);
    CHECK(ui.view == SV_V_BASS && ui.layer == SA_L_BASS, "PRESETS, back: BASS");
    sv_key(&ui, 57, true);
    CHECK(strncmp(ui.msg, "KEYS", 4) && ui.key_sent[57 - SV_KEY_LO] >= 0, "a key: it plays, no message (%s)", ui.msg);
    sv_key(&ui, 57, false);
    {
        uint32_t seen = 0;
        for (int k = 0; k < 60; ++k) { run_ms(16); seen |= sv_play_keys(&ui); }
        CHECK(seen != 0, "BASS's notes light on the keys (%07x)", seen);
    }
    CHECK(sv_page_now(&ui) == SVP_TRACK, "a track opens on TRACK");
    fx_to(SVP_HOME);                               /* (Overfall FM) SOUND: CUTOFF RESO DRIVE ENV */
    int cut = g.s.live[SA_L_BASS].cut;
    sv_knob(&ui, SV_K1, -10);
    CHECK(g.s.live[SA_L_BASS].cut == cut - 20, "BASS's CUTOFF at once");
    /* (Overfall FM) SEQ held: GENERATE, the composer writes BASS's part new, in on the next bar line (ALGORITHM: nothing) */
    {
        sa_code was = g.ed[SA_L_BASS];
        sv_knob(&ui, SV_K_ALGO, 2);
        CHECK(!memcmp(&was, &g.ed[SA_L_BASS], sizeof was) && !sa_pending(&g), "ALGORITHM: nothing any more");
    }
    sv_button(&ui, SV_B_SEQ, true);
    CHECK(!strstr(ui.msg, "DROP"), "SEQ pressed where it can be held: nothing yet (%s)", ui.msg);
    run_ms(1100);
    sv_button(&ui, SV_B_SEQ, false);
    run_ms(50);
    CHECK(g.ed[SA_L_BASS].own && sa_pending(&g) == 1 && g.drop_armed, "SEQ held: GENERATE, a new bass part on the next bar");
    CHECK(strstr(ui.msg, "TAKE") != NULL, "SEQ held: one message, the TAKE (%s)", ui.msg);
    {
        int notes = 0;
        for (int i = 0; i < 16; ++i) notes += g.ed[SA_L_BASS].sn[i] != SA_NO_NOTE;
        CHECK(notes >= 2 && g.ed[SA_L_BASS].sn[0] != SA_NO_NOTE, "GENERATE: a bass line, on the one (%d notes)", notes);
    }
    shot("05_bass_pending");
    bars(1);
    CHECK(g.s.code[SA_L_BASS].pat == g.ed[SA_L_BASS].pat && !sa_pending(&g), "dropped on the bar line");
    {   /* (Overfall FM) REC: a bar's count-in, then the take: the keys into BASS on their sixteenths */
        press(SV_B_REC);
        CHECK(g.rec_state == SA_REC_COUNT && g.rec_layer == SA_L_BASS, "REC on BASS: the count-in");
        shot("05b_rec_countin");
        for (int k = 0; k < 400 && g.rec_state != SA_REC_ON; ++k) run_ms(5);
        CHECK(g.rec_state == SA_REC_ON && g.s.code[SA_L_BASS].own && g.s.code[SA_L_BASS].sn[0] == SA_NO_NOTE,
              "on the bar line: recording, the bar cleared");
        while (g.tick < 4 * SA_TPS - SA_TPS / 2) run_ms(2);   /* (the second beat, near enough) */
        sv_key(&ui, 57, true);
        run_ms(200);
        sv_key(&ui, 57, false);
        int st = -1;
        for (int i = 0; i < 16; ++i) if (g.s.code[SA_L_BASS].sn[i] != SA_NO_NOTE) st = i;
        CHECK(st == 4 && g.ed[SA_L_BASS].sn[4] == g.s.code[SA_L_BASS].sn[4] && g.s.code[SA_L_BASS].sl[4] >= 1,
              "a key on the second beat: a note on the fifth sixteenth, in the groove and its copy (%d)", st);
        shot("05c_rec_on");
        press(SV_B_REC);
        CHECK(g.rec_state == SA_REC_OFF, "REC again: the take ends");
    }
    /* FX through BASS's pages and back to its home; another layer opens on its home */
    fx_to(SVP_TRACK);                              /* (Overfall FM) TRACK: INSTR VOLUME TRANSPOSE DENSITY */
    CHECK(sv_page_now(&ui) == SVP_TRACK, "FX: TRACK");
    int snd = g.s.code[SA_L_BASS].sound;
    sv_knob(&ui, SV_K1, 1);
    CHECK(g.s.code[SA_L_BASS].sound != snd && g.ed[SA_L_BASS].sound == g.s.code[SA_L_BASS].sound && !sa_pending(&g),
          "INSTR: at once, nothing waits");
    CHECK((ui.instr_chg >> SA_L_BASS) & 1u, "(Overfall FM) an instrument changed: flagged for the CHAIN's patterns");
    ui.instr_chg = 0;
    sv_knob(&ui, SV_K3, 2);
    CHECK(g.s.trans[SA_L_BASS] == 2 && !sa_pending(&g), "TRANSPOSE: +2, at once");
    {   /* (Overfall FM) SOUND: Overfall's pages for the sound's engine, a row each, edits at once and kept with it */
        sv_card c[4];
        int was = g.s.code[SA_L_BASS].sound, fm = -1, nr = 0;
        for (int k = 0; k < SAS_NSOUNDS && fm < 0; ++k)
            if (sas_of_engine(k) == 1 && sas_fits(SA_L_BASS, k)) fm = k;
        CHECK(fm >= 0, "an FM bass sound");
        g.s.code[SA_L_BASS].sound = g.ed[SA_L_BASS].sound = (uint16_t)fm;
        sa_px_rows(1, &nr);
        fx_to(SVP_HOME);
        CHECK(!sv_pages_has(SVP_PX0), "(Overfall FM) FX: the engine's pages not in its loop");
        press(SV_B_SEQ);
        CHECK(ui.sedit && sv_page_now(&ui) == SVP_PX0, "SOUND, SEQ: SOUND EDIT, ALGO first");
        shot("07b_fm_algo");
        press(SV_B_FX);
        sv_cards_of(&ui, c);
        CHECK(sv_page_now(&ui) == SVP_PX0 + 1 && nr == 6 && !strcmp(c[0].label, "OP 1") && !c[0].pend,
              "FM: six rows, RATIOS: OP 1 .. OP 4, as made (%s)", c[0].label);
        sv_knob(&ui, SV_K2, 4);                    /* OP 2's ratio up a quarter */
        sv_cards_of(&ui, c);
        CHECK(g.s.px[2].snd == fm && g.s.px[2].v[4] && !g.s.px[2].v[3] && c[1].pend && !c[0].pend && !sa_pending(&g),
              "OP 2 turned: kept for this sound, at once, its card lit (%s)", c[1].val);
        shot("07a_bass_sound_fm");
        press(SV_B_FX); press(SV_B_FX); press(SV_B_FX);
        shot("07c_fm_sustains");
        press(SV_B_FX);
        shot("07d_fm_amp");
        press(SV_B_HOME);
        CHECK(!ui.sedit && sv_page_now(&ui) == SVP_HOME && ui.page == SV_PG_LAYER, "SOUND EDIT, HOME: back to SOUND");
        g.s.code[SA_L_BASS].sound = g.ed[SA_L_BASS].sound = (uint16_t)was;
        sv_cards_of(&ui, c);
        CHECK(g.s.px[2].snd == fm && (sv_px_eng(&ui) != 1 || !c[1].pend), "another sound: the edits not on it (kept for the FM one)");
        memset(&g.s.px[2], 0, sizeof g.s.px[2]);
        fx_to(SVP_TRACK);
    }
    {   /* (Overfall FM) SOUND EDIT drawn as Overfall's: ANALOG's pages (and another engine's knobs, where a bass has one) */
        int was = g.s.code[SA_L_BASS].sound, an = -1, kn = -1;
        for (int k = 0; k < SAS_NSOUNDS; ++k) {
            if (an < 0 && sas_of_engine(k) == 0 && sas_fits(SA_L_BASS, k)) an = k;
            if (kn < 0 && (sas_of_engine(k) == 2 || sas_of_engine(k) == 4) && sas_fits(SA_L_BASS, k)) kn = k;
        }
        CHECK(an >= 0, "an ANALOG bass sound");
        g.s.code[SA_L_BASS].sound = g.ed[SA_L_BASS].sound = (uint16_t)an;
        fx_to(SVP_HOME);
        press(SV_B_SEQ);
        CHECK(ui.sedit && sv_page_now(&ui) == SVP_PX0, "ANALOG: OSC first");
        shot("07e_an_osc");
        press(SV_B_FX);
        shot("07f_an_char");
        {   /* a knob that does nothing is not shown */
            float an[SA_PX_N] = {0}, fm[SA_PX_N] = {0}, pm[SA_PX_N] = {4};
            CHECK(!sa_px_on(0, an, 50, 1) && !sa_px_on(0, an, 50, 4) && !sa_px_on(0, an, 50, 11) && sa_px_on(0, an, 50, 2) &&
                  sa_px_on(0, an, 80, 11), "ANALOG: BLEND 0: no WAVE 2, DETUNE; no sweep: no FILTER ENV");
            an[2] = 0.5f; an[17] = 1.0f;
            CHECK(sa_px_on(0, an, 50, 1) && !sa_px_on(0, an, 50, 16), "BLEND up: WAVE 2; SUSTAIN 100 %: no DECAY");
            CHECK(!sa_px_on(2, pm, 50, SA_KN_CUT) && !sa_px_on(2, pm, 50, SA_KN_RESO) && !sa_px_on(2, pm, 50, SA_KN_ENV) &&
                  !sa_px_on(2, pm, 50, 2) && sa_px_on(2, pm, 50, 1), "a BELL: no CUTOFF RESO ENV BODY");
            fm[7] = fm[8] = 1.0f; fm[16] = 1.0f;
            CHECK(!sa_px_on(1, fm, 50, SA_KN_ENV) && sa_px_on(1, fm, 50, SA_KN_RESO) && !sa_px_on(1, fm, 50, 5) &&
                  sa_px_on(1, fm, 50, 9) && !sa_px_on(1, fm, 50, 10), "FM: ENV only where a modulator falls; OP 3, 4 silent");
        }
        press(SV_B_FX);
        sv_knob(&ui, SV_K2, 30);                   /* (RES up: the peak) */
        shot("07g_an_filter");
        press(SV_B_FX);
        shot("07h_an_fenv");
        press(SV_B_FX);
        ui.edst[0] = 2, ui.edlv[0] = 0.8f;         /* (a note in its decay: the dot) */
        shot("07i_an_amp_dot");
        ui.edst[0] = 0;
        press(SV_B_HOME);
        memset(&g.s.px[2], 0, sizeof g.s.px[2]);
        int wt = -1;
        for (int k = 0; k < SAS_NSOUNDS && wt < 0; ++k) if (sas_of_engine(k) == 3 && sas_fits(SA_L_BASS, k)) wt = k;
        if (wt >= 0) {                             /* (WAVETABLE: the wave drawn, from a table made up here) */
            ui.wtab = test_wtab;
            g.s.code[SA_L_BASS].sound = g.ed[SA_L_BASS].sound = (uint16_t)wt;
            fx_to(SVP_HOME);
            press(SV_B_SEQ);
            shot("07k_wt_tone");
            press(SV_B_FX);
            shot("07l_wt_motion");
            press(SV_B_HOME);
            ui.wtab = 0;
        }
        if (kn >= 0) {
            g.s.code[SA_L_BASS].sound = g.ed[SA_L_BASS].sound = (uint16_t)kn;
            fx_to(SVP_HOME);
            press(SV_B_SEQ);
            shot("07j_knobs");
            press(SV_B_HOME);
        }
        g.s.code[SA_L_BASS].sound = g.ed[SA_L_BASS].sound = (uint16_t)was;
        fx_to(SVP_TRACK);
    }
    {   /* (Overfall FM) a setting that needs another on: not shown (and its knob does nothing) till it is */
        sv_card c[4];
        int am = g.ed[SA_L_BASS].amode, gp = g.ed_gate[SA_L_BASS].pat, go = g.ed_gate[SA_L_BASS].own;
        int p = sv_track_part(&ui), mv = g.s.sp[p].move;
        fx_to(SVP_ARP);
        g.ed[SA_L_BASS].amode = 0;
        sv_cards_of(&ui, c);
        CHECK(!c[0].off && c[1].off && c[2].off && c[3].off, "ARP OFF: RATE, RANGE, GATE not shown");
        g.ed[SA_L_BASS].amode = 1;
        sv_cards_of(&ui, c);
        CHECK(!c[1].off && !c[2].off && !c[3].off, "ARP on: RATE, RANGE, GATE shown");
        g.ed[SA_L_BASS].amode = (uint8_t)am;
        fx_to(SVP_GATE);
        g.ed_gate[SA_L_BASS].pat = 0;
        g.ed_gate[SA_L_BASS].own = 0;
        sv_cards_of(&ui, c);
        CHECK(!c[0].off && c[1].off && c[2].off && c[3].off, "GATE OFF: DEPTH, WIDTH, SMOOTH not shown");
        g.ed_gate[SA_L_BASS].pat = (uint8_t)gp;
        g.ed_gate[SA_L_BASS].own = (uint8_t)go;
        (void)mv;
        fx_to(SVP_FEEL2);                         /* (Overfall FM) not heard on a bass: FEEL's MOOD, not shown at all */
        sv_cards_of(&ui, c);
        CHECK(!strcmp(c[0].label, "BRIGHT") && !strcmp(c[1].label, "CMPLX") && !strcmp(c[2].label, "HUMAN") && c[3].off,
              "BASS: FEEL 2 BRIGHT CMPLX HUMAN, MOOD gone");
        fx_to(SVP_TRACK);
    }
    sv_knob(&ui, SV_K3, -2);
    shot("06_bass_mix");
    sv_knob(&ui, SV_K2, -10);
    CHECK(g.s.live[SA_L_BASS].level == 50, "VOLUME (70 less 20) (%d)", g.s.live[SA_L_BASS].level);
    fx_to(SVP_HAND);                               /* (0.8.42) MANUAL, (Overfall FM) with TYPE and MUTE */
    CHECK(sv_page_now(&ui) == SVP_HAND && !g.s.live[SA_L_BASS].hand, "FX: MANUAL, OFF");
    sv_knob(&ui, SV_K3, 1);
    CHECK(g.s.live[SA_L_BASS].mute, "MUTE at once");
    sv_knob(&ui, SV_K3, -1);
    sv_knob(&ui, SV_K1, 1);
    CHECK(g.s.live[SA_L_BASS].hand && !sa_pending(&g), "MANUAL ON: at once");
    shot("06b_bass_manual");
    sv_knob(&ui, SV_K1, -1);
    CHECK(!g.s.live[SA_L_BASS].hand, "MANUAL OFF");
    shot("06c_bass_manual_off");
    {   /* (0.7) INSTRUMENT: KIND and MOOD narrow the list, the instrument stays till INSTR turns */
        fx_to(SVP_INSTR);
        int l = ui.layer, s0 = g.s.code[l].sound, n, all, kd, md;
        uint16_t a[SAS_NSOUNDS];
        all = sv_ins_list(&ui, l, a);
        shot("06d_bass_instr");
        sv_knob(&ui, SV_K2, 1);
        n = sv_ins_now(&ui, l, a, &kd, &md);
        CHECK(kd > 0 && n > 0 && n < all && g.s.code[l].sound == s0, "KIND: fewer, the same instrument (%d of %d)", n, all);
        sv_knob(&ui, SV_K3, 1);
        n = sv_ins_now(&ui, l, a, &kd, &md);
        CHECK(md > 0 && n > 0 && g.s.code[l].sound == s0, "MOOD too (%d)", n);
        sv_knob(&ui, SV_K1, 1);
        CHECK(sas_kind(g.s.code[l].sound) == kd && sas_mood(g.s.code[l].sound) == md, "INSTR: one of them");
        shot("06e_bass_instr_kind");
        sv_knob(&ui, SV_K3, -20);
        sv_knob(&ui, SV_K2, -40);
        {   /* a near twin: in the list only while a track has it */
            int h = 0;
            while (h < SAS_NSOUNDS && !(sas_hidden(h) && sas_of(h)->role == SAS_R_BASS)) ++h;
            CHECK(h < SAS_NSOUNDS, "a bass is hidden");
            for (int pass = 0; pass < 2; ++pass) {
                int in = 0, m;
                if (pass) sa_sound_now(&g, l, (uint16_t)h);
                m = sv_ins_list(&ui, l, a);
                for (int i = 0; i < m; ++i) in += a[i] == h;
                CHECK(in == pass, "hidden %s: %d", sas_of(h)->name, in);
            }
            sa_sound_now(&g, l, (uint16_t)s0);
        }
        CHECK(!ui.ins_kind && !ui.ins_mood && sv_ins_list(&ui, l, a) == all, "ANY again: all");
        {   /* Program Change: the list's numbers; past it: nothing, a bank past it: the first 128 */
            sa_sound_now(&g, l, (uint16_t)s0);
            all = sv_ins_list(&ui, l, a);
            uint16_t b2[SAS_NSOUNDS];
            memcpy(b2, a, sizeof b2);
            CHECK(!sas_hidden(b2[0]) && !sas_hidden(b2[1]), "the first two are shown");
            sv_program(&ui, g.s.code[l].part, 1);
            CHECK(g.s.code[l].sound == b2[1], "program 2 (%d %d)", g.s.code[l].sound, b2[1]);
            sv_program(&ui, g.s.code[l].part, 121 * 128);
            CHECK(g.s.code[l].sound == b2[0], "bank 121, program 1");
            sv_program(&ui, g.s.code[l].part, all < 127 ? 127 : 0);
            CHECK(g.s.code[l].sound == b2[0], "past the list: as it was");
        }
        sa_sound_now(&g, l, (uint16_t)s0);
        fx_to(SVP_HAND);
        sv_knob(&ui, SV_K2, 1);
        CHECK(g.s.code[l].sound == s0, "MANUAL's KNOB 2: nothing (TYPE gone)");
    }
    fx_to(SVP_ARP);
    CHECK(sv_page_now(&ui) == SVP_ARP && g.ed[SA_L_BASS].amode == SA_AR_OFF, "FX: ARP on BASS too, OFF");
    /* (Overfall FM) SPACE: Siren Space in place of PAN and PAN 3D; at once */
    fx_to(SVP_SPACE);
    CHECK(sv_page_now(&ui) == SVP_SPACE, "FX: SPACE");
    sv_knob(&ui, SV_K1, 18);
    sv_knob(&ui, SV_K2, 20);
    sv_knob(&ui, SV_K3, 10);
    CHECK(g.s.sp[SA_L_BASS].az == 18 && g.s.sp[SA_L_BASS].dist == 50 && g.s.sp[SA_L_BASS].h == 0 && !sa_pending(&g),
          "SPACE: ANGLE +90, DIST 10 + 40, at once; KNOB 3 nothing (HEIGHT gone) (%d %d %d)", g.s.sp[SA_L_BASS].az,
          g.s.sp[SA_L_BASS].dist, g.s.sp[SA_L_BASS].h);
    shot("07_bass_space");
    sv_knob(&ui, SV_K4, 1);
    CHECK(g.s.sp[SA_L_BASS].move == 0, "BASS: no MOVE (hardly heard), KNOB 4 nothing");
    press(SV_B_FX);
    CHECK(sv_page_now(&ui) == SVP_PUMP, "FX: past SPACE, PUMP (no MOVE page on a BASS)");
    all_palettes("bass_space");
    fx_to(SVP_SPACE);
    sv_knob(&ui, SV_K1, -18);
    sv_knob(&ui, SV_K2, -20);
    sv_knob(&ui, SV_K3, -10);
    {   /* GLIDE: on BASS, INSTRUMENT's KNOB 4, no longer MANUAL's: SOLO to the left */
        sv_card cc[4];
        fx_to(SVP_HAND);
        sv_cards_of(&ui, cc);
        CHECK(cc[3].off, "MANUAL: no KNOB 4");
        fx_to(SVP_INSTR);
        g.s.glide[SA_L_BASS] = 0;
        sv_cards_of(&ui, cc);
        CHECK(!cc[3].off && !strcmp(cc[3].label, "GLIDE") && !strcmp(cc[3].val, "OFF"), "INSTRUMENT: GLIDE, OFF");
        sv_knob(&ui, SV_K4, 10);
        CHECK(!g.s.glide[SA_L_BASS], "BASS: no POLY");
        sv_knob(&ui, SV_K4, -10);
        sv_cards_of(&ui, cc);
        CHECK(!strcmp(cc[3].val, "SOLO 20"), "BASS: %s", cc[3].val);
        CHECK(g.s.glide[SA_L_BASS] == 20 && sa_glides(&g.s, SA_L_BASS) && !sa_glides(&g.s, SA_PART_ARP), "GLIDE 20 (%d)", g.s.glide[SA_L_BASS]);
        shot("07_bass_glide");
        sa_settings q = g.s;
        sa_role_set(&q, SA_L_CHORD, SA_RO_CHORDS);
        CHECK(sa_glide_as(&q, SA_L_CHORD, 30) == 130 && !sa_glide_as(&q, SA_L_CHORD, -30), "CHORDS: POLY only");
        sv_knob(&ui, SV_K4, 60);
        CHECK(!g.s.glide[SA_L_BASS], "GLIDE: OFF again");
    }
    {   /* EFFECT: only the knobs that do something are shown, and only those turn anything */
        {   /* (0.9) the notes on the tracks: what sounds, by name; the picked track on HOME, its own page */
            static const int V[3] = {SV_V_CHORD, SV_V_LEAD, SV_V_ARP};
            int keepv = ui.view, named = 0;
            char t[28];
            for (int q = 0; q < 3; ++q) {
                sv_view(&ui, V[q]);
                fx_to(SVP_TRACK);
                for (int i = 0; i < 260; ++i) {
                    run_ms(16);
                    bool has = sv_roll_names(&ui, ui.layer, t, sizeof t);
                    named += has;
                    if (has && i > 200) break;
                }
                ui.msg_ms = 0;
                static const char *const N[3] = {"12n_notes_chords", "12n_notes_lead", "12n_notes_arp"};
                shot(N[q]);
                sv_view(&ui, SV_V_HOME);
                ui.hsel = sv_ord_of(&ui, V[q]);
                ui.msg_ms = 0;
                static const char *const M[3] = {"12n_home_chords", "12n_home_lead", "12n_home_arp"};
                shot(M[q]);
            }
            CHECK(named > 100, "the notes sounding named (%d)", named);
            for (int k = 0; k < 5; ++k) for (int i = 0; i < SV_RN; ++i)
                CHECK(!sv_rn[k][i].d2 || (sv_rn[k][i].t < SA_TPB && sv_rn[k][i].note < 128), "a note kept where none can be");
            sv_view(&ui, keepv);
        }
        {   /* (0.9) MINE: SAVE in SOUND EDIT, the list */
            sa_settings keep = g.s;
            sv_card cc[4];
            sv_mine_plain();
            fx_to(SVP_HOME);
            press(SV_B_SEQ);
            sv_knob(&ui, SV_K1, 1);
            press(SV_B_SEQ);
            CHECK(ui.mine_sv && sv_page_now(&ui) == SVP_MINE, "SOUND EDIT, SEQ: SAVE");
            sv_cards_of(&ui, cc);
            CHECK(!cc[0].off && !cc[1].off && !cc[2].off && cc[3].off, "an empty place: no DELETE");
            sv_knob(&ui, SV_K2, 2);
            ui.msg_ms = 0;
            shot("12m_mine_save");
            press(SV_B_SEQ);
            CHECK(sv_mine[0].used && ui.sedit && !ui.mine_sv, "saved");
            press(SV_B_SEQ);
            press(SV_B_SEQ);
            CHECK(ui.mine_ask, "in use: asked");
            shot("12m_mine_ask");
            press(SV_B_HOME);
            CHECK(!ui.mine_sv && ui.sedit, "HOME: back in SOUND EDIT");
            press(SV_B_HOME);
            CHECK(!ui.sedit && ui.page == SV_PG_LAYER, "HOME: back on SOUND");
            fx_to(SVP_INSTR);
            uint8_t kd = ui.ins_kind, md = ui.ins_mood;
            sv_knob(&ui, SV_K2, 40);
            sv_cards_of(&ui, cc);
            CHECK(ui.ins_kind == SAS_KINDS && cc[2].off, "KIND's last: MINE, no MOOD");
            ui.msg_ms = 0;
            shot("12m_mine_list");
            sv_knob(&ui, SV_K1, 2);
            shot("12m_mine_list_new");
            memset(sv_mine, 0, sizeof sv_mine);
            memset(ui.mine_at, 0, sizeof ui.mine_at);
            ui.ins_kind = kd; ui.ins_mood = md;
            g.s = keep;
            for (int l = 0; l < SA_LAYERS; ++l) g.ed[l].sound = g.s.code[l].sound;
        }
        {   /* (0.9) LFO */
            sv_card cc[4];
            int q = sa_lfo_slot(sv_live(&ui)->part);
            fx_to(SVP_LFO);
            sv_cards_of(&ui, cc);
            CHECK(sv_page_now(&ui) == SVP_LFO && !cc[0].off && cc[1].off && cc[2].off && cc[3].off, "LFO OFF: KNOB 1 alone");
            sv_knob(&ui, SV_K1, 1);
            sv_cards_of(&ui, cc);
            CHECK(g.s.lfo[q].to == SA_LF_CUT && g.s.lfo[q].depth == 50 && !cc[1].off && !cc[2].off && !cc[3].off, "LFO TO CUTOFF: heard at once");
            sv_knob(&ui, SV_K4, 4);
            sv_knob(&ui, SV_K3, 15);
            CHECK(g.s.lfo[q].shape == SA_LFS_SQUARE && g.s.lfo[q].depth == 80, "SHAPE, DEPTH (%d %d)", g.s.lfo[q].shape, g.s.lfo[q].depth);
            shot("12l_lfo_square");
            sv_knob(&ui, SV_K4, -9);
            shot("12l_lfo_sine");
            sv_knob(&ui, SV_K3, -99);
            sv_cards_of(&ui, cc);
            CHECK(cc[1].off && !cc[2].off && cc[3].off, "DEPTH 0: no RATE, no SHAPE");
            sv_knob(&ui, SV_K1, 9);
            CHECK(g.s.lfo[q].to == SA_LF_PITCH, "PITCH the last");
            uint8_t ro = g.s.sp[sv_live(&ui)->part].pad[0];
            g.s.sp[sv_live(&ui)->part].pad[0] = SA_RO_ARP;
            CHECK(sa_lfo_to(&g.s, sv_live(&ui)->part) == SA_LF_OFF, "PITCH on an ARP: OFF");
            sv_knob(&ui, SV_K1, 9);
            CHECK(g.s.lfo[q].to == SA_LF_LEVEL, "an ARP's TO ends at LEVEL");
            g.s.sp[sv_live(&ui)->part].pad[0] = ro;
            memset(&g.s.lfo[q], 0, sizeof g.s.lfo[q]);
        }
        fx_to(SVP_EFFECT);
        sv_card cc[4];
        sv_cards_of(&ui, cc);
        CHECK(sv_page_now(&ui) == SVP_EFFECT && !cc[0].off && cc[1].off && cc[2].off && cc[3].off, "EFFECT OFF: KNOB 1 alone");
        shot("07_bass_effect_off");
        sv_knob(&ui, SV_K2, 5);
        sv_knob(&ui, SV_K4, 5);
        CHECK(!g.s.efv[SA_L_BASS][0] && !g.s.efv[SA_L_BASS][2], "EFFECT OFF: the hidden knobs turn nothing");
        static const char *const SH[SA_EFS] = {0, "soft", "hard", "fold", "fuzz", "crush", "phaser", "flanger", "chorus"};
        for (int k = 1; k < SA_EFS; ++k) {
            sv_knob(&ui, SV_K1, 1);
            sv_cards_of(&ui, cc);
            CHECK(sa_ef(&g.s, SA_L_BASS) == k && !cc[1].off && !cc[2].off && !cc[3].off && g.s.efv[SA_L_BASS][2] == 100 &&
                  !strcmp(cc[2].label, k >= SA_EF_PHASER ? "SPEED" : "TONE"), "EFFECT %s: its knobs, heard at once", SH[k]);
            char nm[40];
            snprintf(nm, sizeof nm, "07_bass_effect_%s", SH[k]);
            shot(nm);
            if (k == SA_EF_SOFT) {
                sv_knob(&ui, SV_K2, 10);
                sv_knob(&ui, SV_K1, 1);
                CHECK(g.s.efv[SA_L_BASS][0] == 65, "EFFECT: SOFT to HARD, DEPTH kept (%d)", g.s.efv[SA_L_BASS][0]);
                sv_knob(&ui, SV_K1, -1);
            }
        }
        sv_knob(&ui, SV_K4, -60);
        sv_cards_of(&ui, cc);
        CHECK(cc[1].off && cc[2].off && !cc[3].off, "EFFECT, MIX 0: MIX alone beside it");
        sa_settings f = g.s;
        f.sp[SA_PART_ARP].pad[1] = 3;
        f.sp[SA_L_LEAD].pad[1] = 200;
        sa_settings_fix(&f);
        CHECK(sa_ef(&f, SA_L_BASS) == SA_EF_CHORUS && !f.sp[SA_PART_ARP].pad[1] && !f.sp[SA_L_LEAD].pad[1],
              "EFFECT: kept by the load's check, one past the list OFF");
        sv_knob(&ui, SV_K1, -20);
        CHECK(sa_ef(&g.s, SA_L_BASS) == SA_EF_OFF, "EFFECT: OFF again");
    }
    fx_to(SVP_PUMP);
    CHECK(sv_page_now(&ui) == SVP_PUMP && g.s.pl[SA_L_BASS].depth == 50, "FX: PUMP, BASS at 50 %% (%d, %s)",
          g.s.pl[SA_L_BASS].depth, sas_of(g.s.code[SA_L_BASS].sound)->name);
    sv_knob(&ui, SV_K3, 1);
    sv_knob(&ui, SV_K2, 6);
    CHECK(g.s.pl[SA_L_BASS].src == SA_PS_BEAT && g.s.pl[SA_L_BASS].rel == 80, "SOURCE BEAT, RELEASE 80");
    bars(1);
    shot("07c_bass_pump");
    {
        int mb = 0, mc = 0, sum = 0;
        g.s.pl[SA_L_CHORD].on = 0;
        for (int k = 0; k < 120; ++k) {
            run_ms(16);
            if (g.duck[SA_L_BASS] > mb) mb = g.duck[SA_L_BASS];
            if (g.duck[SA_L_CHORD] > mc) mc = g.duck[SA_L_CHORD];
            sum += g.duck[SA_L_BASS];
        }
        CHECK(mb > 5 && mc == 0, "BASS pumps on the beat, CHORD with its pump off stays up (%d %d)", mb, mc);
        /* (1.0.1) in dB: PUMP 45 %, DEPTH 50 %: some -4 dB at the bottom (duck ~47), and down a good part of the beat */
        CHECK(mb >= 44 && mb <= 50 && sum / 120 > mb / 3, "the pump: -4 dB deep (%d), held down (mean %d)", mb, sum / 120);
        g.s.pl[SA_L_CHORD].on = 1;
    }
    fx_to(SVP_GATE);
    CHECK(sv_page_now(&ui) == SVP_GATE, "FX: GATE");
    fx_to(SVP_FEEL);                               /* (Overfall FM) FEEL: Overfall's eight, at once */
    CHECK(sv_page_now(&ui) == SVP_FEEL, "FX: FEEL");
    sv_knob(&ui, SV_K3, 10);
    sv_knob(&ui, SV_K4, 10);
    CHECK(g.s.fl[SA_L_BASS][SA_FL_SWING] == 20 && g.s.fl[SA_L_BASS][SA_FL_GROOVE] == 20 && !sa_pending(&g),
          "FEEL: SWING 20, GROOVE 70 (%d %d), at once", g.s.fl[SA_L_BASS][SA_FL_SWING], g.s.fl[SA_L_BASS][SA_FL_GROOVE]);
    shot("08a_bass_feel");
    press(SV_B_FX);
    CHECK(sv_page_now(&ui) == SVP_FEEL2, "FX: FEEL 2");
    sv_knob(&ui, SV_K3, 15);                       /* (HUMAN third: MOOD not heard on a bass, not shown) */
    CHECK(g.s.fl[SA_L_BASS][SA_FL_HUMANIZE] == 30, "HUMANIZE 30");
    shot("08b_bass_feel2");
    bars(2);
    sv_knob(&ui, SV_K4, -15);
    press(SV_B_FX);
    sv_knob(&ui, SV_K3, 0);
    fx_to(SVP_FEEL);
    sv_knob(&ui, SV_K3, -10);
    sv_knob(&ui, SV_K4, -10);
    {   /* (Overfall FM) no MOD page: the modifiers are gone */
        int pg[SV_MAXPAGES], n = sv_pages(&ui, pg), mod = 0;
        for (int i = 0; i < n; ++i) mod |= pg[i] == SVP_MOD;
        CHECK(!mod, "no MOD page");
    }
    fx_to(SVP_HAND);                               /* (MANUAL: the last page) */
    press(SV_B_FX);
    CHECK(ui.fx == 0, "FX past the last page: TRACK");
    press(SV_B_FX);
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(ui.view == SV_V_CHORD && ui.fx == 0, "another layer: its home page, not the page FX was on");
    /* CHORD's ARP, off at first */
    fx_to(SVP_ARP);
    CHECK(sv_page_now(&ui) == SVP_ARP && g.ed[SA_L_CHORD].amode == SA_AR_OFF, "CHORD: ARP, OFF");
    sv_knob(&ui, SV_K1, 1);
    shot("10_chord_arp");
    all_palettes("chord_arp");
    press(SV_B_SEQ);
    bars(1);
    {
        const sa_code *c = &g.s.code[SA_L_CHORD];
        CHECK(c->amode == SA_AR_UP && c->arate == SA_RATE_8 && c->arange == 1 && c->agate == 70,
              "ARP on: UP (the first mode), 1/8, one octave, gate 70, dropped");
        int m0 = g.ed[SA_L_CHORD].amode;
        sv_knob(&ui, SV_K1, -2);
        CHECK(g.ed[SA_L_CHORD].amode == SA_AR_MODES - 1, "(Overfall FM) MODE goes round: back past OFF, the last (%d)",
              g.ed[SA_L_CHORD].amode);
        sv_knob(&ui, SV_K1, 2);
        CHECK(g.ed[SA_L_CHORD].amode == m0, "...and on round to UP again");
        press(SV_B_SEQ);
        bars(1);
    }
    fx_to(SVP_GATE);
    press(SV_B_REC);
    sv_key(&ui, SV_KEY_LO + 2, true);
    sv_key(&ui, SV_KEY_LO + 2, false);
    CHECK(g.ed_gate[SA_L_CHORD].own, "REC on GATE: a key, a gate step");
    shot("11_chord_gate_rec");
    press(SV_B_SEQ);
    fx_to(SVP_PUMP);
    CHECK(sv_page_now(&ui) == SVP_PUMP && ui.rec, "REC stays while FX turns");
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(!ui.rec && ui.view == SV_V_LEAD, "another layer: REC off");
    /* LEAD: OFF; EDIT: its steps from the keys (REC records, Overfall FM) */
    press(SV_B_EDIT);
    CHECK(ui.page == SV_PG_EDIT && sv_steps_on(&ui), "LEAD, EDIT: its EDIT, the keys its steps");
    {   /* (Overfall FM) a composed note (relative to the chord): lit as the note it is now */
        sa_code o = g.ed[SA_L_LEAD];
        sa_own_make(&g, &o);
        int lit = 0, want = 0;
        for (int st = 0; st < 16; ++st) {
            if (o.sn[st] == SA_NO_NOTE || ((o.chord >> st) & 1u)) continue;
            int k = g.ed_harm.key + o.sn[st] - SV_KEY_LO - 12 * ui.oct;
            if (k < 0 || k >= 27) continue;
            uint32_t fl, dl;
            ui.scur = st;
            want++;
            lit += sv_key_leds(&ui, &fl, &dl) && ((fl >> k) & 1u);
        }
        ui.scur = 0;
        CHECK(want > 0 && lit == want, "a composed step's note lit on its key (%d of %d)", lit, want);
    }
    sv_key(&ui, 69, true);
    sv_key(&ui, 69, false);
    sv_knob(&ui, SV_K1, 1);                        /* (Overfall FM: KNOB 1 the step; the keys stay on it) */
    sv_key(&ui, 72, true);
    sv_key(&ui, 72, false);
    CHECK(g.ed[SA_L_LEAD].own && g.ed[SA_L_LEAD].sn[0] != SA_NO_NOTE && g.ed[SA_L_LEAD].sn[1] != SA_NO_NOTE &&
          ui.scur == 1 && g.ed[SA_L_LEAD].sl[1] == 1, "two notes on two steps, the shortest");
    sv_key(&ui, 72, true);
    sv_key(&ui, 72, false);
    sv_key(&ui, 72, true);
    sv_key(&ui, 72, false);
    CHECK(g.ed[SA_L_LEAD].sl[1] == 3, "(Overfall FM) the same key again, twice: 3 sixteenths (%d)", g.ed[SA_L_LEAD].sl[1]);
    for (int i = 0; i < 20; ++i) { sv_key(&ui, 72, true); sv_key(&ui, 72, false); }
    CHECK(g.ed[SA_L_LEAD].sl[1] == 15, "...no further than the bar's end (%d)", g.ed[SA_L_LEAD].sl[1]);
    sv_key(&ui, 72, true);
    run_ms(SV_EDIT_HOLD + 50);
    sv_key(&ui, 72, false);
    CHECK(g.ed[SA_L_LEAD].sn[1] == SA_NO_NOTE && g.ed[SA_L_LEAD].sn[0] != SA_NO_NOTE, "a key held: the step's note off");
    sv_key(&ui, 72, true);
    sv_key(&ui, 72, false);
    CHECK(g.ed[SA_L_LEAD].sn[1] != SA_NO_NOTE && g.ed[SA_L_LEAD].sl[1] == 1, "...again: back, the shortest");
    bool mdn = sv_edit_midi(&ui, 74, true), mup = sv_edit_midi(&ui, 74, false);
    CHECK(mdn && mup && g.ed[SA_L_LEAD].sn[1] == 74 - g.ed_harm.key,
          "(Overfall FM) MIDI in on EDIT: a key there");
    sv_view(&ui, SV_V_LEAD);
    CHECK(!sv_edit_midi(&ui, 74, true), "MIDI in, not on EDIT: played as ever");
    press(SV_B_EDIT);
    shot("12_lead_steps");
    CHECK(!memcmp(&g.ed[SA_L_LEAD], &g.s.code[SA_L_LEAD], sizeof g.ed[0]), "(Overfall FM) EDIT is live: in the loop at once");
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_LAYER && ui.view == SV_V_LEAD, "(Overfall FM) SEQ in EDIT: done, the track's page");
    bars(2);
    CHECK(part_on[SA_L_LEAD] > 0, "LEAD plays its steps (%d)", part_on[SA_L_LEAD]);
    /* DRUMS: seven rows; KNOB 1 the row, KNOB 2 its INSTR (at once), the keys its steps under REC */
    sv_knob(&ui, SV_K_PRESETS, -3);
    CHECK(ui.view == SV_V_DRUMS && ui.layer == SA_L_DRUM0 + SA_DR_KICK, "DRUMS: the kick row");
    CHECK(sv_play_keys(&ui) == 1u << (60 - SV_KEY_LO), "DRUMS: the kick's own note (C, folded up) lit (%x)",
          sv_play_keys(&ui));
    {
        int before = part_on[SA_PART_DRUMS];
        sv_key(&ui, SV_KEY_LO + 7, true);
        CHECK(part_on[SA_PART_DRUMS] == before + 1 && strncmp(ui.msg, "KEYS", 4), "any key plays the drum picked, no message (%s)",
              ui.msg);
        sv_key(&ui, SV_KEY_LO + 7, false);
    }
    shot("13_drums");
    all_palettes("drums");
    sv_knob(&ui, SV_K1, 3);
    CHECK(ui.layer == SA_L_DRUM0 + SA_DR_HATS && g.s.code[ui.layer].sound == SA_DV_HAT, "DRUM: the HATS row, a HAT");
    sv_knob(&ui, SV_K2, 1);
    CHECK(g.s.code[ui.layer].sound == SA_DV_HAT && g.s.code[ui.layer].amode == 1 && strcmp(ui.msg, "HAT TIGHT"),
          "INSTR: HAT TIGHT, a variation (the card says it, no message: %s)", ui.msg);
    shot("13b_drums_variation");
    sv_knob(&ui, SV_K2, SA_DVARS - 1);
    CHECK(g.s.code[ui.layer].sound == SA_DV_OPEN && g.s.code[ui.layer].amode == 0 && !sa_pending(&g),
          "INSTR: the open hat, at once");
    sv_knob(&ui, SV_K2, 40);
    CHECK(g.s.code[ui.layer].sound == SA_DV_SHAKER && g.s.code[ui.layer].amode == SA_DVARS - 1,
          "INSTR stops at the row's last: SHAKER DEEP (%d %d)", g.s.code[ui.layer].sound, g.s.code[ui.layer].amode);
    sv_knob(&ui, SV_K2, -40);
    fx_to(SVP_HAND);                               /* (Overfall FM) ACCENT: on MANUAL */
    sv_knob(&ui, SV_K2, 10);
    CHECK(g.s.live[ui.layer].env == 70, "ACCENT");
    fx_to(SVP_HOME);
    press(SV_B_EDIT);                              /* (Overfall FM) EDIT on DRUMS: DRUM EDIT, from any of its pages */
    CHECK(ui.sedit && sv_page_now(&ui) == SVP_DSTEPS, "DRUMS, EDIT: DRUM EDIT");
    press(SV_B_EDIT);
    CHECK(!ui.sedit && ui.page == SV_PG_LAYER, "EDIT again: out of it");
    /* a row OFF: ALGORITHM gives it a pattern */
    sv_knob(&ui, SV_K1, 1);
    CHECK(ui.layer == SA_L_DRUM0 + SA_DR_TOMS && g.s.code[ui.layer].pat == SA_PAT_OFF, "TOMS: OFF");
    sv_knob(&ui, SV_K2, 2 * SA_DVARS);
    CHECK(g.s.code[ui.layer].sound == SA_DV_CONGA, "a conga on TOMS");
    {   /* (Overfall's knob 4) BEAT: the drums written anew to the next beat, in on the next bar */
        int ds = (int)SA_BEAT_OF(&g.s), up = ds < SA_DSS - 1 ? 1 : -1;
        sv_knob(&ui, SV_K4, up);
        CHECK((int)SA_BEAT_OF(&g.s) == ds + up && sa_pending(&g) && g.drop_armed, "BEAT: %s, on the 1",
              SAS_DS_NAME[ds + up]);
        shot("15_drums_take");
        bars(1);
        CHECK(!sa_pending(&g), "the take in");
    }
    fx_to(SVP_KIT);
    sv_knob(&ui, SV_K1, 3);
    CHECK(g.s.kit == SA_KIT_HARD, "KIT +3: HARD (%d)", g.s.kit);
    for (int k = 0; k < SA_KITS; ++k) {            /* every kit's name on its card */
        char nm[32];
        g.s.kit = (uint8_t)k;
        snprintf(nm, sizeof nm, "kit_%s", sa_kit_name(k));
        lint_where = nm;
        sv_draw_all(&ui);
    }
    CHECK(SA_KITS == 40 && !strcmp(sa_kit_name(SA_KIT_RUMBLE), "RUMBLE") && SA_KIT_INKEY(SA_KIT_HYPNO) && !SA_KIT_INKEY(SA_KIT_ACID) &&
          !SA_KIT_INKEY(SA_KIT_OF0) && SA_KIT_OF(SA_KIT_OF0) && !strcmp(sa_kit_name(SA_KITS - 1), "METAL"),
          "40 kits: HYPNO .. SOFT with the kick in key, then Overfall's 16 (%d)", SA_KITS);
    g.s.kit = SA_KIT_HARD;
    shot("16_drums_kit");
    /* KEY on SCL, and back */
    press(SV_B_SCL);
    CHECK(ui.page == SV_PG_KEY, "SCL: KEY");
    sv_knob(&ui, SV_K1, 2);
    shot("17_key");
    {   uint8_t sc = g.ed_harm.scale;              /* (Overfall FM) LYDIAN, the fifth scale */
        sv_knob(&ui, SV_K2, 9);
        CHECK(g.ed_harm.scale == SA_SC_LYDIAN && !strcmp(sa_scale_name(SA_SC_LYDIAN), "LYDIAN"), "SCALE: LYDIAN last");
        g.ed_harm.scale = sc;
    }
    {   uint8_t pg = g.ed_harm.prog, myn = g.ed_harm.myn;   /* (Overfall FM) MY CHORDS: its page between KEY and KEY 2 */
        sv_knob(&ui, SV_K3, SA_PROG_MY - g.ed_harm.prog);
        CHECK(g.ed_harm.prog == SA_PROG_MY && g.ed_harm.myn >= 1, "CHORDS: MY CHORDS, filled (%d)", g.ed_harm.myn);
        press(SV_B_SCL);
        CHECK(ui.key3 && !ui.key2, "SCL: MY CHORDS");
        sv_knob(&ui, SV_K3, 3);
        sv_knob(&ui, SV_K4, 2);
        shot("17a_my_chords");
        g.ed_harm.prog = pg, g.ed_harm.myn = myn;
        ui.key3 = false;
    }
    press(SV_B_SCL);                               /* (Overfall FM) KEY 2: CHORD, SCL's second page */
    {   sv_card c[4];
        sv_knob(&ui, SV_K1, 2);
        sv_cards_of(&ui, c);
        CHECK(ui.key2 && g.s.chx == SA_CX_9THS && !c[0].off && c[1].off, "KEY 2: CHORD 9THS, at once");
        shot("17b_key_chord");
        sv_knob(&ui, SV_K1, -2);
    }
    CHECK(g.s.chx == SA_CX_TRIADS, "TRIADS again");
    press(SV_B_FX);
    CHECK(ui.page == SV_PG_KEY && ui.key2, "FX on KEY: nothing (SCL turns its pages)");
    ui.key2 = false;
    press(SV_B_SEQ);
    bars(1);
    press(SV_B_SCL);
    CHECK(ui.page == SV_PG_KEY && ui.key2, "SCL again: KEY 2");
    press(SV_B_SCL);
    CHECK(ui.page == SV_PG_LAYER && ui.view == SV_V_DRUMS, "SCL a third time: back to DRUMS");
    /* HOME: every layer */
    press(SV_B_HOME);
    bars(1);
    shot("18_home_full");
    all_palettes("home_full");
    /* EDIT: a layer's pattern editor; KNOB 1 the step, REC: a key writes there */
    to_view(SV_V_BASS);
    press(SV_B_EDIT);
    CHECK(ui.page == SV_PG_EDIT && sv_page_button(&ui) == SV_B_EDIT, "EDIT: BASS's editor");
    {
        uint32_t seen = 0;
        for (int k = 0; k < 40; ++k) { run_ms(16); seen |= sv_play_keys(&ui); }
        CHECK(seen != 0, "EDIT: the keys light as BASS plays");
    }
    {   /* the NOTE knob: a rest gets a note, turning moves it up the scale; LENGTH below 1: the note goes */
        sv_knob(&ui, SV_K1, 9 - ui.scur);
        sa_code *c = &g.ed[SA_L_BASS];
        sa_own_make(&g, c);
        c->sn[9] = SA_NO_NOTE;
        c->chord &= (uint16_t)~(1u << 9);
        sv_knob(&ui, SV_K3, 1);                    /* (0.8.48: NOTE on KNOB 3, LENGTH on KNOB 2, FILL on KNOB 4) */
        int n0 = c->sn[9];
        sv_knob(&ui, SV_K3, 2);
        int n1 = c->sn[9];
        CHECK(n0 != SA_NO_NOTE && n1 > n0 && sa_snap(&g.ed_harm, g.ed_harm.key + n1) == g.ed_harm.key + n1,
              "NOTE: a rest gets a note (%d), turned two up the scale (%d)", n0, n1);
        shot("18c_edit_note");
        sv_knob(&ui, SV_K2, -20);
        CHECK(c->sn[9] == SA_NO_NOTE, "LENGTH below 1: the note goes");
        sv_knob(&ui, SV_K2, 1);
        CHECK(c->sn[9] != SA_NO_NOTE && c->sl[9] == 1, "LENGTH on a rest: a note there, a sixteenth");
        sv_knob(&ui, SV_K2, 3);
        CHECK(c->sl[9] == 4, "LENGTH: 4 sixteenths (%d)", c->sl[9]);
    }
    {   /* EDIT, no REC: a key writes its note at the step too, and sounds */
        sv_knob(&ui, SV_K1, 11 - ui.scur);
        int b0 = part_on[SA_L_BASS];
        sv_key(&ui, 62, true);
        run_ms(20);
        sv_key(&ui, 62, false);
        CHECK(!ui.rec && g.ed[SA_L_BASS].sn[11] != SA_NO_NOTE && ui.scur == 11 && part_on[SA_L_BASS] > b0,
              "EDIT: a key writes its note on the step as it is let go, sounds as it goes down (REC not needed)");
    }
    sv_knob(&ui, SV_K1, 5 - ui.scur);
    sv_key(&ui, 60, true);
    sv_key(&ui, 60, false);
    CHECK(g.ed[SA_L_BASS].own && g.ed[SA_L_BASS].sn[5] != SA_NO_NOTE && ui.scur == 5, "EDIT: a key, a note on step 6");
    sv_knob(&ui, SV_K4, 2);
    CHECK(!strcmp(sv_fill_name(&ui, ui.fill), "ARP UP") && g.ed[SA_L_BASS].sn[0] != SA_NO_NOTE &&
          g.ed[SA_L_BASS].sn[2] > g.ed[SA_L_BASS].sn[0], "FILL: ARP UP, a line up the scale");
    shot("18f_edit_fill");
    shot("18d_edit_bass");
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_LAYER && !ui.rec, "SEQ: EDIT done, back, REC off");
    to_view(SV_V_DRUMS);
    {   /* (Overfall FM) DRUM EDIT, after fm1-loom's: EDIT on DRUMS; white keys the steps, black the drums */
        fx_to(SVP_KIT);
        press(SV_B_EDIT);
        CHECK(ui.sedit && sv_page_now(&ui) == SVP_DSTEPS, "DRUMS' SOUND, EDIT: DRUM EDIT, STEPS");
        int l = ui.layer, d0 = ui.drow;
        bool was = (g.ed[l].hits >> 1) & 1u;
        sv_key(&ui, SV_KEY_LO + 2, true);          /* (G3: the second white key, step 2) */
        sv_tick(&ui, 50);
        sv_key(&ui, SV_KEY_LO + 2, false);
        CHECK(((g.ed[l].hits >> 1) & 1u) != was && !memcmp(&g.ed[l], &g.s.code[l], sizeof g.ed[0]),
              "a white key tapped: its step's hit on or off, in the loop at once");
        if (!((g.ed[l].hits >> 1) & 1u)) { sv_key(&ui, SV_KEY_LO + 2, true); sv_key(&ui, SV_KEY_LO + 2, false); }
        sv_key(&ui, SV_KEY_LO + 2, true);
        sv_knob(&ui, SV_K2, 2);
        sv_knob(&ui, SV_K1, 1);
        shot("18a_drum_edit_held");
        sv_key(&ui, SV_KEY_LO + 2, false);
        CHECK(sa_chance(&g.ed[l], 1) == 2 && ((g.ed[l].acc >> 1) & 1u) && ((g.ed[l].hits >> 1) & 1u),
              "a step held: CHANCE 50 %%, ACCENT, the hit kept (%d)", sa_chance(&g.ed[l], 1));
        sv_key(&ui, SV_KEY_LO + 1, true);          /* (F#3: the first black key, KICK) */
        sv_key(&ui, SV_KEY_LO + 1, false);
        CHECK(ui.layer == SA_L_DRUM0 + SA_DR_KICK, "a black key: its drum picked");
        sv_key(&ui, SV_KEY_LO + 3, true);          /* (G#3: SNARE) */
        sv_key(&ui, SV_KEY_LO + 3, false);
        CHECK(ui.layer == SA_L_DRUM0 + SA_DR_SNARE, "the next black key: the next drum");
        shot("18b_drum_edit_steps");
        press(SV_B_FX);
        CHECK(sv_page_now(&ui) == SVP_DKIT, "FX: KIT");
        sv_knob(&ui, SV_K1, 3);
        CHECK(sa_dk(&g.s, SA_DR_SNARE, 0) == 3, "KIT: the snare's own TUNE");
        shot("18c_drum_edit_kit");
        sv_knob(&ui, SV_K1, -3);
        sa_step_chance(&g, l, 1, -9);
        sa_step_acc(&g, l, 1, -1);
        press(SV_B_HOME);
        CHECK(!ui.sedit && sv_page_now(&ui) == SVP_KIT, "HOME: back to DRUMS' SOUND");
        ui.drow = d0, ui.layer = l;
    }
    press(SV_B_EDIT);                              /* (Overfall FM) DRUM EDIT: FILL on KNOB 4, SOLO on KNOB 2 */
    {
        sa_code was = g.ed[ui.layer];
        sv_knob(&ui, SV_K4, 1);
        CHECK((sv_ed_bits(&ui, ui.layer) & 0xF000u) == 0xF000u && !strcmp(sv_fill_name(&ui, ui.fill), "ROLL"),
              "DRUM EDIT, KNOB 4: FILL ROLL, the last beat in sixteenths (%04x)", sv_ed_bits(&ui, ui.layer));
        sv_knob(&ui, SV_K4, -1);
        CHECK(ui.fill == 0 && !memcmp(&g.ed[ui.layer], &was, sizeof was), "FILL back to CURR: the drum as found");
    }
    shot("18e_edit_drum");
    if (!sv_ed_bits(&ui, ui.layer)) { sa_step_press(&g, ui.layer, 0, 0, false); sv_edit_live(&ui); }   /* (a hit to hear) */
    {
        if (!g.playing) sa_play(&g, true);
        sv_knob(&ui, SV_K2, 1);
        CHECK(g.ed_solo == ui.layer + 1 && strstr(ui.msg, "SOLO"), "DRUM EDIT, KNOB 2: SOLO, this drum alone");
        int s0 = part_on[0] + part_on[1] + part_on[2], d0 = part_on[SA_PART_DRUMS];
        bars(2);
        CHECK(part_on[0] + part_on[1] + part_on[2] == s0, "SOLO: no synth note (%d)", part_on[0] + part_on[1] + part_on[2] - s0);
        CHECK(part_on[SA_PART_DRUMS] > d0, "SOLO: the drum plays (%d hits)", part_on[SA_PART_DRUMS] - d0);
        shot("18e2_edit_drum_solo");
    }
    press(SV_B_EDIT);
    sv_tick(&ui, 16);
    CHECK(!g.ed_solo && !ui.sedit, "DRUM EDIT left: its SOLO off, all of it again");
    press(SV_B_HOME);
    bars(1);
    /* ENV held: a drum fill from the next beat, the drums' own notes out; let go: back */
    {
        int before = part_on[SA_PART_DRUMS];
        sv_button(&ui, SV_B_ENV, true);
        bars(1);
        CHECK(g.fill_on && part_on[SA_PART_DRUMS] - before > 16, "ENV held: a fill plays (%d drum hits in a bar)",
              part_on[SA_PART_DRUMS] - before);
        float sw = 0.0f;
        for (int i = 0; i < 40; ++i) { run_ms(10); if (g.sweep > sw) sw = g.sweep; }
        CHECK(sw > 0.1f, "a fill dips the filter towards the 1 (%.2f)", sw);
        int k1 = g.fill_kind;                      /* (0.8.43) held on: another fill each bar */
        bars(1);
        int k2 = g.fill_kind;
        bars(1);
        CHECK(g.fill_on && k2 == (k1 + 1) % 8 && g.fill_kind == (k1 + 2) % 8, "ENV held on: the next fill each bar (%d %d %d)",
              k1, k2, g.fill_kind);
        int k0 = g.fill_kind;
        sv_button(&ui, SV_B_ENV, false);
        CHECK(!g.fill_on && g.fill_kind == (k0 + 1) % 8, "let go: the groove, the next fill next time");
    }
    /* (Overfall FM) GENERATE (SEQ held) on HOME: the DRUMS picked, every drum row new; the GROOVE picked, new chords and
     * every part; in on the next bar, no SEQ to press */
    {
        press(SV_B_HOME);
        if (ui.page != SV_PG_MAIN) press(SV_B_HOME);
        if (ui.home2 == 3) press(SV_B_HOME);
        sa_edit_reset(&g);
        sv_knob(&ui, SV_K_PRESETS, -8);
        sv_knob(&ui, SV_K_PRESETS, sv_ord_of(&ui, SV_V_DRUMS));
        sv_button(&ui, SV_B_SEQ, true);
        run_ms(500);
        CHECK(!sa_pending(&g), "SEQ held half a second: nothing yet");
        run_ms(600);
        sv_button(&ui, SV_B_SEQ, false);
        CHECK(g.ed[SA_L_DRUM0 + SA_DR_KICK].own && g.ed[SA_L_DRUM0 + SA_DR_KICK].hits & 1u &&
              (g.ed[SA_L_DRUM0 + SA_DR_SNARE].hits | g.ed[SA_L_DRUM0 + SA_DR_CLAP].hits) & (1u << 4) && g.drop_armed,
              "SEQ held, DRUMS: a kick on the one, a backbeat, on the next bar (%s)", ui.msg);
        bars(1);
        sa_edit_reset(&g);
        sv_knob(&ui, SV_K_PRESETS, -8);
        uint8_t prog = g.s.harm.prog;
        sv_button(&ui, SV_B_SEQ, true);
        run_ms(1100);
        sv_button(&ui, SV_B_SEQ, false);
        CHECK(g.ed_harm.prog != prog && g.ed[SA_L_LEAD].own && g.ed[SA_L_CHORD].own && g.drop_armed,
              "SEQ held, the GROOVE: new chords, every part (%s)", ui.msg);
        shot("25_generate_groove");
        bars(2);
        CHECK(g.s.harm.prog == g.ed_harm.prog && part_on[SA_L_LEAD] > 0, "the new groove plays");
        int b0 = part_on[SA_L_BASS];
        bars(2);
        CHECK(part_on[SA_L_BASS] > b0, "the new bass line plays (%d)", part_on[SA_L_BASS] - b0);
    }
    /* DRUMS, no drum row picked: a key plays nothing, never LEAD */
    {
        to_view(SV_V_DRUMS);
        int keep = ui.layer, l0 = part_on[SA_L_LEAD];
        ui.layer = -1;
        sv_key(&ui, 72, true);
        sv_key(&ui, 72, false);
        CHECK(part_on[SA_L_LEAD] == l0, "DRUMS, no row: the keys never play LEAD");
        ui.layer = keep;
        press(SV_B_HOME);
    }
    /* (Overfall FM) SEQ held on a track's page: its GENERATE; on START (SEQ's own job) nothing more */
    {
        to_view(SV_V_BASS);
        uint32_t tk = ui.take[1 + SA_TK_BASS];
        sv_button(&ui, SV_B_SEQ, true);
        run_ms(1100);
        sv_button(&ui, SV_B_SEQ, false);
        uint32_t tk2 = ui.take[1 + SA_TK_BASS];
        CHECK(tk2 != tk && strstr(ui.msg, "BASS: NEW TAKE"), "SEQ held on BASS: a new take, random (%s)", ui.msg);
        sv_button(&ui, SV_B_SEQ, true);
        run_ms(1100);
        sv_button(&ui, SV_B_SEQ, false);
        CHECK(ui.take[1 + SA_TK_BASS] != tk2, "SEQ held again: another take");
        bars(1);
        if (sa_track_in(&g, SA_TK_LEAD)) {           /* (Overfall FM) KNOB 4 on a lead: DENSITY, the same take again */
            to_view(SV_V_LEAD);
            fx_to(SVP_TRACK);
            int dn = g.s.fl[g.s.code[SA_L_LEAD].part][SA_FL_DENSITY];
            uint32_t tl = ui.take[1 + SA_TK_LEAD];
            sv_knob(&ui, SV_K4, dn > 0 ? -2 : 2);
            CHECK(g.s.fl[g.s.code[SA_L_LEAD].part][SA_FL_DENSITY] == dn + (dn > 0 ? -10 : 10) && g.drop_armed &&
                  (!tl || ui.take[1 + SA_TK_LEAD] == tl), "DENSITY: 10 more or less, LEAD written again from the next bar");
            shot("31_density");
            bars(1);
            press(SV_B_HOME);
            to_view(SV_V_BASS);
        }
        press(SV_B_HOME);
    }
    /* MOVES: a tap is the button's job; held past 300 ms a move, the button's job not done */
    {
        int o0 = ui.oct;
        press(SV_B_OCTUP);
        CHECK(ui.oct == o0 + 1 && !ui.moves, "OCT+ tapped: the octave");
        sv_button(&ui, SV_B_OCTUP, true);
        run_ms(400);
        CHECK(ui.moves == 1u << SV_MV_THROW && ui.oct == o0 + 1, "OCT+ held: THROW (moves %u)", ui.moves);
        sv_button(&ui, SV_B_OCTUP, false);
        CHECK(!ui.moves && ui.oct == o0 + 1, "let go: THROW over, the octave as it was");
        press(SV_B_OCTDN);
        sv_button(&ui, SV_B_REC, true);
        sv_button(&ui, SV_B_EDIT, true);
        sv_button(&ui, SV_B_OCTDN, true);
        run_ms(400);
        CHECK(ui.moves == ((1u << SV_MV_WOBBLE) | (1u << SV_MV_STOP) | (1u << SV_MV_WASH)) && !ui.rec,
              "REC EDIT OCT- held together: WOBBLE TAPE STOP WASH (moves %u), REC not toggled", ui.moves);
        g.wobble = true;
        float sw = 0.0f;
        for (int i = 0; i < 30; ++i) { run_ms(10); if (g.sweep > sw) sw = g.sweep; }
        g.wobble = false;
        CHECK(sw > 0.4f, "WOBBLE: the filter moves (%.2f)", sw);
        sv_button(&ui, SV_B_REC, false);
        sv_button(&ui, SV_B_EDIT, false);
        sv_button(&ui, SV_B_OCTDN, false);
        CHECK(!ui.moves && ui.page != SV_PG_EDIT, "let go: the moves over, no EDIT opened");
    }
    /* ARP held: BREAK, the drums and the bass out at once; let go: in on the next 1 */
    {
        int d0 = part_on[SA_PART_DRUMS], b0 = part_on[SA_L_BASS], c0 = part_on[SA_L_CHORD];
        sv_button(&ui, SV_B_ARP, true);
        bars(2);                                    /* (two: a slow chord pattern plays at least once) */
        CHECK(g.brk_on && part_on[SA_PART_DRUMS] == d0 && part_on[SA_L_BASS] == b0 && part_on[SA_L_CHORD] > c0,
              "BREAK: no drums, no bass, the chord on");
        sv_button(&ui, SV_B_ARP, false);
        CHECK(g.brk_on, "let go: still out until the 1");
        bars(1);
        CHECK(!g.brk_on && part_on[SA_PART_DRUMS] > d0, "on the 1: the drop");
        CHECK(!g.back_on, "a short BREAK: everything back at once");
    }
    /* BREAK held over 4 bars: let go, the drums back one by one over two bars (the kick first) */
    {
        bars(1);
        int n0 = part_on[SA_PART_DRUMS];
        bars(1);
        int full = part_on[SA_PART_DRUMS] - n0;
        sv_button(&ui, SV_B_ARP, true);
        bars(5);
        sv_button(&ui, SV_B_ARP, false);
        int a = part_on[SA_PART_DRUMS];
        bars(1);
        int b1 = part_on[SA_PART_DRUMS] - a;
        CHECK(!g.brk_on && g.back_on, "a long BREAK let go: back in (%d)", g.brk_bars);
        a = part_on[SA_PART_DRUMS];
        bars(1);
        int b2 = part_on[SA_PART_DRUMS] - a;
        a = part_on[SA_PART_DRUMS];
        bars(1);
        int b3 = part_on[SA_PART_DRUMS] - a;
        CHECK(b1 > 0 && b1 < b2 && b2 < full && b3 > b2 && !g.back_on,
              "one by one: %d then %d drum hits, then the whole beat (%d of %d)", b1, b2, b3, full);
    }
    /* LFO held: SWEEP, the filter closing; let go: open */
    sv_button(&ui, SV_B_LFO, true);
    bars(1);
    CHECK(g.sweep > 0.3f && g.sweep < 0.8f, "SWEEP: half closed after a bar (%d %%)", (int)(g.sweep * 100.0f));
    sv_button(&ui, SV_B_LFO, false);
    CHECK(g.sweep_man == 0.0f, "let go: open");
    /* the STYLEs: every name they use there */
    for (int k = 0; k < SAS_NSTYLES; ++k) {
        const sas_style *y = &SAS_STYLE[k];
        if (!y->bass[0]) continue;                    /* (Overfall FM) SURPRISE ME: another style, rolled */
        const char *snd[6] = {y->bass[0], y->bass[1], y->chord[0], y->chord[1], y->lead[0], y->lead[1]};
        for (int i = 0; i < 6; ++i)
            CHECK(!snd[i] || sas_find(snd[i]) >= 0, "style %s: the sound %s", y->name, snd[i] ? snd[i] : "");
        CHECK(y->bpm_lo <= y->bpm_hi && y->bpm_hi <= 200, "style %s: its tempo", y->name);
        for (int i = 0; i < 2; ++i) {                 /* (0.8.41) its basses and chords: of their kinds */
            int bs = sas_find(y->bass[i]), cs = sas_find(y->chord[i]);
            CHECK(bs >= 0 && sas_of(bs)->role == SAS_R_BASS, "style %s: a BASS sound %d", y->name, i);
            CHECK(cs >= 0 && (sas_of(cs)->role == SAS_R_KEYS || sas_of(cs)->role == SAS_R_PAD), "style %s: a CHORD sound %d",
                  y->name, i);
        }
        for (int i = 0; i < 2; ++i) {                 /* (0.8.23) every style its own leads */
            int ls = y->lead[i] ? sas_find(y->lead[i]) : -1;
            /* (Overfall FM: as Overfall's styles, the third part may be a pad or a pluck, playing a pad's line) */
            CHECK(ls >= 0 && sas_of(ls)->role != SAS_R_BASS, "style %s: a LEAD part's sound %d", y->name, i);
        }
    }
    for (int i = 0; i < SAS_NSOUNDS; ++i)             /* the sounds by name: each name once */
        CHECK(sas_find(SAS_SOUND[i].name) == i, "the sound %s: its name once", SAS_SOUND[i].name);
    CHECK(SAS_NSTYLES == 43, "Overfall's 29 styles (MELODIC EDM, TRAP, CINEMATIC and SCIFI last) and 14 of Sardine's (%d)", SAS_NSTYLES);
    for (unsigned i = 0; i < sizeof SAS_TRK / sizeof SAS_TRK[0]; ++i) {   /* (a style's own TRACKS) */
        int f = 0;
        for (int k = 0; k < SAS_NSTYLES; ++k) f += !strcmp(SAS_STYLE[k].name, SAS_TRK[i].name);
        CHECK(f == 1, "TRACKS of %s: a style", SAS_TRK[i].name);
        CHECK(!SAS_TRK[i].arp || (sas_find(SAS_TRK[i].arp) >= 0 && sas_fits(SA_PART_ARP, sas_find(SAS_TRK[i].arp))),
              "TRACKS of %s: its ARP sound fits ARP", SAS_TRK[i].name);
    }
    {   /* (Overfall FM) every style its BEAT and BASS LINE (SURPRISE ME: another's); the composer writes by them */
        for (int k = 0; k < SAS_NSTYLES; ++k) {
            if (!SAS_STYLE[k].bass[0]) continue;
            int f = 0;
            for (unsigned i = 0; i < sizeof SAS_BEAT / sizeof SAS_BEAT[0]; ++i) f += !strcmp(SAS_BEAT[i].name, SAS_STYLE[k].name);
            CHECK(f == 1, "style %s: its BEAT and BASS LINE once (%d)", SAS_STYLE[k].name, f);
        }
        sa_pool pl;
        sas_pool_make(&pl);
        static sa_settings t;
        int house = -1, jazz = -1, latin = -1;
        for (int k = 0; k < SAS_NSTYLES; ++k) {
            if (!strcmp(SAS_STYLE[k].name, "HOUSE")) house = k;
            if (!strcmp(SAS_STYLE[k].name, "JAZZ")) jazz = k;
            if (!strcmp(SAS_STYLE[k].name, "LATIN")) latin = k;
        }
        for (int k = 0; k < SAS_NSTYLES; ++k) {           /* (a style's own TRACKS: SCIFI no drums or SFX, the rest in,
                                                            * CINEMATIC its chords always, CHAMBER no drums) */
            const char *nm = SAS_STYLE[k].name;
            if (strcmp(nm, "SCIFI") && strcmp(nm, "CINEMATIC") && strcmp(nm, "CHAMBER")) continue;
            sas_style_apply(&t, k, 7, &pl, !strcmp(nm, "CINEMATIC") ? 0x09 : 0x3F);
            uint8_t m = sa_tracks_of(&t);
            CHECK(!strcmp(nm, "SCIFI") ? m == 0x1E : !strcmp(nm, "CINEMATIC") ? (m & 0x04) != 0 : !(m & 0x01),
                  "style %s: its own TRACKS (%02X)", nm, m);
        }
        for (int k = 0; k < SAS_NSTYLES; ++k) {           /* (AMBIENT: no drums, its chords in; AMBIENT SCIFI CINEMATIC: the
                                                            * chords held to the bar's end, in every time, GENERATEd too) */
            const char *nm = SAS_STYLE[k].name;
            bool am = !strcmp(nm, "AMBIENT");
            if (!am && strcmp(nm, "SCIFI") && strcmp(nm, "CINEMATIC")) continue;
            int bad = 0, two = 0;
            for (uint32_t sd = 1; sd < 91; ++sd) {
                sas_style_apply(&t, k, sd, &pl, 0x0B);
                if (am && (sa_tracks_of(&t) & 0x05) != 0x04) bad++;
                t.meter = (uint8_t)(sd % SA_METERS);
                sa_compose_settings(&t, sd, sa_tracks_of(&t));
                const sa_code *c = &t.code[SA_L_CHORD];
                int n = sa_meter_steps(t.meter), sum = 0, hits = 0;
                for (int i = 0; i < 16; ++i) if ((c->chord >> i) & 1u) { sum += c->sl[i]; hits++; }
                if (!(c->chord & 1u) || hits > 2 || sum != (n > 16 ? 16 : n)) bad++;
                two += hits == 2;
            }
            CHECK(!bad && two > 10 && two < 80, "style %s: held chords (%d bad, %d of 90 in halves)", nm, bad, two);
            CHECK(SA_CHELD(&t) != 0, "style %s: kept held", nm);
            CHECK((SA_BHOLD(&t) != 0) == !strcmp(nm, "SCIFI"), "style %s: BASS a drone, SCIFI's only", nm);
        }
        for (int k = 0; k < SAS_NSTYLES; ++k)            /* a fresh groove: sas_fix (the load's check) changes nothing */
            for (uint32_t sd = 1; sd < 9; ++sd) {
                static sa_settings u;
                sas_style_apply(&t, k, sd, &pl, 0x3F);
                sa_compose_settings(&t, sd, 0x0F);
                u = t;
                sas_fix(&u);
                if (memcmp(&u, &t, sizeof t)) {
                    const uint8_t *x = (const uint8_t *)&u, *y = (const uint8_t *)&t;
                    size_t o = 0;
                    while (x[o] == y[o]) ++o;
                    printf("FIX CHANGES %s seed %u at byte %zu (%u -> %u)\n", SAS_STYLE[k].name, (unsigned)sd, o, y[o], x[o]);
                    CHECK(0, "a fresh groove passes sas_fix unchanged");
                    k = SAS_NSTYLES;
                    break;
                }
            }
        sas_style_apply(&t, house, 11, &pl, 0x3F);
        t.meter = SA_MT_44;
        sa_compose_settings(&t, 5, 0x0F);
        CHECK(SA_BEAT_OF(&t) == SA_DS_FOUR && (t.code[SA_L_DRUM0 + SA_DR_KICK].hits & 0x1111u) == 0x1111u &&
              (t.code[SA_L_BASS].sn[2] != SA_NO_NOTE && t.code[SA_L_BASS].sn[0] == SA_NO_NOTE),
              "HOUSE: four on the floor, the bass on the offbeats");
        sas_style_apply(&t, jazz, 11, &pl, 0x3F);
        t.meter = SA_MT_44;
        sa_compose_settings(&t, 5, 0x0F);
        int q = 0;
        for (int st = 0; st < 16; st += 4) q += t.code[SA_L_BASS].sn[st] != SA_NO_NOTE;
        CHECK(SA_BASS_OF(&t) == SA_BS_WALK && q == 4, "JAZZ: a walking bass, a note a beat (%d)", q);
        sas_style_apply(&t, latin, 11, &pl, 0x3F);
        t.meter = SA_MT_44;
        sa_compose_settings(&t, 5, 0x0F);
        CHECK(t.code[SA_L_DRUM0 + SA_DR_RIM].hits == 0x1449u, "LATIN: the son clave on the rim (%04x)", t.code[SA_L_DRUM0 + SA_DR_RIM].hits);
        int trap = -1, rolls = 0, onkick = 1;      /* (Overfall's TRAP, 4 Dec) */
        for (int k = 0; k < SAS_NSTYLES; ++k) if (!strcmp(SAS_STYLE[k].name, "TRAP")) trap = k;
        for (uint32_t sd = 1; sd <= 12; ++sd) {
            sas_style_apply(&t, trap, sd, &pl, 0x3F);
            t.meter = SA_MT_44;
            sa_compose_settings(&t, sd, 0x0F);
            const sa_code *hc = &t.code[SA_L_DRUM0 + SA_DR_HATS], *kc = &t.code[SA_L_DRUM0 + SA_DR_KICK];
            for (int st = 0; st < 16; ++st) {
                if (sa_roll(hc, st)) { rolls++; if (!((hc->hits >> st) & 1u)) rolls -= 100; }
                if (t.code[SA_L_BASS].sn[st] != SA_NO_NOTE && !((kc->hits >> st) & 1u)) onkick = 0;
            }
            if (!(kc->hits & 1u) || t.code[SA_L_DRUM0 + SA_DR_CLAP].hits != 0x0100u) onkick = 0;
        }
        CHECK(SA_BEAT_OF(&t) == SA_DS_TRAP && SA_BASS_OF(&t) == SA_BS_808 && onkick && rolls > 0,
              "TRAP: half time (the clap on three), the 808 on the kick, the hats' ROLLs on hits (%d)", rolls);
    }
    {
        sa_pool pool;
        sa_settings t;
        sas_pool_make(&pool);
        int acid = 0;
        while (acid < SAS_NSTYLES - 1 && strcmp(SAS_STYLE[acid].name, "ACID")) acid++;
        sas_style_apply(&t, acid, 3, &pool, 0x3F);       /* ACID */
        CHECK(!strcmp(sas_of(t.code[SA_L_BASS].sound)->name, "ACID") && t.bpm >= 128 && t.bpm <= 134 && t.style == acid,
              "ACID: the ACID bass, its tempo (%s %d)", sas_of(t.code[SA_L_BASS].sound)->name, t.bpm);
        int longs = 0, tries = 0, mel = 0;         /* (0.8.43) a fresh groove's LEAD: mostly one that holds its notes;
                                                    * its line mostly a melody over bars */
        for (int k = 0; k < SAS_NSTYLES; ++k)
            for (uint32_t sd = 1; sd <= 10; ++sd) {
                int tk = sas_trk_of(SAS_STYLE[k].name);
                if (tk >= 0 && (SAS_TRK[tk].drop & 0x08u)) continue;   /* (no LEAD in that style: SCIFI) */
                sas_style_apply(&t, k, sd * 977u, &pool, 0x3F);
                longs += !sas_short(sas_of(t.code[SA_L_LEAD].sound)->name);
                {   /* (Overfall FM) the LEAD the composer's: its own notes */
                    int nn = 0;
                    for (int st = 0; st < 16; ++st) nn += t.code[SA_L_LEAD].sn[st] != SA_NO_NOTE;
                    mel += t.code[SA_L_LEAD].own && nn >= 1;   /* (a held note: the composer's too) */
                }
                tries++;
            }
        CHECK(longs * 100 >= tries * 85 && mel == tries, "fresh grooves: %d of %d leads hold their notes, %d the composer's",
              longs, tries, mel);
        for (int i = 0; i < pool.nlead; ++i)
            CHECK(!sas_short(sas_of(pool.lead[i])->name), "the lead pool: %s holds its notes", sas_of(pool.lead[i])->name);
    }
    /* the MIXER on GLO (Overfall FM, as Overfall's): a column a track, PRESETS picks it; KNOB 1 LEVEL .. KNOB 4 ON MUTE SOLO */
    press(SV_B_GLO);
    CHECK(ui.page == SV_PG_MIXER && sv_page_button(&ui) == SV_B_GLO, "GLO: MIXER");
    ui.mix_off = SA_TK_DRUMS;
    sv_knob(&ui, SV_K1, -10);
    CHECK(g.s.dvol == 50, "MIXER: DRUMS' LEVEL (70 less 20) (%d)", g.s.dvol);
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(ui.mix_off != SA_TK_DRUMS && sa_track_in(&g, ui.mix_off), "PRESETS: the next track in the groove (%d)", ui.mix_off);
    bars(1);
    shot("18b_mixer");
    all_palettes("mixer");
    ui.mix_off = SA_TK_CHORD;
    sv_knob(&ui, SV_K4, 1);
    CHECK(g.s.live[SA_L_CHORD].mute, "KNOB 4 up: MUTE, CHORD muted");
    shot("18c_mixer_mute");
    sv_knob(&ui, SV_K4, -1);
    ui.mix_off = SA_TK_BASS;
    sv_knob(&ui, SV_K4, 1);
    sv_knob(&ui, SV_K4, 1);
    {
        int b0 = part_on[SA_L_BASS], c0 = part_on[SA_L_CHORD], d0 = part_on[SA_PART_DRUMS];
        bars(1);
        CHECK(g.solo == 4 && !g.s.live[SA_L_BASS].mute && part_on[SA_L_BASS] > b0 && part_on[SA_L_CHORD] == c0 &&
              part_on[SA_PART_DRUMS] == d0, "KNOB 4 up again: SOLO, BASS alone");
    }
    shot("18g_mixer_solo");
    sv_knob(&ui, SV_K4, -2);
    CHECK(g.solo == 0 && !g.s.live[SA_L_BASS].mute, "KNOB 4 down: ON, all");
    press(SV_B_GLO);
    CHECK(ui.mixmute == 3, "GLO again: STYLE (MUTE and SOLO on the MIXER's KNOB 4)");
    press(SV_B_SEQ);                               /* (0.8.28) the style as it is: SEQ takes it all the same, lit */
    CHECK(ui.style_pick == g.s.style && ui.req_act == SV_SA_STYLE && ui.req_slot == g.s.style && ui.hot == 0,
          "STYLE unchanged, SEQ: a fresh groove in the same style, the card lit");
    ui.req_act = -1;
    sv_knob(&ui, SV_K1, 5);
    sv_knob(&ui, SV_K2, 2);
    sv_knob(&ui, SV_K3, 1);
    CHECK(g.s.intro == 2 && g.s.arc == 1, "INTRO 8 BARS, ARC 16 BARS");
    shot("18h_style");
    all_palettes("style");
    {   /* (0.8.44) the ARC drawn: playing, in its break (INTRO 8, then bar 10 of 16) */
        int32_t b0 = g.bar;
        bool pl = g.playing;
        g.playing = true;
        g.bar = 8 + 10;
        shot("18h2_style_arc_break");
        g.bar = 8 + 14;
        shot("18h3_style_arc_build");
        g.playing = pl;
        g.bar = b0;
    }
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_STYLE && ui.req_slot == ui.style_pick, "SEQ: a groove in the style asked");
    ui.req_act = -1;
    g.s.intro = g.s.arc = 0;
    press(SV_B_GLO);
    CHECK(ui.page == SV_PG_MIXER && ui.mixmute == 4 && ui.live_start == SA_START_KICK, "GLO: LIVE, START KICK");
    shot("18h2_live_setup");
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_LIVE, "LIVE, SEQ: the mix set up, asked");
    ui.req_act = -1;
    {   /* (the glue: the groove in, its START cued) */
        static sa_settings ls;
        ls = g.s;
        g.build_cue = SA_START_KICK;
        sa_set_arm(&g, &ls);
        bars(1);
        int s0 = part_on[0] + part_on[1] + part_on[2], d0 = part_on[SA_PART_DRUMS];
        bars(1);
        int syn = part_on[0] + part_on[1] + part_on[2] - s0, dr = part_on[SA_PART_DRUMS] - d0;
        CHECK(g.build_n > 3 && sa_build_peek(&g) == SA_L_DRUM0 + SA_DR_HATS && syn == 0 && dr > 0 && dr <= 8,
              "LIVE KICK: the kick alone (%d drum hits, %d synth notes), the hats next", dr, syn);
        int dup = 0;
        for (int i = 0; i < g.build_n; ++i)
            for (int j = 0; j < i; ++j) dup += g.build_order[i] == g.build_order[j];
        CHECK(dup == 0 && g.build_n <= 10, "the build: each layer once (%d)", g.build_n);
        press(SV_B_SEQ);
        CHECK(g.build_req && ui.req_act < 0 && sa_build_peek(&g) == SA_L_DRUM0 + SA_DR_HATS,
              "SEQ (on LIVE too, playing): the hats in on the 1");
        bars(1);
        CHECK(!g.build_req && sa_build_peek(&g) == SA_L_BASS, "the hats in, the bass next");
        shot("18h3_live");
        ui.live_build = 0;
        sv_knob(&ui, SV_K3, 1);
        CHECK(g.build_auto == 8, "BUILD 8 BARS");
        for (int k = 0; k < 4; ++k) bars(25);
        CHECK(sa_build_peek(&g) < 0 && g.build_out == 0, "by itself, every 8 bars: all in");
        sv_knob(&ui, SV_K3, -1);
    }
    press(SV_B_GLO);                               /* (Overfall FM) after LIVE: PATTERNS (SONG retired) */
    CHECK(ui.page == SV_PG_SETS, "GLO past LIVE: PATTERNS");
    press(SV_B_GLO);                               /* (Overfall FM) CHAIN: Sardine's SONG, of the patterns */
    CHECK(ui.page == SV_PG_MIXER && ui.mixmute == 5, "GLO on PATTERNS: CHAIN");
    CHECK(ui.song.set[0] == 1 && ui.song.set[3] == 4 && ui.song.set[4] == 0 && sv_song_bars(ui.song.bars[0]) == 16,
          "CHAIN: patterns 1..4, 16 bars each");
    sv_knob(&ui, SV_K1, 4);
    sv_knob(&ui, SV_K2, 2);
    sv_knob(&ui, SV_K3, 1);
    CHECK(ui.song_pick == 4 && ui.song.set[4] == 2 && sv_song_bars(ui.song.bars[4]) == 8, "CHAIN: step 5, pattern 2, 8 bars");
    sv_knob(&ui, SV_K4, 1);
    CHECK(ui.song.on, "CHAIN ON");
    shot("18i_chain");
    sv_knob(&ui, SV_K4, -1);
    press(SV_B_GLO);
    CHECK(ui.page == SV_PG_MIXER && ui.mixmute == 6 && ui.glue == SV_GLUE_SOFT, "GLO on CHAIN: MASTER, GLUE SOFT");
    sv_knob(&ui, SV_K1, 1);
    CHECK(ui.glue == SV_GLUE_FULL, "KNOB 1: GLUE FULL");
    shot("18j_master");
    sv_knob(&ui, SV_K1, -1);
    press(SV_B_GLO);
    CHECK(ui.page == SV_PG_MAIN, "GLO on MASTER: back HOME");
    {   /* (Overfall FM) STYLE MIX gone: GLO held is GLO */
        int pg = ui.page;
        sv_button(&ui, SV_B_GLO, true);
        run_ms(800);
        CHECK(ui.page == pg, "GLO held: no STYLE MIX");
        sv_button(&ui, SV_B_GLO, false);
        CHECK(ui.page == SV_PG_MIXER && ui.mixmute != 6, "let go: GLO's MIXER, as a tap");
        while (ui.page != SV_PG_MAIN) press(SV_B_GLO);
    }
    {   /* (0.8.38) PLAY: a tap stops; held, FADE: the mix down over a bar, then stopped, the level back for the keys */
        if (!g.playing) press(SV_B_PLAY);
        CHECK(g.playing, "PLAY: playing");
        sv_button(&ui, SV_B_PLAY, true);
        run_ms(100);
        sv_button(&ui, SV_B_PLAY, false);
        CHECK(!g.playing && g.paused && !g.fade_on && g.fade_gain == 1.0f, "PLAY tapped: paused at once, no fade");
        {
            int bar = g.bar, tick = g.tick;
            press(SV_B_PLAY);
            CHECK(g.playing && !g.paused && (g.bar > bar || (g.bar == bar && g.tick >= tick)),
                  "PLAY again: on from where it paused (bar %d tick %d -> bar %d tick %d)", bar, tick, g.bar, g.tick);
            sv_button(&ui, SV_B_PLAY, true);
            run_ms(100);
            sv_button(&ui, SV_B_PLAY, false);
            sv_button(&ui, SV_B_PLAY, true);
            run_ms(600);
            sv_button(&ui, SV_B_PLAY, false);
            CHECK(!g.playing && !g.paused && g.bar == 0 && g.tick == -1 && strstr(ui.msg, "FROM THE 1"),
                  "paused, PLAY held: stopped, from the 1 (%s)", ui.msg);
        }
        press(SV_B_PLAY);
        sv_button(&ui, SV_B_PLAY, true);
        run_ms(600);
        CHECK(g.fade_on && g.playing && strstr(ui.msg, "FADING"), "PLAY held half a second: FADING OUT (%s)", ui.msg);
        sv_button(&ui, SV_B_PLAY, false);
        CHECK(g.playing, "let go: the fade goes on");
        run_ms(500);
        CHECK(g.fade_gain < 0.9f && g.fade_gain > 0.0f, "the level on its way down (%d %%)", (int)(g.fade_gain * 100.0f));
        shot("21_fade");
        run_ms(2500);
        CHECK(!g.playing && !g.fade_on, "a bar on: stopped");
        run_ms(2500);
        CHECK(g.fade_gain == 1.0f, "stopped a while: the level back (for the keys)");
        press(SV_B_PLAY);
        CHECK(g.playing && g.fade_gain == 1.0f, "PLAY again: playing at the full level");
    }
    g.s.dvol = 80;
    /* SETS */
    ui.sets[0] = (sv_set_info){1, 126, 9, SA_SC_MINOR, SA_KIT_TECH, 3, {0, 1, (uint8_t)(SAS_NSOUNDS - 1)}, 0};
    ui.sets[1] = (sv_set_info){0, 0, 0, 0, 0, 0, {0, 0, 0}, 1};
    ui.sets[SV_LAST] = (sv_set_info){1, 128, 5, SA_SC_MINOR, SA_KIT_HOUSE, 2, {2, 4, 0}, 0};
    {   /* UNDO (SCL held): the groove before the last gesture; again: forward */
        sa_settings was, now, u2;
        sv_tick(&ui, 2000);
        press(SV_B_HOME);
        sv_tick(&ui, 2000);
        ui.changed = false;
        was = g.s;
        sv_knob(&ui, SV_K_SELECT, 3);
        sv_tick(&ui, 100);
        sv_knob(&ui, SV_K_SELECT, 4);
        ui.changed = false;
        now = g.s;
        int pg = ui.page;
        sv_button(&ui, SV_B_SCL, true);
        sv_tick(&ui, 1100);
        sv_button(&ui, SV_B_SCL, false);
        CHECK(ui.req_act == SV_SA_UNDO && ui.page == pg, "SCL held: UNDO, no page opened");
        ui.req_act = -1;
        CHECK(sv_un_take(&ui, &u2) && u2.bpm == was.bpm && now.bpm == was.bpm + 7, "UNDO: both turns back (%d, %d)", u2.bpm, was.bpm);
        g.s = u2;
        CHECK(sv_un_take(&ui, &u2) && u2.bpm == now.bpm, "UNDO again: forward (%d)", u2.bpm);
        g.s = was;
        sv_button(&ui, SV_B_SAVE, true);
        sv_tick(&ui, 1100);
        sv_button(&ui, SV_B_SAVE, false);
        CHECK(ui.page == pg, "SAVE held: CATCH, no page opened");
    }
    /* (Overfall FM) SAVE: the band into the pattern picked (1 at first), from any page */
    press(SV_B_SAVE);
    CHECK(ui.page == SV_PG_MENU && ui.menu4 && !ui.ss_start && ui.ss_act == 1 && sv_page_button(&ui) == SV_B_SAVE,
          "SAVE: SESSIONS (SAVE)");
    press(SV_B_SAVE);
    CHECK(ui.page == SV_PG_SETS && ui.set_act == SV_SA_STORE && ui.set_slot == 0, "SAVE again: PATTERNS on STORE, 1");
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_STORE && ui.req_slot == 0, "SEQ: the groove into pattern 1");
    ui.req_act = -1;
    press(SV_B_SAVE);
    CHECK(ui.page == SV_PG_MENU && ui.menu4, "SAVE a third time: SESSIONS");
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MAIN, "HOME: back HOME");
    for (int k = 0; k < 6 && ui.page != SV_PG_SETS; ++k) press(SV_B_GLO);
    CHECK(ui.page == SV_PG_SETS && sv_page_button(&ui) == SV_B_SAVE, "GLO to PATTERNS");
    sv_knob(&ui, SV_K2, SV_SA_LOAD - ui.set_act);   /* (SAVE's left it on STORE) */
    shot("19_patterns");
    all_palettes("sets");
    sv_knob(&ui, SV_K1, 4);
    press(SV_B_SEQ);
    CHECK(ui.req_act == -1 && ui.msg_ms > 0, "SEQ on an empty pattern: nothing asked");
    sv_knob(&ui, SV_K_PRESETS, -4);
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_LOAD && ui.req_slot == 0, "SEQ: pattern 1 asked, from the next bar");
    ui.req_act = -1;
    sv_knob(&ui, SV_K3, 1);
    CHECK(ui.req_act == SV_SA_TEMPO && ui.req_slot == 0, "TEMPO: pattern 1's own asked");
    ui.req_act = -1;
    sv_knob(&ui, SV_K1, 9);
    press(SV_B_SAVE);
    press(SV_B_SAVE);
    CHECK(ui.page == SV_PG_SETS && ui.set_act == SV_SA_STORE && ui.set_slot == 0 && ui.req_act == -1,
          "LAST picked: SAVE's PATTERNS on pattern 1, never LAST");
    /* (Overfall FM) NEW SONG: PATTERNS' ACTION SONG, SEQ: STYLE KEY TEMPO METER, SEQ writes it (STEP BY STEP) */
    sv_knob(&ui, SV_K2, SV_SA_SONGW - ui.set_act);
    CHECK(SV_SA_ACTS == 5, "(Overfall FM) PATTERNS' ACTIONS: LOAD SAVE CLEAR SONG COMPOSE (NEW gone)");
    press(SV_B_REC);
    CHECK(ui.page == SV_PG_SETS && ui.req_act == -1, "(Overfall FM) REC on PATTERNS: nothing, SEQ is ENTER");
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_WIZ && !ui.wz_mode, "ACTION SONG, SEQ: NEW SONG, STEP BY STEP");
    CHECK(ui.wz_step == SV_WZ_STYLE, "STEP BY STEP: STYLE first");
    sv_knob(&ui, SV_K1, -60);
    sv_knob(&ui, SV_K1, 12);                       /* (JAZZ) */
    CHECK(ui.wz_style == 12 && ui.wz_bpm >= 116 && ui.wz_bpm <= 124 && !strcmp(sas_of(ui.wz_snd[0])->name, "WARM BASS PLUCKED"),
          "STYLE: JAZZ, its tempo and its sounds (%d %s)", ui.wz_bpm, sas_of(ui.wz_snd[0])->name);
    shot("19a_step_style");
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(ui.wz_step == SV_WZ_TEMPO, "PRESETS: TEMPO");
    int k0 = ui.wz_key;
    sv_knob(&ui, SV_K1, 3);
    sv_knob(&ui, SV_K2, 1);
    sv_knob(&ui, SV_K4, 2);
    CHECK(ui.wz_meter == SA_MT_68 && ui.wz_key == (k0 + 3) % 12 && ui.wz_scale == SAS_STYLE[12].scale + 1, "TEMPO: a key, a scale, 6/8");
    shot("19b_new_song");
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(ui.wz_step == SV_WZ_TRACKS, "PRESETS: TRACKS");
    int b0 = ui.wz_snd[0];
    sv_knob(&ui, SV_K1, 1);
    sv_knob(&ui, SV_K3, 1);
    CHECK(ui.wz_snd[0] != b0 && sas_of(ui.wz_snd[0])->role == SAS_R_BASS && sas_of(ui.wz_snd[2])->role != SAS_R_BASS,
          "TRACKS: another bass, a lead that is no bass");
    shot("19c_step_tracks");
    sv_knob(&ui, SV_K_PRESETS, 1);
    int pr = ui.wz_prog;
    sv_knob(&ui, SV_K1, 1);
    CHECK(ui.wz_step == SV_WZ_CHORDS && ui.wz_prog == (pr + 1) % SA_PROGS, "CHORDS: other chords");
    shot("19d_step_chords");
    sv_knob(&ui, SV_K_PRESETS, 1);
    CHECK(ui.wz_step == SV_WZ_DONE, "DONE");
    shot("19e_step_done");
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_SONG && ui.page == SV_PG_MAIN, "SEQ: the song asked, HOME shows it");
    sv_goto(&ui, SV_PG_SETS);
    ui.req_act = -1;
    sv_knob(&ui, SV_K2, 1);
    press(SV_B_SEQ);
    CHECK(ui.page == SV_PG_WIZ && ui.wz_mode, "ACTION COMPOSE, SEQ: COMPOSE");
    sv_knob(&ui, SV_K_PRESETS, 2);
    CHECK(ui.wz_step == SV_WZ_TRACKS, "COMPOSE: its TRACKS too (TEMPO, then TRACKS)");
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_COMPOSE && ui.page == SV_PG_MAIN, "SEQ: a composed groove asked, HOME");
    ui.req_act = -1;
    for (int k = 0; k < 6 && ui.page != SV_PG_SETS; ++k) press(SV_B_GLO);
    sv_knob(&ui, SV_K2, -9);
    press(SV_B_GLO);
    press(SV_B_GLO);
    press(SV_B_GLO);
    CHECK(ui.page == SV_PG_MAIN, "GLO x3: CHAIN, MASTER, back HOME");
    /* MENU */
    sv_button(&ui, SV_B_HOME, true);
    run_ms(700);
    sv_button(&ui, SV_B_HOME, false);
    CHECK(ui.page == SV_PG_START, "HOME held: the start page first");
    shot("20a_start_held");
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MENU && !ui.menu2, "HOME: MENU");
    ui.cpu = 100;                                  /* (0.8.33: the longest it gets, the peak clear of the percentage) */
    ui.cpu_peak = 999;
    ui.cpu_high = 100;
    ui.shed = 12;
    ui.cpu2_run = 1, ui.cpu1 = 100, ui.cpu1_high = 100;   /* (Overfall FM) both cores, at their longest */
    shot("20z_menu_full");
    ui.cpu2_run = 0, ui.cpu1 = ui.cpu1_high = 0;
    ui.cpu = 42;
    ui.cpu_peak = 67;
    ui.cpu_high = 58;
    ui.shed = 0;
    shot("20_menu");
    {   /* every one of Overfall's looks, its name on MENU's COLOR card */
        uint8_t keep = g.s.palette;
        for (uint32_t i = 0; i < NPALETTES; ++i) {
            char nm[32];
            g.s.palette = (uint8_t)i;
            snprintf(nm, sizeof nm, "look_%s", UI_PALETTES[i].name);
            lint_where = nm;
            sv_draw_all(&ui);
        }
        g.s.palette = keep;
        sv_draw_all(&ui);
    }
    {   /* (1.0.2) MENU's KNOB 4: CLOCK, INT (Overfall FM's, sent out) or EXT (MIDI in's) */
        CHECK(!ui.clock_ext, "CLOCK: INT out of the box");
        sv_knob(&ui, SV_K4, 1);
        CHECK(ui.clock_ext && strstr(ui.msg, "FOLLOWS"), "CLOCK EXT: follows MIDI in");
        shot("20c_menu_clock_ext");
        sv_knob(&ui, SV_K4, -1);
        CHECK(!ui.clock_ext, "CLOCK INT again");
    }
    /* (0.8.37) SNAP, MENU's KNOB 3: the keys to the scale, OFF by default (an off note is the player's to play) */
    CHECK(!g.snap, "SNAP: OFF by default");
    sv_knob(&ui, SV_K3, 1);
    CHECK(g.snap && strstr(ui.msg, "SNAP"), "KNOB 3 right: SNAP ON (%s)", ui.msg);
    shot("20s_menu_snap");
    sv_knob(&ui, SV_K3, -1);
    CHECK(!g.snap, "KNOB 3 left: SNAP OFF, the keys as pressed");
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MENU && ui.menu2 && ui.midi_ch[0] == 1 && ui.midi_ch[3] == 10, "MENU, HOME: MIDI OUT, LEAD on 1, DRUMS on 10");
    CHECK(ui.midi_ch[SA_PART_ARP] == 4 && ui.midi_ch[SA_PART_SFX] == 5, "ARP on 4, SFX on 5");
    {   /* (0.9) PROG, on the row under the tracks */
        sv_program_track(&ui, 0);
        CHECK(ui.page == SV_PG_MENU, "PROG TRACK in MENU: nothing");
        sv_knob(&ui, SV_K_PRESETS, 9);
        CHECK(ui.midi_pick == SA_TRACKS && !ui.prog_tk, "MIDI: past the tracks, KEYBOARD: PROG INSTR");
        uint8_t o0 = ui.midi_ch[SA_PART_SFX], i0 = ui.midi_in[SA_PART_SFX];
        sv_knob(&ui, SV_K2, 1);
        sv_knob(&ui, SV_K1, 1);
        CHECK(ui.prog_tk == 1 && ui.midi_ch[SA_PART_SFX] == o0 && ui.midi_in[SA_PART_SFX] == i0, "PROG TRACK, SFX's channels as they were");
        ui.msg_ms = 0;
        ui.force = true;
        shot("20t_menu_keyboard");
        static sa_ui was;
        was = ui;
        ui.page = SV_PG_MAIN;
        ui.menu2 = false;
        ui.hsel = 0;
        sv_program_track(&ui, 1);
        CHECK(ui.page == SV_PG_MAIN && ui.hsel == 2, "PROG TRACK 2 on HOME: its row (%d)", ui.hsel);
        sv_program_track(&ui, 100);
        CHECK(ui.hsel == 2, "past the last track: nothing (%d)", ui.hsel);
        ui = was;
        sv_knob(&ui, SV_K1, -1);
        CHECK(!ui.prog_tk, "PROG INSTR again");
    }
    sv_knob(&ui, SV_K_PRESETS, -9);
    sv_knob(&ui, SV_K_PRESETS, 1);                 /* (DRUMS BASS CHORDS LEAD ARP SFX: BASS) */
    CHECK(ui.page == SV_PG_MENU && ui.menu2 && ui.midi_pick == SA_TK_BASS, "MIDI OUT: PRESETS picks BASS");
    sv_knob(&ui, SV_K1, -3);
    CHECK(ui.midi_ch[2] == 0, "KNOB 1: BASS OFF");
    sv_knob(&ui, SV_K_PRESETS, 1);
    sv_knob(&ui, SV_K1, -2);
    CHECK(ui.midi_ch[1] == 0, "CHORDS OFF");
    sv_knob(&ui, SV_K1, 5);
    CHECK(ui.midi_ch[1] == 5, "CHORD on 5");
    sv_knob(&ui, SV_K2, 5);
    CHECK(ui.midi_ch[1] == 5 && ui.midi_ch[2] == 0 && ui.midi_in[1] == 5, "KNOB 2: CHORDS IN on 5, OUT as it was");
    sv_knob(&ui, SV_K_PRESETS, -1);
    for (int k = 0; k < 5; ++k) sv_knob(&ui, SV_K2, 1);
    CHECK(ui.midi_in[2] == 6 && ui.midi_in[1] == 5, "BASS IN: past 5, which CHORDS has (%d)", ui.midi_in[2]);
    CHECK(sv_midi_fixed(&ui, 4) == SA_L_CHORD && sv_midi_fixed(&ui, 5) == SA_L_BASS && sv_midi_fixed(&ui, 0) == -1, "the channels' tracks");
    shot("20b_midi");
    press(SV_B_HOME);
    {   /* (0.9) REC */
        sv_card rc[4];
        CHECK(ui.page == SV_PG_MENU && ui.menu_rec && !ui.menu3, "HOME again: REC");
        CHECK(!g.rec_q && !g.rec_cnt && !g.rec_stop && !g.rec_add, "REC: as it always was");
        shot("20r_rec");
        sv_knob(&ui, SV_K1, 1); sv_knob(&ui, SV_K2, -1); sv_knob(&ui, SV_K3, 2); sv_knob(&ui, SV_K4, 1);
        CHECK(g.rec_q == 1 && g.rec_cnt == 1 && g.rec_stop == 2 && g.rec_add == 1, "REC: 1/8, no count, 2 bars, ADD");
        sv_cards_of(&ui, rc);
        CHECK(!rc[0].off && !rc[1].off && !rc[2].off && !rc[3].off, "REC: four knobs");
        shot("20r_rec_add");
        int mp = ui.midi_pick;
        sv_knob(&ui, SV_K_PRESETS, 1);
        CHECK(ui.midi_pick == mp, "REC: PRESETS not MIDI's");
        g.rec_q = g.rec_cnt = g.rec_stop = g.rec_add = 0;
        if (ui.page != SV_PG_MENU) { ui.page = SV_PG_MENU; ui.menu2 = ui.menu_rec = true; }
    }
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MENU && ui.menu3, "HOME again: SYSTEM");

    ui.cpu2 = 0, ui.cpu2_run = 0;
    sv_knob(&ui, SV_K1, 1);
    CHECK(ui.cpu2 == 1, "CORE 1 ON (from the next power-on)");
    shot("20c_system");
    sv_knob(&ui, SV_K1, -1);
    CHECK(ui.cpu2 == 0, "CORE 1 OFF");
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MENU && ui.menu5, "HOME again: DIAG");
    ui.loadm = 0;
    sv_knob(&ui, SV_K1, 1);
    CHECK(ui.loadm == 1, "DIAG ON");
    static uint8_t ld[SV_LD_N];
    for (int i = 0; i < SV_LD_N; ++i) ld[i] = (uint8_t)(55 + (i * 37 % 40) + (i % 50 == 7 ? 70 : 0));
    ui.ld = ld, ui.ld_w = 0;
    ui.cpu = 64, ui.cpu_high = 81, ui.peak = 92, ui.miss = 3, ui.pk_seq = 12, ui.pk_ev = 31, ui.wk_peak = 138, ui.wk_seq = 14, ui.wk_ev = 47;
    shot("20d_diag");
    sv_knob(&ui, SV_K1, -1);
    CHECK(ui.loadm == 0, "DIAG OFF");
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MENU && ui.menu6, "HOME again: CREDITS");
    sv_tick(&ui, 2000);
    shot("20e_credits");
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MAIN, "HOME again: back HOME (SESSIONS: SAVE's)");
    press(SV_B_SAVE);
    CHECK(ui.page == SV_PG_MENU && ui.menu4, "SAVE: SESSIONS");
    sv_knob(&ui, SV_K2, -1);
    CHECK(ui.ss_act == 1 && ui.ss_slot >= 0, "MENU's SESSIONS: SAVE only (LOAD is the start page's), KNOB 2 nothing");
    press(SV_B_SEQ);
    CHECK(ui.req_act == SV_SA_SSAVE && ui.req_slot == ui.ss_slot, "SEQ: SAVE the session picked (the glue does it)");
    ui.req_act = -1;
    sv_knob(&ui, SV_K2, -1);
    press(SV_B_HOME);
    CHECK(ui.page == SV_PG_MAIN, "HOME: back HOME");
    {   /* (Overfall FM) the start page (where it boots): the keys quiet */
        int was = ui.page, n0 = notes_on;
        bool pl = g.playing;
        if (pl) press(SV_B_PLAY);
        n0 = notes_on;
        ui.page = SV_PG_START;
        sv_key(&ui, 60, true);
        sv_key(&ui, 60, false);
        CHECK(notes_on == n0, "START: a key plays nothing (%d)", notes_on - n0);
        ui.page = SV_PG_MIXER;                     /* (the MIXER: the keys play LEAD, as ever) */
        sv_key(&ui, 60, true);
        sv_key(&ui, 60, false);
        CHECK(notes_on > n0, "MIXER: a key plays");
        ui.page = was;
        ui.force = true;
        if (pl) press(SV_B_PLAY);
    }
    {   /* (Overfall FM, as Overfall's) a track's ROLE the user's: four ARP tracks, a BASS on a side slot */
        sa_settings keep = g.s;
        for (int t = 1; t < SA_TRACKS; ++t) sa_track_remove(&g, t);
        int arps = 0;
        for (int k = 0; k < 4; ++k) {
            open_track(SV_V_DRUMS);
            press(SV_B_ENV);
            sv_knob(&ui, SV_K1, SA_RO_ARP - ui.tk_pick);
            press(SV_B_SEQ);
        }
        for (int t = 1; t < SA_TRACKS; ++t)
            if (sa_track_in(&g, t) && sa_role(&g.s, sv_view_part(SV_TK_VIEW[t])) == SA_RO_ARP) {
                const sa_code *c = &g.s.code[sa_track_layer(t)];
                arps += c->amode != SA_AR_OFF && sas_fits_r(c->part, SA_RO_ARP, c->sound) && !strcmp(sv_vname(&ui, SV_TK_VIEW[t]), "ARP");
            }
        CHECK(arps == 4, "four ARP tracks: each arpeggiated, an ARP sound, named ARP (%d)", arps);
        shot("21b_four_arps");
        press(SV_B_ENV);
        sv_knob(&ui, SV_K1, SA_RO_BASS - ui.tk_pick);
        press(SV_B_SEQ);
        {
            const sa_code *c = &g.s.code[SA_L_SFX];
            CHECK(sa_track_in(&g, SA_TK_SFX) && sa_role(&g.s, SA_PART_SFX) == SA_RO_BASS && sas_of(c->sound)->engine == SAS_OF &&
                  sas_of(c->sound)->role == SAS_R_BASS, "a BASS on the last slot (SFX's): an Overfall bass (%s)",
                  sas_of(c->sound)->name);
        }
        press(SV_B_ENV);
        CHECK(!sv_add_on(&ui), "every slot full: ENV says so, no ADD TRACK");
        {   /* (Overfall FM) a track written anew (GENERATE, EVOLVE) keeps the user's settings: an ARP's GATE stays */
            sa_code *a = &g.s.code[SA_L_ARP];
            if (a->pat != SA_PAT_OFF && a->type == SA_T_SYNTH) {
                a->agate = 95;
                a->arate = SA_RATE_8;
                sa_compose(&g, SA_L_ARP, 4242u);
                CHECK(g.ed[SA_L_ARP].agate == 95 && g.ed[SA_L_ARP].arate == SA_RATE_8, "GENERATE on ARP: its GATE and RATE kept (%d)",
                      g.ed[SA_L_ARP].agate);
                memcpy(&g.ed[SA_L_ARP], a, sizeof *a);
            }
        }
        if (g.playing) {                           /* (Overfall FM) EVOLVE's next turn written ahead, in on its bar */
            uint8_t ev = g.s.evolve;
            g.s.evolve = 1;
            sa_evolve_prep(&g);
            int l0 = -1;
            for (int l = 0; l < SA_LAYERS && l0 < 0; ++l) if ((g.evo_mask >> l) & 1u) l0 = l;
            sa_code want = l0 >= 0 ? g.evo[l0] : g.s.code[0];
            int32_t b = g.evo_bar;
            bool ok = g.evo_ok && l0 >= 0;
            for (int k = 0; k < 8 && g.bar < b; ++k) bars(1);
            CHECK(ok && g.bar >= b && !memcmp(g.s.code[l0].sn, want.sn, sizeof want.sn) && g.s.code[l0].hits == want.hits,
                  "EVOLVE written ahead (layer %d, for bar %d), in on its bar as written", l0, (int)b);
            g.s.evolve = ev;
        }
        ui.loadm = 1;                              /* (MENU > SYSTEM > LOAD: each track's load, not its level) */
        for (int k = 0; k < 6; ++k) ui.part_load[k] = (uint8_t)(k * 9);
        ui.force = true;
        shot("21c_load");
        ui.loadm = 0;
        g.s = keep;                                /* (as it was, for what follows) */
        memcpy(g.ed, g.s.code, sizeof g.ed);
        bars(1);
    }
    {   /* (Overfall FM) the tracks: ENV opens the GROOVE's ADD TRACK and adds there, FX held then FX deletes; ARP and
         * SFX on their own parts; a LEAD never an FX sound */
        sa_track_remove(&g, SA_TK_ARP);
        sa_track_remove(&g, SA_TK_SFX);
        int nr0 = sv_nrows(&ui);
        open_track(SV_V_BASS);
        press(SV_B_ENV);
        CHECK(sv_add_on(&ui) && ui.hsel == 0, "ENV from a track: the GROOVE's ADD TRACK");
        CHECK(ui.tk_pick == SA_RO_BASS, "ADD TRACK (Overfall's ROLEs): DRUMS in, the first that goes in, BASS (%d)", ui.tk_pick);
        for (int k = 0; k < SV_ADDS && ui.tk_pick != SA_RO_SFX; ++k) sv_knob(&ui, SV_K_PRESETS, 1);   /* (a row a step: the
                                                    * ones that cannot go in passed) */
        CHECK(ui.tk_pick == SA_RO_SFX, "PRESETS: down to SFX");
        sv_knob(&ui, SV_K1, -1);
        CHECK(ui.tk_pick == SA_RO_ARP, "KNOB 1: back to ARP");
        shot("21_add_track");
        press(SV_B_SEQ);
        CHECK(sa_track_in(&g, SA_TK_ARP) && sv_nrows(&ui) == nr0 + 1, "SEQ (enter): ARP in, a row more");
        CHECK(!g.fill_on, "ENV tapped: no fill");
        CHECK(ui.home2 == 0 && sv_hview(&ui) == SV_V_ARP, "back HOME, the new track picked");
        CHECK(sas_fits(SA_PART_ARP, g.s.code[SA_L_ARP].sound), "ARP: a sound it takes (%s)", sas_of(g.s.code[SA_L_ARP].sound)->name);
        press(SV_B_ENV);
        CHECK(sv_add_on(&ui), "ENV again: ADD TRACK");
        sv_knob(&ui, SV_K1, 1);
        CHECK(ui.tk_pick == SA_RO_SFX, "KNOB 1: SFX");
        press(SV_B_ENV);
        CHECK(!sv_add_on(&ui) && !sa_track_in(&g, SA_TK_SFX), "ENV on ADD TRACK: closed, nothing added");
        press(SV_B_ENV);
        sv_knob(&ui, SV_K1, SA_RO_SFX - ui.tk_pick);
        press(SV_B_SEQ);
        CHECK(sa_track_in(&g, SA_TK_SFX), "SEQ: SFX in");
        CHECK(sas_of(g.s.code[SA_L_SFX].sound)->role == SAS_R_FX, "SFX: an FX sound (%s)", sas_of(g.s.code[SA_L_SFX].sound)->name);
        {   /* (Overfall FM) one CHORDS track, as one ARP: a second not let in */
            bool ch = false;
            for (int t = 0; t < SA_TRACKS; ++t)
                if (t != SA_TK_DRUMS && sa_track_in(&g, t) && sa_role(&g.s, SV_TK_PART[t]) == SA_RO_CHORDS) ch = true;
            if (ch) {
                CHECK(sv_add_slot(&ui, SA_RO_CHORDS) < 0 && sv_chords_in(&ui, SA_RO_CHORDS), "a CHORDS track in: no second");
                CHECK(!sv_chords_in(&ui, SA_RO_PAD), "...PAD still");
            }
        }
        {   /* SFX: no physical model (heavy, held for bars) on it, by INSTR either */
            int nfx = 0;
            for (int i = 0; i < SAS_NSOUNDS; ++i) {
                bool phys = sas_of(i)->engine == SAS_OF && SAS_OF_PHYS[sas_of(i)->ofs];
                CHECK(!(phys && sas_fits(SA_PART_SFX, i)), "SFX never PHYS (%s)", sas_of(i)->name);
                nfx += sas_fits(SA_PART_SFX, i);
            }
            CHECK(nfx >= 2, "SFX: sounds left to pick (%d)", nfx);
        }
        press(SV_B_ENV);
        CHECK(!sv_add_on(&ui), "every track in: ENV says so, no page");
        shot("21b_home_six");
        if (!g.playing) press(SV_B_PLAY);
        int a0 = part_on[SA_PART_ARP];
        bars(2);
        CHECK(part_on[SA_PART_ARP] > a0, "ARP plays on part 4 (%d)", part_on[SA_PART_ARP] - a0);
        open_track(SV_V_ARP);
        CHECK(ui.page == SV_PG_LAYER && ui.view == SV_V_ARP && ui.layer == SA_L_ARP, "FX opens ARP");
        shot("21c_arp");
        sv_knob(&ui, SV_K_PRESETS, 1);
        CHECK(ui.view == SV_V_SFX && ui.layer == SA_L_SFX, "PRESETS: SFX next");
        open_track(SV_V_LEAD);
        int fx = -1;
        for (int i = 0; i < SAS_NSOUNDS && fx < 0; ++i) if (sas_of(i)->role == SAS_R_FX) fx = i;
        g.s.code[SA_L_LEAD].sound = g.ed[SA_L_LEAD].sound = (uint16_t)fx;   /* (an FX sound left on LEAD, as before) */
        sv_track_knob(&ui, SA_L_LEAD, 0, 1);
        CHECK(sas_fits(0, g.s.code[SA_L_LEAD].sound), "LEAD's INSTR: out of the FX, into its own (%s)",
              sas_of(g.s.code[SA_L_LEAD].sound)->name);
        for (int k = 0; k < 20; ++k) {
            sv_track_knob(&ui, SA_L_LEAD, 0, 7);
            CHECK(sas_of(g.s.code[SA_L_LEAD].sound)->role != SAS_R_FX, "LEAD's INSTR never an FX sound");
        }
        sa_settings z = g.s;
        z.code[SA_L_LEAD].sound = (uint16_t)fx;
        z.code[SA_L_SFX].pat = SA_PAT_OFF;
        sas_fix(&z);
        CHECK(sas_of(z.code[SA_L_LEAD].sound)->role != SAS_R_FX && z.code[SA_L_SFX].sound == fx, "sas_fix: an FX sound to SFX");
        press(SV_B_GLO);
        CHECK(ui.page == SV_PG_MIXER && ui.mixmute == 0, "GLO: the MIXER");
        sv_knob(&ui, SV_K_PRESETS, 9);
        CHECK(ui.mix_off == SA_TK_SFX || !sa_track_in(&g, SA_TK_SFX), "PRESETS: the last track, SFX (%d)", ui.mix_off);
        shot("21d_mixer");
        sv_knob(&ui, SV_K4, 1);
        CHECK(g.s.live[SA_L_SFX].mute || !sa_track_in(&g, SA_TK_SFX), "MUTE: KNOB 4 mutes SFX");
        sv_knob(&ui, SV_K4, -1);
        press(SV_B_HOME);
        if (ui.page != SV_PG_MAIN) press(SV_B_HOME);
        if (ui.home2 == 3) press(SV_B_HOME);
        CHECK(ui.page == SV_PG_MAIN && ui.home2 != 3, "back HOME");
        {   /* FX held alone deletes nothing; armed, two seconds later neither */
            sv_knob(&ui, SV_K_PRESETS, -9);
            sv_knob(&ui, SV_K_PRESETS, 1);
            int v = sv_hview(&ui);
            sv_button(&ui, SV_B_FX, true);
            run_ms(700);
            sv_button(&ui, SV_B_FX, false);
            CHECK(sa_track_in(&g, sv_track_of_view(v)) && ui.del_arm, "FX held: armed, %s still in", SV_VIEW_NAME[v]);
            run_ms(2100);
            press(SV_B_SEQ);
            CHECK(sa_track_in(&g, sv_track_of_view(v)), "SEQ two seconds later: nothing deleted");
        }
        for (int t = 0; t < SA_TRACKS; ++t) {    /* FX held, then FX: deleted */
            sv_knob(&ui, SV_K_PRESETS, -9);
            sv_knob(&ui, SV_K_PRESETS, 1);
            int v = sv_hview(&ui);
            sv_button(&ui, SV_B_FX, true);
            run_ms(700);
            sv_button(&ui, SV_B_FX, false);
            press(SV_B_SEQ);
            CHECK(ui.page == SV_PG_MAIN && !sa_track_in(&g, sv_track_of_view(v)), "FX held, SEQ: %s deleted", SV_VIEW_NAME[v]);
        }
        CHECK(sv_nrows(&ui) == 1 && !sa_tracks_of(&g.s), "every track out: the GROOVE alone (%d rows)", sv_nrows(&ui));
        shot("21e_empty");
        int n0 = notes_on, p0[SA_PARTS];
        memcpy(p0, part_on, sizeof p0);
        bars(1);
        CHECK(notes_on == n0, "no tracks: silent (%d: %d %d %d %d %d %d)", notes_on - n0, part_on[0] - p0[0], part_on[1] - p0[1],
              part_on[2] - p0[2], part_on[3] - p0[3], part_on[4] - p0[4], part_on[5] - p0[5]);
    }
    press(SV_B_PLAY);
    CHECK(!g.playing, "PLAY stops");
    {   /* (Overfall FM) a groove loaded from noise: put right (every field in range), once is enough (a second pass changes
         * nothing), and it plays */
        static sa_settings z, z2;
        uint32_t x = 0x1234567u;
        for (int t = 0; t < 200; ++t) {
            uint8_t *b = (uint8_t *)&z;
            for (size_t i = 0; i < sizeof z; ++i) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; b[i] = (uint8_t)x; }
            sas_fix(&z);
            z2 = z;
            sas_fix(&z2);
            if (memcmp(&z, &z2, sizeof z)) {
                for (size_t i = 0; i < sizeof z; ++i)
                    if (((uint8_t *)&z)[i] != ((uint8_t *)&z2)[i]) printf("DIFF at %zu: %d -> %d\n", i, ((uint8_t *)&z)[i], ((uint8_t *)&z2)[i]);
                CHECK(0, "noise %d: a second fix changes it", t); break; }
            bool ok = z.bpm >= 60 && z.bpm <= 200 && z.harm.key < 12 && z.style < SAS_NSTYLES && z.kit < SA_KITS;
            for (int l = 0; l < SA_LAYERS; ++l) {
                const sa_code *c = &z.code[l];
                ok = ok && c->type <= SA_T_SYNTH && (c->type != SA_T_SYNTH || (c->sound < SAS_NSOUNDS && sa_syn_layer(l)));
                ok = ok && (c->type != SA_T_DRUM || c->sound < SA_DVS) && z.live[l].level <= 100;
                for (int i = 0; i < 16; ++i) ok = ok && c->sl[i] >= 1 && c->sl[i] <= 16;
            }
            if (!ok) { CHECK(0, "noise %d: a field out of range", t); break; }
        }
        static sa_groove gz;
        sa_init(&gz, 44100);
        gz.s = z;
        sa_play(&gz, true);
        for (int i = 0; i < 44100 * 4 / 32; ++i) sa_process(&gz, 32);
        CHECK(gz.playing, "a groove from noise, put right, plays");
    }

    CHECK(g.nheld == 0, "nothing left sounding");
    {   /* (Overfall FM) a synth track selected: the notes that fit the chord half lit (TRANSPOSE counted); DRUMS: none */
        sv_view(&ui, SV_V_BASS);
        int p = g.s.code[SA_L_BASS].part;
        int8_t tr0 = g.s.trans[p];
        g.s.trans[p] = 0;
        uint32_t m = sv_play_dim(&ui), want = 0;
        for (int k = 0; k < 27; ++k)
            for (int t = 0; t < 3; ++t) if ((SV_KEY_LO + k) % 12 == g.chord_pc[t]) want |= 1u << k;
        CHECK(m && m == want, "BASS open: the chord's notes half lit (%07x %07x)", (unsigned)m, (unsigned)want);
        g.s.trans[p] = 2;
        uint32_t w2 = 0;
        for (int k = 0; k < 27; ++k)
            for (int t = 0; t < 3; ++t) if ((SV_KEY_LO + k + 2) % 12 == g.chord_pc[t]) w2 |= 1u << k;
        CHECK(sv_play_dim(&ui) == w2, "TRANSPOSE +2: the keys that sound the chord's notes");
        g.s.trans[p] = tr0;
        sv_view(&ui, SV_V_DRUMS);
        CHECK(sv_play_dim(&ui) == 0, "DRUMS open: no chord on the keys");
        sv_view(&ui, SV_V_HOME);
    }
    {   /* (Overfall FM) HOME, DRUMS picked, playing: the keys of the drums that hit light, each key that plays it, the
         * octave no matter; muted: none */
        sv_view(&ui, SV_V_HOME);
        ui.page = SV_PG_MAIN;
        int hs = ui.hsel, oc = ui.oct, pl = g.playing, hadd = sa_track_in(&g, 0);
        if (!hadd) sa_track_add(&g, 0, 7u);
        if (!pl) sa_play(&g, true);
        run_ms(2000);
        for (ui.hsel = 0; ui.hsel < SV_VIEWS && sv_hview(&ui) != SV_V_HOME; ++ui.hsel) ;
        CHECK(sv_hview(&ui) == SV_V_HOME && !sv_htrack(&ui), "HOME: the GROOVE picked");
        uint32_t seen = 0;
        for (int b = 0, bad = 0; b < 500; ++b) {             /* the chord playing, as it changes */
            uint32_t want = 0;
            run_ms(16);
            for (int k = 0; k < 27; ++k) for (int t = 0; t < 3; ++t) if ((SV_KEY_LO + k) % 12 == g.chord_pc[t]) want |= 1u << k;
            if (sv_play_keys(&ui) != want && !bad++) CHECK(0, "GROOVE: the chord on the keys");
            seen |= want;
        }
        CHECK(seen, "GROOVE: a chord");
        g.playing = false;
        CHECK(!sv_play_keys(&ui), "stopped: dark");
        g.playing = true;
        ui.hsel = sv_ord_of(&ui, SV_V_DRUMS);
        CHECK(sv_htrack(&ui) && sv_hview(&ui) == SV_V_DRUMS, "HOME: DRUMS picked");
        uint32_t lit = 0, want = 0, bad = 0;
        for (int k = 0; k < 100 && !(lit && (lit & want) == want && !bad); ++k) {
            run_ms(16);
            uint32_t m = sv_play_keys(&ui);
            uint32_t w = 0;
            for (int i = 0; i < g.nheld; ++i)
                if (g.held[i].part == SA_PART_DRUMS)
                    for (int kk = 0; kk < 27; ++kk) if (sa_dv_gm(sv_key_dv(&g, kk)) == g.held[i].note) w |= 1u << kk;
            bad |= m & ~w;
            lit |= m;
            want = w ? w : want;
        }
        CHECK(lit && !bad, "HOME, DRUMS: the hitting drums' keys light (%07x, wrong %07x)", (unsigned)lit, (unsigned)bad);
        uint32_t k0 = 0;
        for (int kk = 0; kk < 27; ++kk) if (kk % SA_DROWS == 0) k0 |= 1u << kk;
        CHECK((lit & k0) == 0 || (lit & k0) == k0, "a drum: all its keys at once (%07x)", (unsigned)(lit & k0));
        ui.oct = 1;
        uint32_t o1 = 0, ob = 0;
        for (int k = 0; k < 60; ++k) {
            run_ms(16);
            uint32_t m = sv_play_keys(&ui), w = 0;
            for (int i = 0; i < g.nheld; ++i)
                if (g.held[i].part == SA_PART_DRUMS)
                    for (int kk = 0; kk < 27; ++kk) if (sa_dv_gm(sv_key_dv(&g, kk)) == g.held[i].note) w |= 1u << kk;
            o1 |= m;
            ob |= m & ~w;
        }
        CHECK(o1 && !ob, "OCT+: the keys that play the drums still (%07x, wrong %07x)", (unsigned)o1, (unsigned)ob);
        uint8_t dm = g.s.dmute;
        g.s.dmute = 1;
        uint32_t mm = 0;
        for (int k = 0; k < 30; ++k) { run_ms(16); mm |= sv_play_keys(&ui); }
        CHECK(mm == 0, "DRUMS muted: no keys lit");
        g.s.dmute = dm;
        ui.hsel = hs; ui.oct = oc;
        if (!pl) sa_play(&g, false);
        if (!hadd) sa_track_remove(&g, 0);
        sv_view(&ui, SV_V_HOME);
    }
    {   /* (Overfall FM) COMPOSE A GROOVE, as the glue does it (sa_fw.c SV_SA_COMPOSE): every track it has plays notes */
        static sa_settings base;
        static sa_groove gc;
        for (int st = 0; st < 6; ++st) {
            uint32_t seed = 12345u + (uint32_t)st * 77u;
            sas_style_apply(&base, st, seed, &(sa_pool){0}, sa_tracks_pick(seed));
            sas_fix(&base);
            sa_compose_settings(&base, seed, sa_tracks_of(&base));
            base.arc = 2, base.evolve = 1;
            sa_init(&gc, 44100.0f);
            sa_set_sound(&gc, sound, 0);
            sa_set_arm(&gc, &base);
            sa_play(&gc, true);
            int p0[SA_PARTS];
            memcpy(p0, part_on, sizeof p0);
            for (int b = 0; b < 12; ++b) for (int n = (int)(44100.0f * 60.0f / gc.s.bpm * 4.0f); n > 0; n -= 128) sa_process(&gc, 128);
            uint8_t tk = sa_tracks_of(&gc.s);
            int silent = 0;
            for (int t = 0; t < SA_TRACKS; ++t)
                if ((tk >> t) & 1u) silent += part_on[SV_TK_PART[t]] == p0[SV_TK_PART[t]];
            CHECK(tk && !silent, "COMPOSE A GROOVE, style %d: every track it has plays (tracks %02x, %d silent)", st, tk, silent);
        }
    }
    CHECK(lint_findings == 0, "the layout lint: %d findings", lint_findings);
    printf("sa_ui: %d checks, %d failed, %d frames, %d notes on (parts %d %d %d, drums %d)\n", checks, fails,
           frames_written, notes_on, part_on[0], part_on[1], part_on[2], part_on[3]);
    return fails ? 1 : 0;
}
