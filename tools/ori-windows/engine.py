"""Try keeping the supplied Windows Unity engine paired with its own code."""
from pathlib import Path
import hashlib
import multiprocessing
import runpy
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
tools = root / 'tools/ori-reuse'
sys.path.insert(0, str(tools))
from translate import boot, build, poco, out

work = out.parent / "windows"
build.OUT = work
boot.OUT = work
boot.B = work / 'boot'
boot.GAME = work / 'input'
for name in ('unityplayer', 'main'):
    file, digest, *_ = build.MODULES[name]
    if hashlib.sha256((boot.GAME / file).read_bytes()).hexdigest() != digest:
        sys.exit(f"Wrong input {file}")
folder = boot.B / 'unity'
folder.mkdir(exist_ok=True, parents=True)
(boot.B / 'assembly').mkdir(exist_ok=True)
shutil.copy2(out / 'boot/unity/assembly.h', folder / 'assembly.h')
shutil.copy2(out / 'boot/assembly/assembly.o', boot.B / 'assembly/assembly.o')

if __name__ == '__main__':
    multiprocessing.set_start_method('fork')
    sys.argv = ['translate.py', str(boot.GAME / 'oriwotw.exe'), str(work / 'main')]
    runpy.run_path(str(poco / 'tools/translate.py'), run_name='__main__')
    objects = build.compile_module('main')
    subprocess.run([build.BIN / "ld.lld.exe", "-r", "-o", boot.B / 'launcher.o', *objects], check=True)
    # Generate the original layout and import headers, without running the
    # Android-only offline test. The complete table is a separate upstream job.
    task = poco / 'tools/unity_subset.py'
    code = task.read_text().split('import unity_boot\n')[0]
    sys.argv = [str(task), '--verified']
    ns = {'__file__':str(task)}
    exec(compile(code, str(task), 'exec'), ns)
    ns['build'](ns['seeds'])
    import bulk_unity
    bulk_unity.build()
