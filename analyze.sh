#!/bin/bash
# Usage: ./analyze.sh   run GCC's static analyzer (-fanalyzer) over the kernel
#                       exit status 0 = no warnings, 1 = warnings (see analyze.log)
# tests/ is left out, it misuses the allocators on purpose
cd "$(dirname "$0")"
. ./config.sh

echo "Running GCC -fanalyzer on the kernel..."

# Separate build directory so the real build isn't touched, -B rebuilds
# everything because the analyzer only reports while compiling
(cd kernel && $MAKE -B -k BUILDDIR=build/analyzer \
    CPPFLAGS="-fanalyzer -Wno-error") > analyze.log 2>&1

warnings=$(grep -c "warning:" analyze.log)
grep "warning:" analyze.log

echo "Analyzer warnings: $warnings (full paths in analyze.log)"
[ "$warnings" -eq 0 ]
