#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*fnptr)(void);
extern void ua_add_internal_call(const char *name, fnptr fn);

// Unity 6000.0 OutStringMarshaller copies a UTF-16 ManagedSpanWrapper and
// releases its pointer through BindingsAllocator.Free. Allocate with its partner.
struct span {
    uint16_t *begin;
    int32_t length;
};
typedef void (*path_fn)(struct span *);
static path_fn data_path, streaming_path;
static void *(*bindings_alloc)(int32_t bytes);

static void path(struct span *out, path_fn original, const char *suffix)
{
    const char *root = getenv("OH_GAME_DATA"); // app sandbox + hex build ID, always ASCII
    size_t n = strlen(root), m = strlen(suffix);
    // Unity's APK path can be shorter than the directory, especially without OBBs.
    uint16_t *s = bindings_alloc ? bindings_alloc((int32_t)((n + m) * sizeof(*s))) : NULL;
    if (!s) {
        fprintf(stderr, "Desktop path allocation failed, using player path\n");
        original(out);
        return;
    }
    for (size_t i = 0; i < n; ++i) s[i] = root[i];
    for (size_t i = 0; i < m; ++i) s[n + i] = suffix[i];
    out->begin = s;
    out->length = n + m;
}

static void get_data(struct span *out) { path(out, data_path, ""); }
static void get_streaming(struct span *out) { path(out, streaming_path, "/StreamingAssets"); }

__attribute__((visibility("default")))
void il2cpp_add_internal_call(const char *name, fnptr fn)
{
    if (getenv("OH_GAME_DATA")) {
        if (!strcmp(name, "UnityEngine.Bindings.BindingsAllocator::Malloc")) {
            bindings_alloc = (void *(*)(int32_t))fn;
        } else if (!strcmp(name, "UnityEngine.Application::get_dataPath_Injected")) {
            data_path = (path_fn)fn;
            fn = (fnptr)get_data;
            fprintf(stderr, "Desktop dataPath registered\n");
        } else if (!strcmp(name, "UnityEngine.Application::get_streamingAssetsPath_Injected")) {
            streaming_path = (path_fn)fn;
            fn = (fnptr)get_streaming;
            fprintf(stderr, "Desktop streamingAssetsPath registered\n");
        }
    }
    ua_add_internal_call(name, fn);
}
