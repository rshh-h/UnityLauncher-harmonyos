"""Summarize explicit stops in the two sets of generated functions."""
from collections import Counter
from pathlib import Path
import re

for folder, pattern in (('boot/assembly', 'code_*.c'), ('managed', 'chunk_*.c')):
    counts = Counter()
    affected = set()
    functions = set()
    for file in sorted(Path(folder).glob(pattern)):
        with file.open() as stream:
            for line in stream:
                if line.startswith('void F_') and ' {' in line:
                    function = line.split('(')[0].split()[1]
                    functions.add(function)
                if 'bad_insn(c,' not in line:
                    continue
                for op in re.findall(r'bad_insn\(c, [^,]*, "([^" ]+)', line):
                    counts[op] += 1
                    if op not in ('int3', 'ud2', 'hlt'):
                        affected.add(function)
    print(folder, 'functions', len(functions), 'stops', sum(counts.values()),
          'int3', counts['int3'], 'ud2', counts['ud2'], 'hlt', counts['hlt'],
          'other affected functions', len(affected))
