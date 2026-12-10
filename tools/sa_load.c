/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 delirioux
 *
 * Overfall FM – the load model in the emulator (voice.c lm_load, the costs DIAG's BENCH measured on the FM-1): THE DEMO
 * and every style played, each one's highest load a half, the halves over the cap, the notes the model held back.
 * Over 100 %: the FM-1 could not play it (the worst half some 15 % over the model's average). Built by tests/sa_load.sh.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

void web_boot(void); void web_render(int n); void web_nor_erase(void); void web_test_style(uint32_t k, uint32_t seed);
uint32_t web_style_count(void); const char *web_style_name(uint32_t k); int web_playing(void);
void web_load_stats(uint32_t *now, uint32_t *held); void web_demo(void); int web_demo_on(void); void web_play(void);

static uint32_t top, over, n;
static void run(double s)
{
    for (int i = 0; i < (int)(s * 44100 / 128); ++i) {
        uint32_t now, held;
        web_render(128);
        web_load_stats(&now, &held);
        if (now > top) top = now;
        over += now > 850u;
        n++;
    }
}
static void report(const char *name, uint32_t held0)
{
    uint32_t now, held;
    web_load_stats(&now, &held);
    printf("%-30s top %3u.%u %%  over the cap %5.1f %%  held %u%s\n", name, top / 10, top % 10, n ? 100.0 * over / n : 0.0,
           held - held0, top > 1000u ? "  OVER 100" : "");
}
int main(void)
{
    uint32_t now, held;
    web_nor_erase();
    web_boot();
    for (int i = 0; i < 300; ++i) web_render(512);
    web_load_stats(&now, &held);
    top = over = n = 0;
    web_demo();
    for (int k = 0; k < 400 * 4 && web_demo_on(); ++k) run(0.25);
    report("THE DEMO", held);
    for (uint32_t k = 0; k < web_style_count(); ++k) {
        char t[48];
        web_load_stats(&now, &held);
        web_test_style(k, 7919u + k);
        run(0.1);
        if (!web_playing()) web_play();
        top = over = n = 0;
        run(30);
        snprintf(t, sizeof t, "%s", web_style_name(k));
        report(t, held);
    }
    return 0;
}
