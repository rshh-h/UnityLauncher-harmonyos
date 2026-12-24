#pragma once
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>

// The bundled Mono uses pointer-sized Boehm handles, even behind its old
// uint32_t API. Give older players a one-based index into this child's table.
struct legacy_slot {
    void *handle;
    uint32_t next;
};
static struct legacy_slot *legacy_slots;
static uint32_t legacy_capacity, legacy_free;
static pthread_mutex_t legacy_lock = PTHREAD_MUTEX_INITIALIZER;

static uint32_t legacy_handle_add(void *handle)
{
    if (!handle) return 0;
    pthread_mutex_lock(&legacy_lock);
    if (!legacy_free) {
        uint32_t size = legacy_capacity ? legacy_capacity * 2 : 256;
        if (size <= legacy_capacity) abort();
        struct legacy_slot *slots = realloc(legacy_slots, size * sizeof(*slots));
        if (!slots) abort();
        legacy_slots = slots;
        for (uint32_t i = size; i > legacy_capacity; --i) {
            slots[i - 1] = (struct legacy_slot){ NULL, legacy_free };
            legacy_free = i;
        }
        legacy_capacity = size;
    }
    uint32_t id = legacy_free;
    legacy_free = legacy_slots[id - 1].next;
    legacy_slots[id - 1].handle = handle;
    pthread_mutex_unlock(&legacy_lock);
    return id;
}

static void *legacy_handle_lookup(uint32_t id, int release)
{
    if (!id) return NULL;
    pthread_mutex_lock(&legacy_lock);
    void *handle = id <= legacy_capacity ? legacy_slots[id - 1].handle : NULL;
    if (handle && release) {
        legacy_slots[id - 1] = (struct legacy_slot){ NULL, legacy_free };
        legacy_free = id;
    }
    pthread_mutex_unlock(&legacy_lock);
    return handle;
}
