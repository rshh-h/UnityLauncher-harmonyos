#!/bin/bash
# Build Unity Mono for the HarmonyOS ARM64 ABI, using PortMaster's Mono 6 GC and target selection.
set -eu
cd "$(dirname "$0")/.."
root="$PWD"
native="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native"
export PATH="$native/llvm/bin:$PATH"
ref=e3f5e86f047452d5ae757c195490df0059418621
src="$root/.local/mono"
build="$root/.local/mono-build"
out="$root/launcher/entry/libs/arm64-v8a"
mkdir -p "$out" "$build"
if [ ! -d "$src/.git" ]; then
    git init "$src"
    git -C "$src" remote add origin https://github.com/Unity-Technologies/mono.git
    git -C "$src" fetch --depth 1 origin "$ref"
    git -C "$src" checkout --detach FETCH_HEAD
fi
test "$(git -C "$src" rev-parse HEAD)" = "$ref"
git -C "$src" submodule update --init --depth 1 external/bdwgc external/corefx
git -C "$src/external/bdwgc" submodule update --init --depth 1 libatomic_ops
cd "$build"
if [ ! -f config.status ]; then
    rsync -a --exclude=.git "$src/" ./
    patch -p1 < "$root/native/mono-gc-ownership.patch"
    # stdbool.h in the target SDK expands bool to _Bool within Mono's signature macros.
    sed -i.bak '/ICALL_SIG_TYPE_bool     = 0x00,/a\
	ICALL_SIG_TYPE__Bool    = ICALL_SIG_TYPE_bool,
' mono/metadata/icall.c
    NOCONFIGURE=1 ./autogen.sh > ../autogen.log 2>&1
    export CC=aarch64-unknown-linux-ohos-clang CXX=aarch64-unknown-linux-ohos-clang++
    export AR=llvm-ar RANLIB=llvm-ranlib STRIP=llvm-strip NM=llvm-nm LD=ld.lld
    export CFLAGS="-ffile-prefix-map=$root=/sdk -Os -fPIC -D_GNU_SOURCE -Wno-error=implicit-function-declaration -Wno-error=incompatible-function-pointer-types"
    export CXXFLAGS="-ffile-prefix-map=$root=/sdk -Os -fPIC -D_GNU_SOURCE -std=c++14" LDFLAGS="-Wl,-z,now"
    export ac_cv_func_getpwuid_r=yes
    ./configure --prefix=/usr --host=aarch64-unknown-linux-musl \
        --disable-mcs-build --with-mcs-docs=no --with-glib=embedded --disable-nls \
        --disable-btls --with-monotouch=no --disable-parallel-mark --with-sgen=no \
        --enable-boehm --disable-static > ../configure.log 2>&1
fi
# Reapply the loader change to a clean copy on incremental builds, too.
loader=mono/metadata/loader.c
if [ "$root/native/mono-display.patch" -nt "$loader" ] || ! grep -q OH_UNITY_PRIMARY_DISPLAY "$loader"; then
    patch -s -o "$loader.next" "$src/$loader" < "$root/native/mono-display.patch"
    mv "$loader.next" "$loader"
fi
for d in external/bdwgc mono/culture mono/eglib mono/arch mono/utils mono/cil mono/zlib mono/sgen mono/metadata mono/mini mono/native support; do
    test -f "$d/Makefile" || continue
    case "$d" in
      external/bdwgc) make -j8 -C "$d" CFLAGS="-Os -fPIC -D_GNU_SOURCE -DDONT_ADD_BYTE_AT_END -DGC_NO_PTHREAD_CANCEL -DNO_CANCEL_SAFE" ;;
      mono/mini)
        make -C "$d" version.h cpu-arm64.h
        make -j8 -C "$d" libmonoboehm-2.0.la LDFLAGS="-Wl,-z,now -Wl,-T,$root/native/mono-sections.ld -Wl,--no-undefined"
        ;;
      *) make -j8 -C "$d" ;;
    esac
done
for lib in mono/mini/.libs/libmonoboehm-2.0.so mono/native/.libs/libmono-native.so support/.libs/libMonoPosixHelper.so; do
    llvm-strip --strip-unneeded "$lib" -o "$out/$(basename "$lib")"
done
