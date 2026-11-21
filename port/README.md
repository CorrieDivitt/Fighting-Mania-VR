# port/ — building and running Fighting Mania on psxrecomp573

`fm-runtime` (FightingManiaVR.exe) links four things:
- the recompiled Konami System 573 BIOS 700B01
- the recompiled Fighting Mania program
- runtime573, the 573 board hardware
- the psxrecomp573 runtime

The BIOS boots the game from the onboard flash, as a real cabinet does. There is no disc.

Status (2026-11-20, R6): it boots, takes coins, and plays full fights from the keyboard, with music, voices and effects. It runs on the software and OpenGL renderers. Vulkan does not support the 573's 2 MB VRAM yet, and a 2 MB build stops if it is selected.

## What you supply (never committed)

| File | From | Used for |
| --- | --- | --- |
| `psxrecomp/bios/700b01.22g` | MAME `sys573.zip` | the BIOS recompile and the runtime |
| `game/GQ918_EAA_main.exe` | `work\GQ918_EAA_main.exe` (PS-X EXE at flash offset 0x24) | the game recompile |
| `data573/` | `tools/make_573_data.py` | the flash, PC card, RTC, cartridge and H8 data the board loads at run time |

## Tools (Windows)

Build with the retcomm **cmake-clang-v1** toolchain pack (llvm-mingw clang, CMake, Ninja, SDL3, zlib). If it is installed it lives in `%USERPROFILE%\.local\share\retcomm\toolchains\cmake-clang-v1\latest`. Do not build with a separately installed LLVM (`C:\Program Files\LLVM`): it targets the MSVC ABI, its link of the recompiler fails with "duplicate resource: type MANIFEST", and the pack's SDL3 headers do not compile with it.

Open a Command Prompt and load the pack first. Do this in every new window:

```bat
call %USERPROFILE%\.local\share\retcomm\toolchains\cmake-clang-v1\latest\env.bat
set "PATH=%RETCOMM_TOOLCHAIN_DIR%\bin;%RETCOMM_TOOLCHAIN_DIR%\busybox\bin;%PATH%"
```

The second line adds the pack's busybox (bash, sed) so the bash helper script runs.

## One-time setup (Command Prompt)

```bat
cd /d F:\FightingMania\repo
git pull
git submodule update --init --recursive
copy F:\FightingMania\work\GQ918_EAA_main.exe game\
python tools\make_573_data.py --nvram F:\FightingMania\tools\mame\nvram\fghtmn --zip F:\FightingMania\tools\gamefiles\fghtmn.zip --bios-zip F:\FightingMania\tools\gamefiles\sys573.zip --out data573
tar -xf F:\FightingMania\tools\gamefiles\sys573.zip -C psxrecomp\bios 700b01.22g
```

The exe looks for the board data in `repo\data573` (the path is built in at configure time), or in the folder named by the `FM573_DATA` environment variable. If you already have the files in `F:\FightingMania\work\data573`, `xcopy /e /i F:\FightingMania\work\data573 data573` does the same as the python line.

## Generate the C, then build (same Command Prompt, pack loaded)

```bat
cd /d F:\FightingMania\repo
cmake -S psxrecomp\recompiler -B psxrecomp\recompiler\build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build psxrecomp\recompiler\build --target psxrecomp-bios psxrecomp-game
cd psxrecomp
bash tools/regen_bios.sh --config bios/700B01.toml
cd ..\game
..\psxrecomp\recompiler\build\psxrecomp-game.exe --config game.toml --project-root ..\psxrecomp
cd ..
cmake -S port -B build\port -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build\port --target fm-runtime
```

If a build folder was ever configured with another compiler, delete it first (`rmdir /s /q psxrecomp\recompiler\build build\port`): CMake keeps the compiler it found the first time.

The first configure of `port` downloads libwebp. The game is about 13 million lines of generated C in 380 files, so the last step takes a while the first time.

## Run

```bat
build\port\FightingManiaVR.exe --bios psxrecomp\bios\700b01.22g --game game\game.toml --renderer opengl --no-launcher
```

Use `--renderer software` if OpenGL gives trouble.

The BIOS boot and the game's flash check ("CHECKING... %") take about 2,850 frames (47 s at normal speed). The game fast-forwards through them by itself, as if you held Tab, and stops at the title screen or when you insert a coin; set `FM573_FAST_BOOT=0` to watch it at normal speed. Coins are ignored until the title screen appears. You can also hold Tab at any time to fast-forward.

## Keyboard

| Key | Cabinet |
| --- | --- |
| 5 | Coin (two coins = one credit at the default settings) |
| 1 | Start |
| Left / Right arrows | Select L / Select R |
| F2 | Test (operator menu: Select moves, Start picks) |
| 9 | Service |
| W, S, X (numpad 7, 4, 1) | Left pads: top, middle, bottom |
| O, L, . (numpad 9, 6, 3) | Right pads: top, middle, bottom |

A pad key is a punch: it holds that pad at rest for at least 0.1 s, long enough for the game's 2-4 frame read. Punch a pad while it is lit. The lit pads show in the top-left corner of the window ("Lit: LT RM"), since there is no cabinet to look at. Keys only count while the game window has focus.

The runtime's own hotkeys stay as they were: Tab fast-forward, F fps readout, F5 to F10 save states and menus, numpad + and - volume.

## VR (R7)

Configure once with OpenXR (the first configure downloads the OpenXR SDK), build, then start with VR turned on. A PC VR runtime must be active (Quest Link / Air Link, SteamVR or Virtual Desktop):

```bat
cmake -S port -B build\port -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSX_OPENXR=ON
cmake --build build\port --target fm-runtime > F:\FightingMania\work\r6\build_log.txt 2>&1
set PSX_OPENXR_ENABLE=1
set FM573_VR=1
build\port\FightingManiaVR.exe --bios psxrecomp\bios\700b01.22g --game game\game.toml --renderer opengl --no-launcher
```

- Stand where you want to play and put the headset on before the game starts: the cabinet's front appears about 0.45 m in front of where your head is when the session starts, facing the way you face.
- The cabinet is at the real machine's size (870 x 1,240 x 1,905 mm, from Konami's manual). The monitor shows the game; the six pads rest folded against the side walls and swing out on their hinges to face you as the game drives them; a pad's window glows red when its lamp is on. Punch a swung-out pad with a glove.
- Start (round, green when lit) and the two Select arrows (amber when lit) sit on the shelf below the pads. Touch one with a glove to press it.
- Pad model: run `python tools\make_vr_models.py --src F:\FightingMania\work\models --out data573` once on the Thingiverse STLs (jencolr, thing:6893886, CC BY-SA). Without `data573\vr_pad_shell.fmm` the pads are plain blocks.
- If the floor is at the wrong height, set `FM573_VR_HEIGHT` to your eye height in metres before starting (default 1.65).
- A controller buzzes when your fist lands on a pad: strongly on a lit pad, lightly on any other.
- Touch controllers: **Y** = coin, **A** = Start, push **either stick left** = Select L, **either stick right** = Select R, **click the right stick** = Test (operator menu). The keyboard keys still work.
- Lights under the shelf, left and right, show each controller's state: green = tracked, yellow = not in view, orange = not active, red = session not focused.

## Testing without a keyboard

- `FM573_SCRIPT` holds inputs on a 60 Hz guest-frame timeline: `"3400:coin,3406:-,3430:coin,3436:-,3700:start,3706:-"`. Each entry sets exactly the held inputs from that frame on; `-` releases everything. Inputs: `coin start test service sell selr lt lm lb rt rm rb`, joined with `+`.
- With `PSX_DEBUG_SERVER=1`, the debug server on port 4370 takes `{"cmd":"mod_cmd","name":"fm573","args":"..."}` with args `status`, `lamps [index]` (lamp and motor changes with their frames), `hold <inputs>` or `tap <inputs> [frames]`.

## Notes

- Add `--headless` to run without a window. Headless runs are not frame-limited (about five times real speed). Release builds open the TCP debug server on port 4370 only with `PSX_DEBUG_SERVER=1`. The environment variable `FM573_DIP` (hex) sets the DIP switches; the default `08` is switch 4 ON, which boots from flash.
- psxrecomp573's SPU DMA runs at 4 cycles per word (psx-spx). At Beetle's 48 the music engine never starts; see docs/handoff.md, "R6".
- `game/seeds.txt` is regenerated by `tools/gen_game_seeds.py game/GQ918_EAA_main.exe game/seeds.txt`.
- Cloud Linux builds also used the system SDL2 (`-DPSX_SDL_BACKEND=SDL2`) and local source trees for libchdr, libwebp and zlib (environment variables `PSX_LIBCHDR_SOURCE_DIR`, `PSX_LIBWEBP_SOURCE_DIR`, `PSX_ZLIB_SOURCE_DIR`, set before the configure), because GitHub release downloads were blocked there.
