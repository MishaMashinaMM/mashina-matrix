#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=undefined -Ifirmware/src tests/matrix/layout_test.c -o "$tmp/layout"
"$tmp/layout"
python3 tests/matrix/test_layout.py

# The native probe consumes real packer-format bytes (mock SDK only).
python3 - "$tmp/descriptor.bin" <<'PY_FIXTURE'
import sys
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,"tools")
import fm1pkg_make as pkg
import matrix_layout as layout
img=b"\x04\x81\x80\x00"*64
tag=layout.probe_tag()
with patch.object(pkg,"sdk_file",side_effect=lambda name:{
    "uboot.boot":b"BOOT"*32,"cfg_tool.bin":b"TOOL"*16,
    "cfg/eq_cfg_hw.bin":b"EQ"*24}[name]):
    flash=pkg.flash_image(img,pkg.KEY,layout_tag=tag)
layout.directory(flash,img,pkg.KEY,expected_tag=tag)
header=bytearray(flash[0x4000:0x4100])
pkg.sfc(header,0,len(header),0,pkg.KEY)
Path(sys.argv[1]).write_bytes(header)
PY_FIXTURE
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=undefined -Ifirmware/src tests/matrix/probe_test.c -o "$tmp/probe"
"$tmp/probe" "$tmp/descriptor.bin"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=undefined -Ifirmware/src tests/matrix/write_probe_test.c -o "$tmp/write_probe"
"$tmp/write_probe"
