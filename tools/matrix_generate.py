#!/usr/bin/env python3
"""MASHINA MATRIX MTR1 generator (GPL-3.0-only).

Original periodic oscillator sources; no recordings, sample libraries or
external dependencies. Generate 6 bandlimited versions of every frame.
"""
import argparse
import math
from pathlib import Path
import struct
import zlib

N = 128
CAPS = (32, 16, 8, 4, 2, 1)
KINDS = ("additive", "fm", "formant")
TAU = math.tau

def spectrum(kind, x, y):
    if kind == "fm":
        # Integer frequency ratios make every frame exactly periodic.
        # The Y axis crossfades ratios at playback; each grid point is periodic.
        ratio = 1 + round(7 * y)
        depth = 0.05 + x * 4.0
        count = 512
        signal = [math.sin(t + depth * math.sin(ratio*t + (0.25 + y)*math.sin(2*t)))
                  for t in (TAU*i/count for i in range(count))]
        return [(2/count*sum(s*math.cos(TAU*h*i/count) for i,s in enumerate(signal)),
                 2/count*sum(s*math.sin(TAU*h*i/count) for i,s in enumerate(signal)))
                for h in range(1, CAPS[0]+1)]
    result = []
    for h in range(1, CAPS[0]+1):
        if kind == "additive":
            even = 0.2 + 0.8*y if h % 2 == 0 else 1.0
            peak = 1.0 + 1.2*y*math.exp(-((h-(3+12*x))/2.8)**2)
            amp = even*peak / (h**(2.5-1.6*x))
        else:
            # Harmonic-domain formants (transpose with note, not speech synthesis).
            a = 2.0 + 5.0*x
            b = 8.0 + 12.0*y
            amp = (0.12 + math.exp(-((h-a)/1.7)**2)
                   + 0.65*math.exp(-((h-b)/2.6)**2))/math.sqrt(h)
        result.append((0.0, amp))
    return result

def generate(kind, width, height):
    if kind not in KINDS or not (2 <= width <= 8 and 2 <= height <= 8):
        raise ValueError("kind and dimensions out of range")
    frames = [spectrum(kind, x/(width-1), y/(height-1))
              for y in range(height) for x in range(width)]
    sin = [[math.sin(TAU*h*i/N) for i in range(N)] for h in range(1, 33)]
    cos = [[math.cos(TAU*h*i/N) for i in range(N)] for h in range(1, 33)]
    tables = []
    # Layout: level -> row Y -> col X -> cycle sample.
    for cap in CAPS:
        for coeff in frames:
            tables.append([sum(coeff[h][0]*cos[h][i]+coeff[h][1]*sin[h][i]
                               for h in range(cap)) for i in range(N)])
    peak = max(abs(v) for table in tables for v in table)
    scale = 30000.0 / peak if peak else 0.0
    payload = b"".join(struct.pack("<128h", *(round(v*scale) for v in t)) for t in tables)
    header = struct.pack("<4sBBBBI", b"MTR1", width, height, 7, len(CAPS), len(payload))
    return header + struct.pack("<I", zlib.crc32(payload, zlib.crc32(header))) + payload

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=KINDS)
    parser.add_argument("output", type=Path)
    parser.add_argument("--width", type=int, choices=range(2,9), default=4)
    parser.add_argument("--height", type=int, choices=range(2,9), default=4)
    args = parser.parse_args()
    data = generate(args.kind, args.width, args.height)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    print(f"{args.output}: {len(data)} bytes, {args.width}x{args.height}, {len(CAPS)} pitch bands")

if __name__ == "__main__":
    main()
