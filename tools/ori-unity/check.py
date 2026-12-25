"""Validate a controlled round trip independently of actual frame presentation."""
import re
from pathlib import Path
import sys


def check(path):
    log = path.read_text(errors="replace")

    def find(pattern):
        m = re.search(pattern, log, flags=re.M)
        if not m:
            raise ValueError(f'{path.name}: missing {pattern}')
        return m

    pid = find(r'^Unity 2018\.4\.24f1, child (\d+)').group(1)
    find(r'^ORI table functions=158504 imports=204 relocations=700691')
    find(r'^ORI exports with code=210')
    base = int(find(r'^libunity base=(0x[\da-f]+)').group(1), 16)
    thread = find(r'^\[fj (\d+)\] up: UnityMain thread running').group(1)
    first = find(r'^ORI Unity -> il2cpp_init #1 tid=' + thread + ' ')
    initialized = find(r'^ORI init returned=1 metadata=1 icalls=(\d+)')
    find(r'^ORI roundtrip begin assemblies=94 bindings=' + initialized.group(1) + ' ')
    name = r'UnityEngine\.Application::get_platform(?:\(\))?'
    callback = find(r'^ORI managed -> Unity ' + name + r' fn=(0x[\da-f]+) platform=(-?\d+) diagnostic=1')
    fn, platform = callback.groups()
    registered = find(r'^ORI Unity registered ' + name + ' fn=' + fn + '$')
    returned = find(r'^ORI Unity -> recompiled IL2CPP -> Unity -> boxed platform=' + platform + '$')
    game = find(r'^ORI roundtrip OK __mainWisp sqr\(-3.5\)=12.25$')
    events = [registered, first, initialized, callback, returned, game]
    if any(a.start() >= b.start() for a, b in zip(events, events[1:])):
        raise ValueError('Unexpected call order')
    offset = int(fn, 16) - base
    if offset != 0x718e30 or platform != "11":
        raise ValueError(f'Unexpected callback offset {offset:#x}')
    print(f'{path.name} pid={pid} tid={thread} registrations={initialized.group(1)} '
          f'libunity+{offset:#x} platform={platform} square=12.25')
    swaps = re.findall(r'^eglSwapBuffers OK (\d+)', log, flags=re.M)
    print('Last logged successful swap', swaps[-1] if swaps else 'none')
    calls = re.findall(r'^ORI Unity -> (il2cpp_\w+) #\d+ tid=\d+ calls=(\d+)', log, flags=re.M)
    print('Distinct player APIs', len({name for name, _ in calls}), 'last logged call', calls[-1][1])
    entered = re.findall(r'^ORI runtime -> Unity (\S+) call=', log, flags=re.M)
    completed = re.findall(r'^ORI runtime <- Unity (\S+)', log, flags=re.M)
    print('Logged engine calls', len(entered), 'returns', len(completed))
    print('Last line', log.strip().splitlines()[-1][:180])


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit('Provide the game.log file of a full run')
    for filename in sys.argv[1:]:
        check(Path(filename))
