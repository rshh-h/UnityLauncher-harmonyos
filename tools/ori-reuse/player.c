#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>

const char *probe_queries(const char *dir) {
    char folder[PATH_MAX], dll[PATH_MAX], metadata[PATH_MAX];
    snprintf(folder, sizeof(folder), "%s/Recompile", dir);
    snprintf(dll, sizeof(dll), "%s/GameAssembly.dll", folder);
    snprintf(metadata, sizeof(metadata), "%s/global-metadata.dat", folder);
    if (access(dll, R_OK))
        return NULL;
    void *lib = dlopen("liboriarm.so", RTLD_NOW | RTLD_LOCAL);
    int (*run)(const char *) = lib ? dlsym(lib, "ori_test") : NULL;
    if (!run)
        fprintf(stderr, "ORI dlopen failed %s\n", dlerror());
    int ok = run && run(folder);
    unlink(dll);
    unlink(metadata);
    fprintf(stderr, "ORI cleanup=%d\n", rmdir(folder));
    return ok ? "IL2CPP 独立调用通过，未运行游戏" : "IL2CPP 独立调用中止";
}
