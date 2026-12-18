#!/usr/bin/env bash
# Create a BlackBerry developer keystore (author.p12) for signing, inside the
# NDK image, on the maintainer's machine. Nothing leaves this machine.
#
#   scripts/make-keystore.sh ["Author Name"] [~/.rim/author.p12]
#
# Asks for a new password (or reads BB10_STOREPASS). Keep the keystore and
# its password safe: updates to an installed app must be signed with the
# same keystore. The certificate is self-made, so it signs AUTHOR only;
# that is enough for rooted phones (see docs/RELEASE_SIGNING.md).
set -euo pipefail
AUTHOR="${1:-Vaachak}"
KEYSTORE="${2:-$HOME/.rim/author.p12}"
IMAGE="${BBNDK_IMAGE:-novelprofessor/bbndk@sha256:c1c619539c050eae5895eccb6ed5fb3c40a808663402edada44bf1370018727e}"

if [ -e "$KEYSTORE" ]; then
  echo "$KEYSTORE already exists; not overwriting it." >&2
  exit 1
fi
if [ -z "${BB10_STOREPASS:-}" ]; then
  read -r -s -p "New keystore password: " BB10_STOREPASS
  echo
  read -r -s -p "Repeat it: " again
  echo
  [ "$BB10_STOREPASS" = "$again" ] || { echo "Passwords differ." >&2; exit 1; }
fi
export BB10_STOREPASS
mkdir -p "$(dirname "$KEYSTORE")"

# The keystore comes back on stdout, so no folder is shared with the container.
umask 077
docker run --rm --platform linux/amd64 -e BB10_STOREPASS -e AUTHOR="$AUTHOR" "$IMAGE" bash -c '
    set -eo pipefail
    source /home/admin/bin/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
    set -u
    umask 077 && mkdir -p /tmp/k && cd /tmp/k
    blackberry-keytool -genkeypair -keystore author.p12 -storepass "$BB10_STOREPASS" \
      -author "$AUTHOR" -validity 9125 >&2
    cat author.p12
  ' > "$KEYSTORE.part"
mv "$KEYSTORE.part" "$KEYSTORE"
echo "Created $KEYSTORE for \"$AUTHOR\". Back it up with its password."
