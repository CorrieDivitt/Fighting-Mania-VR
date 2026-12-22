#!/bin/bash
# Fighting Mania VR (F5) on the Steam Frame, started by run_frame_vr.bat after it copied the files over.
#   bash run_vr.sh [seconds] [mode]        default 300 s; mode = words joined with +, for example finish+rl:
#       plain   without the mobile speed settings (see below)
#       finish  FM573_XR_FINISH=1: glFinish before each eye's image is released (F7 test)
#       rl      FM573_XR_EYE_ORDER=rl: the right eye is drawn and released first (F7 test)
#       t1      blind test mode: does exactly what rl does, but the name is not printed while the run is going (the report shows it)
#       relflush FM573_XR_RELFLUSH=1: glFlush right after each eye's image is released (F15 test)
#       t2      blind test mode: does what relflush does, name not printed during the run
#       fence   the same as no mode now (F17: FM573_XR_FENCE is on by default in the game): one fence after the last eye's draw+copy,
#               waited on (<= 50 ms) before that eye's release
#       t3      blind test mode: same as fence, name not printed during the run
#       abtest   FM573_VR_AB=30 (S5): the desktop mirror's vsync off (fix) and on (old) alternate every 30 s (play log: AB lines, PERF ab fix|old)
#       nofence FM573_XR_FENCE=0: the fence wait switched off (the old baseline, flickers)
#       nofdm   VK_LOADER_LAYERS_DISABLE='*fdm*': switches Valve's foveation layer (fdm_injection) off (A/B test)
#       own     use the player's saved scene settings; without it the settings of run A are pinned (below)
#   bash run_vr.sh --dry-run [seconds] [mode]     checks everything and prints what it would start; starts nothing
#   bash run_vr.sh --detach [seconds] [mode]      F7: starts the run under setsid/nohup (it goes on if the ssh login ends) and returns
#                                                 at once; the report goes to ~/fightingmania/user/logs/report_<stamp>.txt
#   bash run_vr.sh --collect [wait-seconds]       F7: waits (at most that long) for the newest report to end, then writes a tar.gz of the
#                                                 report, console, play log and SteamVR CSV of that run to stdout (progress to stderr)
#   bash run_vr.sh --stop                         F7: sends SIGINT to the run started by --detach (a clean quit)
# The game gets SIGINT after the time (a clean quit; through timeout), SIGKILL 15 s later at the worst. If the game is still there 5 s and 10 s
# after a SIGINT (timer, --stop, EXITING), the report gets a read-only dump of its threads (EXIT DIAGNOSIS); EXIT TRACE CHECK says whether the
# game's own atexit / crash-trace report (psx_last_run_report.json) was written after the SIGINT. It is also stopped with SIGINT when the
# session reaches EXITING (the player left the app from Steam's menu), and when this script itself gets INT/TERM/HUP.
# Folders (all inside ~/fightingmania; nothing outside is written):
#   program/  the program and this script                                        replaced on every run
#   data/     game data (main_flash.bin, card1.bin, ...), bios, game.toml, game EXE  sent by the .bat / push_frame_flat_data.bat
#   assets/   the VR models, art and hand list (vr_*.fmm, vr_*.fmt, vr_hands.txt)   sent by push_frame_vr_assets.bat
#   user/     saves, settings, play logs, console logs                           never touched by the copy
# Speed settings ("plain" leaves them out, so a run with and a run without can be compared): the Quest build turns these on
# by default and the desktop build does not; here each is set by its own environment variable:
#   FM573_VR_LAMPS_LITE=1 FM573_VR_DYNRES=1 FM573_VR_BAKE=1 FM573_VR_CARPET_TEX=1
# Progress goes to stderr (the screen), the report to stdout (a file on the PC).
BLIND=0; DRY=0; SECS=300; PLAIN=0; DETACH=0; COLLECT=0; STOP=0; FINISH=0; RL=0; OWN=0; NOFDM=0; MODE=""; RELFLUSH=0; ABTEST=0; FENCE=0; NOFENCE=0; REPORT=""; WAITS=""; RARGS=()
while [ $# -gt 0 ]; do
  a=$1; shift
  case "$a" in
    --dry-run) DRY=1 ;;
    --detach) DETACH=1 ;;
    --collect) COLLECT=1 ;;
    --stop) STOP=1 ;;
    --report) REPORT=$1; shift ;;
    ''|*[!0-9]*)
      ok=1; IFS=+ read -ra toks <<< "${a#--}"
      for t in "${toks[@]}"; do
        case "$t" in plain) PLAIN=1 ;; finish) FINISH=1 ;; rl) RL=1 ;; t1) RL=1; BLIND=1 ;; relflush) RELFLUSH=1 ;; t2) RELFLUSH=1; BLIND=1 ;; fence) FENCE=1 ;; t3) FENCE=1; BLIND=1 ;; abtest) ABTEST=1 ;; nofence) NOFENCE=1 ;; own) OWN=1 ;; nofdm) NOFDM=1 ;; *) ok=0 ;; esac
      done
      [ "$ok" = 1 ] || { echo "unknown argument: $a" >&2; exit 2; }
      MODE=${a#--}; RARGS+=("$a") ;;
    *) SECS=$a; WAITS=$a; RARGS+=("$a") ;;
  esac
done
[ "$SECS" -gt 0 ] 2>/dev/null || { echo "seconds must be above 0" >&2; exit 2; }
ROOT=$HOME/fightingmania
PROG=$ROOT/program; DATA=$ROOT/data; ASSETS=$ROOT/assets; USERD=$ROOT/user; LOGD=$USERD/logs
EXE=$PROG/FightingManiaVR_vr
say() { echo "$*" >&2; echo "== $*"; }
STEAMDIR="$HOME/.local/share/Steam"
CSVGLOB='perfrecording-system.generated.openxr.psxrecomp stereo.fightingmaniavr_vr-*.csv'

if [ "$STOP" = 1 ]; then
  pf="$LOGD/run.pid"
  if [ -f "$pf" ] && kill -0 "$(cat "$pf")" 2>/dev/null; then touch "$LOGD/run.stop"; kill -INT "$(cat "$pf")"; echo "SIGINT sent to the run (pid $(cat "$pf")); it writes its report and ends"; else echo "no run in progress"; fi
  exit 0
fi

if [ "$COLLECT" = 1 ]; then
  # progress goes to stderr: stdout is the tar.gz
  limit=${WAITS:-300}; limit=$((limit + 120))
  rep=$(ls -t "$LOGD"/report_*.txt 2>/dev/null | head -n 1)
  [ -n "$rep" ] || { echo "no report found in $LOGD (was the run started with --detach?)" >&2; exit 5; }
  echo "waiting for the run to end ($rep), at most $limit s; leave the app from Steam's menu to end it early" >&2
  t=0
  while ! grep -q '^RESULT ' "$rep" 2>/dev/null && [ "$t" -lt "$limit" ]; do sleep 2; t=$((t+2)); [ $((t % 30)) = 0 ] && echo "  ... $t s, still running" >&2; done
  grep -q '^RESULT ' "$rep" 2>/dev/null || echo "the run has not reported RESULT after $limit s; collecting what exists" >&2
  stamp=${rep##*/report_}; stamp=${stamp%.txt}
  mk="$LOGD/run_$stamp.marker"
  # the SteamVR recording is written when the app's session ends: wait a little for it
  csv=""
  for i in 1 2 3 4 5 6 7 8; do
    csv=$(find "$STEAMDIR" -type f -name "$CSVGLOB" -newer "$mk" -printf '%T@ %p\n' 2>/dev/null | sort -n | tail -n 1 | cut -d' ' -f2-)
    [ -n "$csv" ] && break; sleep 2
  done
  [ -n "$csv" ] || { csv=$(find "$STEAMDIR" -type f -name "$CSVGLOB" -printf '%T@ %p\n' 2>/dev/null | sort -n | tail -n 1 | cut -d' ' -f2-); [ -n "$csv" ] && echo "no CSV newer than the run's start; taking the newest match: $csv" >&2; }
  D=$(mktemp -d); mkdir "$D/run_$stamp"
  cp "$rep" "$D/run_$stamp/report.txt"
  [ -f "${rep%.txt}_stderr.txt" ] && cp "${rep%.txt}_stderr.txt" "$D/run_$stamp/report_stderr.txt"
  con="$LOGD/console_vr_$stamp.txt"
  # fallback (a run started by an older script): the newest console newer than the run's marker
  [ -f "$con" ] || { con=$(ls -t "$LOGD"/console_vr_*.txt 2>/dev/null | while IFS= read -r f; do [ "$f" -nt "$mk" ] && { echo "$f"; break; }; done); [ -n "$con" ] && echo "no console_vr_$stamp.txt; taking the newest newer than the run's marker: $con" >&2; }
  [ -n "$con" ] && [ -f "$con" ] && cp "$con" "$D/run_$stamp/console_vr.txt"
  for f in "$LOGD"/play_*.txt; do [ -f "$f" ] && [ "$f" -nt "$mk" ] && cp "$f" "$D/run_$stamp/${f##*/}"; done 2>/dev/null
  if [ -n "$csv" ]; then cp "$csv" "$D/run_$stamp/steamvr_perf.csv"; echo "$csv" > "$D/run_$stamp/steamvr_perf_source.txt"; echo "SteamVR CSV: $csv" >&2
  else echo "no SteamVR performance CSV found (is Record VR Performance on?)" >&2; fi
  ls -l "$D/run_$stamp" >&2
  tar -czf - -C "$D" "run_$stamp"
  rm -rf "$D"
  exit 0
fi

if [ "$DETACH" = 1 ] && [ "$DRY" = 0 ]; then
  mkdir -p "$LOGD"
  stamp=$(date +%Y%m%d_%H%M%S); rep="$LOGD/report_$stamp.txt"
  echo "$stamp" > "$LOGD/run.stamp"
  # the full run below, in its own session so a closed ssh login (or Ctrl+C on the PC) does not stop it
  setsid nohup bash "$0" "${RARGS[@]}" --report "$rep" > "$rep" 2> "${rep%.txt}_stderr.txt" < /dev/null &
  sleep 1
  if [ "$BLIND" = 1 ]; then echo "run started on the headset for $SECS s; report $rep" >&2
  else echo "run started on the headset for $SECS s (mode: ${MODE:-default (fence on)}); report $rep" >&2; fi
  exit 0
fi
if [ "$DRY" = 0 ]; then mkdir -p "$DATA" "$ASSETS" "$USERD" "$LOGD"; cd "$USERD" || exit 1; chmod +x "$EXE" 2>/dev/null; fi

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

say "Facts"
grep -E '^(PRETTY_NAME|VERSION_ID|BUILD_ID)=' /etc/os-release
uname -rm
(ldd --version 2>&1 | head -n 1) || true
echo "DISPLAY=$DISPLAY XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR"
echo "-- program"; ls -l --time-style=+ "$PROG"; md5sum "$EXE"
echo "-- game data folder"; ls -l --time-style=+ "$DATA"
echo "-- assets folder"; ls -l --time-style=+ "$ASSETS"
echo "-- active OpenXR runtime (read only)"
for f in "$HOME/.config/openxr/1/active_runtime.json" /etc/xdg/openxr/1/active_runtime.json; do
  [ -f "$f" ] && { echo "$f"; tr -d '\n' < "$f" | cut -c1-300; echo; break; }
done
echo "XR_RUNTIME_JSON=${XR_RUNTIME_JSON:-}"
pgrep -a -u "$(id -u)" -f 'vrserver|vrcompositor|steam$' 2>/dev/null | cut -c1-120 | head -n 6

# the data and the assets must be complete and the same as on the PC (data.md5 / assets.md5 come with the push)
ok=1
for f in main_flash.bin card1.bin cart_eeprom.bin cart_id.bin h8_response.bin m48t58.bin 700b01.22g game/game.toml game/GQ918_EAA_main.exe psxrecomp/bios/700B01.toml; do
  [ -f "$DATA/$f" ] || { echo "MISSING: $DATA/$f"; ok=0; }
done
if [ "$ok" = 1 ]; then
  ( cd "$DATA" && md5sum -c data.md5 ) > "${TMPDIR:-/tmp}/fm_data_check.txt" 2>&1 || { cat "${TMPDIR:-/tmp}/fm_data_check.txt"; ok=0; }
  [ "$ok" = 1 ] && echo "game data: all files present, checksums match the PC"
fi
if [ "$ok" != 1 ]; then
  say "STOPPED: the game data on the headset is missing or differs. Run push_frame_flat_data.bat once, then this again."
  echo "RESULT data-missing"; exit 3
fi
aok=1
[ -f "$ASSETS/assets.md5" ] || { echo "MISSING: $ASSETS/assets.md5"; aok=0; }
if [ "$aok" = 1 ]; then
  ( cd "$ASSETS" && md5sum -c assets.md5 ) > "${TMPDIR:-/tmp}/fm_assets_check.txt" 2>&1 || { cat "${TMPDIR:-/tmp}/fm_assets_check.txt"; aok=0; }
  [ "$aok" = 1 ] && echo "VR assets: all files present, checksums match the PC"
fi
if [ "$aok" != 1 ]; then
  say "STOPPED: the VR assets on the headset are missing or differ. Run push_frame_vr_assets.bat once, then this again."
  echo "RESULT assets-missing"; exit 4
fi

export FM573_VR=1 PSX_OPENXR_ENABLE=1
export FM573_DATA="$DATA" FM573_ASSETS="$ASSETS" FM573_USER="$USERD" FM573_LOG_DIR="$LOGD"
export SDL_VIDEODRIVER=x11          # the GLX binding needs the X11 video driver (F3: x11-glx-gl46)
unset XR_RUNTIME_JSON PSX_OPENXR PSX_XR_VALVE
if [ "$PLAIN" = 1 ]; then
  unset FM573_VR_LAMPS_LITE FM573_VR_DYNRES FM573_VR_BAKE FM573_VR_CARPET_TEX
  SPEED="plain (no mobile speed settings)"
else
  export FM573_VR_LAMPS_LITE=1 FM573_VR_DYNRES=1 FM573_VR_BAKE=1 FM573_VR_CARPET_TEX=1
  SPEED="mobile speed settings on (LAMPS_LITE DYNRES BAKE CARPET_TEX)"
fi
unset FM573_XR_FINISH FM573_XR_EYE_ORDER FM573_XR_RELFLUSH FM573_XR_FENCE FM573_VR_AB VK_LOADER_LAYERS_DISABLE
[ "$NOFDM" = 1 ] && export VK_LOADER_LAYERS_DISABLE='*fdm*'
[ "$FINISH" = 1 ] && export FM573_XR_FINISH=1
[ "$RELFLUSH" = 1 ] && export FM573_XR_RELFLUSH=1
[ "$FENCE" = 1 ] && export FM573_XR_FENCE=1
[ "$NOFENCE" = 1 ] && export FM573_XR_FENCE=0
[ "$ABTEST" = 1 ] && export FM573_VR_AB=30
[ "$RL" = 1 ] && export FM573_XR_EYE_ORDER=rl
# Scene settings: run A's (den, red boxing gloves, CRT 1, glow 1, ...). The player's saved vr_settings.txt is never changed: the game gets a
# per-run copy of the user folder (FM573_USER) with a pinned settings file. "own" in the mode leaves the player's own settings in force.
if [ "$OWN" = 1 ]; then
  SCENE="the player's own saved settings (own)"
else
  if [ "$DRY" = 0 ]; then
    URUN=$ROOT/user_run
    rm -rf "$URUN"; mkdir -p "$URUN"
    for f in "$USERD"/*; do [ -e "$f" ] && [ "${f##*/}" != logs ] && cp -a "$f" "$URUN/"; done
    cat > "$URUN/vr_settings.txt" <<'PIN'
floor 0.0000
light 1.0000
lamp 1.0000
blacklight 1.0000
hand 1
screen 0
crt 1
glow 1
pop_good 2
pop_combo 2
pop_depth 0
cabinet 1
pad_see 0.000
room 1
topper 1.00
card 1
cords 0
haptics 1.00
success_sound 0
PIN
    export FM573_USER="$URUN"
  fi
  SCENE="pinned to run A: den, red boxing gloves, CRT 1, glow 1, screen 0, cabinet on, cords off (a copy in $ROOT/user_run; your saved settings are untouched)"
fi
ulimit -s 65536 2>/dev/null
STAMP=$(date +%Y%m%d_%H%M%S)
# a detached run uses the stamp of its report (--report), so --collect finds console_vr_<stamp>.txt
[ -n "$REPORT" ] && { s_=${REPORT##*/report_}; s_=${s_%.txt}; [ -n "$s_" ] && STAMP=$s_; }
CON="$LOGD/console_vr_$STAMP.txt"
echo "-- environment for the game"
env | grep -E '^(FM573_|PSX_OPENXR|SDL_VIDEODRIVER|DISPLAY|VK_)' | sort
echo "-- speed: $SPEED"
echo "-- scene: $SCENE"
echo "-- test switches: mode ${MODE:-default (fence on)}; FM573_XR_FINISH=${FM573_XR_FINISH:-unset} FM573_XR_EYE_ORDER=${FM573_XR_EYE_ORDER:-unset} FM573_XR_RELFLUSH=${FM573_XR_RELFLUSH:-unset} FM573_XR_FENCE=${FM573_XR_FENCE:-unset} VK_LOADER_LAYERS_DISABLE=${VK_LOADER_LAYERS_DISABLE:-unset}"
buf=""; command -v stdbuf >/dev/null && buf="stdbuf -oL -eL"
CMD=("$EXE" --bios "$DATA/700b01.22g" --game "$DATA/game/game.toml" --renderer opengl --no-launcher)
if [ "$DRY" = 1 ]; then
  echo "-- would start (for $SECS s, SIGINT first): $buf ${CMD[*]}"
  say "Dry run: nothing was started"; echo "RESULT dry-run"; exit 0
fi

LOGDIRS=("$STEAMDIR/logs")
if [ -d "$HOME/.steam/steam/logs" ] && [ "$(readlink -f "$HOME/.steam/steam/logs")" != "$(readlink -f "$STEAMDIR/logs")" ]; then
  LOGDIRS+=("$HOME/.steam/steam/logs")
fi
TMPD=$(mktemp -d)
snap() {  # size<TAB>path of every Steam log .txt file that concerns SteamVR / OpenXR / the compositor
  local d f
  for d in "${LOGDIRS[@]}"; do
    for f in "$d"/*.txt; do
      case "${f##*/}" in *vr*|*xr*|*compositor*|*gamescope*|console_log.txt) [ -f "$f" ] && printf '%s\t%s\n' "$(stat -c %s "$f")" "$f" ;; esac
    done
  done
}
snap > "$TMPD/before.tsv"
find "$STEAMDIR" -type f -name 'perfrecording*.csv' 2>/dev/null | while IFS= read -r f; do printf '%s\t%s\n' "$(wc -l < "$f")" "$f"; done > "$TMPD/beforecsv.tsv"
touch "$TMPD/marker"; sleep 1
stampr=${REPORT##*/report_}; stampr=${stampr%.txt}
[ -n "$REPORT" ] && cp -p "$TMPD/marker" "$LOGD/run_$stampr.marker"

trap '[ -n "$REPORT" ] && ! grep -q "^RESULT " "$REPORT" 2>/dev/null && echo "RESULT aborted"' EXIT
say "Starting Fighting Mania VR for $SECS s. Put the headset on. Console: $CON"
echo "== PROGRAM OUTPUT START"
# timeout, not a bare background job (a background job of a script starts with SIGINT ignored); env --default-signal=INT then puts the default back
# for the game, so SIGINT really reaches it. timeout forwards a SIGINT it receives to the game.
envsig="env --default-signal=INT"; $envsig true 2>/dev/null || envsig=""   # older coreutils: without
timeout -s INT -k 15 "$SECS" $envsig $buf "${CMD[@]}" > "$CON" 2>&1 &
TP=$!
echo "$TP" > "$LOGD/run.pid"; rm -f "$LOGD/run.stop"
# EXIT DIAGNOSIS: read only. exit_dump <label> <seconds since the SIGINT>: the game's threads (comm, wchan, state) if it still exists.
DIAG="$TMPD/exitdiag.txt"; : > "$DIAG"
exit_dump() {
  local gp d tid
  gp=$(pgrep -P "$TP" 2>/dev/null | head -n 1)
  [ -n "$gp" ] && [ -d "/proc/$gp" ] || return 0
  {
    echo "-- $1: game pid $gp still exists $2 s after SIGINT"
    grep -E '^(State|Threads):' "/proc/$gp/status" 2>/dev/null
    for d in /proc/$gp/task/*; do
      tid=${d##*/}
      printf 'tid %s comm=%s wchan=%s stat=%s\n' "$tid" "$(cat "$d/comm" 2>/dev/null)" "$(cat "$d/wchan" 2>/dev/null)" "$(head -n 1 "$d/stat" 2>/dev/null | cut -c1-110)"
    done
  } >> "$DIAG" 2>&1
}
exit_watch() { # <label> <delay before the SIGINT>
  ( sleep "$2"; sleep 5; exit_dump "$1" 5; sleep 5; exit_dump "$1" 10 ) >/dev/null 2>&1 &
  WATCHERS+=($!)
}
WATCHERS=()
exit_watch "timer" "$SECS"
SIGINT_SENT=0
stop_game() { SIGINT_SENT=1; exit_watch "stop/exiting" 0; kill -INT "$TP" 2>/dev/null; ( sleep 15; pkill -KILL -P "$TP" 2>/dev/null; kill -KILL "$TP" 2>/dev/null ) >/dev/null 2>&1 & }
trap 'echo "-- script got a stop signal: SIGINT to the game"; stop_game' INT TERM HUP
t=0; exiting=0; stopseen=0
while kill -0 "$TP" 2>/dev/null; do
  sleep 1; t=$((t+1))
  if [ "$stopseen" = 0 ] && [ -e "$LOGD/run.stop" ]; then stopseen=1; echo "-- --stop received at about $t s: SIGINT sent by --stop"; exit_watch "--stop" 0; fi
  if [ "$exiting" = 0 ] && grep -F 'OpenXR session state -> EXITING' "$CON" >/dev/null 2>&1; then
    exiting=1; echo "-- the session reached EXITING at about $t s (left from Steam's menu): SIGINT to the game"; stop_game
  fi
done
wait "$TP"; code=$?
for w in "${WATCHERS[@]}"; do pkill -P "$w" 2>/dev/null; kill "$w" 2>/dev/null; done
echo "== PROGRAM OUTPUT END (exit code $code; 124 = stopped by the timer, which is the normal end; 130 or 0 = quit after SIGINT or by itself; 137 = killed)"
[ "$exiting" = 1 ] && echo "STOPPED BY: Steam's menu (session EXITING)"

echo "== EXIT DIAGNOSIS (game threads 5 s and 10 s after a SIGINT, only if the game was still there)"
if [ -s "$DIAG" ]; then cat "$DIAG"; else echo "(the game was gone 5 s after the SIGINT, or no SIGINT was sent: nothing to dump)"; fi
echo "== EXIT TRACE CHECK (the game's atexit / crash-trace report, written by crash_trace.c to psx_last_run_report.json in the working folder)"
for f in "$USERD/psx_last_run_report.json" "$PWD/psx_last_run_report.json"; do
  if [ -f "$f" ]; then
    if [ "$f" -nt "$TMPD/marker" ]; then echo "$f: written during this run ($(stat -c %y "$f"))"; grep -E '"(reason|exit_origin)"' "$f" | head -n 4
    else echo "$f: exists but NOT written during this run (atexit / crash trace did not run)"; fi
    break
  fi
done
[ -f "$USERD/psx_last_run_report.json" ] || [ -f "$PWD/psx_last_run_report.json" ] || echo "no psx_last_run_report.json found: the atexit / crash trace did not write one"
echo "console lines about it (signal_sigint, atexit, FATAL, exit_origin):"; grep -E 'signal_sigint|signal_sigterm|atexit|FATAL|exit_origin|crash_trace' "$CON" | head -n 10
echo "== GAME CONSOLE ($CON)"
n=$(wc -l < "$CON")
if [ "$n" -gt 3000 ]; then head -n 1500 "$CON"; echo "[... $((n-3000)) lines left out ...]"; tail -n 1500 "$CON"; else cat "$CON"; fi
echo "== FDM LINES (console lines containing fdm; VK_LOADER_LAYERS_DISABLE=${VK_LOADER_LAYERS_DISABLE:-unset})"
grep -i fdm "$CON" | head -n 40
echo "== KEY LINES"
grep -E 'GL GPU pipeline ready|OpenGL context created|falling back to software|GL context creation failed|GL pipeline init failed|MakeCurrent failed|OpenXR|XR hitch|play log|FM573|fm_vr' "$CON" | head -n 80
echo "== PLAY LOGS of this run"
for f in "$LOGD"/play_*.txt; do
  [ -f "$f" ] && [ "$f" -nt "$TMPD/marker" ] || continue
  echo "--- $f ($(wc -l < "$f") lines)"
  head -n 40 "$f"
  echo "--- lines with PERF / DYNRES / REFRESH / SESSION (last 60)"
  grep -E 'PERF|DYNRES|REFRESH|SESSION|LAMPS|BAKE|CARPET|HAND|^ *[0-9.]+ +f[0-9]+ +AB ' "$f" | tail -n 60
done 2>/dev/null

# RATE: the newest Steam performance recording newer than the start: median fps and the refresh column.
f=$(find "$STEAMDIR" -type f -name "$CSVGLOB" -newer "$TMPD/marker" -printf '%T@ %p\n' 2>/dev/null | sort -n | tail -n 1 | cut -d' ' -f2-)
if [ -n "$f" ]; then
  old=$(awk -F'\t' -v p="$f" '$2==p {print $1; exit}' "$TMPD/beforecsv.tsv"); old=${old:-0}
  { grep -m1 '^ *timestamp' "$f"; tail -n +$((old + 1)) "$f" | grep -v '^ *timestamp'; } | tr -d '\r"' | awk -F, '
    NR==1 { for (i=1;i<=NF;i++) { h=$i; gsub(/^ +| +$/,"",h); c[h]=i } next }
    ("fps" in c) { a[++n]=$c["fps"]+0; if ("refresh(Hz)" in c) r=$c["refresh(Hz)"]+0 }
    END { if (n==0) { print "RATE: no rows in " FILENAME; exit }
          m=asort(a); printf "RATE: %d rows, fps median %.1f min %.1f max %.1f, refresh column %s Hz\n", n, a[int((m+1)/2)], a[1], a[m], (r?r:"?") }' | while IFS= read -r l; do say "$l"; done
  echo "(csv: $f)"
else
  say "RATE: no new Steam performance recording (turn on Record VR Performance in SteamVR settings); the play log's PERF lines have the fps"
fi

say "Waiting 10 s for SteamVR to write its logs"
sleep 10
CAP=300
echo "-- new text of the Steam VR / compositor logs that grew (each capped at $CAP lines: first half and last half)"
while IFS=$'\t' read -r size path; do
  old=$(awk -F'\t' -v p="$path" '$2==p {print $1; exit}' "$TMPD/before.tsv"); old=${old:-0}
  [ "$size" -lt "$old" ] && old=0
  [ "$size" -gt "$old" ] || continue
  echo "======== LOG $path (new bytes $old to $size) ========"
  tail -c +$((old + 1)) "$path" > "$TMPD/part.txt"
  n=$(wc -l < "$TMPD/part.txt")
  if [ "$n" -gt "$CAP" ]; then head -n $((CAP / 2)) "$TMPD/part.txt"; echo "... $((n - CAP)) lines cut ..."; tail -n $((CAP / 2)) "$TMPD/part.txt"; else cat "$TMPD/part.txt"; fi
  echo "======== END $path ========"
done < <(snap)
rm -rf "$TMPD"
echo "RESULT finished exit=$code"
say "Finished (exit $code)"
exit 0
