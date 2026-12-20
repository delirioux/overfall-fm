/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * OVERFALL FM in the browser: web/emu/felucca_web.c with FELUCCA_SARDINE (firmware/src/sa_fw.c) in place of Felucca's
 * UI, exactly as the FM-1 firmware builds it; the layer engine and the maths link beside (web/emu/sa_build.sh).
 * After Flyfish's web/emu/ff_web.c and Tuna's web/emu/tuna_web.c. What follows is felucca_web.c's description.
 * The design (the device clock driven by the audio the worklet asks for, the exports below, the saved
 * flash handed back before boot) follows X0X's browser build, web/emu/x0x_web.c of charlesvestal/fm1-x0x
 * (GPL-3.0), a Felucca fork. */
/* Felucca in the browser: the firmware's sources, as the host tests build them (tests/hostsim.c: libc,
 * engines, voices, FX, sequencer; then the UI, main.c, storage and projects, in src/felucca.c's order),
 * compiled to WebAssembly and run in an AudioWorklet against a simulated FM-1:
 *   - the device clock: TIMER4 ticks (24 MHz) and fm1_ms advance with the audio the worklet asks for; the
 *     audio ISR (audio.c fm1_alnk0_irq, the real one) renders each I2S half (HALF_FRAMES) as the DMA would
 *     ask for it, and the main loop (main.c's, below in web_frame) runs every 15 ms, with ui_input on every
 *     millisecond in between as main.c's wait loop calls it;
 *   - the panel: buttons and encoders by their printed labels (panel.c's table maps them to the matrix),
 *     the keys as fm1_in.notes, the LEDs read back from fm1_led / fm1_led_dim through the key matrix;
 *   - the screen: lcd_fill / lcd_blit into a 240 x 240 RGB565 frame (the panel's byte order);
 *   - the flash: a 1 MiB NOR image behind storage.c's hooks (settings, projects, user presets, the user
 *     sample slots read through it as XIP); the page keeps its storage sectors and gives them back at boot.
 * Not here: USB (MIDI, audio, the editor, updates), TRS MIDI, the serial console, the battery (full), the
 * crash / UBOOT paths. Nothing of the firmware changes for this file.
 *   web/emu/build.sh  ->  build/emu/{felucca.wasm, worklet.js, index.html} */
#include <stdint.h>

#define FELUCCA_WEB 1
#define FELUCCA_SARDINE 1
#ifndef FELUCCA_CDC
#define FELUCCA_CDC 0                    /* (Overfall FM's build: no serial console) */
#endif
#define FELUCCA_FLASH 1
#define FELUCCA_OTA 0
#define FELUCCA_UAC 0
#define FELUCCA_UART 0
#ifndef FELUCCA_VERSION
#define FELUCCA_VERSION "WEB"
#endif

static uint8_t nor[0x100000];            /* the SPI NOR (erased: 0xFF) */
#define main hostsim_main
#include "../../tests/hostsim.c"
#undef main

/* ------------------------------------------------------------ the clock --- */
#define FM1_TICKS_PER_US 24u             /* TIMER4: 24 MHz */
static uint32_t web_ticks;
static uint32_t fm1_ticks(void) { return web_ticks; }

/* ------------------------------------------------------ audio (ALNK0) --- */
static uint32_t web_half;                /* the half the next render fills */
#define FM1_AUDIO_HALF 1u
static uint8_t fm1_audio_pending(void) { return FM1_AUDIO_HALF; }
static void fm1_audio_ack_aux(uint8_t p) { (void)p; }
static uint32_t fm1_audio_free_half(void) { return web_half; }
static void fm1_audio_ack_half(void) {}
static void fm1_audio_init(int32_t *buf, uint32_t words, void (*isr)(void), uint32_t prio)
{ (void)buf; (void)words; (void)isr; (void)prio; }
static void fm1_audio_stop(void) {}
void isr_alnk0(void) {}
#include "../../firmware/src/audio.c"

/* ------------------------------------------------------------ the panel --- */
#define FM1_NCOL 11u
static const int8_t FM1_KEYMAP[6][FM1_NCOL] = {      /* as bsp/boards/fm1/fm1_input.h: key id at (column, row bit) */
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    { 5, 11,  4, 10,  3,  9,  2,  8, -1, -1, -1},
    {34, 35, 36, 37, 38, 40, 39, 13,  7,  6, 12},
    {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    { 0,  1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};
static uint8_t fm1_led[FM1_NCOL], fm1_led_dim[FM1_NCOL], fm1_led_breath[FM1_NCOL], fm1_led_mid[FM1_NCOL];
static uint32_t web_dim_lo;
static void fm1_led_dim_level(uint32_t lo) { web_dim_lo = lo; }
/* the power-on LED sweep (bsp/boards/fm1/fm1_input.h fm1_led_anim_start, the picture bsp/boards/fm1/fm1_led_anim.h): its frame from the
 * clock (a scan frame 1.1 ms), the page draws each LED's level (web_anim_levels); at its end, or on a key or a button
 * down, the last picture (the glow everywhere, or dark) and the UI's LEDs from the next frame, as the scan does */
#include "../../firmware/bsp/boards/fm1/fm1_led_anim.h"
static uint32_t web_anim_t0, web_anim_glow, web_anim_run, web_anim_idle;   /* (idle: 1.2's idle animation, MENU >
                                                                              * ANIM IDLE: fm1_idle_level, endless) */
static uint32_t web_anim_frame(void) { return (web_ticks - web_anim_t0) / (1100u * FM1_TICKS_PER_US); }
static void fm1_led_anim_start(uint32_t glow)
{
    web_anim_idle = 0;
    memset(fm1_led, 0, sizeof fm1_led);
    memset(fm1_led_dim, 0, sizeof fm1_led_dim);
    memset(fm1_led_breath, 0, sizeof fm1_led_breath);
    memset(fm1_led_mid, 0, sizeof fm1_led_mid);
    web_anim_t0 = web_ticks;
    web_anim_glow = glow != 0u;
    web_anim_run = 1;
}
static int fm1_led_anim_on(void)
{
    if (web_anim_run && web_anim_idle && (fm1_in.notes || fm1_in.buttons))
        web_anim_run = 0;                       /* (the idle animation: ended, the UI's LEDs from now) */
    if (web_anim_run && !web_anim_idle && (web_anim_frame() >= FM1_ANIM_FRAMES || fm1_in.notes || fm1_in.buttons)) {
        uint32_t c, r;
        web_anim_run = 0;
        for (c = 0; c < FM1_NCOL; c++)
            for (r = 1; r < 5u; r++)
                if (web_anim_glow && FM1_KEYMAP[r][c] >= 0)
                    fm1_led_dim[c] |= (uint8_t)(1u << r);
    }
    return (int)web_anim_run;
}
static void fm1_led_idle_start(uint32_t glow)
{
    fm1_led_anim_start(glow);
    web_anim_idle = 1;
}
static int fm1_led_idle_on(void) { return fm1_led_anim_on() && web_anim_idle; }
static void fm1_led_anim_stop(void) { web_anim_run = 0; }
static uint32_t web_pressed, web_released, web_notes_pressed;
static int32_t web_enc_steps[7];
static uint32_t fm1_input_edges(uint32_t *released)
{
    uint32_t p = web_pressed;
    if (released)
        *released = web_released;
    web_pressed = web_released = 0;
    return p;
}
static uint32_t fm1_input_note_edges(void) { uint32_t n = web_notes_pressed; web_notes_pressed = 0; return n; }
static int32_t fm1_enc_take(uint32_t e) { int32_t s = web_enc_steps[e % 7u]; web_enc_steps[e % 7u] = 0; return s; }
static void fm1_input_init(void) {}
static void fm1_input_tick(void) {}
static void fm1_wdt_feed(void) {}
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}

/* ----------------------------------------------------------- the screen --- */
static uint16_t web_fb[240 * 240];       /* RGB565 as the panel gets it (high byte first) */
static uint32_t web_draws;
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
    uint16_t sw = (uint16_t)((c >> 8) | (c << 8));
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++)
            web_fb[(y + j) * 240u + x + i] = sw;
    web_draws++;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    uint32_t i, j;
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++)
            web_fb[(y + j) * 240u + x + i] = p[j * w + i];
    web_draws++;
}
static void lcd_sync(void) {}
static void lcd_power(uint32_t s)              /* MENU > SCREEN OFF (lcd.c): off, the page dark; on: redrawn before */
{
    if (!s) {
        memset(web_fb, 0, sizeof web_fb);
        web_draws++;
    }
}
static void lcd_wake_now(void) {}
static void lcd_init(void) {}

#include "../../firmware/src/gfx.c"
#include "../../firmware/src/panel.c"
#include "../../firmware/src/fel_kept.c"   /* (what Overfall FM keeps of Felucca's UI) */

/* ------------------------------------------------------------ the flash --- */
static uint32_t web_flash_writes;
static uint8_t flash_ok;
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    if (off >= sizeof nor || n > sizeof nor - off)
        return -1;
    memcpy(dst, nor + off, n);
    return 0;
}
static int st_erase(uint32_t off)
{
    if (off >= sizeof nor || 4096u > sizeof nor - off)
        return -8;
    memset(nor + (off & ~4095u), 0xFF, 4096);
    web_flash_writes++;
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)       /* NOR: a write only clears bits */
{
    const uint8_t *s = src;
    uint32_t i;
    if (off >= sizeof nor || n > sizeof nor - off)
        return -8;
    for (i = 0; i < n; i++)
        nor[off + i] &= s[i];
    web_flash_writes++;
    return 0;
}
static uint32_t irq_save(void) { return 0; }
static void irq_restore(uint32_t f) { (void)f; }
static uint32_t fl_jedec_ram(void) { return 0x856014u; }             /* the FM-1's part (project.c) */
static void fl_plain_window_init(void) {}
#define FL_FAR(fn) (fn)
#include "../../firmware/src/storage.c"
#include "../../firmware/src/project.c"
static uint32_t web_master_adc = 512;   /* MASTER, 0..1023 as the ADC reads it */
enum { FM1_ADC_BATT = 3, FM1_ADC_MASTER = 4 };
static int32_t fm1_adc_read(uint32_t ch) { return ch == FM1_ADC_MASTER ? (int32_t)web_master_adc : 620; }
#if FELUCCA_CPU2
/* the second core (felucca-bsp chip/fm1_cpu1.h): none here, one core whatever MENU > 2ND CORE says (before sa_fw.c: its 2ND CORE reads it; fx.c mix_block's
 * C1_ON() is 0 without felucca.c's macros) */
static uint8_t fm1_cpu1_on, fm1_cpu1_gave_up;
static void fm1_cpu1_stop(void) {}
static int fm1_cpu1_start(void) { return -1; }
#endif
#include "../../firmware/src/sa_fw.c"

/* ------------------------------------------------- main.c and its HAL --- */
#if FELUCCA_CPU2
typedef struct { uint32_t magic, count, vec, pc, emu, dbg, rets, core; } fm1_crash_t;
#else
typedef struct { uint32_t magic, count, vec, pc, emu, dbg, rets; } fm1_crash_t;
#endif
#define FM1_CRASH_MAGIC 0x43525348u
static fm1_crash_t fm1_crash;                     /* (none: main.c boot_leds runs the sweep) */
static struct { uint8_t p3_rst, wdt_con; uint32_t rst_src; } fm1_boot;
uint32_t _data_start[1], _data_end[1], _data_load[1], _bss_start[1], _bss_end[1];
uint32_t _pool_start[1], _pool_end[1], _rt_start[1], _rt_end[1], _rt_load[1];
static void fm1_adc_init(void) {}
static void fm1_timer5_ack(void) {}
static void fm1_timer5_start(void (*isr)(void), uint32_t prio) { (void)isr; (void)prio; }
void isr_timer5(void) {}
static void fm1_reboot(void) {}
static void fm1_enter_uboot(void) {}
static void fm1_guard_lock_top(void) {}
static void fm1_irq_enable_all(void) {}
static void fm1_irq_init(void) {}
static void fm1_time_init(void) {}
static void fm1_reset_reason(void) {}
static void fm1_wdt_arm(uint32_t v) { (void)v; }
static void fm1_mailbox_clear(void) {}
static void fm1_guard_enable(uint32_t m) { (void)m; }
enum { FM1_GUARD_STACK = 1, FM1_GUARD_WRITE = 2, FM1_GUARD_BUS = 4, FM1_GUARD_PC = 8 };
/* main.c's calls into the USB driver (registers): nothing here (usb.c's own functions stay as they are) */
#define usb_poll() ((void)0)
#define usb_start() ((void)0)
#define usb_retry(ms) ((void)(ms))
#define usb_detach() ((void)0)
#include "../../firmware/src/master.c"
#include "../../firmware/src/main.c"
#undef usb_poll
#undef usb_start
#undef usb_retry
#undef usb_detach

/* --------------------------------------------------------- the device --- */
static uint32_t web_booted, web_boot_ms, web_last_frame;

/* main.c fm1_main's boot, up to the main loop (no USB, no UART, no panel setup) */
static void web_power_on(void)
{
    persist_boot();
    settings_init();
    usb_serial_apply();
    lcd_init();
    sa_splash();                          /* main.c: Overfall FM's logo (sa_fw.c) */
    memset(&felucca_dbg, 0, sizeof felucca_dbg);
    felucca_dbg.magic = DBG_MAGIC;
    fm1_input_init();
    fm1_adc_init();
    panel_init();
    sa_fw_init();
    master_boot();                        /* main.c (#137): the pot's level from the first block */
    audio_init();
    boot_leds();                          /* main.c: the power-on LED sweep, from the scan's start */
    web_boot_ms = fm1_ms + SA_SPLASH_MS;  /* main.c: Overfall FM's logo, 0.75 s before the first frame */
    web_booted = 1;
}

/* one pass of main.c fm1_main's loop (what the browser has: no USB, editor, UBOOT, console) */
static void web_frame(void)
{
    int32_t b = fm1_adc_read(FM1_ADC_BATT);
    if (b > 0)
        song.batt_raw = song.batt_raw ? song.batt_raw + (b - song.batt_raw) / 32 : b;
    master_poll();
    felucca_dbg.ui_frames++;
    sa_input();
    settings_poll();
    sa_frame();
}

/* output ring, stereo float, filled by web_ms, drained by web_render */
#define RING 4096u
static float ring[RING * 2];
static uint32_t ring_w, ring_r, web_samples_due;

/* one millisecond of the device: the clock, the audio halves due by now, the main loop */
static void web_ms(void)
{
    fm1_ms++;
    web_ticks += 1000u * FM1_TICKS_PER_US;
    web_samples_due += FS;
    while (web_samples_due >= 1000u * HALF_FRAMES) {      /* an I2S half: the audio ISR renders it */
        uint32_t k;
        const int32_t *o = &abuf[web_half * HALF_WORDS];
        web_samples_due -= 1000u * HALF_FRAMES;
        fm1_alnk0_irq();
        for (k = 0; k < HALF_FRAMES; k++) {
            uint32_t i = (ring_w++ % RING) * 2u;
            ring[i] = (float)o[2u * k] / 8388608.0f;
            ring[i + 1] = (float)o[2u * k + 1u] / 8388608.0f;
        }
        web_half ^= 1u;
    }
    if (web_booted && (int32_t)(fm1_ms - web_boot_ms) < 0)
        sa_led_test(SA_SPLASH_MS - (web_boot_ms - fm1_ms));   /* main.c: the LED test round under the logo */
    if (!web_booted || (int32_t)(fm1_ms - web_boot_ms) < 0)
        return;
    if (web_boot_ms) {                                    /* main.c: the splash goes, the loop starts */
        for (uint32_t c = 0; c < FM1_NCOL; c++) fm1_led[c] = 0;
        web_boot_ms = 0;                                  /* (main.c: Overfall FM keeps Felucca's keyboard silent) */
        lcd_fill(0, 0, 240, 240, T_BG);
        web_last_frame = fm1_ms - 15u;
    }
    if (fm1_ms - web_last_frame >= 15u) {                /* main.c: a frame, then ui_input until 15 ms are over */
        web_last_frame = fm1_ms;
        web_frame();
    } else {
        sa_input();                                       /* main.c's wait loop */
    }
}

#define EXPORT __attribute__((used, visibility("default")))
#undef __attribute__

static float out_l[1024], out_r[1024];
EXPORT float *web_out_l(void) { return out_l; }
EXPORT float *web_out_r(void) { return out_r; }
/* n frames (<= 1024) into out_l / out_r: the device runs until they exist */
EXPORT void web_render(uint32_t n)
{
    uint32_t k;
    if (n > 1024u)
        n = 1024u;
    while (ring_w - ring_r < n)
        web_ms();
    for (k = 0; k < n; k++) {
        uint32_t i = (ring_r++ % RING) * 2u;
        out_l[k] = ring[i];
        out_r[k] = ring[i + 1];
    }
}

/* the flash: erased, then the page's saved sectors (web_nor), then boot */
EXPORT uint8_t *web_nor(void) { return nor; }
EXPORT uint32_t web_nor_size(void) { return sizeof nor; }
EXPORT void web_nor_erase(void) { memset(nor, 0xFF, sizeof nor); }
EXPORT uint32_t web_flash_writes_count(void) { return web_flash_writes; }
EXPORT void web_boot(void)
{
    if (!web_booted)
        web_power_on();
}

/* input, by the printed labels: buttons bit b = B_FX .. B_OCTUP (panel.c), keys bit k = key k (F3 .. G5),
 * encoders by role (EN_SELECT .. EN_K4), MASTER 0..1023 */
static uint32_t web_btn_labels, web_key_mask;
EXPORT void web_buttons(uint32_t labels)
{
    uint32_t m = 0, b, old = fm1_in.buttons;
    web_btn_labels = labels;
    for (b = 0; b < NB; b++)
        if ((labels >> b) & 1u)
            m |= 1u << panel.btn[b];
    web_pressed |= m & ~old;
    web_released |= old & ~m;
    fm1_in.buttons = m;
}
EXPORT void web_keys(uint32_t mask)
{
    uint32_t old = fm1_in.notes;
    mask &= (1u << 27) - 1u;
    web_key_mask = mask;
    web_notes_pressed |= mask & ~old;
    fm1_in.notes = mask;
}
EXPORT void web_enc(uint32_t role, int32_t n)
{
    if (role < NE)
        web_enc_steps[panel.enc[role] % 7u] += n * panel.dir[role];
}
EXPORT void web_master(uint32_t v) { web_master_adc = v > 1023u ? 1023u : v; }
/* a channel message from Web MIDI, as a USB-MIDI packet arrives (usb.c midi_enqueue): 0 = the ring was full */
EXPORT uint32_t web_midi(uint32_t status, uint32_t d1, uint32_t d2)
{
    if (status >= 0xF8u)                           /* (1.0.2) the realtime bytes: MIDI clock, START, CONTINUE, STOP */
        return (uint32_t)midi_enqueue(0x0Fu | status << 8, 1);
    if (status < 0x80u || status >= 0xF0u)
        return 1;
    return (uint32_t)midi_enqueue((status >> 4) | status << 8 | (d1 & 127u) << 16 | (d2 & 127u) << 24, 1);
}
/* (Overfall FM) the same as it comes in by the TRS input (midi_uart.c: source 2) */
EXPORT uint32_t web_midi_trs(uint32_t status, uint32_t d1, uint32_t d2)
{
    if (status < 0x80u || status >= 0xF0u)
        return 1;
    return (uint32_t)midi_enqueue((status >> 4) | status << 8 | (d1 & 127u) << 16 | (d2 & 127u) << 24, 2);
}

/* the LEDs: bit b = the button labelled b lit (bit 14: PLAY's green), keys bit k; the dim glow and the breath alike */
static uint32_t led_on(const uint8_t *l, uint32_t id)
{
    uint32_t c, r;
    for (c = 0; c < FM1_NCOL; c++)
        for (r = 1; r < 5u; r++)
            if (FM1_KEYMAP[r][c] == (int8_t)id)
                return (l[c] >> r) & 1u;
    return 0;
}
static uint32_t led_buttons(const uint8_t *l)
{
    uint32_t b, m = 0;
    for (b = 0; b < NB; b++)
        m |= led_on(l, panel.btn[b]) << b;
    return m;
}
static uint32_t led_keys(const uint8_t *l)
{
    uint32_t k, m = 0;
    for (k = 0; k < 27u; k++)
        m |= led_on(l, 14u + k) << k;
    return m;
}
EXPORT uint32_t web_lit_buttons(void)
{
    return led_buttons(fm1_led) | ((fm1_led[LED_PLAY_GREEN >> 3] >> (LED_PLAY_GREEN & 7u)) & 1u) << 14;
}
EXPORT uint32_t web_lit_keys(void) { return led_keys(fm1_led); }
EXPORT uint32_t web_dim_buttons(void) { return led_buttons(fm1_led_dim); }
EXPORT uint32_t web_dim_keys(void) { return led_keys(fm1_led_dim); }
EXPORT uint32_t web_dim_level(void) { return web_dim_lo; }
EXPORT uint32_t web_breath_buttons(void) { return led_buttons(fm1_led_breath); }   /* #119: dark .. ~60 % of lit */
EXPORT uint32_t web_breath_keys(void) { return led_keys(fm1_led_breath); }
EXPORT uint32_t web_mid_keys(void) { return led_keys(fm1_led_mid); }   /* the DRUM grid's beats: a steady mid level */
/* the power-on sweep (or 1.2's idle animation) running: each LED's level now (bsp/boards/fm1/fm1_led_anim.h: 0..64 /64 of lit, | 0x80 the glow under
 * it), 0..13 the buttons by label, 14..40 the keys F3..G5; 0 when it is not */
EXPORT uint8_t *web_anim_levels(void)
{
    static uint8_t lv[FM1_ANIM_NBTN + FM1_ANIM_NKEY];
    uint32_t f = web_anim_frame(), i;
    if (!fm1_led_anim_on())
        return 0;
    for (i = 0; i < FM1_ANIM_NBTN + FM1_ANIM_NKEY; i++)
        lv[i] = (uint8_t)(web_anim_idle ? fm1_idle_level : fm1_anim_level)(f, i < FM1_ANIM_NBTN ? (i < NB ? panel.btn[i] : i) : i,
                                                                          web_anim_glow);
    return lv;
}


EXPORT uint16_t *web_screen(void) { return web_fb; }
EXPORT uint32_t web_screen_draws(void) { return web_draws; }
EXPORT uint32_t web_now_ms(void) { return fm1_ms; }
EXPORT uint32_t web_playing(void) { return sa_g.playing; }
EXPORT void web_set_play(uint32_t ab, uint32_t ev) { sa_g.s.abauto = (uint8_t)ab; sa_g.s.evolve = (uint8_t)ev; sa_u.changed = true; }   /* (1.0.4) */
EXPORT uint32_t web_play_bits(void) { return sa_g.s.abauto | sa_g.s.evolve << 2; }
EXPORT void web_clock_ext(uint32_t v) { sa_u.clock_ext = (uint8_t)(v != 0); }   /* (1.0.2) MENU's CLOCK */
EXPORT uint32_t web_midi_ch(uint32_t k) { return k < 4u ? sa_u.midi_ch[k] : 0u; }   /* MIDI OUT's channel of a layer */
/* Overfall FM's own, for the page and the test: the bar playing, the page shown, the layers in use, the version */
EXPORT uint32_t web_da_bar(void) { return (uint32_t)sa_g.bar; }
EXPORT uint32_t web_da_page(void) { return (uint32_t)sa_u.page; }
EXPORT uint32_t web_da_style(void) { uint32_t n = 0; for (int l = 0; l < SA_LAYERS; ++l) n += sa_used(&sa_g, l); return n; }
EXPORT const char *web_da_version(void) { return SA_VERSION; }
EXPORT uint32_t web_da_view(void) { return (uint32_t)sa_u.view; }
EXPORT uint32_t web_da_fx(void) { return (uint32_t)sa_u.fx; }
EXPORT uint32_t web_da_bpm(void) { return sa_g.s.bpm; }
EXPORT uint32_t web_da_wave(void) { return (uint32_t)sa_u.wave_n; }
EXPORT uint32_t web_da_scope(uint32_t p) { return p < SA_SYNTHS ? sa_scope_w[p] : 0u; }
EXPORT uint32_t web_da_groove(void) { return sv_hashb(2166136261u, sa_g.s.code, sizeof sa_g.s.code); }
EXPORT uint32_t web_da_set_used(uint32_t k) { return k < SV_SLOTS ? sa_u.sets[k].used : 0u; }
EXPORT uint32_t web_sample_rate(void) { return FS; }
/* (tools: the lead audition, sa_lead_levels.mjs) one synth layer alone, a sound and a pattern on it */
EXPORT uint32_t web_sound_count(void) { return (uint32_t)SAS_NSOUNDS; }
EXPORT const char *web_sound_name(uint32_t i) { return sas_of((int)i)->name; }
EXPORT uint32_t web_sound_role(uint32_t i) { return sas_of((int)i)->role; }
/* (0.2: no pattern library) one line of its own: a note on each beat, a beat long (the bass's two octaves lower) */
EXPORT uint32_t web_pat_count(void) { return 1u; }
EXPORT const char *web_pat_name(uint32_t i) { (void)i; return "BEATS"; }
EXPORT void web_test_solo(uint32_t slot, uint32_t sound, uint32_t pat)
{
    for (int l = 0; l < SA_LAYERS; ++l) sa_mute(&sa_g, l, l != (int)slot);
    sa_code *cs[2] = {&sa_g.s.code[slot], &sa_g.ed[slot]};
    for (int k = 0; k < 2; ++k) {
        cs[k]->amode = SA_AR_OFF;
        cs[k]->own = 1;
        cs[k]->hits = cs[k]->acc = cs[k]->chord = 0;
        for (int st = 0; st < 16; ++st) {
            cs[k]->sn[st] = st % 4 ? SA_NO_NOTE : (int8_t)(slot == SA_L_BASS ? 36 : 60);
            cs[k]->sl[st] = st % 4 ? 0 : 4;
        }
        for (int i = 0; i < SA_MODS; ++i) cs[k]->mod[i].type = SA_M_OFF;
    }
    (void)pat;
    sa_g.build_out = 0;
    sa_sound_now(&sa_g, (int)slot, (int)sound);
}
/* (the mix levels, tools/sa_mix_levels.mjs) a style's groove, every track composed, no intro or EVOLVE; the layers
 * whose bit is set muted */
EXPORT uint32_t web_style_count(void) { return (uint32_t)SAS_NSTYLES; }
/* (Overfall FM) the load model (voice.c lm_load): its load now (tenths of a %), the notes it held back; THE DEMO; play */
EXPORT void web_load_stats(uint32_t *now, uint32_t *held) { *now = lm_now; *held = lm_held; }
EXPORT void web_demo(void) { sa_demo_start(); }
EXPORT int web_demo_on(void) { return sa_dm.on; }
EXPORT void web_play(void) { sa_play(&sa_g, true); }
EXPORT const char *web_style_name(uint32_t k) { return SAS_STYLE[k % (uint32_t)SAS_NSTYLES].name; }
EXPORT void web_test_style(uint32_t st, uint32_t seed)
{
    static sa_settings base;
    sas_style_apply(&base, (int)(st % (uint32_t)SAS_NSTYLES), seed, &sa_pl, 0x3Fu);
    base.meter = SA_MT_44;
    sa_compose_settings(&base, seed, sa_tracks_of(&base));
    base.arc = 0;
    base.evolve = 0;
    base.intro = 0;
    sa_g.set_keep = false;
    sa_set_arm(&sa_g, &base);
}
EXPORT void web_test_mute(uint32_t mask) { for (int l = 0; l < SA_LAYERS; ++l) sa_mute(&sa_g, l, (mask >> l) & 1u); }
/* (the test: MENU > SESSIONS) save (1) or load (0) session k as SEQ would; what its row says after; the groove's tempo */
EXPORT uint32_t web_test_ss(uint32_t save, uint32_t k)
{
    sa_set_do(save ? SV_SA_SSAVE : SV_SA_SLOAD, (int)k);
    return sa_u.sess[k % SV_SESS].used;
}
EXPORT uint32_t web_da_bpm_set(uint32_t b) { sa_g.s.bpm = (uint8_t)b; return sa_g.s.bpm; }
/* (the test: MIDI OUT) a host on the USB, and what went out to it, a USB-MIDI packet at a time (0: none) */
EXPORT void web_usb_host(uint32_t on) { usb.config = (uint8_t)(on ? 1u : 0u); if (on) midi_links++; }
EXPORT uint32_t web_midi_out_next(void) { return mo_r == mo_w ? 0u : midi_out_q[mo_r++ % MQ]; }
EXPORT uint32_t web_da_partb(void) { return sv_hashb(2166136261u, &sa_g.s.chx, 1); }
EXPORT int32_t web_kick_semi(void) { return drum_lane_ov[SA_PART_DRUMS][0].semi; }   /* (the test: the kick's tuning) */
EXPORT const char *web_kit_name(uint32_t k) { return sa_kit_name((int)(k % SA_KITS)); }
EXPORT const char *web_dvar_name(uint32_t row, uint32_t v) { return sa_dvar_name((int)row, (int)v); }
EXPORT void web_test_kit(uint32_t k) { sa_g.s.kit = (uint8_t)(k % SA_KITS); }
/* (the hat audit, tools/sa_hat_audit.mjs) the HATS row alone: its drum, its variation, a pattern */
EXPORT void web_test_row(uint32_t row, uint32_t dv, uint32_t var, uint32_t pat)
{
    int slot = SA_L_DRUM0 + (int)row;
    (void)pat;                                     /* (0.2: no pattern library) a hit on each off eighth, room to ring */
    for (int l = 0; l < SA_LAYERS; ++l) sa_mute(&sa_g, l, l != slot);
    sa_code *cs[2] = {&sa_g.s.code[slot], &sa_g.ed[slot]};
    for (int k = 0; k < 2; ++k) {
        cs[k]->type = SA_T_DRUM;
        cs[k]->sound = (uint8_t)dv;
        cs[k]->amode = (uint8_t)(var % SA_DVARS);
        cs[k]->own = 1;
        cs[k]->hits = 0x4444u;
        cs[k]->acc = 0;
        for (int i = 0; i < SA_MODS; ++i) cs[k]->mod[i].type = SA_M_OFF;
    }
    sa_g.build_out = 0;
    sa_g.s.live[slot].cut = 100;
}
EXPORT uint32_t web_scopes_on(void) { uint32_t m = 0; for (int p = 0; p < 4; ++p) m |= (uint32_t)(sa_u.scope_on[p] != 0) << p; return m; }   /* (0.8.47) HOME's VIEW */
EXPORT uint32_t web_chord_root(void) { return sa_g.chord_pc[0]; }
EXPORT uint32_t web_ml(uint32_t i) { return i < ML_N ? sa_u.ml[i].param | (uint32_t)sa_u.ml[i].cc << 8 | (uint32_t)sa_u.ml[i].part << 16 : 0u; }   /* MIDI LEARN: an entry */
EXPORT uint32_t web_ml_state(void) { return sa_u.ml_state; }
EXPORT uint32_t web_da_live(uint32_t p, uint32_t k) { const sa_live *l = &sa_g.s.live[sa_part_layer((int)(p % 3u))]; return k == 0u ? l->level : k == 1u ? l->cut : l->mute; }
