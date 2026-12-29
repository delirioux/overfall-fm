/* Overfall FM's sessions (sa_fw.c sa_ss_*) on the emulator's flash (a write only clears bits, as the chip's): what is
 * saved comes back, no save touches another session, and the ones from before 0.8.2 (their end over the next copy's
 * start) stay whole when a session next to them is saved */
#include "../web/emu/sa_web.c"
#include <stdio.h>
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static sa_settings want[SV_SESS], bank[SV_SESS][SV_SETS];
static void band(int k, uint32_t seed)                       /* session k's groove and eight full patterns */
{
    for (int j = -1; j < SV_SETS; ++j) {
        sa_settings *d = j < 0 ? &sa_g.s : &sa_bank[j];
        sa_settings b = sa_g.s;
        sa_compose_settings(&b, seed * 131u + (uint32_t)j + 7u, sa_tracks_of(&b));
        for (int x = 0; x < 5; ++x) {                        /* (SOUND edited on every track) */
            b.px[x].snd = b.code[x < 3 ? x : 3].sound;
            for (int i = 0; i < 22; ++i) b.px[x].v[i] = (uint8_t)(seed + (uint32_t)(i * 7 + x * 3 + j + 2));
        }
        for (int i = 0; i < 11; ++i) b.dk[i] = (uint8_t)(17 * i + j + 2);
        b.glide[0] = (uint8_t)(20 + j); b.glide[1] = 30; b.glide[2] = (uint8_t)(40 + k);
        b.bpm = (uint8_t)(90 + k * 4);
        sa_settings_fix(&b);
        *d = b;
        if (j >= 0) { sa_bank_ok[j] = 1; bank[k][j] = b; } else want[k] = b;
    }
}
static void same(int k, const char *when)
{
    sa_ss_scan();                                            /* (as after a restart) */
    memset(&sa_next, 0, sizeof sa_next);
    memset(sa_bank, 0, sizeof sa_bank);
    bool ok = sa_ss_load(k);
    CHECK(ok, "%s: session %d is gone", when, k + 1);
    if (!ok) return;
    CHECK(!memcmp(&sa_next, &want[k], sizeof sa_next), "%s: session %d's groove changed", when, k + 1);
    CHECK(!memcmp(sa_bank, bank[k], sizeof sa_bank), "%s: session %d's patterns changed", when, k + 1);
}
static void old_save(int k)                                  /* as 0.7 to 0.8.1 wrote it */
{
    int c = sa_ss_copy[k] == 0 ? 1 : 0;
    uint32_t off = sa_ss_off(k, c), o = off + SA_SS_DATA, crc = 0xFFFFFFFFu;
    sa_ss_hdr h;
    memset(&h, 0, sizeof h);
    crc = st_crc32_add(crc, &sa_u.song, sizeof(sv_song));
    crc = st_crc32_add(crc, sa_bank_ok, SV_SETS);
    crc = st_crc32_add(crc, &sa_g.s, 1360);
    for (int j = 0; j < SV_SETS; ++j) crc = st_crc32_add(crc, &sa_bank[j], 1360);
    for (uint32_t s = 0; s < SA_SS_COPY; s += 0x1000u) st_erase(off + s);
    st_prog(o, &sa_u.song, sizeof(sv_song)); o += sizeof(sv_song);
    st_prog(o, sa_bank_ok, SV_SETS); o += SV_SETS;
    st_prog(o, &sa_g.s, 1360); o += 1360;
    for (int j = 0; j < SV_SETS; ++j, o += 1360) st_prog(o, &sa_bank[j], 1360);
    h.magic = SA_SS_MAGIC; h.seq = sa_ss_seq[k] + 1u; h.len = sa_ss_len_of(1360); h.crc = ~crc; h.ssz = 1360; h.nsets = SV_SETS;
    st_prog(off, &h, sizeof h);
    sa_ss_scan();
}
static void boot(void)
{
    web_nor_erase();
    web_boot();
    for (int i = 0; i < 400; ++i) web_render(128);
    sa_ss_scan();                                            /* (web_boot starts it once: the flash read again, as a
                                                              * restart does) */
}
int main(void)
{
    static uint8_t was[sizeof nor];
    boot();
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < SV_SESS; ++k) {
            band(k, (uint32_t)(r * 50 + k + 1));
            CHECK(sa_ss_save(k), "save %d of session %d", r + 1, k + 1);
            for (int q = 0; q < (r ? SV_SESS : k + 1); ++q) same(q, "a save each");
        }
    static sa_ss_pk w;
    band(0, 9);
    sa_ss_pack(&w, 0);
    printf("sessions: a full one %u of %u bytes\n", (unsigned)w.n, (unsigned)(SA_SS_COPY - SA_SS_DATA2));
    boot();                                                  /* 0.8.1 loses one: 1 to 3 saved twice each */
    for (int r = 0; r < 2; ++r) for (int k = 0; k < 3; ++k) { band(k, (uint32_t)(r * 5 + k) + 30u); old_save(k); }
    int hurt = 0;
    for (int k = 0; k < 3; ++k) {
        CHECK(sa_ss_load(k), "0.8.1's session %d: not loaded", k + 1);
        hurt += sa_ss_mended;
        CHECK(!memcmp(&sa_next, &want[k], sizeof sa_next), "mended session %d's groove", k + 1);
        sa_settings e = bank[k][SV_SETS - 1];
        if (sa_ss_mended) memset((uint8_t *)&e + 1360 - 44, 0, 44);
        CHECK(!memcmp(sa_bank, bank[k], (SV_SETS - 1) * sizeof e), "mended session %d's patterns 1 to 7", k + 1);
        CHECK(!memcmp(&sa_bank[SV_SETS - 1], &e, sizeof e), "mended session %d's pattern 8", k + 1);
    }
    CHECK(hurt && sa_ss_load(1) && sa_ss_mended, "none hurt: this test tests nothing");
    sa_g.s = want[1];
    CHECK(sa_ss_save(1) && sa_ss_load(1) && !sa_ss_mended, "session 2 saved again: whole");
    boot();                                                  /* (0.8.1's, then an update) */
    for (int k = SV_SESS - 1; k >= 0; --k) { band(k, (uint32_t)k + 60u); old_save(k); }
    for (int k = 0; k < SV_SESS; ++k) same(k, "as 0.8.1 saved them");
    for (int r = 0; r < 2; ++r)
        for (int k = 0; k < SV_SESS; ++k) {
            band(k, (uint32_t)(r * 9 + k) + 200u);
            CHECK(sa_ss_save(k), "a save over 0.8.1's session %d", k + 1);
            for (int q = 0; q < SV_SESS; ++q) same(q, "0.8.1's beside new ones");
        }
    for (int k = 0; k < 2; ++k) {                            /* saved while playing, one after the other: stopped, there at once */
        band(k, (uint32_t)k + 900u);
        sa_play(&sa_g, true);
        web_render(128);
        want[k] = sa_g.s;
        sa_set_do(SV_SA_SSAVE, k);
        CHECK(!sa_g.playing, "SAVE stops the band");
        same(k, "saved while playing");
    }
    {   /* (0.9.3) COMPOSE takes MY CHORDS along, in the new key; OFF: the CHORDS step on I V VI IV; EMPTY: OFF, not by hand */
        static sa_settings z;
        sa_harm *h = &sa_g.s.harm;
        h->key = 2; h->prog = SA_PROG_MY; h->myn = 2; h->my[0] = 0x12; h->my[1] = 0x3B;
        sa_g.ed_harm = *h;
        sv_wiz_open(&sa_u, 1);
        CHECK(sa_u.wz_prog == SA_PROG_MY, "COMPOSE: MY CHORDS (%d)", sa_u.wz_prog);
        sa_u.wz_key = 1;
        sa_set_do(SV_SA_COMPOSE, 0);
        z = sa_g.s;                                          /* (stopped: in at once) */
        CHECK(z.harm.prog == SA_PROG_MY && z.harm.myn == 2 && z.harm.my[0] == 0x11 && z.harm.my[1] == 0x3A && !z.ch_grow, "MY CHORDS a semitone down (%d %d %x %x)", z.harm.prog, z.harm.myn, z.harm.my[0], z.harm.my[1]);
        h->prog = 0;
        sv_wiz_open(&sa_u, 1);
        CHECK(sa_u.wz_prog == 5, "from OFF: I V VI IV");
        sa_set_do(SV_SA_EMPTY, 0);
        CHECK(sa_g.s.harm.prog == 0 && sa_g.s.ch_grow, "EMPTY: OFF, chords may come");
        sa_g.s.ch_grow = 1;
        sv_goto(&sa_u, SV_PG_KEY);
        sa_u.key2 = sa_u.key3 = false;
        sv_knob(&sa_u, SV_K3, 1);
        CHECK(!sa_g.s.ch_grow, "CHORDS turned: yours");
    }
    memcpy(was, nor, sizeof nor);                            /* one that cannot fit: refused, the flash as it was */
    for (int j = -1; j < SV_SETS; ++j)
        for (uint32_t i = 0, x = 99u + (uint32_t)j; i < sizeof(sa_settings); ++i) {
            x = x * 1664525u + 1013904223u;
            ((uint8_t *)(j < 0 ? &sa_g.s : &sa_bank[j]))[i] = (uint8_t)((x >> 24) | 1u);
        }
    CHECK(!sa_ss_save(0) && !memcmp(was, nor, sizeof nor), "too long: refused, nothing written");
    if (!fails) puts("sa_sess_test: all passed");
    return fails != 0;
}
