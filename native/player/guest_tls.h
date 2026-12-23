#pragma once
#include <stddef.h>
#include <elf.h>
#include <stdint.h>

// Reserved with the module, not allocated from the host thread control block.
#define OH_TLS_RESERVE (1024u * 1024u)
int oh_player_thread_abi(uintptr_t bias, const Elf64_Phdr *ph, size_t count, uintptr_t area);
