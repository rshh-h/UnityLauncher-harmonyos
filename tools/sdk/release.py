#!/usr/bin/env python3
"""Make a reproducible public Release asset from a validated private SDK build."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import tarfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LOCAL = ROOT / '.local'
PMU = ROOT / 'upstream/portmaster-unity'
CORE = ('liblauncher.so', 'libplayer.so', 'libsession.so', 'libconverter.so',
        'libil2cpp.so', 'libMonoPosixHelper.so', 'libmono-native.so', 'libmonoboehm-2.0.so')


def notices():
    terms = {
        'LICENSE': ROOT / 'LICENSE',
        'PortMaster/LICENSE': PMU / 'LICENSE',
        'PortMaster/THIRD_PARTY.md': PMU / 'THIRD_PARTY.md',
        'libhybris/LICENSE.Apache2': PMU / 'runtime/thirdparty/libhybris/LICENSE.Apache2',
        'UnityPy/LICENSE': LOCAL / 'unitypy-1.25.4/LICENSE',
        'HLSLcc/license.txt': LOCAL / 'HLSLcc-3ea1fcd6bd0ac445bc078de0bf32f0950188577b/license.txt',
        'corefx/LICENSE.TXT': LOCAL / 'mono/external/corefx/LICENSE.TXT',
        'bdwgc/README.md': LOCAL / 'mono/external/bdwgc/README.md',
    }
    for name in ('LICENSE', 'Third Party Notices.md', 'Microsoft Patent Promise.TXT'):
        terms['mono/' + name] = LOCAL / 'mono' / name
    for p in (PMU / 'setup-rs/vendor').glob('*/LICENSE*'):
        terms['vendor/' + p.parent.name + '/' + p.name] = p
    # Include license texts of the pinned registry crates, without copying source trees.
    for pkg in (ROOT / 'native/Cargo.lock').read_text().split('[[package]]'):
        if 'source = "registry+' not in pkg:
            continue
        name, version = re.findall(r'^(?:name|version) = "([^"]+)"', pkg, re.M)[:2]
        for p in (LOCAL / 'cargo/registry/src').glob(f'*/{name}-{version}/LICENSE*'):
            if p.is_file() and p.suffix.lower() in ('', '.txt', '.md'):
                terms['rust/' + p.parent.name + '/' + p.name] = p
    return {'notices/' + k: v.read_bytes() for k, v in terms.items()}


def asset(sdk):
    raw = (sdk / 'manifest.json').read_bytes()
    m = json.loads(raw)
    rev = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    if m['revision'] != rev or subprocess.check_output(
            ['git', 'status', '--porcelain', '--', 'tools', 'native', 'launcher', 'unity_runtime', 'upstream'], cwd=ROOT):
        raise ValueError('Use a clean, committed SDK build')
    catalog = (HERE / 'players.json').read_bytes()
    if list(json.loads(catalog)['players']) != m['players']:
        raise ValueError('Player selection differs from the tested catalog')
    result = {'manifest.json': raw, 'players.json': catalog,
              'prepare_players.py': (HERE / 'prepare_players.py').read_bytes(), **notices()}
    # This is intentionally a positive list. Nothing below players/ may be shipped.
    for name in ['unity_runtime.har', 'include/unity_host_plugin.h',
                 'optional/offline/arm64-v8a/libunity_host_plugin.so',
                 *('native/arm64-v8a/' + lib for lib in CORE)]:
        data = (sdk / name).read_bytes()
        row = m['files'][name]
        if len(data) != row['bytes'] or hashlib.sha256(data).hexdigest() != row['sha256']:
            raise ValueError('Unexpected SDK input ' + name)
        result[name] = data
    check = dict(result)
    with tarfile.open(fileobj=io.BytesIO(result['unity_runtime.har'])) as har:
        for member in har:
            if member.isfile():
                if member.name.endswith(('.dll', '.so', '.p12', '.p7b', '.cer')):
                    raise ValueError('Unexpected embedded HAR payload')
                check[member.name] = har.extractfile(member).read()
    for name, data in check.items():
        if any(s in data for s in (b'/Users/', b'BEGIN PRIVATE KEY', b'steam_native_connect',
                                   b'libunity_session.so', b'requestSteamSession')):
            raise ValueError('Unexpected local or legacy content in ' + name)
    return m['version'], result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sdk', type=Path)
    args = parser.parse_args()
    version, files = asset(args.sdk)
    dest = LOCAL / 'releases' / version
    dest.mkdir(parents=True, exist_ok=True)
    package = dest / f'unity-harmonyos-sdk-{version}-arm64.zip'
    with zipfile.ZipFile(package, 'w') as archive:
        for name, data in sorted(files.items()):
            archive.writestr(zipfile.ZipInfo(name), data, compress_type=zipfile.ZIP_DEFLATED)
    outputs = [package]
    for name in ('manifest.json', 'players.json'):
        outputs.append(dest / name)
        outputs[-1].write_bytes(files[name])
    (dest / 'SHA256SUMS').write_text(''.join(
        hashlib.sha256(p.read_bytes()).hexdigest() + '  ' + p.name + '\n' for p in outputs))
    print(package, package.stat().st_size, 'bytes')


if __name__ == '__main__':
    main()
