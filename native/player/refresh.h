#pragma once
#include <stdint.h>

// The last two valid samples must agree. A missing reading interrupts the pair.
struct refresh_filter { int previous, stable; };

static inline int refresh_observe(struct refresh_filter *filter, int hz)
{
    if (hz > 0 && hz == filter->previous) filter->stable = hz;
    filter->previous = hz;
    return filter->stable;
}

// IPC publishes a window snapshot. Only the child event loop owns NativeVSync.
void refresh_request(int screen, int target_hz);
int refresh_measured(void);
int refresh_start(int screen);
void refresh_poll(int64_t now_ms, int frames);
void refresh_stop(void);
void refresh_frame(void *user);
