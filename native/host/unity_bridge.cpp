#include "il2cpp_mono.h"
#include <mono/mini/jit.h>
#include <mono/metadata/assembly.h>
#include <mono/metadata/object.h>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <string>
#include <unistd.h>

// Use the same exported C interface as the ARM64 player. Keep the bridge out of the UI process.
std::string TestUnityBridge(int fd, const std::string &version, const std::string &managed)
{
    if (access((managed + "/UnityEngine.CoreModule.dll").c_str(), R_OK) != 0) return "未找到 Unity 核心模块";
    setenv("UA_MONO64_RUNTIME", "libmonoboehm-2.0.so", 1);
    setenv("UA_UNITY_VERSION", version.c_str(), 1);
    void *runtime = dlopen("libmonoboehm-2.0.so", RTLD_NOW | RTLD_GLOBAL);
    if (!runtime) return dlerror();
    void *lib = dlopen("libil2cpp.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return dlerror();

#define LOAD(handle, name, type) auto name = reinterpret_cast<type>(dlsym(handle, #name)); if (!name) return dlerror()
    LOAD(runtime, mono_jit_cleanup, decltype(&::mono_jit_cleanup));
    LOAD(lib, ua_mono_setup, ua_mono_setup_fn);
    LOAD(lib, il2cpp_init, int (*)(const char *));
    LOAD(lib, il2cpp_domain_get, MonoDomain *(*)());
    LOAD(lib, il2cpp_domain_get_assemblies, MonoAssembly **(*)(MonoDomain *, size_t *));
    LOAD(lib, il2cpp_domain_assembly_open, MonoAssembly *(*)(MonoDomain *, const char *));
    LOAD(lib, il2cpp_assembly_get_image, MonoImage *(*)(MonoAssembly *));
    LOAD(lib, il2cpp_class_from_name, MonoClass *(*)(MonoImage *, const char *, const char *));
    LOAD(lib, il2cpp_class_get_method_from_name, MonoMethod *(*)(MonoClass *, const char *, int));
    LOAD(lib, il2cpp_runtime_invoke, MonoObject *(*)(MonoMethod *, void *, void **, MonoObject **));
    LOAD(lib, il2cpp_object_unbox, void *(*)(MonoObject *));
#undef LOAD
    ua_mono_host host{};
    host.size = sizeof(host);
    host.unity_version = version.c_str();
    host.managed_dir = managed.c_str();
    if (ua_mono_setup(&host) != 0) return "Mono 桥接口版本不匹配";
    dprintf(fd, "正在通过播放器接口初始化 Unity %s\n", version.c_str());
    if (!il2cpp_init("UnityLauncher")) return "桥接初始化失败";
    MonoDomain *domain = il2cpp_domain_get();
    if (!domain) return "未创建 Mono 运行域";
    auto probe = [&]() -> std::string {
        size_t count = 0;
        if (!il2cpp_domain_get_assemblies(domain, &count) || !count) return "未能枚举程序集";
        if (access((managed + "/Assembly-CSharp.dll").c_str(), R_OK) == 0 &&
            !il2cpp_domain_assembly_open(domain, "Assembly-CSharp")) return "桥接未能打开主程序集";
        auto engine = il2cpp_domain_assembly_open(domain, "UnityEngine.CoreModule");
        auto image = engine ? il2cpp_assembly_get_image(engine) : nullptr;
        auto vector = image ? il2cpp_class_from_name(image, "UnityEngine", "Vector3") : nullptr;
        auto dot = vector ? il2cpp_class_get_method_from_name(vector, "Dot", 2) : nullptr;
        if (!dot) return "找不到 UnityEngine.Vector3.Dot";
        dprintf(fd, "正在通过播放器接口调用 Vector3.Dot\n");
        float a[] = {1, 2, 3}, b[] = {4, 5, 6};
        void *args[] = {a, b};
        MonoObject *error = nullptr;
        auto value = il2cpp_runtime_invoke(dot, nullptr, args, &error);
        if (error || !value || *static_cast<float *>(il2cpp_object_unbox(value)) != 32.0f)
            return "Vector3.Dot 执行结果异常";
        return "通过 · Unity " + version + " · Mono 桥 · " + std::to_string(count) +
            " 个程序集 · Vector3.Dot = 32";
    };
    const auto result = probe();
    dprintf(fd, "正在清理 Unity Mono 桥\n");
    mono_jit_cleanup(domain);
    return result;
}
