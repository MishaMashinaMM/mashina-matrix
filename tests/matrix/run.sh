#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
for kind in additive fm formant; do
  python3 tools/matrix_generate.py "$kind" "$tmp/$kind.MTX" --width 4 --height 4
done
python3 tools/matrix_generate.py additive "$tmp/2x2.MTX" --width 2 --height 2
python3 tools/matrix_generate.py fm "$tmp/8x8.MTX" --width 8 --height 8
"${CC:-cc}" -std=c11 -O2 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=undefined -fno-sanitize-recover=all -Ifirmware/src/matrix \
  firmware/src/matrix/matrix.c tests/matrix/matrix_test.c -o "$tmp/test"
"$tmp/test" "$tmp/"*.MTX
python3 tests/matrix/spectral_test.py "$tmp/"*.MTX
