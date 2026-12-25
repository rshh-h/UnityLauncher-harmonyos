#define LOAD_UNITY
static unsigned graphics_presents, graphics_shaders;
static unsigned long long guest_window;
#ifdef ORI_UNITY
#include "cpu.h"
static int unity_callback(CPU *c, uint64_t target);
#else
static const unsigned long long probe_token = 0x7fba00000000ull;
static unsigned native_probe(void);
#endif
#include "runtime.inc"

const GModule gmod_unityplayer = {.name = "unused"};
const GFunc gfuncs[] = {};
const int ngfuncs = 0;
const GImport gimports[] = {};
const int ngimports = 0;
const GSection gsections[] = {};
const int ngsections = 0;
const uint64_t gimage_base = 0x140000000ull, gimage_size = 0, gentry = 0;

#include "host.h"

static uint64_t invoke(const char *name, uint64_t a, uint64_t b, uint64_t d, uint64_t e) {
    stage = name;
    CPU *c = &state.cpu;
    CPU saved = *c;
    c->rcx = gmod_gameassembly.base;
    c->rdx = G(name);
    I_kernel32_dll_GetProcAddress(c);
    uint64_t target = c->rax;
    if (!target)
        stop_reason("unknown export");
    *c = saved;
    c->rsp = (c->rsp - 0x80) & ~15ull;
    uint64_t end = c->rsp;
    PUSH(c, 0);
    c->rcx = a;
    c->rdx = b;
    c->r8 = d;
    c->r9 = e;
    if (strcmp(name, "il2cpp_assembly_get_image") && strcmp(name, "il2cpp_image_get_name"))
        LOG("calling %s\n", name);
    call_ind_slow(c, target);
    if (c->rsp != end)
        stop_reason("Win64 stack mismatch");
    uint64_t result = c->rax;
    *c = saved;
    return result;
}

#define CALL(name, ...) invoke("il2cpp_" #name, __VA_ARGS__)
#ifndef ORI_UNITY
static unsigned callbacks;
static unsigned native_probe(void) {
    ++callbacks;
    return (unsigned)getpid() + callbacks;
}

#endif

static uint64_t method_for(uint64_t array, uint64_t n, const char *dll, const char *ns, const char *klass,
                           const char *name, int arity) {
    for (uint64_t i = 0; i < n; i++) {
        uint64_t assembly = rd64(array + 8 * i);
        uint64_t image = CALL(assembly_get_image, assembly, 0, 0, 0);
        uint64_t file = CALL(image_get_name, image, 0, 0, 0);
        if (!file || strcmp(PTR(file), dll))
            continue;
        uint64_t type = CALL(class_from_name, image, G(ns), G(klass), 0);
        if (!type)
            stop_reason("class unavailable");
        uint64_t method = CALL(class_get_method_from_name, type, G(name), arity, 0);
        if (!method)
            stop_reason("method unavailable");
        LOG("found %s %s.%s\n", dll, klass, name);
        return method;
    }
    stop_reason("assembly unavailable");
    return 0;
}

static uint32_t managed_static(uint64_t method, void **args) {
    uint64_t exception = 0;
    uint64_t value = CALL(runtime_invoke, method, 0, G(args), G(&exception));
    if (!value || exception)
        stop_reason("static invocation");
    uint64_t data = CALL(object_unbox, value, 0, 0, 0);
    if (!data)
        stop_reason("unbox");
    return rd32(data);
}

static void attach_game(void) {
    stage = "attach";
    state.host =
        (Platform){now_ns(CLOCK_REALTIME) / 100 + 116444736000000000ull, host_ticks(), getpid(), getpid()};
    module = &gmod_unityplayer;
    CPU *c = guest_main();
    LOG("enter DllMain\n");
    attach_assembly(c);
    LOG("attached=%u relocations=%u\n", assembly_attached, assembly_relocs);
    size_t matched = 0;
    for (size_t i = 0; i < sizeof managed_exports / sizeof *managed_exports; i++) {
        uint64_t addr = managed_exports[i].addr;
        int pos = dispatch_index(gmod_gameassembly.funcs, gmod_gameassembly.nfuncs, addr);
        if (pos < gmod_gameassembly.nfuncs && gmod_gameassembly.funcs[pos].addr == addr)
            matched++;
    }
    LOG("exports with code=%zu\n", matched);
}

#ifndef ORI_UNITY
static int check_runtime(void) {
    attach_game();
    CALL(set_data_dir, G("C:\\Games\\oriwotw_Data\\il2cpp_data"), 0, 0, 0);
    const char *key = "UnityEngine.Time::get_frameCount()";
    uint64_t token = probe_token;
    CALL(add_internal_call, G(key), token, 0, 0);
    uint64_t resolved = CALL(resolve_icall, G(key), 0, 0, 0);
    LOG("registered=%u resolved=%d\n", internal_returns, resolved == token);
    if (resolved != token)
        stop_reason("icall lookup");
    uint64_t init = CALL(init, G("Unity Root Domain"), 0, 0, 0);
    uint64_t domain = CALL(domain_get, 0, 0, 0, 0);
    uint64_t thread = CALL(thread_current, 0, 0, 0, 0);
    uint64_t count = 0;
    if (!domain || !thread)
        stop_reason("domain or thread missing");
    uint64_t assemblies = CALL(domain_get_assemblies, domain, G(&count), 0, 0);
    LOG("init=%d domain=%d thread=%d assemblies=%llu metadata=%u workers=%u runs=%u\n", !!init, !!domain,
        !!thread, (unsigned long long)count, metadata_views, worker_count, worker_runs);
    if (!metadata_views || !assemblies || !count)
        stop_reason("metadata not loaded");
    uint64_t image = CALL(get_corlib, 0, 0, 0, 0);
    if (!image)
        stop_reason("corlib");
    uint64_t klass = CALL(class_from_name, image, G("System"), G("String"), 0);
    if (!klass)
        stop_reason("class");
    uint64_t method = CALL(class_get_method_from_name, klass, G("get_Length"), 0, 0);
    uint64_t object = CALL(string_new, G("Harmony64"), 0, 0, 0);
    if (!method || !object)
        stop_reason("managed inputs");
    uint32_t handle = CALL(gchandle_new, object, 0, 0, 0);
    if (!handle)
        stop_reason("no GC handle");
    CALL(gc_collect, 2, 0, 0, 0);
    object = CALL(gchandle_get_target, handle, 0, 0, 0);
    if (!object)
        stop_reason("no GC target");
    uint64_t exc = 0;
    uint64_t result = CALL(runtime_invoke, method, object, 0, G(&exc));
    if (exc || !result)
        stop_reason("invoke exception");
    uint64_t raw = CALL(object_unbox, result, 0, 0, 0);
    if (!raw || rd32(raw) != 9)
        stop_reason("incorrect length");
    CALL(gchandle_free, handle, 0, 0, 0);
    LOG("GC handle survived, System.String.get_Length=9\n");
    uint64_t square = method_for(assemblies, count, "__mainWisp.dll", "Swing", "FloatExtensions", "sqr", 1);
    float input = -3.5f;
    void *args[] = {&input};
    uint32_t bits = managed_static(square, args);
    float squared;
    memcpy(&squared, &bits, 4);
    LOG("game square %.2f -> %.2f\n", input, squared);
    if (squared != 12.25f)
        stop_reason("square mismatch");
    uint64_t wrap = method_for(assemblies, count, "__mainWisp.dll", "", "Utility", "Wrap", 3);
    int value, lo = 2, hi = 9;
    void *ints[] = {&value, &lo, &hi};
    for (value = -4; value < 16; value++) {
        int actual = managed_static(wrap, ints);
        if (actual != lo + ((value - lo + 7) % 7))
            stop_reason("wrap mismatch");
    }
    LOG("game wrap 20/20\n");
    // This is an ABI test using a dedicated host callback. No frame was rendered.
    uint64_t frame =
        method_for(assemblies, count, "UnityEngine.CoreModule.dll", "UnityEngine", "Time", "get_frameCount", 0);
    for (unsigned i = 1; i <= 2; i++)
        if (managed_static(frame, NULL) != (unsigned)getpid() + i || callbacks != i)
            stop_reason("callback return");
    LOG("managed to ARM64 host callback returns=%u (test only)\n", callbacks);
    return 1;
}

// One probe in an isolated, disposable player child. No graphics or game save access.
__attribute__((visibility("default"))) int ori_test(const char *dir) {
    stage = "mapping";
    if (setjmp(stopped))
        return 0;
    map_game(dir);
    return check_runtime();
}
#endif
