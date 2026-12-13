#!/usr/bin/env bash
set -euo pipefail
export PATH=/usr/bin:/r/sdk/devkitA64/bin:/r/sdk/tools/bin
export DEVKITPRO=/r/sdk DEVKITA64=/r/sdk/devkitA64
cd /r/build/phase-1-4
export LIBNX="$PWD/libnx/nx"
case "${1:-}" in
  libnx)
    make -C libnx -j8
    cp -R libnx/nx/external/bsd/include/. libnx/nx/include/
    ;;
  usystem)
    make -C control/projects/uSystem -j8 'UL_DEFS=-DUL_MAJOR=1 -DUL_MINOR=2 -DUL_MICRO=6 -DUL_VERSION=\"1.2.6\"'
    ;;
  *) exit 2 ;;
esac
