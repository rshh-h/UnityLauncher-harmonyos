"""Validate a captured single-process OHOS game.log without publishing raw logs."""
from pathlib import Path
import argparse
import re

parser = argparse.ArgumentParser()
parser.add_argument('log', type=Path)
parser.add_argument('--keyboard', action='store_true')
parser.add_argument('--plugin', action='store_true', help='require successful DLL attach and function lookup')
parser.add_argument('--forest', action='store_true', help='check the observed prologue-to-forest route and clean exit')
args = parser.parse_args()
log = args.log.read_bytes().decode('utf-8', errors='replace')

def require(condition, why):
    if not condition:
        raise SystemExit(why)

children = re.findall(r'^Unity 2018\.4\.24f1, child (\d+)$', log, re.M)
require(len(children) == 1, 'Expected one complete player session')
verified = re.findall(r'^ORI verified (.+) (\d+)$', log, re.M)
files = dict(verified)
require({'oriwotw.exe', 'GameAssembly.dll', 'UnityPlayer.dll', 'global-metadata.dat',
         'level0', 'globalgamemanagers', 'sharedassets0.assets'} <= files.keys(), 'Missing engine or scene inputs')
plugin = 'AkSoundEngine.dll' in files
require(len(verified) == len(dict(verified)) == 419 + int(plugin) + int('wwise_guid_map.bin' in files), 'Incomplete or repeated input checks')
tables = re.findall(r'^ORI table functions=(\d+)', log, re.M)
require(tables == ['158504', '60964'] + (['7300'] if plugin else []), 'Expected full game and engine tables')
require('VK_OHOS_surface' in log and 'ORI DX surface ' in log, 'Missing OHOS surface')
frames = [tuple(map(int, f)) for f in re.findall(
    r'^ORI DX present=(\d+) draws=(\d+) shaders=(\d+) scene=(\d+)$', log, re.M)]
require(frames and frames[0][0] == 1 and frames[0][1], 'No first frame with draw calls')
require(all(a[0] < b[0] and a[1] <= b[1] for a, b in zip(frames, frames[1:])), 'Nonmonotonic render counters')
print('child', children[0], 'verified', len(verified), 'tables', *tables)
print('presents draws shaders scene_bytes')
for frame in frames:
    if frame[0] in (1, 60, 600, 4200, 4260) or frame == frames[-1]:
        print(*frame)
print('SPIR-V capability 54 errors', log.count('Unsupported capability (54)'))
print('vertex shader errors', log.count('D3D shader create error for vertex shader'))
print('pipeline errors', log.count('Failed to compile pipeline'))
if plugin:
    attached = 'ORI Wwise DllMain returned true' in log
    names = re.findall(r'^ORI Wwise resolved (.+)$', log, re.M)
    print('Wwise attached', attached, 'logged export lookups', len(names))
    if args.plugin:
        require(attached and names, 'Missing Wwise initialization or function lookup')
elif args.plugin:
    raise SystemExit('Missing original Wwise input')
heap = [tuple(map(int, row)) for row in re.findall(
    r'^ORI heap reserved=(\d+) used=(\d+) free_large=(\d+)$', log, re.M)]
if heap:
    require(all(0 <= idle <= used <= limit for limit, used, idle in heap), 'Invalid guest heap measurements')
    print('heap reserved used free_large at high water', *max(heap, key=lambda row: row[1]))
levels = re.findall(r'^ORI level input (level[0-9]+) bytes=[1-9][0-9]* frame=([0-9]+)$', log, re.M)
if levels:
    print('level first reads', ' '.join(f'{name}@{frame}' for name, frame in levels))
events = re.findall(r'^ORI consumed keyboard events=(\d+)', log, re.M)
print('key presses consumed', events[-1] if events else 0)
for line in log.splitlines():
    if line.startswith(('ORI halt ', 'ORI Windows init=', 'ORI DX calls=', 'END ')):
        print(line)
if args.keyboard:
    require(events and int(events[-1]) >= 2, 'Expected at least two consumed key presses')
if args.forest:
    # Use original file reads as checkpoints. Only the user-visible game
    # window can establish whether a key actually moved the character.
    route = ('level8', 'level70', 'level296', 'level288', 'level301', 'level299')
    checkpoints = [(name, int(frame)) for name, frame in levels if name in route]
    require(tuple(name for name, _ in checkpoints) == route, 'Missing or out-of-order prologue and forest reads')
    markers = [frame for _, frame in checkpoints]
    require(markers == sorted(markers), 'Nonmonotonic first-read frames')
    require(frames[-1][0] > markers[-1], 'No frame sample after the forest read')
    forest = log.split('ORI level input level299 bytes=', 1)[1]
    require(len(re.findall(r'^ORI consumed keyboard events=', forest, re.M)) >= 2,
            'Missing input after the forest read')
    require(re.findall(r'^ORI halt .*?detail=(\S+)', log, re.M) == ['close'] and '\nEND ' in forest,
            'Missing clean launcher exit')
    print('forest reads, frame submission, input and launcher exit confirmed')
