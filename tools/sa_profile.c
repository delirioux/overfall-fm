/* SPDX-License-Identifier: GPL-3.0-only
 * Where the CPU goes, on the host (x86 counts: proportions, not the FM-1's cycles): a style's groove, every track
 * composed, played; the browser build natively under valgrind's callgrind:
 *   V=FELUCCA_VERSION from firmware/src/felucca.c (its #define), then
 *   cc -O2 -g -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 "-DFELUCCA_VERSION=\"$V\"" -Ibuild/gen -Ifirmware/src \
 *      -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_profile web/emu/sa_web.c \
 *      firmware/src/sa_layer.c tools/sa_profile.c -lm
 *   valgrind --tool=callgrind --toggle-collect=web_render build/host/sa_profile HOUSE 10; callgrind_annotate callgrind.out.*
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern void web_nor_erase(void); extern void web_boot(void); extern void web_render(uint32_t);
extern void web_buttons(uint32_t); extern uint32_t web_style_count(void); extern const char *web_style_name(uint32_t);
extern void web_test_style(uint32_t, uint32_t); extern float *web_out_l(void);
static void run(double s) { for (int i = 0; i < (int)(s * 44100 / 512); ++i) web_render(512); }
int main(int argc, char **argv)
{
    const char *st = argc > 1 ? argv[1] : "HOUSE"; double sec = argc > 2 ? atof(argv[2]) : 20;
    web_nor_erase(); web_boot(); run(1);
    if (!strcmp(st, "IDLE")) { run(5); goto prof; }      /* (IDLE: nothing played, the tails long gone) */
    uint32_t k = 0; for (uint32_t i = 0; i < web_style_count(); ++i) if (!strcmp(web_style_name(i), st)) k = i;
    web_test_style(k, 7919); run(0.1);
    web_buttons(1u << 10); run(0.03); web_buttons(0); run(2);   /* play, two seconds in */
prof:
    fprintf(stderr, "PROFILE START\n");
    double ss = 0; long n = 0;
    for (int i = 0; i < (int)(sec * 44100 / 512); ++i) { web_render(512); float *l = web_out_l(); for (int j = 0; j < 512; ++j) { ss += (double)l[j] * l[j]; n++; } }
    fprintf(stderr, "rms %g\n", ss / n);
    return 0;
}
