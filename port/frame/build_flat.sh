#!/bin/bash
# F4: cross-builds the FLAT (non-VR, PSX_OPENXR=OFF) Fighting Mania for Linux arm64 (Steam Frame) in WSL.
#   bash build_flat.sh            (run inside the WSL distro, as root; needs setup_sysroot.sh and setup_sysroot_flat.sh done)
# Sources are copied to a Linux folder first (FM_FLAT, default ~/fm_flat); the repository on F: is only read.
# Output: ~/fm_flat/build/FightingManiaVR, copied to /mnt/f/FightingMania/work/frame/out/FightingManiaVR_flat
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
R=${FM_REPO:-/mnt/f/FightingMania/repo}
WORK=${FRAME_WORK:-$HOME/frame_work}
FLAT=${FM_FLAT:-$HOME/fm_flat}
JOBS=${JOBS:-8}
OUT=${FRAME_OUT:-/mnt/f/FightingMania/work/frame/out}
export FRAME_SYSROOT=$WORK/sysroot
export PATH="$HERE/tools:$WORK/hosttools/usr/bin:$PATH"
export LD_LIBRARY_PATH=
SYS=$FRAME_SYSROOT/usr/lib/aarch64-linux-gnu
mkdir -p "$FLAT/src"
echo "== copying sources to $FLAT/src"
rsync -a --delete --exclude='.git' --exclude='build' --exclude='data573*' --exclude='work' --exclude='game_pm2' --exclude='game/*.exe' \
  "$R/port" "$R/runtime573" "$R/recomp-ui" "$R/psxrecomp" "$FLAT/src/"
mkdir -p "$FLAT/src/game"
rsync -a --delete "$R/game/generated" "$FLAT/src/game/"
cp -f "$R/game/game.toml" "$R/game/seeds.txt" "$FLAT/src/game/"
# libwebp: the copy the PC build fetched (checked against the pin by its FetchContent URL_HASH); SDL: the WSL copy (sha256 in setup_sysroot.sh)
[ -d "$FLAT/libwebp" ] || cp -a "$R/build/port/_deps/psx_libwebp-src" "$FLAT/libwebp"
B=$FLAT/build
rm -rf "$B"
echo "== configure"
cmake -C "$HERE/flat_cache.cmake" -S "$FLAT/src/port" -B "$B" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$HERE/toolchain-aarch64.cmake" \
  -DPKG_CONFIG_EXECUTABLE="$HERE/tools/pkg-config" \
  -DWAYLAND_SCANNER="$WORK/hosttools/usr/bin/wayland-scanner" \
  -DFETCHCONTENT_SOURCE_DIR_SDL3="$WORK/src/SDL3-3.4.10" \
  -DFETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP="$FLAT/libwebp" \
  -DZLIB_LIBRARY="$SYS/libz.a" -DZLIB_INCLUDE_DIR="$FRAME_SYSROOT/usr/include" \
  -DFM573_DATA_DIR:STRING=data573 \
  -DCMAKE_C_FLAGS="-ffile-prefix-map=$FLAT/src=. -ffile-prefix-map=$WORK=." \
  -DCMAKE_CXX_FLAGS="-ffile-prefix-map=$FLAT/src=. -ffile-prefix-map=$WORK=." \
  -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc -Wl,-rpath-link,$SYS"
# The export map goes in only after SDL's configure checks: they link a shared library, which a "local: *" map would break.
cmake -S "$FLAT/src/port" -B "$B" -DCMAKE_SKIP_BUILD_RPATH=ON \
  -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc -Wl,-rpath-link,$SYS -Wl,--exclude-libs,ALL -Wl,--version-script=$HERE/frame_flat.map"
echo "== build ($JOBS jobs)"
date
cmake --build "$B" --target fm-runtime -j"$JOBS"
date
P=$B/FightingManiaVR
[ -f "$P" ] || P=$(find "$B" -maxdepth 2 -type f -name 'FightingManiaVR*' ! -name '*.*' | head -n1)
echo "program: $P"
mkdir -p "$OUT"
cp "$P" "$OUT/FightingManiaVR_flat"
ls -l "$OUT/FightingManiaVR_flat"
md5sum "$OUT/FightingManiaVR_flat"
