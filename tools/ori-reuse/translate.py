"""Use Poco's verified attach set and full bulk translator, targeting OHOS."""
import multiprocessing
import os
from pathlib import Path
import runpy
import subprocess
import sys

project = Path(__file__).resolve().parents[2]
poco = project.parent / "reference-projects/ori-android-poco"
out = project / ".local/ori/reuse"
framework = project / ".local/ori/recomp-check"
sdk = Path(os.environ.get('DEVECO_SDK_HOME', '/Applications/DevEco-Studio.app/Contents/sdk'))
llvm = sdk / 'default/openharmony/native/llvm/bin'
revision = subprocess.check_output(['git', '-C', poco, 'rev-parse', 'HEAD'], text=True).strip()
if revision != '1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2':
    sys.exit('Unexpected Poco revision')
sys.path[:0] = [str(poco / 'tools'), str(framework / 'tools')]
import build

build.FW = framework
build.OUT = out
build.BIN = out / 'bin'
build.BIN.mkdir(exist_ok=True)
linker = build.BIN / 'ld.lld.exe'
if not linker.exists():
    linker.symlink_to(llvm / 'ld.lld')
build.CC = [llvm / 'aarch64-unknown-linux-ohos-clang', '-fPIC', '-fvisibility=hidden',
            '-ffunction-sections', '-fdata-sections', '-Wno-parentheses-equality',
            '-I', framework / 'runtime']
import boot

boot.GAME = out / 'input'
if __name__ == '__main__':
    if sys.argv[1:] == ['attach']:
        sys.argv = ['assembly.py', '--verified', '--compile-only']
        runpy.run_path(str(poco / 'tools/assembly.py'), run_name='__main__')
    elif sys.argv[1:] == ['full']:
        multiprocessing.set_start_method('fork')
        import bulk_assembly
        bulk_assembly.build()
    else:
        sys.exit('Expected attach or full')
