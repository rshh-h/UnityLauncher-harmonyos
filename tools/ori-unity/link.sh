#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
O="$PWD/tools/ori-unity"
T="$PWD/tools/ori-reuse"
FW="$PWD/.local/ori/recomp-check"
POCO="$PWD/../reference-projects/ori-android-poco"
W="$PWD/.local/ori/bridge"
BIN="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native/llvm/bin"
CC="$BIN/aarch64-unknown-linux-ohos-clang"
PY="$FW/.venv/bin/python"
cd .local/ori/reuse
shasum -a 256 -c "$T/framework.sha256"
"$PY" -B "$T/prepare.py"
"$PY" - > "$W/exports.inc" <<'PY'
import re
from pathlib import Path
names = re.findall(r'^\{"(il2cpp_\w+)",', Path("boot/unity/assembly.h").read_text(), re.M)
assert len(names) == len(set(names)) == 210
for i,name in enumerate(names):
    print(f"EXPORT({i}, {name})")
PY
"$CC" -std=gnu11 -fPIC -ffunction-sections -fdata-sections -fvisibility=hidden -O2 \
    -fno-strict-aliasing -fwrapv -ffp-contract=off -mno-outline-atomics \
    -I . -I "$POCO/android" -I "$T" -I "$FW/runtime" -I boot/unity -I "$W" \
    -c "$O/bridge.c" -o "$W/bridge.o"
case "$1" in
    attach) dir=boot/assembly ;;
    full) dir=managed ;;
    *) exit 2 ;;
esac
lib="$W/project/launcher/entry/libs/arm64-v8a/libil2cpp.so"
"$CC" -shared -Wl,--gc-sections,--no-undefined,-s,-soname,libil2cpp.so \
    -o "$W/bridge.temp" "$W/bridge.o" "$dir/assembly.o" -lohcrypto -lm
mv "$W/bridge.temp" "$lib"
"$BIN/llvm-size" "$lib"
echo 1 > "$W/project/launcher/entry/src/main/resources/rawfile/players/2018.4.24f1/bridge.enabled"
