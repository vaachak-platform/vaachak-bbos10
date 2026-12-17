#!/usr/bin/env bash
# Check (default) or fix (--fix) C/C++ formatting of this repo's own sources.
# Uses clang-format 21 to match vaachak-sticky's .clang-format:
#   pip install clang-format==21.1.8
# third_party/ is never touched.
set -euo pipefail
cd "$(dirname "$0")/.."
CF="${CLANG_FORMAT:-clang-format}"
if ! "$CF" --version | grep -q 'version 21\.'; then
  echo "Need clang-format 21 (pip install clang-format==21.1.8); found: $("$CF" --version)" >&2
  exit 1
fi
mapfile -t FILES < <(git ls-files 'engine/*.c' 'engine/*.cpp' 'engine/*.h' 'tools/*.cpp' 'tools/*.h' \
  'app/src/*.cpp' 'app/src/*.hpp')
if [ "${1:-}" = "--fix" ]; then
  "$CF" -i "${FILES[@]}"
else
  "$CF" --dry-run --Werror "${FILES[@]}"
fi
