/* Overfall FM: the FM-1's side of the handshake (firmware/src/sa_ota.h over the bsp's ota.c): a frame in as hex, the
 * answer out as hex. Driven by tests/sa_ota_id_test.mjs */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_47683735"
#endif
static uint8_t rx[256];
static uint32_t rx_n;
static int ota_wire_send(const uint8_t *p, uint32_t n) { for (uint32_t i = 0; i < n; i++) printf("%02x", p[i]); puts(""); return 0; }
static int ota_frame_get(const uint8_t **p, uint32_t *n) { if (!rx_n) return 0; *p = rx; *n = rx_n; return 1; }
static void ota_frame_done(void) { rx_n = 0; }
static uint32_t ota_now_ms(void) { return 0; }
static void ota_idle(void) { }
#include "../firmware/src/sa_ota.h"
int main(int argc, char **argv)
{
    uint32_t n = argc > 1 ? (uint32_t)strlen(argv[1]) / 2u : 0u;
    for (uint32_t i = 1; i + 1 < n && rx_n < sizeof rx; i++) {      /* (between F0 and F7) */
        char h[3] = {argv[1][2 * i], argv[1][2 * i + 1], 0};
        rx[rx_n++] = (uint8_t)strtoul(h, 0, 16);
    }
#ifdef OLD
    ota_service();
#else
    sa_ota_service();
#endif
    return 0;
}
