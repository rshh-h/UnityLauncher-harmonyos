#include <IPCKit/ipc_cremote_object.h>
#include <native_window/external_window.h>
#include <hilog/log.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include "session_ipc.h"
#include "performance.h"
#include "refresh.h"
#include "game_display.h"
#include "pc_module.h"
#include "unityplayer.h"

static OHNativeWindow *surface;
static char *config;
static int plugin_channel = NO_HOST_PLUGIN;
int game_presented(void);
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static atomic_bool closing;

struct game_display game_display;

// Only dispatch into Unity from the thread that created its Activity.
struct event {
    uint32_t cmd;
    int32_t action, code, x, y;
    struct pixels view;
    struct event *next;
};
static struct event *first, *last;

static void drain_input(pc_input_fn dispatch)
{
    pthread_mutex_lock(&mutex);
    struct event *e = first;
    first = last = NULL;
    pthread_mutex_unlock(&mutex);
    while (e) {
        struct event *next = e->next;
        if (e->cmd == GAME_KEY) {
            if (dispatch) {
                dispatch(0, e->action, e->code, e->x, 0);
            } else {
                static int reported;
                int ok = up_inject_key(2, UP_SOURCE_KEYBOARD, e->action, e->code, 0, e->x);
                if (!reported++) fprintf(stderr, "Unity keyboard connected: %d\n", ok);
            }
        } else {
            float x = e->x, y = e->y;
            static int dragging;
            int inside = map_pointer(e->view, atomic_load(&game_display.size), game_display.fit, &x, &y);
            if (e->action == 0) dragging = inside;
            if ((e->action == 7 && inside) || dragging) {
                if (dispatch) dispatch(1, e->action, e->code, (int)x, (int)y);
                else up_inject_mouse(3, e->action, e->code, x, y, 0, 0);
            }
            if (e->action == 1) dragging = 0;
        }
        free(e);
        e = next;
    }
}

void game_input_poll(void)
{
    drain_input(NULL);
}

void pc_input_poll(int width, int height, pc_input_fn dispatch)
{
    struct pixels size = {width, height};
    atomic_store(&game_display.size, size);
    drain_input(dispatch);
}

const char *run_game(char *settings, OHNativeWindow *window, atomic_bool *close, int channel);

static int receive(uint32_t cmd, const OHIPCParcel *data, OHIPCParcel *reply, void *user)
{
    int rc = 0;
    pthread_mutex_lock(&mutex);
    if (cmd == GAME_CLOSE) {
        atomic_store(&closing, 1);
    } else if (cmd == GAME_DISPLAY) {
        struct pixels size = atomic_load(&game_display.size);
        OH_IPCParcel_WriteInt32(reply, size.width);
        OH_IPCParcel_WriteInt32(reply, size.height);
        OH_IPCParcel_WriteInt32(reply, atomic_load(&game_display.mode));
        OH_IPCParcel_WriteInt32(reply, game_presented());
        int32_t mode = 0, screen = 0, target = 0;
        OH_IPCParcel_ReadInt32(data, &mode);
        OH_IPCParcel_ReadInt32(data, &screen);
        OH_IPCParcel_ReadInt32(data, &target);
        refresh_request(screen, target);
        OH_IPCParcel_WriteInt32(reply, refresh_measured());
        struct perf_batch batch;
        perf_collect(mode, &batch);
        OH_IPCParcel_WriteInt32(reply, batch.rss_kib);
        OH_IPCParcel_WriteInt32(reply, batch.dropped);
        OH_IPCParcel_WriteInt32(reply, batch.errors);
        OH_IPCParcel_WriteInt32(reply, batch.size);
        if (batch.size) OH_IPCParcel_WriteBuffer(reply, (const uint8_t *)batch.rows,
                                                batch.size * sizeof batch.rows[0]);
    } else if ((cmd == GAME_KEY || cmd == GAME_MOUSE) && surface && !atomic_load(&closing)) {
        struct event *e = calloc(1, sizeof *e);
        if (e) {
            e->cmd = cmd;
            OH_IPCParcel_ReadInt32(data, &e->action);
            OH_IPCParcel_ReadInt32(data, &e->code);
            OH_IPCParcel_ReadInt32(data, &e->x);
            OH_IPCParcel_ReadInt32(data, &e->y);
            if (cmd == GAME_MOUSE) {
                OH_IPCParcel_ReadInt32(data, &e->view.width);
                OH_IPCParcel_ReadInt32(data, &e->view.height);
            }
            if (last) last->next = e;
            else first = e;
            last = e;
        }
    } else if (cmd == GAME_START && !config) {
        const char *text = OH_IPCParcel_ReadString(data);
        if (text) config = strdup(text);
        rc = OH_NativeWindow_ReadFromParcel((OHIPCParcel *)data, &surface);
        int32_t binding = NO_HOST_PLUGIN;
        if (!rc) rc = OH_IPCParcel_ReadInt32(data, &binding);
        if (!rc && binding == 1) rc = OH_IPCParcel_ReadFileDescriptor(data, &plugin_channel);
        else if (binding == -1) plugin_channel = -1;
        else if (binding != NO_HOST_PLUGIN) rc = -1;
        if (!config || !surface || rc) {
            OH_LOG_Print(LOG_APP, LOG_ERROR, 0, "UnityWindow", "Read window failed %{public}d", rc);
            atomic_store(&closing, 1);
        }
    }
    pthread_cond_signal(&ready);
    pthread_mutex_unlock(&mutex);
    return rc;
}

__attribute__((visibility("default"))) OHIPCRemoteStub *NativeChildProcess_OnConnect(void)
{
    return OH_IPCRemoteStub_Create("unity.runtime.game.v2", receive, NULL, NULL);
}

__attribute__((visibility("default"))) void NativeChildProcess_MainProc(void)
{
    struct timespec timeout;
    clock_gettime(CLOCK_REALTIME, &timeout);
    timeout.tv_sec += 15;
    pthread_mutex_lock(&mutex);
    while (!surface && !atomic_load(&closing)) {
        if (pthread_cond_timedwait(&ready, &mutex, &timeout)) break;
    }
    int start = surface && config && !atomic_load(&closing);
    pthread_mutex_unlock(&mutex);
    if (start) {
        const char *msg = run_game(config, surface, &closing, plugin_channel);
        OH_LOG_Print(LOG_APP, LOG_INFO, 0, "UnityWindow", "%{public}s", msg);
        fprintf(stderr, "END %s\n", msg);
    }
    if (plugin_channel >= 0) close(plugin_channel);
    if (surface) OH_NativeWindow_DestroyNativeWindow(surface);
}
