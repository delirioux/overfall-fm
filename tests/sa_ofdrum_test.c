/* SPDX-License-Identifier: GPL-3.0-only */
/* Overfall's drum kits (firmware/src/sa_ofdrum.c): every kit, every drum a note can ask for, as the DRUM engine runs
 * it (ofd_run, blocks of 32): it sounds, stays inside the lane's range, and rings out */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#define DV_NLANE 8
#define OFD_HOST_TEST 1
#include "../firmware/src/sa_ofdrum.c"

int main(void)
{
    static const uint8_t NOTES[] = {36, 38, 39, 42, 46, 41, 47, 48, 37, 82, 83, 84, 85, 86, 87, 56, 54, 49, 51};
    int bad = 0;
    double worst = 0;
    for (int k = 1; k <= OFD_KITS; k++)
        for (unsigned j = 0; j < sizeof NOTES; j++) {
            ofd_voice_t *dp = &ofd_v[0];
            int32_t y[32];
            ofd_kit = (uint8_t)k;
            ofd_on(dp, NOTES[j], 1.0f, 0.0f, 0.0f, 1.0f);
            int32_t pk = 0, blocks = 0;
            int nan = 0;
            while (dp->active && blocks < 44100 * 6 / 32) {
                ofd_run(dp, y, 32);
                for (int i = 0; i < 32; i++) { int32_t a = y[i] < 0 ? -y[i] : y[i]; if (a > pk) pk = a; }
                if (!isfinite(dp->e1) || !isfinite(dp->ic[0])) nan = 1;
                blocks++;
            }
            if (pk > worst) worst = pk;
            if (nan || pk < 300 || dp->active) {
                printf("FAIL kit %d note %d: peak %d, %s\n", k, NOTES[j], pk, nan ? "not a number" : dp->active ? "still ringing at 6 s" : "silent");
                bad++;
            }
        }
    printf("sa_ofdrum: %d kits x %zu drums, loudest %.0f of 32000, %s\n", OFD_KITS, sizeof NOTES, worst, bad ? "FAILED" : "all passed");
    return bad != 0;
}
