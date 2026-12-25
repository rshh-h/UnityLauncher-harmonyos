#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
T="$PWD/tools/ori-windows"
FW="$PWD/.local/ori/recomp-check"
R="$PWD/.local/ori/reuse"
POCO="$PWD/../reference-projects/ori-android-poco"
CC="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native/llvm/bin/aarch64-unknown-linux-ohos-clang"
cd "$R"
shasum -a 256 -c "$T/../ori-reuse/framework.sha256"
cd "$FW"
echo '8f4154b53d16dbe05b9fb27c2d2d74a49c14187187d0e8a4bf6bfdc28f1b81ee  runtime/cxxeh.c' | shasum -a 256 -c -
cd "$POCO"
if [ "${1:-}" = translate ]; then "$FW/.venv/bin/python" -B -u "$T/engine.py"; fi
if [ ! -f "$R/../windows/managed/unity-opt/code.o" ] || [ "${1:-}" = translate ]; then
    "$FW/.venv/bin/python" -B "$T/optimize.py"
fi
"$FW/.venv/bin/python" -B "$T/game_hot.py"
"$FW/.venv/bin/python" -B "$T/textures.py"
plugin=""
eh_flags=""
if [ "${1:-}" = plugin ]; then
    plugin=plugin/plugin.o
    eh_flags=-DPC_WWISE
    if [ ! -f "$R/../windows/$plugin" ]; then "$FW/.venv/bin/python" -B "$T/plugin.py"; fi
fi
"$FW/.venv/bin/python" -B "$T/prepare.py" "${1:-}"
cd "$R/../windows"
"$CC" -std=gnu11 -DPOCO_SCENE -fPIC -ffunction-sections -fdata-sections -fvisibility=hidden -O2 \
    -fno-strict-aliasing -fwrapv -ffp-contract=off -mno-outline-atomics \
    -I . -I "$T" -I boot/unity -I "$R" -I port/android -I "$T/../ori-reuse" -I "$FW/runtime" \
    -c "$T/runtime.c" -o runtime.o
"$CC" -std=gnu11 -fPIC -O2 -fvisibility=hidden -I "$R" -I "$FW/runtime" -I port/android \
    $eh_flags -c "$T/eh.c" -o eh.o
"$CC" -shared -Wl,--gc-sections,--no-undefined,-s,-soname,libpc_$(cat "$T/id").so \
    -o liboriarm.tmp runtime.o eh.o $plugin @handlers.rsp boot/launcher.o managed/unity-mobile/textures.o \
    coverage/unity/tables.o managed/assembly-mobile/assembly.o -Lport/build/dx-android \
    -Wl,--no-as-needed -ldxohos -lohcrypto -lm
mv liboriarm.tmp liboriarm.so
