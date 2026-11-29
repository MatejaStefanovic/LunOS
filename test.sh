#!/bin/bash
# Usage: ./test.sh     build a SELFTEST kernel, boot it headless and report the result
#                      TEST_SMP=2 ./test.sh boots with 2 CPUs instead of 4
#                      exit status 0 = all tests passed, 1 = failure/crash/timeout
#                      the full serial log is also saved to test.log
set -e
cd "$(dirname "$0")"

export SELFTEST=1
. ./iso.sh

OVMF="${OVMF:-/usr/share/OVMF/x64/OVMF.4m.fd}"
TEST_TIMEOUT="${TEST_TIMEOUT:-120}"
TEST_SMP="${TEST_SMP:-4}"

# isa-debug-exit: the kernel writes 0 (passed) or 1 (failed) to port 0xf4
# and QEMU exits with (value << 1) | 1, so 1 = passed and 3 = failed
QEMU_FLAGS="-bios $OVMF -cdrom LunOS.iso -m 512M -smp $TEST_SMP -display none -serial stdio -no-reboot"
QEMU_FLAGS="$QEMU_FLAGS -device isa-debug-exit,iobase=0xf4,iosize=0x04"

if [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
    QEMU_FLAGS="$QEMU_FLAGS -cpu host -enable-kvm"
else
    QEMU_FLAGS="$QEMU_FLAGS -cpu max"
fi

set +e
# --foreground: QEMU reads the terminal for -serial stdio, without it timeout
# starts QEMU in a background process group and the terminal stops it (SIGTTIN)
timeout --foreground "$TEST_TIMEOUT" qemu-system-x86_64 $QEMU_FLAGS | tee test.log
status=${PIPESTATUS[0]}
set -e

case "$status" in
    1)   echo "ALL TESTS PASSED";                               exit 0 ;;
    3)   echo "TESTS FAILED (see test.log)";                    exit 1 ;;
    124) echo "TIMEOUT after ${TEST_TIMEOUT}s, kernel hung";    exit 1 ;;
    0)   echo "KERNEL CRASHED (guest reset, e.g. triple fault)"; exit 1 ;;
    *)   echo "QEMU failed with status $status";               exit 1 ;;
esac
