#!/usr/bin/env bash
# run_virt.sh -- boot the Lab 7 Linux image on QEMU's generic riscv32 'virt' board.
#
# Usage: run_virt.sh [--gdb] [artifacts_dir] [timeout_seconds]
#   artifacts_dir    default: artifacts/ next to this script
#   timeout_seconds  default 0 = interactive; a positive value stops QEMU after that many seconds
#   --gdb            start halted with the GDB stub on :1234 and print the connect command
#
# The three boot components are the QEMU arguments below: -bios fw_jump.bin
# (OpenSBI firmware), -kernel Image (Linux) and the root filesystem as /dev/vda.
# With artifacts/bootenv present (after `ota/ota-boot-select.sh init`) the
# active slot is /dev/vda, the inactive one /dev/vdb and bootenv /dev/vdc;
# LAB7_VDD=<bundle> attaches an update bundle as /dev/vdd. Login: root / root.

set -u

GDB=0
if [ "${1:-}" = --gdb ]; then
  GDB=1
  shift
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ART_DIR="${1:-$SCRIPT_DIR/artifacts}"
TIMEOUT="${2:-0}"

KERNEL="$ART_DIR/Image"
BIOS="$ART_DIR/fw_jump.bin"
BOOTENV="$ART_DIR/bootenv"
SLOT_A="$ART_DIR/rootfs_a.ext4"
SLOT_B="$ART_DIR/rootfs_b.ext4"

for f in "$KERNEL" "$BIOS" "$ART_DIR/rootfs.ext4"; do
  if [ ! -f "$f" ]; then
    echo "run_virt.sh: missing '$f'." >&2
    echo "Unpack the course image archive into artifacts/ (manual, Preparation)." >&2
    exit 1
  fi
done

# Which disk is the root filesystem: the active A/B slot, or plain rootfs.ext4.
if [ -f "$BOOTENV" ] && [ -f "$SLOT_A" ] && [ -f "$SLOT_B" ]; then
  active=$(head -c1 "$BOOTENV")
  case "$active" in
    a) VDA="$SLOT_A"; VDB="$SLOT_B" ;;
    b) VDA="$SLOT_B"; VDB="$SLOT_A" ;;
    *) echo "run_virt.sh: bad bootenv '$active' (want a or b)" >&2; exit 1 ;;
  esac
  MODE="A/B (active slot $active)"
else
  VDA="$ART_DIR/rootfs.ext4"; VDB=""
  MODE="single-slot"
fi

# The container has two qemu-system-riscv32 binaries. Espressif's fork (first
# on PATH, used for the ESP32-C3 labs) cannot run the generic 'virt' board, so
# take the upstream one (/usr/bin, Debian's qemu-system-misc).
QEMU_BIN=""
for cand in "${QEMU_RISCV32:-}" /usr/bin/qemu-system-riscv32 qemu-system-riscv32; do
  [ -n "$cand" ] && command -v "$cand" >/dev/null 2>&1 || continue
  "$cand" --version 2>/dev/null | grep -qi esp_develop && continue
  QEMU_BIN="$cand"
  break
done
if [ -z "$QEMU_BIN" ]; then
  echo "run_virt.sh: no upstream qemu-system-riscv32 found (install qemu-system-misc," >&2
  echo "  or set QEMU_RISCV32=/path/to/qemu-system-riscv32)." >&2
  exit 1
fi

# Disks become /dev/vda, vdb, vdc, vdd in the order of the -device options.
QEMU_ARGS=(
  -M virt
  -m 256M
  -bios "$BIOS"
  -kernel "$KERNEL"
  -append "rootwait root=/dev/vda ro"
  -drive "file=$VDA,format=raw,id=hd0,if=none" -device virtio-blk-device,drive=hd0
)
if [ -n "$VDB" ]; then
  QEMU_ARGS+=( -drive "file=$VDB,format=raw,id=hd1,if=none"     -device virtio-blk-device,drive=hd1 )
  QEMU_ARGS+=( -drive "file=$BOOTENV,format=raw,id=env,if=none" -device virtio-blk-device,drive=env )
fi
if [ -n "${LAB7_VDD:-}" ]; then
  [ -f "$LAB7_VDD" ] || { echo "run_virt.sh: LAB7_VDD='$LAB7_VDD' not found" >&2; exit 1; }
  QEMU_ARGS+=( -drive "file=$LAB7_VDD,format=raw,id=bundle,if=none" -device virtio-blk-device,drive=bundle )
fi
QEMU_ARGS+=( -netdev user,id=net0 -device virtio-net-device,netdev=net0 -nographic )

if [ "$GDB" = 1 ]; then
  # Port 1234 is shared by all labs: only one QEMU for GDB at a time.
  if (exec 3<>/dev/tcp/127.0.0.1/1234) 2>/dev/null; then
    echo "run_virt.sh: port 1234 is already in use -- another QEMU for GDB is still running; stop it first (Ctrl-A, then X in it)" >&2
    exit 1
  fi
  echo "==============================================================" >&2
  echo "run_virt.sh: QEMU starting HALTED with gdbstub on :1234" >&2
  echo "In a second terminal, connect with the command below (Docker: run" >&2
  echo "./scripts/docker-shell.sh there too -- it attaches to this container):" >&2
  echo "==============================================================" >&2
  echo "riscv32-esp-elf-gdb $ART_DIR/vmlinux -ex 'target remote :1234'"
  exec "$QEMU_BIN" "${QEMU_ARGS[@]}" -s -S
fi

echo "== booting Lab 7 riscv32 virt image [$MODE] via $QEMU_BIN (login: root/root; Ctrl-A X to quit QEMU)"
if [ "$TIMEOUT" -gt 0 ] 2>/dev/null; then
  # --foreground: see labs/common/run_qemu.sh (QEMU stops on SIGTTOU otherwise)
  exec timeout --foreground "$TIMEOUT" "$QEMU_BIN" "${QEMU_ARGS[@]}"
else
  exec "$QEMU_BIN" "${QEMU_ARGS[@]}"
fi
