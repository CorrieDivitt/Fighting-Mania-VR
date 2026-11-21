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

Pasting several command lines into Command Prompt at once runs them one after another; a line with `> file` prints nothing while it runs, so it can look as if nothing happened. The batch files avoid that.

## VR models and preview

```bat
python tools\make_vr_models.py --src F:\FightingMania\work\models --out data573
```

Converts the Thingiverse pad STLs into `data573\vr_pad_shell.fmm` and `vr_pad_led.fmm`, which the VR cabinet loads. Run once, or again if the STLs change.

```sh
gcc -std=gnu99 -O1 -o /tmp/vr_preview tools/vr_preview.c port/fm_vr.c -Iport -Iruntime573/include -Ipsxrecomp/runtime/include $(sdl2-config --cflags --libs) -lGL -lm
FM573_DATA=data573 /tmp/vr_preview /tmp/pv 1.0 05
```

Linux only (development): draws the VR cabinet with no headset to `/tmp/pv_0.ppm` ... `_3.ppm`. Arguments: output prefix, pad extension 0 to 1, lamp byte in hex (bits 0-5 pads, 40 Start, 80 Select).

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
