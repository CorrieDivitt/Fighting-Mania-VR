#!/bin/bash
# What was done to prepare the build (as root in the WSL distro). Record of the steps; safe to rerun.
# Nothing here adds a foreign architecture or a package source to the distro's own apt configuration:
# the arm64 packages come through a SEPARATE apt configuration and state under ~/frame_work/apt, signature-checked
# with the distro's Ubuntu archive keyring, and are only unpacked (dpkg -x) into ~/frame_work/sysroot.
set -euo pipefail
W=$HOME/frame_work
mkdir -p $W/src $W/debs $W/hostdeb $W/apt
# 1. the compiler (distro's own apt): apt-get install g++-aarch64-linux-gnu   (simulate first; 3 new packages, 0 upgraded/removed)
# 2. SDL3 3.4.10, sha256 12b34280415ec8418c864408b93d008a20a6530687ee613d60bfbd20411f2785
[ -d $W/src/SDL3-3.4.10 ] || { echo "12b34280415ec8418c864408b93d008a20a6530687ee613d60bfbd20411f2785  $1" | sha256sum -c - ; tar -xf "$1" -C $W/src; }
# 3. separate apt configuration for arm64 (ports.ubuntu.com, resolute, main+universe)
A=$W/apt; mkdir -p $A/state/lists/partial $A/cache/archives/partial $A/etc/apt.conf.d $A/etc/preferences.d; : > $A/dpkg_status
for s in resolute resolute-updates resolute-security; do
  echo "deb [arch=arm64 signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] http://ports.ubuntu.com/ubuntu-ports $s main universe"; done > $A/etc/sources.list
cat > $A/apt.conf <<C
Dir::Etc::sourcelist "$A/etc/sources.list"; Dir::Etc::sourceparts "/dev/null"; Dir::Etc::main "/dev/null";
Dir::Etc::parts "$A/etc/apt.conf.d"; Dir::Etc::preferences "$A/etc/preferences"; Dir::Etc::preferencesparts "$A/etc/preferences.d";
Dir::State "$A/state"; Dir::State::status "$A/dpkg_status"; Dir::Cache "$A/cache";
APT::Architecture "arm64"; APT::Architectures "arm64"; APT::Install-Recommends "false"; Acquire::Languages "none";
C
export APT_CONFIG=$A/apt.conf
apt-get update
( cd $W/debs && apt-get download libx11-dev x11proto-dev libxext-dev libxcursor-dev libxrender-dev libxfixes-dev libxi-dev \
  libxrandr-dev libxkbcommon-dev libwayland-dev libwayland-client0 libwayland-egl1 libwayland-cursor0 libxkbcommon0 libegl-dev libgl-dev libglx-dev libgles-dev \
  libxau-dev libxdmcp-dev xtrans-dev libxcb1-dev )
# 3b. the RUN-TIME libraries, in the same versions as their -dev packages. Without them libX11.so and its siblings are dangling
# links, CMake picks the static .a files and SDL gets built to dlopen "libX11.a" (run 1 on the Frame: "x11 not available").
( cd $W/debs
  for pair in libx11-6:libx11-dev libxext6:libxext-dev libxcursor1:libxcursor-dev libxi6:libxi-dev libxfixes3:libxfixes-dev \
              libxrandr2:libxrandr-dev libxrender1:libxrender-dev libxcb1:libxcb1-dev libxau6:libxau-dev libxdmcp6:libxdmcp-dev; do
    rt=${pair%%:*}; dev=${pair##*:}
    v=$(ls | grep "^${dev}_" | sed -E "s/^${dev}_(.*)_arm64.deb/\1/; s/%3a/:/")
    apt-get download "$rt=$v"
  done )
rm -rf $W/sysroot; mkdir $W/sysroot
for d in $W/debs/*.deb; do dpkg -x "$d" $W/sysroot; done
# 4. wayland-scanner for the BUILD machine (SDL generates its Wayland protocol code with it): downloaded and unpacked only, not installed.
unset APT_CONFIG
( cd $W/hostdeb && apt-get download libwayland-bin )
mkdir -p $W/hosttools; dpkg -x $W/hostdeb/libwayland-bin_*_amd64.deb $W/hosttools
# 5. check: no dangling .so link may be one that SDL or the program needs (the libGL/libEGL/libGLES links point to libglvnd run-time
# libraries that are not unpacked: SDL dlopens those by SONAME on the Frame, nothing links them).
for f in $W/sysroot/usr/lib/aarch64-linux-gnu/*.so; do [ -L "$f" ] && [ ! -e "$f" ] && echo "dangling: ${f##*/}"; done
# 6. build in a FRESH folder ($W/build); an old one keeps cached library paths (X11_LIB): move it aside first.
