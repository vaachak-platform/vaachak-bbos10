#!/usr/bin/env bash
# Cross-compile the reading engine for BlackBerry 10 with the GCC 9.3
# toolchain (toolchain/Dockerfile) and drop it where the app build expects it:
#   app/lib/armle-v7/libvaachak_engine.so
#
# Runs inside the toolchain image by default; set BB10_QNX800=/path to use a
# toolchain installed on the host instead.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="${BB10_GCC9_IMAGE:-vaachak/bb10-gcc9}"

build() {
  local qnx="$1" repo="$2" out="$3"
  export QNX_TARGET="$qnx" QNX_HOST="$qnx/x86_64-linux" QNX_INC="$qnx/include" QNX_PREBUILT="$qnx/arm-blackberry-qnx8eabi"
  export QNX_PREBUILT_GCCLIB="$qnx/x86_64-linux/arm-blackberry-qnx8eabi/lib/gcc/arm-blackberry-qnx8eabi/9.3.0"
  cmake -S "$repo" -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$repo/cmake/toolchains/bb10-armle-v7-gcc9.cmake" -DBB10_QNX800="$qnx" \
    -DVAACHAK_BUILD_TOOLS=OFF -DVAACHAK_I18N_DIR="$repo/build-bb10-i18n"
  cmake --build "$out" --target vaachak_engine
  "$qnx/bin/arm-blackberry-qnx8eabi-strip" -o "$repo/app/lib/armle-v7/libvaachak_engine.so" \
    "$out/engine/libvaachak_engine.so"
}

mkdir -p "$REPO/app/lib/armle-v7" "$REPO/build-bb10-i18n"
# I18n tables are generated on the host (needs Python 3.6+).
(cd "$REPO/third_party/vaachak-sticky" && python3 scripts/gen_i18n.py lib/I18n/translations \
  "$REPO/build-bb10-i18n" --src-dirs src lib >/dev/null)
if [ -n "${BB10_QNX800:-}" ]; then
  build "$BB10_QNX800" "$REPO" "$REPO/build-bb10"
else
  docker run --rm --platform linux/amd64 -u "$(id -u):$(id -g)" -v "$REPO:/repo" "$IMAGE" \
    bash -c "$(declare -f build); build /opt/qnx800 /repo /repo/build-bb10"
fi
ls -l "$REPO/app/lib/armle-v7/libvaachak_engine.so"
