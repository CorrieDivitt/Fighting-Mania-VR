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
| 6-9 · Recompile, PCVR, Quest, enhancements | Not started |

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

## Target build

English version EAA (`GQ918 EAA`). The main program is the PS-X EXE inside `MAIN_EA.DAT`, loaded at `0x80010000`, entry `0x8002CCFC`, SHA1 of the extracted executable `2ac7ba69d1a5a31d63c41aa2a31edb1a583dc8a5`.

## Legal

Fighting Mania, its art, audio and code belong to Konami and the Fist of the North Star rights holders. This project ships only original code and builds from each user's own dump.
