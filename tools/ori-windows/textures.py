"""Use Poco's BC7 specialization on the mixed hot and baseline engine objects."""
import json
from pathlib import Path
import runpy
from engine import build, work, poco
from translate import llvm
import mobile_textures
import mobile_unity

folder = work/'managed/unity-opt'
mobile = mobile_unity.mobile
mobile.mkdir(parents=True, exist_ok=True)
objcopy = build.BIN/'llvm-objcopy.exe'
if not objcopy.exists():
    objcopy.symlink_to(llvm/'llvm-objcopy')
# The upstream checker hashes generated Windows source (CRLF) and the
# original vendored decoder (binary). Keep both checks intact on macOS.
source = mobile / 'windows-source'
source.mkdir(exist_ok=True)
for n in ('chunk_0283.c', 'chunk_0286.c'):
    text = (mobile_textures.source / n).read_text()
    (source / n).write_bytes(text.replace('\n', '\r\n').encode())
mobile_textures.source = source
objects = [Path(n.strip('"')) for n in (folder/'objects.rsp').read_text().splitlines()]
for obj in objects + [folder/'code.o']:
    link = mobile / obj.name
    if link.is_symlink() and link.resolve() != obj.resolve():
        link.unlink()
    if not link.exists():
        link.symlink_to(obj)
    digest = mobile_unity.digest(obj)
    link.with_suffix('.json').write_text(json.dumps({'obj':digest}))
(mobile/'objects.rsp').write_text('\n'.join(o.name for o in objects))
mobile_textures.FLAGS = [*mobile_textures.FLAGS, '-O2']
mobile_textures.build()
runpy.run_path(str(poco / 'tools/test_bc7.py'), run_name='__main__')
