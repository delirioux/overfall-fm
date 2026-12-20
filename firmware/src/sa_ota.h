/* SPDX-License-Identifier: GPL-3.0-only
 * Overfall FM: who it says it is over USB. M-VAVE's updater (M-UPGRADE 3.11 on) takes a name, '_' and at most three
 * digits, and refuses the rest ("did not answer"): its question, the plain handshake, gets FM-1_476; the one with the
 * body 01, an installer's that knows to ask, the whole FM-1_47683735. As felucca-bsp's ota.c from November 2026 on,
 * done here so the bsp stays as it is. Includes ota.c */
#ifndef SA_ID_SHORT                                        /* (build.py: from the identity) */
#define SA_ID_SHORT "FM-1_476"
#endif
static const char SA_ID_FULL[] = FELUCCA_ID;
#pragma push_macro("FELUCCA_ID")
#undef FELUCCA_ID
#define FELUCCA_ID SA_ID_SHORT                             /* (what ota.c answers by itself, in an update too) */
#include "../bsp/chip/ota.c"
#pragma pop_macro("FELUCCA_ID")
/* the main loop's, for ota_service */
static void sa_ota_service(void)
{
    if (ota_service() != 8u || ota_dec[2] != 0x11u || ota_dec[6] != 1u) return;
    uint8_t id[27];
    for (uint32_t i = 0; i < sizeof id; i++) id[i] = i < sizeof SA_ID_FULL - 1u ? (uint8_t)SA_ID_FULL[i] : 0u;
    ota_send_msg(0x11, id, sizeof id);
}
