#include <AbilityKit/native_child_process.h>
#include <hilog/log.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

extern "C" char *convert_game(const char *);
extern "C" void free_report(char *);

extern "C" __attribute__((visibility("default"))) void PrepareGame(NativeChildProcess_Args args)
{
    if (!args.entryParams || !args.fdList.head) return;
    int fd = -1, control = -1;
    for (auto *item = args.fdList.head; item; item = item->next) {
        if (!strcmp(item->fdName, "report")) fd = item->fd;
        if (!strcmp(item->fdName, "control")) control = item->fd;
    }
    if (fd < 0 || control < 0) return;
    // Conversion runs in a disposable child. Stop only this job, without
    // signalling a numeric PID which could have been reused by another process.
    std::thread([control] {
        struct stat state {};
        while (!fstat(control, &state)) {
            if (state.st_size > 0) _exit(130);
            usleep(100000);
        }
    }).detach();
    dup2(fd, STDERR_FILENO);
    dup2(fd, STDOUT_FILENO);
    char *result = convert_game(args.entryParams);
    OH_LOG_Print(LOG_APP, LOG_INFO, 0, "UnityAssets", "%{public}s", result);
    printf("END %s\n", result);
    fflush(stdout);
    free_report(result);
}
