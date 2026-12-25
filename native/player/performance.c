#include "performance.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct perf_batch queue;
static atomic_int enabled, skipped;
static atomic_llong gc_total = -1, asset_total;
static int64_t last_rss;
static int baseline;
static pthread_t producer;
static _Thread_local int64_t last_end, last_cpu, last_gc, last_asset, shaders, textures;

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

int64_t perf_start(void)
{
    return atomic_load(&enabled) ? now_ns() : 0;
}

void perf_finish(int64_t start, enum perf_stage stage)
{
    if (!start) return;
    int64_t elapsed = now_ns() - start;
    switch (stage) {
    case PERF_SHADER: shaders += elapsed; break;
    case PERF_TEXTURE: textures += elapsed; break;
    case PERF_ASSET: atomic_fetch_add(&asset_total, elapsed); break;
    }
}

void perf_gc_available(void)
{
    atomic_store(&gc_total, 0);
}

// Boehm serializes these events. A completed GC is associated with the next
// swap, even if part of the collection ran in an earlier interval.
void perf_gc_event(int begin, int64_t now)
{
    static int64_t start;
    if (begin) start = now;
    else if (start) {
        if (now > start) atomic_fetch_add(&gc_total, now - start);
        start = 0;
    }
}

void perf_swap(int ok, int64_t start, int64_t end, int64_t cpu)
{
    int64_t shader = shaders, texture = textures;
    shaders = textures = 0;
    if (!atomic_load(&enabled)) return;
    if (pthread_mutex_trylock(&lock)) {
        atomic_fetch_add(&skipped, 1);
        last_end = 0;
        return;
    }
    int64_t gc = atomic_load(&gc_total);
    int64_t assets = atomic_load(&asset_total);
    if (!ok) queue.errors++;
    if (ok && baseline && pthread_equal(producer, pthread_self()) && last_end > 0 &&
        start >= last_end && end > last_end && end >= start && last_cpu > 0 && cpu >= last_cpu) {
        if (queue.size == PERF_CAPACITY) queue.dropped++;
        else {
            double *row = queue.rows[queue.size++];
            row[0] = end / 1000;
            // Quantize endpoints, not each interval, so totals stay aligned with timestamps.
            row[1] = end / 1000 - last_end / 1000;
            row[2] = (end - start) / 1000;
            row[3] = (cpu - last_cpu) / 1000;
            row[4] = shader / 1000;
            row[5] = texture / 1000;
            row[6] = last_gc < 0 ? -1 : (gc - last_gc) / 1000;
            row[7] = (assets - last_asset) / 1000;
        }
    }
    producer = pthread_self();
    baseline = ok;
    last_end = end;
    last_cpu = cpu;
    last_gc = gc;
    last_asset = assets;
    pthread_mutex_unlock(&lock);
}

static int rss_kib(void)
{
    FILE *file = fopen("/proc/self/status", "r");
    if (!file) return -1;
    int rss = -1;
    char line[128];
    while (fgets(line, sizeof line, file))
        if (sscanf(line, "VmRSS: %d", &rss) == 1) break;
    fclose(file);
    return rss;
}

// Called by the IPC thread. Return the previous mode's samples before switching
// modes, so a new recording never includes the frame crossing the button press.
void perf_collect(int mode, struct perf_batch *out)
{
    pthread_mutex_lock(&lock);
    int old = atomic_exchange(&enabled, mode);
    if (old != mode) {
        baseline = 0;
        last_rss = 0;
    }
    out->size = queue.size;
    out->dropped = queue.dropped + atomic_exchange(&skipped, 0);
    out->errors = queue.errors;
    memcpy(out->rows, queue.rows, queue.size * sizeof queue.rows[0]);
    queue.size = queue.dropped = queue.errors = 0;
    pthread_mutex_unlock(&lock);

    out->rss_kib = -1;
    if (old) {
        int64_t now = now_ns();
        if (!last_rss || now - last_rss >= 1000000000) {
            last_rss = now;
            out->rss_kib = rss_kib();
        }
    }
}
