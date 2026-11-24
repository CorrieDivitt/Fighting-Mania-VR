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
| 6-9 · Recompile, PCVR, Quest, enhancements | In progress: recompiled and playable in PCVR; native Meta Quest build with hand tracking |

The full findings and progress log are in [docs/handoff.md](docs/handoff.md).

## Repository layout

| Path | Contents |
| --- | --- |
| `docs/handoff.md` | Assessment and handoff document (exported from the live project doc) |
| `docs/commands.md` | Commands used during the project and what they do |
| `analysis/` | Static analysis of the main executable: hardware-access scanner, Ghidra label script, results |
| `mame/` | MAME debugger scripts, the sound-fix launcher and the trace logs from phase 1-2 |
| `runtime573/` | C99 library for the System 573 hardware (flash banking, inputs, I/O board, RTC, pad ADC, security cartridge), with unit tests and a test that runs the game's own routines |
| `docs/runtime-plan.md` | How the 573 layer plugs into PSXRecomp, and its milestones |

## Playing on a Meta Quest (standalone)

Fighting Mania VR runs natively on the Quest 3, 3S, Pro and 2, no PC needed once it is installed. You need the headset in [developer mode](https://developers.meta.com/horizon/documentation/native/android/mobile-device-setup/) and your own MAME files for the game: `fghtmn.zip`, `sys573.zip` and the disc image `918xxb02.chd`. The app ships none of the game's code or data; it takes them from your files and checks every one.

### With the install script (Windows)

1. Connect the headset by USB, put it on and accept **Allow USB debugging**.
2. In the release folder, run:

   ```
   install_to_quest.bat -Mame "D:\path\to\your\mame\files"
   ```

   The script makes the game files with `FightingManiaVR-setup.exe`, installs `FightingManiaVR.apk`, copies the files to the headset and starts the game. If you already ran setup, use `-Data "<the folder setup filled>"` instead. To update the app later: `install_to_quest.bat -ApkOnly` (your game files, settings and scores stay).
3. Next time, start **Fighting Mania VR** from **Library > Unknown Sources** in the headset.

### With SideQuest

1. Make the game files on your PC: `FightingManiaVR-setup.exe "D:\path\to\your\mame\files" "D:\FMVR\gamefiles"` (eight files, among them `main_flash.bin`, `card1.bin` and `GQ918_EAA_main.exe`).
2. In [SideQuest](https://sidequestvr.com/) (the Advanced Installer, which has the file manager), with the headset connected, use **Install APK file from folder** and pick `FightingManiaVR.apk`.
3. In the headset, start **Fighting Mania VR** once from **Library > Unknown Sources**. Without its game files it closes straight away, but it has now made its folder.
4. In SideQuest, open **Manage files on the headset** and go to `Android/data/com.corriedivitt.fightingmaniavr/files/import`. Upload the eight files from step 1 into that folder.
5. Start **Fighting Mania VR** again. It checks each file, moves it into its own storage and starts the game. `STATUS.txt` in the same `import` folder says what was taken, and names any file that is missing or is not the right one.

### Playing with your hands

Put the controllers down and the game switches to hand tracking. Punch the pads with your fists, and press the cabinet's Start and Select buttons with your hand. To open the pause menu, turn your left palm towards you and pinch your thumb and index finger. The menu works by touch: tap a line, or tap the left or right half of a value to change it. **Insert coin**, **Test button** and **Recentre** are on its **Game** page. You can also hold a controller in one hand and play bare-handed with the other.

## Target build

English version EAA (`GQ918 EAA`). The main program is the PS-X EXE inside `MAIN_EA.DAT`, loaded at `0x80010000`, entry `0x8002CCFC`, SHA1 of the extracted executable `2ac7ba69d1a5a31d63c41aa2a31edb1a583dc8a5`.

## Legal

Fighting Mania, its art, audio and code belong to Konami and the Fist of the North Star rights holders. This project ships only original code and builds from each user's own dump.
