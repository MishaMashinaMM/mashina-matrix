#!/usr/bin/env bash
# Host development integration only: no device image and no SDK required.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
python3 tools/gen_tables.py "$tmp/felucca_tables.h"
python3 tools/matrix_factory.py "$tmp/matrix_factory.h"
for kind in additive fm formant; do
    python3 tools/matrix_generate.py "$kind" "$tmp/$kind.MTX"
done
# The inherited DSP deliberately uses signed shifts and wrapping math.
# Retain all other UBSan checks here; standalone MATRIX core tests use
# the complete UBSan set with strict compiler warnings.
"${CC:-cc}" -O1 -g -w -fsanitize=undefined \
    -fno-sanitize=shift,signed-integer-overflow -fno-sanitize-recover=all \
    -DFELUCCA_NO_SEQUENCER=1 -DMASHINA_SYNTH_ONLY=1 -DMASHINA_MATRIX_FACTORY_PREVIEW=1 -DMASHINA_MATRIX_DEV=1 \
    -I"$tmp" -Ifirmware/src tests/matrix/engine_test.c -lm -o "$tmp/test"
"$tmp/test" "$tmp/additive.MTX" "$tmp/fm.MTX" "$tmp/formant.MTX"

# Optimized native link audit, without sanitizer reachability or old demos.
"${CC:-cc}" -Os -w -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -DFELUCCA_NO_SEQUENCER=1 -DMASHINA_SYNTH_ONLY=1 -DMASHINA_MATRIX_FACTORY_PREVIEW=1 \
    -I"$tmp" -Ifirmware/src tests/matrix/engine_test.c -lm -o "$tmp/matrix-only"
"$tmp/matrix-only" "$tmp/additive.MTX" "$tmp/fm.MTX" "$tmp/formant.MTX"

# No registered or linked legacy synthesis callbacks or factory preset sets.
if nm "$tmp/matrix-only" | grep -E ' [tTdDrR] ((analog|phase|lofi|formant|wheel|noise|fm6|industrial|brass|atmos|drum|drumlab|ac|ind)_(note_on|dispatch|render[^ ]*)|(ANALOG|PHASE|LOFI|FORMANT|WHEEL|NOISE|FM6|INDUSTRIAL|BRASS|ATMOS)_PRESETS)([. ]|$)'; then
    echo "Unexpected legacy synthesis code in MATRIX-only native link" >&2
    exit 1
fi
echo "MATRIX-only native link audit PASS"
