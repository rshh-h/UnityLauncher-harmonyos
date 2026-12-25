        // Maintain the large free list in address order. A merged block retains
        // a single live list link. Old links and headers become payload bytes.
        size_t bytes = idx * 16;
        Block *previous = NULL;
        Block **slot = &large_free;
        while (*slot && G(*slot) < G(b)) {
            previous = *slot;
            slot = &((FreeLink *)(previous + 1))->next;
        }
        Block *next = *slot;
        int cleared = host_arena && host_clear_pages &&
                      host_clear_pages(G(b + 1) + sizeof(FreeLink), bytes - sizeof(FreeLink));
        if (next && G(b + 1) + bytes == G(next)) {
            FreeLink *right = (FreeLink *)(next + 1);
            bytes += sizeof(Block) + block_capacity(next->size);
            cleared &= right->cleared;
            next = right->next;
            memset(*slot, 0, sizeof(Block) + sizeof(FreeLink));
        }
        if (previous && G(previous + 1) + block_capacity(previous->size) == G(b)) {
            bytes += sizeof(Block) + block_capacity(previous->size);
            cleared &= ((FreeLink *)(previous + 1))->cleared;
            memset(b, 0, sizeof(Block) + sizeof(FreeLink));
            b = previous;
        } else {
            *slot = b;
        }
        b->size = bytes;
        FreeLink *link = (FreeLink *)(b + 1);
        link->next = next;
        link->cleared = cleared;
        return;
