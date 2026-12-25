#define _GNU_SOURCE
#define LOAD_UNITY
#define PC_HEAP_BYTES (8ull << 30)
#include "../../native/player/pc_module.h"
#include <stdint.h>
static int pc_memory(uint64_t *total, uint64_t *available);
#include "runtime-win.inc"
#include "host.h"
#include "memory.inc"

static unsigned memory_queries, unload_calls;

// Track actual guest queries and resource collection calls independently.
// The guest can only spend the address space available in its own arena.
static int pc_memory(uint64_t *total, uint64_t *available) {
    long size = sysconf(_SC_PAGESIZE), all = sysconf(_SC_PHYS_PAGES), free_pages = sysconf(_SC_AVPHYS_PAGES);
    if (size <= 0 || all <= 0 || free_pages < 0) return 0;
    *total = (uint64_t)size * all;
    if (*total > heap_limit) *total = heap_limit;
    *available = (uint64_t)size * free_pages;
    // AVPHYS_PAGES counts free pages only on this kernel. Include reclaimable
    // cache when the system exposes its MemAvailable estimate to the app.
    FILE *info = fopen("/proc/meminfo", "r");
    int estimated = 0;
    if (info) {
        char line[128];
        unsigned long long kb;
        while (fgets(line, sizeof line, info)) {
            if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1) {
                *available = kb * 1024;
                estimated = 1;
                break;
            }
        }
        fclose(info);
    }
    if (*available > heap_limit - state.used) *available = heap_limit - state.used;
    if (*available > *total) *available = *total;
    if (!memory_queries++)
        LOG("memory budget=%llu available=%llu source=%s\n", (unsigned long long)*total,
            (unsigned long long)*available, estimated ? "MemAvailable" : "free_pages");
    return 1;
}

extern void __real_F_160822790(CPU *c);
void __wrap_F_160822790(CPU *c) {
    ++unload_calls;
    __real_F_160822790(c);
}

static void map_shared(const char *dir, unsigned i) {
    static const struct {
        const char *name;
        unsigned offset, size;
        const char *digest;
    } parts[] = {
#include "parts.inc"
    };
    const size_t count = sizeof parts / sizeof *parts;
    size_t size = parts[count - 1].offset + parts[count - 1].size;
    uint8_t *buf = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buf == MAP_FAILED) stop_reason("shared memory");
    for (size_t n = 0; n < count; n++) {
        const typeof(*parts) *p = parts + n;
        void *data = map_input(dir, p->name, p->size, 0, p->digest);
        memcpy(buf + p->offset, data, p->size);
        munmap(data, p->size);
    }
    if (mprotect(buf, size, PROT_READ)) stop_reason("shared pages");
    scene_inputs[i] = buf;
    scene_sizes[i] = size;
}

static void map_scene(const char *dir, unsigned i, const char *name, const char *digest) {
    char path[PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    struct stat info;
    if (stat(path, &info) || info.st_size <= 0 || info.st_size > UINT32_MAX) stop_reason(name);
    scene_inputs[i] = map_input(dir, name, info.st_size, 0, digest);
    scene_sizes[i] = info.st_size;
}

void engine_categories(const uint8_t *text, unsigned n) {
    fwrite(text, 1, n, stderr);
}

static void show_workers(void) {
    LOG("switches=%u current=%u focus=%llx guest=%llx\n", worker_switches, active_worker,
        (unsigned long long)focus, (unsigned long long)guest_window);
    for (unsigned i = 0; i <= worker_count; ++i) {
        const Worker *w = workers + i;
        if (w->finished) continue;
        const CPU *c = i ? &w->cpu : &state.cpu;
        LOG("worker %u %.50s fn=%llx wait=%llx wake=%d cond=%d cs=%d\n", i, w->name,
            (unsigned long long)c->fn, (unsigned long long)w->wait, !!w->wake, !!w->condition, !!w->blocked_cs);
        if (c->rsp < c->stack_lo || c->rsp >= c->stack_hi) continue;
        unsigned printed = 0;
        for (uint64_t p = c->rsp; p + 8 <= c->stack_hi && printed < 10; p += 8) {
            uint64_t v = rd64(p);
            if (v >= 0x160000000 && v < 0x165200000) {
                fprintf(stderr, " %llx", (unsigned long long)v);
                printed++;
            }
        }
        fprintf(stderr, "\n");
    }
}


extern _Atomic uint64_t ori_bc7_blocks;
static OHNativeWindow *surface;
static const atomic_bool *closing;
static pc_poll_fn poll_input;

static void send_input(int pointer, int action, int code, int x, int y) {
    unsigned ms = host_ticks() / 1000000;
    if (pointer) {
        if (!action && code == 1) push_pointer(x, y, 0, ms);
        else if (action == 2) push_pointer(x, y, 1, ms);
        else if (action == 1) push_pointer(x, y, 2, ms);
        return;
    }
    static const unsigned char keys[] = {
        [19] = 38, [20] = 40, [21] = 37, [22] = 39,
        [59] = 16, [60] = 16, [61] = 9, [62] = 32, [66] = 13,
        [111] = 27, [113] = 17, [114] = 17
    };
    unsigned vk = 0;
    if (code >= 29 && code <= 54) vk = 'A' + code - 29;
    else if ((unsigned)code < sizeof keys) vk = keys[code];
    if (vk) push_key(vk, action == 0, ms);
}

void *guest_surface(unsigned width, unsigned height) {
    LOG("DX surface %ux%u\n", width, height);
    return surface;
}

void scene_consumed(unsigned i, const unsigned char *data, unsigned length) {
    if (!scene_read[i] && scene_paths[i] && strstr(scene_paths[i], "\\level"))
        LOG("level input %s bytes=%u frame=%u\n", strrchr(scene_paths[i], 92) + 1, length, graphics_presents);
}

static void heap_stats(void) {
    size_t idle = 0;
    for (Block *b = large_free; b; b = ((FreeLink *)(b + 1))->next) idle += block_capacity(b->size);
    LOG("memory queries=%u unloads=%u\n", memory_queries, unload_calls);
    LOG("heap reserved=%zu used=%zu free_large=%zu\n", (size_t)heap_limit, (size_t)state.used, idle);
}

void inspect_frame(unsigned frame) {
    poll_input(DISP_W, DISP_H, send_input);
    static unsigned previous_keys;
    if (keys_consumed != previous_keys) {
        previous_keys = keys_consumed;
        LOG("consumed keyboard events=%u\n", keys_consumed);
    }
    if (frame == 1 || !(frame % 60)) {
        heap_stats();
        LOG("time_ms=%llu BC7 blocks=%llu\n", (unsigned long long)((host_ticks() - state.host.ticks) / 1000000),
            (unsigned long long)atomic_load(&ori_bc7_blocks));
        LOG("DX present=%u draws=%u shaders=%u scene=%u\n", frame, graphics_draws, graphics_shaders, scene_total_read);
    }
    if (atomic_load(closing)) boot_stop(EXIT_EARLY, "close", 0, frame);
}

__attribute__((visibility("default")))
const char *pc_start_v1(const char *dir, OHNativeWindow *window, const atomic_bool *close_request, pc_poll_fn poll) {
    poll_input = poll;
    setenv("DXVK_STATE_CACHE_PATH", dir, 1);
    surface = window;
    closing = close_request;
    allow_guest_dx = 1;
    if (setjmp(stopped)) {
        heap_stats();
#ifdef AK_SHA
        LOG("Wwise index read=%u\n", engine_read[ENGINE_COUNT - 1]);
        LOG("Wwise export lookups=%u\n", ak_lookups);
#endif
        show_workers();
        LOG("Windows init=%u/%u UnityMain=%u assembly=%u runtime=%u/%u icall=%u settings=%u\n",
            init_finished, init_started, unity_entered, assembly_attached, runtime_returned, runtime_started,
            internal_returns, settings_bytes);
        LOG("DX calls=%u level=%x shaders=%u failed=%u presents=%u draws=%u scene=%u reads=%u/%u queries=%llx\n",
            graphics_calls, graphics_level, graphics_shaders, graphics_failed, graphics_presents, graphics_draws,
            scene_total_read, scene_read[0], scene_read[1], (unsigned long long)scene_queries[0]);
        return graphics_presents ? "实验进程已结束，请核对画面和日志" : "重编译实验中止，尚未提交首帧";
    }
    stage = "map";
    map_game(dir);
#include "inputs.inc"
    settings_input = map_input(dir, "globalgamemanagers", SETTINGS_SIZE, 0, SETTINGS_SHA);
    map_sections(&gmod_unityplayer, map_input(dir, "UnityPlayer.dll", UNITY_FILE_SIZE, 0, UNITY_SHA), UNITY_FILE_SIZE);
#ifdef AK_SHA
    long cores = sysconf(_SC_NPROCESSORS_ONLN);
    if (cores <= 0 || cores > 31) stop_reason("unsupported processor group");
    GUEST_CPUS = (unsigned)cores;
    LOG("guest CPUs=%u\n", GUEST_CPUS);
    map_sections(&gmod_aksoundengine, map_input(dir, "AkSoundEngine.dll", AK_SIZE, 0, AK_SHA), AK_SIZE);
#endif
    uint8_t *raw = map_input(dir, "oriwotw.exe", IMAGE_BYTES, 0, IMAGE_SHA);
    if (mmap(PTR(gimage_base), gimage_size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0) != PTR(gimage_base))
        stop_reason("exe base unavailable");
    stage = "WinMain";
    Platform platform = {now_ns(CLOCK_REALTIME) / 100 + 116444736000000000ull, host_ticks(), getpid(), getpid()};
    boot_start(raw, IMAGE_BYTES, &platform);
}

#ifdef AK_SHA
// Release only a complete guest VirtualAlloc reservation (MEM_RELEASE).
// Reclaim its pages while keeping the address range owned by our guest pool.
K(VirtualFree) {
    size_t offset = A0 - G(pages);
    Allocation *a = allocation_at(offset);
    if (A2 != 0x8000) boot_stop(BAD_STATE, "VirtualFree mode", c->fn, A2);
    if (!a || offset != a->first || A1 != 0) {
        state.last_error = a ? 87 : 487;
        RET(0);
        return;
    }
    size_t size = a->end - offset;
    if (madvise(pages + offset, size, MADV_DONTNEED) || host_pages(A0, size, 1))
        boot_stop(BAD_STATE, "VirtualFree pages", c->fn, size);
    memset(modes + offset / 4096, 0, size / 4096);
    size_t tail = (a->end + 65535) & ~65535ull;
    *a = allocations[--allocation_count];
    if (tail == next_page) {
        next_page = 0;
        for (unsigned i = 0; i < allocation_count; ++i)
            if (allocations[i].end > next_page)
                next_page = (allocations[i].end + 65535) & ~65535ull;
    }
    RET(1);
}

K(WaitForMultipleObjectsEx) {
    unsigned count = A0, worker = active_worker;
    if (!A1 || !count || count > 64 || A2 || (uint32_t)A3 != UINT32_MAX)
        boot_stop(BAD_STATE, "unsupported multiple wait", c->fn, count);
    // Only the plugin uses this import. No guest APC producer is registered.
    for (unsigned i = 0; i < count; ++i) {
        uint64_t h = rd64(A1 + i * 8);
        if (thread_index(h) < 0 && (h - 1 >= EVENT_LIMIT || !events[h - 1].live)) {
            state.last_error = 6;
            RET(UINT32_MAX);
            return;
        }
    }
    wait_sets[worker].count = count;
    wait_sets[worker].handles = A1;
    int index;
    while ((index = first_ready(worker)) < 0) {
        if (!schedule(c)) boot_stop(BAD_STATE, "multiple wait stalled", c->fn, count);
    }
    wait_sets[worker].count = 0;
    CPU wait = *c;
    wait.rcx = rd64(A1 + index * 8);
    wait.rdx = 0;
    wait_one(&wait);
    RET(wait.rax ? wait.rax : (unsigned)index);
}
#endif
