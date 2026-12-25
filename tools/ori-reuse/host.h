#include <CryptoArchitectureKit/crypto_digest.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LOG(...) fprintf(stderr, "ORI " __VA_ARGS__)
#ifdef ORI_UNITY
static _Noreturn void stop_trial(void) {
    fflush(stderr);
    _exit(70);
}
#else
static jmp_buf stopped;
static _Noreturn void stop_trial(void) { longjmp(stopped, 1); }
#endif
static const char *stage;
static void stop_reason(const char *why) {
    LOG("stop stage=%s reason=%s\n", stage, why);
    stop_trial();
}
_Noreturn void boot_stop(unsigned code, const char *detail, uint64_t at, uint64_t extra) {
    LOG("halt stage=%s code=%u detail=%.100s at=%llx extra=%llx metadata=%u workers=%u runs=%u\n", stage, code,
        detail ? detail : "-", (unsigned long long)at, (unsigned long long)extra, metadata_views, worker_count,
        worker_runs);
    stop_trial();
}

static uint64_t now_ns(clockid_t source) {
    struct timespec time;
    clock_gettime(source, &time);
    return time.tv_sec * 1000000000ull + time.tv_nsec;
}
uint64_t host_ticks(void) { return now_ns(CLOCK_MONOTONIC); }
uint64_t thread_clock_100ns(void) { return now_ns(CLOCK_THREAD_CPUTIME_ID) / 100; }
void host_delay(uint64_t ns) {
    struct timespec t = {ns / 1000000000ull, ns % 1000000000ull};
    nanosleep(&t, NULL);
}
void calendar_time(uint16_t *out, int local) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    struct tm date;
    if (local)
        localtime_r(&t.tv_sec, &date);
    else
        gmtime_r(&t.tv_sec, &date);
    uint16_t fields[] = {date.tm_year + 1900, date.tm_mon + 1, date.tm_wday, date.tm_mday,
                         date.tm_hour,        date.tm_min,     date.tm_sec,  t.tv_nsec / 1000000};
    memcpy(out, fields, sizeof(fields));
}
int host_usage_100ns(uint64_t *user, uint64_t *system) {
    struct rusage u;
    if (getrusage(RUSAGE_SELF, &u))
        return 0;
    *user = u.ru_utime.tv_sec * 10000000ull + u.ru_utime.tv_usec * 10;
    *system = u.ru_stime.tv_sec * 10000000ull + u.ru_stime.tv_usec * 10;
    return 1;
}
void host_random(void *dest, size_t len) {
    FILE *stream = fopen("/dev/urandom", "rb");
    if (!stream || fread(dest, 1, len, stream) != len)
        stop_reason("random input unavailable");
    fclose(stream);
}
int host_pages(uintptr_t addr, size_t size, unsigned mode) {
    int prot = mode == 4 ? PROT_READ | PROT_WRITE : mode == 2 ? PROT_READ : PROT_NONE;
    return mprotect((void *)addr, size, prot);
}

static void *map_input(const char *root, const char *name, size_t len, uint64_t base, const char *expected) {
    char path[PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", root, name);
    int fd = open(path, O_RDONLY);
    struct stat info;
    if (fd < 0 || fstat(fd, &info) || info.st_size != len)
        stop_reason("input size");
    void *buf = mmap(PTR(base), len, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (buf == MAP_FAILED || (base && G(buf) != base))
        stop_reason("input mapping");
    Crypto_DataBlob in = {buf, len}, out = {0};
    OH_CryptoDigest *ctx = NULL;
    if (OH_CryptoDigest_Create("SHA256", &ctx) || OH_CryptoDigest_Update(ctx, &in) ||
        OH_CryptoDigest_Final(ctx, &out) || out.len != 32)
        stop_reason("digest");
    char hex[65];
    for (size_t i = 0; i < 32; i++)
        snprintf(hex + 2 * i, 3, "%02x", out.data[i]);
    OH_Crypto_FreeDataBlob(&out);
    OH_DigestCrypto_Destroy(ctx);
    if (strcmp(hex, expected))
        stop_reason("unexpected input");
    LOG("verified %s %zu\n", name, len);
    return buf;
}

static void map_sections(const GModule *m, uint8_t *file, size_t len) {
    // Identity-mapped PE bytes are data only. Never replace an existing mapping.
    void *data = mmap(PTR(m->base), m->size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    if (data != PTR(m->base))
        stop_reason("PE base unavailable");
    memcpy(data, file, 1024);
    for (int i = 0; i < m->nsections; i++) {
        const GSection *s = m->sections + i;
        size_t n = s->vsize < s->fsize ? s->vsize : s->fsize;
        if (s->fo + n > len || s->va < m->base || s->va + n > m->base + m->size)
            stop_reason("PE section");
        memcpy(PTR(s->va), file + s->fo, n);
    }
    munmap(file, len);
    LOG("table functions=%d imports=%d relocations=%d\n", m->nfuncs, m->nimports, m->nrelocs);
}

static void map_game(const char *dir) {
    const GModule *m = &gmod_gameassembly;
    uint8_t *file = map_input(dir, "GameAssembly.dll", ASSEMBLY_FILE_SIZE, 0,
                              "475827a37396bdfbc6678b8c430f02bcfb6fcae47162d570266911647a341a89");
    map_input(dir, "global-metadata.dat", METADATA_SIZE, METADATA_BASE,
              "c3704eeaab71f0199cfda92dd209799a168bf0f9229e8eb8becd0446d52b35be");
    map_sections(m, file, ASSEMBLY_FILE_SIZE);
}
