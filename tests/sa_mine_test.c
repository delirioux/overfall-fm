/* Overfall FM's MINE (sa_ui.c sv_mine_*, sa_fw.c sa_mine_*) in the emulator, its flash and all: a sound made in SOUND EDIT
 * is saved, there after a restart, and plays on another track as it did on the first */
#include "../web/emu/sa_web.c"
#include <math.h>
#include <stdio.h>
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
#define U (&sa_u)
static void run(int halves) { for (int i = 0; i < halves; ++i) web_render(HALF_FRAMES); }
static void press(int b) { sv_button(U, b, true); sv_button(U, b, false); run(4); }
static void boot(bool fresh)
{
    if (fresh) web_nor_erase();
    web_boot();
    run(400);
    U->started = true;
    sa_play(&sa_g, false);
    memset(&sv_mine_box, 0x5A, sizeof sv_mine_box);          /* (web_boot starts it once: here what a restart does, the
                                                              * memory's bytes anything, then the flash read) */
    memset(U->mine_at, 0, sizeof U->mine_at);
    U->mine_dirty = 0;
    sa_mine_load();
}
static int page_to(int pg) { for (int k = 0; k < SV_MAXPAGES && sv_page_now(U) != pg; ++k) press(SV_B_FX); return sv_page_now(U) == pg; }
static void track(int l) { for (int v = 1; v < SV_VIEWS; ++v) { sv_view(U, v); if (U->layer == l && v != SV_V_DRUMS) return; } CHECK(0, "no view for layer %d", l); }
static void kind(int to) { for (int i = 0; i < 40; ++i) sv_knob(U, SV_K2, to); }
static float loud(int l)                                     /* the track alone, a note held on the keys' part: its rms */
{
    double e = 0; int32_t n = 0;
    int p = sa_g.s.code[l].part;
    run(30);
    trk_note_on(&trk[p], 60, 100);
    for (int i = 0; i < 120; ++i) { web_render(HALF_FRAMES); for (int k = 0; k < HALF_FRAMES; ++k, ++n) e += ((double)out_l[k] * out_l[k] + (double)out_r[k] * out_r[k]) / 2; }
    trk_note_off(&trk[p], 60);
    run(200);
    return (float)sqrt(e / n);
}
int main(void)
{
    boot(true);
    web_test_style(3, 42);
    run(20);
    sa_play(&sa_g, false);
    static const int ENG[SV_MINE_NEW] = {0, 1, 3, 2, 4};
    for (int i = SV_MINE; i < SV_MINE + SV_MINE_NEW; ++i)
        CHECK(sv_mine[i].used && sas_of_engine(sv_mine[i].snd) == ENG[i - SV_MINE], "plain %d: its engine", i - SV_MINE);
    /* made on BASS */
    track(SA_L_BASS);
    CHECK(page_to(SVP_HOME), "BASS, SOUND");
    press(SV_B_SEQ);
    CHECK(U->sedit && !U->mine_sv, "SOUND EDIT");
    sv_knob(U, SV_K1, 1);
    sv_knob(U, SV_K1, 1);
    sa_g.s.live[SA_L_BASS].cut = 61;
    press(SV_B_SEQ);
    CHECK(U->mine_sv && sv_page_now(U) == SVP_MINE && U->mine_to == 0, "SEQ: SAVE, the first place");
    printf("suggested: '%s' for %s\n", U->mine_name, sas_of(sa_g.s.code[SA_L_BASS].sound)->name);
    sv_knob(U, SV_K3, 1);
    char first = U->mine_name[0];
    press(SV_B_SEQ);
    CHECK(!U->mine_sv && U->sedit && sv_mine[0].used && sv_mine[0].name[0] == first && sv_mine[0].live[0] == 61, "saved, back in SOUND EDIT");
    CHECK(!strcmp(sv_sname(U, SA_L_BASS), sv_mine[0].name), "BASS shows its name (%s)", sv_sname(U, SA_L_BASS));
    int k = SA_PX_SLOT(sa_g.s.code[SA_L_BASS].part);
    CHECK(!memcmp(sv_mine[0].v, sa_g.s.px[k].v, SA_PX_N), "its edits");
    /* the same again: its place, asked first */
    press(SV_B_SEQ);
    CHECK(U->mine_to == 0 && !strcmp(U->mine_name, sv_mine[0].name), "again: its own place and name");
    sv_mine_t was = sv_mine[0];
    sa_g.s.live[SA_L_BASS].cut = 33;
    press(SV_B_SEQ);
    CHECK(U->mine_ask && !memcmp(&was, &sv_mine[0], sizeof was), "in use: asked, nothing done");
    sv_knob(U, SV_K_PRESETS, 3);
    CHECK(!U->mine_ask && U->mine_to == 3, "another place: not asked any more");
    press(SV_B_SEQ);
    CHECK(sv_mine[3].used && sv_mine[3].live[0] == 33 && !memcmp(&was, &sv_mine[0], sizeof was), "a copy on 4");
    run(700);
    CHECK(!U->mine_dirty, "written once stopped");
    sv_mine_t all[SV_MINE];
    memcpy(all, sv_mine, sizeof all);
    boot(false);
    CHECK(!memcmp(all, sv_mine, sizeof all), "there after a restart");
    /* saved while playing: the band stopped, in the flash at once */
    track(SA_L_BASS);
    page_to(SVP_HOME);
    sa_play(&sa_g, true);
    run(20);
    press(SV_B_SEQ); press(SV_B_SEQ);
    CHECK(U->mine_sv && sa_g.playing, "SAVE, playing");
    sv_knob(U, SV_K_PRESETS, 9 - U->mine_to);
    press(SV_B_SEQ);
    run(2);
    CHECK(!sa_g.playing && !U->mine_dirty && sv_mine[9].used, "saved while playing: stopped, written");
    memcpy(all, sv_mine, sizeof all);
    boot(false);
    CHECK(!memcmp(all, sv_mine, sizeof all), "that one there after a restart");
    memset(&sv_mine[9], 0, sizeof sv_mine[9]);
    memcpy(all, sv_mine, sizeof all);
    /* on LEAD */
    web_test_style(3, 42);
    run(20);
    sa_play(&sa_g, false);
    track(SA_L_LEAD);
    CHECK(page_to(SVP_INSTR), "LEAD, INSTRUMENT");
    kind(-1);
    CHECK(U->ins_kind == 0, "KIND: ANY (%d)", U->ins_kind);
    kind(1);
    CHECK(sv_mine_on(U, SA_L_LEAD), "KIND's last: MINE");
    sv_knob(U, SV_K1, 1);
    CHECK(sa_g.s.code[SA_L_LEAD].sound == all[0].snd && !memcmp(sa_g.s.px[0].v, all[0].v, SA_PX_N) && sa_g.s.live[SA_L_LEAD].cut == 61, "BASS' sound on LEAD");
    run(50);
    sv_knob(U, SV_K1, 1);
    CHECK(sv_mine_of(U, SA_L_LEAD) == 3 && sa_g.s.live[SA_L_LEAD].cut == 33, "the same edits, the one picked: on 4 (%d)", sv_mine_of(U, SA_L_LEAD));
    sa_settings z = sa_g.s;
    sas_fix(&z);
    CHECK(z.code[SA_L_LEAD].sound == all[0].snd, "a groove read again: the sound stays");
    z.code[SA_L_LEAD].pat = SA_PAT_OFF; z.code[SA_L_LEAD].own = 0;
    sas_fix(&z);
    CHECK(z.code[SA_L_LEAD].sound == all[0].snd, ".. by hand too");
    sv_knob(U, SV_K2, -1);
    CHECK(U->ins_kind > 0 && U->ins_kind < SAS_KINDS, "KIND back: the one before (%d)", U->ins_kind);
    kind(1);
    /* a bar with a plain one each, none silent, none far louder (the string dies away: 13 to 14 dB, by the moment) */
    float lo = 1e9f, hi = 0;
    for (int i = 0; i < SV_MINE_NEW; ++i) {
        sv_mine_put(U, SA_L_LEAD, SV_MINE + i);
        float r = loud(SA_L_LEAD);
        printf("%-11s %6.1f dB\n", sv_mine[SV_MINE + i].name, 20 * log10f(r + 1e-9f));
        if (r < lo) lo = r;
        if (r > hi) hi = r;
    }
    CHECK(lo > 0 && 20 * log10f(hi / lo) < 16, "the plain ones: %f to %f", lo, hi);
    sv_mine_put(U, SA_L_LEAD, SV_MINE + 1);
    CHECK(!strcmp(sv_sname(U, SA_L_LEAD), "NEW FM"), "NEW FM by name");
    CHECK(page_to(SVP_HOME), "SOUND");
    press(SV_B_SEQ);
    press(SV_B_SEQ);
    CHECK(U->mine_to == 1 && !strcmp(U->mine_name, "FM 1"), "from a plain one: place 2, FM 1 (%d %s)", U->mine_to + 1, U->mine_name);
    /* DELETE */
    sv_knob(U, SV_K_PRESETS, 2);
    sv_knob(U, SV_K4, 1);
    press(SV_B_SEQ);
    CHECK(sv_mine[3].used, "DELETE asks");
    press(SV_B_SEQ);
    CHECK(!sv_mine[3].used && sv_mine[0].used, "deleted, that one alone");
    sv_view(U, SV_V_HOME);
    CHECK(!U->mine_sv, "HOME: SAVE closed");
    /* the FX sounds: SFX's */
    for (int i = 0; i < SV_MINE + SV_MINE_NEW; ++i) CHECK(!sv_mine_fits(&sa_g.s, SA_L_SFX, i), "%d on SFX", i);
    /* another's bytes in the flash */
    static uint8_t junk[SA_MINE_LEN];
    memset(junk, 0xA5, sizeof junk);
    run(700);                                                /* (the DELETE above written first) */
    CHECK(!U->mine_dirty, "the delete written");
    CHECK(!st_save(OBJ_UPFM6, junk, sizeof junk), "junk in");
    boot(false);
    for (int i = 0; i < SV_MINE; ++i) CHECK(!sv_mine[i].used, "another's bytes: place %d empty", i + 1);
    /* MENU > REC, kept in the preferences */
    sa_g.rec_q = 2; sa_g.rec_cnt = 1; sa_g.rec_stop = 3; sa_g.rec_add = 1;
    uint8_t rb = sa_rec_byte();
    sa_prefs_save();
    memset(&sa_pref, 0, sizeof sa_pref);
    sa_prefs_load();
    CHECK(sa_pref.rec == rb && (rb & 3) == 2 && (rb >> 2 & 3) == 1 && (rb >> 4 & 3) == 3 && rb >> 6 == 1, "REC's settings kept (%02X)", sa_pref.rec);
    if (!fails) puts("sa_mine_test: all passed");
    return fails != 0;
}
