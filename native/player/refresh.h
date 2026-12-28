#pragma once
#include <stdint.h>

// The last two valid samples must agree. A missing reading interrupts the pair.
struct refresh_filter { int previous, stable; };

// A vote made during loading can go idle before the first VSync callback.
// Keep the window's request pending until a successful swap can arm it.
static inline int refresh_target_hz(int requested_hz, int submitted_frames)
{
    return submitted_frames ? requested_hz : 0;
}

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
