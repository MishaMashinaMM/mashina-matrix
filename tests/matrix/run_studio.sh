#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
python3 tools/matrix_generate.py additive "$tmp/reference.MXT" --width 3 --height 4
node tests/matrix/studio_test.cjs "$tmp"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -Ifirmware/src/matrix firmware/src/matrix/matrix.c tests/matrix/studio_codec_test.c -o "$tmp/check"
"$tmp/check" "$tmp"/studio-*.MXT
python3 tests/matrix/spectral_test.py "$tmp"/studio-*.MXT
