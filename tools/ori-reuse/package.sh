#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
project="$PWD"
case "${1:-attach}" in
  attach) stage=reuse ;;
  windows) stage=windows ;;
  *) exit 2 ;;
esac
work="$PWD/.local/ori/$stage"
build="$work/demo-$stage"
if [ "$stage" = reuse ]; then build="$work/demo"; fi
# This disposable copy contains the local signing configuration. Never publish it.
umask 077
mkdir -p "$build/.local" "$build/tools" "$build/launcher"
for dep in .local/HLSLcc-3ea1fcd6bd0ac445bc078de0bf32f0950188577b .local/target .local/mono-build upstream tools/ori-reuse; do
    if [ ! -e "$build/$dep" ]; then ln -s "$project/$dep" "$build/$dep"; fi
done
rsync -a --exclude=.hvigor --exclude=.idea --exclude=build --exclude=.cxx --exclude='src/main/resources/rawfile/players' launcher/ "$build/launcher/"
rsync -a --exclude=.hvigor --exclude=oh_modules --exclude=build unity_runtime/ "$build/unity_runtime/"
rsync -a native/ "$build/native/"
players=launcher/entry/src/main/resources/rawfile/players
mkdir -p "$build/$players"
lib="$build/launcher/entry/libs/arm64-v8a"
if [ "$stage" = windows ]; then
    # Keep the existing games usable when this signed experiment stays installed.
    rsync -a "$players/" "$build/$players/"
    id=$(cat tools/ori-windows/id)
    cp "$work/inputs.json" "$build/$players/2018.4.24f1/pc-v1-$id.json"
    cp "$work/liboriarm.so" "$lib/libpc_$id.so"
    cp "$work/port/build/dx-android/libdxohos.so" "$lib/"
else
    rsync -a "$players/2018.4.24f1" "$build/$players/"
    git apply --directory=.local/ori/reuse/demo tools/ori-reuse/trial.patch
    cp "$work/liboriarm.so" "$lib/"
fi
cd "$build/launcher"
export DEVECO_SDK_HOME="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}"
/Applications/DevEco-Studio.app/Contents/tools/node/bin/node /Applications/DevEco-Studio.app/Contents/tools/hvigor/bin/hvigorw.js --mode module -p module=entry@default -p product=default -p buildMode=debug assembleHap --no-daemon > "$work/mini.log" 2>&1 || { tail -28 "$work/mini.log" |cut -c1-220; exit 1; }
tail -5 "$work/mini.log"
cp -p entry/build/default/outputs/default/entry-default-signed.hap "$work/test.hap"
cd "$work"
if [ "$stage" = windows ]; then
    python3 -B "$project/tools/ori-windows/verify.py" "$id"
else
    python3 "$project/tools/ori-reuse/verify.py"
fi
