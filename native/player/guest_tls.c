#include "guest_tls.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

// Android LP64 reserves fixed slots before ordinary thread-local variables. A HarmonyOS
// application library has no ownership of those offsets. Give each thread a private
// Android block. Do not change the host TP or the player's stack checks.
static _Thread_local uintptr_t slots[8];

void *ua_guest_slots(void)
{
    if (!slots[0]) {
        uintptr_t guard;
        do {
            if (getentropy(&guard, sizeof(guard)) != 0) abort();
            guard &= ~(uintptr_t)255;
        } while (!guard);
        slots[5] = guard;
        slots[1] = (uintptr_t)slots;
        slots[0] = (uintptr_t)slots;
    }
    return slots;
}

extern const uint8_t ua_tp_site[], ua_tp_end[], ua_tp_load[], ua_tp_return[], ua_tp_target[];
extern void ua_read_guest_tp(void);

// B imm26 is a signed displacement in instructions. Refuse a player too large
// for adjacent TLS adapters, rather than truncating the branch distance.
static int branch(uint32_t *from, uintptr_t to)
{
    intptr_t delta = (intptr_t)to - (intptr_t)from;
    if (delta % 4 || delta < -(1L << 27) || delta >= (1L << 27)) return -1;
    *from = 0x14000000u | ((uint32_t)(delta / 4) & 0x03ffffffu);
    return 0;
}

int oh_player_thread_abi(uintptr_t bias, const Elf64_Phdr *ph, size_t count, uintptr_t area)
{
    const size_t size = (uintptr_t)ua_tp_end - (uintptr_t)ua_tp_site;
    size_t used = 0;
    if (mprotect((void *)area, OH_TLS_RESERVE, PROT_READ | PROT_WRITE)) return -1;
    for (size_t i = 0; i < count; ++i) {
        if (ph[i].p_type != PT_LOAD || !(ph[i].p_flags & PF_X)) continue;
        if (ph[i].p_flags & PF_W) return -1;
        const uintptr_t start = bias + ph[i].p_vaddr;
        if (start >= area || ph[i].p_filesz > area - start || start % 4) return -1;
        for (size_t off = 0; off + 4 <= ph[i].p_filesz; off += 4) {
            uint32_t *insn = (uint32_t *)(start + off);
            // MRS Xt, TPIDR_EL0. Each adapter returns the Android TLS base in Xt.
            if ((*insn & ~31u) != 0xd53bd040u) continue;
            if (size > OH_TLS_RESERVE - used) return -1;
            uint8_t *site = (uint8_t *)(area + used);
            memcpy(site, ua_tp_site, size);
            *(uint32_t *)(site + ((uintptr_t)ua_tp_load - (uintptr_t)ua_tp_site)) |= *insn & 31;
            *(uintptr_t *)(site + ((uintptr_t)ua_tp_target - (uintptr_t)ua_tp_site)) = (uintptr_t)ua_read_guest_tp;
            uint32_t *back = (uint32_t *)(site + ((uintptr_t)ua_tp_return - (uintptr_t)ua_tp_site));
            if (branch(back, (uintptr_t)(insn + 1)) || branch(insn, (uintptr_t)site)) return -1;
            used += size;
        }
    }
    if (mprotect((void *)area, OH_TLS_RESERVE, PROT_NONE)) return -1;
    if (used) {
        if (mprotect((void *)area, used, PROT_READ | PROT_EXEC)) return -1;
        __builtin___clear_cache((char *)area, (char *)area + used);
    }
    fprintf(stderr, "[player] Android TLS reads: %zu\n", used / size);
    return 0;
}
