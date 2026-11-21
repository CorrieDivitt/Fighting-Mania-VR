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
| R3 | PSXRecomp fork: Expansion 1 hook, 4 MB RAM, flash-EXE boot | Done 2026-11-20: the recompiled 700B01 BIOS boots and enters the flash game |
| R4 | Recompile `GQ918_EAA_main.exe` with seeds from Ghidra | Done 2026-11-20 |
| R5 | Through boot: RTC, cartridge, pad initialization | Done 2026-11-20: attract mode runs |
| R6 | Sound and a full fight, keyboard input | Done 2026-11-20 on Windows: full fights with music; frame-by-frame MAME comparison not done |
| R7 | PCVR: 3D cabinet with the game on its screen and six working pads, played with Touch controllers | In progress: playable on a Quest (Virtual Desktop) since 2026-11-20 with real-size cabinet, hinged pad meshes, lamps and haptics; cabinet model, gloves and marquee still to do |

## R7 plan: PCVR cabinet

Decision (2026-11-20): extend psxrecomp573's own OpenXR backend (Win32/OpenGL, `-DPSX_OPENXR=ON`) rather than write a separate VR shell. The backend already owns the session, swapchains, Touch controller poses and recentring, but it can only show the game head-locked or as one flat surface. R7 adds what the cabinet needs:

1. **Fork: host-drawn scene.** A generic plugin API, `psx_mod_openxr_scene(draw, user)`: at each native present the runtime copies the composed game frame into a texture, opens an XR frame and calls the plugin's draw function once per eye with that eye's pose and field of view (raw OpenXR LOCAL space), a depth buffer and the game texture. The runtime handles the sRGB swapchain encoding. Nothing in it is specific to this game, so it can also go upstream.
2. **Cabinet and screen** (port/fm_vr.c). A cabinet at real size (about 1.88 m tall, 0.86 m wide, 1.22 m deep) with the game texture on its monitor, placed in front of the player at recentre.
3. **Pads.** Six pads at the cabinet's positions, moved by the motor directions the game writes (runtime573's model, 50 rest to 150 out) and lit from the lamp bits.
4. **Punches.** Touch controller grip poses tested against each pad every frame; a fist inside a pad's volume pushes it back toward rest, so the reported position drops by more than the game's 15-unit hit threshold. Haptics on hit.
5. **Comfort.** Recentre (seat the cabinet in front of the player), cabinet height for standing play, coin and start on controller buttons.

**Status 2026-11-20 (first version, untested on a headset).** Step 1 is `psx_mod_openxr_scene` in psxrecomp573 (gpu_gl_renderer.c, psx_openxr.c, documented in psxrecomp/docs/OPENXR_RENDERING.md). Steps 2-4 are port/fm_vr.c with boxes at estimated sizes: the screen shows the game, pads extend and light from the game's outputs, and a controller inside an extended pad's face counts as that pad's key in fm_board.c (0.1 s minimum hold, no push-back physics or haptics yet). Turned on with `FM573_VR=1` and `PSX_OPENXR_ENABLE=1` in a `-DPSX_OPENXR=ON` build; `FM573_VR_HEIGHT` sets the eye height above the floor (default 1.65 m). Step 5 not started.

**Status 2026-11-20 (late).** Working on a Quest through Virtual Desktop: scene on its own XR thread at the headset's rate, gloves, punches with haptics, Touch buttons, clean exit, fast boot. Then, confirmed on the headset the same night ("works very well"): cabinet at the manual's dimensions, pads as jencolr's mesh swinging on hinges, pad window lights, and Start/Select buttons that light and can be pressed with a glove (handoff, "R7 pads on hinges"). Known issue: the virtual Start/Select buttons are hard to press with the gloves (t708, deferred to the glove work). Still to do in R7: marquee dot-matrix display (t707), a proper cabinet model and artwork-free materials, push-back when a pad is punched, recentre on a button.

Constraints carried from earlier phases: the game's 2-4 frame ADC read latency (handoff, "Pad state machine and judging") and the XR frame being submitted at the guest's 60 Hz present. The headset reprojects between frames; independent headset-rate rendering of the cabinet is a later improvement.

Quest (phase 8) needs an Android/GLES version of the backend; the scene API is meant to carry over unchanged.

## Licences

- PSXRecomp: PolyForm Noncommercial 1.0.0 plus free-access permissions. The release must be free to download and play.
- MAME devices ported into `runtime573` (ADC0838, DS2401, X76F041) are BSD-3-Clause, copyright smf; the notice is in `runtime573/LICENSES/MAME-BSD-3-Clause.txt`.
