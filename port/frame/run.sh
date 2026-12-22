#!/bin/bash
# Fighting Mania VR F3 probe on the Steam Frame, started by run_frame_probe.bat after it copied the files over.
#   bash run.sh
# Runs ./frame_probe (six attempts, each in its own process) with the Frame's desktop display, prints the program's own
# output (also written to frame_probe.log beside the program). Writes only inside its own folder (~/fightingmania_frame_probe).
# Progress to stderr (the screen), the report to stdout (a file on the PC).
cd "$(dirname "$0")" || exit 1
chmod +x frame_probe
say() { echo "$*" >&2; echo "== $*"; }

# The display of the desktop Steam runs in: an ssh login has none, and SDL needs one to open a window.
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
for pid in $(pgrep -u "$(id -u)" -x steam) $(pgrep -u "$(id -u)" -x steamwebhelper); do
  while IFS= read -r -d '' v; do
    case "$v" in DISPLAY=*|XAUTHORITY=*|WAYLAND_DISPLAY=*|DBUS_SESSION_BUS_ADDRESS=*) export "${v?}" ;; esac
  done < "/proc/$pid/environ" 2>/dev/null
  [ -n "$DISPLAY" ] && break
done
if [ -z "$DISPLAY" ]; then
  for s in /tmp/.X11-unix/X*; do [ -S "$s" ] && { export DISPLAY=":${s##*X}"; break; }; done
fi
# Wayland socket: wayland-N first, then gamescope-N (not the *-ei sockets or *.lock files). Only when none is set.
if [ -z "$WAYLAND_DISPLAY" ]; then
  for s in "$XDG_RUNTIME_DIR"/wayland-* "$XDG_RUNTIME_DIR"/gamescope-*; do
    case "$s" in *-ei|*.lock) continue ;; esac
    [ -S "$s" ] && { export WAYLAND_DISPLAY="${s##*/}"; break; }
  done
fi

say "Facts"
grep -E '^(PRETTY_NAME|VERSION_ID|BUILD_ID)=' /etc/os-release
uname -rm
echo "DISPLAY=$DISPLAY WAYLAND_DISPLAY=$WAYLAND_DISPLAY XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR"
if [ -n "$XAUTHORITY" ]; then echo "XAUTHORITY: set"; else echo "XAUTHORITY: unset"; fi
echo "-- sockets in XDG_RUNTIME_DIR ($XDG_RUNTIME_DIR)"
ls -la --time-style=+ "$XDG_RUNTIME_DIR" 2>&1 | head -n 40
echo "-- sockets in /tmp/.X11-unix"
ls -la --time-style=+ /tmp/.X11-unix 2>&1 | head -n 20
echo "-- files beside the program"
ls -l --time-style=+ . | head -n 20
echo "-- md5"
md5sum frame_probe
echo "-- active OpenXR runtime (read only)"
for f in "$HOME/.config/openxr/1/active_runtime.json" /etc/xdg/openxr/1/active_runtime.json; do
  [ -f "$f" ] && { echo "$f:"; head -c 1500 "$f"; echo; }
done
echo "XR_RUNTIME_JSON=${XR_RUNTIME_JSON:-}"
echo "-- processes of interest"
pgrep -a -u "$(id -u)" -f 'vrserver|vrcompositor|steam$' 2>/dev/null | cut -c1-120 | head -n 6

: > frame_probe.log
say "Starting the probe: six attempts, each about 10 to 40 s. Put the headset on now; red in the left eye, blue in the right eye."
echo "== PROGRAM OUTPUT START"
timeout -s INT -k 10 600 ./frame_probe --log frame_probe.log 2>&1
code=$?
echo "== PROGRAM OUTPUT END"
say "Ended: exit code $code (0 = at least one attempt showed frames; 1 = none did; 124 = stopped by the 600 s limit)"
say "Finished"
