#!/bin/sh
# Same as qemu.sh, kept so both commands keep working
exec "$(dirname "$0")/qemu.sh" "$@"
