#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=undefined -Ifirmware/src tests/matrix/layout_test.c -o "$tmp/layout"
"$tmp/layout"
python3 tests/matrix/test_layout.py
