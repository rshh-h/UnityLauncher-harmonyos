#include "napi/native_api.h"
#include <cerrno>
#include <csignal>
#include <sys/utsname.h>
#include <unistd.h>
#include <string>

extern "C" char *scan_library(const char *path);
extern "C" void free_report(char *report);
napi_value OpenWindow(napi_env, napi_callback_info);
napi_value CloseWindow(napi_env, napi_callback_info);
napi_value WindowState(napi_env, napi_callback_info);
napi_value SendInput(napi_env, napi_callback_info);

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

napi_value ScanLibrary(napi_env env, napi_callback_info info)
{
    size_t count = 1;
    napi_value arg = nullptr;
    size_t length = 0;
    napi_get_cb_info(env, info, &count, &arg, nullptr, nullptr);
    if (!count || napi_get_value_string_utf8(env, arg, nullptr, 0, &length) != napi_ok || length == 0) {
        napi_throw_type_error(env, nullptr, "Missing game directory");
        return nullptr;
    }
    std::string path(length, '\0');
    napi_get_value_string_utf8(env, arg, path.data(), length + 1, &length);
    char *json = scan_library(path.c_str());
    napi_value report = nullptr;
    napi_create_string_utf8(env, json, NAPI_AUTO_LENGTH, &report);
    free_report(json);
    return report;
}

napi_value IsRunning(napi_env env, napi_callback_info info)
{
    size_t count = 1;
    napi_value argument, result;
    int32_t pid = 0;
    napi_get_cb_info(env, info, &count, &argument, nullptr, nullptr);
    if (count) napi_get_value_int32(env, argument, &pid);
    // Signal 0 only checks whether the child still exists. It sends no signal.
    napi_get_boolean(env, pid > 0 && (kill(pid, 0) == 0 || errno != ESRCH), &result);
    return result;
}

napi_value Init(napi_env env, napi_value exports)
{
    napi_property_descriptor methods[] = {
        {"openWindow", nullptr, OpenWindow, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"sendInput", nullptr, SendInput, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"closeWindow", nullptr, CloseWindow, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"windowState", nullptr, WindowState, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"isRunning", nullptr, IsRunning, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"getSystemInfo", nullptr, GetSystemInfo, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"scanLibrary", nullptr, ScanLibrary, nullptr, nullptr, nullptr, napi_default, nullptr}
    };
    napi_define_properties(env, exports, sizeof(methods) / sizeof(methods[0]), methods);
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
