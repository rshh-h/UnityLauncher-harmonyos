"""Compare names only. The presence of an ASCII string does not prove ABI compatibility."""
from pathlib import Path
import re
import sys

def names(path):
    image = Path(path).read_bytes()
    names = re.findall(rb'(?:^|\x00)(UnityEngine\.[\w+/.]+::[\w.]+)(?=\(|\x00)', image)
    return set(names)

dll = names(sys.argv[1])
unity = names(sys.argv[2])
missing = sorted(dll - unity)
print('GameAssembly', len(dll), 'Unity', len(unity), 'common', len(dll & unity), 'unmatched', len(missing))
print('Sample unmatched', ', '.join(n.decode() for n in missing[:8]))
print('Time.get_frameCount in both', b'UnityEngine.Time::get_frameCount' in dll & unity)
