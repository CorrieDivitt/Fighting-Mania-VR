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

- Stand where you want to play and put the headset on before the game starts: the cabinet's front appears about 0.40 m in front of where your head is when the session starts, facing the way you face.
- The cabinet is at the real machine's size (870 x 1,240 x 1,905 mm) and shape, built in `port/fm_vr_model.c` from the drawings in Konami's manual: side panels with the sloped top, the padded roll and control panel, the two leaning safety bars, glove holders, coin door, monitor behind its glass, and the marquee with its dot-matrix window and speakers. Plain materials in the machine's colours where a video of a real cabinet shows them (purple body, orange bar sleeves, red pads, blue and yellow panels round the monitor, black gloves); no artwork in the repo (your own photos of it can be added, see below). The monitor shows the game; the six pads rest folded against the recess walls and swing out on their hinges to face you as the game drives them; a pad's lamp, recessed in the pocket on its outer edge, glows red when it is on. Punch a swung-out pad with a glove.
- The room is dark, with soft lamps on the walls and no general light, so a lit pad is the brightest thing in view. `FM573_VR_LIGHT` sets the room light level at the start (default 1, 0 to 3).
- Start (round, green when lit) and the two Select arrows (amber when lit) are on the control panel behind the roll. Put a glove down on one to press it: it sinks, lights and clicks.
- Models: run `python tools\make_vr_models.py --src F:\FightingMania\work\models --out data573` once. It converts the pad STLs (jencolr, Thingiverse thing:6893886, CC BY-SA) and, if `gloves\scene.gltf` is in that folder, the boxing glove (ayumi ikeda, Sketchfab "boxing gloves", CC BY 4.0). Without `data573\vr_pad_shell.fmm` the pads are plain blocks; without `data573\vr_glove.fmm` the gloves are a plain shape.
- You stand 0.40 m from the cabinet's front; `FM573_VR_STAND` changes that (metres). If the gloves point too high or too low against your fists, `FM573_VR_GLOVE_PITCH` tips them (degrees, + up).
- The floor starts 1.65 m below your head (`FM573_VR_HEIGHT` sets your own eye height). To move it, hold both grip buttons and raise or lower your hands: the floor and cabinet go with them. It is remembered in `data573\vr_settings.txt`. `FM573_VR_HEADSET_FLOOR=1` uses the headset's own floor level instead (it came out too low through Virtual Desktop in the first test).
- A slider on a plate at the cabinet's right side dims and brightens the room, one on the left side (red) does the same for the pad lamps, and one beside it (violet) sets the blacklight that makes the carpet glow: push a knob up or down with a glove. Also remembered.
- Pads swing on their hinges when a glove pushes them (`sys573_set_pad_push` in runtime573): the game reads the pad's position as on the real machine, so a punch or a firm push is a hit and a light tap only moves the pad. `FM573_VR_PAD_SNAP=1` goes back to the old rule (any touch is a punch).
- Hold the left stick pressed in for a second to recentre.
- Hold X for a second to fit the gloves to your controllers: they turn amber and a white marker shows the controller itself. Right stick up/down tips them, left stick up/down slides them along the fist, right stick left/right raises or lowers them, a stick pressed in resets, X again saves.
- Punching a pad vibrates the controller and thuds, both as hard as the punch; a second full pulse comes when the game takes the hit. `FM573_VR_HAPTICS` (0 to 1) and `FM573_VR_SFX` (0 to 2) set the strength and volume. A pad knocked back onto its stop gives a wooden knock; `FM573_VR_SUCCESS_SOUND=1` adds a bright sound when the game takes a hit (off by default). The sounds are made in code (port/fm_sfx.c); `tools/sfx_preview.c` writes them to a WAV.
- The marquee's dot-matrix display shows what the game sends it (runtime573 decodes the display's port). `FM573_VR_DOT` mirrors it (1), turns it upside down (2) or swaps red and green (4) if it comes out wrong. Its lit dots also throw their colour on the bezel, the tops of the bars and the gloves; `FM573_VR_MARQUEE_LIGHT` (0 to 4, default 1) sets how much.
- The pads swing at the speed measured from video of a real cabinet (about 108 degrees per second; `FM573_PAD_SPEED`, default 120 units/s, MAME's guess is 200), and the drawn pads ease in and run a little past where the motor leaves them before settling (`FM573_VR_PAD_FLEX`).
- Virtual Desktop: Streaming -> Track Controllers must be on, or the game gets no controllers.
- A controller buzzes when your glove lands on a pad: harder for a faster punch, and more on a lit pad.
- Touch controllers: **Y** = coin, **A** = Start, push **either stick left** = Select L, **either stick right** = Select R, **click the right stick** = Test (operator menu). The keyboard keys still work.
- Small lights on the front of the lower body, left and right, show each controller's state: green = tracked, yellow = not in view, orange = not active, red = session not focused.

## Testing without a keyboard

- `FM573_SCRIPT` holds inputs on a 60 Hz guest-frame timeline: `"3400:coin,3406:-,3430:coin,3436:-,3700:start,3706:-"`. Each entry sets exactly the held inputs from that frame on; `-` releases everything. Inputs: `coin start test service sell selr lt lm lb rt rm rb`, joined with `+`.
- With `PSX_DEBUG_SERVER=1`, the debug server on port 4370 takes `{"cmd":"mod_cmd","name":"fm573","args":"..."}` with args `status`, `lamps [index]` (lamp and motor changes with their frames), `hold <inputs>` or `tap <inputs> [frames]`.

## Notes

- Add `--headless` to run without a window. Headless runs are not frame-limited (about five times real speed). Release builds open the TCP debug server on port 4370 only with `PSX_DEBUG_SERVER=1`. The environment variable `FM573_DIP` (hex) sets the DIP switches; the default `08` is switch 4 ON, which boots from flash.
- psxrecomp573's SPU DMA runs at 4 cycles per word (psx-spx). At Beetle's 48 the music engine never starts; see docs/handoff.md, "R6".
- `game/seeds.txt` is regenerated by `tools/gen_game_seeds.py game/GQ918_EAA_main.exe game/seeds.txt`.
- Cloud Linux builds also used the system SDL2 (`-DPSX_SDL_BACKEND=SDL2`) and local source trees for libchdr, libwebp and zlib (environment variables `PSX_LIBCHDR_SOURCE_DIR`, `PSX_LIBWEBP_SOURCE_DIR`, `PSX_ZLIB_SOURCE_DIR`, set before the configure), because GitHub release downloads were blocked there.
- The room is an arcade: a neon-patterned carpet and walls that glow under blacklight tubes (`FM573_VR_BLACKLIGHT`, 0 to 2). The patterns are drawn in the shader, no image files.
- Cabinet artwork from your own photos (`python tools\make_vr_art.py --src "F:\FightingMania\work\cabinet art" --out data573`, needs Pillow): a lit POP topper sign on top of the cabinet, as wide as the cabinet with a red trim each side (as on a photo of a real one; that version has the sign in place of the dot-matrix head, ours has both), showing `mqrquee.jpg`, and the "how to play" card (`cabinetinstruction.png`, straightened) on the yellow panel under the monitor. They load from `data573\vr_art_topper.fmt` and `vr_art_card.fmt`, are never committed, and are simply left out if missing. `FM573_VR_TOPPER` (0 hides it, up to 2 brighter) and `FM573_VR_CARD=0`.
- Hands: a panel beside the room light slider (right side) cycles through the hand options with an up and a down button you press with a glove; dots show which is in use and a small model of it turns in the window above. 0 and 1 are the boxing gloves in black and red; the others come from `python tools\make_vr_hands.py --src F:\FightingMania\work\models --out data573`, which converts downloaded models with their colours baked in: "Challenger boxing glove" by alban, "Hand With Gloves" by JUST (teenjust500), "Fist" by zlgorithmy and "Hulk Hand" by German_Martian, all on Sketchfab under CC BY 4.0 (links in the script). Never committed. Each hand punches with the front of its own knuckles. Remembered; `FM573_VR_HAND=n` picks one at the start.
- Performance monitor: hold B for a second (or `FM573_VR_PERF=1`) for a small screen on a post above the room light slider, turned toward you: headset frame rate and frame time, late frames per second and the worst frame, scene CPU and GPU time per frame, the game's own frame rate, triangles and lamps, and a graph of the last 128 frame times (green on time, yellow a little late, red late). Remembered.
- The den's posters glow under the blacklight.
- Play log: every session writes `logs\play_YYYYMMDD_HHMMSS.txt` (in the folder the game runs from, the repo; `FM573_LOG_DIR` elsewhere, `FM573_LOG=0` off): the settings, twice a second the frame rate, late frames, CPU/GPU time, the game's frame rate and slowest frame, then each late frame or emulation stall, each punch (hand, pad, speed, lit or not, how long lit), whether the game took it, lit pads that went out untouched, settings changes, recentres, focus and tracking changes, and markers: press the LEFT MENU button when something looks wrong. `play_vr_test.bat` also saves the console.
- Glove cords (off by default, an option for the menu to come: `FM573_VR_CORDS=1`): each cord (a small rope simulation in fm_vr.c) runs from its glove holder over the roll and hangs in front of the cabinet to the glove's cuff, swings when you punch and lies on the floor when slack. `FM573_VR_CORD_LEN` sets the length (default 1.6 m).
- Surfaces catch highlights from the lamps (glossy pads, semi-gloss paint, leather gloves, rubber cords). From photos of real cabinets: an orange roll with red end caps and its plate of five studs, orange bar sleeves, charcoal side panels with red edge moulding and carry handles, black speaker boxes with mesh grilles and red trims, and plain warning stickers (no copied text) under the head and over the monitor.
- The room: by default a cosy games room at home (the den): the arcade carpet wall to wall, glowing under a blacklight tube, panelled walls with wallpaper, recessed pot lights and a floor lamp, a retro corner with a CRT TV (showing an original little pixel scene) on a wooden stand with a console and controller, a beanbag, a bookshelf of game boxes, a plant and framed posters, all original shapes. `FM573_VR_ROOM=arcade` brings back the neon arcade room (with its tiled ceiling).
