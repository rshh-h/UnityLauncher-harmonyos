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

#include <CryptoArchitectureKit/crypto_digest.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LOG(...) fprintf(stderr, "ORI " __VA_ARGS__)
#ifdef ORI_UNITY
static _Noreturn void stop_trial(void) {
    fflush(stderr);
    _exit(70);
}
#else
static jmp_buf stopped;
static _Noreturn void stop_trial(void) { longjmp(stopped, 1); }
#endif
static const char *stage;
static void stop_reason(const char *why) {
    LOG("stop stage=%s reason=%s\n", stage, why);
    stop_trial();
}
_Noreturn void boot_stop(unsigned code, const char *detail, uint64_t at, uint64_t extra) {
    LOG("halt stage=%s code=%u detail=%.100s at=%llx extra=%llx metadata=%u workers=%u runs=%u\n", stage, code,
        detail ? detail : "-", (unsigned long long)at, (unsigned long long)extra, metadata_views, worker_count,
        worker_runs);
    stop_trial();
}

static uint64_t now_ns(clockid_t source) {
    struct timespec time;
    clock_gettime(source, &time);
    return time.tv_sec * 1000000000ull + time.tv_nsec;
}
uint64_t host_ticks(void) { return now_ns(CLOCK_MONOTONIC); }
uint64_t thread_clock_100ns(void) { return now_ns(CLOCK_THREAD_CPUTIME_ID) / 100; }
void host_delay(uint64_t ns) {
    struct timespec t = {ns / 1000000000ull, ns % 1000000000ull};
    nanosleep(&t, NULL);
}
void calendar_time(uint16_t *out, int local) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    struct tm date;
    if (local)
        localtime_r(&t.tv_sec, &date);
    else
        gmtime_r(&t.tv_sec, &date);
    uint16_t fields[] = {date.tm_year + 1900, date.tm_mon + 1, date.tm_wday, date.tm_mday,
                         date.tm_hour,        date.tm_min,     date.tm_sec,  t.tv_nsec / 1000000};
    memcpy(out, fields, sizeof(fields));
}
int host_usage_100ns(uint64_t *user, uint64_t *system) {
    struct rusage u;
    if (getrusage(RUSAGE_SELF, &u))
        return 0;
    *user = u.ru_utime.tv_sec * 10000000ull + u.ru_utime.tv_usec * 10;
    *system = u.ru_stime.tv_sec * 10000000ull + u.ru_stime.tv_usec * 10;
    return 1;
}
void host_random(void *dest, size_t len) {
    FILE *stream = fopen("/dev/urandom", "rb");
    if (!stream || fread(dest, 1, len, stream) != len)
        stop_reason("random input unavailable");
    fclose(stream);
}
int host_pages(uintptr_t addr, size_t size, unsigned mode) {
    int prot = mode == 4 ? PROT_READ | PROT_WRITE : mode == 2 ? PROT_READ : PROT_NONE;
    return mprotect((void *)addr, size, prot);
}

static void *map_input(const char *root, const char *name, size_t len, uint64_t base, const char *expected) {
    char path[PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", root, name);
    int fd = open(path, O_RDONLY);
    struct stat info;
    if (fd < 0 || fstat(fd, &info) || info.st_size != len)
        stop_reason("input size");
    void *buf = mmap(PTR(base), len, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (buf == MAP_FAILED || (base && G(buf) != base))
        stop_reason("input mapping");
    Crypto_DataBlob in = {buf, len}, out = {0};
    OH_CryptoDigest *ctx = NULL;
    if (OH_CryptoDigest_Create("SHA256", &ctx) || OH_CryptoDigest_Update(ctx, &in) ||
        OH_CryptoDigest_Final(ctx, &out) || out.len != 32)
        stop_reason("digest");
    char hex[65];
    for (size_t i = 0; i < 32; i++)
        snprintf(hex + 2 * i, 3, "%02x", out.data[i]);
    OH_Crypto_FreeDataBlob(&out);
    OH_DigestCrypto_Destroy(ctx);
    if (strcmp(hex, expected))
        stop_reason("unexpected input");
    LOG("verified %s %zu\n", name, len);
    return buf;
}

static void map_game(const char *dir) {
    const GModule *m = &gmod_gameassembly;
    uint8_t *file = map_input(dir, "GameAssembly.dll", ASSEMBLY_FILE_SIZE, 0,
                              "475827a37396bdfbc6678b8c430f02bcfb6fcae47162d570266911647a341a89");
    map_input(dir, "global-metadata.dat", METADATA_SIZE, METADATA_BASE,
              "c3704eeaab71f0199cfda92dd209799a168bf0f9229e8eb8becd0446d52b35be");
    // Identity-mapped PE bytes are data only. Never replace an existing mapping.
    void *data = mmap(PTR(m->base), m->size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    if (data != PTR(m->base))
        stop_reason("PE base unavailable");
    memcpy(data, file, 1024);
    for (int i = 0; i < m->nsections; i++) {
        const GSection *s = m->sections + i;
        size_t n = s->vsize < s->fsize ? s->vsize : s->fsize;
        if (s->fo + n > ASSEMBLY_FILE_SIZE || s->va < m->base || s->va + n > m->base + m->size)
            stop_reason("PE section");
        memcpy(PTR(s->va), file + s->fo, n);
    }
    munmap(file, ASSEMBLY_FILE_SIZE);
    LOG("table functions=%d imports=%d relocations=%d\n", m->nfuncs, m->nimports, m->nrelocs);
}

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
