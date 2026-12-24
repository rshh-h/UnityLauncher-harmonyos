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
#include "unityplayer.h"

static OHNativeWindow *surface;
static char *config;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static atomic_bool closing;

// Only dispatch into Unity from the thread that created its Activity.
struct event {
    uint32_t cmd;
    int32_t action, code, x, y;
    struct event *next;
};
static struct event *first, *last;

void android_window_map_point(float *x, float *y);

void game_input_poll(void)
{
    pthread_mutex_lock(&mutex);
    struct event *e = first;
    first = last = NULL;
    pthread_mutex_unlock(&mutex);
    while (e) {
        struct event *next = e->next;
        if (e->cmd == GAME_KEY) {
            static int reported;
            int ok = up_inject_key(2, UP_SOURCE_KEYBOARD, e->action, e->code, 0, e->x);
            if (!reported++) fprintf(stderr, "Unity keyboard connected: %d\n", ok);
        } else {
            float x = e->x, y = e->y;
            android_window_map_point(&x, &y);
            up_inject_mouse(3, e->action, e->code, x, y, 0, 0);
        }
        free(e);
        e = next;
    }
}

const char *run_game(char *settings, OHNativeWindow *window, atomic_bool *close);

static int receive(uint32_t cmd, const OHIPCParcel *data, OHIPCParcel *reply, void *user)
{
    int rc = 0;
    pthread_mutex_lock(&mutex);
    if (cmd == GAME_CLOSE) {
        atomic_store(&closing, 1);
    } else if ((cmd == GAME_KEY || cmd == GAME_MOUSE) && surface && !atomic_load(&closing)) {
        struct event *e = calloc(1, sizeof *e);
        if (e) {
            e->cmd = cmd;
            OH_IPCParcel_ReadInt32(data, &e->action);
            OH_IPCParcel_ReadInt32(data, &e->code);
            OH_IPCParcel_ReadInt32(data, &e->x);
            OH_IPCParcel_ReadInt32(data, &e->y);
            if (last) last->next = e;
            else first = e;
            last = e;
        }
    } else if (cmd == GAME_START && !config) {
        const char *text = OH_IPCParcel_ReadString(data);
        if (text) config = strdup(text);
        rc = OH_NativeWindow_ReadFromParcel((OHIPCParcel *)data, &surface);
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
    return OH_IPCRemoteStub_Create("com.yiyi.unitylauncher.game", receive, NULL, NULL);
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
        const char *msg = run_game(config, surface, &closing);
        OH_LOG_Print(LOG_APP, LOG_INFO, 0, "UnityWindow", "%{public}s", msg);
        fprintf(stderr, "END %s\n", msg);
    }
    if (surface) OH_NativeWindow_DestroyNativeWindow(surface);
}
