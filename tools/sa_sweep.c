/* SPDX-License-Identifier: GPL-3.0-only
 * Overfall FM's settings sweep (host): every knob on every page a player reaches, turned to its lowest and then its
 * highest, the same groove played after each, and what changed measured: the whole difference, loudness, brightness,
 * stereo width, and the notes (how many, and whether they are the same notes). One line per knob and style, as CSV
 * (sa_sweep [STYLES [PAGE|ALL [ROLES]]]: the first STYLES of four, PAGE only; ROLES: CHORD a PAD, LEAD a PLUCK):
 *   style,page,track,knob,label,low,high,diff_db,loud_db,bright_db,width_db,notes_lo,notes_hi,same_notes
 * diff_db: the two takes' difference against the sound (0 dB: all of it changed; -40: a trace). */
#include "../web/emu/sa_web.c"
#include <math.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define SR 44100
#define SECS 8
#define N (SR * SECS)
static float *A_l, *A_r, *B_l, *B_r;   /* (shared with the takes' processes) */
static uint32_t notes_n, notes_h;

static void rend(float *l, float *r, int n)
{
    for (int i = 0; i < n; i += 512) {
        web_render(512);
        const float *ol = web_out_l(), *orr = web_out_r();
        for (int j = 0; j < 512 && i + j < n; ++j) {
            if (l) { l[i + j] = ol[j]; r[i + j] = orr[j]; }
        }
        for (uint32_t p; (p = web_midi_out_next()); )
            if (((p >> 8) & 0xF0u) == 0x90u && (p >> 24)) {
                notes_n++;
                notes_h = (notes_h ^ ((p >> 8) & 0xFFFFu)) * 16777619u;
            }
    }
}
static void press_b(int b) { web_buttons(1u << b); rend(0, 0, SR / 20); web_buttons(0); rend(0, 0, SR / 20); }

typedef struct { double rms, bright, width; } feat;
static feat features(const float *l, const float *r)
{
    double e = 0, hf = 0, m = 0, s = 0;
    for (int i = 1; i < N; ++i) {
        double a = 0.5 * (l[i] + r[i]), d = 0.5 * (l[i] - r[i]), dl = l[i] - l[i - 1];
        e += a * a;
        hf += dl * dl;
        m += a * a;
        s += d * d;
    }
    feat f = {10 * log10(e / N + 1e-12), 10 * log10((hf + 1e-12) / (e + 1e-12)), 10 * log10((s + 1e-12) / (m + 1e-12))};
    return f;
}

/* the groove again, from its start: stopped, the tails gone, the style's groove armed, played */
static int pad_pluck;                            /* (ROLES: the CHORD track a PAD, the LEAD track a PLUCK) */
static void fresh(int st, uint32_t seed)
{
    if (sa_g.playing) press_b(10);
    rend(0, 0, SR * 3);
    web_test_style((uint32_t)st, seed);
    rend(0, 0, SR / 4);
    if (pad_pluck) {                              /* (their sounds and parts as ADD TRACK would make them) */
        if (!sa_track_in(&sa_g, SA_TK_LEAD)) sa_track_add(&sa_g, SA_TK_LEAD, seed);
        sv_role_put(&sa_u, SA_TK_CHORD, SA_RO_PAD);
        sv_role_put(&sa_u, SA_TK_LEAD, SA_RO_PLUCK);
        sa_u.take[1 + SA_TK_CHORD] = sa_u.take[1 + SA_TK_LEAD] = 777u;
        sv_generate(&sa_u, SV_V_CHORD, true);
        sv_generate(&sa_u, SV_V_LEAD, true);
        sa_drop(&sa_g);
        rend(0, 0, SR / 4);
    }
}
static void play_take(float *l, float *r, uint32_t *nn, uint32_t *nh)
{
    press_b(10);
    rend(0, 0, SR);                                  /* (a second in: what a change waits for, in) */
    notes_n = 0;
    notes_h = 2166136261u;
    rend(l, r, N);
    *nn = notes_n;
    *nh = notes_h;
    press_b(10);
}

/* where a knob is: a track's page (view, page kind), HOME's GROOVE pages (home2), KEY, the MIXER's modes */
typedef struct { const char *page; int kind; int view; int a; } where;
enum { W_TRACK, W_HOME, W_KEY, W_MIXER };
static const char *VN[] = {"HOME", "LEAD", "CHORD", "BASS", "ARP", "SFX", "DRUMS"};   /* (SV_V_* order) */

static int go(const where *w)
{
    sa_ui *u = &sa_u;
    if (w->kind == W_TRACK) {
        if (!sa_track_in(&sa_g, sv_track_of_view(w->view))) return 0;
        sv_view(u, w->view);
        int p[SV_MAXPAGES], n = sv_pages(u, p), at = -1;
        for (int i = 0; i < n; ++i) if (p[i] == w->a) at = i;
        if (at < 0) return 0;
        u->fx = at;
    } else if (w->kind == W_HOME) {
        sv_view(u, SV_V_HOME);
        u->hsel = 0;
        u->home2 = w->a;
    } else if (w->kind == W_KEY) {
        sv_view(u, SV_V_HOME);
        u->page = SV_PG_KEY;
    } else {
        sv_view(u, SV_V_HOME);
        u->page = SV_PG_MIXER;
        u->mixmute = w->a;
        u->mix_off = SA_TK_BASS;
    }
    u->force = true;
    return 1;
}

static uint32_t *shared_n;                       /* (the take's notes, its card's value: back from its process) */
static char *shared_v;
static int compose_too;                          /* (FEEL: what it steers shows when the composer writes: the part
                                                 * written again, the same take, after the knob) */
static void take(int kn, int d, float *l, float *r, char *val, uint32_t *nn, uint32_t *nh)
{
    pid_t p = fork();
    if (p == 0) {
        sv_card c[4];
        int v = sa_u.view;
        sv_knob(&sa_u, SV_K1 + kn, d);
        memset(c, 0, sizeof c);
        sv_cards_of(&sa_u, c);
        snprintf(shared_v, 24, "%s", c[kn].val);
        if (compose_too && v != SV_V_HOME) {
            int t = 1 + sv_track_of_view(v);
            sa_u.take[t] = 12345u;
            sv_generate(&sa_u, v, true);
        }
        sa_drop(&sa_g);                          /* (what waits for SEQ: in, as a tap would) */
        sv_view(&sa_u, SV_V_HOME);
        play_take(l, r, &shared_n[0], &shared_n[1]);
        _exit(0);
    }
    waitpid(p, 0, 0);
    snprintf(val, 24, "%s", shared_v);
    *nn = shared_n[0];
    *nh = shared_n[1];
}

int main(int argc, char **argv)
{
    float *m = mmap(0, sizeof(float) * N * 4 + 64, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    A_l = m; A_r = m + N; B_l = m + 2 * N; B_r = m + 3 * N;
    shared_n = (uint32_t *)(m + 4 * N);
    shared_v = (char *)(shared_n + 4);
    static const char *const STY[] = {"HOUSE", "MELODIC EDM", "LO-FI", "TRAP"};
    static const where W[] = {
        {"TRACK", W_TRACK, SV_V_LEAD, SVP_TRACK}, {"SOUND", W_TRACK, SV_V_LEAD, SVP_HOME}, {"EFFECT", W_TRACK, SV_V_LEAD, SVP_EFFECT}, {"ARP", W_TRACK, SV_V_LEAD, SVP_ARP},
        {"GATE", W_TRACK, SV_V_LEAD, SVP_GATE}, {"SPACE", W_TRACK, SV_V_LEAD, SVP_SPACE}, {"MOVE", W_TRACK, SV_V_LEAD, SVP_MOVE},
        {"PUMP", W_TRACK, SV_V_LEAD, SVP_PUMP}, {"FEEL", W_TRACK, SV_V_LEAD, SVP_FEEL}, {"FEEL 2", W_TRACK, SV_V_LEAD, SVP_FEEL2},
        {"TRACK", W_TRACK, SV_V_CHORD, SVP_TRACK}, {"SOUND", W_TRACK, SV_V_CHORD, SVP_HOME}, {"EFFECT", W_TRACK, SV_V_CHORD, SVP_EFFECT}, {"ARP", W_TRACK, SV_V_CHORD, SVP_ARP},
        {"GATE", W_TRACK, SV_V_CHORD, SVP_GATE}, {"SPACE", W_TRACK, SV_V_CHORD, SVP_SPACE}, {"MOVE", W_TRACK, SV_V_CHORD, SVP_MOVE},
        {"PUMP", W_TRACK, SV_V_CHORD, SVP_PUMP}, {"FEEL", W_TRACK, SV_V_CHORD, SVP_FEEL}, {"FEEL 2", W_TRACK, SV_V_CHORD, SVP_FEEL2},
        {"TRACK", W_TRACK, SV_V_BASS, SVP_TRACK}, {"SOUND", W_TRACK, SV_V_BASS, SVP_HOME}, {"EFFECT", W_TRACK, SV_V_BASS, SVP_EFFECT}, {"ARP", W_TRACK, SV_V_BASS, SVP_ARP},
        {"GATE", W_TRACK, SV_V_BASS, SVP_GATE}, {"SPACE", W_TRACK, SV_V_BASS, SVP_SPACE}, {"MOVE", W_TRACK, SV_V_BASS, SVP_MOVE},
        {"PUMP", W_TRACK, SV_V_BASS, SVP_PUMP}, {"FEEL", W_TRACK, SV_V_BASS, SVP_FEEL}, {"FEEL 2", W_TRACK, SV_V_BASS, SVP_FEEL2},
        {"TRACK", W_TRACK, SV_V_DRUMS, SVP_HOME}, {"SOUND (KIT)", W_TRACK, SV_V_DRUMS, SVP_KIT}, {"EFFECT", W_TRACK, SV_V_DRUMS, SVP_EFFECT}, {"SPACE", W_TRACK, SV_V_DRUMS, SVP_SPACE},
        {"MOVE", W_TRACK, SV_V_DRUMS, SVP_MOVE}, {"FEEL", W_TRACK, SV_V_DRUMS, SVP_FEEL}, {"FEEL 2", W_TRACK, SV_V_DRUMS, SVP_FEEL2},
        {"TRACK", W_TRACK, SV_V_ARP, SVP_TRACK}, {"SOUND", W_TRACK, SV_V_ARP, SVP_HOME}, {"ARP", W_TRACK, SV_V_ARP, SVP_ARP},
        {"GATE", W_TRACK, SV_V_ARP, SVP_GATE}, {"SPACE", W_TRACK, SV_V_ARP, SVP_SPACE}, {"PUMP", W_TRACK, SV_V_ARP, SVP_PUMP},
        {"FEEL", W_TRACK, SV_V_ARP, SVP_FEEL}, {"FEEL 2", W_TRACK, SV_V_ARP, SVP_FEEL2},
        {"TRACK", W_TRACK, SV_V_SFX, SVP_TRACK}, {"SOUND", W_TRACK, SV_V_SFX, SVP_HOME}, {"SPACE", W_TRACK, SV_V_SFX, SVP_SPACE},
        {"PUMP", W_TRACK, SV_V_SFX, SVP_PUMP}, {"FEEL", W_TRACK, SV_V_SFX, SVP_FEEL},
        {"HOME 1", W_HOME, 0, 0}, {"HOME 2", W_HOME, 0, 1}, {"HOME 3", W_HOME, 0, 2}, {"KEY", W_KEY, 0, 0},
        {"MIXER", W_MIXER, 0, 0}, {"MIXER 2", W_MIXER, 0, 1}, {"MIXER 3", W_MIXER, 0, 2}, {"LIVE", W_MIXER, 0, 4},
    };
    int nst = argc > 1 ? atoi(argv[1]) : 4;
    pad_pluck = argc > 3 && !strcmp(argv[3], "ROLES");
    web_nor_erase();
    web_boot();
    rend(0, 0, SR * 3);
    press_b(6);                                      /* (past the start page) */
    web_usb_host(1);
    printf("style,page,track,knob,label,low,high,diff_db,loud_db,bright_db,width_db,notes_lo,notes_hi,same_notes\n");
    for (int si = 0; si < nst; ++si) {
        int st = 0;
        for (uint32_t k = 0; k < web_style_count(); ++k) if (!strcmp(web_style_name(k), STY[si])) st = (int)k;
        fresh(st, 4242u + (uint32_t)si);
        for (unsigned wi = 0; wi < sizeof W / sizeof W[0]; ++wi)
            for (int kn = 0; kn < 4; ++kn) {
                if (argc > 2 && strcmp(argv[2], "ALL") && strcmp(W[wi].page, argv[2])) break;
                if (pad_pluck && W[wi].kind == W_TRACK && W[wi].view != SV_V_CHORD && W[wi].view != SV_V_LEAD) break;   /* (a page named: that one only) */
                char lab[16], lo[24], hi[24];
                uint32_t nlo, hlo, nhi, hhi;
                /* each take in its own process, forked from the same moment: the same state to the last sample (an
                 * LFO's phase, a voice's, the tails), so what differs is the knob's alone */
                int ok = go(&W[wi]);
                sv_view(&sa_u, SV_V_HOME);
                if (!ok) break;
                go(&W[wi]);
                sv_card c[4];
                memset(c, 0, sizeof c);
                sv_cards_of(&sa_u, c);
                if (!c[kn].label[0] || c[kn].off) continue;
                snprintf(lab, sizeof lab, "%s", c[kn].label);
                if (!strcmp(lab, "MUTE") || !strcmp(lab, "INSTR") || !strcmp(lab, "TYPE")) continue;
                compose_too = !strncmp(W[wi].page, "FEEL", 4);
                take(kn, -200, A_l, A_r, lo, &nlo, &hlo);
                take(kn, 200, B_l, B_r, hi, &nhi, &hhi);
                sv_view(&sa_u, SV_V_HOME);
                if (!strcmp(lo, hi)) continue;       /* (a knob that does not turn here) */
                double d = 0, e = 0;
                for (int i = 0; i < N; ++i) {
                    double x = A_l[i] - B_l[i], y = A_r[i] - B_r[i];
                    d += x * x + y * y;
                    e += A_l[i] * A_l[i] + A_r[i] * A_r[i] + B_l[i] * B_l[i] + B_r[i] * B_r[i];
                }
                feat fa = features(A_l, A_r), fb = features(B_l, B_r);
                const char *tv = W[wi].kind == W_TRACK ? VN[W[wi].view] : "GROOVE";
                printf("%s,%s,%s,%d,%s,%s,%s,%.1f,%.1f,%.1f,%.1f,%u,%u,%d\n", STY[si], W[wi].page, tv, kn + 1, lab, lo, hi,
                       10 * log10(2 * d / (e + 1e-12) + 1e-12), fb.rms - fa.rms, fb.bright - fa.bright, fb.width - fa.width,
                       nlo, nhi, hlo == hhi);
                fflush(stdout);
            }
    }
    return 0;
}
