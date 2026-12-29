#include "napi/native_api.h"
#include "session_ipc.h"
#include "performance.h"
#include <cstring>
#include <AbilityKit/native_child_process.h>
#include <IPCKit/ipc_cremote_object.h>
#include <native_window/external_window.h>
#include <hilog/log.h>
#include <atomic>
#include <unistd.h>
#include <fcntl.h>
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
int pluginChannel = NO_HOST_PLUGIN;

void releaseChannel()
{
    if (pluginChannel >= 0) close(pluginChannel);
    pluginChannel = NO_HOST_PLUGIN;
}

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
    releaseChannel();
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
        if (!rc) rc = OH_IPCParcel_WriteInt32(data, pluginChannel >= 0 ? 1 : pluginChannel);
        if (!rc && pluginChannel >= 0) rc = OH_IPCParcel_WriteFileDescriptor(data, pluginChannel);
        if (!rc) rc = send(GAME_START, data);
        else OH_IPCParcel_Destroy(data);
        releaseChannel();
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
    napi_value args[3];
    size_t n = 3;
    napi_get_cb_info(env, info, &n, args, nullptr, nullptr);
    int32_t channel = NO_HOST_PLUGIN;
    if (n < 2 || (n == 3 && (napi_get_value_int32(env, args[2], &channel) != napi_ok || channel < -1)))
        return number(env, -1);
    std::lock_guard<std::mutex> scope(guard);
    if (pending || child) return number(env, -2);
    if (channel >= 0) {
        channel = fcntl(channel, F_DUPFD_CLOEXEC, 0);
        if (channel < 0) return number(env, -3);
    }
    pluginChannel = channel;
    error = 0;
    params = stringArg(env, args[1]);
    auto id = strtoull(stringArg(env, args[0]).c_str(), nullptr, 10);
    int rc = OH_NativeWindow_CreateNativeWindowFromSurfaceId(id, &window);
    if (!rc) rc = OH_Ability_CreateNativeChildProcess("libplayer.so", connected);
    if (!rc) pending = true;
    else release();
    return number(env, rc);
}

napi_value WindowState(napi_env env, napi_callback_info info)
{
    int32_t request = 0, rss = -1, dropped = 0, errors = 0, count = 0;
    int32_t screen = 0, target = 0, displayHz = 0;
    napi_value args[3], samples = nullptr;
    size_t n = 3;
    napi_get_cb_info(env, info, &n, args, nullptr, nullptr);
    if (n) napi_get_value_int32(env, args[0], &request);
    if (n > 1) napi_get_value_int32(env, args[1], &screen);
    if (n > 2) napi_get_value_int32(env, args[2], &target);
    std::lock_guard<std::mutex> scope(guard);
    if (child && (dead.load() || OH_IPCRemoteProxy_IsRemoteDead(child))) release();
    int32_t width = 0, height = 0, mode = 0, presented = 0;
    if (child) {
        OHIPCParcel *query = OH_IPCParcel_Create(), *reply = OH_IPCParcel_Create();
        OH_IPCParcel_WriteInt32(query, request);
        OH_IPCParcel_WriteInt32(query, screen);
        OH_IPCParcel_WriteInt32(query, target);
        if (!OH_IPCRemoteProxy_SendRequest(child, GAME_DISPLAY, query, reply, nullptr)) {
            OH_IPCParcel_ReadInt32(reply, &width);
            OH_IPCParcel_ReadInt32(reply, &height);
            OH_IPCParcel_ReadInt32(reply, &mode);
            OH_IPCParcel_ReadInt32(reply, &presented);
            OH_IPCParcel_ReadInt32(reply, &displayHz);
            OH_IPCParcel_ReadInt32(reply, &rss);
            OH_IPCParcel_ReadInt32(reply, &dropped);
            OH_IPCParcel_ReadInt32(reply, &errors);
            OH_IPCParcel_ReadInt32(reply, &count);
            if (count > 0 && count <= PERF_CAPACITY) {
                const size_t length = count * PERF_FIELDS;
                const size_t bytes = length * sizeof(double);
                const auto *data = OH_IPCParcel_ReadBuffer(reply, bytes);
                napi_value buffer;
                void *dst;
                if (data && napi_create_arraybuffer(env, bytes, &dst, &buffer) == napi_ok) {
                    std::memcpy(dst, data, bytes);
                    napi_create_typedarray(env, napi_float64_array, length, buffer, 0, &samples);
                } else dropped += count;
            }
        }
        OH_IPCParcel_Destroy(query);
        OH_IPCParcel_Destroy(reply);
    }
    napi_value result;
    napi_create_object(env, &result);
    napi_set_named_property(env, result, "status", number(env, error ? -1 : (pending || child ? 1 : 0)));
    napi_set_named_property(env, result, "presented", number(env, presented));
    napi_set_named_property(env, result, "width", number(env, width));
    napi_set_named_property(env, result, "height", number(env, height));
    napi_set_named_property(env, result, "mode", number(env, mode));
    napi_set_named_property(env, result, "displayHz", number(env, displayHz));
    napi_set_named_property(env, result, "rssKiB", number(env, rss));
    napi_set_named_property(env, result, "dropped", number(env, dropped));
    napi_set_named_property(env, result, "errors", number(env, errors));
    if (samples) napi_set_named_property(env, result, "samples", samples);
    return result;
}

napi_value SendInput(napi_env env, napi_callback_info info)
{
    napi_value args[7];
    size_t n = 7;
    napi_get_cb_info(env, info, &n, args, nullptr, nullptr);
    int32_t values[7];
    if (n != 5 && n != 7) return number(env, -1);
    for (size_t i = 0; i < n; i++) {
        if (napi_get_value_int32(env, args[i], &values[i]) != napi_ok) return number(env, -1);
    }
    std::lock_guard<std::mutex> scope(guard);
    if (!child || dead.load()) return number(env, -1);
    OHIPCParcel *parcel = OH_IPCParcel_Create();
    for (size_t i = 1; i < n; ++i) OH_IPCParcel_WriteInt32(parcel, values[i]);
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
