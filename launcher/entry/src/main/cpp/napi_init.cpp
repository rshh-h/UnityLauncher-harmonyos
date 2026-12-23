#include "napi/native_api.h"
#include <sys/utsname.h>
#include <unistd.h>

namespace {
napi_value GetSystemInfo(napi_env env, napi_callback_info)
{
    struct utsname system {};
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (uname(&system) != 0 || pageSize <= 0) {
        napi_throw_error(env, nullptr, "Unable to read system information");
        return nullptr;
    }

    napi_value result = nullptr;
    napi_value machine = nullptr;
    napi_value bytes = nullptr;
    if (napi_create_object(env, &result) != napi_ok ||
        napi_create_string_utf8(env, system.machine, NAPI_AUTO_LENGTH, &machine) != napi_ok ||
        napi_create_int64(env, pageSize, &bytes) != napi_ok ||
        napi_set_named_property(env, result, "machine", machine) != napi_ok ||
        napi_set_named_property(env, result, "pageSize", bytes) != napi_ok) {
        napi_throw_error(env, nullptr, "Unable to return system information");
        return nullptr;
    }
    return result;
}

napi_value Init(napi_env env, napi_value exports)
{
    napi_property_descriptor method = {
        "getSystemInfo", nullptr, GetSystemInfo, nullptr, nullptr, nullptr, napi_default, nullptr
    };
    napi_define_properties(env, exports, 1, &method);
    return exports;
}

napi_module launcherModule = {
    .nm_version = 1,
    .nm_flags = 0,
    .nm_filename = nullptr,
    .nm_register_func = Init,
    .nm_modname = "launcher",
    .nm_priv = nullptr,
    .reserved = {0}
};
}

extern "C" __attribute__((constructor)) void RegisterLauncherModule()
{
    napi_module_register(&launcherModule);
}
