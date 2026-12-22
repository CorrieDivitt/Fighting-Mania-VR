#!/bin/bash
# F5: cross-builds the VR (PSX_OPENXR=ON, PSX_OPENXR_LINUX=ON) Fighting Mania for Linux arm64 (Steam Frame) in WSL.
#   bash build_vr.sh            (run inside the WSL distro, as root; needs setup_sysroot.sh and setup_sysroot_flat.sh done, as for build_flat.sh)
# Sources are copied to a Linux folder first (FM_VR, default ~/fm_vr); the repository on F: is only read.
# Output: ~/fm_vr/build/FightingManiaVR, copied to /mnt/f/FightingMania/work/frame/out/FightingManiaVR_vr
# Leaves ~/fm_flat, ~/frame_work/build and ~/kbm_build alone. The OpenXR SDK is a private copy (~/fm_vr/openxr).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
R=${FM_REPO:-/mnt/f/FightingMania/repo}
WORK=${FRAME_WORK:-$HOME/frame_work}
VR=${FM_VR:-$HOME/fm_vr}
JOBS=${JOBS:-8}
OUT=${FRAME_OUT:-/mnt/f/FightingMania/work/frame/out}
export FRAME_SYSROOT=$WORK/sysroot
export PATH="$HERE/tools:$WORK/hosttools/usr/bin:$PATH"
export LD_LIBRARY_PATH=
SYS=$FRAME_SYSROOT/usr/lib/aarch64-linux-gnu
# The VR code includes X11/Xlib.h, GL/glx.h and the OpenXR loader's own X11/Wayland headers: they are in the sysroot. (-DCMAKE_C_FLAGS below
# replaces the toolchain file's own -isystem flags, so they are given again here. The flat build did not need them.)
INC="-isystem $FRAME_SYSROOT/usr/include -isystem $FRAME_SYSROOT/usr/include/aarch64-linux-gnu"
mkdir -p "$VR/src"
echo "== copying sources to $VR/src"
rsync -a --delete --exclude='.git' --exclude='build' --exclude='data573*' --exclude='work' --exclude='game_pm2' --exclude='game/*.exe' \
  "$R/port" "$R/runtime573" "$R/recomp-ui" "$R/psxrecomp" "$VR/src/"
mkdir -p "$VR/src/game"
rsync -a --delete "$R/game/generated" "$VR/src/game/"
cp -f "$R/game/game.toml" "$R/game/seeds.txt" "$VR/src/game/"
[ -d "$VR/libwebp" ] || cp -a "$R/build/port/_deps/psx_libwebp-src" "$VR/libwebp"
# the OpenXR SDK: a private copy of the copy the probe used (itself a copy of the PC build's pinned SDK)
[ -d "$VR/openxr" ] || cp -a "$WORK/src/openxr" "$VR/openxr"
B=$VR/build
rm -rf "$B"
echo "== configure"
cmake -C "$HERE/vr_cache.cmake" -S "$VR/src/port" -B "$B" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$HERE/toolchain-aarch64.cmake" \
  -DPKG_CONFIG_EXECUTABLE="$HERE/tools/pkg-config" \
  -DWAYLAND_SCANNER="$WORK/hosttools/usr/bin/wayland-scanner" \
  -DFETCHCONTENT_SOURCE_DIR_SDL3="$WORK/src/SDL3-3.4.10" \
  -DFETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP="$VR/libwebp" \
  -DFETCHCONTENT_SOURCE_DIR_PSX_OPENXR_SDK="$VR/openxr" \
  -DZLIB_LIBRARY="$SYS/libz.a" -DZLIB_INCLUDE_DIR="$FRAME_SYSROOT/usr/include" \
  -DFM573_DATA_DIR:STRING=data573 \
  -DCMAKE_C_FLAGS="$INC -ffile-prefix-map=$VR/src=. -ffile-prefix-map=$WORK=." \
  -DCMAKE_CXX_FLAGS="$INC -ffile-prefix-map=$VR/src=. -ffile-prefix-map=$WORK=." \
  -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc -Wl,-rpath-link,$SYS"
# The export map goes in only after the configure checks (they link a shared library, which a "local: *" map would break).
cmake -S "$VR/src/port" -B "$B" -DCMAKE_SKIP_BUILD_RPATH=ON \
  -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc -Wl,-rpath-link,$SYS -Wl,--exclude-libs,ALL -Wl,--version-script=$HERE/frame_flat.map"
echo "== build ($JOBS jobs)"
date
cmake --build "$B" --target fm-runtime -j"$JOBS"
date
P=$B/FightingManiaVR
[ -f "$P" ] || P=$(find "$B" -maxdepth 2 -type f -name 'FightingManiaVR*' ! -name '*.*' | head -n1)
echo "program: $P"
mkdir -p "$OUT"
cp "$P" "$OUT/FightingManiaVR_vr"
ls -l "$OUT/FightingManiaVR_vr"
md5sum "$OUT/FightingManiaVR_vr"
