#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The player IPC receiver owns the descriptor. Only the mapping lives in the client.
int steam_native_connect(uint32_t app_id, int fd);
void steam_native_end(void);

#ifdef __cplusplus
}
#endif
