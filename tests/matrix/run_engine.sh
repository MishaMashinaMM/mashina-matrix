#!/usr/bin/env bash
# Host development integration only: no device image and no SDK required.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
python3 tools/gen_tables.py "$tmp/felucca_tables.h"
python3 tools/gen_lyrics.py "$tmp/felucca_lyrics.h"
python3 tools/gen_fm6_patches.py "$tmp/felucca_fm6.h"
for kind in additive fm formant; do
    python3 tools/matrix_generate.py "$kind" "$tmp/$kind.MTX"
done
# The inherited DSP deliberately uses signed shifts and wrapping math.
# Retain all other UBSan checks here; standalone MATRIX core tests use
# the complete UBSan set with strict compiler warnings.
"${CC:-cc}" -O1 -g -w -fsanitize=undefined \
    -fno-sanitize=shift,signed-integer-overflow -fno-sanitize-recover=all \
    -DFELUCCA_NO_SEQUENCER=1 -DMASHINA_SYNTH_ONLY=1 -DMASHINA_MATRIX_DEV=1 \
    -I"$tmp" -Ifirmware/src tests/matrix/engine_test.c -lm -o "$tmp/test"
"$tmp/test" "$tmp/additive.MTX" "$tmp/fm.MTX" "$tmp/formant.MTX"
# Experimental ID is opt-in; confirm the inherited baseline still compiles.
"${CC:-cc}" -O1 -w -DFELUCCA_NO_SEQUENCER=1 -DMASHINA_SYNTH_ONLY=1 \
    -I"$tmp" -Ifirmware/src tests/hostsim.c -lm -o "$tmp/baseline"
echo "Baseline synth-only host build (MATRIX disabled) PASS"
