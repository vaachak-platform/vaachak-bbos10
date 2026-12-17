#!/usr/bin/env bash
# Build and package the Cascades app inside the BB10 NDK Docker image.
# Output: build/bar/VaachakLeisure.bar, an unsigned -devMode package. Rooted
# devices (bb10.root.sx style) skip the signature check for these; see docs/toolchain-ubuntu.md
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="${BBNDK_IMAGE:-novelprofessor/bbndk}"
mkdir -p "$REPO/build/bar"
# The image runs as its own "admin" user, so the .bar is streamed out on
# stdout instead of written to a bind mount (avoids host permission issues).
if [ ! -f "$REPO/app/lib/armle-v7/libvaachak_engine.so" ]; then
  echo "Missing app/lib/armle-v7/libvaachak_engine.so: run scripts/build-engine-bb10.sh first" >&2
  exit 1
fi
docker run --rm --platform linux/amd64 -v "$REPO:/repo:ro" "$IMAGE" bash -c '
    set -e
    source /home/admin/bin/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
    mkdir -p /tmp/engine && cp -r /repo/engine/include /tmp/engine/
    cp -r /repo/app /tmp/app && cd /tmp/app
    make Device-Release >&2
    blackberry-nativepackager -package /tmp/VaachakLeisure.bar -devMode bar-descriptor.xml \
      -configuration Device-Release >&2
    cat /tmp/VaachakLeisure.bar
  ' > "$REPO/build/bar/VaachakLeisure.bar"
echo "Built $REPO/build/bar/VaachakLeisure.bar"
