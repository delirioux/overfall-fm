/* SPDX-License-Identifier: GPL-3.0-only */
/* OVERFALL FM's mix bus (fx.c mix_block): the whole band, dry and wet, once a block, before MASTER, so the sound does not
 * change with the knob; the limiter and the soft clip stay after it. No room of its own: the hall and Siren Space are
 * the space here, and the time is theirs.
 *   EQ     fixed: about 2 dB out round 300 Hz, a little (about 1.4 dB) more air on top
 *   GLUE   a compressor (GLO's MASTER page: OFF, SOFT, FULL), left and right together, a soft knee into 2:1, some 20 ms
 *          of attack (a stroke passes), 190 ms of release; it listens over the bass, so the bass does not pump the
 *          band; its make-up gain fixed
 * Integers only (the audio ISR) */
static volatile uint8_t ofm_glue;                       /* SV_GLUE_* (sa_fw.c) */
static struct {
    int32_t a[2], b[2], t[2];                           /* the EQ's one-poles a side (Q3) */
    int32_t kl, env, g;                                 /* the compressor: its low cut, the level it hears, its gain Q12 */
} ofm = {.g = 4096};

static uint32_t ofm_isqrt(uint32_t x)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > x)
        b >>= 2;
    for (; b; b >>= 2) {
        if (x >= r + b) {
            x -= r + b;
            r = (r >> 1) + b;
        } else {
            r >>= 1;
        }
    }
    return r;
}

/* the gain (Q12) at level e: sqrt(T / (T + e)), the make-up on top */
static int32_t ofm_gain(uint32_t e)
{
    static const uint16_t T[3] = {0, 6000, 2600}, UP[3] = {4096, 5650, 7200};
    uint32_t k = ofm_glue > 2u ? 2u : ofm_glue, t = T[k];
    if (!k)
        return 4096;
    if (e > 65535u)
        e = 65535u;
    return (int32_t)((ofm_isqrt(((t << 15) / (t + e)) << 15) * UP[k]) >> 15);
}

#define OFM_REST 1024u
static uint32_t ofm_rest;                               /* samples of silence in, up to OFM_REST */

/* a side's EQ, the wet mix added */
static inline void ofm_eq(int32_t *x, const int32_t *w, uint32_t n, uint32_t k)
{
    int32_t a = ofm.a[k], b = ofm.b[k], t = ofm.t[k];
    for (uint32_t i = 0; i < n; i++) {                  /* (Q3, the factors Q9: 32-bit products, room to 2^17 in) */
        int32_t v = (x[i] + w[i]) * 8;
        a += ((v - a) * 42) >> 9;                       /* 600 Hz */
        b += ((v - b) * 11) >> 9;                       /* 150 Hz: between them the low-mids */
        t += ((v - t) * 323) >> 9;                      /* 7 kHz */
        x[i] = (v + (((v - t) * 109 - (a - b) * 179) >> 9)) >> 3;
    }
    ofm.a[k] = a;
    ofm.b[k] = b;
    ofm.t[k] = t;
}

/* l, r: the dry mix; wet: the buses, the same to both; the result in l and r, wet cleared */
static __attribute__((noinline)) void ofm_block(int32_t *l, int32_t *r, int32_t *wet_, uint32_t n)
{
    uint32_t i, sum = 0;
    int32_t g = ofm.g, dg, kl = ofm.kl;
    /* at rest: nothing in, the filters run out: nothing to work out */
    for (i = 0; i < n && (uint32_t)(l[i] + wet_[i] + 4) <= 8u && (uint32_t)(r[i] + wet_[i] + 4) <= 8u; i++)
        ;
    if (i < n)
        ofm_rest = 0;
    else if (ofm_rest >= OFM_REST)
        return;
    else
        ofm_rest += n;
    ofm_eq(l, wet_, n, 0);
    ofm_eq(r, wet_, n, 1);
    for (i = 0; i < n; i += 2u) {                       /* (what GLUE hears: every other sample does) */
        int32_t c = (l[i] + r[i]) >> 1;
        kl += ((c << 4) - kl) >> 5;                     /* (~110 Hz) */
        c -= kl >> 4;
        sum += (uint32_t)(c < 0 ? -c : c);
    }
    for (i = 0; i < n; i++)
        wet_[i] = 0;
    ofm.kl = kl;
    {   /* the level, a block at a time (Q8), and the gain gliding over the block to where it asks */
        int32_t e = (int32_t)((2u * sum / n) << 8), d = e - ofm.env;
        ofm.env += d > 0 ? d >> 5 : d >> 8;
        ofm.g = ofm_gain((uint32_t)ofm.env >> 8);
    }
    dg = ((ofm.g - g) * 256) / (int32_t)n;
    if (g == 4096 && !dg)
        return;                                         /* (GLUE OFF) */
    for (i = 0; i < n; i++) {
        int32_t q = g + ((dg * (int32_t)(i + 1u)) >> 8);
        l[i] = ((l[i] >> 3) * q) >> 9;
        r[i] = ((r[i] >> 3) * q) >> 9;
    }
}
