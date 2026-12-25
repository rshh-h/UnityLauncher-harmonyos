#pragma once
#include <stdint.h>

// One row of the IPC payload. Integer microseconds are exactly representable in JS.
enum { PERF_CAPACITY = 256, PERF_FIELDS = 8 };
struct perf_batch {
    int32_t size, dropped, errors, rss_kib;
    double rows[PERF_CAPACITY][PERF_FIELDS];
};

void perf_collect(int mode, struct perf_batch *out);
void perf_swap(int ok, int64_t start, int64_t end, int64_t cpu);
int64_t perf_start(void);
enum perf_stage { PERF_SHADER, PERF_TEXTURE, PERF_ASSET };
void perf_finish(int64_t start, enum perf_stage stage);
void perf_observe_gc(void *runtime);
void perf_gc_event(int begin, int64_t now);
void perf_gc_available(void);
