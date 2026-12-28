#!/bin/sh
# Overfall FM's golden run (tools/sa_golden.c): every page and style, screen, sound and flash hashed, compared with
# tests/sa_golden.txt. For a clean-up that must change nothing. A change meant to show: sh tests/sa_golden.sh --update
set -e
cd "$(dirname "$0")/.."
V=$(sed -n 's/^#define FELUCCA_VERSION "\(.*\)".*/\1/p' firmware/src/felucca.c | head -1)
mkdir -p build/host
[ -f build/gen/felucca_tables.h ] || python3 -c "import sys; sys.argv=['x']; sys.path.insert(0,'tools'); import build; build.generate()"
cc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 "-DFELUCCA_VERSION=\"$V\"" -Ibuild/gen -Ifirmware/src \
   -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_golden web/emu/sa_web.c \
   firmware/src/sa_layer.c tools/sa_golden.c -lm
build/host/sa_golden > build/host/sa_golden.txt
if [ "$1" = --update ]; then
    cp build/host/sa_golden.txt tests/sa_golden.txt
    echo "sa_golden: tests/sa_golden.txt made again ($(wc -l < tests/sa_golden.txt) lines)"
elif diff tests/sa_golden.txt build/host/sa_golden.txt; then
    echo "sa_golden: the same ($(wc -l < tests/sa_golden.txt) lines)"
else
    echo "sa_golden: DIFFERENT (above: < before, > now)"
    exit 1
fi
