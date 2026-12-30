#!/usr/bin/env python3
"""Restore the selected ARM64 players from pinned Unity installers. Python 3.9+."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import gzip
import hashlib
from http.client import HTTPException
import json
import lzma
from pathlib import Path
import shutil
import struct
import tempfile
import time
import urllib.request
import xml.etree.ElementTree as ET
import zlib

BLOCK = 1024 * 1024
SDK = Path(__file__).resolve().parent


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for data in iter(lambda: stream.read(BLOCK), b''):
            h.update(data)
    return h.hexdigest()


def valid(path, record):
    return (path.is_file() and not path.is_symlink() and path.stat().st_size == record['bytes']
            and sha(path) == record['sha256'])


def fetch(record, cache):
    url = record['url']
    if not url.startswith('https://download.unity3d.com/download_unity/'):
        raise ValueError('Expected a Unity installer URL')
    dest = cache / record['sha256']
    if valid(dest, record):
        return dest
    pending = dest.with_suffix('.part')
    length, offset = record['bytes'], record.get('offset', 0)
    print('Fetching', url.rsplit('/', 1)[-1], length, 'bytes', flush=True)
    for attempt in range(5):
        have = pending.stat().st_size if pending.is_file() else 0
        if have >= length:
            if valid(pending, record):
                pending.replace(dest)
                return dest
            have = 0
        headers = {'User-Agent': 'UnityLauncher-harmonyos/0.1'}
        if have or offset:
            headers['Range'] = f'bytes={offset+have}-{offset+length-1}'
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=90) as src:
                if src.status == 206:
                    expected = f'bytes {offset+have}-{offset+length-1}/'
                    if not src.headers.get('Content-Range', '').startswith(expected):
                        raise OSError('Installer returned the wrong byte range')
                elif src.status == 200 and not offset:
                    have = 0
                else:
                    raise OSError('Installer server must support HTTP ranges')
                with pending.open('ab' if have else 'wb') as out:
                    shutil.copyfileobj(src, out, BLOCK)
            if not valid(pending, record):
                raise OSError('Installer length or SHA-256 mismatch')
            pending.replace(dest)
            return dest
        except (OSError, HTTPException):
            if attempt == 4:
                raise
            time.sleep(2 ** attempt)


def unpack_android(path, names, write):
    # Apple flat package: XAR directory, gzip payload and portable ASCII cpio.
    # Read exact members only. Never run an installer or expand its paths.
    wanted = {}
    for name in names:
        if name == 'libunity.so':
            src = 'Variations/il2cpp/Release/Libs/arm64-v8a/' + name
        elif name == 'unity default resources':
            src = 'Data/Resources/' + name
            wanted['Data/' + name] = name
        else:
            src = 'Variations/il2cpp/Managed/' + name
        wanted[src] = name
    missing = set(names)
    with path.open('rb') as src:
        magic, header, _, size, _, _ = struct.unpack('>4sHHQQI', src.read(28))
        if magic != b'xar!':
            raise ValueError('Invalid Android support installer')
        src.seek(header)
        toc = ET.fromstring(zlib.decompress(src.read(size)))
        payload, = [item for item in toc.findall('.//file') if item.findtext('name') == 'Payload']
        src.seek(int(payload.findtext('data/offset')), 1)
        with gzip.GzipFile(fileobj=src) as cpio:
            while missing:
                info = cpio.read(76)
                if info[:6] != b'070707':
                    raise ValueError('Expected portable CPIO')
                name = cpio.read(int(info[59:65], 8))[:-1].decode().removeprefix('./')
                if name == 'TRAILER!!!':
                    raise ValueError('Missing APK support files: ' + str(sorted(missing)))
                n = int(info[65:76], 8)
                dest = wanted.get(name)
                if dest in missing:
                    write(dest, cpio.read(n))
                    missing.remove(dest)
                else:
                    cpio.seek(n, 1)


# NSIS file layout per PortMaster Unity pkgzip. Index offsets are generated
# once by the SDK maintainer. Only the selected assembly blocks are fetched.
def decompress(data):
    if not data.startswith((b'\x5d', b'\0\x5d', b'\1\x5d')):
        return zlib.decompress(data, -15)
    filters = [{'id': lzma.FILTER_X86}] if data[0] == 1 else []
    if data[0] in (0, 1):
        data = data[1:]
    filters.append(dict(id=lzma.FILTER_LZMA1, dict_size=int.from_bytes(data[1:5], 'little')))
    return lzma.LZMADecompressor(format=lzma.FORMAT_RAW, filters=filters).decompress(data[5:])


def chunks(data):
    pos = 0
    while pos + 3 <= len(data):
        n = int.from_bytes(data[pos:pos+3], 'little')
        if n == 0:
            break
        yield decompress(data[pos+3:pos+3+n])
        pos += 3 + n


def unpack_bcl(path, profile, write):
    data = path.read_bytes()
    mode = profile['mode']
    if mode == 'solid':
        data = b''.join(chunks(data))
    width = 4 if mode == 'plain' else 8
    mask = 1 << (8 * width - 1)
    for name, pos in profile['files'].items():
        word = int.from_bytes(data[pos:pos+width], 'little')
        start = pos + width
        dll = data[start:start+(word & (mask-1))]
        if word & mask:
            dll = b''.join(chunks(dll)) if mode == 'chunked' else decompress(dll)
        write('Bcl/' + name, dll)


def restore(root, manifest, catalog, versions, cache):
    cache.mkdir(exist_ok=True, parents=True)
    players = root / 'players'
    players.mkdir(exist_ok=True, parents=True)
    tasks = {}
    with ThreadPoolExecutor(max_workers=4) as pool:
        def submit(item):
            if item['sha256'] not in tasks:
                tasks[item['sha256']] = pool.submit(fetch, item, cache)
            return tasks[item['sha256']]

        jobs = []
        for version in versions:
            item = catalog['players'][version]
            profile = catalog['profiles'][item['profile']]
            prefix = 'players/' + version + '/'
            files = {k[len(prefix):]: v for k, v in manifest['files'].items() if k.startswith(prefix)}
            if not files or any(Path(k).is_absolute() or '..' in Path(k).parts for k in files):
                raise ValueError('Unexpected player manifest')
            dest = players / version
            if all(valid(dest / name, entry) for name, entry in files.items()):
                print('Verified cached player', version, flush=True)
                continue
            jobs.append((dest, files, profile, submit(item['android']), submit(profile)))

        for dest, files, profile, pkg, bcl in jobs:
            with tempfile.TemporaryDirectory(dir=players) as tmp:
                stage = Path(tmp) / dest.name
                (stage / 'Bcl').mkdir(parents=True)
                def write(name, raw):
                    entry = files[name]
                    if len(raw) != entry['bytes'] or hashlib.sha256(raw).hexdigest() != entry['sha256']:
                        raise ValueError('Player checksum mismatch: ' + dest.name + '/' + name)
                    (stage / name).write_bytes(raw)
                unpack_android(pkg.result(), [k for k in files if '/' not in k], write)
                unpack_bcl(bcl.result(), profile, write)
                stamp = 'core-' + files['Bcl/mscorlib.dll']['sha256']
                if 'Bcl/' + stamp in files:
                    write('Bcl/' + stamp, stamp.encode())
                if not all((stage / k).is_file() for k in files):
                    raise ValueError('Incomplete player: ' + dest.name)
                if dest.exists():
                    dest.rename(Path(tmp) / 'previous')
                stage.rename(dest)
            print('Verified player', dest.name, len(files), 'files', flush=True)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--cache', required=True, type=Path)
    cli.add_argument('--player', action='append')
    args = cli.parse_args()
    manifest = json.loads((SDK / 'manifest.json').read_bytes())
    versions = args.player or manifest['players']
    if not set(versions) <= set(manifest['players']) or len(set(versions)) != len(versions):
        cli.error('Unknown or duplicate player version')
    restore(SDK, manifest, json.loads((SDK / 'players.json').read_bytes()), versions, args.cache)
