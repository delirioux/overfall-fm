#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# OVERFALL FM in the browser: firmware/src/sa_fw.c and Overfall FM's modules on Felucca's browser build (web/emu/sa_web.c),
# compiled to WebAssembly, plus Felucca's page and worklet with Overfall FM's name on them (after Sill's).
#   web/emu/sa_build.sh   ->  build/sa_emu/{index.html, worklet.js, overfall-fm.wasm, overfall-fm-logo.png, fonts/}
# Needs build/gen (the generated headers: tools/build.py's generate step) and either Emscripten (emcc) or clang
# with wasm-ld and a WASI sysroot: WASI_SYSROOT=dir (include/wasm32-wasip1, lib/wasm32-wasip1 and
# lib/wasm32-unknown-wasip1/libclang_rt.builtins.a; the npm package @yowasp/clang carries one in
# gen/llvm-resources.tar; crt1-reactor.o gives the _initialize the worklet calls). The module has no imports the page must answer but WASI's, which the worklet stubs:
# nothing of Overfall FM's or Felucca's runtime reaches them.
set -e
cd "$(dirname "$0")/../.."
[ -f build/gen/felucca_tables.h ] || { echo "overfall-fm emu: build/gen first (tools/build.py generate)"; exit 1; }
VERSION=$(sed -n 's/^#define FELUCCA_VERSION "\([^"]*\)".*/\1/p' firmware/src/felucca.c)
DAV=$(sed -n 's/^#define SA_VERSION "\([^"]*\)".*/\1/p' firmware/src/sa_version.h)
OUT=build/sa_emu
mkdir -p "$OUT/fonts" "$OUT/obj"
MODS="sa_layer tuna_libm"
if command -v emcc >/dev/null 2>&1; then
    SRCS=""
    for m in $MODS; do SRCS="$SRCS firmware/src/$m.c"; done
    # shellcheck disable=SC2086
    emcc -O2 -ffp-contract=off -std=gnu99 -w -DFELUCCA_SLICE=0 "-DFELUCCA_VERSION=\"$VERSION\"" -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
        --no-entry -sSTANDALONE_WASM -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=33554432 -sFILESYSTEM=0 \
        -o "$OUT/overfall-fm.wasm" web/emu/sa_web.c $SRCS
else
    R=${WASI_SYSROOT:?"overfall-fm emu: no emcc; set WASI_SYSROOT to a WASI sysroot for clang"}
    SHIM="$OUT/shim"
    mkdir -p "$SHIM/sys"
    # (the host tests' fork / pipe / wait, which hostsim.c names and the browser never calls)
    printf '#pragma once\n#include <sys/types.h>\npid_t waitpid(pid_t, int *, int);\npid_t fork(void);\nint pipe(int[2]);\n#define WEXITSTATUS(s) (((s) >> 8) & 0xff)\n#define WIFEXITED(s) (((s) & 0x7f) == 0)\n' > "$SHIM/sys/wait.h"
    CF="--target=wasm32-wasip1 -nodefaultlibs -isystem $SHIM -isystem $R/include/wasm32-wasip1 -O2 -ffp-contract=off -w -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1"
    # shellcheck disable=SC2086
    clang $CF -std=gnu99 -D_WASI_EMULATED_PROCESS_CLOCKS -D_WASI_EMULATED_SIGNAL -DFELUCCA_SLICE=0 "-DFELUCCA_VERSION=\"$VERSION\"" \
        -c web/emu/sa_web.c -o "$OUT/obj/sa_web.o"
    OBJS="$OUT/obj/sa_web.o"
    for m in $MODS; do
        # shellcheck disable=SC2086
        clang $CF -std=c11 -fno-builtin -c "firmware/src/$m.c" -o "$OUT/obj/$m.o"
        OBJS="$OBJS $OUT/obj/$m.o"
    done
    # shellcheck disable=SC2086
    wasm-ld --no-entry --export-dynamic --gc-sections -z stack-size=1048576 --initial-memory=33554432 \
        -L"$R/lib/wasm32-wasip1" "$R/lib/wasm32-wasip1/crt1-reactor.o" $OBJS -lc -lm "$R/lib/wasm32-unknown-wasip1/libclang_rt.builtins.a" -o "$OUT/overfall-fm.wasm"
fi
# Felucca's worklet, its module given WASI stubs; Felucca's page with Overfall FM's name, its own saves
sed -e 's|WebAssembly.instantiate(m.wasm, {})|WebAssembly.instantiate(m.wasm, { wasi_snapshot_preview1: new Proxy({}, { get: () => () => 0 }) })|' \
    -e 's|^// Felucca in an AudioWorklet: felucca.wasm|// Overfall FM (and Felucca) in an AudioWorklet: overfall-fm.wasm|' web/emu/worklet.js > "$OUT/worklet.js"
grep -q "wasi_snapshot_preview1" "$OUT/worklet.js" || { echo "overfall-fm emu: the worklet's instantiate line moved"; exit 1; }
sed -e "s/@VERSION@/$VERSION/g" -e "s/@PREVIEW@/ (Overfall FM $DAV)/g" \
    -e 's|<title>Felucca</title>|<title>Overfall FM</title>|' \
    -e 's|content="Felucca, the multi-engine synth firmware for the FM-1, running in your browser: the same code the instrument runs."|content="Overfall FM, live club mixing for the FM-1, running in your browser: the same code the instrument runs."|' \
    -e 's|const STORE = "felucca-emu-flash"|const STORE = "overfall-fm-emu-flash"|' -e 's|"felucca-emu-knobs"|"overfall-fm-emu-knobs"|' -e 's|"felucca-emu-knobmode"|"overfall-fm-emu-knobmode"|' \
    -e 's|fetch("felucca.wasm")|fetch("overfall-fm.wasm")|' -e 's|felucca.wasm: |overfall-fm.wasm: |' \
    -e 's|  Felucca by Leo Kuroshita, Hügelton Instruments|  Overfall FM on Felucca · Felucca by Leo Kuroshita, Hügelton Instruments|' \
    -e 's|  <nav><a href="../installer/">Install</a><a href="../editor/">Editor</a><a href="https://github.com/hugelton/Felucca">Source</a></nav>|  <nav><a href="../install/">Install</a><a href="https://github.com/delirioux/overfall-fm">Overfall FM source</a><a href="https://github.com/hugelton/Felucca">Felucca source</a></nav>|' \
    -e 's|Felucca is not affiliated with or endorsed by them.|Overfall FM and Felucca are not affiliated with or endorsed by them.|' \
    -e 's|<link rel="icon" href="[^"]*">|<link rel="icon" href="overfall-fm-logo.png">|' \
    -e 's|^<div class="device" id="device">|<img src="overfall-fm-logo.png" alt="Overfall FM" width="160" height="160" style="display:block;margin:0 auto 12px;border-radius:8px">\n&|' \
    web/emu/index.html > "$OUT/index.html"
cp web/emu/fonts/DotGothic16-subset.woff web/emu/fonts/OFL.txt "$OUT/fonts/"
cp docs/overfall-fm-logo.png "$OUT/"
grep -q 'src="overfall-fm-logo.png"' "$OUT/index.html" || { echo "overfall-fm emu: the page's device line moved"; exit 1; }
echo "overfall-fm emu: $OUT ($(wc -c < "$OUT/overfall-fm.wasm" | tr -d ' ') B wasm, Overfall FM $DAV on Felucca $VERSION)"
