#!/usr/bin/env bash
# Build, sign and attach a release's packages, all on the maintainer's machine.
#
#   scripts/release-local.sh v1.0.1 ~/.rim/author.p12 [~/.rim/bbidtoken.csk]
#
# Run it from main. It checks out the tag (with its submodules), builds the
# engine and both packages from it, returns to where you were, signs the
# release package, then uploads to the GitHub release (which must exist):
#   VaachakLeisure-<version>.bar          signed (AUTHOR; RDK too with a token)
#   VaachakLeisure-<version>-devmode.bar  unsigned -devMode build
#   SHA256SUMS.txt
# Needs: docker, the NDK image, gh (signed in) and a keystore
# (scripts/make-keystore.sh). The keystore and password never leave this machine.
set -euo pipefail
TAG="${1:?usage: release-local.sh <tag> <author.p12> [bbidtoken.csk]}"
KEYSTORE="${2:?usage: release-local.sh <tag> <author.p12> [bbidtoken.csk]}"
TOKEN="${3:-}"
REPO_DIR="${REPO_DIR:-$(cd "$(dirname "$0")/.." && pwd)}"
VERSION="${TAG#v}"
cd "$REPO_DIR"

# The tag's checkout replaces this file, so run from a copy.
if [ -z "${VAACHAK_RELEASE_COPY:-}" ]; then
  copy="$(mktemp)"
  cp "$0" "$copy"
  VAACHAK_RELEASE_COPY="$copy" REPO_DIR="$REPO_DIR" exec bash "$copy" "$@"
fi
trap 'rm -f "$VAACHAK_RELEASE_COPY"' EXIT

[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "Tags look like v1.2.3 (got $TAG)." >&2; exit 1; }
[ -f "$KEYSTORE" ] || { echo "No keystore at $KEYSTORE (create one with scripts/make-keystore.sh)." >&2; exit 1; }
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
  echo "Commit or stash local changes first; the tag is checked out to build." >&2
  exit 1
fi
git fetch --tags --quiet origin
git rev-parse --verify --quiet "$TAG^{commit}" >/dev/null || { echo "No tag $TAG." >&2; exit 1; }
gh release view "$TAG" --repo vaachak-platform/vaachak-bbos10 >/dev/null
if [ -z "${BB10_STOREPASS:-}" ]; then
  read -r -s -p "Keystore password: " BB10_STOREPASS
  echo
fi
export BB10_STOREPASS

DIST="$REPO_DIR/dist/$TAG"
rm -rf "$DIST" && mkdir -p "$DIST"

ORIGINAL="$(git symbolic-ref --quiet --short HEAD || git rev-parse HEAD)"
restore() {
  git checkout --quiet "$ORIGINAL"
  git submodule update --init --recursive --quiet
}
trap 'restore; rm -f "$VAACHAK_RELEASE_COPY"' EXIT
git checkout --quiet "$TAG"
git submodule update --init --recursive --quiet
grep -q "<versionNumber>$VERSION</versionNumber>" app/bar-descriptor.xml || {
  echo "app/bar-descriptor.xml at $TAG does not say version $VERSION." >&2
  exit 1
}

scripts/build-engine-bb10.sh
scripts/build-app-in-docker.sh
cp build/bar/VaachakLeisure.bar "$DIST/VaachakLeisure-$VERSION-devmode.bar"
VAACHAK_DEVMODE=0 scripts/build-app-in-docker.sh
cp build/bar/VaachakLeisure.bar "$DIST/release.bar"
args=("$DIST/release.bar" "$KEYSTORE")
[ -n "$TOKEN" ] && args+=("$TOKEN")
scripts/sign-bar.sh "${args[@]}"
mv "$DIST/release-signed.bar" "$DIST/VaachakLeisure-$VERSION.bar"
rm -f "$DIST/release.bar"

cd "$DIST"
sha256sum ./*.bar | sed 's|  \./|  |' > SHA256SUMS.txt
cat SHA256SUMS.txt
gh release upload "$TAG" ./*.bar SHA256SUMS.txt --clobber --repo vaachak-platform/vaachak-bbos10
echo "Attached to $TAG. Local copies: $DIST"
