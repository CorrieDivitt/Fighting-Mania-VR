#!/bin/bash
# F5: checks the finished VR program (run in WSL): aarch64 ELF, NEEDED libraries, highest glibc, no .a library names,
# exported symbols against the flat build's.   bash check_vr.sh [program] [flat program]
P=${1:-/mnt/f/FightingMania/work/frame/out/FightingManiaVR_vr}
F=${2:-/mnt/f/FightingMania/work/frame/out/FightingManiaVR_flat}
fail=0
file "$P"
file "$P" | grep -F 'ARM aarch64' >/dev/null && echo "OK  aarch64" || { echo "BAD not aarch64"; fail=1; }
echo "-- NEEDED"; aarch64-linux-gnu-readelf -d "$P" | grep NEEDED
echo "-- NEEDED of the flat build (for comparison)"; aarch64-linux-gnu-readelf -d "$F" | grep NEEDED
echo "-- highest GLIBC version used"
hi=$(aarch64-linux-gnu-objdump -T "$P" | grep -o 'GLIBC_[0-9.]*' | sed 's/GLIBC_//' | sort -V | tail -n1)
echo "GLIBC_$hi"
[ "$(printf '%s\n2.43\n' "$hi" | sort -V | tail -n1)" = "2.43" ] && echo "OK  glibc $hi <= 2.43" || { echo "BAD glibc above 2.43"; fail=1; }
echo "-- library names ending in .a inside the program"
BAD=$(strings -a "$P" | grep -E '^lib[A-Za-z0-9_+-]+\.a$' || true)
[ -z "$BAD" ] && echo "OK  none" || { echo "BAD: $BAD"; fail=1; }
strings -a "$P" | grep -x 'libX11.so.6' >/dev/null && echo "OK  libX11.so.6 present" || { echo "BAD libX11.so.6 missing"; fail=1; }
echo "-- exported (dynamic, defined) symbols: vr / flat"
aarch64-linux-gnu-nm -D --defined-only "$P" | sort > /tmp/vr_exports.txt
aarch64-linux-gnu-nm -D --defined-only "$F" | sort > /tmp/flat_exports.txt
wc -l < /tmp/vr_exports.txt; wc -l < /tmp/flat_exports.txt
if cmp -s /tmp/vr_exports.txt /tmp/flat_exports.txt; then echo "OK  identical export lists"; else echo "DIFF:"; diff /tmp/flat_exports.txt /tmp/vr_exports.txt | head -20; fi
echo "-- UNDEFINED symbols from libGL / X11 (should be none: they are reached through dlsym)"
aarch64-linux-gnu-nm -D --undefined-only "$P" | grep -E ' (glX|X[A-Z][a-z])' | head || true
md5sum "$P"
exit $fail
