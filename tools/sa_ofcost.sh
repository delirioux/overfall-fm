#!/bin/sh
# Overfall FM – each of Overfall's sounds' cost for LIFEGUARD: tools/sa_ofcost.c under callgrind (a voice's share of the
# instructions, its attack past), as a ratio to the middle sound of its engine, in 32nds; the load model (voice.c)
# scales the engine's cost on the FM-1 (DIAG's BENCH) by it. Writes firmware/src/sa_ofcost.inc. Some two minutes.
#   Run it again when a sound changes much.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host/ofcost build/gen
[ -f build/gen/sa_ofwt.h ] || python3 tools/gen_of_wavetables.py build/gen/sa_ofwt.h
cc -O2 -std=c11 -w -Ibuild/gen -o build/host/ofcost/sa_ofcost tools/sa_ofcost.c -lm
rm -f build/host/ofcost/cg.out*
valgrind --tool=callgrind --collect-atstart=no --toggle-collect='work*' --callgrind-out-file=build/host/ofcost/cg.out \
    build/host/ofcost/sa_ofcost > build/host/ofcost/n.txt 2>/dev/null
python3 - <<'P'
import glob, re, statistics
n, frames = map(int, open('build/host/ofcost/n.txt').read().split())
c = {}
for f in glob.glob('build/host/ofcost/cg.out.*'):
    t = open(f).read()
    d = re.search(r'desc: Trigger: Client Request: P(\d+) V(\d)', t)
    if d: c[int(d[1]), int(d[2])] = int(re.search(r'^(?:totals|summary): (\d+)', t, re.M)[1])
eng = []
for f in ('sa_ofsounds.inc', 'sa_ofsounds_port.inc', 'sa_ofsounds_orch.inc'):
    eng += [re.search(r'OFE_(\w\w)', l)[1] for l in open('firmware/src/' + f) if l.startswith('OFS')]
assert len(eng) == n and len(c) == 2 * n
voice = [(c[i, 3] - c[i, 1]) / 2 for i in range(n)]
mid = {e: statistics.median(v for v, x in zip(voice, eng) if x == e) for e in set(eng)}
r = [max(16, min(255, round(32 * v / mid[e]))) for v, e in zip(voice, eng)]
rows = [', '.join(str(x) for x in r[i:i + 24]) for i in range(0, n, 24)]
open('firmware/src/sa_ofcost.inc', 'w').write(
    '/* SPDX-License-Identifier: GPL-3.0-only */\n'
    '/* (Overfall FM) each sound\'s cost a voice against the middle one of its engine, in 32nds (32: as much), in the\n'
    ' * sounds\' order: LIFEGUARD\'s load model (voice.c). Do not edit: tools/sa_ofcost.sh measures them */\n'
    + ',\n'.join(rows) + ',\n')
print('sa_ofcost.inc:', n, 'sounds, from', min(r), 'to', max(r), '32nds')
P
