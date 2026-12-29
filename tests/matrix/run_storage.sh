#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
python3 tools/matrix_generate.py fm "$tmp/a.MXT" --width 2 --height 2
python3 tools/matrix_generate.py formant "$tmp/b.MXT" --width 2 --height 2
python3 tools/matrix_generate.py additive "$tmp/c.MXT" --width 8 --height 8
"${CC:-cc}" -std=c11 -O2 -g -Wall -Wextra -Werror -Wno-unused-function \
    -fsanitize=undefined -fno-sanitize-recover=all -Ifirmware/src \
    tests/matrix/storage_test.c firmware/src/matrix/matrix.c firmware/src/matrix/matrix_store.c -o "$tmp/test"
"$tmp/test" "$tmp/a.MXT" "$tmp/b.MXT" "$tmp/c.MXT"

"${CC:-cc}" -std=c11 -O2 -g -Wall -Wextra -Werror -Wno-unused-function \
    -fsanitize=undefined -fno-sanitize-recover=all -Ifirmware/src \
    tests/matrix/usb_backup_write_test.c -o "$tmp/usb-backup"
"$tmp/usb-backup"
