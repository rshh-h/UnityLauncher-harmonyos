"""Compare all backed, allocated ELF sections with the signed HAP."""
from pathlib import Path
import sys
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ori-reuse'))
from verify import sections

lib = 'libs/arm64-v8a/libil2cpp.so'
with ZipFile(sys.argv[1]) as hap:
    assert b'ori_configure' in hap.read('libs/arm64-v8a/libplayer.so')
    assert not any(n.endswith(('GameAssembly.dll', 'global-metadata.dat')) for n in hap.namelist())
    with hap.open(lib) as packed, open('project/launcher/entry/' + lib, 'rb') as source:
        actual = sections(packed)
        assert actual == sections(source)
        print('verified ARM64 ELF sections', len(actual), 'text', actual[b'.text'])
