"""Adapt the pinned loader's large-block reuse policy for PC scene loads."""
from pathlib import Path

def reuse_large_blocks(runtime):
    start = runtime.index('        FreeLink *link=(FreeLink *)(b+1);', runtime.index('static void release_block('))
    end = runtime.index('    }\n    b->size=G(free_bins[idx]);', start)
    runtime = runtime[:start] + Path(__file__).with_name('heap-merge.inc').read_text() + runtime[end:]
    start = runtime.index('    if(n>65536 && n<=heap_limit){')
    end = runtime.index('    size_t left=heap_limit-state.used;', start)
    return runtime[:start] + Path(__file__).with_name('heap-fit.inc').read_text() + runtime[end:]
