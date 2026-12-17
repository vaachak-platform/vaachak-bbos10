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
docker run --rm --platform linux/amd64 -v "$REPO/app:/src:ro" "$IMAGE" bash -c '
    set -e
    source /home/admin/bin/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
    cp -r /src /tmp/app && cd /tmp/app
    make Device-Release >&2
    blackberry-nativepackager -package /tmp/VaachakLeisure.bar -devMode bar-descriptor.xml \
      -configuration Device-Release >&2
    cat /tmp/VaachakLeisure.bar
  ' > "$REPO/build/bar/VaachakLeisure.bar"
echo "Built $REPO/build/bar/VaachakLeisure.bar"
