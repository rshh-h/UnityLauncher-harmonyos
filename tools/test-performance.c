#include <assert.h>
#include <stdio.h>
#include "../native/player/performance.c"

int main(void)
{
    struct perf_batch b;
    perf_swap(1, 9000, 10000, 2000);
    perf_collect(1, &b);
    assert(!b.size && b.rss_kib < 0);
    perf_swap(1, 11000, 12000, 4000);
    perf_swap(1, 26000, 28000, 9000);
    perf_collect(2, &b);
    assert(b.size == 1 && b.rows[0][0] == 28 && b.rows[0][1] == 16 && b.rows[0][2] == 2);
    assert(b.rows[0][3] == 5 && b.rows[0][6] == -1);
    perf_gc_available();
    perf_swap(1, 42000, 44000, 12000);
    perf_gc_event(1, 46000);
    perf_gc_event(0, 50000);
    atomic_store(&asset_total, 12000);
    shaders = 3000;
    textures = 2000;
    perf_swap(1, 59000, 60000, 18000);
    perf_swap(0, 74000, 78000, 26000);
    perf_swap(1, 87000, 89000, 29000);
    perf_swap(1, 95000, 97000, 34000);
    perf_collect(2, &b);
    assert(b.size == 2 && b.errors == 1 && b.rows[0][4] == 3 && b.rows[0][5] == 2);
    assert(b.rows[0][7] == 12 && b.rows[1][7] == 0);
    assert(b.rows[0][6] == 4 && b.rows[1][6] == 0 && b.rows[1][1] == 8);
    pthread_mutex_lock(&lock);
    perf_swap(1, 98000, 99000, 35000);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < PERF_CAPACITY + 3; ++i)
        perf_swap(1, 100000 + i * 5000, 101000 + i * 5000, 38000 + i * 2000);
    perf_collect(0, &b);
    assert(b.size == PERF_CAPACITY && b.dropped == 3);
    perf_collect(0, &b);
    assert(!b.size && !b.dropped && !b.errors);
    perf_collect(2, &b);
    perf_swap(1, 1000, 1900, 1000);
    perf_swap(1, 3000, 3200, 2000);
    perf_swap(1, 4600, 4800, 3000);
    perf_collect(0, &b);
    assert(b.size == 2 && b.rows[0][1] + b.rows[1][1] == 3);
    assert(!perf_start());
    perf_collect(2, &b);
    perf_swap(1, 1000, 2000, 1000);
    int64_t start = perf_start();
    assert(start > 100000);
    perf_finish(start - 100000, PERF_ASSET);
    perf_finish(start - 20000, PERF_SHADER);
    perf_finish(start - 10000, PERF_TEXTURE);
    perf_swap(1, 38000, 40000, 25000);
    perf_collect(0, &b);
    assert(b.size == 1 && b.rows[0][4] >= 20 && b.rows[0][5] >= 10 && b.rows[0][7] >= 100);
    puts("performance capture OK");
}
