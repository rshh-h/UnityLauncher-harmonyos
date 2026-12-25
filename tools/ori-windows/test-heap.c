#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#define PTR(a) ((void *)(uintptr_t)(a))
#define G(p) ((uint64_t)(uintptr_t)(p))
typedef struct {
    int fn;
} CPU;
static struct {
    size_t used;
} state;
#define heap_limit (96u << 20)
static uint8_t *heap_base;
static int host_arena;
static int host_clear_pages(uintptr_t p, size_t n) {
    memset(PTR(p), 0, n);
    return 1;
}
#define boot_stop(...) abort()
#include "allocator.inc"
static uint64_t pick(size_t n, unsigned prefix) {
    uint64_t a = allocate_with_prefix(NULL, n, prefix);
    assert(a % 16 == 0 && block(a)->size == n);
    for (size_t i = prefix; i < n; ++i)
        assert(*((uint8_t *)PTR(a + i)) == 0);
    memset(PTR(a), 0x74, n);
    return a;
}
int main() {
    for (int clear = 0; clear < 2; clear++) {
        host_arena = clear;
        heap_base = calloc(1, heap_limit);
        uint64_t first = pick(8388609, 0);
        uint64_t guard = pick(4096, 0);
        release_block(block(first));
        assert(!block(first));
        uint64_t a = pick(0x599faf, 512);
        uint64_t b = pick(1u << 20, 0);
        assert(a + 0x599faf <= b || b + (1u << 20) <= a);
        assert(((uint8_t *)PTR(guard))[0] == 0x74 && ((uint8_t *)PTR(guard))[4095] == 0x74);
        size_t high = state.used;
        release_block(block(a));
        release_block(block(b));
        for (int i = 0; i < 120; i++) {
            size_t n = 65537 + (i * 7537) % 150000;
            uint64_t x = pick(n, 0);
            uint64_t y = pick(n + 17, 0);
            assert(x + n <= y || y + n + 17 <= x);
            release_block(block(y));
            release_block(block(x));
        }
        if (a == first) {
            // The original block must be recoverable after both release orders.
            uint64_t whole = pick(8388609, 0);
            assert(whole == first);
            release_block(block(whole));
            for (unsigned growth = 0; growth < 40; ++growth) {
                uint64_t x = pick(0x599faf + growth * 32, 0);
                assert(x == first);
                release_block(block(x));
            }
        }
        printf("%zu %zu %d\n", high, state.used, (int)(a == first));
        free(heap_base);
        state.used = 0;
        large_free = NULL;
        memset(free_bins, 0, sizeof free_bins);
    }
}
