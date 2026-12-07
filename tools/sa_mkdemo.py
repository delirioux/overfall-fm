#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""THE DEMO's notes for Overfall FM, taken from Overfall's own demo song (songs/OVERFALL_DEMO_TOUR.overfall): its song
of patterns (the slots and repeats), each pattern's key, scale, meter, tempo, chords (the progression's degree a bar and
how rich), kit and sounds, and every lane's notes, step by step, written to firmware/src/sa_demo_notes.h for the demo
player (sa_fw.c).

  tools/sa_mkdemo.py [OVERFALL_DIR]        default: ../overfall (github.com/delirioux/overfall)

The song file is read with Overfall's own structures (of_core.h, compiled here on the host against stand-ins for the
VIBE SDK's headers); the library sounds' names come from tools/gen_of_sounds.py's program (Overfall's lib_init).
Overfall's lanes onto Overfall FM's tracks: DRUMS and PERC onto the drum rows (a voice a row: the hats closed in HATS,
the open one in PERC when that is free), BASS, LEAD; CHORD the CHORDS lane (else the PAD); SFX the PAD when CHORDS took
CHORD (else the TEXTURE); ARP the PLUCK, with its arpeggiator. A step of two or more notes on CHORD, SFX or ARP: the
whole chord (the bar's degree, as rich as the pattern's CHORDS); one note: that note. LEAD keeps its top note, BASS
its lowest. A note's length in sixteenths; loud ones (velocity 100 and up) accented. Kept small: each bar once (a
repeated one, the key change's, the XFADEs' kept once), the notes from the key's C, two bytes a note.
"""
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
OFROOT = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT.parent / "overfall")
OF = OFROOT / "overfall"
SONG = OFROOT / "songs" / "OVERFALL_DEMO_TOUR.overfall"
OUT = ROOT / "firmware" / "src" / "sa_demo_notes.h"

# ---- the song file: "OVFSONG1", a count, then (name, size, bytes) a file
raw = SONG.read_bytes()
assert raw[:8] == b"OVFSONG1"
files, p = {}, 12
for _ in range(struct.unpack_from("<I", raw, 8)[0]):
    n = raw[p]; name = raw[p + 1:p + 1 + n].decode(); p += 1 + n
    sz = struct.unpack_from("<I", raw, p)[0]; p += 4
    files[name] = raw[p:p + sz]; p += sz

DUMP = r"""
#include <stdio.h>
#include "of_core.h"
static of_pat P;
int main(int argc, char **argv)
{
  for (int k = 1; k < argc; k++) {
    FILE *f = fopen(argv[k], "rb"); if (!f || fread(&P, 1, sizeof P, f) != sizeof P) return 1; fclose(f);
    if (!P.used) continue;
    of_harmony *h = &P.h;
    printf("PAT %d %d %d %d %d %d %d %g", k - 1, P.bars, h->root, h->scale, h->plen, h->sevenths, h->meter1, h->bpm);
    for (int b = 0; b < OF_MAXBARS; b++) printf(" %d", h->prog[b]);
    printf("\n");
    for (int i = 0; i < OF_LAYERS; i++) {
      of_layer *L = &P.L[i];
      if (!L->role) continue;
      printf("LANE %d %d %d %d %d %d %d %g\n", L->role, L->preset, L->bars, L->arp_on, L->arp_mode, L->arp_rate, L->arp_oct, L->arp_len);
      for (int s = 0; s < OF_STEPS * L->bars && s < OF_STEPS * OF_MAXBARS; s++) {
        of_step *st = &L->part[s];
        if (!st->n) continue;
        printf("STEP %d %d %d", s, st->vel, st->len);
        for (int j = 0; j < st->n && j < OF_POLY; j++) printf(" %d", st->note[j]);
        printf("\n");
      }
    }
  }
  return 0;
}
"""

with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    (d / "stub").mkdir()
    for h in ("vibe.h", "vibe_dsp.h"):
        (d / "stub" / h).write_text("#pragma once\n#include <stdint.h>\n#include <string.h>\n#include <math.h>\n")
    pats = []
    for k in range(16):
        f = d / f"p{k}"
        f.write_bytes(files[f"p{k}"])
        pats.append(str(f))
    (d / "dump.c").write_text(DUMP)
    (d / "glue.c").write_text("int VIBE_RELEASE; void *kit_slice(void) { return 0; }\n")   # (named, not used)
    subprocess.run(["cc", "-w", "-O1", "-I", str(d / "stub"), "-I", str(OF), "-o", str(d / "dump"), str(d / "dump.c"),
                    str(d / "glue.c"), "-lm"], check=True)
    dump = subprocess.run([str(d / "dump")] + pats, check=True, capture_output=True, text=True).stdout

# ---- the sounds' names: Overfall's PRESET (of_synth.h), its library (lib_init, by tools/gen_of_sounds.py's program)
syn = (OF / "of_synth.h").read_text()
i0 = syn.index("static const of_preset PRESET[] = {")
PRESET = re.findall(r'\{\s*"([^"]+)"', syn[i0:syn.index("\n};", i0)])
g = (ROOT / "tools" / "gen_of_sounds.py").read_text()
g = g[:g.index("seen, out = set(), []")]
g = g.replace("for (int i = 0; i < N_PRESET; i++) put(PRESET[i].name, PRESET[i].roles, &PRESET[i].patch);", "")
g = g.replace("for (int i = 0; i < (int)(sizeof DSN / sizeof DSN[0]); i++) put(DSN[i].name, DSN[i].roles, &DSN[i].patch);",
              'for (int i = 0; i < (int)(sizeof DSN / sizeof DSN[0]); i++) printf("DSN %d %s\\n", i, DSN[i].name);')
g = g.replace("for (int i = 0; i < gen_n; i++) put(GEN[i].name, GEN[i].roles, &GEN[i].patch);",
              'for (int i = 0; i < gen_n; i++) printf("GEN %d %s\\n", i, GEN[i].name);')
env = {"__name__": "sa_mkdemo_names", "__file__": str(ROOT / "tools" / "gen_of_sounds.py")}
sys.argv = [sys.argv[0], str(OFROOT)]
exec(compile(g, "gen_of_sounds", "exec"), env)
GEN, DSN = {}, {}
for ln in env["rows"].splitlines():
    t, i, n = ln.split(" ", 2)
    (GEN if t == "GEN" else DSN)[int(i)] = n
N_USOUND, N_GEN = 32, 240                            # (of_synth.h, of_lib.h)
SND_GEN = 128 + N_USOUND
SND_DSN = SND_GEN + N_GEN


def snd(i):
    return PRESET[i] if i < len(PRESET) else GEN.get(i - SND_GEN) if SND_GEN <= i < SND_DSN else DSN.get(i - SND_DSN)


have = set(re.findall(r'^OFS\("([^"]*)"', (ROOT / "firmware" / "src" / "sa_ofsounds.inc").read_text(), re.M))
KITS = ["TIGHT KIT", "BOOM KIT", "CLUB KIT", "SOFT KIT", "RHYTHM BOX", "TECHNO KIT", "LO-FI KIT", "DISCO KIT", "TRAP KIT",
        "SESSION DRUMS", "JAZZ BRUSHES", "BIG BAND KIT", "MARCHING KIT", "FEATHER KIT", "LOUNGE KIT", "METAL KIT"]

# ---- the patterns
R_DRUMS, R_BASS, R_CHORDS, R_PAD, R_LEAD, R_PLUCK, R_PERC, R_TEXTURE = 1, 2, 3, 4, 5, 6, 7, 8
P, cur, lane = {}, None, None
for ln in dump.splitlines():
    f = ln.split()
    if f[0] == "PAT":
        k = int(f[1])
        cur = P[k] = dict(bars=int(f[2]), root=int(f[3]), scale=int(f[4]), plen=int(f[5]), sev=int(f[6]),
                          meter1=int(f[7]), bpm=float(f[8]), prog=[int(x) for x in f[9:25]], lanes=[])
    elif f[0] == "LANE":
        lane = dict(role=int(f[1]), preset=int(f[2]), bars=int(f[3]), arp=[int(x) for x in f[4:8]], alen=float(f[8]),
                    steps=[])
        cur["lanes"].append(lane)
    elif f[0] == "STEP":
        lane["steps"].append((int(f[1]), int(f[2]), int(f[3]), [int(x) for x in f[4:]]))

# the song: the "sg" file, its 16-byte head, then of_songc (n, loop, two spare, the slots: pattern, repeats)
sg = files["sg"][16:]
SLOTS = [(sg[4 + 2 * i], sg[5 + 2 * i]) for i in range(sg[0])]

SCALE = {0: "SA_SC_MAJOR", 1: "SA_SC_DORIAN", 2: "SA_SC_PHRYGIAN", 3: "SA_SC_LYDIAN", 5: "SA_SC_MINOR"}
METER = {0: "SA_MT_44", 1: "SA_MT_44", 5: "SA_MT_54", 6: "SA_MT_78A"}   # (meter1: MT_* + 1; 0 the session's: 4/4)
AMODE = ["SA_AR_UP", "SA_AR_DOWN", "SA_AR_UPDOWN", "SA_AR_RANDOM", "SA_AR_UP", "SA_AR_OFF"]
# a drum note (General MIDI, as Overfall's kits take them) -> the drum voice (sa_layer.h SA_DV_*) and its own row
DRUM = {35: ("KICK", "KICK"), 36: ("KICK", "KICK"), 37: ("RIM", "RIM"), 38: ("SNARE", "SNARE"), 40: ("SNARE", "SNARE"),
        39: ("CLAP", "CLAP"), 42: ("HAT", "HATS"), 44: ("HAT", "HATS"), 46: ("OPEN", "HATS"), 41: ("LOTOM", "TOMS"),
        43: ("LOTOM", "TOMS"), 45: ("TOM", "TOMS"), 47: ("TOM", "TOMS"), 48: ("TOM", "TOMS"), 50: ("TOM", "TOMS"),
        49: ("TAMB", "PERC"), 57: ("TAMB", "PERC"), 51: ("SHAKER", "PERC"), 59: ("SHAKER", "PERC"),
        54: ("TAMB", "PERC"), 56: ("COWBELL", "PERC"), 60: ("BONGO", "PERC"), 61: ("BONGO", "PERC"),
        62: ("CONGA", "PERC"), 63: ("CONGA", "PERC"), 64: ("CONGA", "PERC"), 69: ("CABASA", "PERC"),
        70: ("SHAKER", "PERC"), 75: ("CLAVE", "RIM"), 76: ("WOOD", "PERC"), 77: ("WOOD", "PERC")}
ROWS = ["KICK", "SNARE", "CLAP", "HATS", "TOMS", "RIM", "PERC"]
DVS = ["KICK", "SNARE", "CLAP", "HAT", "OPEN", "RIDE", "CRASH", "RIM", "TOM", "LOTOM", "CONGA", "COWBELL", "CLAVE",
       "SHAKER", "TAMB", "BONGO", "WOOD", "CABASA", "ZAP"]                 # (sa_layer.h SA_DV_*)
TRK = ["LEAD", "CHORD", "BASS", "ARP", "SFX", "DRUMS"]

ev, pats = [], []
BARS, bar_id = [], {}                                # the bars, each once (a lane's bars: their numbers)


def bar_of(evs):
    """a bar's events (step, note byte, flags), kept once: its number"""
    key = tuple(sorted(evs))
    if key not in bar_id:
        bar_id[key] = len(BARS)
        BARS.append(key)
    return bar_id[key]


for k in sorted({pt for pt, _ in SLOTS}):
    pt = P[k]
    by = {}
    for ln in pt["lanes"]:
        by.setdefault(ln["role"], ln)
    t = {}
    if R_BASS in by: t["BASS"] = by[R_BASS]
    if R_LEAD in by: t["LEAD"] = by[R_LEAD]
    if R_CHORDS in by:
        t["CHORD"] = by[R_CHORDS]
        if R_PAD in by: t["SFX"] = by[R_PAD]
    elif R_PAD in by: t["CHORD"] = by[R_PAD]
    if "SFX" not in t and R_TEXTURE in by: t["SFX"] = by[R_TEXTURE]
    if R_PLUCK in by: t["ARP"] = by[R_PLUCK]
    names = []
    for tr in TRK[:5]:
        n = snd(t[tr]["preset"]) if tr in t else None
        assert n is None or n in have, f"pattern {k}: {tr}'s {n} is not one of Overfall FM's sounds"
        names.append(n)
    kit = snd(by[R_DRUMS]["preset"]) if R_DRUMS in by else "TIGHT KIT"
    lanes = []
    key = pt["root"]
    for tr in TRK[:5]:
        L = t.get(tr)
        per = [[] for _ in range(L["bars"] if L else 1)]
        if L:
            chordy = tr in ("CHORD", "SFX", "ARP")
            for s, vel, ln, notes in L["steps"]:
                if chordy and len(notes) >= 2: n = 0     # (0: the whole chord; a note: above the key's C, + 1)
                elif tr == "BASS": n = min(notes) - key + 1
                else: n = max(notes) - key + 1
                assert 0 <= n <= 255
                per[(s // 16) % len(per)].append((s % 16, n, (max(1, min(16, (ln + 3) // 4)) - 1) | (0x10 if vel >= 100 else 0)))
        lanes.append([bar_of(b) for b in per])
    # the drums: a voice a row, the busiest first where two want one row
    hits = {}
    dbars = 1
    for role in (R_DRUMS, R_PERC):
        L = by.get(role)
        if not L: continue
        dbars = max(dbars, L["bars"])
        for s, vel, ln, notes in L["steps"]:
            for n in notes:
                if n in DRUM: hits.setdefault(DRUM[n], []).append((s, vel))
    row_of, used = {}, set()
    for (dv, row), hs in sorted(hits.items(), key=lambda kv: -len(kv[1])):
        want = [row] + [r for r in ("PERC", "RIM", "TOMS", "CLAP") if r != row]
        free = [r for r in want if r not in used]
        if not free: continue
        if dv in [d for d, _ in row_of.values()]: continue
        r = free[0]; used.add(r); row_of[(dv, row)] = (dv, r)
    per = [[] for _ in range(dbars)]
    for hk, hs in hits.items():
        if hk not in row_of: continue
        dv, r = row_of[hk]
        for s, vel in hs:
            per[(s // 16) % dbars].append((s % 16, ROWS.index(r) << 5 | DVS.index(dv), 0x10 if vel >= 100 else 0))
    lanes.append([bar_of(b) for b in per])
    a = t["ARP"]["arp"] if "ARP" in t else [0, 0, 3, 1]
    pad = next((i for i, tr in enumerate(TRK[:5]) if tr in t and t[tr]["role"] == R_PAD), 255)
    pats.append(dict(k=k, pad=pad, key=key, scale=SCALE.get(pt["scale"], "SA_SC_MINOR"),
                     meter=METER.get(pt["meter1"], "SA_MT_44"), bpm=int(round(pt["bpm"])), bars=pt["bars"],
                     chx=min(2, pt["sev"]), kit=KITS.index(kit), prog=pt["prog"], plen=pt["plen"] or 4, names=names,
                     arp=a, agate=int(round((t["ARP"]["alen"] if "ARP" in t else 0.5) * 100)) or 50, lanes=lanes))

# the bars' events in a row (a bar: SA_DM_BAR0[b] .. SA_DM_BAR0[b + 1]), two bytes each, the accents a bit each
BAR0, EV = [], []
for b in BARS:
    BAR0.append(len(EV))
    for st, n, fl in b:
        EV.append((st << 4 | (fl & 0x0F), n, fl >> 4))
BAR0.append(len(EV))
LBAR = []                                            # the lanes' bars in a row: each lane's first, how many
for pt in pats:
    ln2 = []
    for bl in pt["lanes"]:
        for per in (1, 2, 4):                        # (a lane that repeats itself: its shortest loop)
            if len(bl) % per == 0 and all(bl[i] == bl[i % per] for i in range(len(bl))):
                bl = bl[:per]
                break
        ln2.append((len(LBAR), len(bl)))
        LBAR.extend(bl)
    pt["lanes"] = ln2

o = ["/* SPDX-License-Identifier: GPL-3.0-only */",
     "/* THE DEMO's notes: Overfall's demo song (github.com/delirioux/overfall songs/OVERFALL_DEMO_TOUR.overfall), its",
     " * patterns' notes and chords as Overfall wrote them, for the demo player (sa_fw.c). Made by tools/sa_mkdemo.py: do",
     " * not edit, run the tool on an Overfall checkout. */",
     "#ifndef SA_DEMO_NOTES_H", "#define SA_DEMO_NOTES_H",
     "/* the bars, each once (a repeated bar, the key change's, the XFADEs': kept once): bar b's events after those of the bars",
     " * before it (SA_DM_BARN: how many), each sl: step << 4 | length - 1 (sixteenths), n: the note + 1 above the key's C (0: the",
     " * whole chord; drums: row << 5 | voice); SA_DM_ACC an event's bit: accented */",
     "typedef struct { uint8_t sl, n; } sa_dmev;"]
o.append(f"static const sa_dmev SA_DM_EV[{len(EV)}] = {{")
for i in range(0, len(EV), 12):
    o.append("    " + " ".join(f"{{{a_}, {b_}}}," for a_, b_, _ in EV[i:i + 12]))
o.append("};")
bits = bytearray((len(EV) + 7) // 8)
for i, (_, _, f) in enumerate(EV):
    if f: bits[i >> 3] |= 1 << (i & 7)
o.append(f"static const uint8_t SA_DM_ACC[{len(bits)}] = {{")
for i in range(0, len(bits), 24): o.append("    " + ", ".join(str(x) for x in bits[i:i + 24]) + ",")
o.append("};")
NB = [BAR0[i + 1] - BAR0[i] for i in range(len(BARS))]
assert max(NB) < 256
o.append(f"static const uint8_t SA_DM_BARN[{len(NB)}] = {{  /* a bar's events: how many (they follow each other) */")
for i in range(0, len(NB), 24): o.append("    " + ", ".join(str(x) for x in NB[i:i + 24]) + ",")
o.append("};")
o.append(f"static const uint8_t SA_DM_LBAR[{len(LBAR)}] = {{  /* the lanes' bars: a bar's number each */")
for i in range(0, len(LBAR), 24): o.append("    " + ", ".join(str(x) for x in LBAR[i:i + 24]) + ",")
o.append("};")
o += ["/* a lane: its bars in SA_DM_LBAR (the first, how many: it loops); LEAD CHORD BASS ARP SFX DRUMS */",
      "typedef struct { uint16_t b0; uint8_t bars; } sa_dmln;",
      "typedef struct {",
      "    uint8_t key, scale, meter, bpm, bars, chx, kit, plen, pad;   /* pad: the track holding the PAD (LEAD 0 .. SFX 4;",
      "                                                     * 255 none) */",
      "    uint8_t prog[16];                               /* a bar's chord: its degree in the scale */",
      "    const char *snd[5];                             /* LEAD CHORD BASS ARP SFX (0: not in it) */",
      "    uint8_t amode, arate, arange, agate;            /* ARP's arpeggiator (amode SA_AR_OFF: its notes as written) */",
      "    sa_dmln ln[6];",
      "} sa_dmpat;"]
o.append(f"static const sa_dmpat SA_DM_PAT[{len(pats)}] = {{")
for pt in pats:
    nm = ", ".join(f'"{n}"' if n else "0" for n in pt["names"])
    a_ = pt["arp"]
    am = AMODE[a_[1]] if a_[0] else "SA_AR_OFF"
    o.append(f"    {{{pt['key']}, {pt['scale']}, {pt['meter']}, {pt['bpm']}, {pt['bars']}, {pt['chx']}, {pt['kit']}, "
             f"{pt['plen']}, {pt['pad']}, {{{', '.join(map(str, pt['prog']))}}},")
    o.append(f"     {{{nm}}}, {am}, {a_[2]}, {max(1, a_[3])}, {pt['agate']},")
    o.append("     {" + ", ".join(f"{{{b0}, {n}}}" for b0, n in pt["lanes"]) + f"}}}},   /* Overfall's pattern {pt['k']} */")
o.append("};")
idx = {pt["k"]: i for i, pt in enumerate(pats)}
o.append("/* the song: a pattern (SA_DM_PAT's), played this many times */")
o.append(f"static const uint8_t SA_DM_SONG[{len(SLOTS)}][2] = {{" + ", ".join(f"{{{idx[pt]}, {r}}}" for pt, r in SLOTS) + "};")
o.append("#endif")
OUT.write_text("\n".join(o) + "\n")
size = 2 * len(EV) + len(bits) + len(BARS) + len(LBAR)
print(f"{len(pats)} patterns, {len(SLOTS)} slots, {len(BARS)} bars ({len(EV)} notes), {size} bytes of notes -> {OUT}")
