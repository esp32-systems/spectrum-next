#!/bin/sh
# *******************************************************************************************
#
#       Run next on the PC, with source/runtime/storage as its storage (SD card).
#
#       It is run in that directory, so file names are in it, and can have directories in
#       them ; a full path on the PC also works. Options are passed on, e.g.
#
#           run/next.sh -speed 0
#           run/next.sh --help
#
#       The emulator itself is build/next (make emulator in source/next, or make
#       emulators at the top) ; it can be run in any directory, which is then its storage,
#       or given one : build/next -storage <dir> ...
#
# *******************************************************************************************

ROOT=$(cd "$(dirname "$0")/.." && pwd)
[ -x "$ROOT/build/next" ] || make -C "$ROOT/source/next" emulator || exit 1
mkdir -p "$ROOT/source/runtime/storage"
cd "$ROOT/source/runtime/storage" || exit 1
exec "$ROOT/build/next" "$@"
