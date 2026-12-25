#!/bin/bash
# Run from the project root. No changes to either upstream checkout.
set -eu
cd "$(dirname "$0")/../.."
T="$PWD/tools/ori-reuse"
FW="$PWD/.local/ori/recomp-check"
POCO="$PWD/../reference-projects/ori-android-poco"
BIN="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native/llvm/bin"
CC="$BIN/aarch64-unknown-linux-ohos-clang"
PY="$FW/.venv/bin/python"
cd .local/ori/reuse
case "$1" in
  attach) dir=boot/assembly ;;
  full) dir=managed ;;
  *) echo 'Expected attach or full' >&2; exit 2 ;;
esac
if [ ! -e rt.h ]; then
    cp "$FW/runtime/rt.h" rt.h
fi
shasum -a 256 -c "$T/framework.sha256"
"$PY" -B -u "$T/translate.py" "$1"
"$PY" -B "$T/prepare.py"
"$CC" -std=gnu11 -fPIC -ffunction-sections -fdata-sections -fvisibility=hidden -O2 \
    -fno-strict-aliasing -fwrapv -ffp-contract=off -mno-outline-atomics \
    -I . -I "$POCO/android" -I "$T" -I "$FW/runtime" -I boot/unity \
    -c "$T/runtime.c" -o runtime.o
"$CC" -shared -Wl,--gc-sections,--no-undefined,-s,-soname,liboriarm.so \
    -o liboriarm.temp runtime.o "$dir/assembly.o" -lohcrypto -lm
mv liboriarm.temp liboriarm.so
"$BIN/llvm-size" liboriarm.so
