#!/bin/sh
# Builds the 8-bit libretro cores (Git Bash + the MinGW-w64 gcc / GNU make of the Tempest project's portable
# Strawberry Perl, as its tools/build_mame.sh):
#   third_party/vice-libretro (libretro/vice-libretro, GPL-2) -> vice_x64_libretro.dll  (Psychedelia, C64)
#   third_party/libretro-atari800 (libretro/libretro-atari800, GPL-2) -> atari800_libretro.dll  (Colourspace, A800)
# Args: vice | atari800 | (none = both).
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MINGW="${MINGW:-/c/Tempest2k/third_party/strawberry/c}"   # (any MinGW-w64 gcc / make: set MINGW)
export PATH="$MINGW/bin:$PATH"
export MSYSTEM=MINGW64
want="${1:-all}"
if [ "$want" = all ] || [ "$want" = vice ]; then
  cd "$ROOT/third_party/vice-libretro"
  # -static (through the environment: the Makefile appends to it): no libwinpthread-1.dll needed at run time
  # (2026-11-21: Psychedelia failed to load the core; Git Bash had the DLL on its PATH, Windows not)
  rm -f vice_x64_libretro.dll
  LDFLAGS=-static mingw32-make platform=win EMUTYPE=x64 CC=gcc CXX=g++ AR=ar -j"$(nproc)"
fi
if [ "$want" = all ] || [ "$want" = atari800 ]; then
  cd "$ROOT/third_party/libretro-atari800"
  mingw32-make platform=win CC=gcc CXX=g++ AR=ar -j"$(nproc)"
fi
