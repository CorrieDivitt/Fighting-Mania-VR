# Common commands

Run in a Windows Command Prompt. The local project folder is `F:\FightingMania` (MAME 0.289 in `tools\mame`, game files in `tools\gamefiles`, work files in `work`).

## Playing in MAME

| Command | What it does |
| --- | --- |
| `cd /d F:\FightingMania\tools\mame` | Go to the MAME folder (do this first) |
| `mame.exe fghtmn -window` | Play Fighting Mania (EAA) in a window; no sound in stock MAME |
| `mame\fm_sound.bat` (from this repo) | Play with sound: MAME plus the two in-memory sound patches; a debugger window opens too |

## Traces (MAME debugger scripts in `mame/debugscripts`)

MAME overwrites `error.log` on every `-log` run, so rename the old one first:

```
ren error.log error_old.log
```

| Command | What it does |
| --- | --- |
| `mame.exe fghtmn -window -log -debug -debugscript spu_watch4.txt` | Bank trace: every write to the bank register 0x1F500000 |
| `mame.exe fghtmn -window -log -debug -debugscript <repo>\mame\debugscripts\sound_trace.txt` | Sound trace 1: sound init, music requests, card reads, sound flags |
| `findstr /n "sound_init bgm_ card_ g_sound g_bgm" error.log` | Filter sound trace 1 |
| `mame.exe fghtmn -window -log -debug -debugscript <repo>\mame\debugscripts\sound_trace2.txt` | Sound trace 2: SPU IRQ setup, IRQ callback, sound tick, SPU IRQ registers |
| `findstr /n "spu_irq sound_tick bgm_state IRQADDR card_" error.log` | Filter sound trace 2 |
| `mame.exe fghtmn -window -log -debug -debugscript <repo>\mame\debugscripts\sound_trace3.txt` | Sound trace 3: interrupt mask writes, non-vblank interrupt acks, SPU kicks |
| `findstr /n "I_MASK I_STAT spu_kick spu_irq" error.log` | Filter sound trace 3 |
| `mame.exe fghtmn -window -log -debug -debugscript <repo>\mame\debugscripts\sound_fix_trace.txt` | Sound patch 1 plus logging of music requests, card reads, stream state |
| `findstr /n "patched bgm_ card_ g_stream SPU" error.log` | Filter the sound-fix trace |
| `mame.exe fghtmn -window -log -debug -debugscript <repo>\mame\debugscripts\sound_fix_test2.txt` | Both sound patches (what `fm_sound.bat` runs) |

## Analysis

| Command | What it does |
| --- | --- |
| `pip install capstone` | One-time: the disassembler the scanner uses |
| `python analysis\scan573.py F:\FightingMania\work\GQ918_EAA_main.exe scan_out` | Re-run the hardware-access scanner; writes `hwsummary.txt`, `hwrefs.tsv`, `hwconsts.tsv`, `funcs.txt`, `disasm.txt` |

## runtime573 (run from the repo folder; needs CMake and a C compiler)

| Command | What it does |
| --- | --- |
| `cmake -S runtime573 -B build/runtime573` | Configure the 573 hardware library and its tests |
| `cmake --build build/runtime573` | Build them |
| `ctest --test-dir build/runtime573 -C Debug --output-on-failure` | Run the unit tests (`-C Debug` is needed with Visual Studio; use `-C Release` for a Release build) |
| `cmake -S runtime573 -B build/runtime573 -DFM_EXE=F:/FightingMania/work/GQ918_EAA_main.exe -DFM_CART_EEPROM=F:/FightingMania/work/cart/gq918eaa.u1 -DFM_CART_ID=F:/FightingMania/work/cart/gq918eaa.u6` | Also register the test that runs the game's own hardware routines (needs files from your dump) |

## Shortcuts (double-click in F:\FightingMania)

| File | What it does |
| --- | --- |
| `build_fm.bat` | Rebuilds FightingManiaVR.exe with the cmake-clang-v1 pack; output in `work\r6\build_vr_log.txt`, says OK or FAILED and waits for a key |
| `play_vr.bat` | Starts the game in VR (start Quest Link, Air Link, SteamVR or Virtual Desktop first) |
| `play_flat.bat` | Starts the game in a normal window |
| `build_pm2.bat` | Punch Mania 2: recompiles its program if `game_pm2\generated` is empty (add `regen` to force it), configures `build\port_pm2` with `-DFM_GAME=pm2` and builds `PunchMania2VR.exe`; logs in `work\pm2` |
| `play_vr_games.bat` (or `play_vr_games.bat pm2` / `fm`) | Both games in VR with the switch: starts the game played last; in the headset, pause menu > GAME > PLAY <the other game>, pressed twice, closes this game and starts the other. Choice in `work\game_choice.txt` |
| `play_pm2_vr.bat` | Starts Punch Mania 2 in PC VR (models from `repo\data573`, its own settings and RTC in `repo\data573_pm2`); console in `repo\logs\console_pm2_vr.txt` |
| `play_pm2_flat.bat` | Starts Punch Mania 2 in a normal window from `repo\data573_pm2`; console in `repo\logs\console_pm2.txt` |
| `setup_pm2_test.bat` | Runs setup for Punch Mania 2 (`--game pm2`: pnchmn2.zip, sys573.zip, a09jaa02.chd) into `work\setup_test_pm2` |
| `.\mame.exe pnchmn2 -window -nothrottle` (in `tools\mame`, PowerShell) | Punch Mania 2 in MAME: installs from the disc, then F3 to reset |
| `set FM573_FAST_BOOT_FRAMES=6000` | How many frames the fast boot lasts (default 2850, Fighting Mania's boot) |
| `setup_test.bat` | First-launch setup test (t704): `FightingManiaVR-setup.exe` checks the MAME files in `tools\gamefiles` and writes the game data into `work\setup_test`, then boots the game in a flat window from that folder only |
| `build\port\FightingManiaVR-setup.exe <MAME folder> <output folder>` | The setup tool by hand (from `repo`, pack on PATH); `--verify <folder>` re-checks a finished setup |
| `play_launcher_test.bat` | The release flow: setup's folder picker first if `work\setup_gui_test` has no game data (pick your MAME folder or any file in it), then the launcher with the game data in place of a disc; mod "Marquee Image" = your own sign picture; then Play |
| `build\port\FightingManiaVR-setup.exe` (no arguments) | Folder picker; writes the game data into `%FM573_DATA%` (else `user\data` beside the exe) |
| `set FM573_VR_TOPPER_IMAGE=C:\path\picture.jpg` | Your own marquee (POP topper) picture for one run (PNG, JPEG or WebP; cropped to 2.8 : 1) |
| `set FM573_FREE_PLAY=0` | Coins instead of free play for one run (normally the pause menu: GAME > FREE PLAY, on by default) |
| `play_release_test.bat` | VR in the release folder layout: game data from `work\setup_test`, models from `work\assets_test` (what the release ships, no photo art), settings / RTC (scores) / logs in `work\user_test` (starts empty, so the first run shows the new-player defaults) |
| `set FM573_ASSETS=` / `FM573_USER=` / `FM573_LOG_DIR=` | Where the shipped models, the player's own files and the play logs live (each defaults to the data folder) |
| `play_rtc_test.bat A` (or `B`) | Release RTC test (2026-11-22): boots in a flat window with a blanked RTC/NVRAM from `work\rtc_test\A` (all zeros) or `B` (install header only); `data573` is untouched; console in `repo\logs\console_rtc_A.txt` / `_B.txt` |
| `play_vr_test.bat` | Play test: VR with the performance monitor on; the console output goes to `repo\logs\console_last.txt` (the one before to `console_prev.txt`) and the runtime's end-of-run report is copied to `repo\logs\run_report_last.json` when the game closes |
| `play_vr_bench.bat` | Glove benchmark: like play_vr_test.bat, but the hands cycle by themselves (every option, then none) for 6 s each and the GPU/CPU time of each goes to the play log as BENCH lines. Hold both controllers in front of you, look at the cabinet and stand still; it stops by itself after two rounds (about 90 s) and your own hand comes back |
| `play_vr_ab.bat` | A/B test of the runtime's mirror-vsync fix: like play_vr_test.bat, but FIX (desktop mirror without vsync) and OLD (with vsync) switch every 30 s; the monitor shows AB FIX / AB OLD; play 5 minutes or more; the comparison prints at the end. In any VR run with the performance monitor on, touching its screen with a glove switches by hand |
| `build_fm_census.bat` | One-off: builds a second copy of the game with the runtime's debug tools into `build\port_dbg` (as long as a first build), needed by play_vr_census.bat |
| `play_vr_census.bat` | The play test plus a second window that records what the game draws (30 shots, one every 4 s, into `repo\logs\census`), for finding sprites to pop out of the screen. Coin up, autoplay on, let it play 2 minutes |
| `play_vr_smooth.bat` | The play test with the game's textures filtered smooth (`PSX_TEXTURE_FILTER=1`) instead of sharp pixels, to compare |

Pasting several command lines into Command Prompt at once runs them one after another; a line with `> file` prints nothing while it runs, so it can look as if nothing happened. The batch files avoid that.

## VR models and preview

```bat
python tools\make_vr_models.py --src F:\FightingMania\work\models --out data573
```

Converts the downloads in `work\models` into the meshes the VR cabinet loads: the Thingiverse pad STLs into `data573\vr_pad_shell.fmm` and `vr_pad_led.fmm`, and the Sketchfab glove (`work\models\gloves\scene.gltf` + `scene.bin`) into `data573\vr_glove.fmm`. Run once, or again if a download changes. Glove options if another model is used: `--glove <file>`, `--glove-forward +x`, `--glove-thumb +z`, `--glove-right`.

```bat
python tools\make_vr_art.py --src "F:\FightingMania\work\cabinet art" --out data573
```

```bat
python tools\make_vr_hands.py --src F:\FightingMania\work\models --out data573
```

Converts the extra hand and glove models in `work\models` (folders `realistic`, `glovewarm`, `humandark`, `hulkhands`: scene.gltf + scene.bin + textures) into `data573\vr_hand_<name>.fmm` and the list `vr_hands.txt`, with their colours baked in. Needs Pillow. They are other people's models (CC BY 4.0, credits in the script and port/README.md): never commit them. Cycle through them in the headset with the hand panel beside the room light slider.

Turns your photos of the cabinet's artwork into textures: `mqrquee.jpg` (the POP topper sign) into `data573\vr_art_topper.fmt`, and `cabinetinstruction.png` (the "how to play" card, straightened from the slanted photo) into `data573\vr_art_card.fmt`. Needs Pillow (`pip install pillow`). Konami's artwork: never commit it (data573 is git-ignored). Without these files there is no topper and the panel under the monitor stays plain yellow.

In the headset:

| Do this | What it does |
| --- | --- |
| Hold both grip buttons and move your hands up or down | Moves the floor and cabinet up or down with your hands; let go to leave them there |
| Push the knob on the plate at the cabinet's right side up or down with a glove | Brightens or dims the room lights |
| Push the knob on the plate at the cabinet's left side (red) up or down | Brightens or dims the pad lamps |
| Hold the left stick pressed in for one second | Recentre: the cabinet comes to stand in front of you (stand up straight) |
| Punch a pad | The pad swings back on its hinge; a real punch or a firm push is a hit, a light tap only moves it |

The floor height and both sliders are remembered in `data573\vr_settings.txt`; delete that file to go back to the defaults.

VR settings (type before `play_vr.bat` in the same Command Prompt, or add to the batch file; when set they win over the remembered values):

| Command | What it does |
| --- | --- |
| `set FM573_VR_FLOOR=0.10` | Start with the VR floor raised (+) or lowered (-) this many metres |
| `set FM573_VR_HEIGHT=1.55` | Your eye height in metres: the floor is put this far below your head at the start (default 1.65) |
| `set FM573_VR_HEADSET_FLOOR=1` | Use the headset's own floor level instead (off by default: it came out very low through Virtual Desktop, tracker t709) |
| `set FM573_VR_STAND=0.45` | How far your head starts from the cabinet's front, in metres (default 0.40) |
| `set FM573_VR_LIGHT=1.5` | Room light level at the start, 0 (black room) to 3 (default 1) |
| `set FM573_VR_GLOVE_PITCH=-15` | Tip the gloves down (-) or up (+) in degrees if they do not line up with your fists (default 0) |
| `set FM573_VR_LAMP=1.5` | Pad lamp brightness at the start, 0 to 2 (default 1) |
| `set FM573_VR_PAD_SNAP=1` | Old pad rule for comparison: a glove touching a pad is a full punch, no hinge physics |
| `set FM573_PAD_SPEED=200` | How fast the motors swing the pads, in game units per second (a full swing is 100 units). Default 120, measured from video of a real cabinet; 200 is the old speed (MAME's guess). Works in VR and flat |
| `set FM573_VR_PAD_FLEX=2` | How much a pad eases in and overshoots when its motor starts and stops: 0 none, 1 default, up to 4 |
| `set FM573_VR_GLOVES=red` | (old) Start with the red boxing gloves; same as FM573_VR_HAND=1 |
| `set FM573_VR_HAPTICS=0.5` | Controller vibration strength: 0 off to 1 full (default 1) |
| `set FM573_VR_SUCCESS_SOUND=1` | Turn on the bright success sound when the game takes a hit on a lit pad (default off; `=0` or unset = off) |
| `set FM573_VR_SFX=1.5` | Volume of the cabinet's own sounds (punch thuds, pad clacks, button clicks): 0 off to 2 (default 1) |
| `set FM573_VR_ROOM=arcade` | The neon arcade room instead of the den (the cosy games room with the arcade carpet and pot lights, default) |
| `set FM573_VR_SCRRING=1` / `set FM573_VR_DYNPERIOD=1` / `set FM573_VR_CULL=1` | The speed switches for one run (pause menu, GRAPHICS, SPEED FIXES turns all four on; a set variable wins, `=0` forces off): screen-light read-back that never waits; dynamic resolution takes the frame time from the refresh rate; parts outside the view are not drawn |
| `set FM573_VR_ONEDRAW=1` | The fourth speed switch: a lit box, cylinder or prism under 0.6 m is one draw call, not one per light chunk |
| `set FM573_IDLE_SKIP=1` / `=0` | The game's wait for the next video frame is jumped over (audited sites only, both games); part of SPEED FIXES, the variable wins. Prints `[fm573] idle skip on: ...` |
| `FM573_REPORT_DIR` | Quest only, set by the activity: the app's `import` folder that players and adb can see, where SPEED_REPORT.txt goes. Unset: no report |
| `FM573_TEST_MODEL=Quest 2` | Quest only (env.txt, testing): treat the headset as this model for the once-only Quest 2 default (preset LOWEST). The default is marked in vr_settings.txt as `gfx_default 1`; remove that line to get it again |
| file `import/LIGHT_TEST.txt` | Quest only, works on the release build: at the next start the marker is deleted and that one run measures what the extra lights cost (it sets `FM573_LIGHT_TEST=1`). Once the game runs, with the menu shut: 8 rounds of 4 s each of all on, marquee off, all off, at a fixed eye scale, about 100 s. The performance monitor shows `LIGHT TEST 3/8 B` and then `LIGHT TEST DONE`; the result (`LIGHT TEST ...` lines) is in the play log and SPEED_REPORT.txt. The settings are not changed. Opening the menu pauses it and the round is done again |
| file `import/SEND_LOGS.txt` | Quest only: at the next start the two console files and the newest 4 play logs are copied to `import/logs` (20 MB at most) and the marker is deleted. Works on the release build |
| `set FM573_SPEED_REPORT=0` | Quest only (env.txt): no SPEED_REPORT.txt. On by default: one line per 10 s of play in the `import` folder, last 15 minutes, the session before as SPEED_REPORT_PREVIOUS.txt. A line marked `menu open` leaves the paused time out of game %; `starting` is the fast-forwarded start |
| `set FM573_VR_BLACKLIGHT=0.5` | How strongly the carpet (and in the arcade room the wall patterns) glow under the blacklight: 0 off, 1 normal (default), up to 1.4. Normally set in the headset with the violet slider beside the pad lamp slider; this wins over the saved value |
| `set FM573_VR_TOPPER=0` | The lit POP topper sign on top of the cabinet: 0 hides it, 1 normal (default), up to 2 brighter. Needs `data573\vr_art_topper.fmt` |
| `set FM573_VR_CARD=0` | Hide the instruction card under the monitor (default 1 = shown, if `data573\vr_art_card.fmt` is there) |
| `set FM573_VR_HAND=3` | Start with this hand (0 black boxing gloves, 1 red, then the order of vr_hands.txt); normally chosen on the hand panel and remembered |
| `python tools\analyse_play_log.py` | Summarise the newest play log in `logs` (or give a log's path): frame rate, late frames, CPU/GPU per hand, the benchmark, punches, hits, misses, reaction times, markers |
| `python tools\analyse_play_log.py --compare logs\play_A.txt=fix logs\play_B.txt=old` | Put play logs side by side (the label after `=` is optional; a log with A/B switches gives a column per mode). `--skip 30` leaves out the first 30 s (default 20) |
| `set FM573_SKIP_WARNINGS=0` | Turn off "Start skips the warning screens" (the copyright warning in the attract loop, the safety pages after Start) |
| `set FM573_VR_SCREEN=1` / `set FM573_VR_CRT=2` / `set FM573_VR_GLOW=0` | Picture settings for one run (normally the three buttons on the far-right plate): screen 0 monitor, 1 big, 2 big and close, 3 floating (no cabinet), 4 wall (floating size), 5 projector on the back wall (no cabinet); CRT look 0 off, 1 subtle, 2 strong; screen glow 0 off, 1 soft, 2 full |
| `set FM573_VR_POP_GOOD=1` / `set FM573_VR_POP_COMBO=0` | Pop-out for one run (normally the GOOD and COMBO buttons on the far-left POP plate): 0 off, 1 copy (on the screen and popped out), 2 move (only popped out, the default) |
| `python tools\census_sheet.py 12` | Contact sheet of every sprite in census shot 12 (logs\census\sheet_012.png) |
| `python tools\gpu_census.py --shots 40 --every 3` | Record what the game draws while it runs (what play_vr_census.bat starts) |
| `set FM573_LOG=0` | No play log (default: one file per session, `repo\logs\play_YYYYMMDD_HHMMSS.txt`) |
| `set FM573_LOG_DIR=F:\FightingMania\work\logs` | Put the play logs in another folder |
| `set FM573_VR_PERF=1` | Show the performance monitor from the start (normally: hold B for a second to show or hide it; remembered) |
| `set FM573_VR_CORDS=1` | Show the glove cords (default 0 = off, until the options menu) |
| `set FM573_VR_CORD_LEN=2.0` | Length of each glove cord in metres, 0.8 to 3 (default 1.6) |
| `set FM573_VR_MARQUEE_LIGHT=2` | How much coloured light the marquee throws on the bars, bezel and gloves: 0 none, 1 normal (default), up to 4 |
| `set FM573_VR_DOT=1` | Fix the marquee display if it is wrong: 1 mirrors it left to right, 2 turns it upside down, 4 swaps red and green; add them together (5 = mirrored and colours swapped) |

Virtual Desktop: Streaming -> **Track Controllers** must be on, or the game gets no controllers.

```sh
# repo root; data573 is copied because some paths write vr_settings.txt there
cp -r data573 /tmp/data573_pv
gcc -std=gnu99 -O1 -o /tmp/vr_preview tools/vr_preview.c port/fm_vr.c port/fm_vr_model.c port/fm_sfx.c -Iport -Iruntime573/include -Ipsxrecomp/runtime/include $(sdl2-config --cflags --libs) -lGL -lm -Wl,--wrap=glDrawArrays,--wrap=glDrawElements,--wrap=SDL_GL_GetProcAddress
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy FM573_LOG_DIR=/tmp/pv_logs FM573_DATA=/tmp/data573_pv /tmp/vr_preview /tmp/pv 1.0 05 1
```

Linux or WSL only (development; needs `libsdl2-dev`); each view also prints `COUNT view N: draws, triangles` (one eye) split by shader program. `FM573_VR_ROOM=den|arcade|plain|void` picks the room, `FM573_VR_MENU_OPEN=10` opens the pause menu's GRAPHICS page (add `-DFM_VR_QUEST_MENU` to the compile line for its two Quest lines), `FM573_VR_LAMPS_LITE=1 FM573_VR_BAKE=1 FM573_VR_CARPET_TEX=1` give the Quest's defaults for those; without a display, the offscreen driver as above: draws the VR scene with no headset to `/tmp/pv_0.ppm` ... `_19.ppm` (player's eye, front right, into the recess, control panel, left side, marquee, the room, looking down at the gloves, a pad close up, the two sliders, the back of a pad, the POP topper, the instruction card, the whole machine). Arguments: output prefix, pad extension 0 to 1, lamp byte in hex (bits 0-5 pads, 40 Start, 80 Select), 1 to add the gloves (left on Start, right on the top right pad), 1 to run the self-test of the grip and slider controls instead (point `FM573_DATA` at a scratch copy of the .fmm files: it writes `vr_settings.txt` there).

## fm-runtime (the recompiled game; full steps in port/README.md)

Build commands run in the MSYS2 MINGW64 shell from `/f/FightingMania/repo`.

| Command | What it does |
| --- | --- |
| `git pull` then `git submodule update --init --recursive` | Get the latest game repo and the pinned psxrecomp573 and recomp-ui |
| `(cd psxrecomp && tools/regen_bios.sh --config bios/700B01.toml)` | Regenerate the recompiled 700B01 BIOS C |
| `(cd game && ../psxrecomp/recompiler/build/psxrecomp-game --config game.toml --project-root ../psxrecomp)` | Regenerate the recompiled game C (380 files in game/generated) |
| `cmake --build build/port --target fm-runtime` | Build FightingManiaVR.exe |
| `./build/port/FightingManiaVR.exe --bios psxrecomp/bios/700b01.22g --game game/game.toml --renderer opengl --no-launcher` | Play (keys: 5 coin, 1 start, arrows select, F2 test, W S X / O L . pads) |
| `PSX_DEBUG_SERVER=1 ./build/port/FightingManiaVR.exe ... --headless` | Run without a window, unthrottled, with the debug server on port 4370 |
| `FM573_SCRIPT="3400:coin,3406:-,3430:coin,3436:-,3700:start,3706:-" ./build/port/FightingManiaVR.exe ...` | Coin up and start with no keyboard (frame:inputs timeline) |
| `python psxrecomp/tools/raw_tcp.py 4370 mod_cmd name=fm573 args=status` | Held inputs, lamps, pad positions and motors |
| `python psxrecomp/tools/raw_tcp.py 4370 mod_cmd name=fm573 "args=tap lt 8"` | Punch the left top pad for 8 frames |
| `python psxrecomp/tools/raw_tcp.py 4370 spu_status` | SPU state: IRQ address and flag, audio frames that were not silent |
| `python psxrecomp/tools/raw_tcp.py 4370 audio_wav path=fight.wav count=1323000` | Save the last 30 s of SPU output as a WAV |
| `python psxrecomp/tools/raw_tcp.py 4370 quit` | Quit; the run report psx_last_run_report.json (interp_detail = what ran interpreted) is written in the working folder |

## Sound comparison in MAME

| Command | What it does |
| --- | --- |
| `mame.exe fghtmn -bios dsem2 -window -debug -debugscript F:\FightingMania\repo\mame\debugscripts\sound_fix_test2.txt` | Fighting Mania on the 700B01 BIOS (`dsem2`, the BIOS fm-runtime uses; the default `std` is 700A01) with both sound patches, for an A/B against fm-runtime. Stock MAME is silent |

- `set FM573_VR_POP_DEPTH=0..4`: general depth (every layer the game draws, each a step in front of the last): 0 off, 1-4 = 20/40/60/80 mm between layers. Same as the DEPTH button on the POP plate.
- `set FM573_VR_PAD_SEE=0..1`: pads see-through for one run (0 solid, 1 most see-through). Normally the PADS slider on the far-right plate.
- `set FM573_VR_CABINET=0` / `=1`: cabinet off or on for one run, in any screen mode. Normally the CABINET button on the picture plate.
- Left Menu button in the headset: the pause menu (pauses the game; sticks choose and change, A select, B back). Every setting is there and saved.
- `set FM573_VR_PLATE_R=0.80`: option plates' distance round the player for one run (0.5-1.5 m). Normally PLACE AND COMFORT > PLATES DISTANCE in the menu.
- `set FM573_VR_MENU_OPEN=0`: (testing) open the pause menu at start on that page.
- `set FM573_VR_PLATE_ANGLE=45`: where the option plates start round the player for one run (30-140 degrees from straight ahead). Normally PLACE AND COMFORT > PLATES AROUND YOU.
