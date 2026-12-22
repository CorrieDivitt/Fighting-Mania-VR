# Fighting Mania VR

A PCVR and Meta Quest port of Konami's arcade game **Fighting Mania: Fist of the North Star** (System 573, 2000), with the cabinet's six punch pads as virtual pads.

This is a **port of the original game code, not a remake**. The plan is a static recompilation of the game's MIPS executable onto a small System 573 runtime, wrapped in an OpenXR shell, following the same approach as [Birdman64VR](https://github.com/CorrieDivitt/Birdman64VR).

**No game code or data is in this repository.** Players supply their own dump (the `fghtmn` disc CHD and cartridge set); the build reads it on first launch.

## Status

| Phase | State |
| --- | --- |
| 0 · Research | Done |
| 1 · MAME baseline | Done: playable in MAME 0.289, with sound via two in-memory patches |
| 2 · Disassembly | In progress: hardware map, pad/motor/lamp code, pad state machine and judging decoded; Ghidra import next |
| 3 · MAME tracing | Not started |
| 4 · Pad test bench | Not started (optional) |
| 5 · 573 runtime layer | In progress: all 573 devices done in `runtime573/` and checked against the game's own routines; PSXRecomp hookup next |
| 6-9 · Recompile, PCVR, Quest, enhancements | In progress: recompiled and playable in PCVR; native Meta Quest build with hand tracking; native Valve Steam Frame (SteamOS arm64) VR build working |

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

### Playing with your hands

Put the controllers down and the game switches to hand tracking. Punch the pads with your fists, and press the cabinet's Start and Select buttons with your hand. To open the pause menu, turn your left palm towards you and pinch your thumb and index finger. The menu works by touch: tap a line, or tap the left or right half of a value to change it. **Insert coin**, **Test button**, **Recentre**, the game switch and **Choose MAME folder** are on its **Game** page. You can also hold a controller in one hand and play bare-handed with the other.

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

Fighting Mania, its art, audio and code belong to Konami and the Fist of the North Star rights holders. This project ships only original code and builds from each user's own dump.
