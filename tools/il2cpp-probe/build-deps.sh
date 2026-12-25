#!/bin/bash
# Keep the toolchain sources and archives outside the signed application's source tree.
set -eu
cd "$(dirname "$0")/../.."
mkdir -p .local/ori/device
cd .local/ori/device

fetch() {
    local name=${1##*/}
    if ! test -f "$name.tar.gz"; then
        curl -fL --retry 2 "https://codeload.github.com/$1/tar.gz/$2" -o "$name.tar.gz.part"
        mv "$name.tar.gz.part" "$name.tar.gz"
    fi
    echo "$3  $name.tar.gz" | shasum -a 256 -c -
    mkdir -p "$name"
    tar -xzf "$name.tar.gz" -C "$name" --strip-components=1
}
fetch TinyCC/tinycc b7f9029d4683bb6081de7052bc5dbac2eb14c0bd 89ee5f7ec558f7dbe3f48b6ce69c043849ecf044f8501964d925622e00d58629
fetch capstone-engine/capstone accf4df62f1fba6f92cae692985d27063552601c ef6950c8276293a407fe374e99c95aa95faf25d022cc65974a52a01b79f5b4b3

SDK="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native"
BIN="$SDK/llvm/bin"
CC="$BIN/aarch64-unknown-linux-ohos-clang"
mkdir -p objs
cd tinycc
printf '#define TCC_VERSION "0.9.28rc"\n#define CONFIG_TCC_MUSL 1\n#define CONFIG_TCC_BACKTRACE 0\n#define CONFIG_TCC_BCHECK 0\n#define CONFIG_TCC_PREDEFS 1\n#define CONFIG_RUNMEM_RO 2\n' > config.h
cc -DC2STR conftest.c -o c2str
./c2str include/tccdefs.h tccdefs_.h
"$CC" -DTCC_TARGET_ARM64 -O2 -fPIC -fvisibility=hidden -c libtcc.c -o ../objs/libtcc.o
# Do not expose tinycc/VERSION as the C++ standard header <version> on macOS.
cp libtcc.h ..
cd ../objs
"$CC" -DCAPSTONE_HAS_X86 -DCAPSTONE_X86_ATT_DISABLE -DCAPSTONE_USE_SYS_DYN_MEM -O2 -fPIC -fvisibility=hidden -I../capstone/include -I../capstone -c ../capstone/{cs,Mapping,MCInst,MCInstrDesc,MCRegisterInfo,SStream,utils}.c ../capstone/arch/X86/{X86Disassembler,X86DisassemblerDecoder,X86IntelInstPrinter,X86InstPrinterCommon,X86Mapping,X86Module}.c
"$BIN/llvm-ar" rcs ../libtrans.a *.o
"$CC" -shared -Wl,--no-undefined -Wl,--whole-archive ../libtrans.a -Wl,--no-whole-archive -o ../test_link.so -ldl -lm
