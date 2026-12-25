import hashlib
from zipfile import ZipFile
import struct

if not __debug__:
    raise SystemExit("Run without -O")

def sections(stream):
    stream.seek(0)
    header=stream.read(64)
    assert header[:5]==b'\x7fELF\x02' and struct.unpack_from('<HH',header,16)==(3,183)
    off=struct.unpack_from('<Q',header,40)[0]
    stride,count,index=struct.unpack_from('<HHH',header,58)
    stream.seek(off)
    entries=[struct.unpack('<II4QII2Q',stream.read(stride)) for i in range(count)]
    stream.seek(entries[index][4])
    names=stream.read(entries[index][5])
    result={}
    for n,_,flags,address,offset,size,*_ in sorted(entries,key=lambda x:x[4]):
        name=names[n:].split(b'\0')[0]
        if not flags&2 or name in (b'.bss',b'.tbss'):continue
        stream.seek(offset)
        digest=hashlib.sha256()
        for i in range(0,size,1024*1024):
            digest.update(stream.read(min(size-i,1024*1024)))
        result[name]=(address,size,digest.hexdigest())
    return result


if __name__ == "__main__":
    with ZipFile('test.hap') as z:
        assert b'ORI dlopen' in z.read('libs/arm64-v8a/libplayer.so')
        assert b'/Recompile' in z.read('ets/modules.abc')
        assert not any(n.endswith(('GameAssembly.dll','global-metadata.dat')) for n in z.namelist())
        with z.open('libs/arm64-v8a/liboriarm.so') as lib,open('liboriarm.so','rb') as original:
            left=sections(lib)
            right=sections(original)
            print('ELF',len(left),len(right),left[b'.text'])
            assert left==right
