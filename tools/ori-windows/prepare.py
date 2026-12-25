"""Generate the original Windows player file table and bind OHOS DXVK."""
from engine import boot, build, folder, poco, work, out
import json
import sys
from bind_plugin import bind, bind_workers
from heap import reuse_large_blocks
import guest_inputs
import managed_inputs
import scene_bundle
import effect_inputs
import unity_boot

plugin = sys.argv[1:] == ['plugin']
if plugin:
    guest_inputs.FILES['wwise_guid_map.bin'] = (
        'oriwotw_Data/StreamingAssets/wwise_guid_map.bin',
        '4f568dd32d2971cc3162b82e00ef5c34d6ccbad425f0c04b455abfb817a2e07e')
    workers = (poco / 'android/workers.h').read_text()
    (work / 'pc-workers.h').write_text(bind_workers(workers))

unity_boot.config_info()
guest_inputs.generate(folder)
source = poco / 'android'
host = (source / 'host.c').read_text()
(work / 'memory.inc').write_text(host[host.index('uintptr_t host_heap('):host.index('int host_pages(')])
runtime = (source / 'boot.c').read_text()
# The Win64 heap was bounded for a phone. Reserve a contiguous 64-bit
# address range lazily on the PC, using the same bound for every query.
assert runtime.count('4ull<<30') == 2
runtime = runtime.replace('4ull<<30', 'PC_HEAP_BYTES')
# Use the machine's memory counters instead of the upstream phone profile.
start = runtime.index('    // Reproducible POCO memory profile.')
end = runtime.index('    uint64_t addressable=', start)
runtime = runtime[:start] + """
    uint64_t total, available;
    if (!pc_memory(&total, &available)) { state.last_error=8; RET(0); return; }
""" + runtime[end:]
runtime = reuse_large_blocks(runtime)
(work / 'runtime-win.inc').write_text(bind(runtime) if plugin else runtime)
inputs = [(boot.METADATA, 'global-metadata.dat'), (boot.SETTINGS, 'globalgamemanagers')]
if plugin:
    inputs.append(('oriwotw_Data/Plugins/AkSoundEngine.dll', 'AkSoundEngine.dll'))
for k in ('main', 'unityplayer', 'gameassembly'):
    name = build.MODULES[k][0]
    inputs.append((name, name))
inputs.extend((rel, name) for name, (rel, _) in guest_inputs.FILES.items())

with (work / 'inputs.inc').open('w') as f:
    for module, name in [('main', 'IMAGE'), ('unityplayer', 'UNITY')]:
        print(f'#define {name}_SHA "{build.MODULES[module][1]}"', file=f)
    print(f'#define SETTINGS_SHA "{boot.SETTINGS_SHA}"', file=f)
    for i, (name, (_, sha)) in enumerate(guest_inputs.FILES.items()):
        print(f'engine_inputs[{i}] = map_input(dir, "{name}", engine_files[{i}].size, 0, "{sha}");', file=f)

    # The PC edition has the 253 original files. No preassembled archive needed.
    parts = scene_bundle.manifest()
    with (work/'parts.inc').open('w') as inc:
        for name, offset, length, sha in parts:
            inputs.append(('oriwotw_Data/' + name, name))
            print(f'{{"{name}", {offset}, {length}, "{sha}"}},', file=inc)
    for i, name in enumerate(managed_inputs.OPTIONAL):
        if name == 'shared307.bin':
            print(f'map_shared(dir, {i});', file=f)
            continue
        if name == effect_inputs.NAME:
            rel, digest = 'oriwotw_Data/' + name, effect_inputs.SOURCE_SHA
        else:
            rel, digest = managed_inputs.SUPPLIED[name]
        inputs.append((rel, name))
        print(f'map_scene(dir, {i}, "{name}", "{digest}");', file=f)

(work/'inputs.json').write_text(json.dumps([dict(source=p, name=n) for p,n in inputs]))

# Keep Poco's validated catch sites and fixes for non-primary loop entries.
import re
import mobile_continuations
mobile_continuations.OUT = out
wrappers = re.findall(r'^EH_FRAME\((F_[a-f0-9]+)\)$', (source / 'eh_probe.h').read_text(), re.M)
with (work / 'handlers.rsp').open('w') as f:
    if plugin:
        wrappers.append('F_16471a1a0')
    print('-Wl,--wrap=F_160822790', file=f)
    for name in wrappers:
        print('-Wl,--wrap=' + name, file=f)
    for flag in mobile_continuations.build(work):
        print(f'"{flag}"', file=f)
