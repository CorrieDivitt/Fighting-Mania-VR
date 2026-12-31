# Fighting Mania VR

A PCVR, Meta Quest and Valve Steam Frame port of Konami's arcade game **Fighting Mania: Fist of the North Star** (System 573, 2000) and its sequel **Punch Mania 2** (Japan), with the cabinet's six punch pads as virtual pads.

This is a **port of the original game code, not a remake**. The game's MIPS executable is statically recompiled onto a small System 573 runtime and wrapped in an OpenXR shell, following the same approach as [Birdman64VR](https://github.com/CorrieDivitt/Birdman64VR).

**No game code or data is in this repository.** Players supply their own MAME files. On first launch the PC launcher or the Quest app checks them and makes its own game files from them.

## Features

### Key features

- A port of the original code: the games' programs are translated by static recompilation, not rewritten or emulated.
- Two games in one install on PC and Quest: **Fighting Mania** and **Punch Mania 2**, with a switch in the pause menu (GAME page). The Steam Frame build is Fighting Mania only.
- The cabinet's six punch pads as virtual pads. Pads swing out on their hinges as the game drives them, and a punch or a firm push is a hit. A light tap only moves the pad.
- Controllers or bare hands (Quest hand tracking). You can hold a controller in one hand and play bare-handed with the other.
- The cabinet in VR at the real machine's size: pad lamps, the Start and Select buttons, the marquee dot-matrix display, the coin button, and a room around it (a den or a neon arcade).
- Punch feedback: controller vibration and cabinet sounds made in code.
- PCVR through OpenXR (Quest Link, Air Link, SteamVR, Virtual Desktop), a native Meta Quest app, and a native Steam Frame build (developer route for now).
- Flat-screen mode on the PC, with keyboard controls.
- A VR pause menu with the options listed below, saved as you change them.
- The PC launcher and the Quest app check your MAME files against MAME's checksums and name any file that is missing or wrong.
- Optional picture of your own on the sign above the cabinet (PC launcher, VR only).

### Opening the pause menu

- Controllers: press the **left Menu button**. Thumbstick up/down chooses a line, left/right changes the value, **A** (or X) opens a page or does an action, **B** goes back or closes the menu from the first page, the Menu button resumes.
- Bare hands: turn your **left palm towards you and pinch** thumb and index finger. Tap a line, or tap the left or right half of a value to change it. Tap the top bar to go back.

The game pauses while the menu is open. Every change is remembered.

## What you need

You need your own MAME files. Nothing is downloaded and no game data is in this repository. The app reads these files, checks each one against MAME's checksums, and makes its own game files from them.

| Game | Files | What is used from them | Usually kept in |
| --- | --- | --- | --- |
| Fighting Mania (English, EAA) | `fghtmn.zip` | `gq918eaa.u1`, `gq918eaa.u6` (the security cartridge) | `roms` |
| | `sys573.zip` | `700b01.22g` (the BIOS), `h8b01.bin` | `roms` |
| | `918xxb02.chd` | the install disc | `roms\fghtmn` |
| Punch Mania 2 (Japan), optional | `pnchmn2.zip` | `gqa09ja.u1`, `gqa09ja.u6` (the security cartridge) | `roms` |
| | `sys573.zip` | the same file as above | `roms` |
| | `a09jaa02.chd` | the install disc | `roms\pnchmn2` |

- Fighting Mania needs three files. Punch Mania 2 needs its two extra files (`pnchmn2.zip` and `a09jaa02.chd`) and the same `sys573.zip`. Without them the app still runs Fighting Mania.
- The files can sit flat in one folder or in MAME's own `fghtmn` and `pnchmn2` sub-folders. The app looks in the folder you give it and up to three folders below it.
- You do not unzip anything. Your files are only read.
- The check uses MAME's CRC32 for the files inside the zips, a fixed SHA-256 for the data, and MAME's SHA-1 for the CHD. A `pnchmn2.zip` from MAME 0.259 or earlier is accepted. If one file is missing or is not the right one, the app names it.
- The two CHDs are the install discs from MAME's `fghtmn` and `pnchmn2` sets (`918xxb02` and `a09jaa02`). Other versions of the games are not supported.

## Playing on a Windows PC (flat screen and PCVR)

Fighting Mania VR runs on Windows in VR (OpenXR) or on a flat screen. The PC has to run OpenGL. For VR, an OpenXR runtime must be active before you start: Quest Link or Air Link, SteamVR or Virtual Desktop. With Virtual Desktop, switch on **Streaming > Track Controllers**, or the game gets no controllers.

The release is one folder with these files:

| File or folder | What it is |
| --- | --- |
| `FightingManiaVR-Launcher.exe` | The launcher. Start this one |
| `FightingManiaVR.exe` | The Fighting Mania game |
| `PunchMania2VR.exe` | The Punch Mania 2 game |
| `libc++.dll`, `libunwind.dll` | Runtime libraries the launcher needs, beside it |
| `launcher_assets\` | The launcher's fonts and their licence |
| `assets\` | The VR models. Without them the pads and gloves are plain shapes |

Put the folder somewhere you can write to, for example your Documents or a drive root. Not `Program Files`: the launcher stops and says so if it cannot write beside itself.

1. Run `FightingManiaVR-Launcher.exe`.
2. In the panel **1 YOUR MAME FILES**, press **CHOOSE...** and pick the folder with your MAME files (see "What you need"). The launcher checks the files and sets up Fighting Mania, and Punch Mania 2 if its files are there. This takes a little while. The first launch asks for this folder; later launches remember it.
3. Pick **VR HEADSET** or **FLAT SCREEN** at the top of the window. Put the headset on if you chose VR.
4. Press **PLAY** next to the game. The launcher shows a game as ready only when setup passed. The settings in the window are passed to the game; the marquee image setting puts a picture of your own on the sign above the cabinet (VR only).

The launcher makes these folders beside itself: `data\` (Fighting Mania game files), `data_pm2\` (Punch Mania 2), `user\` (your settings, scores and save states) and `logs\` (a console log and a play log for each run). Your MAME files stay where they are.

In VR, stand where you want to play before the game starts: the cabinet appears in front of you. To switch games, open the pause menu, go to the **GAME** page and press **PLAY PUNCH MANIA 2** (or **PLAY FIGHTING MANIA**) twice. The game closes and the launcher starts the other one. This only works when the game was started from the launcher. Flat-screen keys and the VR controls are listed in [port/README.md](port/README.md).

## Playing on a Meta Quest (standalone)

Fighting Mania VR runs natively on the Quest 3, 3S, Pro and 2, no PC needed once it is installed. You need the headset in [developer mode](https://developers.meta.com/horizon/documentation/native/android/mobile-device-setup/) and your own MAME files (see "What you need"). The app contains the game programs recompiled for the headset, but none of the game's data: the flash, BIOS and disc come from your MAME files, and it checks every one against MAME's own checksums. Both games are in the one app.

### With your MAME files on the headset (no PC needed)

1. Install `FightingManiaVR.apk` (SideQuest's **Install APK file from folder**, or `adb install FightingManiaVR.apk`).
2. Copy your MAME files into any folder on the headset, for example a `MAME` folder (SideQuest's **Manage files on the headset**). The files can sit flat in the folder or in MAME's usual `fghtmn` and `pnchmn2` sub-folders.
3. Start **Fighting Mania VR** from **Library > Unknown Sources**. When it has no game files yet it opens the **MAME folder** window: press **Choose MAME folder**, pick the folder from step 2, then tap **Use this folder** and **Allow**. The app sets up both games from it (a few seconds) and keeps permission to read that folder.
4. Press **Start Fighting Mania** or **Start Punch Mania 2**. A start button works once its game is set up; the window lists what is still missing.

To pick another folder later, open the pause menu, go to **GAME** and press **CHOOSE MAME FOLDER** twice. Your MAME files can also go straight into `Android/data/com.corriedivitt.fightingmaniavr/files/import`, flat; the app finds them there on its next start and writes `STATUS.txt` in that folder to say what it took and what is missing.

### With the install script (Windows)

This route sets up Fighting Mania. Add Punch Mania 2 with either of the two routes above or below.

1. Connect the headset by USB, put it on and accept **Allow USB debugging**.
2. In the release folder, run:

   ```
   install_to_quest.bat -Mame "D:\path\to\your\mame\files"
   ```

   The script makes the Fighting Mania game files with `FightingManiaVR-setup.exe`, installs `FightingManiaVR.apk`, copies the files to the headset and starts the game. If you already ran setup, use `-Data "<the folder setup filled>"` instead. To update the app later: `install_to_quest.bat -ApkOnly` (your game files, settings and scores stay). The script finds `adb` on your PATH, in the Android SDK, in SideQuest, or in a `platform-tools` folder beside it.
3. Next time, start **Fighting Mania VR** from **Library > Unknown Sources** in the headset.

### With SideQuest and prepared files

1. Make the game files on your PC with `FightingManiaVR-setup.exe`:
   - Fighting Mania: `FightingManiaVR-setup.exe "D:\path\to\your\mame\files" "D:\FMVR\gamefiles"` makes eight files: `main_flash.bin`, `card1.bin`, `cart_eeprom.bin`, `cart_id.bin`, `h8_response.bin`, `700b01.22g`, `m48t58.bin` and `GQ918_EAA_main.exe`.
   - Punch Mania 2 (optional): `FightingManiaVR-setup.exe "D:\path\to\your\mame\files" "D:\FMVR\gamefiles_pm2" --game pm2` makes nine files: the same names, plus `card2.bin`, and `GQA09_JAA_main.exe` instead of the Fighting Mania program.
2. In [SideQuest](https://sidequestvr.com/) (the Advanced Installer, which has the file manager), with the headset connected, use **Install APK file from folder** and pick `FightingManiaVR.apk`.
3. In the headset, start **Fighting Mania VR** once from **Library > Unknown Sources**. It opens the MAME folder window; close it. It has now made its folder.
4. In SideQuest, open **Manage files on the headset** and go to `Android/data/com.corriedivitt.fightingmaniavr/files/import`. Upload the eight Fighting Mania files into that folder, and the nine Punch Mania 2 files into its `pm2` sub-folder (`import/pm2`).
5. Start **Fighting Mania VR** again. It checks each file, moves it into its own storage and starts the game. `STATUS.txt` in the `import` folder says what was taken, and names any file that is missing or is not the right one.

**If the game runs slowly on a Quest**, send us its speed report. Play for a few minutes, plug the headset into a PC and copy `SPEED_REPORT.txt` from `Android/data/com.corriedivitt.fightingmaniavr/files/import` (`SPEED_REPORT_PREVIOUS.txt` is the session before). Copy it straight after the slow session: a restart or two replaces it. It is a short text file with the headset model, the graphics settings and the frame rate every 10 seconds; it holds nothing personal and the game never sends it anywhere.

### Playing with your hands

Put the controllers down and the game switches to hand tracking. Punch the pads with your fists, and press the cabinet's Start and Select buttons with your hand. To open the pause menu, turn your left palm towards you and pinch your thumb and index finger. The menu works by touch: tap a line, or tap the left or right half of a value to change it. **Insert coin**, **Test button**, **Recentre**, the game switch and **Choose MAME folder** are on its **Game** page. You can also hold a controller in one hand and play bare-handed with the other.

## Options

Defaults are what a new player gets. Values step one at a time. All of these are in the pause menu unless a note says otherwise.

**PICTURE**

| Option | Values | What it does |
| --- | --- | --- |
| SCREEN | MONITOR (default), BIG, CLOSE, FLOATING, WALL, PROJECTOR | Where and how big the game's picture is. FLOATING, WALL and PROJECTOR leave the cabinet out |
| CRT LOOK | OFF, SUBTLE (default), STRONG | Scanlines and tube look |
| SCREEN GLOW | OFF, SOFT (default), FULL | Glow round the picture |
| CABINET | ON (default), OFF | Draw the cabinet or not |
| REFRESH RATE | the rates the headset offers (Quest 3: 72, 80, 90, 120) | Asks the headset for that rate. Shows HEADSET if the headset offers none |

**GRAPHICS**

Settings for when the game runs poorly, mostly on a Quest 2. All defaults are the full picture, except that a Quest 2 starts on the LOWEST preset (once); change it here whenever you like.

| Option | Values | What it does |
| --- | --- | --- |
| PRESET | STANDARD (default), LOW, LOWEST | Sets the lines below, the EXTRA LIGHTS, CRT LOOK and SCREEN GLOW in one go. Shows CUSTOM after you change one. Room, cabinet, pop-outs, hands and refresh rate are not touched |
| RENDER SCALE | 100% (default) down to 50% | How sharp the headset picture is. Lower is blurrier and faster |
| LOWEST SCALE | AUTO (default), 70, 60, 50% | How far the game may lower the sharpness by itself. Only shown where it does so (Quest) |
| PAD DETAIL | FULL (default), LOW | Simpler pad models |
| LIGHTING | FULL (default), SIMPLE | No shine, and fewer lamps on each surface |
| SPEED FIXES | OFF (default), ON | Draws the same picture with less work |
| EXTRA LIGHTS | a page of its own | The lamps that only light the surroundings (below) |
| GAME WINDOW (Quest only) | FULL (default), SMALL | A smaller hidden window behind the headset picture. Takes effect at the next start |
| GAME RESOLUTION (Quest only) | NORMAL (default), LOW | The game's own picture at the PlayStation's 240 lines. Takes effect at the next start |

**GRAPHICS > EXTRA LIGHTS**

Each switches off only the light thrown on the surroundings; the marquee, topper, buttons and TV screen themselves stay lit. STANDARD and LOW have them all on, LOWEST all off. A line with nothing to light just now says why, for example `(NO TV)`.

| Option | Values | What it does |
| --- | --- | --- |
| ALL | ON (default), OFF | All five at once. Shows MIXED when they differ |
| MARQUEE LIGHT | ON (default), OFF | The dot display's red, green and orange light on the cabinet and gloves |
| TOPPER LIGHT | ON (default), OFF | The topper sign's light |
| BUTTON LIGHTS | ON (default), OFF | The light of START, SELECT and the autoplay button |
| HAND PANEL LIGHT | ON (default), OFF | The small lamp in the hand panel's window |
| TV LIGHT | ON (default), OFF | The TV's glow in the den |

**POP-OUT AND DEPTH**

| Option | Values | What it does |
| --- | --- | --- |
| GOOD! BAD! OK! MISS | OFF, COPY, MOVE (default) | The game's hit words float out in front of the screen. COPY keeps them on the screen too |
| COMBO | OFF, COPY, MOVE (default) | The same for the combo counter |
| DEPTH LAYERS | OFF (default), 20, 40, 60, 80 MM | Spreads the layers the game draws, one step in front of the last |

**ROOM AND LIGHTS**

| Option | Values | What it does |
| --- | --- | --- |
| ROOM | DEN (default), ARCADE, PLAIN, VOID | A cosy games room, a neon arcade, a plain room with one light, or nothing but black. PLAIN and VOID are lighter to draw |
| ROOM LIGHTS | 0 to 100% (default 100) | Room light level |
| BLACKLIGHT | 0 to 100% (default 100) | How strongly the carpet and patterns glow |
| TOPPER SIGN | OFF, 25% to 200% (default 100) | The lit POP sign on top of the cabinet. Shows NO ART if the picture file is missing |
| INSTRUCTION CARD | ON (default), OFF | The how-to-play card under the monitor. Shows NO ART if the picture file is missing |
| MARQUEE BRIGHTNESS | 25% to 200% (default 100) | The marquee's dots and the coloured light they throw |

**HANDS AND GLOVES**

| Option | Values | What it does |
| --- | --- | --- |
| HANDS | Boxing gloves (black), Boxing gloves (red, default), more hand models from the assets folder (PC list: leather gloves, fingerless gloves, bare fist, big green fist; the Quest and Steam Frame builds leave out the heavy leather gloves), and "Your hands (hand tracking)" when hand tracking is on | What your fists look like. Each hand punches with the front of its knuckles |
| FIT THE GLOVES | PRESS A | Closes the menu and starts glove fit: the gloves turn amber, and the sticks tip, slide and raise them to line up with your fists. Press X again to save |
| GLOVE CORDS | OFF (default), ON | The cords from the glove holders to the gloves |
| CORD LENGTH | 0.8 to 3.0 M (default 1.6) | How long the cords are |

**PADS**

| Option | Values | What it does |
| --- | --- | --- |
| PAD LAMPS | 0 to 100% (default 100) | Brightness of the pad lamps |
| PADS SEE-THROUGH | 0 to 100% (default 0) | Makes the pads see-through |
| PAD WEIGHT | 0 to 400% (default 100) | How much a drawn pad eases in and overshoots when its motor starts and stops |
| PUNCH RULE | PUSH THE PAD (default), TOUCH = PUNCH | Hinge physics, or any touch counts as a full punch |
| PAD MOTOR SPEED | 60 to 300 (default 120, REAL) | How fast the motors swing the pads, in game units per second. 120 was measured from a real cabinet |

**SOUND AND HAPTICS**

| Option | Values | What it does |
| --- | --- | --- |
| VIBRATION | 0 to 100% (default 100) | Controller vibration strength |
| CABINET SOUNDS | 0 to 200% (default 100) | Volume of punch thuds, pad knocks and button clicks |
| HIT SOUND | OFF (default), ON | A bright sound when the game takes a hit on a lit pad |

**PLACE AND COMFORT**

| Option | Values | What it does |
| --- | --- | --- |
| RECENTRE | PRESS A | Puts the cabinet in front of where you are looking |
| STAND FROM CABINET | 0 to 1.5 M (default 0.40) | How far your head is from the front of the cabinet |
| EYE HEIGHT | 1.00 to 2.20 M (default 1.65) | Your eye height; the floor is put this far below your head |
| FLOOR ADJUST | -1.5 to +1.5 M (default 0) | Raises or lowers the floor and cabinet. You can also hold both grip buttons and move your hands up or down |
| HEADSET FLOOR | OFF (default), ON | Use the floor level the headset reports |
| PLATES DISTANCE | 0.5 to 1.5 M (default 0.75) | Distance of the 3D option plates round you |
| PLATES AROUND YOU | 30 to 140 DEG (default 70) | Where the first plate sits, from straight ahead |
| UNFOLD ALL PLATES | PRESS A | Opens all folded 3D option plates |

**GAME**

| Option | Values | What it does |
| --- | --- | --- |
| FREE PLAY | ON (default), OFF | No coins needed. Both games |
| INSERT COIN | PRESS A | Puts in a coin and closes the menu |
| TEST BUTTON | PRESS A | The cabinet's Test button (operator menu) |
| RECENTRE | PRESS A | As above, here for bare hands |
| START SKIPS WARNINGS | ON (default), OFF | Start skips the copyright and safety pages. Fighting Mania only |
| PLAY PUNCH MANIA 2 / PLAY FIGHTING MANIA | press twice | Closes this game and starts the other. Only when the game was started from the PC launcher or the Quest app |
| CHOOSE MAME FOLDER (Quest only) | press twice | Closes the game and opens the folder picker |

**TESTING**

| Option | Values | What it does |
| --- | --- | --- |
| PERFORMANCE MONITOR | OFF (default), ON | Frame rate, frame time and CPU/GPU time on a screen in the room. Holding B for a second does the same |
| AUTOPLAY | OFF (default), ON | Punches lit pads for you. A testing aid |
| AUTOPLAY FASTEST / SLOWEST | 0 to 1000 MS (default 60 / 140) | The range of its delay after a pad lights |
| DROP A LOG MARK | PRESS A | Writes a mark in the play log, for when something looks wrong |

**Controller buttons in the game:** Y = coin, A = Start, push either stick left or right = Select L / Select R, click the right stick = Test, hold the left stick in for a second = recentre, hold X for a second = glove fit, hold B for a second = performance monitor. With bare hands, press the cabinet's Start and Select buttons and the coin button with your hand.

**PC launcher settings** (before the game starts; each is passed to the game, and "Game default" leaves the game's own choice): Refresh rate, Resolution, Supersampling, Dynamic resolution, Mirror window vsync, Free play, Skip warning screens, Fast boot, Marquee image, Eye height, Floor from headset, Gloves. Several are VR only. The launcher also has VR HEADSET / FLAT SCREEN, a PLAY button for each game, RESET VR OPTIONS and OPEN LOGS FOLDER.

## Valve Steam Frame (native)

There is a native build for the Steam Frame (SteamOS, arm64) with OpenXR. It is a developer route for now: it needs a Windows PC with WSL (Ubuntu) to build, and copies the files to the headset over ssh. It is Fighting Mania only. The scripts in `port/frame/` use fixed paths on the author's PC (`F:\FightingMania\...`), so change them to yours first.

1. Build on the PC, inside WSL as root: set up the arm64 sysroot with `setup_sysroot.sh` and `setup_sysroot_flat.sh`, then run `bash build_vr.sh`. It writes `FightingManiaVR_vr` to `work\frame\out`.
2. Have the repository's source layout in place, as in [port/README.md](port/README.md): `data573\` (`main_flash.bin`, `card1.bin`, `cart_eeprom.bin`, `cart_id.bin`, `h8_response.bin`, `m48t58.bin` and the VR models), `game\GQ918_EAA_main.exe`, `game\game.toml` and `psxrecomp\bios\700b01.22g`. The script copies these to the headset; it does not use the launcher's `data\` folder.
3. Turn on ssh on the headset. The scripts log in as `steamos@<address>` and ask for the password.
4. Send the two big game files once: `port\frame\push_frame_flat_data.bat <address>`.
5. Send the VR models once: `port\frame\push_frame_vr_assets.bat <address>`.
6. Run: `port\frame\run_frame_vr.bat <address> [seconds]`. It sends the program, starts the game on the headset (default 300 seconds) and brings the logs back. Everything on the headset stays in `~/fightingmania`.

Leave the app from Steam's menu in the headset to stop early. There is no installer, no launcher and no Punch Mania 2 on the Frame yet.

## Target build

English version EAA (`GQ918 EAA`). The main program is the PS-X EXE inside `MAIN_EA.DAT`, loaded at `0x80010000`, entry `0x8002CCFC`, SHA1 of the extracted executable `2ac7ba69d1a5a31d63c41aa2a31edb1a583dc8a5`.

## Legal

- Fighting Mania, Punch Mania 2, and their art, audio and code belong to Konami and the Fist of the North Star rights holders. This is an unofficial fan project. It is not affiliated with or endorsed by Konami.
- This repository holds only original code (the System 573 runtime, the VR shell, the launcher, tools and docs). It holds no game code and no game data.
- The builds contain the games' programs, translated by static recompilation into native code. They contain none of the games' data: no flash, BIOS or disc. Each player supplies their own MAME files, and the app checks them before use. Use files from hardware you own.
- The project's own code is under the MIT licence (see [LICENSE](LICENSE)). The UI library in `recomp-ui/` has its own MIT licence file. The launcher fonts are Lato, under the SIL Open Font License (`port/launcher_assets/FONT-LICENSE-OFL.txt`).
- Third-party libraries keep their own licences, for example SDL3 (zlib), libchdr and libwebp (BSD-3-Clause), miniz (MIT) and tinyfiledialogs (zlib). Parts of `runtime573/` are ported from MAME device sources (BSD-3-Clause). Notices are in `runtime573/LICENSES/` and `psxrecomp/runtime/licenses/`, and in the fork's `THIRD_PARTY_ATTRIBUTION.md`. The VR models and hand models you may add yourself carry their own licences (see `port/README.md`).

## Status

| Phase | State |
| --- | --- |
| 0 · Research | Done |
| 1 · MAME baseline | Done: playable in MAME 0.289, with sound via two in-memory patches |
| 2 · Disassembly | Done: hardware map, pad/motor/lamp code, pad state machine and judging decoded; Ghidra import with labels |
| 3 · MAME tracing | Not needed: replaced by the running recompile |
| 4 · Pad test bench | Not needed: the pads were tuned in the recompiled game |
| 5 · 573 runtime layer | Done: all 573 devices in `runtime573/`, checked against the game's own routines and hooked into the recompiled game |
| 6-9 · Recompile, PCVR, Quest, enhancements | Playable: Fighting Mania and Punch Mania 2 recompiled, on PC (flat and PCVR) and native Meta Quest with hand tracking and on-headset install from MAME files; native Valve Steam Frame (SteamOS arm64) build working. Lighter graphics options for low-end headsets came with v0.43 (not tested on a Quest 2 yet). Polish continues |

Latest release: **v0.43** (2026-12-31), see the repository's Releases page. First public release: v0.40 (2026-12-22).

Known limitations:
- The pop-out options (GOOD!, BAD!/MISS and combo markers into the room) cover the fights. The tutorial's big coaching signs (LATE, EARLY and the like) stay on the game screen.
- The Steam Frame build is a developer route and Fighting Mania only.

The full findings and progress log are in [docs/handoff.md](docs/handoff.md).

## Repository layout

| Path | Contents |
| --- | --- |
| `docs/handoff.md` | Assessment and handoff document (exported from the live project doc) |
| `docs/commands.md` | Commands used during the project and what they do |
| `docs/HYPOTHESES.md` | The ledger of open questions, evidence and verdicts |
| `analysis/` | Static analysis of the main executable: hardware-access scanner, Ghidra label script, results |
| `mame/` | MAME debugger scripts, the sound-fix launcher and the trace logs from phase 1-2 |
| `runtime573/` | C99 library for the System 573 hardware (flash banking, inputs, I/O board, RTC, pad ADC, security cartridge), with unit tests and a test that runs the game's own routines |
| `docs/runtime-plan.md` | How the 573 layer plugs into PSXRecomp, and its milestones |
| `port/` | The game itself: the board glue, the VR shell (`fm_vr*.c`), the PC launcher (`fm_launcher.cpp`) and the setup that reads your MAME files (`fm_setup*.cpp`, `fm_dump_ids.h`). See [port/README.md](port/README.md) for building |
| `port/android/` | The Meta Quest build: the activities, the APK packaging scripts and `install/install_to_quest.bat` |
| `port/frame/` | The Valve Steam Frame (SteamOS arm64) build and run scripts (developer route, see below) |
| `recomp-ui/` | The UI library the PC launcher is drawn with |
