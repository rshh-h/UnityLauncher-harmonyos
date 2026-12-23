#include <AbilityKit/native_child_process.h>
#include <hilog/log.h>
#include <cstdio>
#include <unistd.h>

extern "C" char *convert_game(const char *);
extern "C" void free_report(char *);

extern "C" __attribute__((visibility("default"))) void PrepareGame(NativeChildProcess_Args args)
{
    if (!args.entryParams || !args.fdList.head) return;
    int fd = args.fdList.head->fd;
    dup2(fd, STDERR_FILENO);
    dup2(fd, STDOUT_FILENO);
    char *result = convert_game(args.entryParams);
    OH_LOG_Print(LOG_APP, LOG_INFO, 0, "UnityAssets", "%{public}s", result);
    printf("END %s\n", result);
    fflush(stdout);
    free_report(result);
}
