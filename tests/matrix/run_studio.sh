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
node tests/matrix/studio_motion_test.cjs "$tmp/motion.bin"
python3 tools/gen_tables.py "$tmp/felucca_tables.h"
python3 tools/matrix_factory.py "$tmp/matrix_factory.h"
"${CC:-cc}" -Os -w -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -DFELUCCA_NO_SEQUENCER=1 -DMASHINA_SYNTH_ONLY=1 -DMASHINA_MATRIX_FACTORY_PREVIEW=1 \
  -I"$tmp" -Ifirmware/src tests/matrix/studio_motion_test.c -lm -o "$tmp/motion-check"
"$tmp/motion-check" "$tmp/motion.bin"
