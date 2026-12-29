#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Overfall FM's host tests: the generated files up to date (the splash), the layer engine strict about
# warnings and single precision and its own tests (tests/sa_layer_test.c), the screen and its layout lint
# (tests/sa_ui_test.sh).
#   sh tests/sa_tests.sh        (exit 0: all passed)
set -eu
mkdir -p build/host
python3 tools/sa_logo.py --check
# The Firmware Hub's card: fmhub.json and its picture within the hub's rules (docs/HUB.md)
python3 tests/sa_hub_test.py
cc -std=c11 -O2 -Wall -Wextra -Wshadow -Wdouble-promotion -Werror -Ifirmware/src -c firmware/src/sa_layer.c \
   -o build/host/sa_layer.o
cc -std=c11 -O2 -Wall -Wextra -Wshadow -Wdouble-promotion -Werror -DTUNA_FREESTANDING=1 -ffreestanding -Ifirmware/src \
   -c firmware/src/sa_layer.c -o build/host/sa_layer_fs.o
cc -std=c11 -O2 -Wall -Ifirmware/src -o build/host/sa_layer_test tests/sa_layer_test.c firmware/src/sa_layer.c -lm
build/host/sa_layer_test
# Overfall's drum kits (sa_ofdrum.c): every kit and drum sounds, stays in range and rings out
cc -std=c11 -O2 -Wall -Wextra -Wshadow -Wdouble-promotion -Werror -o build/host/sa_ofdrum_test tests/sa_ofdrum_test.c -lm
build/host/sa_ofdrum_test
# Siren Space (sa_space.c): placed, moved, finite
cc -std=c11 -O2 -Wall -Wextra -Wshadow -Werror -o build/host/sa_space_test tests/sa_space_test.c -lm
build/host/sa_space_test
# (Overfall FM) Overfall's synths (sa_ofsynth.c): every sound sounds, stays in range, ends when let go
[ -f build/gen/sa_ofwt.h ] || python3 tools/gen_of_wavetables.py build/gen/sa_ofwt.h
cc -std=c11 -O2 -Wall -Wextra -Wshadow -Werror -Ibuild/gen -o build/host/sa_ofsynth_test tests/sa_ofsynth_test.c -lm
build/host/sa_ofsynth_test
# the identity over USB: short for M-VAVE's updater, whole for the installer page (sa_ota.h, web/fm1ota.js)
if command -v node >/dev/null; then
    OT="cc -std=gnu11 -O2 -w tests/sa_ota_id_test.c -o build/host/sa_ota_id"
    $OT
    ${OT}_old -DOLD '-DSA_ID_SHORT="FM-1_47683735"'
    ${OT}_old_stock -DOLD '-DSA_ID_SHORT="FM-1_016"'
    node tests/sa_ota_id_test.mjs build/host/sa_ota_id build/host/sa_ota_id_old
fi
# (0.8.2) the sessions on the emulator's flash: none touches another, 0.8.1's stay readable
[ -f build/gen/felucca_tables.h ] || python3 -c "import sys; sys.argv=['x']; sys.path.insert(0,'tools'); import build; build.generate()"
cc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 '-DFELUCCA_VERSION="test"' -Ibuild/gen -Ifirmware/src \
   -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_sess_test tests/sa_sess_test.c \
   firmware/src/sa_layer.c -lm
build/host/sa_sess_test
# no libc on the FM-1: its calls found here, not by CI's linker (the comments left out)
for f in firmware/src/sa_*.c firmware/src/sa_*.h; do sed -e 's:/\*.*::' -e 's:^ *\* .*::' "$f" | grep -nE '(^|[^A-Za-z0-9_])(str(len|cmp|ncmp|cpy|ncpy|cat|chr|str|tol)|s?n?printf|puts|malloc|calloc|free|qsort|abs|labs|rand|sinf?|cosf?|expf?|powf?|logf?|sqrtf?|fabsf?|floorf?|fmodf?)[ ]*\(' | sed "s:^:$f\::"; done > build/host/libc.txt
if [ -s build/host/libc.txt ]; then cat build/host/libc.txt; echo "FAIL: libc called in the firmware"; exit 1; fi
# (0.9) MINE
cc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 '-DFELUCCA_VERSION="test"' -Ibuild/gen -Ifirmware/src \
   -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_mine_test tests/sa_mine_test.c \
   firmware/src/sa_layer.c -lm
build/host/sa_mine_test
# (0.9) the LFO a track
cc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 '-DFELUCCA_VERSION="test"' -Ibuild/gen -Ifirmware/src \
   -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_lfo_test tests/sa_lfo_test.c \
   firmware/src/sa_layer.c -lm
build/host/sa_lfo_test
# (0.9) GLIDE: SOLO, POLY
cc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 '-DFELUCCA_VERSION="test"' -Ibuild/gen -Ifirmware/src \
   -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -o build/host/sa_glide_test tests/sa_glide_test.c \
   firmware/src/sa_layer.c -lm
build/host/sa_glide_test
# (Overfall FM) no direct call from the flash into RAM code (only CI links: the linker would stop there)
python3 tests/sa_flashcall_test.py
sh tests/sa_ui_test.sh build/sa_ui
echo "sa_tests: all passed"
