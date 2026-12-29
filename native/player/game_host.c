#include <native_window/external_window.h>
#include "refresh.h"
#include "pc_module.h"
#include <qos/qos.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "so_loader.h"
#include "android_shims.h"
#include "egl_glue.h"
#include "unityplayer.h"
#include "mono64.h"
#include "framerate.h"
#include "session_ipc.h"
#include "../host/unity_host_plugin.h"
#include "guest_api.h"
#include "game_display.h"
#include "performance.h"

const char *link_player(const char *dir, so_module **module, up_onload_fn *onload);
void game_input_poll(void);
int game_audio_active(void);

static int load(void *user, const char *name)
{
    char library[PATH_MAX];
    if (name[0] != '/') {
        snprintf(library, sizeof library, "lib%s.so", name);
        name = library;
    }
    int known = so_find(name) != NULL;
    void *h = so_dlopen(name, 0);
    fprintf(stderr, "loadLibrary %s: %s\n", name, h ? "OK" : so_dlerror());
    if (h && !known) {
        up_onload_fn onload = (up_onload_fn)so_dlsym(h, "JNI_OnLoad");
        if (onload && onload(fj_vm(), NULL) <= 0) return 0;
    }
    return h != NULL;
}

static atomic_int frames;
int game_presented(void) { return atomic_load(&frames) > 0; }

// A swap can block in the compositor. Count wall time and the submitting
// thread's CPU clock separately. Neither measures GPU time or screen FPS.
static _Thread_local struct {
    int64_t start, end, cpu, swap_ns, period_ns, cpu_ns;
    int count;
} timing;

static int64_t ticks(clockid_t clock)
{
    struct timespec t;
    if (clock_gettime(clock, &t)) return 0;
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static void before_swap(void *unused)
{
    timing.start = ticks(CLOCK_MONOTONIC);
}

static void record_swap(int ok)
{
    int64_t end = ticks(CLOCK_MONOTONIC);
    int64_t cpu = ticks(CLOCK_THREAD_CPUTIME_ID);
    perf_swap(ok, timing.start, end, cpu);
    if (ok && timing.end && timing.start >= timing.end && end >= timing.start &&
        timing.cpu && cpu >= timing.cpu) {
        timing.period_ns += end - timing.end;
        timing.swap_ns += end - timing.start;
        timing.cpu_ns += cpu - timing.cpu;
        if (++timing.count == 300) {
            double ms = 1e-6 / timing.count;
            fprintf(stderr, "[render] tid=%d frames=%d end_ms=%lld before_ms=%.3f swap_ms=%.3f cpu_ms=%.3f\n",
                    gettid(), timing.count, (long long)(end / 1000000), (timing.period_ns - timing.swap_ns) * ms,
                    timing.swap_ns * ms, timing.cpu_ns * ms);
            timing.period_ns = timing.swap_ns = timing.cpu_ns = timing.count = 0;
        }
    }
    timing.end = ok ? end : 0;
    timing.cpu = cpu;
}

// EGL leaves window depth undefined after a swap. Some players composite
// offscreen color, clear only stencil, then depth-test their overlay. Give
// the next frame a far plane without touching the player's offscreen depth.
static void reset_window_depth(void)
{
    GLint fb;
    GLboolean write;
    const GLfloat far_depth = 1.0f;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &write);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (fb) glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    if (!write) glDepthMask(GL_TRUE);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    glClearBufferfv(GL_DEPTH, 0, &far_depth);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (!write) glDepthMask(GL_FALSE);
    if (fb) glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb);
}

static void swapped(void *unused, int ok)
{
    record_swap(ok);
    if (!ok) { fprintf(stderr, "eglSwapBuffers failed\n"); return; }
    reset_window_depth();
    int n = atomic_fetch_add(&frames, 1) + 1;
    if (n == 1) {
        // The first successful swap identifies the actual rendering thread.
        QoS_Level before = QOS_DEFAULT, after = QOS_DEFAULT;
        int had_qos = !OH_QoS_GetThreadQoS(&before);
        int rc = OH_QoS_SetThreadQoS(QOS_USER_INTERACTIVE);
        int got_qos = !OH_QoS_GetThreadQoS(&after);
        fprintf(stderr, "[render] QoS tid=%d previous=%d requested=%d rc=%d current=%d\n",
                gettid(), had_qos ? (int)before : -1, (int)QOS_USER_INTERACTIVE, rc, got_qos ? (int)after : -1);
        fprintf(stderr, "GPU %s / %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        if (ext) fprintf(stderr, "GLES buffer_storage=%d framebuffer_fetch=%d timer_query=%d\n",
                         !!strstr(ext, "GL_EXT_buffer_storage"), !!strstr(ext, "GL_EXT_shader_framebuffer_fetch"),
                         !!strstr(ext, "GL_EXT_disjoint_timer_query"));
    }
    if (n == 1 || n == 10 || n % 300 == 0) fprintf(stderr, "eglSwapBuffers OK %d\n", n);
}

// Each child hosts one Unity client surface. The handle is opaque to managed
// code and the client rectangle uses the same pixels as rendering and input.
static OHNativeWindow *game_window;
struct client_rect { int32_t left, top, right, bottom; };

static OHNativeWindow *get_active_window(void)
{
    fprintf(stderr, "GetActiveWindow: Unity client surface\n");
    return game_window;
}

static int32_t get_client_rect(OHNativeWindow *handle, struct client_rect *out)
{
    if (!handle || handle != game_window || !out) return 0;
    int height, width;
    if (OH_NativeWindow_NativeWindowHandleOpt(handle, GET_BUFFER_GEOMETRY, &height, &width)) return 0;
    *out = (struct client_rect){0, 0, width, height};
    return 1;
}

// A child renders to a surface. The launcher owns its title bar and there
// is no Win32 top-level window that can be found or renamed by a plugin.
static void *find_window(const void *class_name, const void *title)
{
    return NULL;
}

static int32_t set_window_text(void *handle, const void *title)
{
    return 0;
}

extern const so_shim texture_shims[];
extern const so_shim plugstub_discord_rpc[];

static const so_shim user_window[] = {
    {"FindWindow", (void *)find_window},
    {"FindWindowA", (void *)find_window},
    {"FindWindowW", (void *)find_window},
    {"SetWindowText", (void *)set_window_text},
    {"SetWindowTextA", (void *)set_window_text},
    {"SetWindowTextW", (void *)set_window_text},
    {"GetActiveWindow", (void *)get_active_window},
    {"GetClientRect", (void *)get_client_rect},
    {NULL, NULL}
};

static void bind_library(const char *name, const void *table)
{
    so_register_fake_lib(name, table);
}

// Resolve only a signed application library. No path from the selected game
// is used for native code. Each session owns its module until the child exits.
static const char *run_pc(const char *id, const char *root, OHNativeWindow *window, atomic_bool *close_request) {
    if (strlen(id) != 64 || strspn(id, "0123456789abcdef") != 64) return "构建标识无效";
    char name[96];
    snprintf(name, sizeof name, "libpc_%s.so", id);
    void *module = dlopen(name, RTLD_NOW | RTLD_LOCAL);
    if (!module) {
        fprintf(stderr, "PC module: %s\n", dlerror());
        return "无法加载匹配的 ARM64 模块，请检查安装包";
    }
    pc_start_fn start = (pc_start_fn)dlsym(module, "pc_start_v1");
    if (!start) return "重编译模块缺少启动入口";
    return start(root, window, close_request, pc_input_poll);
}

const char *run_game(char *settings, OHNativeWindow *window, atomic_bool *close_request,
                     int plugin_channel)
{
    char *context;
    char *dir = strtok_r(settings, "\n", &context);
    char *root = strtok_r(NULL, "\n", &context);
    char *version = strtok_r(NULL, "\n", &context);
    char *bid = strtok_r(NULL, "\n", &context);
    char *layout = strtok_r(NULL, "\n", &context);
    char *mode = strtok_r(NULL, "\n", &context);
    char *bundle = strtok_r(NULL, "\n", &context);
    char *save = strtok_r(NULL, "\n", &context);
    if (!bundle || !save || *save != '/') return "宿主参数缺失";
    char *surface_w = strtok_r(NULL, "\n", &context);
    char *surface_h = strtok_r(NULL, "\n", &context);
    char *screen = strtok_r(NULL, "\n", &context);
    if (!dir || !root || !version || !bid || !layout || !surface_w || !surface_h) return "启动参数缺失";
    int pc = mode && !strcmp(mode, "recompiled");
    if (!mode || (!pc && strcmp(mode, "native")))
        return "原生启动模式无效";
    int loose = !strcmp(layout, "desktop");
    if (pc ? strcmp(layout, "pc") : (!loose && strcmp(layout, "archives"))) return "资源布局无效";
    char log[PATH_MAX], apk[PATH_MAX], pack[PATH_MAX], data[PATH_MAX], files[PATH_MAX];
    char managed[PATH_MAX], lib[PATH_MAX], meta[128];
    snprintf(log, sizeof log, "%s/game.log", dir);
    int fd = open(log, O_CREAT | O_TRUNC | O_WRONLY, 0600);
    if (fd == -1) return "无法写入运行日志";
    dup2(fd, STDERR_FILENO);
    dup2(fd, STDOUT_FILENO);
    close(fd);
    setvbuf(stdout, NULL, _IONBF, 0);
    fprintf(stderr, "Unity %s, child %d\n", version, getpid());
    char *full = strtok_r(NULL, "\n", &context);
    char *fit = strtok_r(NULL, "\n", &context);
    char *modes = strtok_r(NULL, "\n", &context);
    if (!screen || !full || !fit || !modes) return "缺少显示参数";
    game_display.fit = atoi(fit);
    // IPC can still report 0x0 until the launch geometry has been applied.
    int width = atoi(surface_w), height = atoi(surface_h);
    int err = OH_NativeWindow_NativeWindowHandleOpt(window, SET_BUFFER_GEOMETRY, width, height);
    if (!err) err = OH_NativeWindow_NativeWindowSetScalingModeV2(window,
        game_display.fit ? OH_SCALING_MODE_SCALE_FIT_V2 : OH_SCALING_MODE_SCALE_TO_WINDOW_V2);
    if (err) {
        fprintf(stderr, "OHNativeWindow setup rc=%d\n", err);
        return "无法设置游戏窗口大小";
    }
    if (pc) {
        // The build's Player directory survives exit. Only Player/PC is scratch.
        if (setenv("DXVK_STATE_CACHE_PATH", dir, 1)) return "无法设置图形缓存目录";
        return run_pc(bid, root, window, close_request);
    }
    snprintf(apk, sizeof apk, "%s/Package/Game.apk", root);
    snprintf(pack, sizeof pack, "%s/Package", root);
    snprintf(managed, sizeof managed, "%s/Package/%sManaged", root, loose ? "Game_Data/" : "");
    fprintf(stderr, "Asset layout: %s\n", layout);
    if (snprintf(files, sizeof files, "%s/files", save) >= (int)sizeof files) return "存档路径过长";
    snprintf(data, sizeof data, "%s", save);
    snprintf(meta, sizeof meta, "unity.build-id=%s", bid);
    const char *metadata[] = {meta, NULL};
    mkdir(data, 0700);
    mkdir(files, 0700);
    if (access(apk, R_OK) || access(files, W_OK)) return "找不到资源或存档目录";

    Dl_info info;
    if (!dladdr((void *)run_game, &info) || !info.dli_fname) return "应用库路径未知";
    snprintf(lib, sizeof lib, "%s", info.dli_fname);
    char *end = strrchr(lib, '/');
    if (!end) return "未取得应用库绝对路径";
    *end = 0;
    game_window = window;
    struct client_rect client;
    if (!get_client_rect(window, &client) || client.right <= 0 || client.bottom <= 0)
        return "无法取得游戏窗口大小";
    width = client.right;
    height = client.bottom;
    fprintf(stderr, "OHNativeWindow %dx%d rc=0 lib=%s\n", width, height, lib);
    char size[48];
    snprintf(size, sizeof size, "%dx%d", width, height);
    setenv("ANDROID_WINDOW_SIZE", size, 1);
    // On OHOS the GLESv2 library cannot operate on the player's ES 3 context.
    setenv("UM_LIBGLES", "libGLESv3.so", 1);
    setenv("UA_MONO64_MANAGED", managed, 1);
    if (loose) {
        char desktop[PATH_MAX];
        snprintf(desktop, sizeof desktop, "%s/Package/Game_Data", root);
        if (access(desktop, R_OK)) return "缺少桌面游戏数据";
        setenv("OH_GAME_DATA", desktop, 1);
        // Imported 2017 desktop scripts use Windows SpecialFolder paths.
        if (!strncmp(version, "2017.", 5)) {
            setenv("OH_LEGACY_WINDOWS", "1", 1);
            setenv("HOME", data, 1);
            setenv("XDG_CONFIG_HOME", files, 1);
            setenv("XDG_DATA_HOME", files, 1);
            setenv("MONO_IOMAP", "drive", 1);
        }
    }
    // The bridge looks for System.Native and MonoPosixHelper beside this file.
    char runtime[PATH_MAX];
    snprintf(runtime, sizeof runtime, "%s/libmonoboehm-2.0.so", lib);
    setenv("UA_MONO64_RUNTIME", runtime, 1);
    setenv("UA_UNITY_VERSION", version, 1);
    void *mono = dlopen(runtime, RTLD_NOW | RTLD_GLOBAL);
    if (!mono) return dlerror();
    perf_observe_gc(mono);
    if (mono64_init(lib, "mono", version, 0) < 0) return "无法启动 Mono 桥";
    // Discord RPC is optional on desktop. Without its client, no presence
    // updates or callbacks are delivered.
    so_register_fake_lib("discord-rpc", plugstub_discord_rpc);
    so_register_fake_lib("libdiscord-rpc.so", plugstub_discord_rpc);
    android_window_set_native(window);
    android_window_set_size(width, height);
    so_register_fake_lib("user32.dll", user_window);
    if (plugin_channel != NO_HOST_PLUGIN) {
        // Resolve from the signed HAP beside this library, never from the game.
        char plugin[PATH_MAX];
        const char *provider = plugin_channel == -1 ? "libunity_host_plugin.so" : "libunity_platform_plugin.so";
        if (snprintf(plugin, sizeof plugin, "%s/%s", lib, provider) >= (int)sizeof plugin)
            return "宿主插件路径过长";
        void *module = dlopen(plugin, RTLD_NOW | RTLD_LOCAL);
        if (!module) return "无法加载宿主插件";
        UnityHostPluginV1 init = (UnityHostPluginV1)dlsym(module, "unity_host_plugin_v1");
        if (!init || init(bind_library, plugin_channel)) return "宿主插件初始化失败";
    }
    so_add_shims(texture_shims);
    egl_glue_set_swap_hook(before_swap, NULL);
    egl_glue_set_swap_done_hook(swapped, NULL);
    android_set_asset_apk(apk);
    // The imported player data uses desktop vSyncCount and targetFrameRate.
    // Keep Unity's display info and PortMaster's pacing on the same clock.
    int hz = refresh_start(atoi(screen));
    struct pixels initial = {width, height};
    atomic_store(&game_display.size, initial);
    atomic_store(&game_display.mode, atoi(full) ? 1 : 3);
    // mono64_init loads the bridge RTLD_GLOBAL for this child only.
    configure_screen_fn configure = (configure_screen_fn)dlsym(RTLD_DEFAULT, "oh_configure_screen");
    if (!configure) return "无法初始化 Unity 显示接口";
    configure(&game_display, modes, hz, !strncmp(version, "2017.", 5));
    android_vsync_set_refresh_rate(hz);
    framerate_init("desktop", hz);
    so_set_dlsym_hook(framerate_dlsym_hook);
    so_module *unity = NULL;
    up_onload_fn onload = NULL;
    const char *error = link_player(dir, &unity, &onload);
    if (error) return error;
    fprintf(stderr, "libunity base=%p\n", (void *)so_base(unity));
    const struct up_config cfg = {
        .package_name = bundle, .apk_path = apk, .native_lib_dir = lib,
        .data_dir = data, .files_dir = files, .external_files_dir = files,
        .cache_dir = dir, .external_cache_dir = dir, .external_storage = data, .obb_dir = pack,
        .version_code = 1, .meta_data = metadata, .sdk_int = GUEST_API_LEVEL, .os_release = GUEST_RELEASE,
        .width = width, .height = height, .refresh_rate = hz, .density_dpi = 160,
        .language = "zh", .country = "CN", .cpu_count = (int)sysconf(_SC_NPROCESSORS_ONLN),
        .total_mem = (int64_t)sysconf(_SC_PHYS_PAGES) * sysconf(_SC_PAGESIZE),
        .audio_sample_rate = 48000, .audio_frames_per_buffer = 512,
        .on_load_library = load, .on_frame = refresh_frame,
        .libunity_onload = onload, .native_window = android_window_get()
    };
    if (!ALooper_prepare(0)) return "创建 UI 事件循环失败";
    so_run_init(unity);
    const struct up_input_device keyboard = {
        .id = 2, .name = "Hardware Keyboard", .descriptor = "oh-keyboard", .sources = UP_SOURCE_KEYBOARD
    };
    const struct up_input_device mouse = {
        .id = 3, .name = "Mouse", .descriptor = "oh-mouse", .sources = UP_SOURCE_MOUSE
    };
    up_add_input_device(&keyboard);
    up_add_input_device(&mouse);
    fprintf(stderr, "Starting UnityMain\n");
    if (up_start(&cfg) != 0) return "Unity 初始化失败";
    fprintf(stderr, "UnityMain started\n");
    int audio_seen = 0;
    while (!atomic_load(close_request) && up_running()) {
        if (!audio_seen && game_audio_active()) {
            audio_seen = 1;
            fprintf(stderr, "OHAudio received non-silent PCM\n");
        }
        refresh_poll(ticks(CLOCK_MONOTONIC) / 1000000, atomic_load(&frames));
        game_input_poll();
        up_poll();
        usleep(4000);
    }
    // The OHOS port of up_quit joins UnityMain before it returns.
    refresh_stop();
    up_quit();
    game_window = NULL;
    return atomic_load(&frames) ? "已结束 Unity 会话" : "播放器在提交画面前结束";
}
