#include <native_vsync/native_vsync.h>
#include <window_manager/oh_display_manager.h>
#include <stdatomic.h>
#include <stdio.h>
#include "android_shims.h"
#include "framerate.h"
#include "game_display.h"
#include "refresh.h"

struct request { int screen, hz; };
static _Atomic(struct request) requested = (struct request){-1, 0};
static struct request active;
static struct refresh_filter filter;
static atomic_int measured, pacing;
static OH_NativeVSync *vsync;
static atomic_uintptr_t pending;
static uintptr_t generation;
static int last_frame;
static int64_t next_sample, next_log;

void refresh_request(int screen, int target_hz)
{
    struct request request = {screen, target_hz};
    atomic_store(&requested, request);
}

int refresh_measured(void)
{
    return atomic_load(&measured);
}

static int read_hz(int screen)
{
    NativeDisplayManager_DisplayInfo *info = NULL;
    if (OH_NativeDisplayManager_CreateDisplayById(screen, &info) != DISPLAY_MANAGER_OK) return 0;
    int hz = info->refreshRate;
    OH_NativeDisplayManager_DestroyDisplay(info);
    return hz;
}

int refresh_start(int screen)
{
    active.screen = screen;
    int hz = read_hz(screen);
    atomic_store(&measured, hz);
    filter.stable = hz > 0 ? hz : 60;
    atomic_store(&pacing, filter.stable);
    return filter.stable;
}

static void on_tick(long long timestamp, void *token)
{
    // A late callback from a previous window must not clear the new request.
    uintptr_t expected = (uintptr_t)token;
    atomic_compare_exchange_strong(&pending, &expected, 0);
}

void refresh_stop(void)
{
    if (vsync) {
        OH_NativeVSync_Destroy(vsync);
        vsync = NULL;
        atomic_store(&pending, 0);
        fprintf(stderr, "[refresh] released screen=%d target=%d\n", active.screen, active.hz);
    }
}

static void change_request(struct request request)
{
    refresh_stop();
    if (request.screen != active.screen) filter.previous = 0;
    active = request;
    next_sample = next_log = 0;
    if (active.hz <= 60) return;
    vsync = OH_NativeVSync_Create("UnityPlayer", sizeof("UnityPlayer") - 1);
    OH_NativeVSync_ExpectedRateRange range = {60, active.hz, active.hz};
    int rc = vsync ? OH_NativeVSync_SetExpectedFrameRateRange(vsync, &range) : -1;
    fprintf(stderr, "[refresh] request screen=%d target=%d rc=%d\n", active.screen, active.hz, rc);
    if (rc) refresh_stop();
    ++generation;
}

void refresh_poll(int64_t now_ms, int frames)
{
    struct request request = atomic_load(&requested);
    request.hz = refresh_target_hz(request.hz, frames);
    if (request.screen >= 0 && (request.screen != active.screen || request.hz != active.hz))
        change_request(request);
    if (vsync && last_frame != frames && !atomic_load(&pending)) {
        last_frame = frames;
        atomic_store(&pending, generation);
        int rc = OH_NativeVSync_RequestFrame(vsync, on_tick, (void *)generation);
        if (rc) {
            fprintf(stderr, "[refresh] callback request failed rc=%d\n", rc);
            refresh_stop();
        }
    }
    if (now_ms < next_sample) return;
    next_sample = now_ms + 500;
    int hz = read_hz(active.screen);
    int previous = atomic_exchange(&measured, hz);
    int stable = refresh_observe(&filter, hz);
    int changed = atomic_exchange(&pacing, stable) != stable;
    if (changed || previous != hz || now_ms >= next_log) {
        long long period = 0;
        if (vsync) OH_NativeVSync_GetPeriod(vsync, &period);
        struct pixels size = atomic_load(&game_display.size);
        fprintf(stderr, "[refresh] mono=%lld screen=%d target=%d hz=%d stable=%d period=%lld frames=%d mode=%d width=%d height=%d\n",
                (long long)now_ms, active.screen, active.hz, hz, stable, period, frames,
                atomic_load(&game_display.mode), size.width, size.height);
        next_log = now_ms + 2000;
    }
}

// The desktop pacing code and game target setters both run on UnityMain.
void oh_framerate_set_hz(int hz);

void refresh_frame(void *user)
{
    int hz = atomic_load(&pacing);
    if (hz != framerate_display_hz()) {
        oh_framerate_set_hz(hz);
        android_vsync_set_refresh_rate(hz);
        atomic_store(&game_display.hz, hz);
    }
    framerate_frame(user);
}
