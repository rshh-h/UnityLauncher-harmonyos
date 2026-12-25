#include <sys/time.h>
// OHOS native game-side flat API adapter. The GNU Steam client remains in HMDeck.
// Interface handles refer only to objects returned by the official game session.
#include "sdk.h"
#include "client.h"
#include "wire.h"
#include "callbacks.h"
#include "so_loader.h"
#include "methods.h"
#include "channel.h"
#include <unistd.h>
#include <cstdio>
#include <mutex>
namespace
{
using namespace hmosbridge;
using Key = uintptr_t;
std::recursive_mutex guard;
Channel *channel = nullptr;
int pipeId = 0, userId = 0;
Key client = 0;
uint32_t app = 0;
uint64_t seq = 0;
bool initialized = false;
std::vector<unsigned char> callback;
void closeLink()
{
    if (channel)
        channel->release();
    channel = nullptr;
    initialized = false;
}
template <typename T> void arg(Buffer &b, T t)
{
    b.Put((uint64_t)t);
}
void arg(Buffer &b, const char *t)
{
    b.String(t);
}
template <typename... T> Buffer rpc(Key object, uint32_t method, T... args)
{
    std::lock_guard<std::recursive_mutex> lock(guard);
    if (!channel || channel->current() == Channel::Closed)
        throw WireError();
    Buffer q;
    q.Put(object);
    q.Put(method);
    (arg(q, args), ...);
    if (q.data.size() > sizeof(channel->data))
        throw WireError();
    memcpy(channel->data, q.data.data(), q.data.size());
    channel->length = q.data.size();
    channel->publish(Channel::Request);
    int state = channel->wait(Channel::Response, 6500);
    size_t n = channel->length;
    if (state != Channel::Response || n > sizeof(channel->data) || n < 24) {
        fprintf(stderr, "[steam-native] response %d method %u error %d\n", state, method, errno);
        closeLink();
        throw WireError();
    }
    Buffer res;
    res.data.assign(channel->data, channel->data + n);
    if (res.Get() != 0x484d534252 || res.Get() != ++seq) {
        closeLink();
        throw WireError();
    }
    auto status = res.Get();
    if (status) {
        fprintf(stderr, "[steam-native] method %u status %llu\n", method, (unsigned long long)status);
        throw WireError();
    }
    return res;
}
template <typename... T> Key value(Key object, uint32_t method, T... args)
{
    try {
        return rpc(object, method, args...).Get();
    } catch (...) {
        return 0;
    }
}
Key get(Key o, uint32_t m, int u, int p, const char *version)
{
    if (o != client || !o || p != pipeId || u != userId || !version)
        return 0;
    auto id = m == M_SteamClient_GetISteamUtils ? value(o, m, p, version) : value(o, m, u, p, version);
    fprintf(stderr, "[steam-native] interface %.60s %s\n", version, id ? "ready" : "unavailable");
    return id;
}
#define GETTER(n)                                                                                              \
    static Key n(Key o, int u, int p, const char *v)                                                           \
    {                                                                                                          \
        return get(o, M_SteamClient_##n, u, p, v);                                                             \
    }
#include "getters.inc"
#undef GETTER
Key getUtils(Key o, int p, const char *v)
{
    return get(o, M_SteamClient_GetISteamUtils, userId, p, v);
}
bool restart(uint32_t requested)
{
    // Steam has already launched this process through its broker for this AppID.
    bool need = !channel || (requested && requested != app);
    fprintf(stderr, "[steam-native] startup AppID %u, broker %u, restart %d\n", requested, app, need);
    return need;
}
void finish()
{
    std::lock_guard<std::recursive_mutex> lock(guard);
    try {
        if (client && userId)
            rpc(client, M_SteamClient_ReleaseUser, pipeId, userId);
        if (client && pipeId)
            rpc(client, M_SteamClient_BReleaseSteamPipe, pipeId);
    } catch (...) {
    }
    client = pipeId = userId = 0;
    closeLink();
}
bool begin()
{
    std::lock_guard<std::recursive_mutex> lock(guard);
    if (initialized)
        return true;
    if (!client)
        client = value(0, 0, "SteamClient020");
    if (client)
        pipeId = value(client, M_SteamClient_CreateSteamPipe);
    if (pipeId)
        userId = value(client, M_SteamClient_ConnectToGlobalUser, pipeId);
    fprintf(stderr, "[steam-native] official client=%d pipe=%d verified user=%d\n", !!client, !!pipeId,
            !!userId);
    if (!userId) {
        finish();
        return false;
    }
    auto utils = getUtils(client, pipeId, "SteamUtils010");
    auto apps = GetISteamApps(client, userId, pipeId, "STEAMAPPS_INTERFACE_VERSION008");
    auto user = GetISteamUser(client, userId, pipeId, "SteamUser021");
    auto actual = utils ? value(utils, M_SteamUtils_GetAppID) : 0;
    bool permitted = apps && actual == app && value(apps, M_STEAMAPPS_BIsSubscribedApp, app);
    bool online = user && value(user, M_SteamUser_BLoggedOn);
    fprintf(stderr, "[steam-native] actual AppID %u, subscribed=%d online=%d\n", (unsigned)actual, permitted,
            online);
    initialized = permitted && online;
    if (!initialized)
        finish();
    return initialized;
}
int getUser()
{
    return initialized ? userId : 0;
}
int getPipe()
{
    return initialized ? pipeId : 0;
}
Key factory(const char *v)
{
    return initialized && v && !strcmp(v, "SteamClient020") ? client : 0;
}
Key getClient()
{
    return initialized ? client : 0;
}
Key findForUser(int u, const char *version)
{
    return initialized ? GetISteamGenericInterface(client, u, pipeId, version) : 0;
}
bool quota(Key obj, uint64_t *total, uint64_t *available)
{
    if (!total || !available)
        return false;
    try {
        auto b = rpc(obj, M_STEAMREMOTESTORAGE_GetQuota, 1, 1);
        if (!b.Get())
            return false;
        *total = b.Get();
        *available = b.Get();
        return true;
    } catch (...) {
        return false;
    }
}
// This launch mode never grants write access to Steam Cloud. Report
// the documented failure for each operation, including k_uAPICallInvalid.
bool denyBatch(Key)
{
    static bool logged = false;
    if (!logged) {
        fprintf(stderr, "[steam-native] read-only: write batch rejected\n");
        logged = true;
    }
    return false;
}
uint64_t denyWrite(Key, const char *, const void *, uint32_t)
{
    fprintf(stderr, "[steam-native] read-only: async write rejected\n");
    return k_uAPICallInvalid;
}
bool denyDelete(Key, const char *)
{
    fprintf(stderr, "[steam-native] read-only: delete rejected\n");
    return false;
}
int readCloud(Key obj, const char *name, void *out, int capacity)
{
    if (!name || !out || capacity <= 0 || capacity > int(MaxFrame) - 40)
        return 0;
    try {
        auto b = rpc(obj, M_STEAMREMOTESTORAGE_FileRead, name, 1, capacity, capacity);
        const uint64_t count = b.Get(), output = b.Get();
        if (count > output || output > uint64_t(capacity))
            return 0;
        b.Read(out, count);
        static bool logged = false;
        if (count && !logged) {
            logged = true;
            fprintf(stderr, "[steam-native] Steam file read completed\n");
        }
        return int(count);
    } catch (...) {
        return 0;
    }
}
const char *change(Key obj, int index, int *kind, int *path)
{
    thread_local std::string value;
    if (!kind || !path)
        return nullptr;
    try {
        auto b = rpc(obj, M_STEAMREMOTESTORAGE_GetLocalFileChange, index, 1, 1);
        bool present = false;
        value = b.String(&present);
        *kind = b.Get();
        *path = b.Get();
        return present ? value.c_str() : nullptr;
    } catch (...) {
        return nullptr;
    }
}
const char *country(Key obj)
{
    thread_local std::string result;
    try {
        result = rpc(obj, M_SteamUtils_GetIPCountry).String();
        fprintf(stderr, "[steam-native] GetIPCountry returned %zu bytes\n", result.size());
        return result.c_str();
    } catch (...) {
        return nullptr;
    }
}
void dispatchInit()
{
    callback.clear();
}
void run(int p)
{
    if (initialized && p == pipeId)
        try {
            rpc(client, M_SteamClient_RunFrame);
        } catch (...) {
        }
}
struct ManagedMessage {
    int user, code;
    unsigned char *param;
    int size;
};
bool next(int p, ManagedMessage *msg)
{
    if (p != pipeId || !msg || !initialized)
        return false;
    try {
        for (unsigned i = 0; i < 64; i++) {
            auto r = rpc(0, 1, p);
            if (!r.Get())
                return false;
            int u = r.Get(), code = r.Get();
            r.Get();
            bool supported = r.Get();
            if (supported && CallbackCodec(code, nullptr, 0, r, false, callback) == Ok) {
                *msg = {u, code, callback.data(), (int)callback.size()};
                return true;
            }
            fprintf(stderr, "[steam-native] unhandled callback %d\n", code);
            rpc(0, 2, p);
        }
    } catch (...) {
    }
    return false;
}
void freeLast(int p)
{
    if (p == pipeId && initialized)
        try {
            rpc(0, 2, p);
            callback.clear();
        } catch (...) {
        }
}
bool result(int p, uint64_t call, void *output, int size, int code, bool *failed)
{
    if (!output || !failed || !initialized || p != pipeId || size < 0 || CallbackSize(code) != (size_t)size)
        return false;
    try {
        auto r = rpc(0, 4, p, call, code);
        bool success = r.Get();
        *failed = r.Get();
        if (!success)
            return false;
        std::vector<unsigned char> tmp;
        if (CallbackCodec(code, nullptr, 0, r, false, tmp) != Ok || tmp.size() != (size_t)size)
            return false;
        memcpy(output, tmp.data(), size);
        return true;
    } catch (...) {
        return false;
    }
}
void warning(Key o, void *hook)
{
    try {
        rpc(o, M_SteamClient_SetWarningMessageHook, !!hook);
    } catch (...) {
    }
}
void memory()
{
    if (initialized)
        try {
            rpc(0, 3);
        } catch (...) {
        }
}
int controllers(Key o, uint64_t *ids)
{
    if (!ids)
        return 0;
    try {
        auto b = rpc(o, M_SteamInput_GetConnectedControllers, 1, STEAM_INPUT_MAX_COUNT);
        auto count = b.Get();
        if (count > STEAM_INPUT_MAX_COUNT || count != b.Get())
            return 0;
        for (size_t i = 0; i < count; i++)
            ids[i] = b.Get();
        return (int)count;
    } catch (...) {
        return 0;
    }
}
template <uint32_t m> Key single(Key o)
{
    return value(o, m);
}
template <uint32_t m> Key one(Key o, uint32_t a)
{
    return value(o, m, a);
}
template <uint32_t m> Key wide(Key o, uint64_t a)
{
    return value(o, m, a);
}
template <uint32_t m> Key str(Key o, const char *s)
{
    return value(o, m, s);
}
template <uint32_t m> bool stat(Key o, const char *key, void *out)
{
    if (!out)
        return false;
    try {
        auto b = rpc(o, m, key, 1);
        bool ok = b.Get();
        if (ok) {
            uint32_t v = b.Get();
            memcpy(out, &v, m == M_STEAMUSERSTATS_GetAchievement ? 1 : 4);
        }
        return ok;
    } catch (...) {
        return false;
    }
}
#define E(n, func)                                                                                             \
    {                                                                                                          \
#n, (void *)(func)                                                                                     \
    }
const so_shim api[] = {
    E(SteamAPI_RestartAppIfNecessary, restart),
    E(SteamAPI_Init, begin),
    E(SteamAPI_Shutdown, finish),
    E(SteamAPI_GetHSteamPipe, getPipe),
    E(SteamAPI_GetHSteamUser, getUser),
    E(SteamInternal_CreateInterface, factory),
    E(SteamInternal_FindOrCreateUserInterface, findForUser),
    E(SteamAPI_ISteamRemoteStorage_GetQuota, quota),
    E(SteamAPI_ISteamRemoteStorage_FileRead, readCloud),
    E(SteamAPI_ISteamRemoteStorage_BeginFileWriteBatch, denyBatch),
    E(SteamAPI_ISteamRemoteStorage_EndFileWriteBatch, denyBatch),
    E(SteamAPI_ISteamRemoteStorage_FileWriteAsync, denyWrite),
    E(SteamAPI_ISteamRemoteStorage_FileDelete, denyDelete),
    E(SteamAPI_ISteamRemoteStorage_GetLocalFileChange, change),
    E(SteamClient, getClient),
    E(SteamAPI_ManualDispatch_Init, dispatchInit),
    E(SteamAPI_ManualDispatch_RunFrame, run),
    E(SteamAPI_ManualDispatch_GetNextCallback, next),
    E(SteamAPI_ManualDispatch_FreeLastCallback, freeLast),
    E(SteamAPI_ManualDispatch_GetAPICallResult, result),
    E(SteamAPI_ReleaseCurrentThreadMemory, memory),
    E(SteamAPI_ISteamClient_SetWarningMessageHook, warning),
    E(SteamAPI_ISteamClient_GetISteamUtils, getUtils),
#define GETTER(n) E(SteamAPI_ISteamClient_##n, n),
#include "getters.inc"
#undef GETTER
    E(SteamAPI_ISteamUtils_GetIPCountry, country),
    E(SteamAPI_ISteamUtils_GetAppID, single<M_SteamUtils_GetAppID>),
    E(SteamAPI_ISteamUtils_IsSteamRunningOnSteamDeck, single<M_SteamUtils_IsSteamRunningOnSteamDeck>),
    E(SteamAPI_ISteamUser_GetSteamID, single<M_SteamUser_GetSteamID>),
    E(SteamAPI_ISteamApps_BIsDlcInstalled, one<M_STEAMAPPS_BIsDlcInstalled>),
    E(SteamAPI_ISteamInput_Init, one<M_SteamInput_Init>),
    E(SteamAPI_ISteamInput_RunFrame, one<M_SteamInput_RunFrame>),
    E(SteamAPI_ISteamInput_Shutdown, single<M_SteamInput_Shutdown>),
    E(SteamAPI_ISteamInput_GetConnectedControllers, controllers),
    E(SteamAPI_ISteamInput_GetControllerForGamepadIndex, one<M_SteamInput_GetControllerForGamepadIndex>),
    E(SteamAPI_ISteamInput_GetInputTypeForHandle, wide<M_SteamInput_GetInputTypeForHandle>),
    E(SteamAPI_ISteamInput_GetSessionInputConfigurationSettings,
      single<M_SteamInput_GetSessionInputConfigurationSettings>),
    E(SteamAPI_ISteamUserStats_RequestCurrentStats, single<M_STEAMUSERSTATS_RequestCurrentStats>),
    E(SteamAPI_ISteamUserStats_GetAchievement, stat<M_STEAMUSERSTATS_GetAchievement>),
    E(SteamAPI_ISteamUserStats_GetStatInt32, stat<M_STEAMUSERSTATS_GetStatInt>),
    E(SteamAPI_ISteamUserStats_GetStatFloat, stat<M_STEAMUSERSTATS_GetStatFloat>),
    E(SteamAPI_ISteamRemoteStorage_FileExists, str<M_STEAMREMOTESTORAGE_FileExists>),
    E(SteamAPI_ISteamRemoteStorage_GetFileSize, str<M_STEAMREMOTESTORAGE_GetFileSize>),
    E(SteamAPI_ISteamRemoteStorage_GetLocalFileChangeCount,
      single<M_STEAMREMOTESTORAGE_GetLocalFileChangeCount>),
    E(SteamAPI_ISteamRemoteStorage_IsCloudEnabledForAccount,
      single<M_STEAMREMOTESTORAGE_IsCloudEnabledForAccount>),
    E(SteamAPI_ISteamRemoteStorage_IsCloudEnabledForApp, single<M_STEAMREMOTESTORAGE_IsCloudEnabledForApp>),
    {nullptr, nullptr}};
} // namespace
extern "C" void steam_native_end()
{
    finish();
}
extern "C" int steam_native_connect(uint32_t app_id, int fd)
{
    // The ability already checked the OS-assigned calling app and UID, the
    // one-use request identifier, and the AppID. Only the matching Want can
    // deliver this sealed shared region. File metadata access is independent.
    if (!app_id || fd < 0)
        return -1;
    app = app_id;
    auto size = lseek(fd, 0, SEEK_END);
    if (size == static_cast<off_t>(sizeof(Channel)))
        channel = Channel::map(fd);
    if (!channel || channel->app != app || channel->current() != Channel::Idle) {
        fprintf(stderr, "[steam-native] region length=%lld map=%d err=%d\n", (long long)size, !!channel, errno);
        if (channel)
            munmap(channel, sizeof(Channel));
        channel = nullptr;
        return -1;
    }
    client = value(0, 0, "SteamClient020");
    if (!client) {
        closeLink();
        return -1;
    }
    so_register_fake_lib("steam_api64", api);
    so_register_fake_lib("libsteam_api64.so", api);
    fprintf(stderr, "[steam-native] connected to HMDeck for app %u\n", app);
    return 0;
}
