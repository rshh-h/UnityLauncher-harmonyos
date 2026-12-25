    // Preserve exact matches. Split a larger block only when the remainder
    // fits a header and at least one payload slot, then recycle it normally.
    if (n > 65536 && n <= heap_limit) {
        size_t wanted = block_capacity(n), best = SIZE_MAX;
        Block **selected = NULL;
        for (Block **slot = &large_free; *slot; slot = &((FreeLink *)(*slot + 1))->next) {
            size_t capacity = block_capacity((*slot)->size);
            if (capacity < wanted || capacity >= best) continue;
            if (capacity != wanted && capacity - wanted < sizeof(Block) + sizeof(FreeLink)) continue;
            selected = slot;
            best = capacity;
            if (best == wanted) break;
        }
        if (selected) {
            Block *b = *selected;
            FreeLink *link = (FreeLink *)(b + 1);
            *selected = link->next;
            size_t clear = link->cleared ? sizeof *link : n;
            if (best > wanted) {
                Block *tail = PTR(G(link) + wanted);
                tail->size = best - wanted - sizeof(Block);
                release_block(tail);
            }
            b->address = G(link);
            b->size = n;
            if (clear > prefix) memset((uint8_t *)link + prefix, 0, clear - prefix);
            return b->address;
        }
    }
