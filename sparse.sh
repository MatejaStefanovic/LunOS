#!/bin/bash
cd "$(dirname "$0")"

# Use the cross compiler's freestanding headers (stdint.h, stdarg.h...) instead
# of the host's, the kernel is never built against host headers
TOOLCHAIN_PREFIX="${TOOLCHAIN_PREFIX:-$HOME/opt/cross}"
CROSS_GCC="$TOOLCHAIN_PREFIX/bin/x86_64-elf-gcc"
if [ ! -x "$CROSS_GCC" ]; then
    echo "error: cross compiler not found at $CROSS_GCC (set TOOLCHAIN_PREFIX)" >&2
    exit 1
fi
CROSS_INCLUDE="$("$CROSS_GCC" -print-file-name=include)"

echo "Running sparse static analysis on all C files..."

files=0
warnings=0
while read -r file; do
    files=$((files + 1))
    echo "Analyzing: $file"
    out=$(sparse \
        -D__is_kernel \
        -nostdinc \
        -isystem "$CROSS_INCLUDE" \
        -Ikernel/include \
        -ffreestanding \
        -mcmodel=large \
        -mno-red-zone \
        -mno-mmx \
        -mno-sse \
        -mno-sse2 \
        -fno-stack-protector \
        -fno-exceptions \
        -fPIC \
        -Wall \
        -Waddress-space \
        -Wbitwise \
        -Wcast-to-as \
        -Wcast-truncate \
        -Wcontext \
        -Wdecl \
        -Wdefault-bitfield-sign \
        -Wdesignated-init \
        -Wdo-while \
        -Wenum-mismatch \
        -Winit-cstring \
        -Wmemcpy-max-count \
        -Wnon-pointer-null \
        -Wold-initializer \
        -Wold-style-definition \
        -Wone-bit-signed-bitfield \
        -Wparen-string \
        -Wptr-subtraction-blows \
        -Wreturn-void \
        -Wshadow \
        -Wsizeof-bool \
        -Wsparse-error \
        -Wtautological-compare \
        -Wtransparent-union \
        -Wtypesign \
        -Wundef \
        -Wuninitialized \
        -Wunknown-attribute \
        -Wvla \
        "$file" 2>&1)
    if [ -n "$out" ]; then
        echo "$out"
        warnings=$((warnings + $(echo "$out" | wc -l)))
    fi
    echo "---"
done < <(find kernel -path kernel/build -prune -o -name "*.c" -type f -print | sort)

echo "Files analyzed: $files, warning lines: $warnings"

echo "Sparse analysis complete!"
