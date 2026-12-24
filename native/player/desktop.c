#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <window_manager/oh_display_manager.h>

typedef void (*fnptr)(void);
extern void ua_add_internal_call(const char *name, fnptr fn);
typedef struct _MonoString MonoString;
extern MonoString *il2cpp_string_new(const char *);
extern MonoString *il2cpp_string_intern(MonoString *);

// Sequential UnityEngine.DisplayInfo in the two Unity 6000.0 ARM64 modules.
struct display_info {
    uint64_t handle;
    int32_t width, height;
    uint32_t numerator, denominator;
    int32_t x, y, work_width, work_height;
    MonoString *name;
};
_Static_assert(sizeof(struct display_info) == 48, "Unity 6 display layout");

// One player, one surface and one non-moving Boehm domain per child.
// Games may query this every frame. Keep the name rooted in Mono's intern pool.
static struct display_info primary;
static pthread_once_t display_once = PTHREAD_ONCE_INIT;

static void read_primary(void)
{
    NativeDisplayManager_DisplayInfo *screen = NULL;
    NativeDisplayManager_Rect *area = NULL;
    struct display_info out = { .denominator = 1 };
    if (OH_NativeDisplayManager_CreatePrimaryDisplay(&screen) != DISPLAY_MANAGER_OK) {
        fprintf(stderr, "Cannot query primary display\n");
        return;
    }
    out.handle = screen->id;
    out.width = screen->width;
    out.height = screen->height;
    out.numerator = screen->refreshRate;
    out.name = il2cpp_string_intern(il2cpp_string_new(screen->name));
    out.work_width = screen->availableWidth;
    out.work_height = screen->availableHeight;
    if (OH_NativeDisplayManager_CreateAvailableArea(screen->id, &area) == DISPLAY_MANAGER_OK) {
        out.x = area->left;
        out.y = area->top;
        out.work_width = area->width;
        out.work_height = area->height;
        OH_NativeDisplayManager_DestroyAvailableArea(area);
    }
    OH_NativeDisplayManager_DestroyDisplay(screen);
    fprintf(stderr, "Unity primary display %dx%d %u Hz work %d,%d %dx%d\n",
            out.width, out.height, out.numerator, out.x, out.y, out.work_width, out.work_height);
    primary = out;
}

static struct display_info main_display(void)
{
    pthread_once(&display_once, read_primary);
    return primary;
}

typedef struct _MonoArray MonoArray;
typedef struct _MonoClass MonoClass;
extern uint32_t il2cpp_array_length(MonoArray *);
extern uint32_t il2cpp_array_object_header_size(void);
extern MonoClass *il2cpp_object_get_class(void *);
extern int il2cpp_array_element_size(MonoClass *);
extern MonoArray *il2cpp_array_new_specific(MonoClass *, uintptr_t);

// Unity 2017 Resolution has three Int32 fields. A desktop options menu needs
// at least one mode. The launcher can only render at this surface's size.
struct legacy_resolution { int32_t width, height, hz; };
static MonoArray *(*player_resolutions)(void);

static MonoArray *window_resolutions(void)
{
    MonoArray *modes = player_resolutions();
    if (!modes || il2cpp_array_length(modes)) return modes;
    MonoClass *array = il2cpp_object_get_class(modes);
    struct legacy_resolution mode = {0};
    if (il2cpp_array_element_size(array) != sizeof(mode) ||
        sscanf(getenv("ANDROID_WINDOW_SIZE"), "%dx%d", &mode.width, &mode.height) != 2)
        return modes;
    uint32_t hz = 0;
    OH_NativeDisplayManager_GetDefaultDisplayRefreshRate(&hz);
    mode.hz = (int32_t)hz;
    modes = il2cpp_array_new_specific(array, 1);
    memcpy((char *)modes + il2cpp_array_object_header_size(), &mode, sizeof(mode));
    fprintf(stderr, "Desktop resolution list empty, using surface %dx%d %d Hz\n", mode.width, mode.height, mode.hz);
    return modes;
}

// The imported desktop assembly selects its save directory by RuntimePlatform.
static int32_t windows_player(void) { return 2; } // RuntimePlatform.WindowsPlayer

// Unity 2017 returns a managed string directly.
static MonoString *legacy_data(void)
{
    return il2cpp_string_new(getenv("OH_GAME_DATA"));
}

static MonoString *legacy_streaming(void)
{
    char dir[PATH_MAX];
    snprintf(dir, sizeof dir, "%s/StreamingAssets", getenv("OH_GAME_DATA"));
    return il2cpp_string_new(dir);
}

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
    if (!strcmp(name, "UnityEngine.Screen::get_currentResolution_Injected")) {
        ua_add_internal_call("UnityEngine.Screen::get_mainWindowDisplayInfo", (fnptr)main_display);
        setenv("OH_UNITY_PRIMARY_DISPLAY", "1", 1);
    }
    if (getenv("OH_GAME_DATA")) {
        if (!strcmp(name, "UnityEngine.Screen::get_resolutions") && getenv("OH_LEGACY_WINDOWS")) {
            player_resolutions = (MonoArray *(*)(void))fn;
            fn = (fnptr)window_resolutions;
        } else if (!strcmp(name, "UnityEngine.Application::get_platform") && getenv("OH_LEGACY_WINDOWS")) {
            fn = (fnptr)windows_player;
            fprintf(stderr, "Desktop platform registered (WindowsPlayer)\n");
        } else if (!strcmp(name, "UnityEngine.Application::get_dataPath")) {
            fn = (fnptr)legacy_data;
            fprintf(stderr, "Desktop dataPath registered (string)\n");
        } else if (!strcmp(name, "UnityEngine.Application::get_streamingAssetsPath")) {
            fn = (fnptr)legacy_streaming;
            fprintf(stderr, "Desktop streamingAssetsPath registered (string)\n");
        } else if (!strcmp(name, "UnityEngine.Bindings.BindingsAllocator::Malloc")) {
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
