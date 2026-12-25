"""Build a private translation unit around the Poco runtime. Keep both checkouts pristine."""
from translate import poco, out

source = poco / 'android'
boot = (source / 'boot.c').read_text()
# Run just GameAssembly. No WinMain, Windows Unity, DirectX or graphics fallback.
start = boot.index('static void activate(CPU *c)')
end = boot.index('\n#endif', start)
boot = boot[:start] + '''static void activate(CPU *c) {
    boot_stop(BAD_STATE,"unexpected Windows UnityMain",c->fn,0);
}''' + boot[end:]
dx = (source / 'guest_dx.h').read_text()
dx = dx[:dx.index('extern uint32_t native_dx')]
dx += '''static void guest_graphics(CPU *c, uint64_t addr) {
    boot_stop(BAD_STATE,"unexpected DirectX",c->fn,addr);
}'''
boot = boot.replace('#include "guest_dx.h"', dx)
# Preserve Windows guest data and implicit stack alignment without the Windows player.
boot = boot.replace('1280*1024*1024', '128*1024*1024')
boot = boot.replace('if(module && is_module(A0,"unityplayer.dll"))',
                    'if(module && module->size && is_module(A0,"unityplayer.dll"))')
# Reuse the upstream initialization of the main guest CPU, TEB and PEB.
a = boot.index('    CPU *c=&state.cpu;', boot.index('_Noreturn void boot_start('))
b = boot.index('    call_ind_slow(c,gentry);', a)
boot += '\nstatic CPU *guest_main(void) {\n' + boot[a:b] + '''
    wr64(c->gsbase+0x58, G(tls_slots));
    return c;
}
'''
# A single named guest-to-host call for the isolated ABI round trip. No game session.
entry = 'void call_ind_slow(CPU *c, uint64_t target) {'
assert boot.count(entry) == 1
boot = boot.replace(entry, entry + '''
#ifdef ORI_UNITY
    if (unity_callback(c, target)) return;
#else
    if (target == probe_token) {
        c->rax = native_probe();
        c->rsp += 8;
        return;
    }
#endif
''')
(out / 'runtime.inc').write_text(boot)
