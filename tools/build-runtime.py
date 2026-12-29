#!/usr/bin/env python3
"""Build an unsigned API 23 SDK set. The output is local, not redistributable by default."""
import argparse
import gzip
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
ARCH = 'arm64-v8a'
CORE = ('liblauncher.so', 'libplayer.so', 'libsession.so', 'libconverter.so',
        'libil2cpp.so', 'libMonoPosixHelper.so', 'libmono-native.so', 'libmonoboehm-2.0.so')
IGNORE = shutil.ignore_patterns('.hvigor', '.cxx', 'oh_modules', 'node_modules', 'build',
                                 '.idea', 'players', 'signature', '*.cer', '*.p7b', '*.p12')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()


def stage(base):
    # No user build-profile/signing material or historical Steam headers.
    for part in ('native', 'unity_runtime', 'launcher/entry', 'launcher/hvigor', 'launcher/AppScope'):
        shutil.copytree(ROOT / part, base / part, ignore=IGNORE)
    for name in ('hvigorfile.ts', 'oh-package.json5'):
        shutil.copyfile(ROOT / 'launcher' / name, base / 'launcher' / name)
    for part in ('upstream', '.local/target', '.local/mono-build',
                 '.local/HLSLcc-3ea1fcd6bd0ac445bc078de0bf32f0950188577b'):
        target = base / part
        target.parent.mkdir(exist_ok=True)
        target.symlink_to((ROOT / part).resolve(strict=True))
    profile = json.loads((ROOT / 'launcher/build-profile.json5.example').read_text())
    product = profile['app']['products'][0]
    product.update(compatibleSdkVersion='6.1.0(23)', targetSdkVersion='6.1.0(23)')
    (base / 'launcher/build-profile.json5').write_text(json.dumps(profile))


def build(base):
    env = os.environ.copy()
    sdk = Path(env.setdefault('DEVECO_SDK_HOME', '/Applications/DevEco-Studio.app/Contents/sdk'))
    tools = sdk.parent / 'tools'
    env['PATH'] = os.pathsep.join([str(tools / t / 'bin') for t in ('node', 'ohpm', 'hvigor')] + [env['PATH']])
    def run(*args):
        subprocess.run(args, cwd=base / 'launcher', env=env, check=True)
    run('ohpm', 'install')
    for module, task in [('unity_runtime', 'assembleHar'), ('entry', 'assembleHap')]:
        run('hvigorw', '--mode', 'module', '-p', f'module={module}@default', '-p',
            'product=default', task, '--no-daemon')
    return json.loads((sdk / 'default/openharmony/ets/oh-uni-package.json').read_text())['version']


def normalize_har(raw):
    # Hvigor timestamps both tar headers and gzip. Keep the packaged files
    # byte-identical and use fixed metadata for the unsigned SDK archive.
    out = io.BytesIO()
    with tarfile.open(fileobj=io.BytesIO(raw)) as src, gzip.GzipFile(fileobj=out, mode='wb', mtime=0) as gz:
        with tarfile.open(fileobj=gz, mode='w') as dest:
            for item in sorted(src.getmembers(), key=lambda t: t.name):
                if not (item.isfile() or item.isdir()):
                    raise ValueError('Unexpected link in HAR')
                item.mtime = item.uid = item.gid = 0
                item.uname = item.gname = ''
                item.pax_headers = {}
                dest.addfile(item, src.extractfile(item) if item.isfile() else None)
    return out.getvalue()


def package(base, out, versions, toolchain, revision):
    records = {}
    def put(name, data, source):
        if name.endswith('.so') and (data[:6] != b'\x7fELF\x02\x01' or data[18:20] != b'\xb7\0'):
            raise ValueError(f'Expected ARM64 ELF: {name}')
        dest = out / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        records[name] = {'bytes': len(data), 'sha256': digest(data), 'source': source}

    har = (base / 'unity_runtime/build/default/outputs/default/unity_runtime.har').read_bytes()
    with tarfile.open(fileobj=io.BytesIO(har)) as archive:
        meta = json.load(archive.extractfile('package/oh-package.json5'))
        if meta['compatibleSdkVersion'] != 23 or any(n.endswith('.so') for n in archive.getnames()):
            raise ValueError('Expected an API 23 HAR without bundled native libraries')
    put('unity_runtime.har', normalize_har(har), 'unity_runtime')
    put('include/unity_host_plugin.h', (ROOT / 'native/host/unity_host_plugin.h').read_bytes(), 'native/host')
    with ZipFile(base / 'launcher/entry/build/default/outputs/default/entry-default-unsigned.hap') as app:
        for lib in CORE:
            data = app.read(f'libs/{ARCH}/{lib}')
            for token in (b'steam_native_connect', b'steam_native_end', b'nativeSteam', b'libunity_session.so'):
                if token in data:
                    raise ValueError(f'Unexpected paired client in {lib}')
            put(f'native/{ARCH}/{lib}', data, 'native' if not lib.lower().startswith('libmono') else 'tools/build-mono.sh')
        # The host supplies libc++ once. Optional offline mode is a separate signed provider.
        put(f'optional/offline/{ARCH}/libunity_host_plugin.so',
            app.read(f'libs/{ARCH}/libunity_host_plugin.so'), 'launcher/entry/src/main/cpp/offline.c')
    for version in versions:
        if not re.fullmatch(r'\d+\.\d+\.\d+f\d+', version):
            raise ValueError(f'Invalid player version: {version}')
        folder = ROOT / 'launcher/entry/src/main/resources/rawfile/players' / version
        for name in ('libunity.so', 'UnityEngine.CoreModule.dll', 'Bcl/mscorlib.dll', 'unity default resources'):
            if not (folder / name).is_file():
                raise ValueError(f'Incomplete player: {version}/{name}')
        for path in sorted(folder.rglob('*')):
            if not path.is_file():
                continue
            rel = path.relative_to(folder).as_posix()
            if not (rel in ('libunity.so', 'unity default resources') or rel.endswith('.dll') or
                    re.fullmatch('Bcl/core-[0-9a-f]{64}', rel)):
                raise ValueError(f'Unexpected player file: {rel}')
            put(f'players/{version}/{rel}', path.read_bytes(), 'tools/stage-player.py:' + version)
    manifest = dict(format=1, version=meta['version'], interface=2, cacheFormat=4, api=23,
                    architecture=ARCH, revision=revision, toolchain=toolchain,
                    players=versions, files=records)
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--player', action='append', required=True, dest='players')
    parser.add_argument('--development', action='store_true', help='Allow local source edits. Mark output as development.')
    args = parser.parse_args()
    revision = git('rev-parse', 'HEAD')
    if git('status', '--porcelain', '--', 'launcher', 'native', 'tools', 'unity_runtime', 'upstream'):
        if not args.development:
            parser.error('Uncommitted SDK changes. Use --development for local verification.')
        revision += '-dirty'
    local = ROOT / '.local'
    subprocess.run([str(ROOT / 'tools/build-core.sh'), '--locked', '--offline'], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory(dir=local, prefix='runtime-build-') as work:
        base = Path(work)
        stage(base)
        toolchain = build(base)
        tmp = base / 'sdk'
        package(base, tmp, sorted(set(args.players)), toolchain, revision)
        name = digest((tmp / 'manifest.json').read_bytes())
        out = local / 'sdk' / name
        out.parent.mkdir(exist_ok=True)
        if not out.exists():
            tmp.rename(out)
        print(f'SDK {out}')


if __name__ == '__main__':
    main()
