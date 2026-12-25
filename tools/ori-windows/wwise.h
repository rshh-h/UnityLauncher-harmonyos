// A pinned, translated PE plugin. It uses the same guest CPU and lifetime as Unity.
#include "plugin/ak.h"
#include <string.h>

static unsigned ak_entered, ak_refs, ak_lookups;
extern unsigned current_guest_worker(void);
#define AK_PATH "C:\\Games\\oriwotw_Data\\Plugins\\AkSoundEngine.dll"
#define AK_API 0x7fbc00000000ull

static int ak_library(uint64_t p, int wide) {
    if (!p) return 0;
    uint64_t leaf = p;
    unsigned step = wide ? 2 : 1;
    for (unsigned i = 0; i < 300; ++i, p += step) {
        unsigned ch = wide ? rd16(p) : rd8(p);
        if (ch == '/' || ch == '\\') leaf = p + step;
        if (!ch) return dx_equal(leaf, "aksoundengine", wide) || dx_equal(leaf, "aksoundengine.dll", wide);
    }
    return 0;
}

static void ak_tls(CPU *c) {
    static _Alignas(16) unsigned char data[65][16];
    _Static_assert(AK_TLS_END - AK_TLS_START <= sizeof data[0], "Unexpected Wwise TLS");
    unsigned worker = current_guest_worker();
    uint64_t slot = rd64(c->gsbase + 0x58) + 3 * 8;
    if (!rd64(slot)) {
        memcpy(data[worker], PTR(AK_TLS_START), AK_TLS_END - AK_TLS_START);
        wr64(slot, G(data[worker]));
    }
}

static uint64_t ak_load(CPU *c) {
    const GModule *m = &gmod_aksoundengine;
    if (!ak_entered) {
        for (int i = 0; i < m->nimports; ++i) wr64(m->imports[i].slot, AK_API + 16ull * i);
        wr32(AK_TLS_INDEX, 3);
        ak_entered = 1;
        fprintf(stderr, "ORI Wwise DllMain start\n");
        if (!(unsigned)guest_call(c, m->entry, 3, (uint64_t[]){m->base, 1, 0}))
            boot_stop(BAD_STATE, "Wwise DllMain failed", m->entry, 0);
        fprintf(stderr, "ORI Wwise DllMain returned true\n");
    }
    ++ak_refs;
    return m->base;
}

static uint64_t ak_export(uint64_t name) {
    if (name >= 65536) {
        for (unsigned i = 0; i < sizeof ak_exports / sizeof *ak_exports; ++i) {
            if (!strcmp(PTR(name), ak_exports[i].name)) {
                if (ak_lookups++ < 24) fprintf(stderr, "ORI Wwise resolved %.100s\n", ak_exports[i].name);
                return ak_exports[i].address;
            }
        }
    }
    state.last_error = 127;
    return 0;
}

// These four registered PE paths use the ASCII subset of the guest code page.
// Keep truncation and last-error handling in sync with GetModuleFileNameW.
void I_kernel32_dll_GetModuleFileNameA(CPU *c) {
    const char *path = NULL;
    if (!A0 || A0 == gimage_base) path = "C:\\Games\\oriwotw.exe";
    else if (A0 == gmod_aksoundengine.base && ak_entered) path = AK_PATH;
    else if (module && A0 == module->base) path = "C:\\Games\\UnityPlayer.dll";
    else if (assembly_entered && A0 == gmod_gameassembly.base) path = "C:\\Games\\GameAssembly.dll";
    unsigned cap = A2;
    if (!path || !A1 || !cap) {
        state.last_error = path ? 87 : 126;
        RET(0);
        return;
    }
    size_t len = strlen(path);
    size_t bytes = len < cap ? len : cap - 1;
    memcpy(PTR(A1), path, bytes);
    wr8(A1 + bytes, 0);
    if (len >= cap) state.last_error = 122;
    RET(len < cap ? len : cap);
}

void I_kernel32_dll_GetModuleHandleExW(CPU *c);
void I_kernel32_dll_GetModuleHandleExA(CPU *c) {
    if ((A0 & 4) || !A1) {
        I_kernel32_dll_GetModuleHandleExW(c);
        return;
    }
    uint16_t name[300];
    for (unsigned i = 0; i < sizeof name / sizeof *name; ++i) {
        name[i] = rd8(A1 + i);
        if (!name[i]) {
            CPU wide = *c;
            wide.rdx = G(name);
            I_kernel32_dll_GetModuleHandleExW(&wide);
            RET(wide.rax);
            return;
        }
    }
    state.last_error = 126;
    RET(0);
}
