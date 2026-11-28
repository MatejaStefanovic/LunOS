#!/bin/sh
set -e
cd "$(dirname "$0")"
. ./headers.sh

for PROJECT in $PROJECTS; do
  (cd $PROJECT && DESTDIR="$SYSROOT" $MAKE install)
done
