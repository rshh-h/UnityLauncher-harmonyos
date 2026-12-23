#include "napi/native_api.h"
#include "session_ipc.h"
#include <AbilityKit/native_child_process.h>
#include <IPCKit/ipc_cremote_object.h>
#include <native_window/external_window.h>
#include <hilog/log.h>
#include <atomic>
#include <mutex>
#include <string>

namespace {
std::mutex guard;
OHIPCRemoteProxy *child;
OHIPCDeathRecipient *recipient;
std::atomic_bool dead{false};
OHNativeWindow *window;
std::string params;
int error;
bool pending;

void release()
{
    if (child && recipient) OH_IPCRemoteProxy_RemoveDeathRecipient(child, recipient);
    if (recipient) OH_IPCDeathRecipient_Destroy(recipient);
    recipient = nullptr;
    if (child) OH_IPCRemoteProxy_Destroy(child);
    if (window) OH_NativeWindow_DestroyNativeWindow(window);
    window = nullptr;
    child = nullptr;
    params.clear();
}

int send(uint32_t code, OHIPCParcel *parcel)
{
    OHIPCParcel *reply = OH_IPCParcel_Create();
    int rc = OH_IPCRemoteProxy_SendRequest(child, code, parcel, reply, nullptr);
    OH_IPCParcel_Destroy(reply);
    OH_IPCParcel_Destroy(parcel);
    return rc;
}

void connected(int rc, OHIPCRemoteProxy *proxy)
{
    std::lock_guard<std::mutex> scope(guard);
    pending = false;
    child = proxy;
    if (!rc && !child) rc = -1;
    if (!rc && !window) {
        send(GAME_CLOSE, OH_IPCParcel_Create());
        release();
        return;
    }
    if (!rc) {
        dead.store(false);
        recipient = OH_IPCDeathRecipient_Create([](void *) { dead.store(true); }, nullptr, nullptr);
        rc = OH_IPCRemoteProxy_AddDeathRecipient(child, recipient);
    }
    if (!rc) {
        auto data = OH_IPCParcel_Create();
        rc = OH_IPCParcel_WriteString(data, params.c_str());
        if (!rc) rc = OH_NativeWindow_WriteToParcel(window, data);
        if (!rc) rc = send(GAME_START, data);
        else OH_IPCParcel_Destroy(data);
    }
    if (rc) {
        OH_LOG_Print(LOG_APP, LOG_ERROR, 0, "UnityWindow", "IPC error %{public}d", rc);
        error = rc;
        release();
    }
}

std::string stringArg(napi_env env, napi_value arg)
{
    size_t n = 0;
    napi_get_value_string_utf8(env, arg, nullptr, 0, &n);
    std::string value(n, 0);
    napi_get_value_string_utf8(env, arg, value.data(), n + 1, &n);
    return value;
}

napi_value number(napi_env env, int i)
{
    napi_value result;
    napi_create_int32(env, i, &result);
    return result;
}
}

napi_value OpenWindow(napi_env env, napi_callback_info info)
{
    napi_value args[2];
    size_t n = 2;
    napi_get_cb_info(env, info, &n, args, nullptr, nullptr);
    if (n != 2) return number(env, -1);
    std::lock_guard<std::mutex> scope(guard);
    if (pending || child) return number(env, -2);
    error = 0;
    params = stringArg(env, args[1]);
    auto id = strtoull(stringArg(env, args[0]).c_str(), nullptr, 10);
    int rc = OH_NativeWindow_CreateNativeWindowFromSurfaceId(id, &window);
    if (!rc) rc = OH_Ability_CreateNativeChildProcess("libplayer.so", connected);
    if (!rc) pending = true;
    else release();
    return number(env, rc);
}

napi_value WindowState(napi_env env, napi_callback_info)
{
    std::lock_guard<std::mutex> scope(guard);
    if (child && (dead.load() || OH_IPCRemoteProxy_IsRemoteDead(child))) release();
    return number(env, error ? -1 : (pending || child ? 1 : 0));
}

napi_value SendInput(napi_env env, napi_callback_info info)
{
    napi_value args[5];
    size_t n = 5;
    napi_get_cb_info(env, info, &n, args, nullptr, nullptr);
    int32_t values[5];
    if (n != 5) return number(env, -1);
    for (int i = 0; i < 5; i++) {
        if (napi_get_value_int32(env, args[i], &values[i]) != napi_ok) return number(env, -1);
    }
    std::lock_guard<std::mutex> scope(guard);
    if (!child || dead.load()) return number(env, -1);
    OHIPCParcel *parcel = OH_IPCParcel_Create();
    for (int i = 1; i < 5; ++i) OH_IPCParcel_WriteInt32(parcel, values[i]);
    OH_IPC_MessageOption option{OH_IPC_REQUEST_MODE_ASYNC, 0, nullptr};
    int rc = OH_IPCRemoteProxy_SendRequest(child, values[0] ? GAME_MOUSE : GAME_KEY, parcel, nullptr, &option);
    OH_IPCParcel_Destroy(parcel);
    return number(env, rc);
}

napi_value CloseWindow(napi_env env, napi_callback_info)
{
    std::lock_guard<std::mutex> scope(guard);
    if (child && !OH_IPCRemoteProxy_IsRemoteDead(child)) send(GAME_CLOSE, OH_IPCParcel_Create());
    if (!child) release();
    return number(env, 0);
}
