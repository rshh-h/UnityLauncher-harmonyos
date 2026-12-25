#pragma once
#include <stdint.h>
#include <stdatomic.h>

struct pixels { int32_t width, height; };
struct game_display {
    _Atomic(struct pixels) size;  // Only update after the native buffer accepts the change.
    atomic_int mode;             // Unity FullScreenMode: 1 borderless, 3 windowed
    atomic_int hz;               // current Unity display clock
    int fit;
};
extern struct game_display game_display;
typedef void (*configure_screen_fn)(struct game_display *, const char *, int hz, int legacy);

// Reverse OH_SCALING_MODE_SCALE_FIT_V2 using the actual surface at the time of the event.
// Drags that leave the picture still need a release at the edge.
static inline int map_pointer(struct pixels view, struct pixels render, int fit, float *x, float *y)
{
    if (view.width <= 0 || view.height <= 0 || render.width <= 0 || render.height <= 0) return 0;
    float sx = (float)view.width / render.width, sy = (float)view.height / render.height;
    if (fit && sx > sy) {
        *x -= (view.width - render.width * sy) * .5f;
        sx = sy;
    } else if (fit && sy > sx) {
        *y -= (view.height - render.height * sx) * .5f;
        sy = sx;
    }
    *x /= sx;
    *y /= sy;
    int inside = *x >= 0 && *y >= 0 && *x < render.width && *y < render.height;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
    if (*x >= render.width) *x = render.width - 1;
    if (*y >= render.height) *y = render.height - 1;
    return inside;
}
