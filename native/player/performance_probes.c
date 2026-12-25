#include "performance.h"
#include "android_shims.h"
#include <mono/metadata/profiler.h>
#include <dlfcn.h>

// The profiler is registered once before managed code starts. Never allocate
// or call back into Mono on a collector notification.
static void gc_event(MonoProfiler *prof, MonoProfilerGCEvent event, uint32_t generation, mono_bool serial)
{
    if (event == MONO_GC_EVENT_START || event == MONO_GC_EVENT_END)
        perf_gc_event(event == MONO_GC_EVENT_START, perf_start());
}

void perf_observe_gc(void *runtime)
{
    __typeof__(mono_profiler_create) *create = dlsym(runtime, "mono_profiler_create");
    __typeof__(mono_profiler_set_gc_event_callback) *listen = dlsym(runtime, "mono_profiler_set_gc_event_callback");
    if (create && listen) {
        MonoProfilerHandle handle = create(NULL);
        if (handle) {
            perf_gc_available();
            listen(handle, gc_event);
        }
    }
}

// Scope these wrappers to the player's AAsset implementation. Desktop file
// I/O, memory-mapped page faults and subsequent decompression are not inferred.
AAsset *__real_AAssetManager_open(AAssetManager *, const char *, int);
int __real_AAsset_read(AAsset *, void *, size_t);
const void *__real_AAsset_getBuffer(AAsset *);

AAsset *__wrap_AAssetManager_open(AAssetManager *manager, const char *name, int mode)
{
    int64_t start = perf_start();
    AAsset *asset = __real_AAssetManager_open(manager, name, mode);
    perf_finish(start, PERF_ASSET);
    return asset;
}

int __wrap_AAsset_read(AAsset *asset, void *buffer, size_t length)
{
    int64_t start = perf_start();
    int count = __real_AAsset_read(asset, buffer, length);
    perf_finish(start, PERF_ASSET);
    return count;
}

const void *__wrap_AAsset_getBuffer(AAsset *asset)
{
    int64_t start = perf_start();
    const void *buffer = __real_AAsset_getBuffer(asset);
    perf_finish(start, PERF_ASSET);
    return buffer;
}
