#!/bin/bash
set -eu
cd "$(dirname "$0")/../../.local/ori/bridge"
work="$PWD"
cd project/launcher
export DEVECO_SDK_HOME="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}"
/Applications/DevEco-Studio.app/Contents/tools/node/bin/node /Applications/DevEco-Studio.app/Contents/tools/hvigor/bin/hvigorw.js --mode module -p module=entry@default -p product=default -p buildMode=debug assembleHap --no-daemon > "$work/$1.hvigor" 2>&1 || { tail -35 "$work/$1.hvigor" |cut -c1-230; exit 1; }
cp -p entry/build/default/outputs/default/entry-default-signed.hap "$work/$1.hap"
cd "$work"
shasum -a 256 "$1.hap" | tee "$1.sha"
if [ -e project/launcher/entry/libs/arm64-v8a/libil2cpp.so ]; then python3 -B ../../../tools/ori-unity/verify.py "$1.hap"; fi
