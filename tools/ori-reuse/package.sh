#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
project="$PWD"
work="$PWD/.local/ori/reuse"
build="$work/demo"
# This disposable copy contains the local signing configuration. Never publish it.
umask 077
mkdir -p "$build/.local" "$build/tools" "$build/launcher"
for dep in .local/HLSLcc-3ea1fcd6bd0ac445bc078de0bf32f0950188577b .local/target .local/mono-build .local/steam upstream tools/ori-reuse; do
    if [ ! -e "$build/$dep" ]; then ln -s "$project/$dep" "$build/$dep"; fi
done
rsync -a --exclude=.hvigor --exclude=.idea --exclude=build --exclude=.cxx --exclude='src/main/resources/rawfile/players' launcher/ "$build/launcher/"
rsync -a native/ "$build/native/"
players=launcher/entry/src/main/resources/rawfile/players
mkdir -p "$build/$players"
rsync -a "$players/2018.4.24f1" "$build/$players/"
git apply --directory=.local/ori/reuse/demo tools/ori-reuse/trial.patch
cp "$work/liboriarm.so" "$build/launcher/entry/libs/arm64-v8a/"
cd "$build/launcher"
export DEVECO_SDK_HOME="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}"
/Applications/DevEco-Studio.app/Contents/tools/node/bin/node /Applications/DevEco-Studio.app/Contents/tools/hvigor/bin/hvigorw.js --mode module -p module=entry@default -p product=default -p buildMode=debug assembleHap --no-daemon > "$work/mini.log" 2>&1 || { tail -28 "$work/mini.log" |cut -c1-220; exit 1; }
tail -5 "$work/mini.log"
cp -p entry/build/default/outputs/default/entry-default-signed.hap "$work/test.hap"
cd "$work"
python3 "$project/tools/ori-reuse/verify.py"
