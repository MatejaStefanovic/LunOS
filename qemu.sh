#!/bin/sh
# Usage: ./qemu.sh          build, make the ISO and run it
#        ./qemu.sh debug    same but QEMU waits for GDB on :1234 (-s -S) and logs
#                           every interrupt/CPU reset to qemu.log (forces TCG,
#                           KVM handles interrupts in-kernel so QEMU can't log them)
# Extra QEMU flags for a single run: QEMU_EXTRA_FLAGS="-m 1G" ./qemu.sh
set -e
cd "$(dirname "$0")"

MODE="${1:-}"
case "$MODE" in
  ""|debug) ;;
  *) echo "usage: $0 [debug]" >&2; exit 1 ;;
esac

. ./iso.sh

OVMF="${OVMF:-/usr/share/OVMF/x64/OVMF.4m.fd}"

# -serial stdio:   kernel serial output (COM1) shows up in this terminal
# -no-reboot/-no-shutdown: on a triple fault QEMU stops instead of rebooting,
#                  so the last screen stays visible
QEMU_FLAGS="-bios $OVMF -cdrom LunOS.iso -m 512M -smp 4 -serial stdio -no-reboot -no-shutdown"

if [ "$MODE" = "debug" ]; then
  QEMU_FLAGS="$QEMU_FLAGS -cpu max -s -S -d int,cpu_reset -D qemu.log"
  echo "Waiting for GDB on localhost:1234, interrupt log in qemu.log"
elif [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
  QEMU_FLAGS="$QEMU_FLAGS -cpu host -enable-kvm"
else
  echo "warning: /dev/kvm not accessible, falling back to TCG (slow)" >&2
  QEMU_FLAGS="$QEMU_FLAGS -cpu max"
fi

exec qemu-system-x86_64 $QEMU_FLAGS ${QEMU_EXTRA_FLAGS:-}
