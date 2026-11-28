SYSTEM_HEADER_PROJECTS="kernel"
PROJECTS="kernel"

TOOLCHAIN_PREFIX="${TOOLCHAIN_PREFIX:-$HOME/opt/cross}"
PATH="$TOOLCHAIN_PREFIX/bin:$PATH"

export MAKE=${MAKE:-make}
export HOST=${HOST:-$(./default-host.sh)}

export AR=${HOST}-ar
export AS=${HOST}-as
export CC=${HOST}-gcc

if ! command -v "$CC" >/dev/null 2>&1; then
  echo "error: cross compiler '$CC' not found (looked in $TOOLCHAIN_PREFIX/bin and PATH)" >&2
  echo "       set TOOLCHAIN_PREFIX to the directory containing bin/$CC" >&2
  exit 1
fi

export PREFIX=/usr
export EXEC_PREFIX=$PREFIX
export BOOTDIR=/boot
export LIBDIR=$EXEC_PREFIX/lib
export INCLUDEDIR=$PREFIX/include

export CFLAGS=${CFLAGS:-'-O2 -g'}
export CPPFLAGS=''

# Configure the cross-compiler to use the desired system root.
export SYSROOT="$(pwd)/sysroot"
export CC="$CC --sysroot=$SYSROOT"

# Work around that the -elf gcc targets doesn't have a system include directory
# because it was configured with --without-headers rather than --with-sysroot.
if echo "$HOST" | grep -Eq -- '-elf($|-)'; then
  export CC="$CC -isystem=$INCLUDEDIR"
fi
