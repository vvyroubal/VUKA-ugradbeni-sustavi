#!/usr/bin/env bash
# make_bundle.sh -- build a signed Lab 7 OTA bundle on the host.
#
# usage: make_bundle.sh --in BASE.ext4 --version X.Y.Z --slot a|b
#                       [--key PRIVATE.pem] [--out BUNDLE.tar]
#
# The bundle is a tar of rootfs.ext4 (a copy of BASE.ext4 whose
# /etc/lab7-release says the new version and slot), rootfs.ext4.sig (its
# RSA-SHA256 signature) and version. ota-apply on the device checks the
# signature with the public key in its rootfs before it writes anything.
# The default key is the committed demo key: public, so no real security.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
IN="" VERSION="" SLOT="" OUT=""
KEY="$SCRIPT_DIR/keys/demo_signing_key.INSECURE.pem"
while [ $# -gt 0 ]; do
  case "$1" in
    --in)      IN="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    --slot)    SLOT="$2"; shift 2 ;;
    --key)     KEY="$2"; shift 2 ;;
    --out)     OUT="$2"; shift 2 ;;
    *) echo "make_bundle.sh: unknown argument '$1'" >&2; exit 2 ;;
  esac
done

[ -n "$IN" ] && [ -n "$VERSION" ] && [ -n "$SLOT" ] \
  || { echo "make_bundle.sh: --in, --version and --slot are required" >&2; exit 2; }
[ -f "$IN" ]  || { echo "make_bundle.sh: base image '$IN' not found" >&2; exit 2; }
[ -f "$KEY" ] || { echo "make_bundle.sh: key '$KEY' not found" >&2; exit 2; }
case "$SLOT" in
  a|b) ;;
  *) echo "make_bundle.sh: --slot must be a or b" >&2; exit 2 ;;
esac
SLOT_UP=$(printf '%s' "$SLOT" | tr 'a-z' 'A-Z')
ART_DIR="$(cd "$SCRIPT_DIR/.." && pwd)/artifacts"
OUT="${OUT:-$ART_DIR/ota_v${VERSION}_slot${SLOT}.tar}"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# 1. copy the base image and rewrite its version marker with debugfs
#    (edits the ext4 image directly: no mount, no root).
cp "$IN" "$WORK/rootfs.ext4"
printf 'LAB7_VERSION=%s\nLAB7_SLOT=%s\n' "$VERSION" "$SLOT_UP" > "$WORK/lab7-release"
debugfs -w "$WORK/rootfs.ext4" >/dev/null 2>&1 <<EOF
rm /etc/lab7-release
write $WORK/lab7-release /etc/lab7-release
quit
EOF

# 2. sign the image, 3. record the version, 4. pack the tar.
openssl dgst -sha256 -sign "$KEY" -out "$WORK/rootfs.ext4.sig" "$WORK/rootfs.ext4"
printf '%s\n' "$VERSION" > "$WORK/version"
tar -C "$WORK" -cf "$OUT" rootfs.ext4 version rootfs.ext4.sig

echo "make_bundle.sh: wrote $OUT"
echo "  version=$VERSION slot=$SLOT_UP  signed with $(basename "$KEY")"
