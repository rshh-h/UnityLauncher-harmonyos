// Only linked into the diagnostic HAP. Runs inside the launcher's CheckPlayer child.
#include "methods.h"
#include "libtcc.h"
#include "so_loader.h"
#include <CryptoArchitectureKit/crypto_digest.h>
#include <dlfcn.h>
#include <elf.h>
#include <memory>
#include <fstream>
#include <chrono>
#include <sys/stat.h>
#include <unistd.h>

namespace probe {
constexpr char input[] = "475827a37396bdfbc6678b8c430f02bcfb6fcae47162d570266911647a341a89";

static string sha256(void *ptr, size_t size) {
    Crypto_DataBlob in{static_cast<uint8_t *>(ptr), size}, out{};
    OH_CryptoDigest *ctx = nullptr;
    if (OH_CryptoDigest_Create("SHA256", &ctx))
        return {};
    string hex;
    if (!OH_CryptoDigest_Update(ctx, &in) && !OH_CryptoDigest_Final(ctx, &out)) {
        for (size_t i = 0; i < out.len; ++i) {
            char one[3];
            snprintf(one, sizeof one, "%02x", out.data[i]);
            hex += one;
        }
        OH_Crypto_FreeDataBlob(&out);
    }
    OH_DigestCrypto_Destroy(ctx);
    return hex;
}

static Bytes contents(const string &path) {
    std::unique_ptr<FILE, decltype(&fclose)> file(fopen(path.c_str(), "rb"), fclose);
    if (!file || fseek(file.get(), 0, SEEK_END))
        return {};
    long size = ftell(file.get());
    if (size <= 0 || size > 100 * 1024 * 1024)
        return {};
    rewind(file.get());
    Bytes bytes(size);
    if (fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size())
        return {};
    return bytes;
}

using Compiler = std::unique_ptr<TCCState, decltype(&tcc_delete)>;
static Compiler compile(const string &c, int output) {
    Compiler t(tcc_new(), tcc_delete);
    if (!t || tcc_set_options(t.get(), "-nostdinc -nostdlib") < 0 || tcc_set_output_type(t.get(), output) < 0 ||
        tcc_compile_string(t.get(), c.c_str()) < 0)
        t.reset();
    return t;
}

static bool control() {
    // Each run has a different constant. Check an ARM64 -> compiled -> ARM64 call.
    uint32_t salt = getpid();
    string c = "unsigned probe(unsigned x, unsigned (*cb)(unsigned)){return cb(x)+" + to_string(salt) + "u;}";
    Compiler t = compile(c, TCC_OUTPUT_MEMORY);
    if (!t || tcc_relocate(t.get()))
        return false;
    using Control = unsigned (*)(unsigned, unsigned (*)(unsigned));
    auto entry = reinterpret_cast<Control>(tcc_get_symbol(t.get(), "probe"));
    if (!entry)
        return false;
    auto result = entry(19, [](unsigned x) { return 2 * x + 4; });
    fprintf(stderr, "CONTROL pid=%u result=%u expected=%u\n", salt, result, 42 + salt);
    return result == 42 + salt;
}

template <typename Lookup>
static bool exercise(const char *mode, const std::vector<Query> &targets, Lookup lookup) {
    std::vector<uint64_t> results;
    std::vector<uint32_t> inputs(100 * 1024);
    uint32_t seed = 5845748;
    for (size_t i = 1024; i < 2048; ++i)
        inputs[i] = UINT32_MAX;
    for (size_t i = 2048; i < inputs.size(); ++i)
        inputs[i] = seed = 1664525u * seed + 1013904223u;
    for (const auto &q : targets) {
        void *fn = lookup(q.name.c_str());
        if (!fn) {
            fprintf(stderr, "MISSING %s %s\n", mode, q.name.c_str());
            return false;
        }
        for (int trial = 0; trial < 100; ++trial) {
            const uint8_t *p = reinterpret_cast<const uint8_t *>(inputs.data() + 1024 * trial);
            uint64_t value;
            if (q.width == 8)
                value = reinterpret_cast<unsigned long long (*)(const uint8_t *)>(fn)(p);
            else if (q.width == 4)
                value = reinterpret_cast<unsigned (*)(const uint8_t *)>(fn)(p);
            else
                value = reinterpret_cast<unsigned char (*)(const uint8_t *)>(fn)(p);
            if (q.address)
                value -= reinterpret_cast<uintptr_t>(p);
            results.push_back(value);
        }
    }
    auto digest = sha256(results.data(), results.size() * sizeof(uint64_t));
    fprintf(stderr, "RESULT %s %zu %s\n", mode, results.size(), digest.c_str());
    return !digest.empty();
}

static bool fileTest(const string &dir, string &c, const std::vector<Query> &targets, bool warm) {
    auto file = dir + "/libil2cpp.so";
    if (!warm) {
        Compiler t = compile(c, TCC_OUTPUT_DLL);
        if (!t || tcc_output_file(t.get(), file.c_str()))
            return false;
    }
    Bytes elf = contents(file);
    if (elf.size() < sizeof(Elf64_Ehdr))
        return false;
    Elf64_Ehdr h = read<Elf64_Ehdr>(elf.data());
    if (memcmp(h.e_ident, ELFMAG, SELFMAG) || h.e_machine != EM_AARCH64 || h.e_type != ET_DYN)
        return false;
    auto digest = sha256(elf.data(), elf.size());
    auto key = sha256(c.data(), c.size());
    if (digest.empty() || key.empty())
        return false;
    if (warm) {
        string expected, previous;
        std::ifstream receipt(dir + "/receipt");
        if (!(receipt >> expected >> previous) || key != expected || digest != previous)
            return false;
    }
    fprintf(stderr, "ELF arm64 bytes=%zu sha256=%s\n", elf.size(), digest.c_str());
    dlerror();
    void *system = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (system) {
        bool ok = exercise("dlopen", targets, [&](const char *name) { return dlsym(system, name); });
        fprintf(stderr, "SYSTEM lookup=%d\n", ok);
        dlclose(system);
    } else {
        fprintf(stderr, "SYSTEM dlopen: %s\n", dlerror());
    }
    // Test the launcher's normal ELF loader in the same child as libunity.
    auto module = so_load(file.c_str(), nullptr);
    if (!module) {
        fprintf(stderr, "PLAYER so_load: %s\n", so_error());
        return false;
    }
    if (so_unresolved_count(module)) {
        fprintf(stderr, "PLAYER unresolved=%d\n", (int)so_unresolved_count(module));
        return false;
    }
    so_run_init(module);
    auto handle = so_dlopen("libil2cpp.so", RTLD_NOW);
    if (!handle)
        return false;
    bool ok = exercise("player", targets, [&](const char *name) -> void * {
        auto p = so_sym(module, name);
        return p == so_dlsym(handle, name) ? p : nullptr;
    });
    for (auto name :
         {"il2cpp_init", "il2cpp_add_internal_call", "il2cpp_resolve_icall", "il2cpp_runtime_invoke"})
        fprintf(stderr, "BIND %s=%s\n", name, so_sym(module, name) ? "present" : "absent");
    if (ok && !warm) {
        std::ofstream receipt(dir + "/receipt");
        receipt << key << " " << digest << std::endl;
        if (!receipt)
            return false;
    }
    return ok;
}

static const char *run(const string &dir, bool warm, bool &keep) {
    fprintf(stderr, "MODE pid=%d mode=%s\n", getpid(), warm ? "reload" : "compile");
    if (!warm && !control())
        return "设备编译自检未通过";
    Bytes data = contents(dir + "/GameAssembly.dll");
    auto hash = sha256(data.data(), data.size());
    fprintf(stderr, "INPUT size=%zu sha256=%s\n", data.size(), hash.c_str());
    if (hash != input)
        return "实验样本不匹配";
    Image pe(data);
    csh cs;
    if (cs_open(CS_ARCH_X86, CS_MODE_64, &cs) != CS_ERR_OK)
        return "无法创建指令解码器";
    cs_option(cs, CS_OPT_DETAIL, CS_OPT_ON);
    std::vector<Query> queries;
    for (auto &it : pe.exports) {
        Query q = translate(cs, pe, it.first, it.second);
        if (q.width) {
            queries.push_back(q);
        }
    }
    auto exports = queries.size();
    Bytes meta = contents(dir + "/global-metadata.dat");
    auto metaHash = sha256(meta.data(), meta.size());
    fprintf(stderr, "METADATA bytes=%zu sha256=%s\n", meta.size(), metaHash.c_str());
    bool linked = metaHash == "c3704eeaab71f0199cfda92dd209799a168bf0f9229e8eb8becd0446d52b35be" &&
                  collect(meta, pe, cs, queries);
    cs_close(&cs);
    if (!linked)
        return "元数据与已核对样本不匹配";
    for (const auto &q : queries)
        fprintf(stderr, "GET %s %u %d\n", q.name.c_str(), q.width, q.address);
    string c = source(queries);
    fprintf(stderr, "GENERATE exports=%zu getters=%zu C-bytes=%zu\n", pe.exports.size(), exports, c.size());
    if (queries.empty())
        return "没有可测试的接口";
    if (!warm) {
        Compiler jit = compile(c, TCC_OUTPUT_MEMORY);
        if (!jit || tcc_relocate(jit.get()) ||
            !exercise("memory", queries, [&](const char *n) { return tcc_get_symbol(jit.get(), n); }))
            return "内存编译检查失败";
    }
    if (!fileTest(dir, c, queries, warm))
        return "动态库检查失败";
    keep = !warm;
    return "只读查询接口已执行，缺少 IL2CPP 初始化入口";
}
} // namespace probe

extern "C" const char *probe_queries(const char *dir) {
    using namespace probe;
    string work = string(dir) + "/Recompile";
    if (access((work + "/GameAssembly.dll").c_str(), R_OK))
        return nullptr;
    bool keep = false;
    auto start = std::chrono::steady_clock::now();
    const char *result = run(work, access((work + "/receipt").c_str(), R_OK) == 0, keep);
    fprintf(stderr, "PROBE elapsed_ms=%lld\n",
            (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                             start)
                .count());
    unlink((work + "/global-metadata.dat").c_str());
    unlink((work + "/GameAssembly.dll").c_str());
    if (keep)
        return result;
    unlink((work + "/libil2cpp.so").c_str());
    unlink((work + "/receipt").c_str());
    fprintf(stderr, "CLEAN rmdir=%d\n", rmdir(work.c_str()));
    return result;
}
