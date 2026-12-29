#!/bin/bash
# Isolate the probe, including all changes to the converter and player.
set -eu
umask 077
cd "$(dirname "$0")/../.."
root="$PWD"
work="$root/.local/ori/bridge"
build="$work/project"
players=launcher/entry/src/main/resources/rawfile/players/2018.4.24f1
if [ -e "$build" ]; then echo "Trial directory already exists: $build" >&2; exit 1; fi
mkdir -p "$build/.local" "$build/launcher"
for dep in .local/HLSLcc-3ea1fcd6bd0ac445bc078de0bf32f0950188577b .local/mono-build upstream; do
    ln -s "$root/$dep" "$build/$dep"
done
rsync -a --exclude=.hvigor --exclude=.idea --exclude=build --exclude=.cxx --exclude='src/main/resources/rawfile/players' launcher/ "$build/launcher/"
rsync -a --exclude=.hvigor --exclude=oh_modules --exclude=build unity_runtime/ "$build/unity_runtime/"
rsync -a native/ "$build/native/"
rsync -a .local/setup-rs/ "$build/.local/setup-rs/"
mkdir -p "$build/$players"
if [ ! -f "$work/Data/unity default resources" ]; then
    (cd "$work"
     xar -xf "$root/.local/unity-2018.4.24f1.pkg" TargetSupport.pkg.tmp/Payload
     gzip -dc TargetSupport.pkg.tmp/Payload | cpio -idmu './Data/unity default resources')
fi
shasum -a 256 -c <<EOF
1117d0d52941252fbdd9476c2a0409daae7bff4a2926459bb94ba03a9845d352  $work/Data/unity default resources
88db141b63f270683086348a9df25c3795623c06527699ca7b90e2965969abdc  $players/libunity.so
EOF
cp "$players/libunity.so" "$work/Data/unity default resources" "$build/$players/"
cp tools/ori-unity/metadata.rs "$build/native/src/"
git apply --directory=.local/ori/bridge/project tools/ori-unity/trial.patch
