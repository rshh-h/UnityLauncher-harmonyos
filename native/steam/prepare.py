"""Stage the opt-in ARM64 Steam client from the local HMDeck development branch."""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import subprocess
import sys

source = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('hmdeck', type=Path)
parser.add_argument('reference', type=Path, help='Root containing the pinned Proton lsteamclient headers')
parser.add_argument('--clang', default='clang++')
parser.add_argument('--output', type=Path, default=source.parents[1] / '.local/dave-bridge')
args = parser.parse_args()
out = args.output.resolve()
deck = args.hmdeck.resolve()
reference = args.reference.resolve()
pair = deck / 'patches/unity-session'
lock = json.loads((deck / 'docs/linux-steam/steam_bridge_sdk.lock.json').read_text())
for name, expected in lock['sdkSources'].items():
    if hashlib.sha256((reference / name).read_bytes()).hexdigest() != expected:
        sys.exit(f'Unexpected SDK source: {name}')
out.mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, '-B', deck / 'scripts/generate_linux_steam_bridge.py',
                '--reference', reference, '--output', out / 'generated', '--clang', args.clang], check=True)
subprocess.run([sys.executable, source / 'prepare_sdk.py', reference], cwd=out, check=True)
subprocess.run([sys.executable, source / 'bindings.py'], cwd=out, check=True)
if (out / 'allowed.inc').read_bytes() != (pair / 'allowed.inc').read_bytes():
    sys.exit('Method identifiers do not match the signed HMDeck build.')
bridge = Path('entry/src/main/cpp/linux_steam/steam_bridge')
for name in ('wire.h', 'callbacks.h'):
    target = out / 'deck' / bridge / name
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(deck / bridge / name, target)
shutil.copyfile(pair / 'channel.h', out / 'channel.h')
shutil.copyfile(source / 'client.cpp', out / 'client.cpp')
