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

static OHNativeWindow *surface;
static char *config;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static atomic_bool closing;

const char *run_game(char *settings, OHNativeWindow *window, atomic_bool *close);

static int receive(uint32_t cmd, const OHIPCParcel *data, OHIPCParcel *reply, void *user)
{
    int rc = 0;
    pthread_mutex_lock(&mutex);
    if (cmd == GAME_CLOSE) {
        atomic_store(&closing, 1);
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
