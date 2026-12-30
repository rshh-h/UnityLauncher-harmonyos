"""Maintainer utility. Pin installer ranges against an already tested SDK manifest."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
LOCAL = ROOT / '.local'
CHUNK = 2 << 20


def sha(path):
    with path.open('rb') as stream:
        digest = hashlib.sha256()
        for data in iter(lambda: stream.read(1 << 20), b''):
            digest.update(data)
        return digest.hexdigest()


def download(url, start, stop, path):
    if path.exists() and path.stat().st_size == stop - start:
        return
    subprocess.run(['curl', '-fsSL', '--retry', '4', '--retry-all-errors', '--max-time', '600',
                    '-r', f'{start}-{stop - 1}', url, '-o', path], check=True)
    if path.stat().st_size != stop - start:
        raise ValueError(f'Wrong installer range: {path}')


def solid_offsets(v, url, first, last):
    # Unity 6 solid NSIS installers consist of 2 MiB decompressed chunks.
    # Only maintainers walk the length words. Consumers fetch the exact span.
    block = 32 << 20
    cache = {}
    def read(pos, size):
        data = b''
        while len(data) < size:
            idx, rel = divmod(pos + len(data), block)
            if idx not in cache:
                path = LOCAL / f'nsis-{v}-{idx}'
                download(url, idx * block, (idx + 1) * block, path)
                cache[idx] = path
            with cache[idx].open('rb') as stream:
                stream.seek(rel)
                data += stream.read(size - len(data))
        return data
    head = read(0, 8 << 20)
    fh = head.index(b'\xef\xbe\xad\xdeNullsoftInst') - 4
    if fh % 512:
        raise ValueError('Unrecognized NSIS header')
    pos = fh + 36
    header = int.from_bytes(head[fh + 20:fh + 24], 'little') + 8
    for index in range(-((header + CHUNK - 1) // CHUNK), (last - 1) // CHUNK + 1):
        if index == first // CHUNK:
            start = pos
        n = int.from_bytes(read(pos, 3), 'little')
        if not n:
            raise ValueError('Unexpected end of NSIS data')
        pos += n + 3
    return start, pos


def profile(v, names):
    layout = json.loads((LOCAL / f'ranges-{v}.json').read_bytes())
    files = {f: layout['files'][f] for f in sorted(names)}
    width = 8 if layout['chunked'] else 4
    start = min(off for off, _ in files.values())
    stop = max(off + width + size for off, size in files.values())
    base = start
    if layout.get('solid'):
        base = start // CHUNK * CHUNK
        start, stop = solid_offsets(v, layout['url'], start, stop)
    out = LOCAL / f'bcl-{v}.range'
    download(layout['url'], start, stop, out)
    print(v, 'BCL', start, stop, flush=True)
    return dict(url=layout['url'], offset=start, bytes=stop-start, sha256=sha(out),
                mode='solid' if layout.get('solid') else 'chunked' if width == 8 else 'plain',
                files={f: off-base for f, (off, _) in files.items()})


def android(v):
    release = json.loads((LOCAL / f'unity-{v}.json').read_bytes())['results'][0]
    module = next(m for d in release['downloads'] if d['platform'] == 'MAC_OS'
                  for m in d['modules'] if m['id'] == 'android')
    path = LOCAL / f'unity-{v}.pkg'
    if v != release['version'] or path.stat().st_size != module['downloadSize']['value']:
        raise ValueError('Incorrect Android package for ' + v)
    return dict(url=module['url'], bytes=path.stat().st_size, sha256=sha(path))


def main(sdk):
    manifest = json.loads((sdk / 'manifest.json').read_bytes())
    versions = manifest['players']
    profiles = {}
    players = {}
    for v in versions:
        selected = '6000.0.61f1' if v.startswith(('2017.', '2019.')) else v
        players[v] = dict(profile=selected)
        prefix = 'players/' + v + '/Bcl/'
        profiles.setdefault(selected, set()).update(
            name[len(prefix):] for name in manifest['files']
            if name.startswith(prefix) and name.endswith('.dll'))
    with ThreadPoolExecutor(max_workers=5) as pool:
        jobs = {v: pool.submit(profile, v, names) for v, names in profiles.items()}
        for v in versions:
            players[v]['android'] = android(v)
        result = dict(format=1, players=players, profiles={v: job.result() for v, job in jobs.items()})
    (Path(__file__).parent / 'players.json').write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main(Path(sys.argv[1]))
