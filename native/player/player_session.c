#include <AbilityKit/native_child_process.h>
#include <hilog/log.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "guest_tls.h"
#include "guest_api.h"
#include "so_loader.h"
#include "android_shims.h"
#include "egl_glue.h"
#include "fakejni.h"
#include "unityplayer.h"

extern void *ua_guest_slots(void);
extern const unsigned char ua_tp_check[], ua_tp_check_end[];

typedef void *(*read_tp)(void);
struct check { read_tp read; void *parent; int passed; };

static void *check_thread(void *arg)
{
    struct check *check = arg;
    void *expected = ua_guest_slots();
    check->passed = expected != check->parent && check->read() == expected && check->read() == expected;
    return NULL;
}

// Exercise a tiny, locally assembled Android TLS read on two threads before
// permitting the signed player to run its constructors.
static int check_tls(void)
{
    size_t size = (uintptr_t)ua_tp_check_end - (uintptr_t)ua_tp_check;
    size_t length = OH_TLS_RESERVE + 4096;
    void *image = mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (image == MAP_FAILED) return 0;
    memcpy(image, ua_tp_check, size);
    Elf64_Phdr text = { .p_type = PT_LOAD, .p_flags = PF_R | PF_X, .p_filesz = size };
    struct check check = { .read = (read_tp)image, .parent = ua_guest_slots() };
    if (oh_player_thread_abi((uintptr_t)image, &text, 1, (uintptr_t)image + 4096) == 0 &&
        mprotect(image, 4096, PROT_READ | PROT_EXEC) == 0) {
        __builtin___clear_cache((char *)image, (char *)image + size);
        pthread_t thread;
        if (check.read() == check.parent && !pthread_create(&thread, NULL, check_thread, &check)) {
            if (pthread_join(thread, NULL)) abort();
        }
    }
    munmap(image, length);
    return check.passed;
}

static void missing(const char *name, int is_func, void *data)
{
    fprintf(stderr, "missing %s %s\n", is_func ? "function" : "data", name);
}

const char *link_player(const char *dir, so_module **module, up_onload_fn *entry)
{
    if (sysconf(_SC_PAGESIZE) != 4096) return "当前加载器需要 4096 字节内存页";
    if (!check_tls()) return "Android 线程隔离自检失败";
    fprintf(stderr, "Android TLS on two threads OK\n");
    char path[PATH_MAX];
    if (snprintf(path, sizeof(path), "%s/libunity.so", dir) >= (int)sizeof(path)) return "路径过长";
    android_shims_set_api_level(GUEST_API_LEVEL);
    so_add_shims(egl_shims);
    so_add_shims(android_shims);
    so_add_shims(bionic_compat_table());
    so_register_fake_lib("liblog.so", android_log_shims);
    so_register_fake_lib("libandroid.so", android_ndk_shims);
    so_register_fake_lib("libOpenSLES.so", android_sles_shims);
    so_map_library("libmediandk.so", NULL);
    so_map_library("libvulkan.so", NULL);
    so_set_library_path(dir);
    fprintf(stderr, "正在链接 ARM64 libunity.so\n");
    so_module *player = so_load(path, NULL);
    if (!player) {
        fprintf(stderr, "ELF: %s\n", so_error());
        return "播放器加载失败";
    }
    if (so_unresolved_count(player)) {
        so_foreach_unresolved(player, missing, NULL);
        return "播放器存在未解析的系统接口";
    }
    up_onload_fn onload = (up_onload_fn)so_sym(player, "JNI_OnLoad");
    if (!onload) return "播放器缺少 JNI_OnLoad";
    *module = player;
    *entry = onload;
    return NULL;
}

static const char *load_player(const char *dir, const char *bundle)
{
    so_module *player;
    up_onload_fn onload;
    const char *error = link_player(dir, &player, &onload);
    if (error) return error;
    const struct up_config config = {
        .package_name = bundle,
        .files_dir = dir, .cache_dir = dir, .native_lib_dir = dir,
        .os_release = GUEST_RELEASE, .sdk_int = GUEST_API_LEVEL, .language = "zh", .country = "CN"
    };
    up_register_classes(&config);
    if (!ALooper_prepare(0) || !ALooper_forThread()) return "无法创建播放器主线程事件循环";
    fprintf(stderr, "链接成功，正在执行播放器初始化函数\n");
    so_run_init(player);
    fprintf(stderr, "正在注册 JNI 方法\n");
    jint result = onload(fj_vm(), NULL);
    fprintf(stderr, "JNI_OnLoad = 0x%x\n", result);
    if (result <= 0) return "播放器拒绝初始化 JNI";
    if (!fj_native("com/unity3d/player/UnityPlayer", "initJni", NULL)) return "播放器未注册 initJni";
    if (!fj_native("com/unity3d/player/UnityPlayerForActivityOrService", "nativeRender", NULL) &&
        !fj_native("com/unity3d/player/UnityPlayer", "nativeRender", NULL)) return "播放器未注册 nativeRender";
    return "通过 · ARM64 播放器已加载 · 已注册 initJni 和 nativeRender";
}

__attribute__((visibility("default"))) void CheckPlayer(NativeChildProcess_Args args)
{
    if (!args.entryParams || !args.fdList.head) return;
    int fd = args.fdList.head->fd;
    dup2(fd, STDERR_FILENO);
    dup2(fd, STDOUT_FILENO);
    setvbuf(stdout, NULL, _IONBF, 0);
    fprintf(stderr, "正在检查播放器线程接口\n");
    char *dir = strdup(args.entryParams);
    char *bundle = dir ? strchr(dir, '\n') : NULL;
    if (!bundle) { free(dir); return; }
    *bundle++ = 0;
    const char *result = load_player(dir, bundle);
    OH_LOG_Print(LOG_APP, LOG_INFO, 0, "UnityPlayer", "%{public}s", result);
    dprintf(fd, "END %s\n", result);
    free(dir);
    close(fd);
}
