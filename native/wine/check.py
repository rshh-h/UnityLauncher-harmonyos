"""Verify a Wine 10.12 OHOS pointer backport in a scratch directory."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
FILES = ("win32u/input.c", "win32u/message.c", "win32u/ntuser_private.h", "user32/misc.c")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}", start) + 2]


def stage(src, scratch):
    for path in FILES:
        dst = scratch / "dlls" / path
        dst.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(src / "dlls" / path, dst)
    subprocess.run(["patch", "-s", "-F0", "-p1", "-i", HERE / "mouse-pointer.patch"],
                   cwd=scratch, check=True)
    inputs, messages, _, user = [(scratch / "dlls" / path).read_text() for path in FILES]
    # Exercise the functions in the applied patch, including Wine's message filters.
    parts = [
        function(inputs, "static LONG mouse_in_pointer ="),
        function(inputs, "BOOL WINAPI NtUserIsMouseInPointerEnabled("),
        function(inputs, "BOOL WINAPI NtUserGetPointerInfoList("),
        function(user, "BOOL WINAPI GetPointerInfo("),
        function(messages, "static void send_mouse_pointer("),
        function(messages, "static BOOL process_mouse_message("),
    ]
    (scratch / "selected.inc").write_text("\n\n".join(parts) + "\n")


def verify(src, generated, sdk, scratch, device_test):
    stage(src, scratch)
    common = ["-I", generated, "-I", src / "include", "-D__WINESRC__",
              "-O2", "-Wall", "-Werror", "-fno-strict-aliasing"]
    host = ["clang", "-I", scratch, *common, "-DWINE_UNIX_LIB", HERE / "test.c",
            "-pthread", "-o", scratch / "test"]
    subprocess.run(host, check=True)
    for option in ("off", "on"):
        subprocess.run([scratch / "test", option], check=True)
    if not sdk:
        return
    compiler = [sdk / "llvm/bin/clang", "--target=aarch64-linux-ohos",
                "--sysroot=" + str(sdk / "sysroot")]
    for unit in ("input", "message"):
        subprocess.run([*compiler, *common, "-I", scratch / "dlls/win32u",
                        "-I", src / "dlls/win32u", "-I", src / "ohos/adapter/include",
                        "-D_WIN32U_", "-DWINE_UNIX_LIB", "-D__OHOS__=1", "-D__MUSL__=1",
                        "-Wdeclaration-after-statement", "-fPIC", "-c",
                        scratch / f"dlls/win32u/{unit}.c", "-o", scratch / f"{unit}.o"], check=True)
    for arch in ("x86_64", "aarch64", "arm64ec"):
        subprocess.run(["clang", "-target", arch + "-windows", *common,
                        "-I", src / "include/msvcrt", "-I", src / "dlls/user32",
                        "-D_UCRT", "-D_USER32_", "-D__WINE_PE_BUILD", "-D__OHOS__=1",
                        "-c", scratch / "dlls/user32/misc.c", "-o", scratch / f"{arch}.o"], check=True)
    print("Compiled win32u for ARM64 OHOS and user32 for x86_64, ARM64 and ARM64EC Windows.")
    if device_test:
        if device_test.exists():
            raise FileExistsError(device_test)
        subprocess.run([*compiler, "-I", scratch, *common, "-DWINE_UNIX_LIB", "-fPIC",
                        "-fvisibility=hidden", "-Dmain=TestWinePointer", "-c", HERE / "test.c",
                        "-o", device_test], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Wine 10.12 OHOS source root")
    parser.add_argument("headers", type=Path, help="Wine generated build/include directory")
    parser.add_argument("--sdk", type=Path, help="OpenHarmony SDK native directory")
    parser.add_argument("--device-test", type=Path, help="Output .o to link in a signed test build")
    args = parser.parse_args()
    if args.device_test and not args.sdk:
        parser.error("--device-test requires --sdk")
    with tempfile.TemporaryDirectory() as temp:
        verify(args.source.resolve(), args.headers.resolve(), args.sdk, Path(temp), args.device_test)
