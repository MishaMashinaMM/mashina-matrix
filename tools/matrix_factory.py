#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Emit three small, immutable demonstration banks inside the app image."""
import sys
from pathlib import Path
from matrix_generate import generate

def main():
    out = Path(sys.argv[1])
    out.parent.mkdir(parents=True, exist_ok=True)
    lines = ["/* Generated MTR1 data; do not edit. */", "#pragma once"]
    for kind in ("additive", "fm", "formant"):
        data = generate(kind, 2, 2)
        lines.append(f"static const uint8_t matrix_factory_{kind}[] __attribute__((aligned(4))) = {{")
        for i in range(0, len(data), 24):
            lines.append("    " + ",".join(f"0x{x:02x}" for x in data[i:i+24]) + ",")
        lines.append("};")
    out.write_text("\n".join(lines) + "\n")
    print("MATRIX factory: 3 x 6160 bytes, 2x2, six pitch bands, immutable application data")

if __name__ == "__main__":
    main()
