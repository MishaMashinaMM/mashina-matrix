#!/usr/bin/env bash
# Host-only syntax/type check of the entire freestanding firmware unity TU.
# The original font/icon build requires external assets not shipped in
# MATRIX. Tiny test-only asset declarations are NEVER used to make a binary.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
python3 tools/gen_tables.py "$tmp/felucca_tables.h"
python3 tools/matrix_factory.py "$tmp/matrix_factory.h"
python3 tools/gen_ui_palettes.py "$tmp/ui_palettes.h"
python3 - "$tmp" <<'PY'
from pathlib import Path
import re
import sys
out=Path(sys.argv[1])
# Declare the generated data's types only. Compiler reads, never renders.
fonts="".join(f"static const aafont_t AF_{f}={{0}};\n#define AF_{f}_CAP_H 9\n#define AF_{f}_CAP_Y 2\n" for f in "SMLNVQR")
(out/"ui_fonts.h").write_text(fonts)
(out/"ui_font_x.h").write_text("static const aafont_t AF_X={0};\n#define AF_X_CAP_Y 1\n#define AF_X_CAP_H 7\n#define AF_X_PITCH 6\n")
keys="PRESETS SELECT ALGO OCTDN OCTUP PLAY REC SAVE EDIT SEQ GLO HOME ARP KEYS K1 K2 K3 K4 MUTE ARM HOLD ON OFF FX K14 SCL OCTPM LFO".split()
hdr="#define KC_H 13\nenum {"+",".join("KC_"+k for k in keys)+",KC_COUNT};\nstatic const kc_t KC[KC_COUNT]={{0}};\n"
hdr+="static const uint8_t KC_DATA[1]={0},KC_HC[1]={0};\n"
for k,r in (("BIG",17),("SMALL",10)):
    hdr+=f"#define KNOB_{k}_R {r}\nstatic const uint8_t KNOB_{k}_COV[1]={{0}},KNOB_{k}_ANG[1]={{0}};\n"
(out/"ui_keycaps.h").write_text(hdr)
icons=set()
for p in Path("firmware/src").glob("*.c"):
    icons.update(re.findall(r"\bICON_[A-Z][A-Z0-9_]*\b",p.read_text()))
icons-=set("ICON_CELL ICON_COUNT ICON_TRK ICON_NONE ICON_AUTO ICON_GAP ICON_MAP".split())
hdr="enum {"+",".join(sorted(icons))+",ICON_COUNT};\nstatic const uint8_t AI_HC[32]={0};\n"
for z in (12,16,24):
    hdr+=f"static const uint8_t AI{z}_IDX[ICON_COUNT]={{0}},AI{z}_DATA[2]={{0}};\nstatic const uint16_t AI{z}_OFF[1]={{0}};\nstatic const uint32_t AI{z}_INK[1]={{0}};\n"
(out/"ui_icons.h").write_text(hdr)
PY
args=(-std=gnu11 -fsyntax-only -ffreestanding -Werror=implicit-function-declaration -Werror=incompatible-pointer-types -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -Wno-attributes -Ifirmware/hal -Ifirmware/src -I"$tmp" firmware/src/felucca.c)
"${CC:-cc}" "${args[@]}"
"${CC:-cc}" -DMASHINA_MATRIX_READ_PROBE=1 "${args[@]}"
"${CC:-cc}" -DMASHINA_MATRIX_READ_PROBE=1 -DMASHINA_MATRIX_WRITE_PROBE=1 "${args[@]}"
if "${CC:-cc}" -DMASHINA_MATRIX_WRITE_PROBE=1 "${args[@]}" >"$tmp/write-only.log" 2>&1; then
    echo "Write test compiled without read probe" >&2; exit 1
fi
grep -q 'MATRIX write probe requires read-only probe' "$tmp/write-only.log"
"${CC:-cc}" -DMASHINA_MATRIX_READ_PROBE=1 -DMASHINA_MATRIX_PERSIST_PREVIEW=1 "${args[@]}"
if "${CC:-cc}" -DMASHINA_MATRIX_PERSIST_PREVIEW=1 "${args[@]}" >"$tmp/persist-only.log" 2>&1; then
    echo "Persistence compiled without read probe" >&2; exit 1
fi
grep -q 'MATRIX persistence preview requires read probe only' "$tmp/persist-only.log"
# Negative tests: every inherited storage mode must fail at preprocessing,
# including otherwise read-only preset browsing and standalone old backup flags.
gates=(FELUCCA_FLASH FELUCCA_OTA MASHINA_USB_BACKUP FELUCCA_LIB32
       FELUCCA_PROJECT_REFS FELUCCA_FLASH_DIAG FELUCCA_LIB96 FELUCCA_LIB32_WRITE
       FELUCCA_PROJECT_REFS_WRITE FELUCCA_PROJECT_REFS_FORMAT FELUCCA_CLEAN_INSTALL_LAYOUT
       FELUCCA_PUBLIC_LAYOUT FELUCCA_INITIALIZED_UPDATE MASHINA_FLAT_PROJECTS)
for gate in "${gates[@]}"; do
    if "${CC:-cc}" -E -ffreestanding -Ifirmware/hal -Ifirmware/src -I"$tmp"         -DMASHINA_MATRIX_READ_PROBE=1 -DMASHINA_MATRIX_PERSIST_PREVIEW=1 -D"$gate=1" firmware/src/felucca.c >/dev/null 2>"$tmp/blocked.log"; then
        echo "Unsafe inherited mode compiled: $gate" >&2
        exit 1
    fi
    grep -q 'MATRIX target storage and packaging remain locked' "$tmp/blocked.log"
done
# Reuse the target's exact source-level MMIO boundary audit locally.
PYTHONPATH=tools python3 - <<'PY_AUDIT'
import build
errors=build.mmio_check()
if errors:
    raise SystemExit("\n".join(errors))
print("MATRIX target MMIO source boundary audit PASS")
PY_AUDIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Ifirmware/src tests/matrix/ui_redraw_test.c -o "$tmp/ui_redraw_test"
"$tmp/ui_redraw_test"
echo "MATRIX complete firmware host syntax and all inherited storage gates PASS (not a target binary)"
