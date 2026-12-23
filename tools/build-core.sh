#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
if [ -x "$PWD/.local/cargo/bin/cargo" ]; then
    export RUSTUP_HOME="$PWD/.local/rustup" CARGO_HOME="$PWD/.local/cargo"
    export PATH="$CARGO_HOME/bin:$PATH"
fi
sdk="${DEVECO_SDK_HOME:-/Applications/DevEco-Studio.app/Contents/sdk}/default/openharmony/native"
bin="$sdk/llvm/bin"
export CC_aarch64_unknown_linux_ohos="$bin/aarch64-unknown-linux-ohos-clang"
export CXX_aarch64_unknown_linux_ohos="$bin/aarch64-unknown-linux-ohos-clang++"
export AR_aarch64_unknown_linux_ohos="$bin/llvm-ar"
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_OHOS_LINKER="$CC_aarch64_unknown_linux_ohos"
export CARGO_TARGET_DIR="$PWD/.local/target"
cargo build --manifest-path native/Cargo.toml --target aarch64-unknown-linux-ohos --release --lib "$@"
