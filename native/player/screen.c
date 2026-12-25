// The launcher supplies the available render sizes. Only the Unity ABI varies
// between players. The system display itself always stays at its native size.
#include "game_display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*fnptr)(void);
typedef struct _MonoArray MonoArray;
typedef struct _MonoClass MonoClass;
extern uint32_t il2cpp_array_object_header_size(void);
extern MonoClass *il2cpp_object_get_class(void *);
extern int il2cpp_array_element_size(MonoClass *);
extern MonoArray *il2cpp_array_new_specific(MonoClass *, uintptr_t);

struct resolution {
    struct pixels size;
    uint32_t hz;
    uint32_t denominator;  // absent before Unity 2022.2
};
static struct game_display *display;
static struct resolution *modes;
static int count, legacy;
static MonoArray *(*original_modes)(void);
static void (*original_set)(int, int, int, int);
static void (*original_injected)(int, int, int, const void *);

__attribute__((visibility("default")))
void oh_configure_screen(struct game_display *state, const char *list, int hz, int unity2017)
{
    display = state;
    atomic_store(&display->hz, hz);
    legacy = unity2017;
    int capacity = 1;
    for (const char *p = list; *p; ++p) if (*p == ',') ++capacity;
    modes = calloc(capacity, sizeof *modes);
    while (list && count < capacity) {
        int w, h;
        if (sscanf(list, "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0) break;
        modes[count++] = (struct resolution){{w, h}, hz, 1};
        list = strchr(list, ',');
        if (list) ++list;
    }
    fprintf(stderr, "Unity display: %d modes, %d Hz, fullscreen=%d, fit=%d\n",
            count, hz, atomic_load(&display->mode) != 3, display->fit);
}

static MonoArray *screen_modes(void)
{
    MonoArray *array = original_modes();
    if (!array) return NULL;
    MonoClass *klass = il2cpp_object_get_class(array);
    int bytes = il2cpp_array_element_size(klass);
    if (bytes != 12 && bytes != 16) return array;
    array = il2cpp_array_new_specific(klass, count);
    char *out = (char *)array + il2cpp_array_object_header_size();
    for (int i = 0; i < count; ++i) memcpy(out + i * bytes, &modes[i], bytes);
    static int logged;
    if (!logged++) fprintf(stderr, "Screen.resolutions: %d modes (%d bytes)\n", count, bytes);
    return array;
}

// Unity 6 BlittableArrayWrapper.Unmarshal copies flag 1 data into a managed
// array. The immutable source remains owned by this one-game child process.
struct array_view { struct resolution *data; int32_t size, flags; };
static void injected_modes(struct array_view *out)
{
    *out = (struct array_view){modes, count, 1};
    static int logged;
    if (!logged++) fprintf(stderr, "Screen.resolutions: %d modes (Unity 6)\n", count);
}

static void current_resolution(void *out)
{
    // The players with a by-reference RefreshRate register SetResolution_Injected.
    // Older players supply exactly three integers, including an integer Hz value.
    struct resolution current = {atomic_load(&display->size), atomic_load(&display->hz), 1};
    memcpy(out, &current, original_injected ? 16 : 12);
}

static int get_mode(void) { return atomic_load(&display->mode); }
static int get_fullscreen(void) { return get_mode() != 3; }
static void set_mode(int mode)
{
    // HarmonyOS uses an immersive window for the desktop fullscreen modes.
    int next = mode == 3 ? 3 : 1;
    if (atomic_exchange(&display->mode, next) != next)
        fprintf(stderr, "Screen.fullScreen: %d\n", next != 3);
}
static void set_fullscreen(int enabled) { set_mode(enabled ? 1 : 3); }

static void set_resolution(int w, int h, int mode, int hz)
{
    fprintf(stderr, "Screen.SetResolution: %dx%d mode=%d\n", w, h, mode);
    if (legacy) set_fullscreen(mode);
    else set_mode(mode);
    original_set(w, h, mode, hz);
}

static void set_injected(int w, int h, int mode, const void *rate)
{
    fprintf(stderr, "Screen.SetResolution: %dx%d mode=%d\n", w, h, mode);
    set_mode(mode);
    original_injected(w, h, mode, rate);
}

fnptr oh_screen_call(const char *method, fnptr fn)
{
    if (!count) return fn; // independent engine and script probes
    if (!strcmp(method, "get_resolutions")) {
        original_modes = (MonoArray *(*)(void))fn;
        return (fnptr)screen_modes;
    }
    if (!strcmp(method, "get_resolutions_Injected")) return (fnptr)injected_modes;
    if (!strcmp(method, "get_currentResolution_Injected") || !strcmp(method, "INTERNAL_get_currentResolution"))
        return (fnptr)current_resolution;
    if (!strcmp(method, "get_fullScreen")) return (fnptr)get_fullscreen;
    if (!strcmp(method, "set_fullScreen")) return (fnptr)set_fullscreen;
    if (!strcmp(method, "get_fullScreenMode")) return (fnptr)get_mode;
    if (!strcmp(method, "set_fullScreenMode")) return (fnptr)set_mode;
    if (!strcmp(method, "SetResolution")) {
        original_set = (void (*)(int, int, int, int))fn;
        return (fnptr)set_resolution;
    }
    if (!strcmp(method, "SetResolution_Injected")) {
        original_injected = (void (*)(int, int, int, const void *))fn;
        return (fnptr)set_injected;
    }
    return fn;
}
