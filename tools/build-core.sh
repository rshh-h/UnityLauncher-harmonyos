#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
python3 tools/prepare-converter.py
export PMU_TPK="$PWD/.local/unitypy-1.25.4/UnityPy/resources/lzma.tpk"
if [ -x "$PWD/.local/cargo/bin/cargo" ]; then
    export RUSTUP_HOME="$PWD/.local/rustup" CARGO_HOME="$PWD/.local/cargo"
    export PATH="$CARGO_HOME/bin:$PATH"
fi
sdk="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native"
bin="$sdk/llvm/bin"
export CC_aarch64_unknown_linux_ohos="$bin/aarch64-unknown-linux-ohos-clang"
export CXX_aarch64_unknown_linux_ohos="$bin/aarch64-unknown-linux-ohos-clang++"
export TC_CXX="$CXX_aarch64_unknown_linux_ohos"
export CXXFLAGS_aarch64_unknown_linux_ohos="-ffile-prefix-map=$PWD=/sdk"
export CFLAGS_aarch64_unknown_linux_ohos="-ffile-prefix-map=$PWD=/sdk"
export AR_aarch64_unknown_linux_ohos="$bin/llvm-ar"
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_OHOS_LINKER="$CC_aarch64_unknown_linux_ohos"
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_OHOS_RUSTFLAGS="--remap-path-prefix=$PWD=/sdk"
export CARGO_TARGET_DIR="$PWD/.local/target"
cargo build --manifest-path native/Cargo.toml --target aarch64-unknown-linux-ohos --release --lib "$@"
