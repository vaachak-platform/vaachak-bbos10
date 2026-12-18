#!/usr/bin/env bash
# Sign a release's .bar on the maintainer's machine and attach it to the release.
#
#   scripts/sign-release.sh v0.3.0 ~/.rim/author.p12 [~/.rim/bbidtoken.csk]
#
# 1. Downloads VaachakLeisure-<version>-unsigned.bar and SHA256SUMS.txt that the
#    Release workflow attached, and checks the .bar against the checksum.
# 2. Signs it with scripts/sign-bar.sh (asks for the keystore password unless
#    BB10_STOREPASS is set) and verifies the signature.
# 3. Uploads VaachakLeisure-<version>.bar and an updated SHA256SUMS.txt.
#
# Needs: gh (signed in), docker, and the NDK image. The keystore and password
# never leave this machine.
set -euo pipefail
TAG="${1:?usage: sign-release.sh <tag> <author.p12> [bbidtoken.csk]}"
KEYSTORE="${2:?usage: sign-release.sh <tag> <author.p12> [bbidtoken.csk]}"
TOKEN="${3:-}"
REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${TAG#v}"
UNSIGNED="VaachakLeisure-$VERSION-unsigned.bar"
SIGNED="VaachakLeisure-$VERSION.bar"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"
gh release download "$TAG" --repo vaachak-platform/vaachak-bbos10 \
  --pattern "$UNSIGNED" --pattern SHA256SUMS.txt
grep -F "  $UNSIGNED" SHA256SUMS.txt | sha256sum -c -

if [ -z "${BB10_STOREPASS:-}" ]; then
  read -r -s -p "Keystore password: " BB10_STOREPASS
  echo
fi
export BB10_STOREPASS

args=("$UNSIGNED" "$KEYSTORE")
[ -n "$TOKEN" ] && args+=("$TOKEN")
"$REPO_DIR/scripts/sign-bar.sh" "${args[@]}"
mv "VaachakLeisure-$VERSION-unsigned-signed.bar" "$SIGNED"

grep -vF "  $SIGNED" SHA256SUMS.txt > SHA256SUMS.new || true
sha256sum "$SIGNED" >> SHA256SUMS.new
mv SHA256SUMS.new SHA256SUMS.txt
gh release upload "$TAG" "$SIGNED" SHA256SUMS.txt --clobber --repo vaachak-platform/vaachak-bbos10
echo "Attached $SIGNED to $TAG:"
grep -F "  $SIGNED" SHA256SUMS.txt
