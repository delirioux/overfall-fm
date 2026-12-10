#!/bin/sh
# Overfall FM – the FM-1's time a half from the emulator's instructions (tools/sa_cycles.c under callgrind): every
# bar of THE DEMO and of every style (30 s each) as FM-1 percent on one core and on two (the load model's ratio), then
# each half of the highest bars of THE DEMO and the top styles. Slow (the counting): some 20 minutes.
set -e
cd "$(dirname "$0")/.."
V=$(sed -n 's/^#define FELUCCA_VERSION "\(.*\)".*/\1/p' firmware/src/felucca.c | head -1)
mkdir -p build/host/cyc
cc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 "-DFELUCCA_VERSION=\"$V\"" -Ibuild/gen -Ifirmware/src \
   -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_cycles tools/sa_cycles.c \
   firmware/src/sa_layer.c -lm
run() { rm -f build/host/cyc/cg.out*; valgrind --tool=callgrind --collect-atstart=no --toggle-collect=fm1_alnk0_irq \
        --callgrind-out-file=build/host/cyc/cg.out build/host/sa_cycles "$@" >/dev/null 2>&1; }
rows() {   # each dump: its kind, style, bar, halves, ratio, instructions
    for f in build/host/cyc/cg.out.*; do
        d=$(sed -n 's/^desc: Trigger: Client Request: //p' "$f"); t=$(sed -n 's/^totals: //p;s/^summary: //p' "$f" | head -1)
        echo "$d ${t:-0}"
    done | awk '{h=substr($4,2); if (h+0 > 0) print $1, substr($2,2), substr($3,2), h, substr($5,2), $6}'
}
pct() { awk '{ k = $6 / $4 / 1000.0; one = 2.3 + 0.2108 * k; two = one * $5 / 1000.0; print $2, $3, one, two }'; }
build/host/sa_cycles names > build/host/cyc/names.txt
nm() { if [ "$1" = -1 ]; then echo "THE DEMO"; else sed -n "s/^$1 //p" build/host/cyc/names.txt; fi; }
run
rows | pct > build/host/cyc/bars.txt
echo "== each style's highest bar (FM-1 % a half, average over the bar; its worst half some 15 % over)"
awk '{ if (!($1 in m) || $3 > m[$1]) { m[$1] = $3; b[$1] = $2; t[$1] = $4 } }
     END { for (s in m) printf "%s %d %.1f %.1f\n", s, b[s], m[s], t[s] }' build/host/cyc/bars.txt | sort -k3 -n -r \
     > build/host/cyc/top.txt
while read s b o t; do printf "%-18s bar %3d   one core %5.1f %%   two cores %5.1f %%\n" "$(nm "$s")" "$b" "$o" "$t"; done \
     < build/host/cyc/top.txt
echo "== the worst halves: THE DEMO's highest bar and the four highest styles', half by half"
( grep "^-1 " build/host/cyc/top.txt; grep -v "^-1 " build/host/cyc/top.txt | head -4 ) | while read s b o t; do
    run half "$s" "$b"
    rows | pct | awk -v s="$(nm "$s")" -v b="$b" '{ if ($3 > m1) m1 = $3; if ($4 > m2) m2 = $4; n++ }
        END { printf "%-18s bar %3d   %d halves   worst one core %5.1f %%   two cores %5.1f %%\n", s, b, n, m1, m2 }'
done
