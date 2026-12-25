"""Produce an independent reference for the getter batch in the device log."""
import hashlib
from pathlib import Path
import struct
import sys
import re
import lief
from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_PROT_EXEC, UC_PROT_READ
from unicorn.x86_const import UC_X86_REG_RIP, UC_X86_REG_RSP, UC_X86_REG_RAX, UC_X86_REG_RCX

CODE, ARG, STACK, STOP = 0x100000, 0x200000, 0x300000, 0x400000
MASK = 0xffffffff

def inputs():
    yield bytes(4096)
    yield b'\xff' * 4096
    seed = 5845748
    for _ in range(98):
        data = bytearray()
        for _ in range(1024):
            seed = (1664525 * seed + 1013904223) & MASK
            data.extend(struct.pack('<I', seed))
        yield data

def verify(dll, report):
    assert hashlib.sha256(dll.read_bytes()).hexdigest() == (
        '475827a37396bdfbc6678b8c430f02bcfb6fcae47162d570266911647a341a89')
    pe = lief.parse(str(dll))
    offsets = {s.name: s.address for s in pe.get_export().entries}
    if '\nGET m' in report:
        meta = (dll.parent/'global-metadata.dat').read_bytes()
        assert hashlib.sha256(meta).hexdigest() == (
            'c3704eeaab71f0199cfda92dd209799a168bf0f9229e8eb8becd0446d52b35be')
        tables = list(struct.iter_unpack('<II',meta[8:272]))
        strings = tables[2][0]
        start,size = tables[5]
        methods = list(struct.iter_unpack('<11i4H',meta[start:start+size]))
        count = max(row[5] for row in methods)+1
        sec = bytes(pe.get_section('.rdata').content)
        needle = struct.pack('<Q',count)
        assert sec.count(needle)==1
        va = struct.unpack_from('<Q',sec,sec.index(needle)+8)[0]
        base = pe.optional_header.imagebase
        pointers = pe.get_content_from_virtual_address(va-base, count*8)
        start,size = tables[21]
        for row in struct.iter_unpack('<10I',meta[start:start+size]):
            if meta.startswith(b'__mainWisp.dll\0',strings+row[0]):
                begin,end = row[2],row[2]+row[3]
                break
        for row in methods:
            index = row[5]
            if (begin <= row[1] < end and index >= 0 and not row[11]&16 and
                not row[-1] and meta.startswith(b'get_',strings+row[0])):
                offsets[f'm{index}'] = struct.unpack_from('<Q',pointers,index*8)[0]-base
    result = bytearray()
    vectors = [bytes(v) for v in inputs()]
    targets = []
    for line in report.splitlines():
        if not line.startswith('GET '):
            continue
        _, name, width, relative = line.split()
        targets.append(name)
        vm = Uc(UC_ARCH_X86, UC_MODE_64)
        vm.mem_map(CODE, 4096, UC_PROT_READ | UC_PROT_EXEC)
        vm.mem_map(ARG, 4096, UC_PROT_READ)
        vm.mem_map(STACK, 4096, UC_PROT_READ)
        vm.mem_write(CODE, bytes(pe.get_content_from_virtual_address(offsets[name], 32)))
        vm.mem_write(STACK, struct.pack('<Q', STOP))
        for data in vectors:
            vm.mem_write(ARG, data)
            vm.reg_write(UC_X86_REG_RCX, ARG)
            vm.reg_write(UC_X86_REG_RAX, 0)
            vm.reg_write(UC_X86_REG_RSP, STACK)
            vm.emu_start(CODE, STOP, count=32)
            assert vm.reg_read(UC_X86_REG_RIP) == STOP and vm.reg_read(UC_X86_REG_RSP) == STACK + 8
            value = vm.reg_read(UC_X86_REG_RAX)
            if int(relative):
                value -= ARG
            result.extend(struct.pack('<Q', value & ((1 << (8 * int(width))) - 1)))
    assert targets and len(targets)==len(set(targets))
    managed = [offsets[t] for t in targets if t.startswith('m')]
    print('game getters',len(managed),'distinct addresses',len(set(managed)))
    digest = hashlib.sha256(result).hexdigest()
    print(len(targets), 'methods,', len(result)//8, 'results, sha256', digest)
    assert len(targets) == 2555 and len(managed) == 2505 and len(set(managed)) == 535
    return digest


def compare(dll, cold, warm):
    def lines(report, prefix):
        return [s for s in report.splitlines() if s.startswith(prefix)]

    assert lines(cold, 'GET ') == lines(warm, 'GET ')
    assert lines(cold, 'ELF arm64 ') == lines(warm, 'ELF arm64 ') and len(lines(cold, 'ELF arm64 ')) == 1
    first = re.search(r'^MODE pid=(\d+) mode=compile$', cold, re.M)
    second = re.search(r'^MODE pid=(\d+) mode=reload$', warm, re.M)
    assert first and second and first[1] != second[1]
    assert 'CLEAN rmdir=0' in warm
    digest = verify(dll, cold)
    for report, expected in [(cold, ['memory', 'player']), (warm, ['player'])]:
        results = [s.split() for s in lines(report, 'RESULT ')]
        assert all(row[2:] == ['255500', digest] for row in results), results
        assert [row[1] for row in results if row[1] != 'dlopen'] == expected, results
        print('Verified', [row[1] for row in results])


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Run with assertions enabled.')
    if len(sys.argv) != 4:
        sys.exit('Usage: reference.py GameAssembly.dll compile.log reload.log')
    compare(Path(sys.argv[1]), Path(sys.argv[2]).read_text(), Path(sys.argv[3]).read_text())
