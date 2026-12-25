"""Extend Poco's hash-pinned Win64 loader with the translated plugin."""
def bind(runtime):
    def edit(original, changed, count=1):
        nonlocal runtime
        if runtime.count(original) != count:
            raise ValueError('Unexpected upstream loader at ' + original)
        runtime = runtime.replace(original, changed)

    edit('static int ak_library(uint64_t p,int wide){return 0;}', '#include "wwise.h"')
    edit('if(ak_library(A0,1)){RET(AK_HANDLE);return;}', 'if(ak_library(A0,1)){RET(ak_load(c));return;}', 3)
    edit('if(ak_library(A0,0)){RET(AK_HANDLE);return;}', 'if(ak_library(A0,0)){RET(ak_load(c));return;}')
    start = runtime.index('K(GetModuleHandleW) {')
    end = runtime.index('static uint64_t loaded_image', start)
    query = runtime[start:end]
    edit(query, query.replace('RET(ak_load(c))', 'if (!ak_entered) state.last_error=126; RET(ak_entered ? gmod_aksoundengine.base : 0)'))
    edit('static uint64_t loaded_image(uint64_t pc){', '''static uint64_t loaded_image(uint64_t pc){
    if (ak_entered && pc-gmod_aksoundengine.base < gmod_aksoundengine.size) return gmod_aksoundengine.base;''')
    edit('static unsigned *image_ref(uint64_t h){', '''static unsigned *image_ref(uint64_t h){
    if (ak_entered && h==gmod_aksoundengine.base) return &ak_refs;''')
    check = '    else if(module && A0==module->base) path='
    edit(check, '    else if(ak_entered && A0==gmod_aksoundengine.base) path=u"" AK_PATH;\n' + check)
    edit('K(GetProcAddress) {', '''K(GetProcAddress) {
    if (ak_entered && A0==gmod_aksoundengine.base) { RET(ak_export(A1)); return; }''')
    edit('    lo=dispatch_index(funcs,count,target);', '''    if (ak_entered) {
        const GModule *m = &gmod_aksoundengine;
        if (target-m->base < m->size) {
            ak_tls(c);
            funcs=m->funcs;
            count=m->nfuncs;
        } else if (!(target & 15) && (target-AK_API)/16 < (unsigned)m->nimports) {
            m->imports[(target-AK_API)/16].fn(c);
            c->rsp+=8;
            return;
        }
    }
    lo=dispatch_index(funcs,count,target);''')
    edit('enum { GUEST_CPUS=4 };', 'static unsigned GUEST_CPUS;')
    edit('enum { GUEST_MASK=(1u<<GUEST_CPUS)-1 };', '#define GUEST_MASK ((1u<<GUEST_CPUS)-1)')
    edit('#include "workers.h"', '#include "pc-workers.h"')
    return runtime


def bind_workers(source):
    """Make a wait-any thread runnable as soon as one of its handles is ready."""
    anchor = 'static int schedule_worker(CPU *c,int may_wait) {'
    assert source.count(anchor) == 1
    source = source.replace(anchor, '#include "wait_any.h"\n' + anchor)
    anchor = '        if(next->suspended || next->finished)continue;'
    assert source.count(anchor) == 1
    source = source.replace(anchor, anchor + '\n        if (wait_sets[id].count && first_ready(id) < 0) continue;')
    anchor = '        active_worker=id;'
    assert source.count(anchor) == 1
    source = source.replace(anchor, '''        if (!set_worker_mask(next->affinity))
            boot_stop(BAD_STATE, "worker CPU mask", c->fn, id);
''' + anchor)
    start = source.index('K(SetThreadAffinityMask){')
    end = source.index('K(GetNumaHighestNodeNumber)', start)
    return source[:start] + 'K(SetThreadAffinityMask){set_guest_affinity(c, thread_index(A0));}\n' + source[end:]
