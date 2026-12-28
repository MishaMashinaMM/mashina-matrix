"""Check generated tables are DC-free, bounded, and respect mip harmonic caps."""
import math
import struct
import sys
from pathlib import Path
import zlib

for path in sys.argv[1:]:
    data = Path(path).read_bytes()
    magic, w, h, bits, levels, size, crc = struct.unpack("<4sBBBBII", data[:16])
    assert magic == b"MTR1" and bits == 7 and levels == 6
    assert size == len(data) - 16 and crc == zlib.crc32(data[16:], zlib.crc32(data[:12]))
    n = 1 << bits
    samples = struct.unpack(f"<{size//2}h", data[16:])
    sin = [[math.sin(math.tau*k*i/n) for i in range(n)] for k in range(n//2+1)]
    cos = [[math.cos(math.tau*k*i/n) for i in range(n)] for k in range(n//2+1)]
    for level, cap in enumerate((32,16,8,4,2,1)):
        for j in range(w*h):
            pos = (level*w*h+j)*n
            v = samples[pos:pos+n]
            assert max(abs(s) for s in v) <= 30000
            assert abs(sum(v)/n) <= 1
            for k in range(cap+1, n//2+1):
                a = sum(x*c for x,c in zip(v,cos[k]))/n
                b = sum(x*s for x,s in zip(v,sin[k]))/n
                assert math.hypot(a,b) <= 1, (path,level,j,k)
    print(f"{path}: all {w*h*levels} bandlimited tables PASS")
