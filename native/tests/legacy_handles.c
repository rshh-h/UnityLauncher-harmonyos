#include "../player/legacy_handles.h"
#include <assert.h>

static void *exercise(void *arg)
{
    uint32_t ids[1024];
    uintptr_t base = (uintptr_t)arg << 32;
    for (size_t i = 0; i < 1024; ++i)
        ids[i] = legacy_handle_add((void *)(base + i));
    for (size_t i = 0; i < 1024; ++i) {
        assert(legacy_handle_lookup(ids[i], 0) == (void *)(base + i));
        assert(legacy_handle_lookup(ids[i], 1) == (void *)(base + i));
    }
    return NULL;
}

int main(void)
{
    assert(legacy_handle_add(NULL) == 0);
    assert(!legacy_handle_lookup(0, 1));
    pthread_t threads[4];
    for (uintptr_t i = 0; i < 4; ++i)
        assert(!pthread_create(&threads[i], NULL, exercise, (void *)(i + 1)));
    for (int i = 0; i < 4; ++i)
        assert(!pthread_join(threads[i], NULL));
    int value;
    uint32_t id = legacy_handle_add(&value);
    assert(legacy_handle_lookup(id, 1) == &value);
    assert(!legacy_handle_lookup(id, 0));
    assert(legacy_handle_add(&value) == id);
    assert(legacy_handle_lookup(id, 1) == &value);
}
