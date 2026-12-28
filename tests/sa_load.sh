#!/bin/sh
# Overfall FM – the load model (voice.c lm_load, the FM-1's costs from DIAG's BENCH) over THE DEMO and every style in
# the emulator: each one's top load a half, how often over the cap, the notes held back. Fails if any goes over 100 %.
set -e
cd "$(dirname "$0")/.."
V=$(sed -n 's/^#define FELUCCA_VERSION "\(.*\)".*/\1/p' firmware/src/felucca.c | head -1)
mkdir -p build/host
[ -f build/gen/felucca_tables.h ] || python3 -c "import sys; sys.argv=['x']; sys.path.insert(0,'tools'); import build; build.generate()"
cc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 "-DFELUCCA_VERSION=\"$V\"" -Ibuild/gen -Ifirmware/src \
   -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_load web/emu/sa_web.c \
   firmware/src/sa_layer.c tools/sa_load.c -lm
build/host/sa_load | tee build/host/sa_load.txt
if grep -q "OVER 100" build/host/sa_load.txt; then echo "sa_load: OVER 100 % somewhere"; exit 1; fi
echo "sa_load: all under 100 %"
