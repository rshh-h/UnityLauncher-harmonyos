// Build as a host-only executable with the same Unity call wrappers used on device.
#include <assert.h>
#include "../native/player/screen.c"

struct _MonoArray { uint32_t data[16]; };
struct _MonoClass { int stride; };
static MonoArray result;
static MonoClass klass;

uint32_t il2cpp_array_object_header_size(void) { return 0; }
MonoClass *il2cpp_object_get_class(void *array) { assert(array == &result); return &klass; }
int il2cpp_array_element_size(MonoClass *type) { return type->stride; }
MonoArray *il2cpp_array_new_specific(MonoClass *type, uintptr_t n)
{
    assert(type == &klass && n == 2);
    return &result;
}
static MonoArray *empty_modes(void) { return &result; }
static void apply(int w, int h, int mode, int hz)
{
    assert(w == 800 && h == 600 && hz == 60);
    assert(mode == 0 || mode == 3);
}
static void apply_ratio(int w, int h, int mode, const void *rate)
{
    assert(w == 800 && h == 600 && mode == 1 && rate != NULL);
}

int main(void)
{
    struct game_display state = { .mode = 1 };
    struct pixels initial = {1920, 1080};
    atomic_store(&state.size, initial);
    assert(oh_screen_call("get_resolutions", (fnptr)empty_modes) == (fnptr)empty_modes);
    oh_configure_screen(&state, "800x600,1920x1080", 120, 1);
    MonoArray *(*list)(void) = (MonoArray *(*)(void))oh_screen_call("get_resolutions", (fnptr)empty_modes);
    klass.stride = 12;
    uint32_t v12[] = {800,600,120,1920,1080,120};
    assert(!memcmp(list()->data, v12, sizeof v12));
    uint32_t current[4] = {0,0,0,0xdeadbeef};
    current_resolution(current);
    assert(current[0] == 1920 && current[1] == 1080 && current[2] == 120 && current[3] == 0xdeadbeef);
    oh_screen_call("SetResolution", (fnptr)apply);
    set_resolution(800, 600, 0, 60);
    assert(!get_fullscreen());
    legacy = 0;
    set_resolution(800, 600, 0, 60);
    assert(get_fullscreen());
    set_resolution(800, 600, 3, 60);
    assert(!get_fullscreen());
    klass.stride = 16;
    uint32_t v16[] = {800,600,120,1,1920,1080,120,1};
    assert(!memcmp(list()->data, v16, sizeof v16));
    oh_screen_call("SetResolution_Injected", (fnptr)apply_ratio);
    set_injected(800, 600, 1, v16 + 2);
    assert(get_fullscreen());
    current_resolution(current);
    assert(!memcmp(current, v16 + 4, sizeof current)); // changes only when the buffer does
    struct pixels changed = {800, 600};
    atomic_store(&state.size, changed);
    current_resolution(current);
    assert(!memcmp(current, v16, sizeof current));
    struct array_view view;
    injected_modes(&view);
    assert(view.size == 2 && view.flags == 1 && !memcmp(view.data, v16, sizeof v16));
    atomic_store(&state.hz, 90);
    current_resolution(current);
    assert(current[0] == 800 && current[1] == 600 && current[2] == 90 && current[3] == 1);
    free(modes);
}
