#include <AbilityKit/native_child_process.h>
#include <hilog/log.h>
#include <dlfcn.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <string>
#include <mono/mini/jit.h>
#include <mono/metadata/assembly.h>
#include <mono/metadata/debug-helpers.h>
#include <mono/metadata/mono-config.h>
#include <mono/metadata/object.h>

std::string TestUnityBridge(int fd, const std::string &version, const std::string &managed);

namespace {
void Record(int fd, const std::string &message)
{
    OH_LOG_Print(LOG_APP, LOG_INFO, 0, "UnitySession", "%{public}s", message.c_str());
    dprintf(fd, "%s\n", message.c_str());
}

std::string TestMono(int fd, const std::string &managed)
{
    if (access((managed + "/mscorlib.dll").c_str(), R_OK) != 0) {
        return std::string("子进程未能读取 mscorlib.dll · ") + strerror(errno);
    }
    Record(fd, "正在加载 ARM64 Mono");
    void *runtime = dlopen("libmonoboehm-2.0.so", RTLD_NOW | RTLD_GLOBAL);
    if (!runtime) {
        return dlerror();
    }
#define BIND(name) auto name = reinterpret_cast<decltype(&::name)>(dlsym(runtime, #name)); if (!name) return dlerror()
    BIND(mono_set_dirs);
    BIND(mono_set_assemblies_path);
    BIND(mono_config_parse);
    BIND(mono_jit_init_version);
    BIND(mono_get_corlib);
    BIND(mono_method_desc_new);
    BIND(mono_method_desc_search_in_image);
    BIND(mono_method_desc_free);
    BIND(mono_compile_method);
    BIND(mono_jit_info_table_find);
    BIND(mono_jit_info_get_code_size);
    BIND(mono_runtime_invoke);
    BIND(mono_object_unbox);
    BIND(mono_domain_assembly_open);
    BIND(mono_assembly_get_image);
    BIND(mono_image_get_table_rows);
    BIND(mono_jit_cleanup);
#undef BIND
    Record(fd, "正在初始化游戏类库");
    mono_set_dirs(managed.c_str(), managed.c_str());
    mono_set_assemblies_path(managed.c_str());
    mono_config_parse(nullptr);
    auto domain = mono_jit_init_version("UnityLauncher", "v4.0.30319");
    if (!domain) return "Mono 初始化失败";
    Record(fd, "正在编译 System.Math.Abs");
    auto desc = mono_method_desc_new("System.Math:Abs(int)", 1);
    auto method = mono_method_desc_search_in_image(desc, mono_get_corlib());
    mono_method_desc_free(desc);
    if (!method) return "缺少 System.Math.Abs(int)";
    void *code = mono_compile_method(method);
    auto jit = code ? mono_jit_info_table_find(domain, code) : nullptr;
    if (!jit || mono_jit_info_get_code_size(jit) <= 0) return "没有可验证的 JIT 代码";
    int arg = -37;
    void *args[] = { &arg };
    MonoObject *error = nullptr;
    auto result = mono_runtime_invoke(method, nullptr, args, &error);
    if (!result || error || *static_cast<int *>(mono_object_unbox(result)) != 37) return "JIT 执行结果异常";
    std::string report = "ARM64 JIT · Abs(-37) = 37 · " + std::to_string(mono_jit_info_get_code_size(jit)) + " 字节";
    Record(fd, report);
    const auto primary = managed + "/Assembly-CSharp.dll";
    if (access(primary.c_str(), R_OK) == 0) {
        Record(fd, "正在打开主程序集");
        auto assembly = mono_domain_assembly_open(domain, primary.c_str());
        if (!assembly) return "主程序集加载失败";
        const int methods = mono_image_get_table_rows(mono_assembly_get_image(assembly), MONO_TABLE_METHOD);
        if (methods <= 0) return "主程序集未读到方法表";
        report += " · 主程序集 " + std::to_string(methods) + " 个方法";
        Record(fd, report);
    }
    Record(fd, "正在清理 Mono 运行环境");
    mono_jit_cleanup(domain);
    return "通过 · " + report;
}
}

// Each session owns its Mono runtime, GC, signal handlers and assembly search path.
extern "C" __attribute__((visibility("default"))) void TestRuntime(NativeChildProcess_Args args)
{
    if (!args.entryParams || !args.fdList.head) return;
    int fd = args.fdList.head->fd;
    dup2(fd, STDERR_FILENO);
    dup2(fd, STDOUT_FILENO);
    setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string params(args.entryParams);
    const auto split = params.find('\n');
    const auto result = split == std::string::npos ? TestMono(fd, params)
        : TestUnityBridge(fd, params.substr(0, split), params.substr(split + 1));
    Record(fd, "END " + result);
    close(fd);
}
