"""Compile just the allocator used for Win64 scene data. No game required."""
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from heap import reuse_large_blocks

here = Path(__file__).resolve().parent
loader = (here.parents[2] / 'reference-projects/ori-android-poco/android/boot.c').read_text()
start = loader.index('typedef struct { uint64_t address,size; } Block;')
allocator = loader[start:loader.index('K(HeapAlloc)', start)]
tests = (here / 'test-heap.c').read_text()
with TemporaryDirectory() as folder:
    source = Path(folder) / 'allocator.c'
    program = source.with_suffix('')
    for variant in (allocator, reuse_large_blocks(allocator)):
        source.write_text(tests.replace('#include "allocator.inc"', variant))
        subprocess.run(['clang', '-Wno-pointer-bool-conversion', '-O2', '-fsanitize=address,undefined',
                        source, '-o', program], check=True)
        values = subprocess.check_output([program], text=True).splitlines()
        for line in values:
            high, end, reused = map(int, line.split())
            print('high_water', high, 'after_120_pairs', end, 'reused', reused)
            if variant == allocator:
                assert not reused and end > high
            else:
                assert reused and end == high
