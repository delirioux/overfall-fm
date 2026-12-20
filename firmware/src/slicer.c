/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* What is left of Felucca's SLICER, its recordings' buffer (32 KB): the moves' loop now (perform.c: TAPE STOP), and the
 * ramp every fade of the effects takes. (Overfall FM: no track sliced, the insert itself is gone; its parameters' places
 * in P_* stay) */
#define SL_LEN 4096u                    /* 22.05 kHz samples a track: 186 ms, 8 KB */
#define SL_RAMP_LOG2 7
#define SL_RAMP (1 << SL_RAMP_LOG2)     /* 128 samples, 2.9 ms */
#define SL_SLOPE (32768 / SL_RAMP)
static int16_t sl_buf[NTRK][SL_LEN] __attribute__((section(".pool")));
