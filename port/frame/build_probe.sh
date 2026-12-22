#!/bin/bash
# Cross-builds frame_probe (Linux arm64) in WSL. Run inside the WSL distro:  bash build_probe.sh
# Work area (outside the repo): ~/frame_work   sysroot: ~/frame_work/sysroot (see setup_sysroot.sh)
# Copies the finished program to /mnt/f/FightingMania/work/frame/out/.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=${FRAME_WORK:-$HOME/frame_work}
export FRAME_SYSROOT=$WORK/sysroot
OXR_ORIG=${OXR_ORIG:-/mnt/f/FightingMania/repo/build/port/_deps/psx_openxr_sdk-src}
OUT=${FRAME_OUT:-/mnt/f/FightingMania/work/frame/out}
SDL_SRC=$WORK/src/SDL3-3.4.10
[ -d "$SDL_SRC" ] || { echo "SDL source missing: $SDL_SRC (see setup_sysroot.sh)"; exit 1; }
# a private copy of the OpenXR SDK; the original is never touched
if [ ! -d "$WORK/src/openxr" ]; then mkdir -p "$WORK/src/openxr" && cp -a "$OXR_ORIG/." "$WORK/src/openxr/"; fi
export PATH="$HERE/tools:$WORK/hosttools/usr/bin:$PATH"
export LD_LIBRARY_PATH=
B=$WORK/build
cmake -S "$HERE" -B "$B" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$HERE/toolchain-aarch64.cmake" \
  -DFRAME_SDL_SRC="$SDL_SRC" -DFRAME_OPENXR_SRC="$WORK/src/openxr" \
  -DWAYLAND_SCANNER="$WORK/hosttools/usr/bin/wayland-scanner" \
  -DPKG_CONFIG_EXECUTABLE="$HERE/tools/pkg-config"
cmake --build "$B" --target frame_probe -j"$(nproc)"
# Check before copying: SDL must dlopen the .so names. A library name ending in .a inside the program means the build
# picked a static library file for SDL's run-time loading (that was run 1: "x11 not available" on the Frame).
P="$B/frame_probe"
BAD=$(strings -a "$P" | grep -E '^lib[A-Za-z0-9_+-]+\.a$' || true)
if [ -n "$BAD" ]; then echo "BUILD REJECTED: the program contains library names ending in .a:"; echo "$BAD"; exit 1; fi
# No grep -q here: it stops at the first match, strings then dies of SIGPIPE and pipefail would reject a good build.
strings -a "$P" | grep -x 'libX11.so.6' >/dev/null || { echo "BUILD REJECTED: the program does not contain libX11.so.6"; exit 1; }
echo "check passed: no lib*.a names inside, libX11.so.6 present"
mkdir -p "$OUT"
cp "$P" "$OUT/frame_probe"
file "$OUT/frame_probe"
md5sum "$OUT/frame_probe"
