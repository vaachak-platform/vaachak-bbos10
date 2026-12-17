#!/usr/bin/env bash
# cppcheck over this repo's own C/C++ (engine port, render tool, Cascades app).
# The vendored sticky engine is analysed in its own repository.
set -euo pipefail
cd "$(dirname "$0")/.."
cppcheck --enable=warning,performance,portability --library=qt --inline-suppr \
  --error-exitcode=1 --std=c++20 -D__GNUC__ \
  --suppress=missingIncludeSystem --suppress=missingInclude \
  -I engine/include -I engine/port \
  engine/src engine/port engine/include tools app/src
