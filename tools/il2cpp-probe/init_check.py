"""Run two independent x64 probes. Stop before the first Windows import is used."""
import hashlib
from pathlib import Path
import struct
import sys

import lief
import unicorn as uc
from unicorn import x86_const as x


def first_import(pe, name, rva):
    base = pe.optional_header.imagebase
    slots = {base + e.iat_address: d.name + '!' + str(e.name or e.ordinal)
             for d in pe.imports for e in d.entries}
    vm = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_64)
    vm.mem_map(base, pe.optional_header.sizeof_image, uc.UC_PROT_READ)
    vm.mem_write(base, raw[:pe.optional_header.sizeof_headers])
    for sec in pe.sections:
        perms = uc.UC_PROT_READ
        if sec.has_characteristic(lief.PE.Section.CHARACTERISTICS.MEM_EXECUTE):
            perms |= uc.UC_PROT_EXEC
        if sec.has_characteristic(lief.PE.Section.CHARACTERISTICS.MEM_WRITE):
            perms |= uc.UC_PROT_WRITE
        vm.mem_protect(base + sec.virtual_address, (sec.virtual_size + 4095) & ~4095, perms)
        vm.mem_write(base + sec.virtual_address, bytes(sec.content))

    # Win64 shadow space, return address, and one input string. No CRT, TLS or OS stubs.
    vm.mem_map(0x100000, 0x200000, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
    vm.reg_write(x.UC_X86_REG_RSP, 0x2fffc8)
    vm.mem_write(0x2fffc8, struct.pack('<Q', 0x400000))
    vm.mem_write(0x100000, b'Unity Root Domain\0')
    vm.reg_write(x.UC_X86_REG_RCX, base if name == 'PE entry' else 0x100000)
    vm.reg_write(x.UC_X86_REG_RDX, 1 if name == 'PE entry' else 0)
    hit = []

    def report(vm, op, address, size, value, _):
        if address in slots:
            hit.append((slots[address], vm.reg_read(x.UC_X86_REG_RIP) - base))
            vm.emu_stop()

    vm.hook_add(uc.UC_HOOK_MEM_READ, report, begin=min(slots), end=max(slots) + 7)
    vm.emu_start(base + rva, 0x400000, timeout=2000000, count=100000)
    if not hit:
        raise RuntimeError(f'{name} did not reach an import within the probe limits')
    print(name, 'read', hit[0][0], 'at RVA', hex(hit[0][1]))


if __name__ == '__main__':
    raw = Path(sys.argv[1]).read_bytes()
    if hashlib.sha256(raw).hexdigest() != '475827a37396bdfbc6678b8c430f02bcfb6fcae47162d570266911647a341a89':
        sys.exit('Unexpected input')
    pe = lief.parse(raw)
    init = next(e.address for e in pe.get_export().entries if e.name == 'il2cpp_init')
    first_import(pe, 'PE entry', pe.optional_header.addressof_entrypoint)
    first_import(pe, 'il2cpp_init', init)
