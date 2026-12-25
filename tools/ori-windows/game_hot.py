"""Compile the measured game logic set and check every exported address."""
from engine import build, work, out
from translate import llvm
import mobile_assembly

compiler = build.BIN / 'clang.exe'
if not compiler.exists():
    compiler.symlink_to(llvm/'aarch64-unknown-linux-ohos-clang')
mobile_assembly.source = out/'managed'
mobile_assembly.dest = work/'managed/assembly-mobile'
mobile_assembly.run()
