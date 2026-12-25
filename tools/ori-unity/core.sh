#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
export PMU_TPK="$PWD/.local/unitypy-1.25.4/UnityPy/resources/lzma.tpk"
export RUSTUP_HOME="$PWD/.local/rustup" CARGO_HOME="$PWD/.local/cargo"
export PATH="$CARGO_HOME/bin:$PATH"
bin="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native/llvm/bin"
export CC_aarch64_unknown_linux_ohos="$bin/aarch64-unknown-linux-ohos-clang"
export CXX_aarch64_unknown_linux_ohos="$bin/aarch64-unknown-linux-ohos-clang++"
export TC_CXX="$CXX_aarch64_unknown_linux_ohos"
export AR_aarch64_unknown_linux_ohos="$bin/llvm-ar"
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_OHOS_LINKER="$CC_aarch64_unknown_linux_ohos"
cd .local/ori/bridge/project
export CARGO_TARGET_DIR="$PWD/.local/target"
cargo build --locked --offline --manifest-path native/Cargo.toml --target aarch64-unknown-linux-ohos --release --lib
