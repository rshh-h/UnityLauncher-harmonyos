#define _GNU_SOURCE
// Only linked into the private 2018.4 player test. No Windows player or JIT.
#define ORI_UNITY
#include "runtime.c"
#include <pthread.h>
#include <stdatomic.h>

#define PUBLIC __attribute__((visibility("default")))
#define TOKEN_BASE 0x7fba00000000ull
enum signature { ICALL, ALLOC, ALIGNED, RELEASE, CALLOC, REALLOC, RESIZE, LOG_LINE, PLUGIN };
struct binding {
    const char *name;
    void *fn;
    enum signature signature;
};
static struct binding *bindings;
static unsigned capacity;
static unsigned registered, frames, unity_allocs, calls, icalls;
static uint32_t last_frame, last_platform;
static unsigned platforms;
static int platform_bound, main_tid, frame_checked;
static atomic_int presented;
static const char platform_name[] = "UnityEngine.Application::get_platform";
PUBLIC void ori_presented(void) { atomic_store(&presented, 1); }
static int initialized, checking, checked, frame_bound;
static pthread_mutex_t lock;
static const char frame_name[] = "UnityEngine.Time::get_frameCount";

static uint64_t bind_unity(const char *name, uint64_t fn, enum signature sig) {
    if (!fn) return 0;
    if (registered == capacity) {
        capacity = capacity ? capacity * 2 : 4096;
        bindings = realloc(bindings, capacity * sizeof *bindings);
        if (!bindings) stop_reason("binding allocation");
    }
    unsigned i = registered++;
    bindings[i] = (struct binding){strdup(name), PTR(fn), sig};
    if (sig == ICALL) {
        ++icalls;
        if (!strcmp(name, platform_name)) {
            platform_bound = 1;
            LOG("Unity registered %s fn=%p\n", name, PTR(fn));
        }
        if (!strcmp(name, frame_name) || !strcmp(name, "UnityEngine.Time::get_frameCount()")) {
            frame_bound = 1;
            LOG("Unity registered %s fn=%p\n", name, PTR(fn));
        }
        if (icalls <= 3 || icalls % 1000 == 0) LOG("binding #%u %s\n", icalls, name);
    }
    return TOKEN_BASE + i * 16;
}

static struct binding *binding_at(uint64_t target) {
    uint64_t offset = target - TOKEN_BASE;
    return offset < 16ull * registered && !(offset & 15) ? &bindings[offset / 16] : NULL;
}

// Deliberately narrow. Each entry has a known 2018.4 signature including
// the implicit 'this' for instance methods. Never pass a raw PE address to
// the player as a native function pointer.
static int engine_call(CPU *c, const char *name, void *fn) {
    static unsigned total;
    if (++total <= 40) LOG("runtime -> Unity %s call=%u\n", name, total);
#define IS(api) (!strcmp(name, "UnityEngine." api))
    if (IS("ScriptableObject::CreateScriptableObject") || IS("Object::DontDestroyOnLoad") ||
        IS("Resources::UnloadAsset") || IS("MonoBehaviour::ConstructorCheck")) {
        ((void (*)(void *))fn)(PTR(A0));
    } else if (IS("Object::GetName") || IS("Object::ToString") || IS("Object::FindObjectsOfType") ||
               IS("Resources::FindObjectsOfTypeAll") || IS("GameObject::get_transform") || IS("GameObject::Find") ||
               IS("Component::get_gameObject") || IS("Component::get_transform")) {
        RET(((void *(*)(void *))fn)(PTR(A0)));
    } else if (IS("GameObject::Internal_CreateGameObject") || IS("Object::SetName") ||
               IS("DebugLogHandler::Internal_LogException")) {
        ((void (*)(void *, void *))fn)(PTR(A0), PTR(A1));
    } else if (IS("DebugLogHandler::Internal_Log")) {
        ((void (*)(int, void *, void *))fn)((int)A0, PTR(A1), PTR(A2));
    } else if (IS("Resources::Load") || IS("Resources::LoadAll") || IS("Resources::GetBuiltinResource") ||
               IS("GameObject::GetComponent") || IS("GameObject::Internal_AddComponentWithType")) {
        RET(((void *(*)(void *, void *))fn)(PTR(A0), PTR(A1)));
    } else if (IS("GameObject::GetComponentFastPath") || IS("Component::GetComponentFastPath")) {
        ((void (*)(void *, void *, void *))fn)(PTR(A0), PTR(A1), PTR(A2));
    } else if (IS("Application::get_unityVersion") || IS("Application::get_persistentDataPath") ||
               IS("Application::get_companyName") || IS("Application::get_productName") ||
               IS("Application::get_version") || IS("Resources::UnloadUnusedAssets")) {
        RET(((void *(*)(void))fn)());
    } else if (IS("Application::get_isPlaying") || IS("Application::get_isBatchMode") ||
               IS("Application::get_runInBackground") || IS("Object::CurrentThreadIsMainThread")) {
        RET(((_Bool (*)(void))fn)());
    } else if (IS("Application::get_targetFrameRate") || IS("Application::get_systemLanguage") ||
               IS("Object::GetOffsetOfInstanceIDInCPlusPlusObject") || IS("Screen::get_width") ||
               IS("Screen::get_height") || IS("QualitySettings::get_activeColorSpace")) {
        RET(((int (*)(void))fn)());
    } else if (IS("Application::set_targetFrameRate") || IS("Application::set_backgroundLoadingPriority") ||
               IS("QualitySettings::set_vSyncCount")) {
        ((void (*)(int))fn)((int)A0);
    } else if (IS("Application::set_runInBackground") || IS("Application::SetLogCallbackDefined")) {
        ((void (*)(_Bool))fn)((_Bool)A0);
    } else if (IS("GameObject::get_activeSelf") || IS("GameObject::get_activeInHierarchy") ||
               IS("Behaviour::get_enabled") || IS("Behaviour::get_isActiveAndEnabled") ||
               IS("MonoBehaviour::IsObjectMonoBehaviour")) {
        RET(((_Bool (*)(void *))fn)(PTR(A0)));
    } else if (IS("GameObject::SetActive") || IS("Behaviour::set_enabled") ||
               IS("Object::DestroyImmediate") || IS("MonoBehaviour::set_useGUILayout")) {
        ((void (*)(void *, _Bool))fn)(PTR(A0), (_Bool)A1);
    } else if (IS("Object::set_hideFlags")) {
        ((void (*)(void *, int))fn)(PTR(A0), (int)A1);
    } else if (IS("Object::get_hideFlags")) {
        RET(((int (*)(void *))fn)(PTR(A0)));
    } else if (IS("Time::get_deltaTime") || IS("Time::get_time") || IS("Time::get_unscaledTime") ||
               IS("Time::get_realtimeSinceStartup") || IS("Time::get_timeScale")) {
        RETF(((float (*)(void))fn)());
    } else if (IS("Time::set_timeScale")) {
        ((void (*)(float))fn)(AF(0));
    } else {
        return 0;
    }
#undef IS
    if (total <= 40) LOG("runtime <- Unity %s\n", name);
    return 1;
}

static int unity_callback(CPU *c, uint64_t target) {
    struct binding *b = binding_at(target);
    if (!b) return 0;
    struct binding active = *b;
    b = &active;
    void *fn = b->fn;
    switch (b->signature) {
    case ALLOC:
        ++unity_allocs;
        RET(((void *(*)(size_t))fn)(A0));
        break;
    case ALIGNED:
    case CALLOC:
        RET(((void *(*)(size_t, size_t))fn)(A0, A1));
        break;
    case RELEASE:
        ((void (*)(void *))fn)(PTR(A0));
        break;
    case REALLOC:
        RET(((void *(*)(void *, size_t))fn)(PTR(A0), A1));
        break;
    case RESIZE:
        RET(((void *(*)(void *, size_t, size_t))fn)(PTR(A0), A1, A2));
        break;
    case LOG_LINE:
        ((void (*)(const char *))fn)(PTR(A0));
        break;
    case PLUGIN:
        // A Windows plugin request is UTF-16, the player expects UTF-8.
        stop_reason("plugin callback requires conversion");
        break;
    case ICALL:
        if (!strcmp(b->name, frame_name) || !strcmp(b->name, "UnityEngine.Time::get_frameCount()")) {
            int value = ((int (*)(void))fn)();
            RET((uint32_t)value);
            LOG("managed -> Unity %s fn=%p frame=%d diagnostic=%d\n", b->name, fn, value, checking);
            last_frame = (uint32_t)value;
            ++frames;
        } else if (!strcmp(b->name, platform_name)) {
            int value = ((int (*)(void))fn)();
            RET((uint32_t)value);
            LOG("managed -> Unity %s fn=%p platform=%d diagnostic=%d\n", b->name, fn, value, checking);
            last_platform = (uint32_t)value;
            ++platforms;
        } else if (!engine_call(c, b->name, fn)) {
            LOG("unsupported icall %s\n", b->name);
            stop_reason("icall signature");
        }
        break;
    }
    c->rsp += 8;
    return 1;
}

static void round_trip(int read_time) {
    checking = 1;
    uint64_t domain = CALL(domain_get, 0, 0, 0, 0), count = 0;
    uint64_t assemblies = CALL(domain_get_assemblies, domain, G(&count), 0, 0);
    LOG("roundtrip begin assemblies=%llu bindings=%u alloc=%u\n", (unsigned long long)count, icalls, unity_allocs);
    if (read_time) {
        uint64_t frame = method_for(assemblies, count, "UnityEngine.CoreModule.dll", "UnityEngine", "Time",
                                    "get_frameCount", 0);
        unsigned before = frames;
        uint32_t value = managed_static(frame, NULL);
        if (frames != before + 1 || value != last_frame) stop_reason("missing frame callback");
        LOG("Unity -> recompiled IL2CPP -> Unity -> boxed frame=%u\n", value);
        checking = 0;
        frame_checked = 1;
        return;
    }
    uint64_t platform = method_for(assemblies, count, "UnityEngine.CoreModule.dll", "UnityEngine", "Application",
                                   "get_platform", 0);
    unsigned before = platforms;
    uint32_t value = managed_static(platform, NULL);
    if (platforms != before + 1 || value != last_platform) stop_reason("platform callback mismatch");
    LOG("Unity -> recompiled IL2CPP -> Unity -> boxed platform=%u\n", value);
    uint64_t square = method_for(assemblies, count, "__mainWisp.dll", "Swing", "FloatExtensions", "sqr", 1);
    float input = -3.5f;
    void *args[] = {&input};
    uint32_t bits = managed_static(square, args);
    float squared;
    memcpy(&squared, &bits, sizeof bits);
    if (squared != 12.25f) stop_reason("square mismatch");
    LOG("roundtrip OK __mainWisp sqr(-3.5)=%.2f\n", squared);
    checking = 0;
    checked = 1;
}

PUBLIC void ori_configure(const char *dir) {
    stage = "configure";
    pthread_mutexattr_t attributes;
    pthread_mutexattr_init(&attributes);
    pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&lock, &attributes);
    pthread_mutexattr_destroy(&attributes);
    map_game(dir);
    attach_game();
}

// The 2018.4 IL2CPP API uses pointers and integer args. Win64 moves args
// 5 and 6 onto the guest stack, after the return slot and shadow space.
static __attribute__((noinline)) uint64_t dispatch_api(unsigned id, uint64_t a, uint64_t b, uint64_t d,
                                                      uint64_t e, uint64_t f, uint64_t g) {
    pthread_mutex_lock(&lock);
    CPU *c = &state.cpu;
    CPU saved = *c;
    const char *previous = stage;
    stage = managed_exports[id].name;
    const char *name = stage + 7;
    static unsigned seen[210];
    unsigned n = ++seen[id];
    ++calls;
    if (n == 1 || !(calls % 10000))
        LOG("Unity -> %s #%u tid=%d calls=%u\n", stage, n, gettid(), calls);
    if (!strcmp(name, "runtime_object_init_exception") && n < 10) {
        uint64_t cls = rd64(a);
        LOG("player constructor #%u class=%s\n", n, (const char *)PTR(rd64(cls + 16)));
    }
    if (!strcmp(name, "runtime_invoke") && (n < 24 || calls > 2019800) && n < 10000)
        LOG("player runtime_invoke #%u method=%s\n", n, (const char *)PTR(rd64(a + 16)));
    uint64_t callbacks[7];
    if (!strcmp(name, "add_internal_call")) {
        b = bind_unity(PTR(a), b, ICALL);
    } else if (!strcmp(name, "set_data_dir")) {
        a = G("C:\\Games\\oriwotw_Data\\il2cpp_data");
    } else if (!strcmp(name, "set_memory_callbacks")) {
        const enum signature sig[] = {ALLOC, ALIGNED, RELEASE, RELEASE, CALLOC, REALLOC, RESIZE};
        for (int i = 0; i < 7; ++i)
            callbacks[i] = bind_unity("allocator", rd64(a + 8 * i), sig[i]);
        a = G(callbacks);
    } else if (!strcmp(name, "register_log_callback")) {
        a = bind_unity("log", a, LOG_LINE);
    } else if (!strcmp(name, "set_find_plugin_callback")) {
        a = bind_unity("plugin", a, PLUGIN);
    }
    c->rsp = (c->rsp - 0x80) & ~15ull;
    uint64_t end = c->rsp;
    PUSH(c, 0);
    c->rcx = a;
    c->rdx = b;
    c->r8 = d;
    c->r9 = e;
    wr64(c->rsp + 40, f);
    wr64(c->rsp + 48, g);
    call_ind_slow(c, managed_exports[id].addr);
    if (c->rsp != end) stop_reason("export stack mismatch");
    uint64_t result = c->rax;
    *c = saved;
    if (!strcmp(name, "resolve_icall") && binding_at(result)) result = G(binding_at(result)->fn);
    if (!strcmp(name, "init") || !strcmp(name, "init_utf16")) {
        initialized = metadata_views != 0;
        main_tid = gettid();
        LOG("init returned=%llx metadata=%u icalls=%u unity_allocs=%u\n", (unsigned long long)result,
            metadata_views, icalls, unity_allocs);
    }
    if (initialized && !checking && gettid() == main_tid) {
        if (platform_bound && !checked) round_trip(0);
        if (frame_bound && !frame_checked && atomic_load(&presented)) round_trip(1);
    }
    stage = previous;
    pthread_mutex_unlock(&lock);
    return result;
}

#define EXPORT(id, symbol) \
    PUBLIC uint64_t symbol(uint64_t a, uint64_t b, uint64_t d, uint64_t e, uint64_t f, uint64_t g) { \
        return dispatch_api(id, a, b, d, e, f, g); \
    }
#include "exports.inc"
