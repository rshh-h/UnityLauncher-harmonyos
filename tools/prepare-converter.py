"""Build a patched source tree for the OHOS conversion process, keeping both submodules clean."""
import hashlib
from pathlib import Path
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
work = root / '.local'
work.mkdir(exist_ok=True)
src = root / 'upstream/portmaster-unity/setup-rs'
dst = work / 'setup-rs'
rev = '3ea1fcd6bd0ac445bc078de0bf32f0950188577b'
archive = work / 'hlslcc.tar.gz'
if not archive.exists():
    subprocess.run(['curl', '-fLsS', 'https://codeload.github.com/Unity-Technologies/HLSLcc/tar.gz/' + rev,
                    '-o', str(archive)], check=True)
if hashlib.sha256(archive.read_bytes()).hexdigest() != 'f07b9c04c1090216b0d434d3b87ad986b2231257ecb76f42de9dd4c12224f2a0':
    raise ValueError('HLSLcc 源码摘要不符')
if not (work / ('HLSLcc-' + rev) / 'include/hlslcc.h').exists():
    subprocess.run(['tar', '-xzf', str(archive), '-C', str(work)], check=True)

db = work / 'unitypy-1.25.4/UnityPy/resources/lzma.tpk'
if not db.is_file():
    url = next(s[12:] for s in (src / 'docker/Dockerfile').read_text().splitlines() if s.startswith('ARG UNITYPY='))
    source = work / 'unitypy.tar.gz'
    if not source.is_file():
        subprocess.run(['curl', '-fLsS', url, '-o', str(source)], check=True)
    if hashlib.sha256(source.read_bytes()).hexdigest() != '91d6169d73db8eb5f11fd6531b4e5e980f53dae00d5e3cbab827bbf4765de6d3':
        raise ValueError('UnityPy 源码摘要不符')
    subprocess.run(['tar', '-xzf', str(source), '-C', str(work), str(db.relative_to(work)), 'unitypy-1.25.4/LICENSE'], check=True)
if hashlib.sha256(db.read_bytes()).hexdigest() != '16f1f8b809d1cd3bc3aeebf0cd43ecd3690b326a7a88b2273e57bcd83f5df608':
    raise ValueError('UnityPy 资源结构库摘要不符')

# Cargo follows path dependencies from the parent's directory. Keep all crates
# under one workspace so convert and androiddata use the same shaderx.
dst.mkdir(exist_ok=True)
for item in ['Cargo.toml', 'crates', 'pmu']:
    subprocess.run(['rsync', '-a', str(src / item), str(dst) + '/'], check=True)
if not (dst / 'vendor').exists():
    (dst / 'vendor').symlink_to(src / 'vendor', target_is_directory=True)
subprocess.run(['patch', '-s', '-p1', '-i', str(root / 'native/converter/portmaster-shader.patch')],
               cwd=dst, check=True)

# The original CLI supplies its own libstdc++ stand-ins. The HAP links libc++.
astc = dst / 'crates/texcodec/csrc/astcenc_capi.cpp'
body = astc.read_text()
astc.write_text(body[:body.index('// ---------------------------------------------------------------- the C++ runtime')])
dxbc = dst / 'crates/shaderx/src/dxbc.rs'
body = dxbc.read_text()
body = body.replace('use std::io::{BufRead, BufReader, Read, Write};', '')
body = body.replace('use std::process::{Child, ChildStdin, ChildStdout, Command, Stdio};', '')
body = body.replace('const LANG: &str = "150";', '')
shim = (root / 'native/converter/translator.rs').read_text()
dxbc.write_text(body[:body.index('/// A pmhlslcc server process')] + shim +
                body[body.index('const DEFINE_BLOCKS:'):])

# The normal placement already keeps paths inside each archive. When both
# expansion files would overflow, also use free APK space for asset bundles.
pack = dst / 'crates/androiddata/src/pack.rs'
body = pack.read_text()
rule = 'if a.starts_with("assets/bin/") && apk_room.is_some_and'
if body.count(rule) != 1:
    raise ValueError('上游分包规则已变化，请核对 APK 空间分配')
pack.write_text(body.replace(rule, 'if (a.starts_with("assets/bin/") || a.ends_with(".bundle")) && apk_room.is_some_and'))
