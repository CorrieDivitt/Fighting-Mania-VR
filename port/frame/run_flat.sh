#!/bin/bash
# Fighting Mania F4 on the Steam Frame (flat, no VR), started by run_frame_flat.bat after it copied the files over.
#   bash run_flat.sh [seconds]        default 240; the game is stopped with SIGINT (a clean quit), then SIGKILL 15 s later at the worst
# Folders (all inside ~/fightingmania; nothing outside is written):
#   program/  the program, this script, assets/ (empty: the flat game needs none)     replaced on every run
#   data/     game data (main_flash.bin, card1.bin, ...), bios, game.toml and the game EXE       sent by the .bat / push script
#   user/     saves, settings and logs (never touched by the copy)                  RTC, memory cards, play logs, console logs
# Progress goes to stderr (the screen), the report to stdout (a file on the PC).
SECS=${1:-240}
ROOT=$HOME/fightingmania
PROG=$ROOT/program; DATA=$ROOT/data; USERD=$ROOT/user; LOGD=$USERD/logs
mkdir -p "$PROG/assets" "$DATA" "$USERD" "$LOGD"
cd "$USERD" || exit 1
chmod +x "$PROG/FightingManiaVR_flat" 2>/dev/null
say() { echo "$*" >&2; echo "== $*"; }

# the display of the desktop Steam runs in (as in the probe): an ssh login has none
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
if [ -z "$WAYLAND_DISPLAY" ]; then
  for s in "$XDG_RUNTIME_DIR"/wayland-* "$XDG_RUNTIME_DIR"/gamescope-*; do
    case "$s" in *-ei|*.lock) continue ;; esac
    [ -S "$s" ] && { export WAYLAND_DISPLAY="${s##*/}"; break; }
  done
fi

say "Facts"
grep -E '^(PRETTY_NAME|VERSION_ID|BUILD_ID)=' /etc/os-release
uname -rm
(ldd --version 2>&1 | head -n 1) || true
echo "DISPLAY=$DISPLAY WAYLAND_DISPLAY=$WAYLAND_DISPLAY XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR"
echo "-- program"; ls -l --time-style=+ "$PROG"; md5sum "$PROG/FightingManiaVR_flat"
echo "-- game data folder"; ls -l --time-style=+ "$DATA"
echo "-- audio server (read only)"
(pactl info 2>&1 | grep -E 'Server Name|Server Version|Default Sink') || echo "pactl: not available"
ls "$XDG_RUNTIME_DIR" 2>/dev/null | grep -E 'pulse|pipewire' | head -n 5

# the data must be complete and the same as on the PC (data.md5 comes with every run)
ok=1
for f in main_flash.bin card1.bin cart_eeprom.bin cart_id.bin h8_response.bin m48t58.bin 700b01.22g game/game.toml game/GQ918_EAA_main.exe psxrecomp/bios/700B01.toml; do
  [ -f "$DATA/$f" ] || { echo "MISSING: $DATA/$f"; ok=0; }
done
if [ "$ok" = 1 ]; then
  ( cd "$DATA" && md5sum -c data.md5 ) > "$USERD/data_check.txt" 2>&1 || { cat "$USERD/data_check.txt"; ok=0; }
  [ "$ok" = 1 ] && echo "game data: all files present, checksums match the PC"
fi
if [ "$ok" != 1 ]; then
  say "STOPPED: the game data on the headset is missing or differs. Run push_frame_flat_data.bat once, then this again."
  echo "RESULT data-missing"; exit 3
fi

export FM573_DATA="$DATA" FM573_ASSETS="$PROG/assets" FM573_USER="$USERD" FM573_LOG_DIR="$LOGD"
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-}"
unset PSX_OPENXR_ENABLE XR_RUNTIME_JSON
[ -z "$SDL_VIDEODRIVER" ] && unset SDL_VIDEODRIVER
ulimit -s 65536 2>/dev/null
STAMP=$(date +%Y%m%d_%H%M%S)
CON="$LOGD/console_$STAMP.txt"
hb() { # frame_count and wall clock from the runtime's heartbeat file (read only)
  [ -f "$USERD/psx_freeze_heartbeat.json" ] && tr -d ' \n' < "$USERD/psx_freeze_heartbeat.json" | grep -oE '"(frame_count|wall_clock_epoch)":[0-9]+' | tr '\n' ' '; echo; }
maps() { # the libraries the running program has loaded: this is what shows which video, audio and GL drivers are in use
  local p=$1
  echo "-- loaded libraries (from /proc/$p/maps)"
  awk '{print $6}' "/proc/$p/maps" 2>/dev/null | grep -E 'libX11|libXext|libwayland|libGL|libEGL|libGLX|libOpenGL|libpulse|libpipewire|libasound|libdrm|libvulkan|zink|_dri|libgallium|libz\.' | sort -u
}

say "Starting Fighting Mania for $SECS s (flat window, GL renderer). Console: $CON"
echo "== PROGRAM OUTPUT START"
timeout -s INT -k 15 "$SECS" "$PROG/FightingManiaVR_flat" --bios "$DATA/700b01.22g" --game "$DATA/game/game.toml" \
  --renderer opengl --no-launcher > "$CON" 2>&1 &
TP=$!
sleep 1
GP=$(pgrep -u "$(id -u)" -n -x FightingManiaVR || true)
[ -z "$GP" ] && GP=$(pgrep -u "$(id -u)" -n -f "$PROG/FightingManiaVR_flat" || true)
for t in 20 60 120; do
  [ "$t" -lt "$SECS" ] || break
  sleep $(( t - $(printf '%s' "${last:-0}") )); last=$t
  if kill -0 "$TP" 2>/dev/null; then echo "-- sample at ${t}s: heartbeat $(hb)"; [ "$t" = 20 ] && [ -n "$GP" ] && maps "$GP"; fi
done
wait "$TP"; code=$?
echo "-- end: heartbeat $(hb)"
echo "== PROGRAM OUTPUT END (exit code $code; 124 = stopped by the timer, which is the normal end; 0 = quit by itself)"

echo "== GAME CONSOLE ($CON)"
n=$(wc -l < "$CON")
if [ "$n" -gt 3000 ]; then head -n 1500 "$CON"; echo "[... $((n-3000)) lines left out ...]"; tail -n 1500 "$CON"; else cat "$CON"; fi
echo "== KEY LINES"
grep -E 'GL GPU pipeline ready|OpenGL context created|falling back to software|GL context creation failed|GL pipeline init failed|MakeCurrent failed|SDL_Init|video driver|audio driver|Audio|audio' "$CON" | head -n 30
echo "== PLAY LOGS of this run"
for f in "$LOGD"/play_*.txt; do [ -f "$f" ] && [ "$f" -nt "$PROG/FightingManiaVR_flat" ] && [ "$f" -nt "$CON" -o "$f" -ot "$CON" ] && { echo "--- $f"; head -n 200 "$f"; }; done 2>/dev/null
say "Finished (exit $code)"
exit 0
