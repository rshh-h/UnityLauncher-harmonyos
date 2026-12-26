"""Check the signed HAP's players, PC manifest and allocated ELF sections."""
from pathlib import Path
import sys
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ori-reuse'))
from verify import sections

name = 'libpc_' + sys.argv[1] + '.so'
with ZipFile('test.hap') as hap:
    assert b'pc_start_v1' in hap.read('libs/arm64-v8a/libplayer.so')
    originals = ('GameAssembly.dll', 'global-metadata.dat', 'liboriarm.so',
                 'UnityPlayer.dll', 'AkSoundEngine.dll', 'oriwotw.exe')
    assert not any(n.endswith(originals) for n in hap.namelist())
    assert hap.read('resources/rawfile/players/2018.4.24f1/pc-v1-' + sys.argv[1] + '.json') == Path('inputs.json').read_bytes()
    players = Path(__file__).resolve().parents[2] / 'launcher/entry/src/main/resources/rawfile/players'
    for engine in players.glob('*/libunity.so'):
        assert hap.read('resources/rawfile/players/' + engine.relative_to(players).as_posix()) == engine.read_bytes()
    for lib in [name, 'libdxohos.so']:
        path = 'libs/arm64-v8a/' + lib
        with hap.open(path) as packed, open('demo-windows/launcher/entry/' + path, 'rb') as source:
            actual = sections(packed)
            assert actual == sections(source)
            print('verified ARM64 ELF sections', len(actual), 'text', actual[b'.text'])
