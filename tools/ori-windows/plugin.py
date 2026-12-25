"""Translate the matching original Wwise Win64 DLL with the same ARM64 backend."""
from concurrent.futures import ProcessPoolExecutor
import json
import multiprocessing
import subprocess
from engine import build, boot, work
import bulk_unity as bulk
import recomp64 as rc
import ak_bridge

name = 'AkSoundEngine.dll'
bulk.image = boot.GAME / 'oriwotw_Data/Plugins' / name
bulk.digest = ak_bridge.SHA
bulk.base = 0x180000000
folder = bulk.dest = work / 'plugin'
folder.mkdir(exist_ok=True)
bulk.init()
pe = rc.TR.pe
assert not pe.delta and not pe.tls['callbacks'] and pe.tls['zero'] == 0
assert pe.entry in rc.TR.funcs
assert all(addr in rc.TR.funcs or addr >= pe.sections[2][1] for addr in pe.exports.values())
functions = sorted(rc.TR.funcs)
imports = sorted(set(pe.iat.values()))
header = '#pragma once\n#include "cpu.h"\n#include "boot.h"\n'
header += ''.join(f'void I_{rc.cname(sym)}(CPU *c);\n' for sym in imports)
(folder/'imports.h').write_text(header)
(folder/'funcs.h').write_text(header + ''.join(f'void F_{addr:x}(CPU *c);\n' for addr in functions))
with ProcessPoolExecutor(6, mp_context=multiprocessing.get_context('fork')) as pool:
    reports = list(pool.map(bulk.generate, range((len(functions)+95)//96)))
assert not any(r[2] for r in reports)
rc.write_module_tables(str(folder), 'aksoundengine', pe, imports)
tables = folder/'tables.c'
tables.write_text(tables.read_text().split('void rt_register_module_tls')[0])
bulk.compile_one('tables')
(folder/'objects.rsp').write_text('\n'.join(r[0]+'.o' for r in reports))
subprocess.run([build.BIN/'ld.lld.exe','-r','-o','plugin.o','@objects.rsp','tables.o'],cwd=folder,check=True)
with (folder/'ak.h').open('w') as f:
    print('extern const GModule gmod_aksoundengine;', file=f)
    for field in ('start','end','index'):
        print(f'#define AK_TLS_{field.upper()} {pe.tls[field]:#x}ull',file=f)
    print(f'#define AK_SHA "{bulk.digest}"\n#define AK_SIZE {bulk.image.stat().st_size}',file=f)
    print('static const struct { const char *name; uint64_t address; } ak_exports[] = {',file=f)
    for symbol, addr in sorted(pe.exports.items()):
        print(f'{{{json.dumps(symbol)}, {addr:#x}ull}},',file=f)
    print('};',file=f)
print(f'funcs={len(functions)} imports={len(imports)} exports={len(pe.exports)} unsupported={sum(r[3] for r in reports)}')
