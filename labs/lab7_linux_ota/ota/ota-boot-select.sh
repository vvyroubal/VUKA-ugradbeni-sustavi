#!/usr/bin/env bash
# ota-boot-select.sh -- the Lab 7 A/B boot state on the host.
#
# The "boot env" is artifacts/bootenv, 512 bytes whose first byte is the active
# slot letter (a or b). It stands in for a bootloader's slot-selection
# environment: run_virt.sh reads it to pick the disk that becomes /dev/vda, and
# ota-apply on the device flips it through /dev/vdc.
set -euo pipefail

ART_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/artifacts"
BOOTENV="$ART_DIR/bootenv"

write_bootenv() {  # $1 = a or b: byte 0 is the letter, then 511 zero bytes
  { printf '%s' "$1"; head -c 511 /dev/zero; } > "$BOOTENV"
}

case "${1:-}" in
  init)  # both slots become copies of rootfs.ext4, slot a active
    [ -f "$ART_DIR/rootfs.ext4" ] \
      || { echo "ota-boot-select: $ART_DIR/rootfs.ext4 not found" >&2; exit 1; }
    cp -f "$ART_DIR/rootfs.ext4" "$ART_DIR/rootfs_a.ext4"
    cp -f "$ART_DIR/rootfs.ext4" "$ART_DIR/rootfs_b.ext4"
    write_bootenv a
    echo "ota-boot-select: initialised slots A/B from rootfs.ext4; active = a"
    ;;
  get)   # print the active slot
    [ -f "$BOOTENV" ] \
      || { echo "ota-boot-select: no bootenv (run 'init')" >&2; exit 1; }
    head -c1 "$BOOTENV"; echo
    ;;
  set)   # make slot a or b active
    case "${2:-}" in
      a|b) write_bootenv "$2"; echo "ota-boot-select: active = $2" ;;
      *) echo "ota-boot-select: 'set' needs a or b" >&2; exit 2 ;;
    esac
    ;;
  *)
    echo "usage: ota-boot-select.sh init | get | set a|b" >&2
    exit 2
    ;;
esac
