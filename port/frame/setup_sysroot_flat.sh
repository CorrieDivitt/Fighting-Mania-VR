#!/bin/bash
# F4 additions to the arm64 sysroot (run as root in the WSL distro after setup_sysroot.sh). Same rules as there: a SEPARATE apt
# configuration (~/frame_work/apt), signature-checked, packages only downloaded and unpacked (dpkg -x) into ~/frame_work/sysroot.
# (2nd run added libpipewire-0.3-0t64 and libasound2t64: SDL reads the SONAME of the run-time library to know what to dlopen.)
# Audio headers for SDL (PulseAudio, PipeWire, ALSA; SDL loads the run-time libraries itself on the headset), zlib (headers + libz.a),
# and libGL.so.1 + its glvnd siblings (the game's runtime links the legacy GL entry points; the headset has them).
set -euo pipefail
W=$HOME/frame_work
export APT_CONFIG=$W/apt/apt.conf
apt-get update -qq
mkdir -p $W/debs_flat && cd $W/debs_flat
apt-get download libpulse-dev libpulse0 libpipewire-0.3-dev libpipewire-0.3-0t64 libspa-0.2-dev libasound2-dev libasound2t64 zlib1g-dev zlib1g libgl1 libglvnd0 libglx0
du -ch *.deb | tail -1
for d in *.deb; do dpkg -x "$d" $W/sysroot; done
ls -l $W/sysroot/usr/lib/aarch64-linux-gnu/ | grep -E "libz\.|libGL\.|libGLdispatch|libGLX\."
du -sh $W/sysroot
