# 573 runtime layer plan

Decision (2026-11-19): build on **PSXRecomp** (github.com/mstan/psxrecomp, PolyForm Noncommercial 1.0.0 plus its free-access permissions). It already supplies the PS1 CPU recompiler, GPU, SPU, GTE, DMA, timers, interrupts, BIOS (OpenBIOS or HLE) and an OpenXR path. This project adds the System 573 hardware that sits outside a PS1.

## Where the 573 hardware plugs in

Every 573 device lives in the PS1's Expansion 1 region, physical `0x1F000000-0x1F7FFFFF`. PSXRecomp's `runtime/src/memory.c` treats that region as open bus in its read and write paths (8, 16 and 32 bit). The plan is a small patch to that file, kept on a fork pinned as a submodule:

- If an expansion device is registered, forward every Expansion 1 access to it: `exp1_read(phys, size)` and `exp1_write(phys, value, size)`.
- Otherwise keep today's open-bus behaviour, so the patch changes nothing for PS1 games.

Everything 573-specific lives in this repo's `runtime573/` library, which has no PSXRecomp dependency and is unit-tested on its own.

## Devices

| Address | Device | Status in `runtime573/` |
| --- | --- | --- |
| `0x1F000000-0x1F3FFFFF` | Flash / PC card window, 4 MB pages | Done: onboard flash from `MAIN_xx.DAT` (pages 0-3), PC card slot 1 from `SOUND_xx.DAT` (pages 0-7), AMD autoselect ID (Fujitsu 0x04/0xAD) |
| `0x1F400000-0x1F40000F` | 056879 inputs IN0-IN3, OUT0 | Done: buttons, DIP switches, coin, service, card-detect bits, ADC/DS2401/X76F041 return lines |
| `0x1F500000` | Control register (bank bits 0-5, SDA direction bit 6) | Done |
| `0x1F520000` | Used by the H8/JVS code, unmapped in MAME | Reads 0, writes logged |
| `0x1F560000` | ATAPI reset | Ignored (no CD in the port) |
| `0x1F5C0000` | Watchdog | Counted |
| `0x1F600000` | Dot-matrix display port | Raw bytes captured; protocol decode later |
| `0x1F620000-0x1F623FFF` | M48T58 RTC + 8 KB NVRAM (byte lanes 0 and 2) | Done: NVRAM backed by a caller buffer, clock from host time plus offset |
| `0x1F640000-0x1F6400FF` | GX700-PWB(F) I/O board | Done: 7-segment (+0x10), output bytes (+0x80/88/90/98) decoded to lamps and motors |
| `0x1F680000` | JVS | Reads 0 |
| `0x1F6A0000` | Security cartridge lines | Done: ADC0838 (pads), DS2401, X76F041. Verified by running the game's own cartridge and 1-wire routines (`fm_game_tests`) |

## Pads

`runtime573` includes MAME's pad model so the game can run before the VR shell exists: each pad's position moves between 50 (rest) and 150 (out) at 200 units per second in the direction the motor bits command, and a press holds it at 50. The ADC reports `255 - position`, as on the cabinet. The VR shell later replaces "press" with fist colliders.

## Runtime requirements found in phases 1-2

1. 4 MB main RAM. PSXRecomp supports 2 MB and an 8 MB mod; 573 needs 4 MB (or 8 MB without mirroring at 4 MB).
2. Raise SPU interrupt 9 when a voice reads the SPU IRQ address. The music engine is clocked by voice 7 reaching 0x1738.
3. Report SPU DMA transfers complete through the BIOS event `SpuIsTransferCompleted` tests.
4. Boot straight into the flash executable: load the PS-X EXE from `MAIN_xx.DAT` offset 0x24 (no 573 BIOS, no CD).
5. The 573 GPU has 2 MB VRAM; check whether the game uses more than the PS1's 1 MB.
6. SIO1 status (0x1F801054) must report DSR (bit 7) set: the 573 security cartridge signals its presence on that line. Without it the cartridge routine returns -12 and the game reports a cartridge error.

Items 2 and 3 are PSXRecomp's own SPU and BIOS paths; check them against the game once it boots.

## Distribution model

PSXRecomp's usual title layout commits the recompiled game C under `generated/` and ships a prebuilt bundle. This project should not: recompiled C is a translation of Konami's code. As with Birdman64VR, the user supplies their dump, and the recompiler output is generated on their machine (or at least never committed or shipped). The repo holds only this project's code, configs and seeds.

## Milestones

| # | Milestone | Done when |
| --- | --- | --- |
| R1 | `runtime573` core devices with unit tests | Done 2026-11-19 |
| R2 | DS2401 and X76F041 cartridge emulation (port of MAME's BSD-3 devices), loading the EEPROM dump from `fghtmn.zip` | Done 2026-11-19: the game's own cartridge read and DS2401 read pass |
| R3 | PSXRecomp fork: Expansion 1 hook, 4 MB RAM, flash-EXE boot | A PS1 test program still runs; the hook sees 573 accesses |
| R4 | Recompile `GQ918_EAA_main.exe` with seeds from Ghidra | Boots to the "CHECKING..." flash checksum |
| R5 | Through boot: RTC, cartridge, pad initialization | Attract mode runs |
| R6 | Sound and a full fight, compared against MAME | Matches MAME frame for frame at chosen checkpoints |

## Licences

- PSXRecomp: PolyForm Noncommercial 1.0.0 plus free-access permissions. The release must be free to download and play.
- MAME devices ported into `runtime573` (ADC0838, DS2401, X76F041) are BSD-3-Clause, copyright smf; the notice is in `runtime573/LICENSES/MAME-BSD-3-Clause.txt`.
