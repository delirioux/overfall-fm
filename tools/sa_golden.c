/* SPDX-License-Identifier: GPL-3.0-only
 * Overfall FM's golden run (host): the browser build natively, driven through a fixed walk over every page and
 * every style, each step's screen, sound and flash hashed. A clean-up that must change nothing (code removed, moved)
 * gives the same lines as before it; tests/sa_golden.sh compares them with tests/sa_golden.txt.
 * Not a test of right or wrong: of the same. A change meant to be heard or seen: the file made again (--update). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern void web_nor_erase(void); extern void web_boot(void); extern void web_render(uint32_t);
extern void web_buttons(uint32_t); extern void web_keys(uint32_t); extern void web_enc(uint32_t, int32_t);
extern uint32_t web_midi(uint32_t, uint32_t, uint32_t); extern uint16_t *web_screen(void);
extern float *web_out_l(void); extern float *web_out_r(void); extern uint8_t *web_nor(void); extern uint32_t web_nor_size(void);
extern uint32_t web_style_count(void); extern const char *web_style_name(uint32_t); extern void web_test_style(uint32_t, uint32_t);
extern uint32_t web_test_ss(uint32_t, uint32_t); extern uint32_t web_da_page(void); extern uint32_t web_da_bpm(void);
extern uint32_t web_playing(void);

enum { B_FX, B_SCL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP };
enum { E_SELECT, E_ALGO, E_PRESETS, E_K1, E_K2, E_K3, E_K4 };

static uint32_t snd;                                 /* the sound since the last step, hashed */
static uint32_t fnv(uint32_t h, const void *p, uint32_t n)
{
    const uint8_t *b = p;
    for (uint32_t i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}
static void run(double s)
{
    for (int i = 0; i < (int)(s * 44100 / 512); ++i) {
        web_render(512);
        snd = fnv(snd, web_out_l(), 512 * 4);
        snd = fnv(snd, web_out_r(), 512 * 4);
    }
}
static void press(int b) { web_buttons(1u << b); run(0.05); web_buttons(0); run(0.1); }
static void hold(int b, double s) { web_buttons(1u << b); run(s); web_buttons(0); run(0.1); }
static void turn(int e, int n) { web_enc((uint32_t)e, n); run(0.1); }
static void step(const char *what)
{
    run(0.2);
    printf("%-34s screen %08x sound %08x page %u bpm %u\n", what, fnv(2166136261u, web_screen(), 240 * 240 * 2), snd,
           web_da_page(), web_da_bpm());
    snd = 2166136261u;
}

int main(void)
{
    snd = 2166136261u;
    web_nor_erase();
    web_boot();
    run(3);
    step("boot: start page");
    step("start: NEW EMPTY GROOVE picked");
    press(B_SEQ); step("empty groove: HOME");
    hold(B_SEQ, 1.3); step("GENERATE");
    press(B_PLAY); run(4); step("playing");
    press(B_HOME); step("VIEW");
    press(B_HOME); step("HOME again");
    for (int i = 1; i <= 6; ++i) {                   /* each track picked, its pages */
        char t[40];
        turn(E_PRESETS, 1); snprintf(t, sizeof t, "track %d", i); step(t);
        press(B_FX); snprintf(t, sizeof t, "track %d FX", i); step(t);
        turn(E_K1, 3); turn(E_K2, -2); snprintf(t, sizeof t, "track %d knobs", i); step(t);
        press(B_FX); press(B_FX); press(B_HOME); press(B_HOME);
    }
    turn(E_PRESETS, -10); press(B_FX); step("HOME: PARTS");
    press(B_FX); step("HOME: GROOVE");
    press(B_FX); step("HOME: ADD TRACK");
    press(B_FX); step("HOME: back");
    press(B_SCL); step("KEY"); turn(E_K1, 2); step("KEY turned"); press(B_SCL); press(B_HOME);
    press(B_GLO); step("MIXER"); turn(E_PRESETS, 2); turn(E_K1, -5); step("MIXER level");
    press(B_GLO); step("STYLE");
    press(B_GLO); step("LIVE");
    press(B_GLO); step("PATTERNS");
    press(B_SAVE); step("SAVE");
    press(B_GLO); step("CHAIN");
    press(B_GLO); step("back");
    press(B_EDIT); step("EDIT");
    web_keys(1u << 5); run(0.2); web_keys(0); step("a key");
    web_midi(0x90, 60, 100); run(0.3); web_midi(0x80, 60, 0); step("MIDI note");
    press(B_HOME);
    press(B_PLAY); run(3); step("stopped, tails");
    hold(B_HOME, 1.2); step("HOME held: start page");
    press(B_HOME); step("MENU");
    press(B_HOME); step("MIDI OUT");
    press(B_HOME); step("SYSTEM");
    press(B_HOME); step("SESSIONS");
    press(B_HOME); step("HOME");
    printf("session save %u load %u\n", web_test_ss(1, 2), web_test_ss(0, 2));
    run(5);
    printf("%-34s flash %08x\n", "flash after the walk", fnv(2166136261u, web_nor(), web_nor_size()));
    for (uint32_t k = 0; k < web_style_count(); ++k) {   /* every style: its groove, played */
        char t[48];
        web_test_style(k, 7919u + k);
        run(0.1);
        if (!web_playing()) press(B_PLAY);
        snd = 2166136261u;
        run(4);
        snprintf(t, sizeof t, "style %s", web_style_name(k));
        step(t);
    }
    return 0;
}
