#!/usr/bin/env bash
# Sign a .bar with your BlackBerry developer keystore, inside the NDK image.
#
#   BB10_STOREPASS=... ./scripts/sign-bar.sh build/bar/VaachakLeisure.bar \
#       ~/.rim/author.p12 [~/.rim/bbidtoken.csk]
#
# Writes <bar>-signed.bar next to the input and verifies it.
# - keystore only: signs AUTHOR (enough for devices that skip the RDK check,
#   such as rooted ones).
# - keystore + bbidtoken.csk: also requests the RDK signature from BlackBerry's
#   signing server (-bbidtoken), which stock devices require.
# BB10_SIGN_KEYS overrides which signatures are requested (e.g. "RDK AUTHOR").
# Package the app without -devMode first: VAACHAK_DEVMODE=0 scripts/build-app-in-docker.sh
#
# The password reaches the container through the environment, never argv on
# the host, and the keystore is streamed in on stdin rather than bind-mounted.
set -euo pipefail
BAR="${1:?usage: sign-bar.sh <bar> <author.p12> [bbidtoken.csk]}"
KEYSTORE="${2:?usage: sign-bar.sh <bar> <author.p12> [bbidtoken.csk]}"
TOKEN="${3:-}"
: "${BB10_STOREPASS:?set BB10_STOREPASS to the keystore password}"
IMAGE="${BBNDK_IMAGE:-novelprofessor/bbndk@sha256:c1c619539c050eae5895eccb6ed5fb3c40a808663402edada44bf1370018727e}"
if [ -n "$TOKEN" ]; then KEYS="${BB10_SIGN_KEYS:-RDK AUTHOR}"; else KEYS="${BB10_SIGN_KEYS:-AUTHOR}"; fi
OUT="${BAR%.bar}-signed.bar"

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
cp "$BAR" "$STAGE/app.bar"
cp "$KEYSTORE" "$STAGE/author.p12"
[ -n "$TOKEN" ] && cp "$TOKEN" "$STAGE/bbidtoken.csk"

tar -C "$STAGE" -cf - . | docker run --rm -i --platform linux/amd64 \
  -e BB10_STOREPASS -e KEYS="$KEYS" "$IMAGE" bash -c '
    set -eo pipefail
    # The NDK environment script reads unset variables, so -u comes after it.
    source /home/admin/bin/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
    set -u
    umask 077 && mkdir -p /tmp/s && cd /tmp/s && tar xf -
    args=(-keystore author.p12 -storepass "$BB10_STOREPASS")
    [ -f bbidtoken.csk ] && args=(-bbidtoken bbidtoken.csk "${args[@]}")
    # shellcheck disable=SC2086 # KEYS is a word list of signature names
    blackberry-signer "${args[@]}" app.bar $KEYS >&2
    blackberry-signer -verify -verbose app.bar >&2
    cat app.bar
  ' > "$OUT"
echo "Signed ($KEYS): $OUT"
