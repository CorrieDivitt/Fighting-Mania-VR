# Fighting Mania VR — Feasibility Assessment

> Snapshot of the live project document (https://claude.ai/artifact/F17d2AeGAiNag9nWNvzwou), exported 2026-11-19. The live document is the one kept up to date.

Nov 19, 2026 · Corrie

## Verdict

A VR version with virtual pads is feasible, and the pad mechanic is the easy part. The cabinet's six pads reduce to six analog position values the game reads and twelve motor signals it writes, and MAME already contains a working software model of that loop.

The hard part is the runtime under the game, especially on Quest. Three findings from your files shape the plan:

- **Everything needed is on the CD.** The two 16 MB and 32 MB files per region on the disc are ready-made flash images, so the arcade install step can be skipped.
- **The game is one 1.5 MB PlayStation executable plus 2D art and ADPCM audio.** That is a small, conventional target for static recompilation.
- **MAME marks every Fighting Mania set as not working**, but MAME 0.289 installs and plays the game with normal graphics. Sound needs two small in-memory patches for MAME's SPU gaps, described under Progress log.

Scope: this is a port of the original game code, not a remake. The plan is a static recompilation of the game's executable onto a small System 573 runtime, wrapped in a VR shell, for both PCVR and Quest. MAME serves as the hardware reference and as a test bench for the pad feel before the recompilation boots.

| Stage | Feasibility | Main dependency |
| --- | --- | --- |
| Pad test bench (MAME behind virtual pads, PCVR) | High: MAME 0.289 plays the game | MAME's "not working" flag |
| PCVR port (recompiled) | Medium-high | 573 hardware layer for a PS1 recompiler |
| Quest standalone port (recompiled) | Medium | Same, plus an ARM64 Android build of the runtime |

## The game and the hardware

Fighting Mania (Punch Mania: Hokuto no Ken in Japan) is a Konami System 573 game from March 2000; a Japan-only sequel followed in December 2000 ([Wikipedia](https://en.wikipedia.org/wiki/Fighting_Mania)).

### Gameplay rules to reproduce

- Six pads, three per side of a recessed monitor. A pad swings out on its hinge, and its LEDs light red at full extension.
- Hitting a lit pad at full extension blocks and counterattacks. Early or late hits block or reduce damage without a counter. A pad that retracts unhit costs full damage.
- Punch strength is ignored; only timing counts.
- Harder fights add dummy pads and ordered sequences.
- A seven-star tech meter fills from hits given and taken, then triggers a scripted special move.
- The cabinet is about 6'2" tall, 34" wide and 4' deep, which gives the scale for a virtual one.

### System 573 versus a PlayStation

From the [psx-spx System 573 reference](https://github.hscsec.cn/psx-spx/psx-spx.github.io/blob/master/docs/konamisystem573.md) (first 100,000 characters read):

| Area | System 573 |
| --- | --- |
| CPU, GPU, SPU | PlayStation chipset |
| Main RAM / VRAM / SPU RAM | 4 MB / 2 MB / 512 KB (PS1: 2 MB / 1 MB / 512 KB) |
| Storage | 16 MB onboard flash, two PCMCIA linear-flash slots, bank-switched at 0x1f000000 |
| Disc | Standard ATAPI drive on IDE; no XA audio |
| I/O | Konami 056879 ASIC at 0x1f400000 (JAMMA inputs, ADC control, security cartridge lines) |
| Clock and saves | M48T58 RTC with 8 KB battery RAM at 0x1f620000 |
| I/O board | Registers at 0x1f640000 |
| BIOS | Modified Sony kernel; boots PCMCIA, then flash, then the CD's PSX.EXE |

### Fighting Mania specifics

From [MAME's ksys573.cpp](https://raw.githubusercontent.com/mamedev/mame/master/src/mame/konami/ksys573.cpp) and psx-spx:

- **Security cartridge (GX700-PWB(J))**: X76F041 EEPROM, DS2401 serial chip, and an ADC0838 with eight 0-5 V analog inputs. Six of them are the pad position potentiometers.
- **I/O board (GX700-PWB(F))**: optoisolated outputs. MAME maps them as below.
- **Storage**: onboard flash plus one 32 MB PC card.
- **Operator inputs**: Select L, Select R, Start, and a "Skip Check" button.

| I/O board output | Function |
| --- | --- |
| 8, 11 | Select and Start button lamps |
| 9, 10, 12 | Left bottom, middle, top pad lamps |
| 13, 14, 15 | Right middle, top, bottom pad lamps |
| 16-23, 26, 27, 30, 31 | A "+" and a "-" motor line for each of the six pads |

The control loop is: the game drives a motor line, the pad swings, the potentiometer value changes, and the game reads it back through the ADC. A punch knocks the pad back, which the game sees as the position dropping.

MAME simulates this with a position per pad moving between 50 and 150 at twice that range per second. The 50 and 150 come from the game's own built-in I/O simulation mode, per the driver comment. The speed is MAME's choice, not a measured value.

## What is in tools/gamefiles

The three files are a complete MAME `fghtmn` set, and every hash I checked matches MAME's listing. I decoded the CHD and the disc filesystem with my own scripts, since no MAME tools were available.

### The three files

| File | Contents | Notes |
| --- | --- | --- |
| 918xxb02.chd | CHD v4, one MODE2 data track, 123,183 frames | SHA1 8ced8952... matches MAME, which flags it BAD\_DUMP |
| fghtmn.zip | Security cartridge EEPROMs for EAA, AAA, KAA, UAA, JAA (548 bytes each), DS2401 ID, two 2 MB flash chips | Flash chips are blank apart from a "GQ918" tag; the ID is flagged BAD\_DUMP |
| sys573.zip | BIOS 700A01, 700B01, a Gachaga Champ variant, two H8 JVS microcontroller dumps | Standard set |

The disc's volume ID is 20031202170951 and it was mastered with PRIMOSDK. That means the dump comes from a CD-R burned in December 2003, not a factory pressing, which likely explains the BAD\_DUMP flag. No CD audio tracks exist.

### Files on the disc

| File | Size | Role |
| --- | --- | --- |
| PSX.EXE | 258,048 bytes | Installer only ("GQ918 JAA INSTALL MENU"); writes the flash and initializes the cartridge |
| MAIN.DAT, MAIN\_AA / EA / KA / UA.DAT | 16 MB each | Onboard flash image per region (MAIN.DAT is Japan) |
| SOUND.DAT, SOUND\_AA / EA / KA / UA.DAT | 32 MB each | PC card image per region |

One disc serves all five regions. SOUND\_AA, SOUND\_EA and SOUND\_UA are byte-identical; Japan and Korea have their own audio.

### Inside MAIN\_EA.DAT (the English game)

- **Header**: "GQ918", region "EAA", a checksum, then a standard PS-X EXE header at offset 0x24. This matches the flash-executable layout psx-spx describes, so the file can be mapped directly as flash with no install step.
- **Executable**: loads at 0x80010000, 1,486,848 bytes, entry 0x8002CCFC. Built with Sony's 1993-1997 libraries. It holds roughly 16,800 call instructions.
- **Regions**: EA, UA and AA share the same executable size, entry point and checksum field. Korea and Japan differ slightly.
- **No other code files** are on the disc. Whether the executable loads code from the data area is not yet confirmed by disassembly.
- **Asset area**: 0x200000 to 0xEB8798 holds 202 blocks, each starting "LZ1", a 3-byte big-endian size, then standard LZSS (4 KB window). They decompress to 35.4 MB.

### Assets decoded so far

| Kind | Count | Detail |
| --- | --- | --- |
| Texture bundles | 175 blocks | Named PlayStation TIM images; 421 parsed (242 unique names, 61 folders), 378 at 4-bit and 43 at 8-bit colour |
| Small structured blocks | 25 blocks | 344 to 7,328 bytes, type tag 0x41; likely layout or sequence scripts |
| Large table blocks | 2 blocks | About 458 KB each, beginning with an offset table; purpose unknown |
| Audio clips | 948 | VAG ADPCM in SOUND\_EA.DAT, about 47 minutes, mostly 15 kHz; music and voice are both here |

Folder names follow the cast (kenshiro, raoh, shin, souther, jagi, toki and others) plus per-fight intro folders, howto, practice, result and link. The game is 2D: opponents are large cel-style textures, and the only 3D models referenced are two test cubes in the operator menu.

Most texture bundles carry further data after their named images that my parser does not yet understand. The attack patterns, meaning which pad fires when, have not been located.

### Operator and debug features found in the executable

- An I/O check screen with per-pad phase, angle and hit readouts, a motor test, and a calibration routine.
- Boot-time pad initialization, with "DON'T TOUCH THE PADS" and "PAD INITIALIZE ERROR" messages. A virtual pad model has to pass this check.
- A network check and a set of link-play screens, so two-cabinet versus exists in this version.

## Toolchains and documentation

MAME and psx-spx are the two references I read in full or in large part. The rest are leads from search results that I have not yet reviewed in depth.

| Tool | Use for this project | Caveat |
| --- | --- | --- |
| [MAME ksys573.cpp](https://raw.githubusercontent.com/mamedev/mame/master/src/mame/konami/ksys573.cpp) | Reference hardware model, including the pad motor and ADC simulation; ships a pad layout with position outputs | All `fghtmn` and `pnchmn` sets carry MACHINE\_NOT\_WORKING and MACHINE\_IMPERFECT\_SOUND, with the note "artwork/network" |
| [psx-spx System 573 page](https://github.hscsec.cn/psx-spx/psx-spx.github.io/blob/master/docs/konamisystem573.md) | Register-level hardware documentation | The analog I/O board section does not mention pad motors |
| [PSXRecomp](https://github.com/mstan/psxrecomp) | Static recompiler: MIPS to C, linked to a PS1 runtime with GPU, SPU, GTE and a recompiled OpenBIOS | Beta; PolyForm Noncommercial licence; builds for Windows, macOS and Linux; no Android or System 573 support mentioned |
| [RecompOne](https://github.com/flafmg/RecompOne) | Alternative PS1 static recompiler that emits C# | Not reviewed beyond its summary |
| [OpenBIOS](https://github.com/pcsx-redux/nugget/blob/main/openbios) | Open BIOS with a System 573 board option, based on the 700B01 kernel | Lets a runtime avoid shipping Konami's BIOS |
| 573in1 | Homebrew 573 tool and hardware abstraction library by spicyjpeg; a second reference for cartridge and flash handling | Found via a mirror only |
| [PSn00bSDK](https://github.com/Lameguy64/PSn00bSDK), [ps1-bare-metal](https://github.com/spicyjpeg/ps1-bare-metal) | Build small test programs for a 573 runtime | PSn00bSDK's 573 support is described as preliminary |
| Ghidra with ghidra\_psx\_ldr | Disassemble the game executable, label Sony library functions, find the pattern data ([walkthrough](https://tetracorp.github.io/tokimeki-memorial/methods/decompiling-psx-games)) | None |
| [SK.Libretro](https://github.com/Skurdt/SK.Libretro) | Run a libretro core, including MAME, inside Unity | Last push was October 2024 |

For the VR shell itself, Unity or Godot with OpenXR covers both PCVR and Quest. Godot's MIT licence is the simpler fit if GPL emulator code is linked in.

## Similar projects

I found no existing VR port or fan remake of Fighting Mania. The closest precedents are VR arcade cabinet simulators and recent PS1 recompilations.

| Project | Why it is relevant |
| --- | --- |
| [WACVR](https://github.com/edmch/WACVR) and [MaiDXR](https://github.com/xiaopeng12138/MaiDXR) | Open-source VR simulators for touch-driven arcade cabinets, with near 1:1 cabinet models and the real game running behind virtual controls. The same architecture as the prototype proposed here |
| [AGE of Joy](https://curifab.itch.io/age-of-joy) | Quest-native virtual arcade with an embedded libretro MAME core. Proves an emulator core can run inside a Quest app |
| [EmuVR](https://www.roadtovr.com/emuvr-light-gun-update/) | PCVR emulator front end that maps VR controllers to light guns. A precedent for translating tracked motion into arcade inputs |
| [RetroXR](https://github.com/XargonWan/RetroXR) | Libretro-based VR retro room; its related "morphing cabinet" reads MAME's hardware information to build matching controls |
| PSXRecomp game ports (Tomba!, Mega Man X4-X6, Ape Escape and others) | Working examples of the recompile-plus-runtime approach on PS1-class code |
| [Path of Fury](https://www.uploadvr.com/path-of-fury-episode-1-tetsuos-tower-quest-announcement/) | A commercial Quest game that cites the Fist of the North Star cabinet as inspiration. Shows the punch-timing design works in VR |
| [arcadecontrols.com thread](https://forum.arcadecontrols.com/index.php/topic,148729.0.html) | A hobbyist's attempt to drive real motors from MAME's Punch Mania outputs. Confirms the motor-to-position-to-lamp model |
| [arcade-projects.com thread](https://www.arcade-projects.com/threads/need-konami-573-information-have-a-punchmania-jp-version-and-looking-for-eng-version.7740/) | Cabinet owners discussing sensor calibration and installs. A source of people who can measure real pad timing |

### Compared with Birdman64VR

[Birdman64VR](https://github.com/CorrieDivitt/Birdman64VR) is the template. It forks Birdman64, a native port of Pilotwings 64 built on gcsmith's decompilation. It is a Rust workspace that fetches zig and builds the game on the device from the user's ROM on first launch. It targets Quest 3 standalone first, with OpenXR on PC.

|  | Birdman64VR | Fighting Mania VR |
| --- | --- | --- |
| Starting point | Existing decompilation and native port | None; the recompiler output takes the place of a decompilation |
| OS and hardware layer | Birdman64 replaces the N64 OS, graphics and audio | PSXRecomp's PS1 runtime plus a new 573 layer |
| User supplies | US ROM, checked by SHA-1 | The disc CHD and cartridge dump, checked the same way; only MAIN\_xx.DAT and SOUND\_xx.DAT are needed at runtime |
| Build on device | Decomp C compiled from the ROM | Recompiled C generated and compiled from the disc, if the recompiler can run on Quest; otherwise built on PC once |
| VR presentation | Stereo 3D world with head tracking | The game is 2D, so a cabinet screen; the six pads are the VR feature |
| Input | Touch controllers appear as a gamepad | Fist colliders drive the pad position model; buttons cover Select and Start |

What carries over directly: the shell layout (OpenXR on both platforms, Quest APK packaging, a settings file with a VR section) and the rule that no game code or data ships with the app.

## How the original code runs

Static recompilation is the port itself; MAME is the reference it is checked against. A from-scratch remake is out of scope.

|  | Static recompilation (the port) | MAME (reference and test bench) |
| --- | --- | --- |
| Role | Ships to players on PCVR and Quest | Development only: hardware reference, comparison runs, early pad tuning |
| What runs the game | The original MIPS code translated to C, on a 573 runtime | MAME's emulation of the whole board |
| Fidelity | Exact game logic | Exact, if MAME runs it correctly |
| Quest | Translated C compiles for ARM64 | Not targeted |
| Biggest unknown | 573 hardware layer: flash banking, I/O ASIC, cartridge, RTC, 4 MB RAM, 2 MB VRAM | The "not working" flag |
| Licence | PSXRecomp is noncommercial-only | Used locally, never shipped |
| Extras | Widescreen, higher resolution, per-layer depth become possible | None |

### Why recompilation suits this game

- One executable of 1.5 MB with no separate code files on the disc.
- The disc is needed only for installation, and the flash images can be mapped directly. The runtime needs no CD-ROM or ATAPI emulation.
- No MP3 decoder board, no FPGA and no 3D beyond a test screen. The hardware surface is far smaller than the Bemani games on the same board.
- The pad interface is twelve output bits and six ADC channels.

### What a 573 runtime must add to a PS1 recompiler

1. Memory sizes: 4 MB main RAM and 2 MB VRAM.
2. Bank-switched flash at 0x1f000000, backed by MAIN\_xx.DAT and SOUND\_xx.DAT, read-only apart from any writes the game makes.
3. The 056879 I/O ASIC: buttons, DIP switches, coin, ADC lines.
4. The security cartridge: X76F041 protocol, DS2401 serial, ADC0838.
5. The RTC and battery RAM for bookkeeping and settings.
6. The I/O board output latches for lamps and motors.
7. The watchdog and a boot path that jumps straight to the flash executable.

MAME's source documents the behaviour of every item on this list. The cartridge check can also be satisfied by loading the EEPROM dump from fghtmn.zip.

## Virtual pad design

The virtual pads should be a physics-free state machine that feeds the game the same six position values a real cabinet would. The game then does its own timing and judging, unmodified.

### Per-pad model

| Signal | Direction | Virtual equivalent |
| --- | --- | --- |
| Motor + / motor - | Game to pad | Swing the pad model out or in at a fixed angular speed |
| Potentiometer via ADC | Pad to game | Report the pad's current angle, scaled to the 50-150 range MAME uses |
| Lamp | Game to pad | Light the pad's LEDs red |
| Punch | Player to pad | When a fist collider crosses the pad face, snap the reported position to rest |

This is what MAME's driver does for a button press, so the game already accepts it.

### VR-specific choices

- **Hit detection**: a fist-sized collider on each hand, with a minimum approach speed along the pad's normal so resting hands do not trigger hits.
- **Input device**: controllers give lower latency and haptics on impact. Hand tracking is closer to the gloves on the real cabinet but adds latency and loses tracking during fast punches. Support both and default to controllers.
- **Feedback**: there is nothing to stop the fist, so use a haptic pulse, an impact sound and the pad visibly snapping back.
- **Layout**: three pads per side of a recessed screen, built to the real cabinet's dimensions, with a height adjustment and a seated mode.
- **Mixed reality**: a passthrough cabinet on Quest 3 costs little extra and keeps the player aware of the room while punching.
- **Operator buttons**: Select L, Select R and Start as large virtual buttons; Test and Service in a hidden panel.

### What needs measuring

- The real swing time and lit window. MAME's half-second swing is an estimate.
- The game's timing windows for a counter versus a block, to budget against tracking latency.
- The boot calibration sequence, so the virtual pads pass it without the "Skip Check" button.

## Risks and open questions

| Risk | Impact | How to retire it |
| --- | --- | --- |
| MAME may not run the game to gameplay (retired 2026-11-19: it does, without sound) | Blocks the quick prototype and removes the reference to compare against | Run `mame fghtmn` on a current build; one hour |
| Disc and cartridge ID are flagged as bad dumps | Possible data errors | The flash images carry checksums; verify them, and run the game's own flash check |
| Hidden hardware dependencies in the game code | Runtime work grows | Trace hardware accesses in MAME's debugger before writing a runtime |
| PSXRecomp's noncommercial licence and beta state | Limits distribution terms; possible tool bugs | Acceptable for a free fan release; RecompOne is the alternative |
| Tracking latency against tight timing windows | Counters feel unfair in VR | Measure windows; add a configurable input offset |
| Hand tracking loses fast punches | Missed hits | Default to controllers |
| Link play and the sequel | Out of scope for a first version | Defer; the sequel needs its own dump and a second PC card |

Open questions: where the attack patterns are stored, what the 25 small and 2 large non-texture blocks contain, and whether the executable writes to flash during normal play.

On distribution: the game, its art and audio belong to Konami and the Fist of the North Star rights holders. A release that ships only your code and builds from each user's own dump is the lower-risk shape. I'm not a lawyer, and this is not legal advice.

## Roadmap

1. **Confirm the baseline.** Run the set in current MAME. Record whether it reaches gameplay, and what the I/O check screen shows as pads move.
2. **Disassemble.** Load the executable from MAIN\_EA.DAT into Ghidra. Label the Sony library calls, find every function start, and list every hardware address the code touches. This is the seed data the recompiler needs.
3. **Trace in MAME.** Log hardware accesses during boot, attract mode and a full fight, to confirm the list from step 2 and capture reference frames and timings.
4. **Pad test bench (optional).** Virtual cabinet with six pads wired to MAME's pad inputs and its lamp and pad-position outputs, to tune hit detection and feedback early.
5. **Build the 573 runtime layer.** Extend PSXRecomp's runtime (or RecompOne's) with the seven items above, loading MAIN\_xx.DAT and SOUND\_xx.DAT as flash.
6. **Recompile and boot on PC.** Get through the boot pad check and into a fight; compare against MAME frame by frame.
7. **PCVR port.** VR shell with the game rendering to the cabinet screen and the pads driving the ADC model directly.
8. **Quest port.** ARM64 Android build of the same runtime inside the VR shell; passthrough mode.
9. **Enhancements.** Layer separation for depth, higher internal resolution, region selection from the one disc. Decode asset formats only as far as these need, since the original code loads its own data.

Steps 1 to 3 need no VR work and set the size of the runtime layer.

## Progress log

R6 (2026-11-20): the recompiled game plays full fights on PC with music; see the last two entries. Earlier: Phase 1 (MAME baseline) is complete. Phase 2 (disassembly) is under way: the pad, motor, lamp and bank-switch routines are found, every 573 hardware address is listed, and the boot card sweep turned out to be a checksum that passes. The Ghidra import with these labels is next. Tasks and status live in the [project tracker](https://claude.ai/artifact/JRFbPBZxoC7voB2aUvpeJ8).

### 2026-11-19: MAME baseline

- **MAME 0.289 on Windows**, installed at F:\\FightingMania\\tools\\mame. The `fghtmn` set boots, installs from the disc, and plays with normal graphics. The Japanese `pnchmn` set behaves the same.
- **Install verified.** After MAME's install, the 16 MB onboard flash is byte-for-byte MAIN\_EA.DAT and the 32 MB PC card is byte-for-byte SOUND\_EA.DAT. The port can map those disc files directly and skip installation.
- **No sound, in either region.** Recorded output is digital silence (every sample zero). Other MAME games have sound, so it is specific to this game.

### Why there is no sound

Four debugger traces (scripts `spu_watch*.txt`, logs `spu_log1-3.txt` in the MAME folder) narrowed it down:

| Trace | Finding |
| --- | --- |
| Sound chip control | The game enables and unmutes the SPU and sets main volume to 0x0D00 |
| Voices | All 24 voices are configured at boot with volume 0; only voice 7 is restarted, about 25 times a second, still at volume 0 (likely a timing interrupt) |
| Streaming | Every \~0.3 s the game DMAs a 1 KB chunk from main RAM 0x8017A238 into an SPU RAM ring at 0xD000-0xFFFF; the chunks are all zeros |
| PC card access | The game switches to card banks 16-23 (the whole 32 MB card) once at boot, then never again; attract mode reads only onboard flash banks 1 and 3 |

Conclusion: the sound engine runs with nothing to play. Phase 2 ruled out a failed card check: the boot sweep of card banks 16-23 is the flash checksum, and it passes (next section). Traces 1-3 found two MAME gaps (no SPU interrupt, and SPU transfers never reported complete); two RAM patches restore all sound (below).

### I/O check screen (in MAME)

- The operator I/O CHECK screen lists LEFT1-3 and RIGHT1-3 with a value and a bar. Resting pads read 50; fully extended pads read 150. These are the values the virtual pads must report.
- Pressing a pad key while a pad is at rest changes nothing, because MAME's press forces the value to 50, which is already rest.
- In the motor test (Select L + Start), the game drives all six pads out. They rise from 50 to 150 in about half a second, which is MAME's simulated rate of roughly 200 units per second, not a measured one.
- Pressing a pad key on an extended pad snaps its value to 50; the motor then drives it straight back out. That snap is what a hit looks like to the game.
- At boot the game shows "DON'T TOUCH THE PADS WHEN BEING INITIALIZED" and passes with MAME's pad model. It also displays the cartridge SUB-ID as 020304050607, the placeholder value from MAME's cartridge ID file, which the game accepts.
- Real swing speed and lit-window timing still need a cabinet or footage of one.

### Decisions

- **Primary target: the English version (EAA).** It uses MAIN\_EA.DAT and SOUND\_EA.DAT. The US (UAA) and Asia (AAA) versions share its program and sound data, so they come along with it.

### 2026-11-19: Static analysis of the main program

A capstone scan of GQ918\_EAA\_main.exe resolved 408 accesses to System 573 hardware across 2,075 called functions. The pad, motor and lamp code matches MAME's I/O board wiring bit for bit. Outputs are in F:\\FightingMania\\work\\analysis, including FM\_ApplyLabels.java, a Ghidra script that applies every name below.

| Routine | Address | What it does |
| --- | --- | --- |
| main\_init\_and\_loop | 0x8002CDB8 | Boot steps, then the frame loop: VSync, watchdog, ADC poll, pad update, game step, lamps |
| pad\_adc\_poll | 0x8002F0D0 | Reads the six pad positions each frame and stores 255 minus the ADC value at 0x801DAAD8 |
| adc0838\_read\_channel | 0x8002F218 | Bit-bangs the cartridge ADC0838 through 0x1F6A0000; data comes back on 0x1F400004 bit 8 |
| pad\_update\_and\_motor\_pwm | 0x8002F700 | Per-pad state machine (FREE, UP, DOWN, U&D, CALI), then writes the two motor bytes with a 4-step software PWM |
| lamps\_write | 0x8002EFFC | Builds the lamp byte from flags at 0x801DAB98 and writes 0x1F640088 |
| bank\_set\_device, bank\_set\_page | 0x8010C660, 0x8010C5D8 | Bank register bits 4-5 pick the device (0 onboard, 1 card slot 1, 2 card slot 2); bits 0-3 pick the 4 MB page. Shadow copy at 0x8038AE3A |
| boot\_flash\_checksum | 0x800327B0 | The boot "CHECKING... %" pass over onboard pages 0-3 and card pages 0-7 |
| find\_boot\_device | 0x80119B4C | Picks the device holding a valid PS-X EXE: card slot 2, then slot 1, then onboard |
| sound\_init | 0x8006C790 | Boot step 4; sets the sound-enabled flag at 0x8034E278 |
| card\_read\_clip | 0x8006BAC8 | Music loader; reads clips from card slot 1 using the offset table at 0x80145180 |

**Sound finding.** The boot sweep that writes 0x50-0x57 is boot\_flash\_checksum. A failed region ends in a fatal error screen that never returns, so a game that boots has passed the card check. The card reads that would load music happen in card\_read\_clip and its two siblings, which the MAME trace never reached after boot. F:\\FightingMania\\work\\analysis\\sound\_trace.txt logs sound\_init, the music request and loader calls, and writes to the sound flags, to show where the chain stops.

**Hardware addresses the code touches.** PS1 chipset registers at 0x1F801xxx are left out.

| Address | Device | Use in the game |
| --- | --- | --- |
| 0x1F000000-0x1F3FFFFF | Flash or PC card window | Flash ID, file system, checksum, music reads |
| 0x1F400000 | OUT0 | Lines to the main-board ADC0834 and the H8 microcontroller |
| 0x1F400004-0x1F40000E | IN0-IN3 | Buttons, DIP switches, ADC data, card-present bits 10-11 of 0x1F400006 |
| 0x1F480000-0x1F48000E, 0x1F4C000C | ATA | CD-ROM, used only by the installer path |
| 0x1F500000 | Control and bank register | Bank switching and cartridge SDA direction |
| 0x1F520000 | Unknown | Read and written by the H8/JVS code; MAME maps nothing here |
| 0x1F560000 | ATAPI reset | Installer path |
| 0x1F5C0000 | Watchdog | Kicked every frame |
| 0x1F600000 | Dot-matrix display | Bit-banged, 16 rows of 64 bytes ("DOTMAT") |
| 0x1F620000-0x1F623FFF | M48T58 RTC and NVRAM | Clock, bookkeeping, settings |
| 0x1F640010 | I/O board 7-segment digits | Boot progress and error codes |
| 0x1F640088 | I/O board output byte 1 | Lamps |
| 0x1F640090, 0x1F640098 | I/O board output bytes 2 and 3 | Motors, reached through a pointer table at 0x8013C140 |
| 0x1F680000 | JVS | Network/JVS code |
| 0x1F6A0000 | Security cartridge lines | X76F041, DS2401 and ADC0838 |

**Pad wiring.** Pad order everywhere is left top, left middle, left bottom, right top, right middle, right bottom. A lamp is lit when its bit is 0.

| Pad | ADC channel | Motor port | Out bit | In bit | Lamp bit (0x1F640088) |
| --- | --- | --- | --- | --- | --- |
| Left top | 0 | 0x1F640090 | 0x80 | 0x01 | 0x20 |
| Left middle | 1 | 0x1F640090 | 0x40 | 0x02 | 0x02 |
| Left bottom | 2 | 0x1F640090 | 0x20 | 0x04 | 0x40 |
| Right top | 3 | 0x1F640090 | 0x08 | 0x10 | 0x08 |
| Right middle | 4 | 0x1F640098 | 0x01 | 0x08 | 0x10 |
| Right bottom | 5 | 0x1F640098 | 0x02 | 0x04 | 0x04 |

Start is lamp bit 0x01 and Select is 0x80.

**Other findings for the runtime.**

- The program clears RAM up to 0x803A1BC0, so it needs the full 4 MB of main RAM.
- With DIP switch 2 on, pad\_adc\_poll skips the ADC and reads values from a table at 0x801DAD58. This looks like the game's own I/O simulation mode, which may give a simple way to run the port before the pad model exists. Not yet confirmed.
- Lamps, motors and the dot matrix are skipped while the word at 0x801435A4 is nonzero.

**Ghidra setup.** Ghidra 12.2 with JDK 25 and the ghidra\_psx\_ldr 2026.11.08 release. Import with the PSX executable loader, set main RAM to 4 MB in the loader options, and let the PsyQ signature analyzer run. The library strings date from 1998 (sys.c 1.140), so pick the closest PsyQ version if asked. Then run FM\_ApplyLabels.java.

### 2026-11-19: Pad state machine and judging

The counter window is the whole time a pad is fully out and lit, plus the last 1-2% of its swing. The game holds a pad out for 40 frames (about 0.67 s) on the easiest setting down to 5 frames (about 83 ms) on the hardest, taken from a table of 12 stages by 8 levels at 0x8013F848. Frame times assume 60 Hz.

**How a swing works (padmode3\_attack, 0x8002FF6C).** Each pad reports a phase from 0 to 512:

1. **Rising.** The motor drives out, and phase is the position as a share of full travel, 0-255. It stops after 60 frames or at 85% of travel (218).
2. **Out and lit.** Phase is held at 256 for the hold time above.
3. **Retracting.** The motor drives in, and phase runs 256-511 as the pad comes back. After 60 frames the pad is idle, which counts as phase 512 (no hit).

**What counts as a hit.** The game compares each pad's position with the previous frame's, in the 0-255 units the I/O CHECK screen shows:

- While rising or retracting, a hit is a drop of more than 10 units.
- While out and lit, a hit is a drop of more than 15 units, or the pad pushed back below 65% of travel (166).
- After a hit, the pad ignores further hits for 15 frames and retracts.

**Judging (judge\_hit, 0x8003846C).** The phase at the moment of the hit is looked up in a table picked by stage and difficulty. In the widest table (0x8013F31C):

| Phase at hit | Result code | Meaning |
| --- | --- | --- |
| 0-215 | 4 | Early hit while rising (inferred) |
| 216-251 | 2 | Block |
| 252-259 | 1 | Counter (sets the counterattack flag) |
| 260-285 | 2 | Block |
| 286-447 | 3 | Late block (inferred) |
| 448 and up | 5 | Miss, full damage (inferred) |

The two harder tables narrow the counter band to 253-258 and 254-257, and the early band to 0-225 and 0-235. Since phase sits at exactly 256 for the whole lit hold, any hit during the hold is a counter in every table. Result codes 1 and 2 are confirmed by the code that handles them; the names for 3, 4 and 5 are inferred.

**What this means for the virtual pads.**

- **A punch must make the reported position drop by more than 15 units in one sample.** MAME's snap to rest (a drop of about 100) passes every case, so the VR pad can do the same.
- **Inherent latency.** Channels are read on alternate frames: left top, left bottom and right middle on one frame, the other three on the next. A one-sample glitch filter then delays each new value by one more read. A hit therefore registers 2-4 frames (33-67 ms) after the position changes, before any VR tracking delay.
- **Calibration at boot (padmode4\_calibrate).** The game drives each pad out for 180 frames, then in for 60, and records both ends. It trims 10% off the out position and uses 10% and 90% of the remaining travel as thresholds. The virtual pad has to settle at both ends within those times.
- **Motors.** After changing direction, a motor stays off for 13 frames before it can reverse.

**Lead on the attack patterns.** pad\_attack\_driver (0x80038288) launches each swing when a fight control block (pointer at 0x801DAB14) asks for one. It reads the pad mode from offset 0x70 and a flag from offset 0xD0 in that block; the 0xD0 flag is possibly the dummy-pad marker. Whatever writes that block holds the attack patterns, and that is the next place to look.

### 2026-11-19: Sound trace 1, the music engine stalls

The music engine is asked for music but never runs. The most likely cause is that MAME never raises the SPU interrupt the engine is driven by. A second trace is under way to confirm it.

| What the trace showed (error\_soundtrace1.log) | Meaning |
| --- | --- |
| sound\_init runs and g\_sound\_enabled becomes 1 | Sound is not switched off at boot |
| bgm\_request is called dozens of times; g\_bgm\_state only takes the values 1 and 10 | Music is requested, but the state machine never takes its first step (it would write 2 or 3) |
| card\_read\_clip, card\_stream\_read and card\_read\_clip2 never run | Nothing ever reads music from the card |

**Why the engine would stall.** The music engine's tick (sound\_tick, 0x8006DD80) is not called from the frame loop. sound\_init uploads a 128-byte silent sample to SPU RAM 0x1700. It sets the SPU IRQ address to 0x1738 inside that sample and registers 0x8006C450 as the SPU IRQ callback. Voice 7 plays the sample (the restarts at about 25 per second seen in the first SPU logs). Each time the SPU reads 0x1738, the IRQ fires and the callback runs sound\_tick. Without the IRQ, the state machine never advances, and the SPU keeps streaming the empty buffer.

**Trace 2 (sound\_trace2.txt)** logs the IRQ setup, the IRQ callback, sound\_tick and writes to the SPU IRQ address and control registers. If the setup and the IRQ address 0x2E7 (0x1738 / 8) appear but the callback never does, the fault is in MAME's SPU IRQ emulation. The game and the dump would then be fine, and the port's runtime only has to raise this interrupt when the voice reaches the address.

**Watchpoint note.** In MAME's debugger, RAM watchpoints match the 0x80… addresses the game uses, not the physical ones.

**Trace 2 result (error.log, 22:46).** The game sets the IRQ address to 0x2E7 and re-arms the SPU IRQ 1,842 times, but spu\_irq\_callback and sound\_tick never run once. The re-arming comes from 0x8006C364, which is called about every other frame. Each call keys on voice 7 (SpuSetKey), then resets the IRQ enable (the 0xC000 and 0xC040 control writes). So the design is one sound tick per kick, run from the interrupt. MAME's SPU does model voice IRQs, so the break is either the IRQ never being raised for this sample or the CPU never taking interrupt 9. Trace 3 (sound\_trace3.txt) logs the interrupt mask and acknowledgements to tell the two apart. The callback is registered with libetc's InterruptCallback(9, ...), so it depends on interrupt 9 being both raised and unmasked.

**Trace 3 result (error.log, 23:11): MAME never raises the SPU interrupt.** The game unmasks interrupt 9: I\_MASK is written as 0x269 (bit 9 = 0x200) 4,056 times. Over 1,031 SPU kicks it acknowledged timer, controller and DMA interrupts, but never interrupt 9, and the callback never ran. The game and the dump are fine. The port's runtime has to raise the SPU IRQ when a voice reads the IRQ address, as real hardware does.

**Workaround for the MAME test bench (sound\_fix\_test.txt).** At the program entry, the script patches the instruction at 0x8006C388 from `jal SpuSetIRQ` to `jal spu_irq_callback` (0x0C01B114). Each SPU kick then runs the sound tick directly from the main loop instead of from the missing interrupt. The patch is in RAM only and is not yet tested.

**Workaround result (2026-11-19, tested).** The patch gives partial sound. After credits are added, the intro and the voiced cutscenes play, but the level select menu and gameplay stay silent. The kick that now calls the sound tick runs from the vblank callback (0x8002CF04) every frame. So whatever plays in level select and fights needs something the patch doesn't supply. Candidates are streamed music, which uses card\_stream\_read and a ring buffer at SPU RAM 0xD000-0xFFFF, or a second IRQ address. sound\_fix\_trace.txt keeps the patch and logs music requests, card reads, the stream state byte at 0x80144FF5 and any change of the SPU IRQ address through to a fight.

**Workaround trace result (error\_soundfix1 run, 23:40).** Cutscene voices load through music states 10-13 with card\_read\_clip2, so that path works. After the cutscene, the music state goes back to 1 and stays there while requests keep coming, and nothing more is read from the card. Of state 1's two checks, the stream byte at 0x80144FF5 is clear, which leaves SpuIsTransferCompleted (0x8013A934). That function asks the BIOS (TestEvent) whether the SPU DMA transfer has finished, and in MAME it apparently never says yes. This is a second interrupt or event gap of the same kind; it is inferred, not yet traced. The log also shows MAME leaves the SPU voice current-volume registers (0x1F801E00-0x1F801E0F) unmapped; SpuGetVoiceAttr reads them for voices 2 and 3 during play. sound\_fix\_test2.txt adds a second RAM patch that makes SpuIsTransferCompleted return 1.

**Result: sound fixed in MAME (2026-11-19).** With both RAM patches (sound\_fix\_test2.txt), all sound plays: attract, cutscenes, level select and fights. F:\\FightingMania\\tools\\mame\\fm\_sound.bat runs the game this way. Neither patch touches the game files.

**Two requirements for the port's runtime:**

1. Raise the SPU interrupt (interrupt 9) when a voice reads the SPU IRQ address. The music engine is clocked by voice 7 reaching 0x1738.
2. Report SPU DMA transfers as complete, through the BIOS event that SpuIsTransferCompleted tests, or no music starts after a cutscene.

### 2026-11-20: R3-R5 in brief (details in the tracker, t509-t514)

psxrecomp573 (CorrieDivitt/psxrecomp573, branch sys573) runs the recompiled 700B01 BIOS with runtime573 on Expansion 1, 4 MB RAM and 2 MB VRAM. The BIOS checks the board (GX700 CHECK), loads the game from the onboard flash and enters it at 0x8002CCFC. The game itself is recompiled from game/seeds.txt (3,438 seeds, 7,925 functions) and runs its attract mode on the software and OpenGL renderers.

### 2026-11-20: R6, playable on PC with music

**Result.** From a cold boot the recompiled game takes coins, starts, shows the cautions, course select and intro, and plays a full stage 1 fight against Zeed from keyboard input: lit pads, GOOD hits, combos, the special attack and Game Over all work. After the SPU DMA fix below, the fight has sound throughout (it was silent before); it has not yet been compared with MAME by ear. The operator menu (F2) works too. Tested in the cloud build (Linux, SDL2, software and OpenGL renderers, plus a real SDL window under Xvfb for the keyboard path), then built and played on Windows.

**Keyboard (port/fm_board.c).** Sampled each time the game reads the I/O ports. 5 coin, 1 start, arrows Select L/R, F2 test, 9 service; pads W S X (left top, middle, bottom) and O L . (right), with numpad 7 4 1 and 9 6 3 as alternatives. A pad key holds the pad at rest for at least 0.1 s, so a quick tap still covers the game's 2-4 frame read. The lit pads show in the window's top-left corner. For tests without a keyboard: `FM573_SCRIPT` (a frame:inputs timeline) and the debug-server command `mod_cmd fm573` (status, lamp and motor log, hold, tap). Port/README.md has the table.

**Boot timing to know.** The game's flash check ("CHECKING... %") ends around frame 2,800 (about 47 s at 60 Hz). Coins before the title screen are ignored. Pad calibration drives all six pads out at frame 2,452 and back in at 2,645.

**Sound: SPU IRQ (t508) works; the music engine needed faster SPU DMA.**

| Check | Finding |
| --- | --- |
| SPU IRQ at 0x1738 | psxrecomp573 raises interrupt 9 when voice 7 reads the IRQ address (10,575 SPU interrupts by frame 13,000), and the music engine's state machine advances from it. This is the part MAME gets wrong |
| Music engine before the fix | Stuck in state 1 (g_bgm_state 0x80144FFF) exactly as in MAME: only the cutscene voices played, attract and fights were silent |
| Cause | sound_init (frame 2,451) calls SpuWrite with no transfer callback, which clears libspu's "transfer done" flag (0x8017A1FC), then installs the stream callback 0x8006C47C a few instructions later. libspu's DMA handler (0x80138B14) delivers the HwSPU/EvSpCOMP event only when no callback is set. The SPU DMA completion has to arrive inside those few instructions; if it arrives later, the event is never delivered and SpuIsTransferCompleted never returns 1 |
| Why it arrived late | psxrecomp573 charged 48 cycles per SPU DMA word (Beetle's figure), so 32 words finished 1,536 cycles after the kick. psx-spx gives 4 clocks per word |
| Measured threshold | Music starts at 4, 16 and 32 cycles per word and stays stuck at 36, 40, 44 and 48 |
| Fix | psxrecomp573 runtime/src/dma.c: `DMA_SPU_CYCLES_PER_WORD` 48 to 4 (psx-spx). Completion is still deferred, so the MMX6 boot-storm guard that motivated the delay still holds. Not yet pushed to the fork |
| After the fix | The engine goes 1, 3, 4, 0 at boot and on every later music request. 30 s of fight audio has signal in every second (RMS 300-2,500 of 32,767), where it was all zeros before. Whether it sounds right still needs a listen next to MAME |

The MAME A/B on the same 700B01 BIOS is `mame.exe fghtmn -bios dsem2` with sound_fix_test2.txt (commands.md). MAME still needs both RAM patches: its SPU IRQ gap is not in our runtime, and its DMA-complete gap is the same timing issue as above.

**Interpreted code after game entry: none.** The run reports (psx_last_run_report.json, interp_detail) of two runs, one through boot, attract, coin-up, course select, the intro and a fight with 121 punches, the other through the operator menu, show 0 blocks and 0 instructions interpreted after game entry, 0 overlay-loader misses and 0 unknown dispatches. Before game entry the interpreter ran 1,681 blocks at 6 kernel-RAM addresses (the BIOS's install-at-runtime stubs, as intended), and 2 BIOS segment misses (0x9FC202A4 and 0xA0000500, one hit each). The text guard reports 14 "diverged pages" and a large native_blocked count; a byte compare of live RAM against the EXE shows every changed byte lies in the data area above 0x8013C000 (no function starts in any changed span), so no code is affected. No seeds were missing for the paths exercised. Not yet exercised: later stages, continue, the ending, the hard courses.

**Next.**
1. Done 2026-11-20: built on Windows with the cmake-clang-v1 pack and played from the keyboard; the user reports it works well. Notes for next time: `C:\Program Files\LLVM` targets the MSVC ABI (recompiler link fails with "duplicate resource: type MANIFEST", SDL3 headers do not compile), so load the pack's `env.bat` and delete build folders configured with another compiler; run `psxrecomp-bios.exe --config bios\700B01.toml` directly if `regen_bios.sh` leaves no KONAMI700B01_*.c; start the exe from the pack-loaded window, since its DLLs are not beside the exe.
2. A/B the sound against MAME -bios dsem2 by ear, or record both (`-wavwrite` in MAME, `audio_wav` in fm-runtime).
3. Push the dma.c change to psxrecomp573 and bump the submodule; commit fm_board.c and the docs.
4. Play through later stages to widen interpreter coverage, then R7: the OpenXR shell.
5. File the two PSXRecomp issues in the next entry (tracker t517).

### 2026-11-20: Findings to send upstream to PSXRecomp

Two R6 findings belong in the framework, mstan/psxrecomp, rather than in this game. Both are still present at upstream commit e8cae40 (2026-11-19). The plan is to file them as issues (tracker t517). Nothing from port/fm_board.c or the docs goes upstream, because the framework takes no game-specific code (CONTRIBUTING.md).

**1. Windows link fails with a standalone LLVM: "duplicate resource: type MANIFEST".**
- Repro: configure psxrecomp/recompiler with `C:\Program Files\LLVM\bin\clang++.exe` (GNU-style driver, MSVC target) and Ninja. Every object compiles, then both psxrecomp-bios.exe and psxrecomp-game.exe fail to link: `lld-link: error: duplicate resource: type MANIFEST (ID 24)/name ID 1/language 1033, in CMakeFiles/psxrecomp-game_manifest.dir/psxrecomp-game_manifest.rc.res and in psxrecomp-game.exe.manifest.res`.
- Cause: `cmake/psx_windows_manifest.cmake` chooses the manifest method with `if(MSVC)`. That clang is not `MSVC` to CMake (it only simulates it), so the function takes the MinGW branch and adds an RT_MANIFEST resource, while CMake's MSVC-ABI link rule also passes `/MANIFEST:EMBED`.
- Likely fix: also take the MSVC branch when `CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC"`, or disable CMake's own manifest for that case. Untested: we had no Windows box to try it on, and the cmake-clang-v1 pack builds fine, so the workaround is to use the pack.
- Related: the `runtime/runtime.cmake` SDL3 error says the compiler "searches its own sysroot, not the host's /usr/include". On Windows the real cause was the same wrong compiler; the message could name the pack's `env.bat`.

**2. SPU DMA at 48 cycles per word is too slow for at least one game that works on hardware.**
- `runtime/src/dma.c` charges `DMA_SPU_CYCLES_PER_WORD` 48 (Beetle: extra_cyc_overhead 47 + 1). psx-spx gives 4 clocks per word for DMA4.
- Evidence: Fighting Mania's sound init calls libspu SpuWrite with no transfer callback (which clears `_spu_inTransfer`), then installs a callback a few instructions later. libspu's DMA handler delivers HwSPU/EvSpCOMP only when no callback is set, so the completion IRQ must land in that gap or SpuIsTransferCompleted never returns 1 and the music engine waits forever. Measured threshold in this runtime: music starts at 4, 16 and 32 cycles per word; stuck at 36, 40, 44 and 48. Any PS1 title using libspu the same way would hang the same way.
- What to propose: evidence, not a constant. Our fork uses 4, but the faithful model is that the CPU stalls on RAM and I/O reads while a non-chopping DMA runs (psx-spx, "DMA Channels"). Upstream's `memory.c` already lists this as unmodeled (the "DMACycleSteal residual" comment). Let them choose between the constant and that model, and keep our fork in line with what they decide.

**Not sent:** `tools/regen_bios.sh` produced no KONAMI700B01_*.c when run with the pack's busybox bash from a Command Prompt (running `psxrecomp-bios.exe --config bios\700B01.toml` directly worked). Its output was not captured, so there is nothing concrete to report yet. If it happens again, save the output and file it.

### 2026-11-20: Cabinet reference found: the operator's manual

- **Manual.** "Fighting/Punch Mania: Fist of the North Star Operator's Manual" (Konami PN 0000077559, GQ918-JA, Japanese, scanned) is on the Internet Archive: https://archive.org/details/fighting-punch-mania-manual (PDF 66 MB; uploaded 2025-11, the page credits taro and spicyjpeg). The Punch Mania 2 manual is at https://archive.org/details/punch-mania-2-manual.
- **Dimensions (manual p.8, section 1 "Specifications", with front and side elevation drawings):** 870 mm wide, 1,240 mm deep, 1,905 mm high (about 1,480 mm wide and taller with the POP signs fitted), about 233 kg, 20-inch CRT, 145 W. Japanese resellers list the same 870 x 1,240 x 1,905 mm (235 kg).
- **Parts (manual p.10, section 2 "Names of parts", two perspective drawings):** dot-matrix LED display in the marquee with a speaker each side; six punch pads in two columns beside the recessed monitor, behind a safety bar; monitor glass; glove holders; a small panel below the pads with the Start button and two Select buttons; coin door below. The test mode's display check scrolls "RED", "GREEN", "ORANGE", so the dot matrix is a red/green two-colour LED panel (orange = both). The Start button's LED is green.
- **What the runtime already has for lights:** runtime573 decodes the six pad lamps and the Start and Select lamps from I/O board byte 0x1F640088 (`sys573_outputs.lamps`). The dot matrix (0x1F600000, bit-banged, "DOTMAT") is only counted, not decoded: that needs the protocol worked out from the game's routine.
- **Pad motion.** On the real machine the pads rest against the side walls of the monitor recess and swing out on arms; fm_vr.c currently slides them straight forward.

### 2026-11-20: 3D assets for R7 (tracker t706)

- **Punch pad: usable.** jencolr's "KONAMI FIGHTING MANIA ARCADE PUNCH PAD" (Thingiverse thing:6893886, 30 Dec 2024) was made to rebuild a real cabinet's pads, so it should be the real shape and size. Files: PAD_-_PUNCH_PAD_SHELL.stl (the pad itself), PAD_-_LED_PCB_SUPPORT.stl, PAD_-_BOTTOM_ENCLOSURE.stl, PAD_-_FIXING_SCREW.stl and PAD_-_FIXING_NUT.stl; the three MOULD_ files are casting moulds and not needed. STL only, so no colours or textures; the pad's surface and lit window will be our own materials. Licence CC BY-SA: credit jencolr, and any mesh we derive from it is shared under CC BY-SA too (our code is unaffected).
- **Cabinet: no public model found.** Searches of Thingiverse, Sketchfab, CGTrader and TurboSquid turned up only generic upright cabinets and boxing machines. Model it ourselves from photos and the known size (about 1.88 m x 0.86 m x 1.22 m). Keep Konami's cabinet artwork out of the repo.
- **Gloves for the controllers:** Sketchfab "Boxing Gloves (right handed)" (low-poly, game-ready LODs, CC BY) is the best free candidate; CGTrader's free "Low Poly Boxing Glove" (left and right, royalty-free licence) is the fallback.

### 2026-11-20: R7 started, host scene layer and first cabinet

R7 plan and decision: docs/runtime-plan.md, "R7 plan". Written today, compiled for Linux and checked for Windows with MinGW (syntax), not yet run on a headset:

- **psxrecomp573: `psx_mod_openxr_scene(draw, user, near_m, far_m)`.** At each fresh native present the runtime copies the composed game frame (display-encoded, desktop post-processing applied) into a texture, opens an XR frame and calls the plugin's draw once per eye with an FBO (swapchain colour + private DEPTH24_STENCIL8), column-major view and projection in raw LOCAL space, the eye pose, the recentre origin and the game texture. It saves and restores the GL state the native renderer relies on. Exclusive with the native surface and the guest stereo path. Files: runtime/include/mod_plugins.h, runtime/include/psx_openxr.h, runtime/src/psx_openxr.c (`psx_openxr_eye_scene`), runtime/src/gpu_gl_renderer.c (`openxr_present_scene`, `openxr_copy_scene`), docs/OPENXR_RENDERING.md. Generic: a candidate for upstream once it works on a headset.
- **port/fm_vr.c (new).** Boxes at estimated sizes: floor, cabinet body, screen with the game texture, six pads that stand out up to 14 cm as runtime573's motor model reports (50 rest to 150 out) and turn bright red when their lamp bit is set, and red boxes on the controller grip poses. A controller inside an extended pad's face counts as that pad's key (bits 16-21 in fm_board.c's input word), with the keyboard's 0.1 s minimum hold.
- **Placement.** XR LOCAL space has no floor, so the cabinet's front is 0.95 m in front of the head position at recentre, turned to the head's yaw, and the floor is `FM573_VR_HEIGHT` (default 1.65 m) below it.
- **Turn on:** a `-DPSX_OPENXR=ON` build, `PSX_OPENXR_ENABLE=1` (GL 4.6 context) and `FM573_VR=1`. Without those, or without a headset, the game stays flat; checked in the cloud build that coins and start still work with FM573_VR=1 on a non-XR build.
- **Known limits of this first version:** the cabinet is drawn at the game's 60 Hz present rate (the headset reprojects); pads do not yet resist or spring back from a punch; no haptics; no controller buttons for coin, start or recentre yet; all sizes are estimates until the pad mesh and photos (t706).

**First headset test (2026-11-20, Quest via Virtual Desktop over Air Link, so the VDXR OpenXR runtime):** the game shows on the cabinet screen the right way up, with sound; the cabinet stays put as the head moves; the pads move and light in time with the game. **Correction (user, later the same evening): the controllers have never worked in any test**; no controller boxes, gloves or punches have been seen. Earlier notes saying punches registered were a misunderstanding.

**Touch controller buttons (added after the test, not yet tried on the headset):** Y = coin (one 0.1 s pulse per press), A = Start, left stick pushed any way = Select L, right stick pushed = Select R, right stick click = Test. In fm_vr.c `buttons_update`, sampled once per guest frame through `psx_mod_openxr_input` outside the XR frame, ORed into fm_board.c's input word.

**Controllers: solved 2026-11-20.** The cause was a setting in Virtual Desktop (found by the user; which setting is still to be written here), not the code. With it changed the controllers work.

**Haptics and clean exit (2026-11-20, not yet tried).** psxrecomp573 now creates a vibration output action bound to `/user/hand/{left,right}/output/haptic` (Touch and simple profiles) and exposes `psx_mod_openxr_haptic(hand, amplitude, ms)` for the presenting thread. fm_vr.c vibrates a controller when its fist newly enters a pad: amplitude 1.0 for 80 ms on a lit pad, 0.5 for 40 ms otherwise. Closing the window used to hang under VDXR: a main-thread sample in a freeze dump sat in a condition-variable wait inside virtualdesktop-openxr.dll, and the shutdown path destroyed a running session without ending it. `psx_openxr_shutdown` now calls `xrRequestExitSession`, keeps an empty frame loop going until the session reaches STOPPING (events() then calls `xrEndSession`), bounded at 1.5 s, and only then destroys everything. The flat build closes cleanly (checked in the cloud with a real window close). **That was not enough: it still hung (user, 21:57).** The run report showed the exit went through atexit, and main.cpp's window-close handlers call `shutdown_runtime()` then `std::exit(0)` directly, so `gl_renderer_shutdown` (and with it `psx_openxr_shutdown`) never ran: the process exited with the VR session alive. `shutdown_runtime()` now stops the render thread and calls `psx_openxr_shutdown()` when GL is active (both idempotent). Untested on the headset.

**Exit fix confirmed and fast boot confirmed by the user (22:39).**

**Smear on horizontal head turns (2026-11-20, fix not yet tried).** The cabinet was drawn and submitted once per game present (60 Hz) while the headset runs faster, so the runtime reprojected every frame and the screen smeared when turning the head left or right. The scene now runs on its own XR thread with a shared GL context, paced by `xrWaitFrame` at the headset's rate; the composing thread hands each fresh game frame over through three fenced shared textures. The XR thread owns the session, samples input and controller poses (now passed as `PSXModOpenXRSceneEye.hands`), and ends the session itself on stop. `gl_renderer_xr_scene_stop()` is called from `shutdown_runtime()` and from the renderer's teardown before `psx_openxr_shutdown()`.

**Smear fix result: confirmed by the user (2026-11-20 late), the left/right blur is gone.** **Stick mapping changed (23:05):** either stick pushed left = Select L, pushed right = Select R.

**Fast boot (2026-11-20).** New framework call `psx_mod_set_fast_forward(on)` (main.cpp; acts like holding Tab, same speed cap `PSX_FAST_FORWARD_SPEED`, guest timing unchanged). fm_board.c holds it through the first 2,850 frames (BIOS boot, pad calibration, flash check) or until coin/start/test; `FM573_FAST_BOOT=0` turns it off. In the cloud window build (CPU-bound, about 110 fps) boot to frame 2,850 went from 51 s to 27 s; a faster PC should do better. A save state taken at the title screen would be faster still, but psxrecomp save states do not include runtime573's board state (flash bank, RTC, cartridge, pads), so that needs work first.

Earlier notes on the hunt:  In every test the status lights under the screen are orange: the session is focused, but the controller pose actions are not active, and no button press shows either, so the game receives no controller actions at all (the headset itself sees the controllers; the Meta button overlay works). The fork's OpenXR input suggests bindings only for `/interaction_profiles/oculus/touch_controller`. Upstream reports Quest 3 via Virtual Desktop/VDXR working with mapped input, so the next step is data: `F:\FightingMania\vr_diag.bat` starts VR with the debug server and saves `openxr_stats`, `openxr_input` and `openxr_hands` to `work\xr_diag.txt`. **Diagnosis so far (vr_diag.bat, runtime "VirtualDesktopXR"):** session state 5 (FOCUSED); `xrSuggestInteractionProfileBindings` returns XR_SUCCESS for oculus/touch_controller and for the khr/simple_controller fallback added during this hunt; `xrGetCurrentInteractionProfile` returns no profile for /user/hand/left or /user/hand/right, so every action (poses, buttons, sticks) is inactive. Per the OpenXR spec a null profile means the runtime is not binding any of the suggested profiles to a device. Not yet known whether this is specific to VDXR or to this app; next is an A/B with another runtime and a check that other OpenXR games get controllers through VDXR. New diagnostics in openxr_stats: `hand_profile`, `touch_bindings_result`, `simple_bindings_result`. While chasing this, two changes were made that are worth keeping anyway: actions are sampled on the presenting thread before each frame and handed to the scene (`PSXModOpenXRSceneEye.input`) instead of being read from the emulation thread, and fm_vr.c draws a simple glove at the grip pose (aim pose as fallback) with status lights (red unfocused, orange actions inactive, yellow active but untracked, green grip tracked, blue aim only; a small blue square when a button or trigger is down).

**What the first test was checking:** the game picture on the cabinet screen the right way up and not too dark or washed out; the cabinet steady in the room when you move your head; pads moving out and lighting in time with the game; your controllers in the right place; a punch on a lit pad registering as GOOD.

### 2026-11-20: R7 pads on hinges, pad mesh, Start/Select buttons and lamps

Built and smoke-tested in the cloud (Linux, flat window, clean exit), rendered with no headset through `tools/vr_preview.c`, then **tested on the headset by the user the same night: works very well** (result and one open issue at the end of this entry).

- **Measurements taken from the manual's elevations (p.8, 3.70 mm per pixel in the 1500-px page image; p.10, p.33, p.37, p.43 for parts).** Cabinet frame = floor, centre of the front face, +x right, +y up, -z into the cabinet:
  - Body 870 x 1,240 x 1,905 mm. Shelf (top of the lower body) about 0.765 m. Recess opening about 0.84 to 1.69 m high and 0.76 m wide; the marquee box above it is about 0.196 m tall with a 0.44 m wide dot-matrix panel and a speaker each side.
  - Pad rows (pad centres) at about 1.513, 1.265 and 1.017 m. Hinge axes about 0.312 m either side of the centre line, on the recess's side columns; about 18 mm from the hinge axis to the pad's near edge, so a swung-out pad's centre is about 0.13 m in from its hinge and 0.18 m from the centre line. Two swung-out pads leave only about 0.14 m between them: on the real machine the pads sit in front of the monitor.
  - The plane the pads hang on (and the safety bar) leans back about 13.7 degrees: about 0.10 m behind the front at 0.765 m, 0.32 m behind at 1.67 m. **Corrected 2026-11-21: that lean is the safety bars' only. The pad hinges stand on a vertical plane; see the 2026-11-21 entry.**
  - Button panel about 0.76 to 0.80 m high and 0.44 m wide on the shelf between the glove holders: round Start in the middle (green LED), a triangular Select button each side.
  - 20-inch CRT taken as a 0.406 x 0.305 m picture, 0.27 m behind the pad plane (an estimate: the drawings do not dimension the monitor's depth).
- **Pad motion.** Rest = folded back against the recess side wall, face toward the centre; out = swung 90 degrees on the hinge to face the player. Angle = (`sys573_pad_position` - 50) / 100 x 90 degrees. `pad_frame()` in fm_vr.c builds the pad's frame (x from the hinge edge along the pad, y across, z out of the face) inside a "deck" frame leaning back by atan(0.2447).
- **Pad mesh pipeline.** `tools/make_vr_models.py --src <folder with the Thingiverse STLs> --out data573` writes `vr_pad_shell.fmm` (shell + back plate, 24,278 triangles, 0.225 x 0.194 x 0.075 m) and `vr_pad_led.fmm` (LED board holder, 860 triangles). Format "FMM1": uint32 vertex count, then 6 float32 per vertex (position, normal), 3 vertices per triangle, metres in the pad frame, normals smoothed below 40 degrees. STL orientation found by measurement: model +y is the domed face, the +z end is the hinge / LED-window side. The .fmm files live in `data573/` (git-ignored, derived from a CC BY-SA model: keep jencolr's credit if they are ever shipped). Without them fm_vr.c draws a plain block for each pad.
- **Lamps.** Pad n's LED holder glows red and a red block shows through the pad's window when `lamps` bit n is set. Start glows green on `SYS573_LAMP_START` (bit 6); both Select arrows glow amber on `SYS573_LAMP_SELECT` (bit 7, one lamp output for the pair).
- **Punches and buttons.** A fist (the front of the glove, 0.10 m ahead of the grip pose) within 0.125 m of a pad's centre counts as on it, once the pad is at least 25% out. A fist within 45 mm of Start or a Select button presses it (light buzz). Same haptics as before for pads.
- **Placement changed.** The player now stands 0.45 m from the cabinet's front (`FM_VR_STAND`), which puts swung-out pads about 0.75 m from the head. Was 0.95 m to a flat front.
- **Cabinet body** is still boxes, but in the manual's proportions: lower body with shelf and coin door, side columns, leaning back wall with the monitor, marquee box with a dark dot-matrix panel and speakers. Controller status lights moved to the front of the lower body, just under the shelf.
- **Preview tool.** `tools/vr_preview.c` links fm_vr.c against stubs and writes four views as PPM images (player's eye, front right, into the recess, the button shelf) for a given pad extension and lamp byte. Linux/SDL2 under Xvfb; build line in its header. `fm_vr_debug_draw()` in fm_vr.c exists only for it.
- **Manual PDF: not downloaded.** archive.org is refused by the network allowlist from both the cloud workspace and the PC-side shell (HTTP 403), so only page images could be read through the browser pane. Download by hand from https://archive.org/details/fighting-punch-mania-manual into `F:\FightingMania\work\models` (reference only, never commit).
- **Commits:** game repo `e48a270` and fork `72793630` (on `sys573`) hold everything up to the blur fix; both pushed by the user on 2026-11-20. The pad, button and cabinet work in this entry is in the game repo commit that follows `e48a270` (made at the end of the session; the fork did not change).

**Headset test (user, 2026-11-20 23:58): "It works very well."** The hinged pads, pad lights, lit Start/Select buttons and the resized cabinet were all accepted as they are; no changes to positions, reach or hit size were asked for.

**Open issue: the virtual Start/Select buttons are hard to press with the virtual hands.** Deferred by the user until the gloves and hand handling are polished. Likely causes to look at then (not yet investigated): the press point is the front of the fist, 0.10 m ahead of the grip pose, and must come within 45 mm (`BUTTON_HIT_R`) of a point 10 mm above each button; the buttons are small (28 to 30 mm radius), low (0.815 m) and set 0.07 m back on the shelf, under the swung-out bottom pads; the glove is drawn as boxes that do not show where the press point is; a press is level-triggered, with no travel, click or highlight to show it registered apart from a light buzz. Ideas: a larger or capsule-shaped press volume, a press point on the underside of the fist as well as the front, the button visibly sinking and lighting on touch, a stronger haptic tick. The controller buttons (A = Start, sticks = Select) are unaffected and remain the reliable way to press them.

### 2026-11-21: R7 cabinet model from the manual, glove mesh, easy buttons, dark room

Built in the cloud (Linux), rendered with no headset through `tools/vr_preview.c` (pads in and out, lamps, gloves, with and without the mesh files), and checked for syntax with clang `-std=c99 -pedantic`. **Not yet built on Windows or tried on the headset when this was written**; the result goes at the end of this entry.

- **Manual PDF is now local:** `F:\FightingMania\work\models\PunchMania_Manual.pdf` (76 pages; never commit). PDF page = printed page + 2: the p.8 elevations are PDF page 10, the p.10 parts drawings PDF page 12. 300-dpi crops used for measuring are in `work\r7`.
- **Correction to the 2026-11-20 measurements: the pad plane is vertical.** In the p.8 side elevation the line that leans 13.6 degrees is the safety bar. The pad hinges are on the upright front edges of the recess walls, about 0.335 m behind the cabinet's front-most point (the front of the padded roll), at every row. Yesterday's model leaned the pad plane with the bar, so the middle row is now 6 cm and the bottom row 12 cm further back; the top row has not moved. To make up for it the player now starts 0.40 m from the front (was 0.45), and `FM573_VR_STAND` changes it.
- **New reading of the lower front.** What was taken for the button panel (the plate with five circles) is the front of a padded roll, a horizontal cylinder 150 mm across and 566 mm long with its axis 0.763 m up. The Start and Select buttons are on the flat control panel behind it, at about 0.85 m, between the two glove holders (p.10). Each safety bar is one tube: from the marquee's underside it leans down to the roll's height and turns in to the end of the roll, with a foam sleeve over the middle.
- **Measurements (cabinet frame: floor, centre of the front-most point, +x right, +y up, depth = distance behind the front).** All in `port/fm_vr_model.h`.
  - Side panel outline (depth, height): lower front 0.080 from 0.062 to 0.683; steps back to 0.146 behind the roll up to the control panel at 0.843; recess front 0.345 up to 1.672; marquee face from (0.222, 1.704) up and forward to (0.151, 1.905); flat top back to depth 0.763; slope down to the back at (1.240, 1.672). The body stands 62 mm off the floor on its feet.
  - Roll: axis at depth 0.071, height 0.763, radius 0.075, half length 0.283. Safety bars 0.364 either side of the centre line, meeting the marquee underside at depth 0.300, height 1.686, slope 0.242 (13.6 degrees); sleeve from 1.608 down to 0.972.
  - Recess: inner half width 0.325 (hinge axes at 0.312), pad plane at depth 0.335, monitor glass 0.250 behind the pad plane and the picture 0.280 behind it (**estimates**: the drawings do not give the monitor's depth; the glass only has to clear a folded pad, which reaches 0.243). Picture centre 1.265 (the middle pad row). Pad rows unchanged: 1.513, 1.265, 1.017.
  - Marquee: centre housing 0.444 wide with a 0.38 x 0.11 dot-matrix window, a speaker panel each side with a 0.12 grille. Coin door 0.216 x 0.548 on the lower front, kick plate along the bottom.
- **Code layout.** `port/fm_vr_model.c/.h` (new, no GL): a small mesh builder (boxes, extruded outlines, cylinders, swept tubes, ellipsoids, rings) and three models: `fm_model_cabinet` (3,320 triangles, vertex colours), `fm_model_room`, `fm_model_glove` (the stand-in). `port/fm_vr.c` uploads them once and keeps only what moves or lights: pads, buttons, picture, dot-matrix window, glass, gloves, lamps. Vertex format is now 11 floats (position, normal, uv, colour). Colours are a table of plain finishes at the top of the cabinet section in fm_vr_model.c (`C_BODY`, `C_SIDE`, `C_PANEL`, `C_METAL`, ...): charcoal body, grey panel and metal, black foam. **They are guesses, not taken from a photo of the machine.** No artwork anywhere.
- **Lighting (user request: no ambient, soft wall lights, red pad lamps easy to see).** The shader's fixed ambient + sun is gone. Mode 0 is lit only by up to 20 point lamps with a soft wrap and a reach (the distance at which the light halves): eight room lamps (an upright light bar on the wall with the pool it throws; six blue-white around the walls, two whiter behind the player that show the cabinet's front and the gloves), the monitor's glow, a red lamp on each lit pad (it spills on the recess and on a glove held near it), and green/amber on the lit Start/Select. Room: 5.0 x 4.9 x 2.6 m, dark floor and ceiling. `FM573_VR_LIGHT` scales the room lamps (0 to 3, default 1). The dot-matrix window is drawn as unlit LED dots (shader mode 3) until it is decoded (t707). The monitor glass is a 3.5% veil drawn last.
- **Glove (t708).** The user downloaded Sketchfab "boxing gloves" by ayumi ikeda (rxf10240), CC BY 4.0, https://sketchfab.com/3d-models/boxing-gloves-9d244a5bfaf84ea398cff99154e99eab, into `work\models\gloves` (scene.gltf, scene.bin; 5,264 triangles, a left-hand glove on a T-pose avatar; its texture is plain red with a logo patch and is not used). `tools/make_vr_models.py` now also reads glTF/GLB (pure Python) and writes `data573\vr_glove.fmm` in the glove frame: origin in the palm, -z out through the knuckles, +y the thumb side, +x the palm side. Model axes for this glove: knuckles +x, thumb +z; the palm point is taken 85 mm behind the front of the glove, 25 mm to the palm side and 10 mm to the thumb side of the cuff's centre. fm_vr.c mirrors the mesh for the right hand. Not committed (git-ignored `data573/`); keep the credit if it ever ships. Without the file a plain glove made of ellipsoids is drawn.
- **Where the glove sits on the controller.** Its palm is at the grip pose's position; its knuckles point along the **aim** pose's forward line, thumb side along aim +y. Reason: by the OpenXR definition the grip pose's -z runs up through the fist (little finger to thumb), not out through the knuckles, so yesterday's "front of the fist, 0.10 m along grip -z" was really a point above the hand. That is very likely why the buttons were hard to press, and it went unnoticed on the pads because their hit radius is 0.125 m. If the aim pose is not tracked the grip pose tipped down 0.87 rad is used; if only the aim pose is tracked the glove is drawn blue as before. **Unverified on a headset:** how well the aim line matches the forearm with Touch controllers through Virtual Desktop. `FM573_VR_GLOVE_PITCH` (degrees) tips the gloves without a rebuild; once the right value is known, fold it into the default.
- **Punch point** is now the front of the knuckles, 70 mm ahead of the palm along the glove's forward line (`GLOVE_FRONT`). Pad hit test otherwise unchanged (0.125 m from the pad's centre, pad at least 25% out).
- **Buttons (the known issue).** The mitt is treated as a 70 mm ball. A button is pressed when the ball's skin comes down onto its top within 55 mm of the button's axis, so any part of the glove works: knuckles, underside, side. Of two buttons in reach the nearer to the ball's centre wins, so the wide glove never presses two. Once pressed it stays pressed until the glove lifts 2 cm clear (no chatter). A held button, from a glove or from the controller's own button, sinks 8 mm and lights; a glove press gives a 0.8 / 45 ms click. Buttons are now 90 mm apart (were 75) at depth 0.190, on the panel at 0.848 m (were at 0.815 m on a shelf under the pads).
- **Controller status lights** moved to the front of the lower body under the roll (x = +/-0.33, 0.64 m) and green is dimmer, so they do not compete with the pad lamps.
- **Preview tool:** eight views now, a colour-bar picture on the monitor, optional gloves (4th argument). The build line gained `port/fm_vr_model.c` (docs/commands.md).
- **Not done:** pads that give and spring back when punched (t702), a recentre button (t703), the marquee display (t707), cords on the gloves and photo-true colours.

**First headset test (user, 2026-11-21 00:49): "looks really good for a first pass."** Three things came back, all changed the same night (not yet re-tested when this was written):

- **Floor too low -> the headset's own floor.** The floor was a fixed 1.65 m below the head at recentre. psxrecomp573 now creates a STAGE reference space next to LOCAL (optional: a runtime without one is fine) and locates it each frame: new `psx_openxr_floor(float *y_m)` (runtime/src/psx_openxr.c, psx_openxr.h) and two new fields at the end of `PSXModOpenXRSceneEye`, `floor_valid` and `floor_y_m` (mod_plugins.h; filled in gpu_gl_renderer.c `openxr_copy_scene`), the floor's height in raw LOCAL metres. fm_vr.c stands the cabinet on it when `floor_valid` is set. `FM573_VR_HEIGHT`, if set, turns that off and uses the given eye height as before; new `FM573_VR_FLOOR` raises (+) or lowers (-) the floor in metres either way. fm_vr.c prints one `[fm_vr] floor: ...` line saying which floor is in use. **Unverified:** that VDXR reports a STAGE space with the Quest's floor level; if it does not, the old 1.65 m estimate still applies and FM573_VR_HEIGHT is the fix. Fork change checked for syntax with MinGW; fork commit and submodule bump still to do.
- **Pad lamps lit the whole face -> lamp recessed in the pad's pocket.** The pad no longer changes colour when lit, and the red block that filled the pocket is gone. The lamp is the LED board mesh down in the pocket on the pad's hinge (outer) side (x 20 to 62 mm from the hinge edge, top 44 mm above the back plate, 26 to 31 mm below the face); it glows red, and two small red lamps just above it light only the pocket's walls. The user referred to a picture that did not reach the chat; this follows the pad mesh's own pocket.
- **Hand tracking (question, nothing built yet).** Two routes through Virtual Desktop. (1) No code: with hand tracking on in the Quest and in Virtual Desktop, VD can present tracked hands to PC games as emulated controllers, so the existing gloves should follow bare hands. (2) Native: since VD 1.30 hand joints are forwarded to the PC through VDXR (Virtual Desktop on the Quest: Settings -> Streaming -> Advanced Options -> "Forward tracking data to PC"); the fork would enable `XR_EXT_hand_tracking`, locate the joints and hand them to the scene, and fm_vr.c would place each glove from the palm and knuckle joints. Caveats to expect: camera hand tracking loses fast punches and closed fists more than controllers do, there is no vibration, and VDXR is reported to give joint data even while controllers are held, so "is this a hand or a controller" needs its own check. Sources: https://mixed-news.com/en/virtual-desktop-update-enables-quest-hand-tracking-on-pc-via-vdxr/ , https://community.khronos.org/t/handjointlocations-all-wrong/111702 , https://uploadvr.com/virtual-desktop-oculus-quest , https://discussions.unity.com/t/xrhands-istracked-detection-is-unreliable/942254
- **The Virtual Desktop setting that fixed the controllers on 2026-11-20 (confirmed by the user 2026-11-21): Streaming -> "Track Controllers" has to be on.** Without it the PC game sees no controller poses or buttons (the orange status lights). Same symptom and fix described at https://forums.flightsimulator.com/t/quest-3-controllers-not-showing-in-msfs-2024/773811

**Second headset test (user, 2026-11-21 01:07):** the recessed pad lamps "look a lot better". **The headset's floor did not work: the floor came out "very low", worse than the 1.65 m estimate.** The user suspects their Quest boundary. Decision: look at it in the testing phase (tracker t709), and add a quick fix instead. Changes made the same night (not yet tried on the headset when this was written):

- **Headset floor is now off by default.** The fork's STAGE-space floor (`floor_valid`, `floor_y_m`) stays in, but fm_vr.c uses it only with `FM573_VR_HEADSET_FLOOR=1`. The default is again 1.65 m (`FM573_VR_HEIGHT`) below the head at recentre. At start fm_vr.c prints `[fm_vr] floor: the headset puts its floor X m below the head at recentre; using Y m`, which gives the number to look at for t709 (things to check then: the Quest's own floor level and boundary type, whether VDXR's STAGE origin is really on the floor, and how it relates to Virtual Desktop's own recentring).
- **Move the world with both grips.** While both grip (squeeze) buttons are held past 0.75 and both gloves are tracked, the floor and the cabinet on it follow the average height of the two hands; releasing either below 0.40 lets go. Height only. Short buzz on taking hold and on letting go. While the world is held the gloves do not punch, press or move the slider. `grab_update()` in fm_vr.c; the amount is `s_floor_adjust`, limited to +/-1.5 m.
- **Room light slider.** A dark plate on the outside of the right side panel, facing the player (x 0.435 to 0.555, 0.925 to 1.375 m high, at the recess front), with an upright track 0.30 m long at x = 0.495 from 1.00 m (lights off) to 1.30 m (brightest), ticks every tenth, a bright square above the top and a dim one below the bottom, and a knob that glows a little so it can be found in the dark. A glove that touches the knob (within 6 cm of it in height, within 8 cm of the track) takes hold; the knob follows that glove's height until the glove moves away. Room light level = 3 x travel squared, so the default 1.0 is at 58% of the travel. Light ticks in the controller as it moves. `slider_update()` in fm_vr.c, geometry in fm_vr_model.c. Not part of the real machine.
- **Both are remembered:** written to `data573\vr_settings.txt` (`floor <metres>`, `light <level>`; git-ignored with the rest of data573) when the grips or the knob are let go, and read at the next start. `FM573_VR_FLOOR` and `FM573_VR_LIGHT`, when set, win over the file. Delete the file to go back to the defaults.
- **Preview tool:** ten views now (the last is the slider), and a self-test as the 5th argument that pushes the slider to the top and raises the world 0.20 m with made-up controller data, then checks the saved file (it passed).

**Third headset test (user, 2026-11-21 01:18): "those changes were good"** (moving the world with both grips, the room light slider). Next step started the same night, with one addition from the user (a slider for the pad lamps). Not yet tried on the headset when this was written:

- **Pad hinge physics (t702; also the user's wish-list line "physics on the pads so they can be hit softly and bounce back on their hinge realistically").** The old rule (a glove within 0.125 m of a pad = that pad's key = MAME's snap to rest) is replaced by a push on the hinge:
  - **runtime573:** new `sys573_set_pad_push(s, pad, limit, velocity)`. A pad cannot be further out than `limit` (game units 50 to 150; 150 or more = nothing in the way) and, while held back, moves at `velocity` units/s. When the push ends the pad keeps that speed as a "knock" on top of the motor's 200 units/s, the knock dies away with a time constant of 0.08 s, the pad bounces off its rest stop keeping 30% of its speed (if over 60 units/s), and the motor takes over. With no push and no knock the code path is the old one, so the MAME-style motor model, the boot calibration and the keyboard's snap are unchanged. Constants are guesses, not measured (`PAD_KNOCK_TAU`, `PAD_BOUNCE` in sys573.c). Unit test added in tests/test_sys573.c (soft push, hold, release, punch, return); all runtime573 tests pass.
  - **fm_vr.c `pads_touch_update()`:** the mitt is a 70 mm ball and a pad is a slab on an upright hinge. In the pad plane's frame, with the ball's centre at distance rho and direction phi from the hinge axis, the furthest-out pad angle that keeps the face (68 mm above the back plate) off the ball is `phi + 90 deg - asin((0.068 + 0.070) / rho)`; it applies when the ball is level with the pad (within 0.132 m of the row height), meets it along its length, and is on the face's side, or was on the last frame (so a fast punch cannot pass through between frames). The limit's rate of change is the push velocity. The pad is drawn at min(board position, limit), so it gives under the glove at once. Buzz on contact: 0.25 plus speed/1500, plus 0.3 on a lit pad.
  - **Hand-over between threads:** the XR thread keeps, per pad, the furthest-in limit since the emulation thread last took it; `fm_vr_pad_pushes()` (called from fm_board.c's input poll, about 60 Hz) hands them to `sys573_set_pad_push`. If the scene stops drawing for 30 polls the pads are freed.
  - **What the game then sees** (offline simulation with the real sys573.c: 90 Hz glove, 60 Hz polls, the game's every-other-frame sampling, glove on the middle of a fully-out pad; the game's rule is a drop of more than 15 units between samples, or past 65% of travel): a 3 cm tap at 0.2 to 1.0 m/s is **not** a hit (drops 4 to 13 units), at 2 m/s it is (18.5); pushing 8 cm in is a hit at any speed (past 65%); a 20 cm punch is always a hit (15 to 90). So a tap or a rest of the glove only moves the pad; a punch or a firm push counts. **If hits prove too hard or too easy on the headset** the levers are the ball's radius, `PAD_FACE`, and the knock constants; and `FM573_VR_PAD_SNAP=1` brings back the old touch-is-a-punch rule for comparison.
- **Pad lamp slider (user request).** A second plate and slider on the left side panel, mirror of the room light slider, with red markers and a red knob. Brightness 0 to 2, default 1 (middle): up to 1 the LED board's red and its pocket light scale down to nothing; above 1 the LED goes toward white-hot and the pocket light grows a little (reach 30 to 40 mm) without flooding the face. Saved as `lamp` in vr_settings.txt; `FM573_VR_LAMP` sets the start. Both sliders share `sliders_update()`.
- **Recentre (t703).** Hold the left stick pressed in for one second: both controllers buzz and the cabinet comes to stand in front of where the head is. The XR thread only raises a request; `fm_vr_poll()` on the emulation thread calls `psx_mod_openxr_recenter()` (that call synchronises with the render thread, so it must not be made from the scene callback). The floor is taken 1.65 m below the head at that moment plus the saved adjustment, so stand up straight when recentring.
- **Preview tool:** eleven views (the last is the left slider).

**Fourth headset test (user, 2026-11-21 01:36): "The new physics feel really good."** The way a punched pad bounces off the back stop and settles a little short of fully closed is "just like the real machine" (keep `PAD_BOUNCE` 0.30 and `PAD_KNOCK_TAU` 0.08 s as they are). Two follow-ups, built the same night, not yet tried when this was written:

- **Bounce at the fully extended position (user request).** When the motor runs a pad into its out stop, the pad now bounces back about 2 units (2 degrees) and is pressed home within about 0.13 s (`PAD_BOUNCE_OUT` 0.60; with the motor still pushing at 200 units/s that is 148.5, 147.9, 148.1, 148.9, 150.0 on successive 60 Hz frames, then one more blip of half a unit). A pad only bounces on a stop after it has been at least 1 unit clear of it (`PAD_BOUNCE_AWAY`), so a pad the motor is holding against a stop lies still; this also removed a small endless jitter the first version could show at the rest stop while the motor was driving in. The 2-unit dip is well under the game's hit thresholds (10 and 15 units). runtime573 unit test extended; the offline punch simulation gives the same hits as before.
- **Pad motor speed is now adjustable:** `sys573_set_pad_speed()` and `FM573_PAD_SPEED` (game units per second; default 200 = half a second for the full swing, MAME's value, never measured). The user thinks the pads open a little too fast. **Plan to measure it (tracker t303):** YouTube cannot be opened from the assistant's side, but a video file in `F:\FightingMania\work\video` can be analysed (ffmpeg and OpenCV are available in both workspaces): pull the frames of a few clear swings, count frames from rest to fully out, and set the speed from that. A 60 fps clip, or a screen recording of the video playing, is enough. Note that the speed also sets when the game sees a pad reach 85% of its travel (the end of the rising phase), so the real value matters for timing, not just looks.

**Fifth headset test (user, 2026-11-21 01:52): no bounce seen when the pads open**, and the user supplied a video of a real cabinet in play (`F:\FightingMania\work\video\speedvideo.mp4`, 20 s, 30 fps, 960x720 picture, camera in front and slightly right, a player hitting pads; never commit). Both followed up the same night; not yet tried on the headset when this was written.

- **Why there was no bounce.** In play the pads never reach the end stop. padmode3_attack (0x8002FF6C) sets the motor command to 0 the moment the pad reaches 85% of its calibrated travel (norm >= 218, or after 60 frames) and leaves it off for the whole lit hold; the calibration has already trimmed 10% off the out position, so the pad stops at about 127 of 150 units, 69 degrees open, and in MAME's model it stops dead. The end-stop bounce added earlier only shows in the motor test and at boot calibration. Also confirmed from the code: the motors always run at full duty (pad_init calls pad_set_motor_duty(3); the 4-step PWM in pad_update_and_motor_pwm switches a motor off only when duty < counter, counter 0 to 3), so the board's pad speed is the speed a pad really moves at.
- **Fix: the drawn pad has weight (fm_vr.c `pads_seen_update`).** The pad the player sees follows the board's position like a weight on a stiff spring (25 rad/s, damping 0.25): it eases into a swing over about 0.1 s, runs about 3 units (3 degrees) past where the motor leaves it, swings back about 1 unit the other way and settles within 0.4 s. Picture only: the game still reads the board's position, so hits and timing are untouched. While a glove holds a pad, or the board moves it faster than 260 units/s (a knock), the drawn pad is exactly the board's, so the punch feel the user approved is unchanged. `FM573_VR_PAD_FLEX` scales it (0 off, 1 default, up to 4).
- **Pad speed measured from the video (t303): about 108 degrees per second; ours was 180.** Method: red pads segmented by colour in every frame; the right middle pad tracked by its hinge-side edge; its silhouette's width over height converted to the angle between the pad and the camera's line of sight with a table computed from the replica pad mesh itself (0.384 edge on, 0.818 at 30 degrees, 1.124 at 60). At rest that pad is edge on to this camera (ratio 0.39), so the angle is the swing angle. Six openings: 113, 110, 106 to 114, 111, 100 degrees/s over the steady part (10 to 50 degrees), the sixth unusable (pad merged with the player's arm). Each starts with about 0.1 s of ease-in. Uncertainty roughly +/-15% (perspective, a hand-held camera, the saturation of the measure above 60 degrees). **New default 120 units/s** (`FM_PAD_SPEED` in fm_board.c; runtime573 keeps MAME's 200 as its own default; `FM573_PAD_SPEED` overrides). Consequences: the game's 85% point comes 0.64 s after the motor starts instead of 0.38 s, so a pad lights later, as on the real machine; a full retract takes 0.83 s, inside the calibration's 60 frames (do not go much below 105).
- **Other things the video shows.** After a punch the pad comes back off the rest stop to about 15 to 23 degrees over 0.27 s, sits there about 4 frames, and is drawn back in at roughly 80 degrees/s: what our knock-and-bounce does, which the user had already called true to the machine. The player in the clip hits most pads at 50 to 58 degrees while they are still opening, so the clip never shows a pad resting at its lit position. Colours on a real cabinet: **pads red, safety bar sleeves orange, recess surround purple, the panel behind the pads yellow, gloves black** (ours: orange pads, black sleeves, charcoal everything). Not changed yet.
- Working files for the measurement are in the cloud session only; the method above is enough to redo it (colour threshold in HSV: hue < 8 or > 172, saturation > 130, value > 90).

**Sixth headset test (user, 2026-11-21 02:08): the measured pad speed and the pad's ease-in and overshoot "work well"; locked in** (`FM_PAD_SPEED` 120 units/s; `FLEX_W` 25, `FLEX_Z` 0.25). The user then asked for the cabinet to be recoloured from the video. Done the same night, not yet seen on the headset when this was written:

- **Colours from the video** (table at the top of the cabinet section in fm_vr_model.c): body front and recess walls purple (`C_BODY` 0.30, 0.24, 0.56), side panels darker purple (`C_SIDE`), safety bar sleeves orange (new `C_SLEEVE` 0.95, 0.50, 0.12), a blue surround to the picture with a deeper band under it (`C_BLUE`) and a plain yellow panel below that (`C_YELLOW`), both on the monitor mask behind the glass, with no lettering or logo. Pads red (`PAD_RED` 0.80, 0.10, 0.08 in fm_vr.c), hinge brackets black, gloves black (0.13 grey so the room lamps still show their shape; `FM573_VR_GLOVES=red` brings the red ones back). **Still guesses, because the clip shows neither the lower half nor the marquee:** the roll (black), the control panel (grey), the coin door, the kick plate and the marquee trim.
- **Monitor moved up 7.5 cm:** `MONITOR_Y` 1.265 -> 1.340. In the video the picture sits between the top and middle pad rows (its top about level with the top pads' centres, its bottom near the middle pads' lower edge), with the blue band and the yellow panel below it; the earlier value (level with the middle pads) was a guess. Depth unchanged (still an estimate).
- Under the room's blue lamps the red pads read as dark red; the right-hand slider brightens the room if they are too dim.

**Seventh headset test (user, 2026-11-21 02:18): "I like the new colors."** 

**Working agreement from the user (2026-11-21): "lock it in" means the user liked the change, so commit it and push if possible.** Commit the fork first (branch `sys573`), then the game repo (`main`) with the submodule reference; author as the earlier commits (`Corrie <26758304+CorrieDivitt@users.noreply.github.com>`, the repo has no identity configured in the assistant's shell). Do not commit work the user has not yet seen on the headset.

**Committed 2026-11-21 02:25 (everything above, all seen and liked on the headset):** fork `d534944f` on `sys573` ("OpenXR scene: report the runtime's floor level"), game repo `600b1ee` on `main` (submodule at d534944f). **Pushing is not possible from the assistant's shell** (GitHub pushes are blocked there), so the user pushes: fork first, then the game repo. Git note for that shell: the Windows checkout has CRLF working files, so run git there with `-c core.autocrlf=true` and add files by name; a plain `git status` shows thousands of false changes and `git add -A` would commit them.

**After the commit, not yet seen on the headset (uncommitted): light leaking from the back of a lit pad (user, 02:18).** The replica shell is open behind the lamp: a crescent hole through the back enclosure under the LED board's holder (about x 20 to 60 mm from the hinge edge, y +/-70 mm), plus two small screw holes. Three changes in fm_vr.c: (1) a black plate the shape of the LED holder, 14% larger and 7 mm behind it, drawn with every pad, closes the hole; (2) the lit LED holder glows only toward the pad's front (shader `u_front` with the eye position `u_eye`: seen from behind it is dark); (3) the two pocket lamps are one-sided (`u_ldir`: they light only what is in front of the LED board's level) and stop at about 1.5 times their reach, so their light no longer passes through the shell to its inside, the wall behind, or the safety bar. Preview view 11 looks at the back of a lit pad from inside the recess.

**Eighth headset test (user, 2026-11-21 02:33): the pad back-light fix "worked", keep it.** Committed as game repo `b0f3dc4` (not pushed; the user pushes). Then the marquee was started.

### 2026-11-21: marquee dot-matrix display decoded and shown (t707)

Decoder checked against the game's own routine in the MIPS test harness (0 of 1,024 dots wrong, also when scrolled); the VR display checked in a preview render with a made-up picture. **Ninth headset test (user, 2026-11-21 02:44): "the marquee looks great", locked in with the defaults** (so red = bit 3, first dot sent = left, row 0 = top are right as far as the user could see). The user pushed the earlier commits (fork `d534944f`, game repo `600b1ee`, `b0f3dc4`). `FM573_VR_DOT` fixes any of them without a rebuild (1 mirror, 2 upside down, 4 swap red and green; add them together).

- **The display:** 16 rows of 64 two-colour LEDs (red, green, both = orange), on one output port, 0x1F600000, bit-banged by `dotmatrix_write` (0x8006B2E4), which the frame loop calls once a frame (one call site, 0x800685B4). 2,178 port writes per refresh.
- **Protocol (from the routine):** bit 2 is the shift clock, a dot is taken on its rising edge; bits 3 and 4 carry the dot (colour code bit 0 and bit 1); after 64 dots the row number 0 to 15 is put on bits 3 to 6 and bit 0 is raised: on that rising edge the 64 dots belong to that row. Inside the strobe bit 2 and bit 1 are pulsed again (no dots; bit 1 taken as output enable). Bit 7 flips once per refresh. Rows go out in order 0 to 15; the first dot sent is the picture's column x-scroll + 0.
- **The game's side.** State block at 0x802D54E0: +0 picture (one byte per dot), +4 width, +8 height, +0xC colour table (default 0x80144FAC = 0, 1, 2, 3), +0x10 table row size, +0x18 table row (a palette), +0x1C x scroll, +0x20 y scroll, +0x24 the bit-7 phase, +0x28 busy. Each dot is `table[row * size + picture byte]`, bit 0 to port bit 3, bit 1 to port bit 4. Pictures wrap in both directions, which is how text scrolls. `dotmatrix_set_image` 0x8006B55C (takes a 6-word block: picture, width, height, table, row size, rows), `dotmatrix_clear` 0x8006B538, `dotmatrix_scroll(dx, dy)` 0x8006B5CC, `dotmatrix_set_palette` 0x8006B5C0. 54 call sites of set_image between 0x800687F4 and 0x8006B07C (one small routine per marquee animation); the pictures themselves are loaded from flash at run time (pointer table at 0x8023F4D8), the only one inside the EXE (0x80144914) is blank. The count of lit dots goes to 0x802D54DC. Nothing is sent while the word at 0x801435A4 is nonzero.
- **Why red = bit 0:** the test screen shows RED, GREEN, ORANGE in that order and the colour codes are 1, 2, 3. An inference.
- **runtime573:** `dotmatrix_port()` in sys573.c decodes the port into `sys573_outputs.dot_red[16]`, `dot_green[16]` (bit 63 = first dot sent) and `dot_frames` (refresh count). `SYS573_DOT_ROWS`, `SYS573_DOT_COLS`.
- **Test:** `runtime573/tools/game_tests.c` step 4b writes a 64 x 16 picture of colour codes into the interpreter's RAM, fills the state block, runs the game's `dotmatrix_write`, and compares all 1,024 dots, plain and scrolled by (5, 3). Needs the user's EXE and cartridge files, like the other game-routine tests.
- **VR:** fm_vr.c copies the rows into a 64 x 16 texture when `dot_frames` changes (one texel per dot: red channel, green channel) and shader mode 3 draws each dot as a round LED in its colour; dots that are off are a dim red-brown. The window is 0.38 x 0.11 m on the marquee face.
- **Not done:** the marquee in the flat (non-VR) window.

### 2026-11-21: marquee light (after the marquee was locked in as `0a95b16`)

**Built and checked in a preview render only; not yet seen on the headset (uncommitted).**

- **Light it throws:** the display is split into 4 zones across (`MQ_ZONES`); each is a one-sided lamp 25 mm in front of its quarter of the window, shining out of the face, reach 0.30 m (`MQ_REACH`). Its colour comes from that quarter's lit dots (red LED light, green LED light, both = orange) and its brightness from the share of dots lit, up to `MQ_GAIN` 1.2 with every dot lit. So text that scrolls carries its light across. The light eases in over 40 ms and out over 80 ms so flashing animations do not strobe the cabinet. It reaches the bezel, the tops of the safety bars and the gloves when they are up high; one-sided, so nothing behind the marquee is lit. `FM573_VR_MARQUEE_LIGHT` scales it (0 to 4).
- **The dots themselves:** a lit dot has a hotter, whiter centre and a soft halo that spills onto its neighbours and the black between them (shader mode 3 samples the 3 x 3 dots round each one).
- Lamps: `MAX_LIGHTS` raised from 28 to 32 (8 room + monitor + up to 12 pad + 4 marquee + 3 buttons = 28 at most).
- First try (gain 2.2, reach 0.42 m) lit the orange bar sleeves like neon right down to the pads; toned down before handing over.

### 2026-11-21: glove fit, punch feel (t708, t403); hand tracking dropped

**Built; checked by the preview self-test (fit) and a rendered WAV (sounds) only; not yet on the headset (uncommitted).** Marquee light locked in as `d02c7a4` (the user pushes).

User decisions (2026-11-21 03:02): the virtual Start/Select buttons are OK as they are. **Native hand tracking is off the plan** (t703 closed for it). The glove fit has to be adjustable, because controllers differ.

- **Glove fit (fm_vr.c `glove_fit_update`).** Hold X for 1 s: the gloves turn amber, and a white cube with a short line marks the real grip pose. Right stick up/down tips the gloves (40 degrees/s, +/-75), left stick up/down slides them along the knuckle line (6 cm/s, +/-12 cm), right stick right/left raises/lowers them, either stick click resets, X again saves (`glove_pitch` in degrees, `glove_fwd`, `glove_up` in metres in vr_settings.txt). A tick (vibration + sound) every 5 degrees or 1 cm. While fitting, the sticks do not press Select, the right stick click is not Test and the left stick does not recentre. Applied in `glove_frame` as T(grip) x rotation x Rx(pitch) x T(0, up, -fwd), so the punch point and the mitt ball move with what you see. `FM573_VR_GLOVE_PITCH` still overrides the saved tilt. Self-test in tools/vr_preview.c (5th arg 1) drives it and checks 40.0 degrees / 0.030 m are saved: PASS.
- **Haptics.** All vibrations go through `buzz()`, scaled by `FM573_VR_HAPTICS` (0 to 1). Landing on a pad: amplitude 0.30 + 0.25 x the mitt's speed in m/s (+0.25 on a lit pad), up to 1, for 40 to 120 ms. **Hit confirmation (inferred):** if the pad was lit when the glove landed and its lamp goes out within 0.25 s, a second full 90 ms pulse. That the lamp going out means the game took the hit is from play, not from the game's judging code; if it misfires, look at judge_hit 0x8003846C instead.
- **Sounds (new port/fm_sfx.c, fm_sfx.h).** Synthesised, no recordings: THUD (glove on pad; **reworked after the user heard the WAV, 13:44: the first one 'sounded like drums, too much reverb', it should be more of a thud.** Now a burst of dull two-pole low-passed noise (320 Hz, decays in 28 ms) over a 75 Hz bump that dies in 18 ms, and a faint low slap brighter for harder punches; about 0.1 s, energy centred near 100-130 Hz. The first version had a falling pitched tone and a 0.3 s tail), CLACK (pad knocked onto its rest stop faster than 260 units/s: 1.8 kHz noise band + 240 Hz, shortened to about 0.05 s), CLICK (buttons), TICK (sliders, glove fit). Thud loudness 0.10 + 0.24 x speed (up to 1.2), panned to the pad's column. Played on a second SDL audio stream on the default output (SDL3 `SDL_OpenAudioDeviceStream`; SDL2 a second device), 48 kHz float stereo, 16 voices, soft limiter; only if the runtime has started SDL audio. `FM573_VR_SFX` 0 to 2. SDL3 path syntax-checked against SDL3's headers (cloud, sparse clone), SDL2 path built in the preview. `tools/sfx_preview.c` (build with -DFM_SFX_NO_SDL) writes all of them to a WAV: work\r7\vr_sounds.wav. - CMakeLists: fm_sfx.c added to FM_RUNTIME573_SOURCES.

### 2026-11-21 14:04: in-game sounds still "the old ones"; arcade room

**Sound.** The user liked the reworked WAV, but in the game the old drum-like sound was still there. The build log shows fm_sfx.c was recompiled (14:01, after the change) and the saved glove fit (glove_pitch -16.93, glove_fwd -0.0064, glove_up -0.0352) proves the new build ran. So either our stream never opened (the user heard only the game's own hit effects, which are part of the game's audio) or both played. fm_sfx_init no longer trusts SDL_WasInit; it takes its own counted claim on the audio subsystem, and it now prints one line at start: `[fm_sfx] cabinet sounds on (thud v2, volume 1.00)` or why not. **To tell them apart:** `set FM573_VR_SFX=0`; whatever drum-like sound remains is the game's.

**Room (built, preview only, uncommitted).** Original patterns in the 80s/90s arcade-carpet style, made in the shader (no textures, not a copy of any real carpet):
- Carpet (mode 4, new mesh fm_model_room_floor, uv = x, z metres): near-black navy with a fibre speckle; two layers of neon shapes (rings, triangle outlines, zigzags, plus signs, dots) in pink, cyan, yellow, green and violet, one per cell (0.42 m and 0.19 m cells), placed, sized, turned and coloured by a hash of the cell. Lit by the lamps, and the neon glows by itself under the blacklight.
- Walls (mode 5, fm_model_room_walls, uv = metres round the room, height): dark purple; lower wall a faint diamond pattern; three glowing racing stripes (pink, cyan, yellow) at 1.00, 1.085, 1.155 m; sparse neon shapes from 1.3 to 2.45 m; a thin violet line with ticks under the ceiling.
- Blacklight: violet tubes along the top of all four walls. `FM573_VR_BLACKLIGHT` (0 off, 1, up to 2) sets the glow; the room light slider still sets the ordinary lamps.
- Edges are antialiased with fwidth so the pattern does not shimmer at a distance. Shader: helper functions h1/neon/shape/scatter, u_glow uniform, glUniform1f loaded.

**14:09: the room and the sound logging did not reach the user's PC.** The copy tool (device_commit_files with a stagedPath under /mnt/user-data/outputs) reported every file written, but wrote the PREVIOUS version of each one it had sent before from the same path (fm_vr.c, fm_sfx.c, fm_vr_model.c/.h, README, handoff, commands); only new files and unchanged ones were right. Re-sent from fresh, unique staging paths (outputs/fm/v1409/...), then every file's md5 (CRs stripped) compared on both sides: all match. **Rule from now on: stage each hand-off under a new folder name, and after every copy compare md5s on the device before telling the user to build.** The 13:44 thud rework did arrive (checked then), so the in-game "old sound" is still open (see above: the console line and FM573_VR_SFX=0).

**14:14: room locked in** ("the floors and walls looked good"): game repo `19eb520`, room changes only. fm_vr.c and README were committed as room-only versions written straight into git's index (`git hash-object -w` + `git update-index --cacheinfo`), so the user's working copy keeps the unconfirmed glove fit, haptics and sounds uncommitted.

**No cabinet sounds at all in that build. Cause found:** psx_sdl.h `#define`s SDL_InitSubSystem to psx_sdl_init_subsystem, which returns the SDL2 convention (0 = success) in the SDL3 build too. fm_sfx_init read it as SDL3's bool and gave up every time. Fixed: `if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)`. **Verified with real SDL3** (built from source in the cloud, audio-only, `SDL_AUDIO_DRIVER=disk`): a game-like S16 44.1 kHz stream opened first, fm_sfx started from a second thread; the log shows the stream on 'System audio playback device' 48 kHz, the callback running, and the thuds land in the output panned left/right. fm_sfx now also writes `data573\vr_sfx_log.txt` (start-up result, device, first 40 plays with callback counts) and plays one soft click as VR starts, so the stream can be checked by ear. The earlier in-game "old drum sound" (14:01 build, which used SDL_WasInit only) is still unexplained: possibly the game's own hit effects; the log will tell.

**14:37: "Much better"** (the thud and the fix work in the game). Asked: the pad hitting the cabinet should sound different from the punch, and a successful hit on a lit pad should have its own brighter, more dynamic sound. Done (preview WAV only, uncommitted): CLACK is now a hard, woody knock (430 and 1150 Hz modes and a sharp click, nothing low; energy centred near 680 Hz against the thud's ~110 Hz), and plays at 0.15 + speed/2500 up to 0.7. New SMACK: a bright crack and a quick rising two-tone ring (500 to 1500 Hz with a fifth above, 7 Hz shimmer, about 0.25 s) played with the full-strength confirm pulse when a lit pad's lamp goes out within 0.25 s of a glove landing on it.

**14:57: all of it locked in** ("lock in all of those changes"): glove fit, haptics (impact + confirm pulse), cabinet sounds (thud, woody knock, click, tick), the SDL init fix and the sound log. The success sound (SMACK) is kept but **off by default** at the user's request; `FM573_VR_SUCCESS_SOUND=1` turns it on. Committed in the game repo after `19eb520` (see git log; the user pushes). Session ended here.

### 2026-11-21 15:30: cabinet artwork from the user's photos (POP topper, instruction card)

User's choice for the session: improve the quality of the 3D scene and the cabinet. The user supplied two photos from a real cabinet in `F:\FightingMania\work\cabinet art`: `mqrquee.jpg` (833 x 299, the logo sign, straight on) and `cabinetinstruction.png` (1000 x 563, the "how to play" card, photographed at a slant). **Konami artwork: never commit it.** Built and checked in preview renders only; not yet seen on the headset (uncommitted).

- **Where they go.** The manual's front elevation (p.8) gives the machine as about 1,480 mm wide and 2,525 mm high "with the POP attached" (870 x 1,905 without), so the logo picture is the **POP topper**, a sign on top of the cabinet, which our model did not have. The card goes on the yellow panel under the monitor (user's answer, 15:20).
- **tools/make_vr_art.py** (needs Pillow): writes `data573\vr_art_topper.fmt` (1024 x 368) and `vr_art_card.fmt` (1024 x 640). Format "FMT1", uint32 width, height, RGBA bytes, bottom row first. The card is straightened with a perspective transform from its four corners in the photo (found by fitting lines to the card's outline: (107.4, 23.6), (898.0, 13.8), (952.7, 550.3), (53.6, 553.2)) to 1.6 : 1, with alpha 0 outside its rounded corners. The files were made in the cloud and copied to data573 directly; the script reproduces them.
- **Topper (fm_vr_model.c `fm_model_topper`, constants in fm_vr_model.h). First version, replaced at 15:45 (see below):** a light box 1.48 m wide from 1.940 m up to 2.525 m, 0.10 m deep, front at 0.170 m behind the cabinet's front (just behind the marquee's top edge), on two steel brackets with foot plates on the cabinet's flat top; dark frame (25 mm at the sides and top, a deeper bottom rail) with a thin metal edge. **Depth and mounting are guesses**: the manual gives only the outer size. The art (1.43 x 0.513 m) is drawn unlit at its own brightness (shader mode 1, 0.9) since it is a lit sign, and two soft one-sided lamps 8 cm in front of it (reach 0.50 m) throw the average colour of the art's left and right halves toward the player. Lamps now at most 30 of 32.
- **Card.** 0.275 x 0.172 m, centred on the yellow panel (moved back 1 mm to make room), behind the monitor glass. New shader mode 6: printed art, lit by the lamps like the cabinet, plus a little light of its own (u_glow 0.10) so it can be read in the dark recess; nothing drawn where alpha < 0.5. With the pads out it is mostly hidden behind them, as on the real machine.
- **Loading (fm_vr.c `tex_load`).** Mipmapped (glGenerateMipmap, loaded optionally) with trilinear filtering so the art does not shimmer. Prints `[fm_vr] cabinet art: <file> (w x h)` for each file found. **Without the files nothing changes**: no topper, a plain yellow panel. `FM573_VR_TOPPER` (0 hides it, 1 default, up to 2 brighter), `FM573_VR_CARD=0` hides the card.
- **Preview tool:** 15 views now: 12 the topper from the player's eye, 13 the card close up, 14 the whole machine from the back of the room. Self-test still passes.
- Ceiling clearance: the topper's top is 2.525 m, the room's ceiling 2.60 m.

**15:45: the topper was far too large (user).** The user's photo of a real cabinet front (`work\cabinet art\cabinetfront.png`) shows the logo sign as a lit panel the full width of the cabinet's head with a red trim each side, and speakers beside it; that cabinet has no dot-matrix display, so there are two versions of the machine. The manual's "2,525 mm with the POP attached" is a different, much bigger POP. User's decision: ours keeps the dot-matrix head with its speakers AND has the sign, at the cabinet's width, on top. Now: `TOPPER_W` = CAB_W (0.87 m), art 0.81 x 0.291 m between two red trims 30 mm wide (`C_TRIM`), dark frame above and below, box from 1.925 m to 2.266 m, same depth and brackets; its two lamps at x = +/-0.22 m, reach 0.35 m, gain 0.22. Also seen in that photo, not changed yet: the roll is orange (ours black), the bar sleeves yellow, the panel under the monitor a yellow warning sticker (the instruction card stays there at the user's choice), "Watch out your head" stickers under the head.

**15:26: topper and card locked in** as game repo `5a03621` (the user pushes). Then, at the user's request, more realism for the room and cabinet.

### 2026-11-21 16:10: realism pass 1 (cords, highlights, photo colours, ceiling)

Built and checked in preview renders (and the self-test, PASS); not yet seen on the headset (uncommitted).

- **Glove cords (fm_vr.c, "cords" section).** Each glove is tethered as on the real machine (manual p.10 drawing and the user's photo show the cords). A rope of 28 points, Verlet integration with gravity, 0.985 damping, 12 constraint passes, two substeps per frame, worked in the cabinet frame. Pinned at the front of the glove holder (x +/-0.215, 12 mm above the panel, depth 0.12) and at the glove's cuff (0.11 m behind the palm along the glove's +z). It collides with the floor, the panel top, the roll (as a cylinder) and the lower front, so it lies on the panel, drapes over the roll and hangs in front of the cabinet; it does not collide with the bars, the pads or the other cord. Settled with 240 steps when a glove first appears. Drawn as overlapping cylinders 6.5 mm in radius. `FM573_VR_CORDS=0` hides them, `FM573_VR_CORD_LEN` (default 1.6 m; the real length is not known).
- **Highlights.** Shader mode 0 now adds a Blinn-Phong highlight from each lamp, `u_spec` = (strength, sharpness), set per draw: room 0, cabinet 0.20/24 (`SPEC_PAINT`), pads 0.55/48, cords 0.35/30, gloves 0.22/14 (0.40/18 looked like plastic). A face seen from behind is now lit as if it faced the eye.
- **Colours from the user's photo (cabinetfront.png):** roll orange (`C_ROLL`) with red end caps (`C_ROLLEND`), bar sleeves yellow (the earlier video looked orange), bar tubes black (`C_BAR`). The stud plate on the roll is gone (the manual's drawing has one, the photo's roll is plain; `arc_x` is kept, marked unused).
- **Ceiling:** 0.61 m tiles (a few a shade darker) in a grid of light-grey T-bars 8 mm below them.
- Not done yet, ideas for the next pass: "Watch out your head" style warning stickers (plain, no text copied), other machines or furniture in the room, a recessed light panel or two in the ceiling, worn edges/textures on the cabinet.

**16:37 (user): realism pass 1 "good changes"; the shine on the pads and gloves "looked good".** The cords become an option for a menu to come, off by default. New reference photos in `work\cabinet art`: `cabinet45.png` (a cabinet from 45 degrees) and `JPcabinetfront.jpg` (a Japanese Punch Mania cabinet from the front: the dot-matrix version, like ours).

### 2026-11-21 17:00: cabinet from the photos, warning stickers, the den (a cosy games room)

Built and checked in preview renders (self-test PASS, arcade room still renders); not yet seen on the headset (uncommitted).

- **Cords off by default** (`FM573_VR_CORDS=1` shows them). Meant for an options menu later.
- **Cabinet from the photos (fm_vr_model.c):**
  - side panels charcoal grey (`C_SIDE`; cabinet45.png)
  - red T-moulding (`C_EDGE`) along each side panel's whole front outline (`edge_strip`)
  - two recessed carry handles low on each side (positions guessed)
  - bar sleeves orange again (the video, the JP photo and the 45 photo all show orange; one photo had yellow), now 1.64 m down to 0.90 m
  - the roll's plate of five studs is back (JP photo and manual; cabinetfront.png has a plain roll)
  - speaker boxes black, with square mesh grilles and the driver dimly behind, a red trim each side of each box (JP photo)
  - plain warning stickers (`sticker()`, shapes only, no text copied): a red "watch your head" label under each speaker box, and a white caution sticker with a yellow band above the monitor
- **The den (default room; `FM573_VR_ROOM=arcade` brings back the neon arcade with its tiled ceiling).** User's request: cosy, a personal space, a retro game station with a CRT TV and a beanbag. All original shapes; no real console, TV, game or poster copied. Layout constants `DEN_*` in fm_vr_model.h.
  - Floor: wooden planks 0.14 m wide (shader mode 8).
  - Walls: wood panelling to 0.92 m, a chair rail, striped green wallpaper above (mode 9). Flat warm ceiling, wooden skirting and cornice (`fm_model_room_den`).
  - Right wall: a low walnut TV stand with a grey console and game boxes, and a CRT TV with knobs and a rabbit-ear aerial. Its picture (mode 7, `u_time`) is an original little pixel scene with drifting clouds and a bouncing block, scanlines and a rolling band. It throws a flickering bluish one-sided light (lights_update).
  - In front of the TV: a red beanbag on a rug (the arcade carpet pattern, mode 4) with a controller and its cord.
  - Left wall: a bookshelf full of game boxes (random colours, repeatable) with a small trophy.
  - Back left: a floor lamp with a glowing shade. Back right: a potted plant.
  - Fairy lights with a wire along the back and left walls, a flush ceiling light, three framed posters (sunset over a grid, circles and a triangle, a pixel heart).
  - Lamps (`k_den_lamps`): floor lamp, ceiling light, four for the fairy lights, plus the TV; at most 29 of 32. The visible lamp glows dim with the room-light slider.
- Preview: 18 views (15 the TV corner, 16 the bookshelf, 17 the back wall).
- Open: the instruction card. JPcabinetfront.jpg shows it lying on the floor of the recess just behind the control panel, not on the panel under the monitor (where the user placed it); the panel under the monitor carries art (JP) or a yellow warning sticker (EU). Offered to the user to move it.

**17:15 (user): "good job" with changes.** Done the same turn (preview only, uncommitted):

- **Arcade carpet wall to wall in the den** (the floor mesh drawn with mode 4, glowing with `u_glow` = the blacklight level); the rug is gone. The wooden floor shader (mode 8) stays in the code, unused.
- **Fairy lights removed** (bulbs, wire, their four lamps), and the flush ceiling light too.
- **Recessed pot lights:** seven (`k_den_pots`, `DEN_POTS`): a white trim ring and a glowing lens in the ceiling, each a lamp 4 cm below the ceiling shining down only (one-sided along the cabinet frame's -y), warm (0.72, 0.62, 0.47), reach 1.8 m. Lamps: floor lamp + 7 pots + TV = 9; at most 31 of 32 in all.
- **A blacklight tube** along the top of the den's back wall (violet, brightness from the blacklight level), so the carpet's glow has a source.
- **Third slider: blacklight strength.** A plate beside the left (pad lamp) plate, track at x = -`SLIDER_X3` (-0.615 m), violet knob and markers, 0 to 2 (`BLACKLIGHT_MAX`), default 1 = the middle. Saved as `blacklight` in vr_settings.txt; `FM573_VR_BLACKLIGHT` overrides the saved value. Works in both rooms. Grab reach for a free knob is now 5.8 cm (was 8) since the two left tracks are 12 cm apart; a hand holds one knob at a time.
- **Lamp shade and pot lenses** dim with the room-light slider all the way to dark (they had a floor of 0.15).
- **Poster fix:** the sunset poster's grid lines ran past its frame; they are now cut at the poster's edges.

**17:30 (user): "good, lock in all of the changes so far"**, committed as game repo `ffe8595` (the user pushes).

### 2026-11-21 17:45: hand options and hand panel, performance monitor, glowing posters

Built and checked in preview renders (self-test PASS); not yet on the headset (uncommitted).

- **Hand options.** The user added models to `work\models`: `realistic` ("Challenger boxing glove", alban, 107k triangles), `glovewarm` ("Hand With Gloves", JUST: a rigged figure with both arms; we take the left arm cut at the forearm, mirrored), `humandark` ("Fist", zlgorithmy, life size in metres), `hulkhands` ("Hulk Hand", German_Martian, mm-scale units). All CC BY 4.0, credits in the script and port/README.md. Folders `stone` and `hands` were empty.
  - **New tool `tools/make_vr_hands.py`** (Pillow): bakes texture, vertex and material colours into the vertices and writes `data573\vr_hand_<name>.fmm` in a new format "FMM2" (pos, normal, colour) plus `vr_hands.txt` (panel order and names). Orientation per model in its `MODELS` table, found by rendering each in the glove frame beside the black glove; the thumb-side check (the top slice of the fist leans toward the palm, +x) settled the mirror images. Files made in the cloud and copied to data573; the script reproduces them.
  - **Game:** `HAND_MAX` 10. Options 0 and 1 are the boxing gloves of vr_glove.fmm in black and red (so the saved glove fit still matches); then the vr_hands.txt entries. Each hand's punch point is the front of its own knuckles (`hand_front()`; was a fixed 0.07 m). Saved as `hand` in vr_settings.txt; `FM573_VR_HAND=n`; `FM573_VR_GLOVES=red` still starts on red.
  - **Hand panel** beside the room light plate on the right (x = `HANDPANEL_X`, 0.615 m): a window with the current hand turning in it (lit by its own small lamp; lamps now at most 32 of 32), a row of dots, an up (next) and a down (previous) button pressed with a glove (ball within 7.8 cm; let go 3.5 cm further out), with click sound and buzz.
- **Performance monitor.** Hold B for a second (or `FM573_VR_PERF=1`; saved as `perf`). A 320 x 160 texture drawn head-locked in the lower left at 0.55 m, over everything. Shows: XR frame rate and frame time from the predicted display times; late frames per second (over 1.5 display periods, the period being the shortest recent interval) and the worst one; scene CPU time per frame (both eyes, `scene_draw` is now a timing wrapper round `scene_draw_inner`); GPU time from GL_TIME_ELAPSED queries (optional functions, read without waiting, one eye x 2); the game's frame rate (`fm_vr_poll` calls); triangles and lamps per eye; a graph of the last 128 frame times. Text from a built-in 5 x 7 font, refreshed every 0.5 s.
- **Posters glow under the blacklight:** their own mesh (`fm_model_den_posters`) drawn in new shader mode 10 (lit, plus colour squared x u_glow).
- **For the Quest port later:** the leather glove is 107k triangles (2 hands x 2 eyes); decimate before phase 8.

**18:00 (user): "Good."** Two changes (preview only, uncommitted):

- **Blacklight slider:** top lowered to 1.4 (`BLACKLIGHT_MAX`, was 2.0) and a square law (level = 1.4 x travel squared) for finer control at the low end; the default 1.0 sits at 85% of the travel. A saved value above 1.4 is clamped.
- **Leather boxing gloves mirrored:** on the headset left and right were swapped, so `realistic` is now marked a right glove in make_vr_hands.py (`right=True`) and vr_hand_realistic.fmm was rebuilt.

**18:10 (user): "lock in the changes"**, committed as game repo `bb35710` (hand options, performance monitor, glowing posters, blacklight slider curve, mirrored leather gloves; the user pushes).

**18:15: pad knock made subtler (user: lower pitch, less sustain, "more of a subtle thud").** fm_sfx.c CLACK is now a muffled "tok": 170 and 380 Hz modes dying away in 11 and 6 ms, a soft tap of noise low-passed (two poles) near 900 Hz instead of the sharp click, overall x0.75, length 45 ms (was 90). Measured from fm_sfx_render: spectral centroid 182 Hz (was 587), 99% of the energy within 25 ms (was 49), peak 0.22 (was 0.58) at the same gain. Rendered WAV: `work\r7\vr_sounds_knock2.wav` (rendered on the PC's side with gcc in the bridge shell: device_commit_files twice delivered a WAV with the OLD vr_sounds.wav's size and a wrong md5, even from new folder and file names, so for binary files check size + md5, and prefer making them on the device; tools/sfx_preview.c: the knock alone is after the punch-plus-knock group). Not yet heard on the headset (uncommitted).

**Next, agreed with the user:** the performance test / full play-through (t603) with the performance monitor on, then an options menu in the headset.

### 2026-11-21 18:30: play log ready; performance monitor on a post

Built and checked in the preview (self-test PASS; a play log written and read back); not yet on the headset (uncommitted, together with the 18:15 knock).

- **Play log (fm_vr.c, "play log" section).** One file per session, `logs\play_YYYYMMDD_HHMMSS.txt` in the folder the game runs from (the repo; git-ignored). `FM573_LOG_DIR` elsewhere, `FM573_LOG=0` off. Each line: seconds since start, the game's frame count (`fm_vr_poll` calls), event. Header: room, hand, cords, topper, card, success sound, haptics, list of hands. Events:
  - `PERF` every 0.5 s: xr fps and ms, late frames, worst frame, scene CPU and GPU ms (GPU timer queries now run whenever the log is open), game fps, emu_worst (slowest emulation frame, timed in fm_vr_poll), emu_stalls (> 50 ms, cumulative), triangles, lamps. stdout/stderr are flushed with it.
  - `LATE frame` (over 1.5 display periods), with the lamp count.
  - `LIT` / `OUT` / `MISS` (lit pad went out untouched) per pad; `BUTTON LAMPS`.
  - `PUNCH` (hand, pad, m/s, lit or not, how long lit), `HIT` (lamp out within 0.25 s of contact = the game took it), `NO HIT` (touched while lit, lamp still on after 0.25 s).
  - `MARK n`: the LEFT MENU button (with a buzz and a tick); untested whether Virtual Desktop passes that button through.
  - `SETTINGS` on every save (sliders, hand, perf, glove fit), `HAND`, `RECENTRE`, `XR focused / NOT focused`, controller `tracked / NOT tracked`, the eye image size.
- **`F:\FightingMania\play_vr_test.bat`** (not in git, like the other .bat files): VR with the monitor on; console to `repo\logs\console_last.txt` (previous run: console_prev.txt); copies `psx_last_run_report.json` to `logs\run_report_last.json` when the game closes.
- **Performance monitor** now stands on a post above the room light slider (`PERF_PANEL_X` 0.58, `PERF_PANEL_Y` 1.465 m), turned toward the player (yaw -0.672, tipped up 0.21 rad), 0.24 x 0.12 m, drawn in the world (no longer head-locked).
- **Play-test checklist (t603):** coin up and play through every stage you can reach, including later bosses, special attacks, losing a fight (continue, game over), the name entry, and the operator menu (right stick click = Test). Try each hand once. Press MARK whenever something looks or feels wrong (a missed punch that should have counted, a freeze, a stutter, wrong graphics or sound) and say what it was afterwards. Then send `logs\play_*.txt`, `console_last.txt` and `run_report_last.json`.

### 2026-11-21 18:50: first play log read (logs/play_20261121_175627.txt, 232 s, RTX 4090, Quest 3 at 120 Hz via Virtual Desktop)

Run with play_vr.bat (no console capture). No markers.

- **Our scene is cheap on the 4090:** 0.14 ms CPU and 3-5 ms GPU per frame (both eyes) against an 8.3 ms budget at 120 Hz.
- **Late frames:** the counter was wrong: 1,124 of the 1,523 were normal 8.3 ms frames, because the display period was taken as the shortest recent interval. Fixed: the median of the last 128. Real late frames: 381 over 13 ms in 232 s (about 1.6/s), mostly 16.7 ms (a frame shown twice), in bursts (a whole 0.5 s at 60 fps around 50 s); the longest 67 ms at start-up. GPU time in late-heavy half-seconds was 4.6 ms against 3.9 ms on time, so not our drawing. Not yet known: whether they come from Virtual Desktop's streaming, from the runtime's own frame loop outside `scene_draw` (game texture hand-off, xrWaitFrame), or Windows. Next step: compare with Virtual Desktop's performance overlay; time the runtime's frame loop in the fork if needed.
- **The log's "game fps" was not frames:** fm_vr_poll runs on every input read of the game (at most once per 1 ms of emulated time; the game reads at 60 or 120 Hz depending on its state), so 60-124 "fps" did not mean double speed. Fixed: the "f" column and the game speed now come from the emulated clock (`frame` = emulated 60ths); the monitor shows GAME SPEED in %; the PERF line's emu_worst is renamed emu_gap (the longest real-time wait between two input reads). Fast boot also inflates the first ~20 s.
- **Gloves:** no measurable cost on the 4090 in this log: leather gloves (493k triangles per eye in all) 3.88 ms GPU, bare fist (178k) 4.11 ms, with the same late-frame rate; GPU time follows the lamps (fragment lighting) more than the triangles. Not a controlled test (different parts of the game). For a clean answer: **`play_vr_bench.bat`** (new, `FM573_VR_BENCH=1`): every hand option and then no hands, 6 s each, BENCH lines with the GPU/CPU time of each. For the Quest 3 (a mobile GPU many times slower than a 4090), the leather glove's 107k triangles and the 32-lamp per-pixel loop will need cutting either way.
- **Each punch was logged (and thudded and buzzed) 2-3 times:** 126 of 289 PUNCH lines were re-contacts on the same pad 16-25 ms later (the pad knocked back off the glove and coming back onto it). Fixed: a contact within 120 ms (`RECONTACT_S`) of the last one on that pad is the same punch (no second thud, buzz or log line; the game still sees the real movement). The 29 NO HIT lines may partly be these.
- Play stats: 99 hits taken by the game, 14 lit pads missed, reaction (lamp on to glove on pad) median 225 ms.
- **New tool `tools/analyse_play_log.py`**: summary of a play log (newest in logs/ by default). play_vr_bench.bat runs it at the end.

### 2026-11-21 19:15: glove benchmark (logs/play_20261121_181110.txt, play_vr_bench.bat, 63 s)

- **Gloves cost nothing measurable on the 4090.** GPU per frame (both eyes): no hands 3.91 ms; black 3.04 / 4.19 (two rounds); red 2.92 / 3.73; leather (388k triangles per eye with both gloves, against 174k with none) 3.95 / 4.20; fingerless 3.80; bare fist 3.68; big green fist 4.38. The spread between rounds of the same glove (up to 1.1 ms, from what the attract mode lights and draws) is larger than any glove's cost; the leather gloves cost at most about 0.5 ms. Scene CPU 0.12-0.15 ms throughout.
- **The fixes work:** game speed 60.0 (min 57.9, max 61.7); 28 late frames in 63 s (0.4/s); no double punches to judge (the bench does not punch); 95 MISS lines are the attract mode lighting pads.
- **Console (logs/console_last.txt) and run report: clean.** Normal exit (window closed), no interpreter fallbacks, no unknown dispatches, text guard 0 exact mismatches, 2 segment misses in the BIOS only.
- **Two things the console shows:** (1) the flat desktop window still presents with "synchronized swaps on 120 Hz panel" and a wall-clock pacer at 16.68 ms. If that swap waits for the monitor's vsync on the thread that also drives the OpenXR frame, it could explain the bursts of 16.7 ms frames in VR; worth testing with the desktop window's vsync off (or the mirror window not presented) in VR mode, in the fork. (2) The game renders at 4x internal resolution with 4x supersampling: fine on the 4090, to be cut for the Quest.
- **t709 data point:** "the headset puts its floor 1.94 m below the head at recentre" (Virtual Desktop's STAGE space), against 1.65 m used; so VDXR's floor is about 0.3 m too low here.
- Still no MARK lines in either log: asked the user whether the left menu button was pressed.

**19:20 (user): "lock in the changes so far"**, committed as game repo `9c6534d` (play log, benchmark, monitor on a post, subtler knock, analyser; the user pushes). The user tested the left and right menu buttons: they work. **The user cannot play through the whole game (not good enough at it)**: the full play-through (t603) needs another way (see the proposal below).

### 2026-11-21 19:25: runtime fix for the late-frame bursts (psxrecomp573, uncommitted)

`runtime/src/gpu_gl_renderer.c` in the fork (still at d534944f, change not committed; syntax-checked with gcc against SDL2 in the cloud):

- **Desktop mirror swaps without vsync while the XR scene runs.** The XR scene already has its own thread and shared GL context, paced by xrWaitFrame, but the composing thread's `SDL_GL_SwapWindow` on the same window waited for the 120 Hz monitor (console: "synchronized swaps on 120 Hz panel"). With NVIDIA's OpenGL a blocking SwapBuffers can hold up the other context's submissions, which fits the bursts of 16.7 ms headset frames. New `gl_xr_mirror_vsync()` (called at the top of `gl_window_swap`, the swap thread, both present paths) sets swap interval 0 while `s_xr_scene_thread` exists and restores the configured interval when it stops; prints "OpenXR scene running: desktop mirror swaps without vsync" once. The wall-clock pacer keeps the guest at 59.94 Hz, so the game's speed is unchanged. The present thread's interval re-apply now clears the flag so it is turned off again. **`PSX_OPENXR_MIRROR_VSYNC=1` keeps the old behaviour (for an A/B).**
- **The game picture's capture no longer reallocates its texture every present:** `openxr_scene_capture_game` uses glCopyTexSubImage2D when the slot's size is unchanged (glCopyTexImage2D only on the first copy or a size change).
- **To test:** build, run play_vr_test.bat and play normally for 3-4 minutes; then the same with `set PSX_OPENXR_MIRROR_VSYNC=1` first; compare late frames per second with tools/analyse_play_log.py. If it helps, commit in the fork (branch sys573), then bump the submodule in the game repo.

**Proposal for the play-through (user cannot finish the game):** an autoplay mode for testing (the game's lit pads are hit automatically, like the keyboard and FM573_SCRIPT paths do, with human-like timing), so every stage, boss, special, the ending and the name entry can be reached while the play log records; plus checking the operator menu's own settings (difficulty, continues).

### 2026-11-21 19:40: A/B result, benchmark leak fixed; everything locked in

- **A/B of the runtime fix (two play_vr_test.bat runs, normal play):** with the fix (console: "desktop mirror swaps without vsync") 163 late frames in 148 s = **1.1/s**; old behaviour (`PSX_OPENXR_MIRROR_VSYNC=1`) 263 in 99 s = **2.7/s**. About 60% fewer late frames, not zero: the remaining ones are mostly 16.7 ms (one frame shown twice). Game speed 59.9 in both. The fixed run had 6 waits over 50 ms between the game's input reads (one 200 ms) against 2 in the other; not yet explained (loading moments?), watch in later logs. One run each: repeat for certainty.
- **"The gloves are still changing" (user):** both runs had the glove benchmark on: play_vr_bench.bat set FM573_VR_BENCH=1 without setlocal, so it stayed set in the Command Prompt it was run from. Fixed: play_vr.bat, play_vr_test.bat and play_vr_bench.bat now start with `setlocal` (they are not in git), and the benchmark stops by itself after 2 rounds (`BENCH_ROUNDS`), putting back the hand chosen on the panel. A Command Prompt window that still has the variable must be closed once.
- **Committed (user: "lock in all of the changes"):** fork psxrecomp573 (branch sys573): the mirror vsync and capture changes; game repo (main): benchmark stop, docs, handoff, and the submodule moved to the new fork commit. The user pushes both (fork first).

### 2026-11-21 (evening session) 19:00: A/B switch for the mirror-vsync fix (t712), built, not yet run

- **Fork (psxrecomp573, uncommitted):** `int psx_mod_openxr_mirror_vsync(int keep)` in `mod_plugins.h` / `gpu_gl_renderer.c`: 1 = the desktop mirror keeps vsync (old behaviour), 0 = swaps without it (the fix), negative = only ask; returns the mode in force. An atomic, so any thread can call it; the next desktop swap applies it and prints a line on each change. It starts from `PSX_OPENXR_MIRROR_VSYNC` as before.
- **Game (fm_vr.c):** `FM573_VR_AB=<seconds>` alternates fix and old in blocks of that length (at least 5 s). With the performance monitor shown, a glove on its screen switches by hand (click and buzz; lift clear to touch again). The monitor's fourth line shows `AB FIX` (green) / `AB OLD` (orange), plus `AUTO`. Play log: `AB fix|old (why), block n` at every switch, an `A/B test:` header line in auto mode, and every PERF line ends `ab fix|old`.
- **`F:\FightingMania\play_vr_ab.bat`** (not in git): play_vr_test.bat with `FM573_VR_AB=30`; prints the summary at the end.
- **tools/analyse_play_log.py:** for a log with AB lines, a side-by-side table (fix / old: seconds, late frames and per second, single repeats vs longer, longest, share of half-seconds with any late frame, fps, GPU/CPU, game speed, emulation waits). It leaves out the first 20 s (`--skip`) and 1 s after each switch, lists late frames per block, and counts in how many neighbouring blocks the fix won. `--compare LOG[=LABEL] ...` puts whole logs side by side. Re-reading the first A/B this way (after 20 s): fix 1.16/s against old 3.20/s.
- Checked in the cloud: vr_preview builds; the monitor shows `AB FIX AUTO`; a scripted glove on the monitor switched fix -> old -> fix (one switch per touch); the fork file passes gcc -fsyntax-only. vr_preview.c has a stub for the new call.

### 2026-11-21 (evening session) 19:10: Start skips the warning screens (t711), built, not yet tested

Read from the EXE (capstone in the cloud; the EXE staged from work\). **Neither warning screen checks a button: both run on the game's own frame counters.** Both sit in nested state machines whose work areas are fixed offsets inside the area the game hands its top machine (0x80180A18, size 0x18000, set up at 0x8002CDFC):

| What | Where |
|---|---|
| Top machine 0x80031588 (table 0x8013C1A4) | word 0x80180A18: 1 = the game proper |
| Game machine 0x80032A80 (table 0x8013C2A8) | byte 0x80180A2C: 0 attract, 3 play |
| Attract: 0x8005A3F8 (byte 0x80180B24 = 0), then 0x8005A8F4 (table 0x80143628, word 0x80180B2C) | state 0 = the copyright WARNING ("WARNING ... AUTHORIZED BY KONAMI", 0x8005B3E8): counter word 0x80180CB8, ends at 181 frames (3 s) |
| Play: 0x800331A4 (table 0x8013C2D8, word 0x80180B24 = 0), 0x80047A24 (word 0x80180B30 = 0) | the safety warning (TIMs in folder "warning", 0x80047208): step byte 0x801825CC (3 while shown); 0x80047324 shows three pages, phase half 0x80182848 = 0, 1, 2, counter half 0x8018284A to 192, 192, 210 frames (10 s); then the course select |

**fm_board.c `skip_warnings()`** runs on each Start press (keyboard 1, controller A, the A of the Touch controllers). It writes nothing unless every value above matches. Then:
- copyright warning: the counter is set to 180, so the game's own code ends the screen on the next frame. Start still reaches the game; with a credit it starts as usual.
- safety warning: phase 2, counter 209, so the game's own last frame ends it. That Start is held back from the game until it is released, so it does not also pick something on the course select.

`FM573_SKIP_WARNINGS=0` turns it off. The console prints `[fm573] Start: skipped ...`, and the debug server command `fm573 screens` prints all the values. Compiled with -fsyntax-only in the cloud. **The addresses come from reading the code and are not yet confirmed on a running game.**

### 2026-11-21 20:08: first A/B run with the switch (logs/play_20261121_200520.txt, 138 s); glove benchmark ran again

- **The glove benchmark ran again** (2 rounds, the first 84 s) although play_vr_ab.bat has `setlocal` and never sets it. Because the user double-clicks the .bat files, the variable must come from the environment Windows starts them with (most likely a saved user variable). Fixed in the .bat files: play_vr.bat, play_vr_test.bat and play_vr_ab.bat now clear it (`set FM573_VR_BENCH=`) right after `setlocal`. To check for a saved variable: `reg query HKCU\Environment /v FM573_VR_BENCH` (remove with `reg delete HKCU\Environment /v FM573_VR_BENCH /f`).
- **A/B: no answer yet.** After the 20 s skip and the settle time: fix 55 s, 1.61 late/s; old 57 s, 1.60 late/s; 5 blocks (0.00 / 0.52 / 0.66 / 2.68 / 4.15 per second), and the fix was lower in 2 of 4 neighbouring pairs. The blocks swing more with what the game is doing (benchmark, attract, play) than between modes. Too short: it needs 5+ minutes of normal play without the benchmark. Mode switching itself works: the console shows each switch applied.
- **t711 safety-warning skip confirmed on the running game:** console `[fm573] Start: skipped the safety warning (page 1, frame 7)`, so the addresses are right. Not yet seen: the copyright-warning skip in the attract loop.

### 2026-11-21 20:20: A/B answer: the mirror without vsync is worse; pad lamps cost GPU, fixed in the shader

**A/B run** (logs/play_20261121_201305.txt, 421 s, no benchmark, 14 blocks of 30 s; the user turned all the lamps on in a menu and saw the frame rate "really tank"):
- After the skip and the settle time: fix (no vsync) 181 s at **4.62** late frames/s, old (vsync) 199 s at **1.24**/s. The fix was lower in only 2 of 13 neighbouring pairs.
- By pad lamps lit at each PERF line (counted from LIT/OUT/MISS): none lit: fix 1.22 / old 1.24 (no difference); 1 lit: 6.1 / 2.5; 3 or more lit: **10.8 / 3.6**; scene GPU 5.9 / 4.7 ms with 3+ lit, against 3.7-4.0 ms with none. So without vsync the desktop mirror most likely competes for the GPU once the scene gets heavier. The first A/B (one run each, 2.7 vs 1.1) was confounded by what was on screen.
- **Decision: the fork's default is back to vsync on the mirror** (`PSX_OPENXR_MIRROR_VSYNC=0` now turns it off; the runtime switch and the A/B tooling stay). Log tokens unchanged: "fix" = no vsync, "old" = vsync.

**Why lamps cost so much:** every lit pad adds two lamps (12 for all six, up to the 32 cap) and every lit pixel in the scene looped over all of them, although a pad lamp is one-sided and its light ends at 1.75 x its reach (about 8 cm). **Fix (fm_vr.c fragment shader):** a one-sided lamp is skipped for a pixel more than 1.75 x reach away (`r2 > 3.0625 reach^2`), where its light was already zero. This covers the pad lamps, the marquee zones, the topper, the den's pot lights and the TV glow. Checked in the cloud: the 20 vr_preview views with all pad lamps, both buttons and the gloves are **pixel-identical** before and after. Software-rendered at 1600x1600: old 401 ms (no lamps) / 426 ms (all lit), new 360 / 349 ms, so lit lamps no longer add any cost.

### 2026-11-21 20:34: test after the lamp fix (logs/play_20261121_202950.txt, 206 s); the remaining stutters; one warning page per Start

- **Much better:** 0.33 late frames/s (was 1.24 with vsync, 4.6 without), scene GPU 3.0 ms, game speed 59.9. The user still feels stutters.
- **What is left:** 68 late frames. About 40 are single 13-18 ms frames (one frame shown twice). The ones the user feels are the 25-55 ms frames, and nearly all fall in the same half-second as an emulation-thread wait of 35-47 ms (normally 16.4). They come at x.3 s on the log's clock (14.3, 24.3, 28.3, 30.3, 38.3, 55.3, 125.3, 128.3, 142.3, 175.3, 180.3, 191.3 s): something on a one-second timer that started with the session. GPU time is normal at those moments.
- **Lead suspect, changed (fork, uncommitted):** `psx_openxr.c` asked the OpenXR runtime for both hands' interaction profiles (`xrGetCurrentInteractionProfile` + `xrPathToString`) once a second, on a timer that started with the hands sampling: a diagnostic only (openxr_stats.hand_profile, vr_diag). Now it asks only on `XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED` and once a second for the first 10 tries until both hands have one (reset with each new session). If a read takes 5 ms or more, the console says `OpenXR: reading the controller profiles took N ms`, which tells us whether this was it. Checked with mingw-w64 against the project's OpenXR headers (it was missing `<stdio.h>`, added).
- **The room is not the problem:** in the software benchmark the den (TV, bookcase, beanbag, plant...) costs about 1% over the arcade room (221 against 219 ms per frame), and on the 4090 the whole scene is 3 ms of 8.3.
- **Start-to-skip, one page at a time (user):** the safety warning's pages are skipped one per Start press. The counter goes to that page's last frame (191, 191, 209), so the game's own code turns the page or, after the third, ends the screen. Each of those presses is held back from the game until released. The copyright warning in the attract loop is a single screen, unchanged. The 20:29 run skipped (all pages at once, the old way) at page 1, frame 69.

### 2026-11-21 20:43: still some hitching (logs/play_20261121_204034.txt, 157 s): measuring where

- Same rate (0.33 late/s, GPU 3.0 ms). The controller-profile read never reported itself as slow, so that was not it. The hitches (22-55 ms, 19 in 157 s) still come at x.45 s on the log's clock (20.49, 28.47, 30.44, 34.48, 36.45, 60.46, 70.45, 88.47, 95.46, 104.46, 137.44, 139.46): a one-second cadence that started with the session, often (not always) together with an emulation wait of 35-46 ms.
- **Page-by-page skip confirmed:** pages 1, 2 and 3 skipped one press at a time (console).
- **Instrumentation added (uncommitted), to find the step that stalls:**
  - fork `gpu_gl_renderer.c`: the XR thread's loop prints `XR hitch at <SDL ticks> ms: loop N ms = input, begin (wait frame) + hands, lock, fence, draw+end` when a pass takes over 22 ms (`PSX_XR_HITCH_MS`, 0 = off). The desktop swap prints `desktop swap hitch at <ticks> ms: N ms` when it takes over 22 ms while the XR scene runs.
  - fm_vr.c: `EMU gap N ms` in the play log for every gap over 30 ms between the game's input reads. The log header has `Clock: SDL_GetTicks <ms> at 0.000`, so console ticks line up with log seconds. log_line now writes each line in one call (the XR thread and the emulation thread both log).

### 2026-11-21 20:53: where the hitches are (logs/play_20261121_204926.txt + console_last.txt)

- 49 XR hitch lines (> 22 ms), no desktop-swap hitches. **Nearly all the time is in "draw+end"** (15-47 ms): our scene draw callback (0.14 ms CPU) plus the swapchain copy and `xrEndFrame` inside `psx_openxr_end`. A few are in "begin (wait frame)" (24-46 ms). Never input, lock or fence.
- **Timing:** after start-up they fall at 0.82-0.90 s past each whole second of process uptime (SDL ticks, e.g. 12829, 14831, 15831, 16826, 18821, 76865, 82883, 86885, 96883, 97873, 100879 ...), drifting about +0.4 ms per second: a once-a-second event.
- **EMU gaps line up to the millisecond** with XR hitches whenever both happen (82883, 96877/96883, 97872/97873, 100878/100879, 107855, 109895, 128307, 128870, 131866, 168894, 190870, 190929, 230056): one event stalls both threads at once, so it is process-wide or in the graphics driver, not our scene (GPU 3 ms).
- Not found in the runtime: no one-second timer in gpu_gl_renderer, host_osd, video telemetry or main (frame report off by default). The heartbeat thread writes every 100 ms. The host sampler suspends the emulation thread every 1 ms, always on in Release (build-only switch PSX_DISABLE_HOST_SAMPLER), and is not one-second either.
- **Lead suspect: something outside the game polling the GPU once a second** (MSI Afterburner/RivaTuner, HWiNFO, iCUE, NZXT CAM, Armoury Crate, GeForce overlay, Wallpaper Engine...), a known cause of 1 Hz stutter. Asked the user.
- **Probe added (fm_vr.c):** a thread that only sleeps 2 ms at a time logs `PROBE late N ms` when it wakes over 20 ms late (`FM573_STALL_PROBE=0` off). If it fires with the hitches, the whole program or Windows stopped; if not, the driver/GPU stalled.

### 2026-11-21 21:06: MSI Afterburner was the once-a-second hitch (logs/play_20261121_210034.txt, 316 s)

- The user had **MSI Afterburner** running and closed it: late frames 0.33 -> **0.16/s**, headset hitches over 22 ms 1 per 3 s -> **1 per 12 s** (26 in 316 s), the one-second rhythm gone, GPU 2.9 ms, game speed 59.9. **Advice for play: close GPU monitoring tools (Afterburner/RivaTuner and the like) before playing in VR.**
- PROBE (sleep-only thread) never fired: the program is not frozen; the remaining hitches are still in draw+end (swapchain copy + xrEndFrame, 16-37 ms) at random times, so the graphics driver makes the XR thread wait.
- Two suspects left, both on the composing (emulation) thread's side of the shared driver:
  1. **The runtime's host sampler** (host_sampler.c): a time-critical thread suspends the emulation (GL) thread 1000 times a second to sample its PC. If that lands while the thread holds a driver lock, other contexts wait. New fork switch **`PSX_HOST_SAMPLER=0`** skips it (checked with mingw).
  2. **The game picture's size:** console: internal resolution 4x (960 lines) plus supersampling 4x, far more than the cabinet monitor needs in the headset. Env overrides exist: `PSX_INTERNAL_RESOLUTION` (native, 720p, 1080p, ... or a line count) and `PSX_SUPERSAMPLE` (1.0-4.0).
- **New `F:\FightingMania\play_vr_test_light.bat`** (not in git): play_vr_test.bat plus `PSX_HOST_SAMPLER=0`, `PSX_INTERNAL_RESOLUTION=480`, `PSX_SUPERSAMPLE=2`. Compare its log with the 21:00 one.

### 2026-11-21 21:12: lighter settings made normal; autoplay button (t604)

- **Light run** (logs/play_20261121_210933.txt, 120 s, play_vr_test_light.bat): 0.12 late/s (0.16 before), GPU 2.6 ms (2.9), 12 hitches over 22 ms in 120 s. Too short to tell the two changes apart, but no worse. The user saw no loss of sharpness. **Now the normal settings in play_vr.bat, play_vr_test.bat, play_vr_ab.bat and play_vr_bench.bat:** `PSX_INTERNAL_RESOLUTION=480`, `PSX_SUPERSAMPLE=2`, `PSX_HOST_SAMPLER=0`. Console check: "internal resolution 480 lines", "supersample 2x on the internal-resolution target".
- **Autoplay (user: "hard to test having to play over and over"):** a fourth plate on the far left of the cabinet (`AUTOPANEL_X` = -(SLIDER_X + 2 plate widths) = -0.735 m, beside the blacklight plate) with one big round button; a glove on it toggles autoplay (click, buzz; lift clear to press again). It is off at start and not saved. While on, the button and a "play" triangle above it glow green.
  - fm_vr.c `autoplay_update()`, on the emulation thread (in fm_vr_poll, so it keeps going with the headset off): each pad the game lights is hit once, 60-140 ms after it lit (random; `FM573_AUTOPLAY_MS="min,max"`), held 60 ms through the same path as the keyboard's pad keys (the board holds a pad at least 100 ms). Start is pressed (0.15 s) once its lamp has been on 0.6 s, at most every 2.5 s: starts the game when there is a credit, picks on the course select, continues, and turns the warning pages one by one. Coins are still up to the player (Y), or set free play in the operator menu.
  - Play log: `AUTOPLAY on/off`, `AUTO hit <pad>, N ms after it lit`, `AUTO start`. Autoplay hits count as touched, so the log says OUT, not MISS. The analyser prints an Autoplay line. A thud plays from the pad's side.
  - Checked in the cloud: a scripted glove on the button turned it on; with LM and RM lit, both were hit 77 and 113 ms after lighting; render of the plate (green button and triangle, left of the violet slider).
  - Not yet known: whether 60-140 ms is fast enough for the hardest stages (the lit hold goes down to 5 frames = 83 ms on hard tables, from the code), and whether the game needs Select presses anywhere autoplay cannot get past.
- analyse_play_log.py: the A/B block only prints when the log has switches.

### 2026-11-21 21:24: locked in

User: autoplay "works well", "happy with the performance for now"; lock in all changes (A/B switch, mirror vsync back on by default, pad-lamp shader cut, controller-profile polling on events, hitch instrumentation, host sampler switch, lighter settings, page-by-page Start-to-skip, autoplay button). Committed as fork `8b75590b` and game repo `9f504ea`.

### 2026-11-21 21:40: picture looks (CRT, screen glow, screen place) built; pop-out sprites: feasible, census tool ready

User picked options 2, 3, 5 and 6 from the ideas list and asked whether individual game sprites (GOOD!, MISS...) can be pulled out to the pads: "very hard to look at the screen and the pads at the same time". **All uncommitted, not yet on the headset.**

**Built (fm_vr.c, fm_vr_model.c/.h), checked in the cloud preview with one of the user's own fight screenshots as the picture:**
- **Picture panel:** a third plate far right (x = SLIDER_X + 2 plate widths = 0.735 m, beside the hand panel), three round buttons with lit labels (SCREEN / CRT / GLOW, drawn with the monitor's font) and three dots each; a glove steps a setting 0 -> 1 -> 2 -> 0. Saved in vr_settings.txt (`screen`, `crt`, `glow`); `FM573_VR_SCREEN`, `FM573_VR_CRT`, `FM573_VR_GLOW` set them for one run; `PICTURE ...` lines in the play log. The autoplay plate got an AUTO label.
- **SCREEN (option 5):** 0 = the cabinet's 20-inch monitor (0.406 x 0.305 m, 0.28 m behind the pad plane); 1 = big tube filling the recess at the glass (0.64 x 0.48 m, centre 1.30 m); 2 = big and close (same size, 0.045 m behind the pad plane, centre 1.265 m = the pads' middle row). Found on the way: resting pads point toward the player and swing in front of the screen when lit, so on the monitor most of the picture is hidden behind lit pads; the big picture shows above, below and between them. Not done: the "no cabinet, giant screen" idea.
- **CRT (option 2), shader mode 11:** 0 = the plain picture (as before); 1 subtle (default); 2 strong. The picture bows as on a bulging tube with round, darker corners; bright parts bleed (8 taps); scanlines (one per game line: `psx_mod_display_height()`, read on the emulation thread; 240 if unknown) and phosphor stripes (330 triads) that fade out by `fwidth` when finer than about 2 headset pixels, so they cannot shimmer; the glass shows the room's lamps as small moving highlights (an additive pass, highlights only, sharpness 220).
- **GLOW (option 3):** the picture is averaged into 2 x 2 zones on the graphics card (shader mode 12 into a 2 x 2 target, 64 taps per zone) and read back through two pixel buffers one frame later (no waiting). Each zone is a one-sided lamp in front of the picture (reach 0.55 m, strong 0.85 m; colour = zone average ^1.6 x 1.5 or 2.6; eased 50 ms up / 110 ms down so flashes do not strobe). It replaces the constant monitor glow lamp; 0 = that constant glow as before. MAX_LIGHTS 32 -> 40 (the den was already at the cap). Known simplification: the shader lights both sides of a surface, so a pad's front brightens although the screen is behind it.
- tools/vr_preview.c: `FM573_PREVIEW_PICTURE=file.ppm` puts a picture on the preview's screen (a P6 PPM; never commit a screenshot); stub for psx_mod_display_height.
- Checked: preview self-test PASS; renders of the three screen places, glow off/normal/strong in a dark room, CRT off/subtle/strong close up, the panel with its labels. Not measured: the GPU cost on the headset (8 more lamps at most, one tiny extra draw per frame).

**Sharper art (option 6), found in the runtime, nothing changed:**
- Texture filtering: `PSX_TEXTURE_FILTER=1` (bilinear; 0 nearest is what runs now; 2 is for 3D polygons). **`play_vr_smooth.bat`** (new, not in git) = play_vr_test.bat with it, for the user to compare.
- HD texture packs (hd_texture_pack.cpp: replacements by texture hash, dumping, `PSXRECOMP_HD_TEXTURE_ROOT`; built-in feature psx.hd-textures): the tracker of texture uploads is hard-coded to 1024 x 512 video memory (`kVramHeight = 512`), and the 573 has 1024 x 1024, so the lower half would not be tracked. Needs fork work before a pack can be tried; only ever from the user's own dumps.

**Pop-out sprites: feasible.** What the code shows:
- The game's picture is all 2D layers (the user's screenshots, work\r6\fight_screens.png): background, the opponent, six on-screen fist icons at the left and right edges (one per pad), GOOD! labels beside the icon that was hit, the combo counter, the top bar (life bars, timer, special attack).
- The runtime executes every GPU packet one by one (gpu.c) and knows its packet address in game memory, its texture page, palette, UVs and screen position; it already tags packets by address for other purposes (psx_mod_tag_hud_primitive and friends). The renderer and the XR scene share GL objects.
- It also keeps a ring of every GPU command per frame with the code address that built it, readable over the debug server (TCP 127.0.0.1:4370, on by default in this build: `gpu_ring_stats`, `gpu_frame_dump`, `vram_peek`, `screenshot_file`).
- So: new fork work, in two parts. (1) Classify: a rule table (texture source in video memory, or the building function) marks a packet as belonging to a layer; gpu.c skips it in the main picture. (2) Show: either draw marked packets into a separate transparent layer picture that the scene gets as a second texture (simplest in the scene, one depth per layer), or hand the scene the list of marked sprites so fm_vr.c draws each one itself from the video-memory texture at any place and depth (most flexible: GOOD! beside the real pad that was hit). Decide after the census.
- **Census tool (ready): `tools/gpu_census.py`** (Python only) + **`play_vr_census.bat`** (not in git): while the game runs it saves, every 4 s, 30 times, `logs\census\shot_NNN.json` (the frame's GPU commands), `shot_NNN.png` (the picture) and the video memory in 128 x 128 cells (`vram_*.bin`, big-endian 16-bit words, rewritten only when changed). Tested against a mock server; not yet against the real one. From a census: which sprites exist, where their textures sit, which code draws them, whether the places are the same in every fight.

### 2026-11-21 22:07: headset feedback on the picture looks; two more screen places; census needs a debug build

User (play_20261121_220054 / _220443): "That looked really good." Screen options good; CRT good (ended on 1 = subtle, "the second setting should be the default": it already is); glow good but too strong; could not tell smooth from sharp sprites (so `PSX_TEXTURE_FILTER=1` is dropped as an improvement; play_vr_smooth.bat can be ignored).

**Changed (fm_vr.c, uncommitted, preview-checked, self-test PASS):**
- **Glow levels:** 0 off, 1 soft (new: gain 0.75, reach 0.45 m), 2 full (the old "normal": gain 1.5, reach 0.55 m). The old strong level is gone. Reach grows with the picture's width (x (w / 0.64)^0.9, at most 3x wide).
- **SCREEN now has five places** (`SCREEN_MODES`; five dots; `FM573_VR_SCREEN` 0-4):
  - 3 **floating**: the cabinet mesh, marquee, topper, card, glass, coin lamp and status lights are not drawn (`SCREEN_BARE`); the pads with their hinge brackets, Start/Select on a small shelf, and the six side plates with their controls stay (the plates and slider tracks are drawn as plain boxes). A 1.6 x 1.2 m tube (CRT look as chosen, dark casing) hangs 0.75 m behind the pad plane, centre 1.40 m.
  - 4 **projector**: also no cabinet; the picture is 3.0 x 2.25 m on the wall behind where the cabinet stood (3 cm off the wall at depth ROOM_BACK, centre 1.30 m), flat and a touch dimmer (no CRT look, no glass reflections).
  - Marquee and topper lamps are off in both. Both rooms (den, arcade) use the same wall.
- Not yet seen on the headset.

**Census did not record:** the user's build has `PSX_DEBUG_TOOLS=OFF` (build\port\CMakeCache.txt), so the GPU command ring is compiled out; logs\census is empty. **New `F:\FightingMania\build_fm_census.bat`** (not in git) configures and builds a second copy with `-DPSX_DEBUG_TOOLS=ON` into `build\port_dbg` (a full first-time build; the normal build is untouched), and `play_vr_census.bat` now runs that copy with `PSX_DEBUG_SERVER=1` (and says so if it is missing). Not yet run.

### 2026-11-21 22:29: census copy built; the recorder had a protocol bug (fixed)

- The user built the census copy (build\port_dbg, PSX_DEBUG_TOOLS=ON, about 10 minutes) and ran play_vr_census.bat (play_20261121_222722, autoplay on): the console shows "debug server LISTENING on 127.0.0.1:4370", but logs\census stayed empty.
- **Cause, in tools/gpu_census.py:** the runtime's debug server takes ONE command per connection (io_thread_main: read a line, reply, close), and answers `ping` itself with id 0. The script kept one connection open and waited for a reply with its own id, so it never got past the ping. Fixed: a new connection per command, any reply line accepted, errors written to logs\census\census_error.txt. Tested against a mock that behaves like the real server. No rebuild needed.
- The user tried the new screens and glow in play_20261121_221553 (glow stepped through all three, screens up to 3 = floating, left on floating); no comments yet.

### 2026-11-21 22:37: first sprite census read (logs\census, 21 shots, one fight vs Zeed incl. a special attack)

The fixed recorder worked (the last error in census_error.txt is only the game closing). Read in the cloud with a GP0 decoder; **new `tools/census_sheet.py N`** makes a contact sheet of shot N (each sprite cut out of the recorded video memory, with draw order, screen place, texture page and palette) into logs\census\sheet_NNN.png (needs numpy + Pillow).

Findings:
- The packets come from DrawOTag (recorded func 0xF40, ra 0x8011D684 for every packet), so the **building code is not known per sprite**: classify by texture. Packet addresses (0x0021xxxx) are a reused double buffer: not usable as keys either.
- Drawing offset (GP0 E5) is the screen centre: x + 160; y + 120 on the visible picture (the frame buffers sit at y 0 / 240 in the 1024 x 1024 VRAM). Draw order (OT): background 823, opponent 923-963, HUD 1011-1022 (higher = on top).
- Everything on the fight screen is a separately textured quad (GP0 0x2C/0x2E, 4-bit or 8-bit palettes) or an 8 x 8 sprite (0x64, the CREDIT/COIN text, page (320,256)):
  - **GOOD!**: page (384,0), uv (96,216) 64 x 32, palette (480,235), OT 1013. Seen 8 times in 14 fight shots, always the same texture. Its screen place gives the pad: x ~185 (right column) or ~65 (left), y ~103 top, ~143 middle, ~184 bottom.
  - **Fist icons** (one per pad): page (320,0), uv (0 or 47,160) 48 x 48, OT 1013; left x 8-56, right x 264-312; y 96 / 136 / 176. The palette changes when the icon lights (448,218 / 464,218 / 496,218).
  - **Combo number** page (448,0) palette (448,239) (digits 24 x 40 at x 140-180, y 180); **COMBO** label page (384,0) uv (32,240); **SPECIAL ATTACK** badge page (448,0) uv (192,180); top bar, life bars, timer digits, KENSHIRO/ZEED names, round lights all on pages (320,0)/(384,0)/(448,0), OT 1019-1020.
  - Opponent: pages (832,0)/(896,0), 8-bit; background: pages (512,512)/(512,768) 8-bit.
  - Not yet seen in the census: MISS (none happened), "Strike 30 times!" / "N punches left!" banners (shots 19-20 have them; not yet decoded), the boss stages.
- So per-sprite pop-out is practical with texture rules (page + uv rectangle, optionally palette), e.g. GOOD! -> the pad from its screen place.

### 2026-11-21 22:48: pop-out GOOD!/BAD! and combo built (sprite layers in the fork; POP plate)

User: start with GOOD! and the combo; GOOD! "should appear right where the surface of the pad was", no extra fade; the combo "as deep as the back face of the pads"; option buttons on the left to test copy (drawn twice) and move (only popped out). **All uncommitted, preview-checked only.**

**Second census** (logs\census shots 22-51: boot, title, the training stage with the old master, then fight 1): new sprites found: **BAD!** page (384,0) texels (176,176)-(255,215), same size and places as GOOD!; the training stage's big GOOD!/LATE/x are elsewhere (not decoded). Combo digits: all palette (448,239), 24 x 40, on page (448,0) row v 172-211 (u in 32-px steps, not in digit order) plus one on page (384,0) (176,0)-(199,39); COMBO label (384,0) (32,240)-(79,255).

**Fork (psxrecomp573 gpu.c + mod_plugins.h): sprite layers.**
- `psx_mod_sprite_rules(rules, n)` (any thread; taken at the next vblank): each rule = texture page base (VRAM px), inclusive texel rect, optional palette (clut_x -1 = any), a layer tag, `hide`.
- In `gp0_execute_command`, after the census ring: textured quads 0x2C-0x2F and textured rects 0x64-67/74-77/7C-7F are matched (`sl_draw`); a match is decoded from the CPU copy of VRAM (`vram[]`, 4/8/15-bit, palette, texel 0 = transparent) into RGBA (up to 128 x 64) with its four corners on the picture (vertex + draw offset - draw area top-left) and their texel coordinates; `hide` skips the draw.
- At `gpu_vblank_tick` (`sl_vblank`) the frame's list is published (only frames in which the game drew; a spin lock guards the hand-over); `psx_mod_sprite_frame(out, max, &seq)` copies it (any thread).
- Limits: up to 32 rules, 32 sprites per frame; a texture the game rendered with the GPU (not uploaded) may read stale from `vram[]`.

**Game (fm_vr.c):**
- `pop_rules_apply()`: layer 1 GOOD!/BAD!, layer 2 combo digits + COMBO label; per setting 0 off (no rule), 1 copy (rule, shown on the picture too), 2 move (rule with hide). Default 2 (move) for both; saved `pop_good` / `pop_combo`; `FM573_VR_POP_GOOD` / `FM573_VR_POP_COMBO`; `POP ...` lines in the play log.
- `pop_update()` (eye 0): on a new sequence copies the sprites and uploads each to its own texture (rows flipped). `pop_draw()` after the pads, shader mode 13 (texture, texels with alpha < 0.5 discarded, unlit, brightness from the GP0 colour).
- GOOD!/BAD!: the pad from where the game put it (centre x >= 160 right column; y < 139 top, < 180 middle, else bottom); drawn on that pad's face at the opening it had while lit (`s_pad_lit_out`, kept every frame while its lamp is on), 0.030 m in front of PAD_FACE (the shell bulges past it), 0.003 m per picture pixel (GOOD! about 0.19 x 0.10 m), upright and readable on both columns. It stays where the face was while the pad swings back.
- Combo: on the pad plane (deck z 0.004 = the pads' back faces), keeping its layout from the picture around the picture's centre height, 0.0025 m per pixel (a digit 6 x 10 cm); it sits between the middle and bottom rows in the middle.
- **POP plate**: a fourth plate far left beyond AUTO (`POPPANEL_X` = -(SLIDER_X + 3 plate widths) = -0.855 m), two buttons with labels GOOD and COMBO and three dots each; drawn in the bare screen modes too.
- vr_preview.c: `FM573_PREVIEW_SPRITES=file` feeds sprites (made from the census in the cloud).
- Checked: gpu.c compiles (gcc, SDL2 headers); preview self-test PASS; renders with real GOOD!/BAD!/digits/COMBO from the census on their pads and the pad plane, and the POP plate.

### 2026-11-21 23:10: pop-out tuned after the first headset test

First test: works well. Changes (port/fm_vr.c only):
- GOOD!/BAD! are 25% smaller (POP_JUDGE_M_PER_PX 0.00225) and sit at the hit pad's back plate (POP_JUDGE_Z 0.004 in the pad frame at its lit opening), which the pad has swung away from by the time the label shows.
- The combo sits halfway from the pad plane to the screen (POP_COMBO_BACK 0.5 x the screen mode's depth).
- Dotted rim around the popped sprites: the sprite data was clean; the sprites were drawn on a 1 mm box and its thin sides smeared the edge texels into a dotted outline. They are now drawn on a flat card (s_card, the cube's front face only).

### 2026-11-21 23:45: depth layers, straight GOOD!, combo glitch fixed

Second headset test: the smaller GOOD! was good, but on early or late hits it was buried in the pad (it copied the pad's lit angle), and the combo digits sometimes jumped back onto the screen (usually the second digit).

- GOOD!/BAD! are now a straight card facing the player, centred where the pad is when fully open, at the back plates. While that pad is still open the card sits POP_JUDGE_CLEAR (12 mm) in front of the pad's nearest face.
- Combo glitch: the fork published the sprite list at every vblank. A frame whose drawing straddled a vblank was split across two lists, so one digit was missing from each list. The list is now published at the game's buffer flip (GP1 05h to a new display address), and at vblank only for a game that has not flipped for 8 vblanks.
- Depth layers (the user's request): background stays in the picture, the enemy one step in front, the upper HUD two steps in front, with equal spacing.
  - Classified by the game's draw order, not texture: the enemy's textures change per stage, but the ordering-table rank (gp0_ot_rank, tracked in normal builds too) is the same on both fight stages in the census (background 823, enemy 923 and 963, HUD 1011-1020, credit text 1021-1022).
  - Fork rule fields added: ot0/ot1 (rank range), y_max (lowest picture row), page_x = PSX_MOD_SPRITE_ANY_PAGE (any texture).
  - Rules: enemy = ranks 900-999; HUD = 1011-1020 with bottom row at most 80 (the fist icons and GOOD! share those ranks lower down). Only while the game is in play (byte 0x80180A2C == 3), re-applied when that changes.
  - Sprites can be up to 256x256 now and their texels live in a shared pool (PSX_MOD_SPRITE_POOL, 512K texels, double-buffered and swapped at publish); psx_mod_sprite_frame takes a pool buffer. SL_MAX_SPRITES 96.
  - Additive sprites (semi with blend mode 1, e.g. the HUD sparks) are drawn additively.
  - Not on these layers: CRT look and screen glow (they apply to the picture only).
- DEPTH button on the POP plate (third row; rows now 1.300/1.150/1.000 like the picture plate): 5 levels, 0 off, 20/40/70/110 mm between layers for the 0.64 m picture, scaled with picture width. Default 2. Saved as pop_depth; env FM573_VR_POP_DEPTH.
- vr_preview's stub follows the new API (and stubs psx_mod_read_byte as "in play").
- Files: handoff_pop_3 (fm_vr.c dea85fbe, fm_vr_model.h 21fbfbe6, vr_preview.c 5591e5a4, gpu.c dbb317e2, mod_plugins.h 158872fc).

### 2026-11-22 00:20: general depth rule for every screen; all four judgement labels on the pads

Test of 23:45: the straight GOOD! was liked. Some sprites still jumped to the screen, and the stage-2 boss did not pop out (stages 1 and 3 did).

Causes: the fork matched only flat textured quads (0x2C-0x2F) and textured rectangles. The census shows the game also draws untextured shaded quads (0x3A, 164 in the fight shots, likely gauge fills), shaded triangles (0x32), lines (0x42, 0x52) and untextured rectangles. Those stayed on the screen while the HUD around them moved forward. The boss fell outside the enemy rank rule.

Fork (gpu.c sprite layers, mod_plugins.h):
- Every polygon (GP0 0x20-0x3F: flat or shaded, 3 or 4 corners, textured or not), single lines (polylines are not caught) and all rectangles can match. Per-corner colours, flags (textured, raw, line), nv corners.
- Draw-order key = (DrawOTag list number in the frame << 11) | rank. gpu_ws_begin_linked_list counts the lists; they are reset at publish.
- Rule flag keep_base: the frame's first key (the background) never matches; it stays in the picture, which is the backmost layer anyway, and is never decoded.
- A draw is hidden only if it made it into the list (no room: it stays in the picture). SL_MAX_SPRITES 1024, pool 1M texels, decode with a local palette copy.

Game (fm_vr.c):
- Judgement rule: page (384,0) u 96-255 v 176-255 holds OK!, BAD!, GOOD! and MISS (OK! 96,176; BAD! 176,176; GOOD! 96,216; MISS 176,216). All four go to the pads.
- General rule (DEPTH > 0): any page, keep_base, hide. Every distinct key in the frame is a layer; layer n sits n steps in front of the picture (+3 mm). Steps: 20/40/60/80 mm (k_pop_step), default 40. More than 16 layers share 16 steps' depth.
- Drawn by pop_draw_layers(), after the gloves and before the monitor glass: real polygons (lines as 1-pixel quads) from one 2048x2048 atlas (shelf-packed per frame, nearest filtering), one vertex buffer, shader mode 14 (atlas texel or none, times the game's colours). Drawn in the game's order without depth writes, so the game's order decides what covers what and the scene's depth still hides them behind gloves and pads. Blend: average (alpha 0.5), add, subtract (glBlendEquation, optional), add a quarter.
- GOOD/COMBO in copy mode also draw on their general layer, since the picture is now behind the layers.
- The enemy/HUD rank rules and the in-play gate from 23:45 are gone.
- Files: handoff_pop_4 (fm_vr.c de5c5bef, vr_preview.c 1e8e4b72, gpu.c f5c14b47, mod_plugins.h 62d311c6; fm_vr_model.h unchanged 21fbfbe6).

### 2026-11-22 00:45: wall screen mode, combo digits by palette, attached parts keep their parent's layer

Test of 00:20: "not bad". Numbers still jumped back to the screen, and boss mouths in cutscenes floated in front of the boss.

- New SCREEN mode 4, "wall": projected on the back wall like the projector, but at the floating size (1.6 x 1.2 m, centre 1.40 m). The projector is now mode 5. SCREEN_MODES 6; SCREEN_WALL means "from mode 4 on" (flat picture, no CRT look). A "screen 4" saved before this change now opens as wall.
- Combo digits: the game swaps digits into free texture slots as needed (the census had only six digits on page (448,0) and a 2 on page (384,0)). Digits outside the old texture rectangle fell through to the general rule, so they sat on their general layer near the screen. They are now matched by their palette (448,239) on any page; nothing else in the census uses that palette.
- Attached parts (pop_layers_compute): a general draw whose middle and four points a quarter in from its corners all land on opaque texels of draws of one lower key takes that key's layer, so a boss's mouth or eyes stay on the boss. The test uses opaque texels, not bounding boxes, so a fist icon beside the enemy keeps its own layer. It looks back at most 160 draws and works on upright quads (corners 0 and 3 opposite). Recomputed for each new frame and when a setting changes. Layer numbers are then the distinct remaining keys, still evenly spaced.
- Files: handoff_pop_5 (fm_vr.c 8778480b). The fork is unchanged since 00:20 (gpu.c f5c14b47, mod_plugins.h 62d311c6).

### 2026-11-22 01:15: credit text on the back layer, PADS see-through slider, CABINET button

Test of 00:45: "that's better". The CREDIT/coin text along the bottom was inconsistent: it sat on its own top layers (ranks 1021-1022), or the attached-parts rule pulled it onto a lower layer when it lay on solid art.

- KEEP rule (POP_LAYER_KEEP): page (320,256) (the 8x8 font), ranks 1021-1023, hide 0. It matches before the general rule, so the text stays in the picture (the back layer) always; pop_general ignores it.
- PADS slider (fourth plate on the right, track at SLIDER_X4 = SLIDER_X + 3 plate widths; plate in fm_vr_model.c; cyan knob; PADS label at the top): 0 = solid, top = alpha PAD_SEE_MIN_ALPHA 0.15. The slider code now handles SLIDERS 4. Saved as pad_see; env FM573_VR_PAD_SEE (0..1).
  - Drawing: while solid, the pads are drawn as before. When see-through, draw_pads draws only the hinge brackets, and draw_pads_see_through runs after the general layers and before the glass: a depth-only pass, then the colour blended with depth writes off, so only each pad's nearest surface shows.
  - The general layers also write their depth (a colour-masked second draw) whenever the pads are see-through, so a layer in front of a pad still covers it.
  - The lit lamp stays more solid (alpha 0.5 + a/2) so lit pads still read.
- CABINET button: fourth row on the picture plate (rows 1.32/1.20/1.08/0.96), two dots. s_cab_on replaces "screen mode >= SCREEN_BARE" everywhere the cabinet is concerned (cabinet mesh, marquee lights, topper, glass, status lights, the bare plates); the floating tube's casing still follows mode 3. Pressing SCREEN sets the cabinet to that mode's usual state (on for 0-2, off for 3-5), then CABINET overrides. Saved as cabinet; settings files from before follow the screen mode. Env FM573_VR_CABINET; FM573_VR_SCREEN alone also brings its usual cabinet. With the cabinet off, both sides now get four plates.
- Files: handoff_pop_6 (fm_vr.c 0c41876a, fm_vr_model.c 0b13388c, fm_vr_model.h 95069e95). The fork is unchanged since 00:20.

### 2026-11-22 00:30: LOCKED IN, and the tracker reviewed

The user confirmed the pop-out, depth, screen, cabinet and see-through settings ("those are good").
- Fork psxrecomp573 (sys573): b64e6a07 "Sprite layers: hand the game's draws to the host with their place and texels".
- Game repo (main): 7e6939c "VR: pop-out labels, depth layers, wall screen, see-through pads, cabinet button", including the submodule bump and tools/gpu_census.py and tools/census_sheet.py. This handoff entry is in the commit after it.
- Push from the VM is blocked: the user pushes the fork first, then the game repo.

Tracker review (stale statuses fixed):
- To Done, already finished: t202 (Ghidra import), t203 (seed list, by t514), t206 (no code loaded from data), t502-t507 (573 devices hooked and in daily use; direct boot), t601 (recompiler configured), t604 (autoplay), t702 (pads), t713 (picture looks), t901 (pop-out/depth), t902 (internal resolution in use), t701 (cabinet; leftovers moved to the new t715).
- To Done as not needed (superseded by the running recompile): t301, t302 (MAME tracing), t401, t402 (pad test bench).
- t714 is now "HD texture packs", Not started (filtering tried and dropped).
- Stale notes fixed: t705 and t508 (both committed), t516.
- Still open: t209 attack patterns, t517 upstream issues, t603 full play-through, t704 disc check and first-launch build, t709 headset floor, t714, t715, t515 (Vulkan 2 MB), phase 8 (Quest), t903 (region).

### 2026-11-22 01:45: pause menu with every option; option plates on an arc round the player, foldable

User: cancel the texture packs (t714). The cabinet art is locked in where it is (the instruction card stays on the yellow panel). Keep the physical 3D plates and add a pause menu with all their options plus the behind-the-scenes test settings. Move the plates out onto a radius round the player, facing them, each with a line icon that folds it away. The user chose: left Menu button opens it; thumbsticks only.

Fork (psxrecomp573):
- psx_mod_hold(keep, user) in main.cpp (mod_plugins.h): holds the guest on the emulation thread while keep() says so, with the same quieting as the netplay admit barrier (freeze_heartbeat_set_paused, starvation_watchdog_heartbeat, SDL_PumpEvents; a quit request ends it). The OpenXR scene thread keeps drawing; frame_pacing.c's bounded catch-up resyncs afterwards. main.cpp cannot be compiled in the cloud (toml.hpp missing); the new function was checked on its own.

Game:
- Plates: the side-plate geometry moved out of fm_model_cabinet into fm_model_plate(b, k) (k 0-3 right from the cabinet out: room lights, hands, picture, pads see-through; 4-7 left: pad lamps, blacklight, autoplay, pop-out).
  - plates_layout() gives each plate a frame that takes its old cabinet-frame coordinates to an arc: radius s_plate_r (0.80 m; FM573_VR_PLATE_R or the menu), centred where the player stands (s_stand in front of the roll), first plate at 45 degrees, each next one a plate's width + 18 mm further round, turned to face the player; heights unchanged.
  - All the plate code (sliders, hands, autoplay, picture, pop-out, labels, their lamps) uses s_plate[k] instead of s_cab. The perf monitor rides plate 0.
  - Plates are drawn whether or not the cabinet is (the old bare-mode plate boxes are gone).
  - Fold icon: a tab with a line just above each plate (FOLD_Y). Touch it from above to fold the plate to the icon, again to unfold. The line glows brighter while folded. Saved as plates_folded (bitmask); "UNFOLD ALL PLATES" in the menu.
- Pause menu: the left Menu button opens and closes it 0.6 m in front of the head (level, turned to face the player) and pauses the game: fm_vr_poll calls psx_mod_hold until it closes, letting go if the headset stops drawing for 2 s.
  - Controls: either stick up/down chooses (repeat after 0.4 s, then every 0.12 s), left/right changes, A or X opens or does, B goes back (from the first page it closes).
  - While open: no game buttons, and the X-hold (glove fit) and B-hold (perf monitor) are ignored.
  - The log MARK moved into the menu (Testing page).
  - Text is drawn with the perf font into a 512x512 texture; glyphs ! + < > added.
  - Test hook: FM573_VR_MENU_OPEN=page opens it at start (vr_preview).
- Pages and lines:
  - Picture: screen, CRT, glow, cabinet.
  - Pop-out and depth: GOOD/BAD/OK/MISS, combo, depth.
  - Room and lights: room (den/arcade, rebuilt live), room lights, blacklight, topper sign, instruction card, marquee light, marquee fix (FM573_VR_DOT).
  - Hands and gloves: hands, fit the gloves, cords, cord length.
  - Pads: pad lamps, see-through, pad weight (flex), punch rule (push/touch), pad motor speed (60-300, real 120; sys573_set_pad_speed on the emulation thread).
  - Sound and haptics: vibration, cabinet sounds volume (fm_sfx_set_volume; the stream now opens even at 0), hit sound.
  - Place and comfort: recentre, stand distance, eye height, floor adjust, headset floor, plates distance, unfold all.
  - Testing: performance monitor, autoplay, autoplay fastest/slowest, Start skips warnings (fm_board_skip_warnings), desktop mirror vsync, drop a log mark.
- All saved in vr_settings.txt as they change. settings_load now runs before the env reads, and each env variable still overrides the saved value for one run.
- Not in the menu (start-up only): the runtime's PSX_* settings in the .bat files (internal resolution, supersampling, host sampler), FM573_DATA / LOG / SCRIPT / DIP / FAST_BOOT / BENCH / AB.
- Files: handoff_menu_1. Fork: main.cpp 5bec2720, mod_plugins.h 40c92efb. Game: fm_vr.c 766d6312, fm_vr.h fbd8150d, fm_vr_model.c edd48acf, fm_vr_model.h f8636a73, fm_sfx.c 2eaff5cc, fm_sfx.h a8bbb7ca, fm_board.c c84b3a7a, tools/vr_preview.c d18998d2.

### 2026-11-22 02:10: marquee brightness, plates slide round the circle, headset view loss logged

Test of 01:45. Three things came up.

- Once, the VR view went back to Virtual Desktop while the game kept running in the flat window. CAUSE (user, 01:14): not a crash, but Virtual Desktop's own gesture: double-tapping the left controller's Menu button returns to the VD desktop. The pause menu uses that button, so opening and closing it quickly can trigger it; B also closes the menu. In play_20261122_010057.txt the headset drew a steady 120 fps up to 66.6 s, then the log just stops. The pause there (46.8 to 48.4 s) had resumed fine, so the pause isn't implicated. The console file had already been overwritten by the next run.
  - Now fm_vr_poll (emulation thread) logs "XR LOST" when the headset hasn't drawn for 1.5 s while the game runs, and "XR BACK" when it draws again. If it happens again, keep console_last.txt before restarting: it holds the runtime's OpenXR messages.
  - Also seen: about one second of late headset frames (15-88 ms) right after resuming from a pause, while the game caught up (61 fps briefly). Not fixed yet.
- The marquee option wasn't what it looked like. "MARQUEE LIGHT" scaled only the coloured light the dots throw on the bezel, bar tops and gloves, which is hard to see.
  - It is now MARQUEE BRIGHTNESS (25-200%): a new shader uniform u_mq scales the dot display itself (mode 3), and the same s_mq_gain still scales the light.
  - The "MARQUEE FIX" line (FM573_VR_DOT: mirror/flip/swap colours, a fallback from when the wiring was being worked out) is gone from the menu; the env switch stays.
- Plates slide along their circle: PLACE AND COMFORT > PLATES AROUND YOU sets the first plate's angle, 30 to 140 degrees from straight ahead (default 45). Both sides move together, so they can sit beside you or behind your view. Below about 40 degrees they can reach into the cabinet. Saved as plate_angle; env FM573_VR_PLATE_ANGLE.
- File: handoff_menu_2 (fm_vr.c only); the rest is unchanged since handoff_menu_1.

### 2026-11-22 02:30: stutter around pausing, likely the desktop window going quiet

Tonight's logs (play_20261122_010057, 011205, 011240):
- The 240 fps bursts after some resumes are not the pause. Those pauses were in the first ~47 s (game frames < 2850), when fast boot (FM573_FAST_BOOT, fm_board.c psx_mod_set_fast_forward) is still fast-forwarding the boot checks.
- The stutter: about 0.5 s after the menu OPENS and again about 0.5 s after it CLOSES, one ~55 ms late headset frame, then about 0.5 s later a cluster (a 90-100 ms frame, then 30, 25, 20, 15 ms). It comes whether the game is paused or running, so it follows the pause and resume, not the menu.
- Likely cause: while the game is held, the desktop mirror window stops presenting, and it starts again on resume. Windows changes how it composes a window that stops and starts presenting, and each change hitches the whole GPU. Not proven; the timing fits.
- FIX (fork main.cpp, uncommitted): psx_mod_hold now re-presents the last frame to the desktop window at the game's rate while it holds (gl_renderer_present_hold_last, as the netplay hold does), so the window never goes quiet; the loop sleeps 2 ms. File: handoff_pause_1 (main.cpp).
- To check after a build: open and close the menu a few times with pauses of a few seconds, then look for LATE frames in the play log around "MENU opened" / "MENU closed".

### 2026-11-22 11:00: release session started; polish plan and package layout proposed (waiting for the user)

State at the start: game main 0116500, fork sys573 03a31d7b (both pushed by the user). Tracker: t1101, t1102 and t704 set to In progress.

Findings while planning (not yet acted on):
- PSXRecomp is PolyForm Noncommercial 1.0.0 plus PERMISSIONS.md (donations/ads allowed; the game and its updates must be free). A release must carry LICENSE, PERMISSIONS.md (or its URL) and any "Required Notice:" lines, plus the runtime's third-party notices (psxrecomp/runtime/licenses).
- The game repo has no LICENSE file of its own. runtime573 carries MAME's BSD-3 notice (runtime573/LICENSES).
- data573 today comes from tools/make_573_data.py reading MAME's nvram after the install. t103 showed the onboard flash equals MAIN_EA.DAT and the PC card equals SOUND_EA.DAT byte for byte, so first launch can build both straight from the CHD (libchdr is already in the fork). The cartridge (fghtmn.zip), H8 table and BIOS (sys573.zip) need no MAME run either.
- OPEN: m48t58.bin (RTC/NVRAM) is copied from MAME's nvram after the install. To check: does the game boot from a blank RTC (it may run its own first-time setup), or can setup write one, so players need only the three MAME files and never a MAME install.
- vr_settings.txt and the play logs live in repo\data573 and repo\logs; a release needs a user folder apart from the built data. The play log is on by default (FM573_LOG=0 turns it off): off in the release.
- data573\vr_art_topper.fmt / vr_art_card.fmt (from the user's photos) and the converted meshes live in the same folder as the dump-derived files; packaging must pick files by name, never copy data573 whole.
- The user's own saved settings (screen 4 wall, cabinet off, CRT off, plate angle 70, radius 0.75, stand 0.45) are not the first-time defaults; the release ships with no vr_settings.txt.

### 2026-11-22 11:15: decisions; new-player defaults; RTC test built

User's answers to the 11:00 plan:
- Plan approved, with the depth default changed to 0 (off).
- Our code is MIT. New repo LICENSE, with a scope note: it does not cover psxrecomp/ (PolyForm NC + PERMISSIONS.md), runtime573's MAME-derived parts (BSD-3), third-party models, or the game.
- Distribution: **the same as PSXRecomp.** The release ships the built FightingManiaVR.exe (the machine-translated game and BIOS code are inside it, as in upstream's release exes). It never ships the game EXE, the generated C, the BIOS file, the flash/card/RTC images, the cartridge or H8 dumps, Konami art or logs. The player's own MAME files are checked by hash and supply all the game data. No compiler in the package and no first-launch build. This replaces the "first launch builds locally" idea in t704.
- Ship the converted pad and hand meshes (.fmm) with a CREDITS file and their licences.
- Test pieces: autoplay and the perf monitor stay in the menu; the A/B mirror-vsync line goes; census tools stay in the source only.

New-player defaults (port/fm_vr.c; a saved vr_settings.txt still wins): general depth 0 (was 2 = 40 mm), plates radius 0.75 m (was 0.80) and angle 70 degrees (was 45, which can reach into the cabinet), red boxing gloves (hand 1). Already defaults: screen 0 (cabinet monitor), cabinet on, CRT subtle, glow soft, GOOD/combo move, see-through 0, den. The release launcher will set FM573_LOG=0 and leave the perf monitor off; the dev .bat files keep logging.

PSXRecomp's disc identity (docs/ORIGINAL_DISC_POLICY.md): `required_disc_sha256` in game.toml, SHA-256 over all decoded 2352-byte raw sectors for a CHD. Our game boots from the board, not the disc, so setup will use the same hash for the CHD and SHA1 for the zip members, then check the extracted data files each launch.

RTC (m48t58.bin, 8 KiB): bytes 0x00-0x77 are an install header ("GQ918", 0x20, "EAA", then what looks like a 2-byte checksum and 0xFF fill); 0x78-0x387 zero; from 0x388 the game's own tables (initials and scores such as S.K, T.K, Y.Y, and settings). The runtime loads it and never writes it back. Test (play_rtc_test.bat): A = all zeros, B = header kept, the rest zeros, in work\rtc_test\A and B with copies of the other data files (the real data573 is untouched; console to logs\console_rtc_A.txt / _B.txt, fast boot off). If A or B boots to the title, setup can write that and players never need a MAME install.

Files: handoff_release_1 (fm_vr.c 979032990b704ad8ad8af2eda3daf29d, LICENSE 7797325f8ab73d60fffeac1a178caf1c, play_rtc_test.bat c7e9d1d653f9a7144f5233b9fc2015e5).

### 2026-11-22 12:40: RTC answer; first-launch setup tool (t704)

RTC test (user, 12:11): both A (all zeros) and B (header only) ran OK. Setup writes an all-zero m48t58.bin, so the release needs nothing from a MAME install and we ship no game-made data. (The runtime never writes the RTC back, so high scores and operator settings reset each launch; saving it to the player's folder is a polish item.)

MAME's own hashes (ksys573.cpp, read 2026-11-22) match the user's files: gq918eaa.u1 CRC 4bf384d9, gq918eaa.u6 ce84419e (BAD_DUMP in MAME), 700b01.22g 6cf852af, h8b01.bin 508b057d, CHD 918xxb02 SHA1 8ced8952fff3e70ce0621a491f0973af5a6ccd82 (the header's own SHA-1: offset 48 in a v4 CHD, 84 in v5). fghtmn.zip also holds gq918xxb.31m/.27m (MAME's factory flash page 0), which setup does not need. The disc root holds MAIN/SOUND.DAT and the _AA/_EA/_KA/_UA versions plus PSX.EXE.

**port/fm_setup.cpp** (CMake target fm-setup, FightingManiaVR-setup.exe; build_fm.bat now builds fm-runtime and fm-setup):
- `FightingManiaVR-setup <folder> <out>` finds fghtmn.zip, sys573.zip and 918xxb02.chd under the folder (up to 3 levels down, any letter case).
- Zip members (top-level only, so fghtmna/... is ignored) through a small central-directory reader and miniz's tinfl (libchdr already links miniz); each is checked by MAME's CRC32 and a pinned SHA-256.
- The CHD through the runtime's PS1::ISOReader; MAIN_EA.DAT and SOUND_EA.DAT are checked by SHA-256 (the same bytes as data573's main_flash.bin and card1.bin). A different CHD header SHA-1 is only a note, since the files are what count.
- The game program comes out of the flash at 0x24 (0x800 header + text 0x16B000), checked by the 573 CRC at 0x20 and its SHA-256 (SHA1 2ac7ba69...).
- Writes main_flash.bin, card1.bin, cart_eeprom.bin, cart_id.bin, h8_response.bin, 700b01.22g, GQ918_EAA_main.exe, and m48t58.bin (zeros, only if none exists), each via a .part file and a rename, then re-checks the folder. `--verify <out>` checks a folder alone. Exit 0 ready, 1 problem (nothing written when an input is wrong), 2 usage.
- Linux test in the bridge shell (gcc 11; libchdr, lzma, zstd, miniz and the reader compiled by hand in ~/fmset): 0.9 s; every output byte-identical to data573, work\GQ918_EAA_main.exe and psxrecomp\bios\700b01.22g. A flipped byte in gq918eaa.u1 and a missing CHD were refused with nothing written.
- setup_test.bat: runs setup into work\setup_test, then boots the game in a flat window with FM573_DATA and --bios pointing there.

Still to do for the release folder: the VR meshes also load from the FM573_DATA folder (they had to be copied for the RTC test), so the package needs a separate assets folder; settings and logs need the user folder; does the runtime read game\GQ918_EAA_main.exe at run time (the --game toml names it)?

Files: handoff_release_2 (fm_setup.cpp bf6034a540ba1556a48128611e4a5873, port/CMakeLists.txt 79bb577726a496a0d7a827c3566b5596, build_fm.bat 65f050485464eb008da421df64110582, setup_test.bat 14ac984941b52e68939ae1b62c5fbc00).

### 2026-11-22 12:55: setup works on Windows; the release folders; the RTC kept between runs

Setup test (user, 12:24): build_fm.bat built both exes; setup_test.bat wrote all 8 files into work\setup_test and the game booted from that folder (BIOS from there too). t704 is done.

The runtime reads the game EXE at run time. psxrecomp main.cpp arm_text_image_guard() loads the EXE that game.toml names ("text image guard armed ... local EXE"), or else the disc's boot EXE. With neither, "no statically compiled game function will run; the game's own code is interpreted". game.toml's exe path resolves relative to the toml's folder (recompiler/src/config_loader.cpp host_resolve). So the release ships its own game.toml (our text, no game data) with `exe = "../user/data/GQ918_EAA_main.exe"`, the file setup writes.

Folders (port/fm_vr.c dir_data / dir_assets / dir_user; fm_sfx.c; fm_board.c). Each falls back to the data folder, so a dev checkout behaves as before:
- `FM573_DATA`: game data from setup (flash, card, cartridge, H8; the BIOS is passed with --bios).
- `FM573_ASSETS`: our shipped files (vr_pad_shell/led.fmm, vr_glove.fmm, vr_hand_*.fmm, vr_hands.txt, and the photo art if a player makes their own).
- `FM573_USER`: the player's files (vr_settings.txt, vr_sfx_log.txt, m48t58.bin).
- `FM573_LOG_DIR` (already there): play logs.

RTC kept between runs (fm_board.c): with FM573_USER set, m48t58.bin loads from that folder if present (else from the data folder) and is written back through a .part file when the game's own bytes 0x0000-0x1FF7 change. It is checked every 300 frames in input_poll, and once more at exit (atexit). 0x1FF8-0x1FFF are the clock control and time registers, refreshed on every read by runtime573 rtc_latch, so they don't count as a change. Without FM573_USER nothing is written (data573's MAME image stays as it is). The clock offset the game sets is still not kept (the clock restarts from host UTC).

Syntax check: fm_board.c, fm_sfx.c, fm_vr.c and tools/vr_preview.c compile with gcc -Wall -Wextra against SDL2 headers in the cloud (one sign-compare warning at the XR focus log, already there before).

Test: play_release_test.bat runs VR with FM573_DATA=work\setup_test, FM573_ASSETS=repo\data573, FM573_USER and FM573_LOG_DIR in work\user_test. The first run has no settings file, so it shows the new-player defaults. The second run should keep menu changes, and user_test should hold m48t58.bin once the game has written its data.

Files: handoff_release_3 (fm_board.c af2acb8bb5853ad29930e0264e810408, fm_sfx.c 4c36e8a3c732a9cccfd23773bd81e1c2, fm_vr.c f07645f473dd4acabdfe46e466acb855, play_release_test.bat d9f45611de89754478fd96a166bebfb0).

### 2026-11-22 13:20: slider labels; free play on by default; release test without photo art

User (12:47): the release-layout test saved settings and the RTC fine. They asked for labels on the pad lamp and blacklight sliders, and for free play to be on for new players.

- Slider labels: plate labels can have two lines now ('\n' in labels_make; texture 80 x 16 per line, drawn 19 mm tall per line). PAD/LAMPS on the pad lamp slider and BLACK/LIGHT on the blacklight slider, where their coloured end markers were, the same place as the PADS label. The room light slider still has its white marker.
- RTC settings block (read from the EXE, for later use): the game copies RTC bytes 0x50-0x75 (38 bytes, read with a stride of 2 from 0x1F6200A0) to RAM 0x801DB1A8 (load 0x80058AD8). The check value at 0x74 (low) and 0x75 (high) = NOT(16-bit sum of 0x50-0x73); the table at 0x78 has its own check at 0x388/0x389. Our MAME image and the fresh one both pass this check.
- Free play: the game's working settings live at 0x801DAA70, with FREE PLAY at +0x92 = 0x801DAB02. The COIN OPTIONS page (menu table at 0x80013988; entry text 0x80013ABC, draw 0x800514B8, toggle 0x8005154C) copies 6 bytes from there (0x80051D50). The attract credit line shows "FREE PLAY" when it is set (0x80066E40), and the coin/start logic reads it (0x8005A5E0). fm_board.c fm_board_free_play() / free_play_hold(): while ours is on (default), the byte is held at 1 once the game proper runs (FMW_TOP == 1), so the settings load at boot can't undo it. Off: the game's own operator setting applies. Pause menu: a new GAME page (FREE PLAY, START SKIPS WARNINGS), saved as free_play; FM573_FREE_PLAY=0 turns it off for one run. With it on, the operator menu shows FREE PLAY ON, and a SAVE there writes it into the RTC too.
- The TESTING page lost DESKTOP MIRROR VSYNC (agreed 11:15); PSX_OPENXR_MIRROR_VSYNC and FM573_VR_AB still work.
- play_release_test.bat now takes its models from work\assets_test, which holds only what the release ships: vr_pad_shell.fmm, vr_pad_led.fmm, vr_glove.fmm, the four vr_hand_*.fmm and vr_hands.txt. No photo art, so it shows the cabinet as a new player sees it.
- Syntax check in the cloud (gcc -Wall -Wextra, SDL2 headers): clean apart from the old sign-compare warning.

Files: handoff_release_4 (fm_vr.c 2ec9629141eba38e351d24025f8baa3d, fm_vr.h d5824cb58583e20c4f36fa1bc7afe8ce, fm_board.c 1461dc674e1b81d84293c8657c621f7d, tools/vr_preview.c 59bcf8bc8771ae440a7cb456c0496e8b, play_release_test.bat 5645be4d84c9fba3c035c5e7518b0467).

### 2026-11-22 14:38: LOCKED IN as f10521a

User: the labels, free play and the cabinet without art "look good"; lock in. Game repo main f10521a "Release prep: first-launch setup, release folders, free play, MIT licence" (fork unchanged at 03a31d7b). The user pushes: `cd /d F:\FightingMania\repo && git push origin main`.

### 2026-11-22 14:55: marquee image from the launcher

User: let the player give their own marquee image, chosen in the launcher.

- The runtime's launcher already has a native file picker for mod resources (upstream's bezel mod: psxrecomp mods/builtin/packages/psx.presentation.bezel, runtime/src/mod_builtin_bezel.c; docs/MOD_PACKAGES.md "Owner-selected resources"). The chosen path is saved in mods/state.toml, and a trusted plugin reads it with psx_mod_current_resource_path() when the plan activates.
- New mod **fm.marquee**: port/mods/preloaded/packages/fm.marquee/1.0.0/manifest.toml (format 5, game_id GQ918-EAA, feature "marquee" on by default, resource "image" = file, *.png/*.jpg/*.jpeg/*.webp, plugin fm.marquee). port/CMakeLists.txt now sets PRELOADED_MODS_DIR to port/mods/preloaded (it was NONE).
- fm_board.c marquee_activate() (psx_mod_register_activation_plugin("fm.marquee")) passes the path to fm_vr_marquee_image(). FM573_VR_TOPPER_IMAGE wins when set.
- port/fm_image.cpp fm_image_load_fit(): reads the file, decodes it with the runtime's texture_image_decode (stb_image for PNG/JPEG, libwebp), crops the middle to the topper's TOPPER_ART_ASPECT 2.786 : 1, averages it down to at most 1024 wide, rows bottom first.
- fm_vr.c: tex_load split into tex_upload + tex_load. art_ensure() loads the marquee image first (falling back to vr_art_topper.fmt) and reloads when the path's generation changes; the draw calls it when the generation changed. The topper mesh is made when any topper art exists. tools/vr_preview.c has a stub fm_image_load_fit.
- Test: play_launcher_test.bat (play_release_test.bat without --no-launcher).
- Checks: fm_image.cpp g++ -fsyntax-only clean; fm_board.c, fm_vr.c and vr_preview.c gcc clean in the cloud (the old sign-compare warning aside).
- Files: handoff_release_5 (fm_vr.c 172c21f657dd7ab482dfdb274998f198, fm_vr.h 5c4d22880cd5bd211eccc2c5b93dc37c, fm_board.c 03deb012028d67da9afccaf580fb5441, fm_image.cpp 169b582bbf72187cdcd75c36c5ba4ad0, port/CMakeLists.txt dc2e22052cc5c5dc17019315072a4a6d, fm.marquee manifest.toml 143a135e5c0cc1ffe4102230c4241820, tools/vr_preview.c 469205c8b18b3ebdb712e3b9a5f933e0, play_launcher_test.bat 38cc80ee68adeb3e575196dd107e18da).

### 2026-11-22 15:00: native Quest build, first look (t801)

- Upstream PSXRecomp has no Android build. docs/OPENXR_RENDERING.md: the OpenXR backend is Win32/OpenGL and "does not provide an Android/standalone Quest build". docs/ecosystem-watch.md lists a community experiment (douglasjv/r4, exp/android-runtime-douglas): arm64 SDLActivity, app-private paths, software renderer stubs, AArch64 fiber context switching, API 26 debug only, clones SDL during the build, no device results.
- Seven runtime/recompiler sources have x86 guards (host_sampler.c, render_thread.c, mdec.c, ...) to check for ARM fallbacks.
- Our VR scene (fm_vr.c) is desktop GL with GLSL 3.3/4.6. Quest needs GLES 3.x + EGL + Meta's Android OpenXR loader (XR_KHR_opengl_es_enable), and so does the runtime's GL renderer.
- PC data point from the play logs: during the fast boot the game runs at 330-820 fps (5-14x real time) on the user's PC with the OpenGL renderer. The recompiled game itself is light; a Quest 3 core is very roughly a third to a quarter as fast (an estimate, not a measurement).
- Proposed order: Q1 a benchmark APK (arm64 runtime + recompiled game, flat, software renderer, data pushed by adb, fps and frame times to logcat) to measure the CPU side on the headset; Q2 GLES renderer + Android OpenXR + the scene's shaders in GLSL ES; Q3 packaging and setup on the headset (t802), passthrough (t803).

### 2026-11-23 20:30: the launcher takes the board data; setup scans a folder you pick

User: the launcher (play_launcher_test.bat) would not accept the game file they gave it; can it scan a folder? Android SDK on their PC (PowerShell; see t801): NDK 27.3.13750724 / 28.2.13676358, platforms android-35 / android-37.0, build-tools 35.0.1 / 36.0.0, CMake 3.22.1 / 3.31.6, adb present but no device listed.

Why the launcher refused: it checks the picked file as a PlayStation disc (identify_disc: ISO header, the boot serial against the game id; can_launch needs verdict ok or warn). A 573 install CD has neither, and the runtime itself already boots board games with no disc (main.cpp: `[game] boot = "board"` skips the disc check at start).

Fork (psxrecomp573, main.cpp + mod_plugins.h, uncommitted):
- `psx_mod_register_board_media(path, check)`: a board-boot title names the file that stands for its board data and a check of it (PSXModBoardMediaCheck: nonzero = ready; may write a label).
- With it registered and g_game_boot_from_board: the launcher's initial disc is that file, `gi->disc_selection_locked = 1` (no Browse button), ae_disc_verify returns the title's verdict (ok/bad, iso_ok 1, the label in the serial field), the setup wizard's disc_ok uses the check, no cached mod prepare on that path, and resolved_disc is cleared before the start's disc block, so it is never mounted.
- Syntax check in the cloud with the build's own defines (from build/port/build.ninja), SDL3 3.4 headers and the tree's toml11: clean. Two of the seven edits sit in #if blocks this build does not compile (PSX_HAS_SETUP_WIZARD, PSX_LAUNCHER_MOD_COMMIT_WORKER_SAFE). The launcher's disc_selection_locked line is in the RECOMP_LAUNCHER_HAS_ARTWORK_GALLERY block, which is compiled.

Game:
- port/fm_dump_ids.h: the pinned sizes, CRC32s and SHA-256s, shared by setup and the game.
- fm_board.c: board_media_check() hashes main_flash.bin, card1.bin, cart_eeprom.bin, cart_id.bin and h8_response.bin in the folder of the given path (psx_sha256), caches the result per path, and labels it "GQ918 EAA" or "RUN SETUP". The constructor registers <FM573_DATA or data573>/main_flash.bin.
- fm_setup.cpp: main() split into run_setup(). With no arguments it opens a folder picker (tinyfd_selectFolderDialog; tinyfiledialogs.c from recomp-ui/src/third_party, zlib licence; Windows libs comdlg32 ole32 shell32 user32), writes into $FM573_DATA (else <exe dir>/user/data) and shows the result in a message box. One argument = the output folder. A file given instead of a folder means its folder. Linux test: given tools/gamefiles/fghtmn.zip, it found everything and wrote identical files.
- play_launcher_test.bat now follows the release flow: data folder work\setup_gui_test, setup's picker first if it is empty, then the launcher with --bios from that folder; models from work\assets_test, the player's files in work\user_test.

Files: handoff_release_6 (fm_board.c 1ea493fab7e618f786f4b31fca5a8d47, fm_setup.cpp 0e3b5eec3c9ea58ca05d24bbd2be01b6, fm_dump_ids.h 879b7c741a6bc6050ed552ec03c9eeb9, port/CMakeLists.txt 0b9e262450e10e37a742350f7616ba68, psxrecomp main.cpp 1ffe99b62c27c0e1f6ae5b31e7756b00, psxrecomp mod_plugins.h f05d09c0ba111bd9db8e7d71934248a9, play_launcher_test.bat 8865546e240599b95ba69644cc702ee8). The marquee files from handoff_release_5 are still uncommitted too.

### 2026-11-23 21:05: launcher parked; first native Quest build (benchmark APK)

User (20:35): "the launcher is still having issues": park it for later (tracker t1102). The handoff_release_6 changes stay on the PC, uncommitted. The Quest is connected and ready.

Building for the Quest: Google's downloads (dl.google.com, maven.google.com) are blocked from the cloud, so the NDK came from the user's PC. Clang 18 from the cloud plus the NDK 27.3 sysroot, the clang runtime libraries and sources/android/cpufeatures (NDK 27.3 uses clang 18 too). With CMAKE_SYSTEM_NAME Android, CMake wants a "standalone toolchain" with aarch64-linux-android-gcc names: wrapper scripts with -resource-dir, compilers set in the toolchain file (port/android/android-arm64.cmake). SDL 3.4.10, zlib 1.3.1 and libwebp 4fa21912 come from source via FETCHCONTENT_SOURCE_DIR_*; with a source dir, PSX_DEPS_OFFLINE must stay off (it errors). Configure with -DPSX_OPENXR=OFF -DPSX_RECOMP_UI=OFF.

Result: only 2 of the 697 runtime objects needed changes, and all 381 game shards and the 700B01 BIOS compiled unchanged for arm64. Build time on 2 cores: about 5 minutes.
- psx_fiber.c: bionic has no getcontext/makecontext/swapcontext, so there is a new AArch64 backend (saves x19-x30 and d8-d15, swaps sp; a new fiber's first frame returns into psx_a64_start with x19 = the fiber). Not run yet.
- main.cpp ovl_look_catalog_snapshot(): the launcher's mod provider only with RECOMP_LAUNCHER.
- runtime.cmake: on ANDROID the runtime is a SHARED library with OUTPUT_NAME main (SDL's activity loads libmain.so; SDL_main.h renames main) and links GLESv3 EGL android log. android_gl_stubs.c stubs glGetTexImage and glClearDepth, which are desktop only. The GL renderer is not used; --renderer software.
- Imports: everything resolves in the API 29 libraries except memfd_create (bionic API 30+); the Quest 3 is API 32+, and the APK's minSdk is 32.
- fm_board.c: FM573_BENCH=1 fast-forwards for FM573_BENCH_FF_S seconds (default 60), then runs at normal speed as long again, logging game fps every 2 s with SDL_Log (logcat tag SDL/APP) and stdout. On Android, stdout/stderr go to $FM573_LOG_DIR/console_last.txt and the working directory is $FM573_USER.

APK (no aapt2 here): port/android/axml.py writes the binary AndroidManifest.xml with literal values only, so there is no resources.arsc; androguard parses it back correctly. Java: SDL's org.libsdl.app + port/android/FightingManiaActivity.java (getLibraries = {"main"}, the folders set by Os.setenv, arguments --bios data/700b01.22g --game game/game.toml --renderer software --no-launcher), javac --release 11 against platform 35's android.jar, d8 --min-api 32. Zip, then apksigner (v3, cloud debug key). Package com.corriedivitt.fightingmaniavr, launcher activity .FightingManiaActivity, debuggable. 14.9 MB; libmain.so 50 MB stripped.

On the PC: work\quest\FightingManiaVR-bench.apk (d6c5b675bb24b220d091f054ecfb0782) and work\quest\quest_bench.ps1 (4c94d3525385ceefce81d27bdebd60b2). The script installs the APK, pushes work\setup_test's data and BIOS, game.toml + the EXE, and psxrecomp\bios\700B01.toml to /sdcard/Android/data/<pkg>/files, starts the app, waits 135 s, and pulls logcat (logcat_all.txt, logcat_bench.txt) and console_quest.txt. The headset must be worn: the Quest pauses an app nobody looks at, and SDL blocks on pause.

Source hand-off quest_src_1 (written into the repo; the PC copies were checked unchanged first): port/fm_board.c d4d805a1547e27e6daee4d683ff94c13, psxrecomp runtime/runtime.cmake eac200f1cc11ff3ff5b1ad1ef83bd542, runtime/src/main.cpp 7d37624e8ffce50b8e2b6c0b50a2a7a5, runtime/src/psx_fiber.c e0e2347e339ae07349218a75d32cbee2, runtime/src/android_gl_stubs.c (new) 346296778f01016e25b90c48f9e2015c, port/android/ (new: FightingManiaActivity.java, axml.py, make_manifest.py, android-arm64.cmake, README.md).

### 2026-11-23 21:15: first Quest run: the APK loads, SDL_main returns at once

User: "it closes straight away". From logcat (the ps1 had saved it as UTF-16; it now writes UTF-8). Quest 3 (eureka), Adreno driver 0837.0.9. libmain.so loads with no missing symbols; SDL onCreate, nativeSetupJNI, surface 1280x800; "Running main function SDL_main from libmain.so", then "Finished main function" 5 ms later. So the runtime returned early from one of its start checks, and console_last.txt was not pulled (not written, or not there).

Changes (quest_bench_2, quest_src_2):
- fm_board.c (Android): stdout and stderr now go through a pipe to a thread that writes every line to logcat (tag fm573-out) and to $FM573_LOG_DIR/console_last.txt. Repo copy f888f8fd03161e86881257ecabd83cec.
- APK versionCode 2 (0.2-bench) 810866156e6b7c811a36a14646a9d0a9.
- quest_bench.ps1 ed96d644849f367c3a0ad2dc1e2e5a7f: logs saved as UTF-8; logcat_game.txt (tags fm573-out and SDL/APP); quest_files.txt (ls -lR of the app's folder); stops waiting once the app has closed.

### 2026-11-23 22:20: Quest run 2: the runtime starts; Permission denied on its files

With stdout in logcat (tag fm573-out): "psxrecomp: main() entered", then "failed to load --game .../files/game/game.toml: ... posix_stat ... Permission denied". console_last.txt could not be written and the chdir to user/ failed. Cause: quest_bench.ps1 had made the folders under /sdcard/Android/data/<pkg>/files with adb shell mkdir before the app made them, so they belong to the shell, and Android's scoped storage keeps the app out.

Fix (quest_bench_3 / quest_src_3):
- FightingManiaActivity.java uses the app's private storage (getFilesDir() = /data/data/<pkg>/files) and makes data, game, psxrecomp/bios, user, logs and assets there. Repo copy: see the md5 below.
- APK 0.3-bench (versionCode 3) 561452d43f2ec4aac90dde9605c6d5b0.
- quest_bench.ps1 329886070d2815640c7c73def3356c5d: uninstalls first, pushes to /data/local/tmp/fmvr, then `adb shell run-as <pkg> cp ...` into files/... (the benchmark APK is debuggable), ls -lR to quest_files.txt, and pulls console_last.txt with `adb exec-out run-as <pkg> cat`.
- Good news from run 2: the runtime itself starts on the Quest (main entered, the execution profile printed).

### 2026-11-23 22:23: the game runs natively on the Quest 3: benchmark results

User: "it ran that time". APK 0.3-bench, flat window, software renderer at native 1x, private storage. From logcat (work\quest\logcat_game.txt, console_quest.txt):
- The runtime starts as on the PC: game config loaded (boots from board storage), BIOS 700B01, text image guard armed (local EXE), "bios phase: end=game_entry frame=358" (the same frame as on the PC), so **the new AArch64 fibers work**. Panel 120 Hz, pacing 59.94 Hz; a controller was found (the Touch controllers as an SDL gamepad); SDL low-latency audio on. No stalls, watchdog lines or interpreted blocks.
- Fast-forward, boot and flash check (frames 0-2800): 135-196 game fps, **2.2-3.3x real time** (the PC fast boot: 330-820 fps).
- Fast-forward, game proper (attract, frames 2900-7100): 83-102 fps, **1.4-1.7x real time**.
- Normal speed (60-120 s): a steady **59.9-60.0 fps**, no dips.
- Reading: on one Quest 3 core the recompiled game plus the CPU software renderer (native resolution) has roughly 40-70 % headroom at 60 fps. The VR build would draw with the GPU (GLES) instead of the CPU renderer, and the VR scene runs on its own thread, so the game thread should keep this headroom or more. Not measured yet: GPU cost of our scene on the XR2 Gen 2 (about 180,000 triangles and the lamp shaders on the PC).

Next (Q2, to agree with the user): GLES 3 port of the runtime's GL renderer (gpu_gl_renderer.c, desktop GL today) and of fm_vr.c's shaders (GLSL ES 3.00), the OpenXR backend on Android (Meta's loader, XR_KHR_opengl_es_enable, EGL), and the Touch controllers through OpenXR. Then t802: real packaging (release key, icon, VR intent category, the player's own dump on the headset).

### 2026-11-23 22:29: LOCKED IN

User: saw the game picture in the Quest's flat window and heard sound during the benchmark; lock it in. Fork psxrecomp573 sys573 4d1aac4f "Android/Quest build; board-boot media hook for the launcher". Game repo main: the commit carrying this entry (submodule bumped). It includes the marquee mod and setup's folder picker, and the board-media launcher changes the user found still had issues (parked, t1102). Not committed: game/game.toml's new `[controller] multitap_analog = true` (not written by the assistant; most likely the launcher saved it during the launcher test). The user pushes, fork first:
`cd /d F:\FightingMania\repo\psxrecomp && git push origin sys573`, then `cd /d F:\FightingMania\repo && git push origin main`.

### 2026-11-23 22:40: Quest Q2a: the runtime's GL renderer on GLES 3.2 (built, not yet run)

The first step towards VR on the Quest: draw the game on the GPU. The runtime's GL renderer is GL 3.3 core / GLSL 330 and maps closely onto GLES 3.2. Its formats (R16UI/RED_INTEGER, RGBA8, DEPTH24_STENCIL8) and calls (glBlitFramebuffer, glReadBuffer) exist there. glMapBuffer is loaded at run time and its feature switches itself off when missing; glGetTexImage is only in the OpenXR capture path.

Changes (Android only):
- main.cpp configure_core_gl_context_attributes() and gpu_gl_renderer.c gl_renderer_init_context(): request an ES 3.2 context (SDL_GL_CONTEXT_PROFILE_ES).
- gpu_gl_renderer.c compile_shader(): GLSL 330 becomes GLSL ES 3.20 (version line, default precisions for float/int/sampler2D/usampler2D/isampler2D, `#define noperspective`; PlayStation vertices all have w = 1, so perspective interpolation gives the same values). On a compile failure the converted source goes to the log.
- glClearDepth becomes glClearDepthf (declared; it is in libGLESv2). The two BGRA uploads (the present texture and the OSD) use GL_BGRA_EXT as their internal format (EXT_texture_format_BGRA8888; Adreno has it).
- FightingManiaActivity.java: reads files/env.txt (NAME=VALUE lines) before the game starts. The renderer comes from FM573_RENDERER (default opengl).
- APK 0.4-gles (versionCode 4) 42fa8b4cfeb2fc7b6d7201049e7a96ac; quest_bench.ps1 3051f4d59eee54efaf4305512c8bd1e8 with -Renderer opengl|software and -Lines 240|480|960 (written into env.txt).
- Possible next problem: GLSL ES has no implicit int-to-float conversion; the first run logs every shader that fails.
- Repo (quest_src_4): main.cpp 3263b436dd569ccb8eb601b0eaee2aec, gpu_gl_renderer.c bc04229cf39f90e245c98cd8c3b53d76, port/android/FightingManiaActivity.java efe04407a2c999f4409bcac8207a5c32, make_manifest.py 1e59640c3df2ae67228f38877f500b48.

### 2026-11-23 22:55: Q2a works (GLES picture); Q2b: the first native VR build (built, not yet run)

Q2a result (user): "a sharper game picture". The log shows "OpenGL context created (OpenGL ES 3.2 V@0837.0.9 ... Adreno (TM) 740)", internal resolution 480 lines (2x), and **every renderer shader compiled** after the GLSL ES rewrite. Speed is about the same as with the CPU renderer (fast-forward boot 3.0-3.3x, game 1.5-1.8x real time, a steady 60 fps at normal speed): the time goes on running the game, not drawing it.

Q2b, OpenXR on the Quest (Android only, all guarded):
- psx_openxr.c: an Android branch: EGL + GLES 3.2 headers, XR_USE_PLATFORM_ANDROID / XR_USE_GRAPHICS_API_OPENGL_ES, swapchain images XrSwapchainImageOpenGLESKHR. Before the first call, xrInitializeLoaderKHR (XR_KHR_loader_init_android) with the Java VM and activity from SDL_GetAndroidJNIEnv / SDL_GetAndroidActivity. Instance with XR_KHR_opengl_es_enable + XR_KHR_android_create_instance (XrInstanceCreateInfoAndroidKHR). xrGetOpenGLESGraphicsRequirementsKHR. Session binding XrGraphicsBindingOpenGLESAndroidKHR (eglGetCurrentDisplay/Context, the config found by EGL_CONFIG_ID). The rest is unchanged.
- openxr_dependency.cmake allows ANDROID. The Khronos loader (OpenXR-SDK 1.1.54, from the PC's build/port/_deps) builds for Android, statically. The toolchain needs CMAKE_SYSTEM_LIBRARY_PATH .../aarch64-linux-android/29 for find_library(android/log).
- The whole Android build with -DPSX_OPENXR=ON compiles and links: the runtime's XR present paths and fm_vr.c's scene. The only new import is libz (a stable system library).
- fm_vr.c: compile() rewrites GLSL 330 core to 320 es with precisions and now logs a failing shader. Both of the scene's shaders were checked offline with glslangValidator (built from KhronosGroup/glslang in the cloud) as GLSL ES 3.20: no errors. glClearDepth becomes glClearDepthf; the GPU timer read falls back to glGetQueryObjectui64vEXT.
- To watch: the sRGB handling. On Windows the runtime turns GL_FRAMEBUFFER_SRGB off around its copy into the sRGB swapchain. On GLES the same enum is EXT_sRGB_write_control (Adreno has it), so it should behave the same; if colours look too dark or washed out in the headset, look there.
- Manifest (port/android/make_manifest.py; axml.py gains authorities and resizeableActivity): GLES 3.2, android.hardware.vr.headtracking, the org.khronos.openxr OPENXR / OPENXR_SYSTEM permissions, `<queries>` for the runtime broker providers and the OpenXRRuntimeService / OpenXRApiLayerService intents, com.oculus.supportedDevices, the com.oculus.intent.category.VR category, resizeableActivity false. Label "Fighting Mania VR".
- APK 0.5-vr (versionCode 5): work\quest\FightingManiaVR.apk 21ebc4eb4469b1c8a9eebd6167075955. Script work\quest\quest_vr.ps1 50c418bc975c30129f10c3583011bd36: data + work\assets_test models into private storage, env.txt = opengl, 480 lines, supersample 1, host sampler 0, PSX_OPENXR_ENABLE=1, FM573_VR=1, FM573_BENCH=0, FM573_VR_PERF=1. It waits until the game quits or Enter is pressed, then pulls console_quest.txt, play_quest.txt (the VR play log), logcat_game.txt and logcat_all.txt.
- Repo (quest_src_5): psx_openxr.c e25b15812a85f67304bd92579669f48f, openxr_dependency.cmake d05d61043594944bf59dd900d453acbf, port/fm_vr.c 5e4b1537c70e19138b01ba1d2c2e89e2, port/android/axml.py bf1a0002321e319f451cbcb1509b5535, make_manifest.py c662e62a872f3e4f3e4e6b5e8eb45324, android-arm64.cmake 6f31b282f42f50890523c1ae90409c1c.

### 2026-11-23 23:05: VR run 1: the Quest's loading screen stayed up; GL pipeline init fails with OpenXR on

User: "the quest loading screen showed and it just sat there". Log: the game runs (game_entry at frame 358), but "GL pipeline init failed - falling back to software renderer" comes right after the ES 3.2 context, with no shader, link or FBO message. So the XR session never starts, and the Quest waits for frames (the VR category shows its loading screen). The panel ran at 90 Hz, and "supersampling 2x (antialiasing on)" although env.txt set PSX_SUPERSAMPLE=1. Q2a's log was never checked for this fallback line, so the "sharper picture" may have been the CPU renderer in a larger panel.

Most likely cause: load_modern_gl() requires glBindFragDataLocationIndexed (dual-source blending for the semi-transparency modes). On GLES it is glBindFragDataLocationIndexedEXT (EXT_blend_func_extended). Changes (gpu_gl_renderer.c c3fec851b80489c55b5410f273c9ba61):
- On Android, LOAD tries the name, then the name + "EXT", and prints "GL entry point missing: <name>" for anything still missing.
- The GLES shader header enables GL_EXT_blend_func_extended (enable, so only a warning without it).
- "GL init: entry points or the present program failed", and each return 0 in init_gpu_raster prints its line number.
- TEX_FS (frag + blend_factor) passes glslangValidator as GLSL ES 3.20 with the extension enabled. (The validator also flags GEO_VS, TEX_VS, BLIT_VS and FB_FS, but those are cut-offs in my extraction at C macros inside the strings; the same shaders compile on the Quest.)
- APK 0.6-vr 235e182f633da91dc1c9e155485211e1 (make_manifest.py d3ca761cd28982f84c00460c8661fbd2). Run it with the same quest_vr.ps1.

### 2026-11-23 23:10: VR run 2: the GL pipeline now starts; the XR scene thread fails on EGL

User: "same issue" (the loading screen stays). Log: the EXT fix worked: "GL GPU pipeline ready (internal scale 2x, mask-bit stencil, texture window, GPU copy/upload)". But the app's process never calls OpenXR (no loader lines), and logcat has one "eglMakeCurrentImpl:1053 error 3002 (EGL_BAD_ACCESS)" from a background thread. Cause: gpu_gl_renderer.c openxr_scene_thread() makes its shared context current on the same window (SDL_GL_MakeCurrent(s_win, ...)). WGL allows that; EGL lets a window surface be current on one thread only. So the thread returns at once, OpenXR never starts, and the Quest keeps its loading screen.

Fix (APK 0.7-vr b9bd77d8c29eb2b2a053d53621534938):
- gpu_gl_renderer.c 88154e0659b856baef029402c4c6289b: on Android the scene thread uses SDL_GL_MakeCurrent(NULL, ctx), a surfaceless context (SDL allows a NULL window when EGL_KHR_surfaceless_context and GL_OES_surfaceless_context exist). It only draws to its own FBOs and the XR swapchain. It logs "OpenXR scene thread started (surfaceless GL context)" or why it could not.
- psx_openxr.c 4891562aca73de802d9c1e0c21475d4c: on Android every failed XR call prints "OpenXR <stage> failed (XrResult n)", a failed start-up prints its stage, and success prints the runtime, the eye size and the swapchain format.
- make_manifest.py 8a70d04988aa03624de3f616bb2ff573.

### Next session

State at the end of the 2026-11-22 night session (about 01:30): everything committed. Fork psxrecomp573 `sys573` at `03a31d7b`; game repo `main` at the commit carrying this handoff (submodule bumped to 03a31d7b). **Push from the assistant's VM is blocked (403); the user pushes, fork first:** `cd /d F:\FightingMania\repo\psxrecomp && git push origin sys573`, then `cd /d F:\FightingMania\repo && git push origin main`. Git in the bridge shell needs delete permission (device_request_delete_permission on F:\FightingMania) or it leaves .lock files; run it with `-c core.autocrlf=true -c user.name=Corrie -c user.email=26758304+CorrieDivitt@users.noreply.github.com` and add files by name.

What this session added (details in the entries above, 2026-11-21 21:40 to 2026-11-22 02:30):
- Pop-out and depth: OK!/BAD!/GOOD!/MISS on the hit pad; the combo between the pads and the screen; a general depth rule (every draw-order layer one DEPTH step in front of the last; attached parts keep their parent's layer; credit text stays on the back layer). Runtime: sprite layers (psx_mod_sprite_rules / psx_mod_sprite_frame).
- Picture: screen places monitor / big / close / floating / wall / projector, CRT look, screen glow, CABINET on/off in any place, PADS see-through slider.
- Pause menu (left Menu button) with every setting, including the former env-only ones, all saved in data573\vr_settings.txt; the game pauses through the runtime's psx_mod_hold, which keeps the desktop window presenting (that fixed the stutter around pausing).
- Option plates on an arc round the player, facing them; distance and angle in the menu; a line icon folds each one.
- Things to know: Virtual Desktop's own double-tap of the left Menu button returns to its desktop (B also closes the menu). The play log now writes XR LOST / XR BACK. Fast boot fast-forwards the first ~47 s (FM573_FAST_BOOT=0 turns it off).

How to hand files to the user's PC: edit in place on the device with python read-modify-write (keep CRLF where the file has it); check syntax in the cloud by staging copies (gcc + SDL2 for the game and tools/vr_preview.c; for the fork's main.cpp, which needs toml.hpp, compile the changed function on its own); stage every hand-off under a NEW folder in /mnt/user-data/outputs and compare md5s on both sides before telling the user to build. Previews: tools/vr_preview.c with FM573_PREVIEW_PICTURE (use a plain test card, not the game's own picture) and FM573_PREVIEW_SPRITES (placeholder shapes); FM573_VR_MENU_OPEN=page opens the pause menu at start.

**Next session: final polish and a release package.** Suggested order (to agree with the user first):
1. Polish pass, in the headset: anything that still feels rough (menu readability and reach, plate defaults, pad and glove feel, defaults for first-time players: screen place, depth, see-through, plate angle). Open small items: polylines and screen fills are not layered; the floor from the headset (t709); remaining once-in-10-s hitches; autoplay speed on the hardest stages; a full play-through to the ending and name entry (t603).
2. Release package, legally clean:
   - Ship only our own work: the game-side code (port/), the runtime fork (with its licence), tools, docs, and the build scripts. NEVER the game EXE, its recompiled C (game/generated), MAIN/SOUND flash images, the BIOS, security-cartridge dumps, Konami artwork (topper, card), or census logs.
   - The player supplies their own dump; the first-launch step checks the hashes and builds the recompiled game locally (t704: "User supplies the disc: hash check and first-launch build").
   - Third-party meshes: pads (jencolr, CC BY-SA), gloves and hands (ayumi ikeda, alban, JUST, zlgorithmy, German_Martian; CC BY 4.0). Either ship the converted .fmm files with a credits/licence file (CC BY-SA terms for the pads), or ship tools/make_vr_models.py / make_vr_hands.py and download instructions.
   - Packaging: a Windows zip (or installer) with the runtime DLLs, a launcher .bat that sets the lighter defaults (PSX_INTERNAL_RESOLUTION=480, PSX_SUPERSAMPLE=2, PSX_HOST_SAMPLER=0), a README (requirements: PCVR via OpenXR, Virtual Desktop or Link; controls; the pause menu; troubleshooting), and a version number.
   - Decide what the debug/test pieces become in a release: autoplay button, performance monitor, the Testing menu page, the play log (off by default?), census tools.
3. Later (post-release, phase 10): attack pattern decoding (t209), Quest port (phase 8), upstream reports (t517).

Testing tools: play log per session (`repo\logs\play_*.txt`), `tools\analyse_play_log.py`, `play_vr_test.bat`, `play_vr_census.bat` (debug build: build_fm_census.bat), the performance monitor (B held 1 s, or the menu), the log MARK (Testing page), autoplay (left plate or menu). Close MSI Afterburner and other GPU monitors before playing.

### Notes for the 573 runtime

- Bank switch register 0x1f500000: bits 0-5 select the bank, bit 6 is the security cartridge's SDA direction. The game writes 0x40-0x43 for flash and 0x50-0x57 for the card.
- Streaming audio needs SPU DMA (channel 4), the SPU interrupt, and the PC card read path all working together.

## Sources

Pages read for this assessment: [MAME ksys573.cpp](https://raw.githubusercontent.com/mamedev/mame/master/src/mame/konami/ksys573.cpp), [psx-spx Konami System 573](https://github.hscsec.cn/psx-spx/psx-spx.github.io/blob/master/docs/konamisystem573.md) (partial), [PSXRecomp](https://github.com/mstan/psxrecomp), [Wikipedia: Fighting Mania](https://en.wikipedia.org/wiki/Fighting_Mania). Other links in the tables come from search results and were not read in full. File findings come from direct analysis of the three files in tools/gamefiles.

### Quest VR bring-up - v0.8 (2026-11-23)
- v0.7 log: "OpenXR scene thread started" then "OpenXR start-up stopped at: opengl_version".
- Cause: SDL3's Android backend (Android_GLES_MakeCurrent) turns SDL_GL_MakeCurrent(NULL, ctx) into an
  unbind and still returns success, so the scene thread had no GL context; GL_MAJOR/MINOR_VERSION read 0.
- Fix (gpu_gl_renderer.c, Android only): the scene thread binds its context with
  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx) and logs the GL ES version it sees;
  unbinds with eglMakeCurrent(..., EGL_NO_CONTEXT) at the end. SDL's EGL GLContext is the EGLContext.
- APK v0.8 (versionCode 8, "0.8-vr") md5 2d28768ea8f218597d939562c83cfbd4. Not yet tested.
- work\quest\quest_logs.ps1 pulls the logs without reinstalling (use if the VR script window was closed).

### Quest VR - v0.8 result and v0.9 (2026-11-23)
- v0.8 RUNS in the headset: "surfaceless EGL context, GL ES 3.2", "OpenXR session created (Oculus), eyes 1680x1760, swapchain 0x8C43 (sRGB)".
- No models: files/assets was empty. `adb shell run-as pkg sh -c "cp a/* b/"` - adb joins the args, so sh -c only got "cp".
  quest_vr.ps1 now copies the assets file by file (and picks the newest play log by name).
- Framerate (v0.8, VrApi): app runs at 72 Hz, FPS 21-55, GPU% 0.97-1.00, App GPU 20-43 ms (budget 13.9 ms).
  GPU-bound. The game itself drops to 20-40 fps (shares the GPU). Scene: 11-19 lamps, per-pixel loop over up to 40 lamps,
  procedural carpet/wall shaders, 1680x1760 per eye. Play-log "gpu -1.00": timer query result never read on GLES.
- v0.9 (versionCode 9, md5 31bc6f61f693d0a1341393652d1594aa):
  - GPU timer fixed for GLES (glGetQueryObjectuiv fallback).
  - Screen-light readback (small FBO + glReadPixels) moved before the eye clear: it used to switch FBO mid-eye,
    forcing the tiler to store and reload the whole eye image.
  - Depth/stencil invalidated after each eye (glInvalidateFramebuffer), so it is never written to memory.
  - FM573_VR_SWEEP=1 (quest_vr.ps1 -Sweep): after 20 s, 15 s per stage, logged as "SWEEP stage N":
    0 full, 1 lamps <=4, 2 no lamps, 3 70% eye image, 4 clear only. Compare VrApi App GPU / play-log PERF per stage.
- Next ideas depending on the sweep: lamp culling per mesh / fewer lamps on Quest, XR_FB_foveation (fixed foveated
  rendering), lower eye resolution, cheaper procedural shaders, PSX internal 1x on Quest, drop the window mirror.

### Quest VR - v0.9 sweep result and v0.10 (2026-11-23)
- Models load now (8 files in files/assets; hands list has 6). 182-188K tris with them.
- Sweep (play-log GPU ms for the eye scene, 72 Hz = 13.9 ms budget):
  full 11-14 lamps 10-30 ms (21-60 fps) | lamps <=4: 8-9 ms, solid 72 | no lamps: 6.5-7 ms | 70% eye: 5-10 ms | clear only: 0.06 ms.
  => fill-rate bound, and the per-pixel lamp loop is the big cost (~0.6-1.5 ms per lamp).
- "Freeze then black" = the sweep's own 70%-image and clear-only steps (plus a game load pause, frame counter stopped).
  The user then pressed the Meta button and the app was closed; on the way out: FORTIFY "pthread_mutex_lock called on a
  destroyed mutex" on the AudioTrack thread, signal 6. Shutdown-only (audio callback after SDL audio teardown) - to fix later.
- v0.10 (versionCode 10, md5 34d13390fd3e56f0d84b6241a3c9307d): per-chunk lamp culling. mesh_upload sorts every mesh's
  triangles into ~1 m cells (<=128 chunks) with a bounding sphere each; draw_mesh_a draws chunk by chunk with only the lamps
  that reach it (one-sided: 1.75 x reach, as the shader cuts; all-round: 7 x reach, <2%). Same look. PERF line gains
  "lpt" (average lamps per triangle). FM573_VR_LAMP_CULL=0 turns it off.
  quest_vr.ps1 -Sweep is now an A/B: culling OFF/ON every 15 s ("SWEEP stage 5/6"); -Sweep2 = the old 5-step sweep.

### Quest VR - v0.10 result and v0.11 (2026-11-24)
- v0.10: no crash. Lamp culling: lamps per triangle 10.9 -> 8.2 only; scene GPU ~13-20 ms either way (30-55 fps).
  Why: the den's 7 ceiling pots (reach 1.8 m, one-sided down, cut at 3.15 m) + the main lamp reach nearly every wall/floor
  pixel, so ~8 lamps stay per pixel. Culling still helps the small lamps (pads, buttons, screen zones); kept on.
- v0.11 (versionCode 11, md5 b103e99068732756d536a94cfeaefbe9): fixed foveated rendering in psx_openxr.c (Android only):
  XR_FB_swapchain_update_state + XR_FB_foveation + XR_FB_foveation_configuration, swapchains created with
  SCALED_BIN (GLES/QCOM binning), level profile PSX_XR_FOVEATION (0-3, default 3 high, dynamic off).
  Also PSX_XR_EYE_SCALE (0.5-1.5, default 1.0) for the eye image size. quest_vr.ps1 -Fov N -EyeScale X.
  Log lines: "OpenXR foveation on/off (extensions present/missing, level N)", "OpenXR foveation applied".
- If still short: bake the den's static lamps (7 pots + lamp; only the room-light slider scales them) into the room,
  or a cheaper static-lamp path; PSX internal 1x on Quest (-Lines 240); 0.85 eye scale.

### Quest VR - v0.11 result and v0.12 baked room light (2026-11-24)
- v0.11: foveation applied (level 3), eyes 1432x1496 at -EyeScale 0.85, -Lines 240: still choppy, scene GPU 6.5-28 ms.
  User agrees the lamps are the problem (has dealt with it in other projects).
- v0.12 (versionCode 12, md5 e1e1eef14758bbde51d2f2d33ecd4dca): baked room light (fm_vr.c bake_build / bake_bind).
  The room's fixed lamps (den: 7 ceiling pots; arcade: its 8 lamps) are evaluated once with the shader's own diffuse
  formula at every ~10 cm cell of the room box (cabinet frame, <=64 per axis) for surfaces facing +-x, +-y, +-z, into six
  RGBA16F 3D textures (units 1-6). Shader: l += ambient-cube(n in cabinet frame) * u_bake_k (= room-light slider).
  Those lamps are then left out of the per-pixel loop. Exact for axis-aligned surfaces at the cells; lights the gloves too;
  lost: the pots' specular. Main lamp, TV, screen zones, pads, buttons stay live. Rebuilt in room_build (room change).
  FM573_VR_BAKE=0/1 (default Quest on, PC off). Log: "[fm_vr] baked room light ready: N lamps into AxBxC cells".
  -Sweep now A/Bs the bake (stage 5 off / 6 on). Shaders verified with glslang as GLES 3.2.
- Next if needed: bake the main den lamp too (keep its specular as a cheap single-lamp term), cheaper procedural carpet/wall.

### Quest VR - v0.12 result and v0.13 boot (2026-11-24)
- Bake A/B (play log, after 20 s): bake OFF 37.9 fps / scene GPU 22.2 ms; bake ON 53.0 fps / 14.3 ms. Bake takes ~50 ms
  (53x30x53 cells of 10 cm, 7 pots; arcade 8 lamps). User could see the difference (better). Still short of 72.
- Slow start: the Activity set FM573_FAST_BOOT=0 (and FM573_BENCH=1 by default) from the benchmark work, so the 47 s boot
  + flash check ran in real time. Removed (v0.13, versionCode 13, md5 6dd14980e339c5a156504d7514bf7a3d; Java rebuilt with
  javac + d8 from work\tmp\android.jar / d8.jar).
- "RTC failed" every start: quest_vr.ps1 did `adb uninstall` first, which wipes files/user (the saved RTC, written every 5 s).
  Now `adb install -r`; -Fresh uninstalls on purpose. The script prints files/user before starting.

### Quest VR - v0.13 result and v0.14: lighting round 2 + hand tracking (2026-11-24)
- v0.13: fast boot and the kept RTC both confirmed working by the user.
- v0.14 (versionCode 14, md5 10316123e5195b68f6824df3b3e81fd3). NOT yet tested on the headset.
  Performance:
  - Draw order: cabinet, pads, pop-outs, cords, gloves first; the room LAST (was first), so the room's lit pixels behind
    the cabinet fail the depth test instead of being shaded and painted over. Blended things still come after the room.
  - Bake v2: ONE 3D texture (six volumes stacked along y, R11F_G11F_B10F, shader clamps half a cell inside each) and
    3 lookups without branches (v0.12: six RGBA16F textures, up to 6 lookups). The den's main lamp is baked too (diffuse;
    its glints are lost on the Quest). Live in the den now: TV glow, 2x2 screen zones, pads, buttons, marquee, plates.
  - quest_vr.ps1 -Sweep now A/Bs the CARPET pattern (stage 5 plain floor / 6 pattern): mode 4 runs two 3x3 scatter()
    loops per floor pixel and is the next suspect. If it shows, bake the carpet into a 2D texture once.
  Hand tracking (Android build only for now):
  - Runtime: XR_EXT_hand_tracking; psx_mod_openxr_hand_joints() (mod_plugins.h, PSXModOpenXRHandJoints: 26 joints per hand,
    raw LOCAL metres, located with the frame's hands; snapshot, safe in the scene callback). PSX_XR_HAND_TRACKING=0 = off.
    Log: "OpenXR hand tracking ready / not available / off".
  - Manifest: oculus.software.handtracking (not required), com.oculus.permission.HAND_TRACKING, frequency HIGH, V2.0.
  - fm_vr.c: a hand with no tracked controller but tracked joints gets its glove frame from the palm joint
    (palm_frame: palm * Rz(+90 right / -90 left)), so ANY glove option works bare-handed. New last hand option
    "Your hands (hand tracking)" (s_hand_real): draws the hand from its joints (balls, bones, palm slab; pale blue-white);
    with a controller it shows the red gloves. FM573_VR_REAL_HANDS=1 / quest_vr.ps1 -RealHands starts on it.
    Play log: "left/right hand: hand tracking ON (no controller)".
  - Limits: no buttons without controllers (pause menu, coin, test, recentre, world grab), no haptics; the cabinet's own
    Start/Select buttons and the plates are pressed by hand as before. Fast punches can outrun the headset's hand tracking.

### Quest VR - v0.14 result and v0.15 (2026-11-24)
- PERFORMANCE: v0.14 holds 72 fps. Play log after 20 s: avg 71.1 fps, scene GPU 8.95 ms (budget 13.9), 3 live lamps,
  1.4 lamps per triangle; game itself 72/60 fps. User: "way smoother". Carpet pattern A/B: no visible difference (user),
  so the carpet stays procedural. What did it: room drawn last + bake v2 (one texture, main lamp baked).
- HAND TRACKING: runtime ready ("OpenXR hand tracking ready", option 6 listed), but the gloves still showed: with the
  controllers down the Quest keeps reporting grip/aim poses made up from the hand, so glove_ok stayed true and the palm
  path (only used when no controller pose) never ran. v0.15 (versionCode 15, md5 6cea238c0aef8acf12a9084178626206):
  tracked joints win over the controller pose. Not yet tested.

### Quest VR - v0.15 result and v0.16 (2026-11-24)
- v0.15 (user): jointed hands WORK and look pretty good. Two problems:
  1. Hands turned into golden gloves now and then = glove-fit mode (hold X) and the pause menu, set off by the Quest
     turning hand gestures into controller buttons. v0.16: while any hand is joint-tracked, scene_draw scrubs buttons,
     triggers, squeezes and sticks from the frame's input and leaves fit mode.
  2. Performance bad DURING PLAY: attract = 3 live lamps, 72 fps, 7-8.5 ms; play = 9-12 live lamps (4 screen zones,
     4 marquee zones, 2 per lit pad, buttons), 5-7 lamps per triangle, scene GPU 18-23 ms, 31-40 fps.
- v0.16 (versionCode 16, md5 ef393f2ee096f378f29b4320bd954fa2), NOT yet tested. "Lite lamps" (lamps_lite(), default on
  Android, FM573_VR_LAMPS_LITE=0/1): screen zones 4 -> 1 lamp (average colour, reach x1.25, x1.6), marquee 4 -> 1
  (reach x1.5, x1.8), lit pad 2 -> 1; all-round lamps fade to zero between 3x and 4.5x reach in the shader (u_fade;
  PC: no fade) and are culled past 4.5x (was 7x). Chunks for lamp culling: an eighth of the mesh, 25 cm to 1 m
  (cabinet ~30 cm; was 1 m for everything).
- If still short in play: drop specular per lamp on the Quest (normalize + pow per lamp per pixel), vertex lighting for
  the dense models (gloves, hand models, pad shells), or dynamic eye resolution.

### Quest VR - v0.16 result and v0.17 (2026-11-24)
- v0.16 (user): still very bad. Log: live lamps now 2-4, lamps per triangle 0.1-1.8, and the scene's own GPU time is
  ~8.5 ms - yet XR ran at 25-60 fps. KEY: XR fps == game fps in every PERF line (58.4/58.4, 46.7/46.7, 27.7/27.7), and
  XR free-runs at 72 whenever the game presents nothing (loading pauses). The scene callback's CPU time (16-38 ms) is
  the whole XR loop: the scene thread is being held in step with the game's presents, it is not short of GPU for itself.
  So the lamps were only part of it; lamp work stays (it holds 72 in attract).
- Suspect 1 (fixed in v0.17): the game's present swaps the hidden Android window with vsync. Same thing as on the PC
  ("a blocking swap held up the XR thread"). Android now defaults to mirror vsync OFF (xr_mirror_keep_now;
  PSX_OPENXR_MIRROR_VSYNC=1 to get it back). No "desktop swap hitch" lines (>22 ms) were logged, so not proven.
- Suspect 2 (measured in v0.17): screen_light_update maps last frame's read-back PBO, which can wait for the GPU.
  PERF line gains "scr X ms" (average per frame in screen_light_update).
- Suspect 3: the emulator's GL renderer loading the GPU in fights (2x internal); test with -Lines 240 or the
  software renderer if 1 and 2 are not it.
- v0.17 (versionCode 17, md5 274253cf1e156921f0dcb36e00049b6a). quest_vr.ps1 -Sweep = FM573_VR_AB=15: the existing
  mirror-vsync A/B, old/fix every 15 s, tagged "ab old/fix" in each PERF line.

### Quest VR - v0.17 A/B result (2026-11-24)
- User: "could tell a big difference between the two modes". Play log (after 20 s, 15 s blocks, during fights):
  old (mirror vsync) 38.9 fps / fix (no vsync) 37.0 fps - no difference in the averages; game fps == XR fps in both.
  New: the scene callback's CPU time is now ~5.7 ms in BOTH modes (was 16-38 ms in v0.16), "scr" (screen-light read-back)
  0.00 ms in fights, so suspects 1 and 2 are not what holds the framerate. The scene's GPU timer reads 16-24 ms in
  fights for the same scene that takes ~8 ms in attract (4 lamps, 1.8 per triangle): the GPU is being shared with
  something heavier = the emulator's GL renderer at 2x internal resolution during fights (suspect 3).
- Next test, no new build: quest_vr.ps1 -Lines 240 (game picture at 1x). If that is it: default 1x on the Quest, or
  the CPU renderer feeding the GL presenter, or look at what the GL renderer does per fight frame on a tiled GPU.

### Quest VR - -Lines 240 result and v0.18 profiler (2026-11-24)
- -Lines 240 (game picture 1x): still very choppy (user). Log: 30-42 fps, scene GPU timer 14-22 ms with 3-5 lamps and
  1.0 lamps per triangle; scene CPU ~5.7 ms; xrWaitFrame now waits ~20 ms (the runtime is pacing us down); VrApi App GPU
  18-29 ms, GPU 98%. So NOT the game's internal resolution either (suspect 3 out, at least as a resolution matter).
- Note: "game fps" in the PERF line follows the XR rate (it read 72 in the good v0.14 run), so game == XR says nothing.
- What is known good: v0.14, controllers, attract: 72 fps, 8-9 ms. Never measured good: any fight; and since v0.15 the
  runs are with tracked hands. Unknown which part of the scene costs the extra 8-14 ms in play (hands close to the eyes?
  pads swung out, their LED boards? pop-outs? early-Z lost because the one shader has discard?).
- v0.18 (versionCode 18, md5 d835c349c2de34afa45b6030e36380e7): profiler, FM573_VR_SWEEP=3 / quest_vr.ps1 -Profile.
  From the start, 5 s per stage, cycling: 10 everything, 11 no hands, 12 no pads, 13 no cabinet body, 14 no picture /
  panel / marquee (draw_cabinet_live), 15 no room, 16 no lamps + no baked light, 17 no pop-outs, 18 70% eye image,
  19 clear only. PERF lines carry "sw N". Compare scene GPU ms per stage (and VrApi App= from logcat by time).

### Quest VR - v0.18 profiler result and v0.19 (2026-11-24)
- Profiler (3-4 cycles in play, tracked hands; scene GPU ms / XR fps / scene CPU ms):
  everything 17.8 / 35.6 / 5.8 | NO HANDS 11.4 / 59.3 / 1.5 | no pads 18.5 | no cabinet body 16.2 | no picture 18.0 |
  no room 19.0 | no lamps + no bake 16.0 | no pop-outs 20.4 | 70% eye image 15.4 | clear only 0.9 / 69.5.
  => THE JOINTED HANDS cost ~6.4 ms GPU and ~4.3 ms CPU: about 84 pieces (balls, bones, slab) x 2 eyes, each a draw with
  the full lamp shader + lamp culling + baked light, overlapping, close to the eyes. Room now ~free (drawn last).
  70% image only -2.4 ms: not simply pixel count. Gloves (one mesh, controllers) never showed this.
- v0.19 (versionCode 19, md5 5d98f4d01a2f2e2fd4c375fa11150602): the tracked hand has its own tiny shader (k_hvs/k_hfs,
  s_hprog): lit from the viewer only (0.25 + 0.75 |n.v|), no lamps, no bake, no discard; hand_piece() draws each piece
  with two matrix uniforms. Look: evenly lit pale hands, no longer picking up the pad / screen light. NOT yet tested.
- Still open: without hands 11.4 ms average in play = ~59 fps, short of 72. Next candidates from the profile: lamps + bake
  (-1.8), cabinet body (-1.6), eye image (-2.4 at 70%); split the main shader so opaque draws have no discard (early Z);
  merge the hand into one mesh per frame if its draws still cost CPU.

### Quest VR - v0.20: Meta's own hand mesh (2026-11-24)
- User: why jointed hands instead of a hand model? Quick & Crash's hands "work great". Read F:\Quickcrash (folder access
  granted this session): Godot, OpenXRFbHandTrackingMesh (Meta's mesh via XR_FB_hand_tracking_mesh) + XRHandModifier3D,
  skin material albedo (0.85, 0.66, 0.55); fallback = Godot XR demo Left/RightHandHumanoid.gltf (MIT, godot/hands/LICENSE.md).
  The jointed hands were my shortcut (fm_vr.c has no skinning) - and the profiler's biggest cost.
- v0.20 (versionCode 20, md5 7250ee6c25af7243569a4a3400c62128), NOT yet tested:
  - Runtime: XR_FB_hand_tracking_mesh enabled with hand tracking; xrGetHandMeshFB per hand after the trackers
    (sizes, then data) into s_hmesh[]; psx_mod_openxr_hand_mesh(hand, PSXModOpenXRHandMesh*) (mod_plugins.h);
    XrHandTrackingScaleFB chained into each joint locate -> PSXModOpenXRHandJoints.scale[2].
    Log: "OpenXR hand mesh left/right ready: N vertices, T triangles, 26 joints".
  - fm_vr.c: skinned shader k_skvs (26 joint mat4s, 4 weights) + k_hfs; meta_hand_upload (one VAO/VBO/EBO per hand),
    draw_meta_hand: skin_j = joint pose * scale * inverse(bind pose), a lost joint follows the palm; ONE draw per hand.
    Colour = Quick & Crash's skin colour, lit from the viewer (no lamps). Jointed hands stay as the fallback.
  - Ships nothing of Meta's: the mesh comes from the headset at run time.
- Not done: the Godot demo glTF hands as the fallback (mapping their humanoid bone rests to the OpenXR joints is its own
  job); PC (depends on what Link / Virtual Desktop expose).

## SESSION END 2026-11-24 01:40 - state for the next session (Quest standalone refinement)

v0.20 RESULT (user): "a big improvement. The hands looked good and felt OK." Log: Meta's hand mesh arrived for both hands
(1360 vertices, 2314 triangles, 26 joints each), uploaded and drawn skinned. Performance in play (after 20 s):
avg 61.8 fps, scene GPU 10.9 ms, scene CPU 1.6 ms, 32% of samples at 70+ fps. 14 punches, 6 hits in the log.
=> close to the 72 fps target but not there: about 11 ms of a 13.9 ms budget with frames still missed.

UNCOMMITTED on the PC (all Quest work since fork 4d1aac4f / game ebe3605): repo/port/fm_vr.c, port/android/*
(FightingManiaActivity.java, make_manifest.py, axml.py, android-arm64.cmake), docs/handoff.md, and in the fork
psxrecomp/runtime: src/psx_openxr.c, src/gpu_gl_renderer.c, src/main.cpp, src/psx_fiber.c?, include/psx_openxr.h,
include/mod_plugins.h, openxr_dependency.cmake, runtime.cmake, android_gl_stubs.c (check `git status` in both).
game/game.toml: the unexplained `[controller] multitap_analog = true` line is still NOT to be committed.
The user has not said "lock it in" for the Quest build yet: ask before committing.

Cloud build (if the container is fresh it is gone and must be rebuilt from the PC sources): ~/q source tree,
~/qb build (cmake -DPSX_OPENXR=ON -DPSX_RECOMP_UI=OFF, android-arm64.cmake toolchain), ~/ndk NDK 27.3 sysroot copy,
~/apk packaging (stage/, tools/axml.py + make_manifest.py, debug.keystore, classes.dex, java/), apksigner/d8/android.jar
in work\tmp, glslang at ~/glslang/build/StandAlone/glslang for checking GLSL ES.

NEXT (the user's choice): refine the Quest standalone. Open items, roughly in order:
1. Framerate to a steady 72 in fights: 61.8 fps avg now. Profiler (-Profile) again with Meta's hands to see what is left;
   candidates: lamps + baked light (~1.8 ms), cabinet body (~1.6 ms), eye image size (-2.4 ms at 70%), main shader's
   discard blocking early-Z (split opaque / cut-out), dynamic resolution, 90 Hz is out of reach for now.
2. Hands: menu / coin / test / recentre without controllers (a touch button on a plate, or Meta's palm-pinch menu gesture
   read properly as in Quick & Crash's bare_hands.gd); simultaneous hands + controllers (XR_META_simultaneous_hands_and_
   controllers, as Quick & Crash); hand colour/lighting (now viewer-lit, no pad glow); punch detection with bare hands
   (fast punches vs tracking); the Godot demo glTF hands (MIT) as a fallback; PC hand mesh.
3. Crash on exit (FORTIFY destroyed mutex on the AudioTrack thread, signal 6).
4. APK for players: release key, icon, the player's own game data onto the headset (setup on the Quest or from the PC),
   versionName scheme; t802.
5. Then commit ("lock it in") and later the parked launcher issues (t1102) and the release package.

Commands: work\quest\quest_vr.ps1 [-RealHands] [-Profile] [-Sweep] [-Lines 240] [-Fov 0-3] [-EyeScale 0.85] [-Fresh];
quest_logs.ps1 to pull logs only. Logs land in work\quest (console_quest.txt, play_quest.txt, logcat_*.txt).

## SESSION 2026-11-24 (2): Quest refinement, part 2

### 09:20: cloud build rebuilt; v0.21 built (not yet run)
- The cloud folders were gone. Rebuilt from work\tmp: q_src.tgz + q_game.tgz (the source tree as of 01:37) with the
  newer PC files laid over them (q_delta_s2.tgz 0fba54b5ed9fb6185bd768e2bb173d37: port/android, fm_board.c, fm_vr*,
  the fork's runtime files), ndk27_sysroot_aarch64.tgz + ndk27_cpufeatures.tgz into ~/ndk (it already holds
  lib/clang/18/lib/linux/libclang_rt.builtins-aarch64-android.a and aarch64/libunwind.a); ~/ndk/standalone/sysroot is a
  link to ~/ndk/sysroot, bin/ has sh wrappers `exec /usr/bin/clang-18 -resource-dir=~/ndk/lib/clang/18 "$@"` (and clang++),
  and /usr/lib/llvm-18/lib/clang/18/include is copied into ~/ndk/lib/clang/18/include. SDL release-3.4.10, zlib v1.3.1 and
  libwebp 4fa21912 cloned from GitHub into ~/deps; OpenXR SDK from work\tmp\openxr_sdk_src.tgz (~/deps/openxr).
  **FM_NDK_KIT must be in the environment** (CMake's try-compile does not see -DFM_NDK_KIT):
  `export FM_NDK_KIT=$HOME/ndk; cmake -S port -B ~/qb -G Ninja -DCMAKE_TOOLCHAIN_FILE=$HOME/q/port/android/android-arm64.cmake
  -DCMAKE_BUILD_TYPE=Release -DPSX_OPENXR=ON -DPSX_RECOMP_UI=OFF -DFETCHCONTENT_SOURCE_DIR_SDL3=~/deps/SDL
  -DFETCHCONTENT_SOURCE_DIR_PSX_ZLIB=~/deps/zlib -DFETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP=~/deps/libwebp
  -DFETCHCONTENT_SOURCE_DIR_PSX_OPENXR_SDK=~/deps/openxr; ninja -C ~/qb fm-runtime` (full build ~6 min on 2 cores).
- APK packaging (~/apk/build_apk.sh): make_manifest.py, classes.dex taken from v0.20's APK (the Java is unchanged),
  libmain.so, zip, apksigner v3 --min-sdk-version 32. NEW DEV KEY: the old cloud debug key was lost with the container, so
  v0.21 has a new one, now kept at work\quest\keys\fmvr-dev.keystore (212008229b819ceba513fe8599c36414; store/key password
  fmvrdev, alias fmvrdev). Android refuses to update over a different key: quest_vr.ps1 (ba027ca7c9186ef45d81f1a49dc98d8f)
  now spots INSTALL_FAILED_UPDATE_INCOMPATIBLE, saves files\user to work\quest\user_backup (binary-safe, cmd /c redirect),
  uninstalls, installs, and copies the RTC back. New switch -NoSim (PSX_XR_SIMULTANEOUS=0).
- glslang could not be built in the cloud this session (not allowed): the new hand shader is checked on the headset; if it
  fails the log says "[fm_vr] shader compile failed" and the hand falls back to the old viewer-lit shader.

v0.21 changes (sources written back to the PC, quest_src_s2a 49f5a6a315b8a1d669ab18dab6c19803; PC md5s:
fm_vr.c 9acbd80ed96d15637eb3c0f2330e918c, make_manifest.py 89de4ead4552eff7cca784092b82b55b, fork main.cpp
1d27f364827c366b252f035e0b57fc55, psx_openxr.c e545058c09e77f1381aef35e3215c913, mod_plugins.h 7b30cfb0d8ae6608250c69f88e6e19e8):
- CRASH ON EXIT (goal 3): the runtime leaves through std::exit() and never closed the audio device, so static destructors
  ran while the AAudio/AudioTrack thread was still in sdl_drc_callback. main.cpp (Android only): right after the device
  opens, an atexit handler stops the pull (s_drc_ready = 0) and closes the device (joins the audio thread). Registered after
  the statics exist, so it runs before their destructors.
- RUNTIME (psx_openxr.c, Android): XR_FB_hand_tracking_aim (aim state chained into each joint locate: status bits incl.
  MENU_PRESSED 0x100 = Meta's left palm-up pinch, index pinch strength); XR_EXT_hand_tracking_data_source with UNOBSTRUCTED
  only (a hand holding a controller is not reported as joints made up from the controller); XR_META_simultaneous_hands_
  and_controllers (checked in the system properties, resumed right after xrBeginSession; PSX_XR_SIMULTANEOUS=0 = off);
  joint velocities (palm linear velocity). PSXModOpenXRHandJoints gains aim_supported, aim_status[2], pinch_index[2],
  velocity_valid[2], palm_velocity_mps[2][3], simultaneous. Log: "OpenXR hand extensions: tracking . mesh . aim .
  data-source . simultaneous .", "OpenXR simultaneous hands and controllers: on/failed".
- BARE HANDS (fm_vr.c):
  - Controller input is now scrubbed PER HAND (only the joint-tracked hand's buttons/trigger/squeeze/stick); glove fit is
    only cancelled when both hands are bare. So with simultaneous tracking a controller in the other hand keeps working.
  - Meta's menu gesture (left palm toward you, pinch) = the Menu button: opens/closes the pause menu. Log "MENU gesture".
  - The pause menu is a touch panel for bare hands (menu_touch_update): index fingertip within 1.2 cm of the panel, lift
    2.5 cm to release; title bar = back (main page: resume), bottom bar = resume, a line's name = select/press, a value's
    left half = step down, right half = step up. Hints in the footer change when a hand is bare; "PRESS A" reads "TOUCH".
  - GAME page gains INSERT COIN, TEST BUTTON (close the menu, then a coin pulse / a 12-frame Test press) and RECENTRE.
  - Punches: the punch ball leads the tracked palm along its velocity by FM573_VR_HAND_LEAD s (default 0.020, above
    1.2 m/s, capped at 6 m/s), and if tracking drops mid-punch it coasts along the last velocity for up to
    FM573_VR_HAND_COAST s (default 0.080; the hand is not drawn while coasting). Log "tracking lost mid-punch, coasting".
  - Hand lighting: Meta's hand now has a lit shader (k_skfs): the room's baked light (same 3 lookups as the main shader)
    + the 4 live lamps that reach the palm most (diffuse) + a 0.30 viewer fill; skin colour 0.85/0.66/0.55 unscaled.
    FM573_VR_HAND_LIGHT=0 = the old viewer-lit hand. Log "[fm_vr] skinned hand shader ready (lit by the room and the lamps)".
- APK v0.21 (versionCode 21, "0.21-vr"), md5 d7131cfbf8c776c0bdd1e42b220465c7, 15.3 MB. Held back until the profiler run
  (goal 1) so the performance cuts go into the same build.

### 09:58: goal 4 (player APK) built; v0.21 handed over for the profiler + hands test
User's choices: players' game files go in through a PC script + USB (with SideQuest instructions in the README); the
release key's password lives in a file next to the key.
- FightingManiaActivity.java (3c8e05b74f7f75ac8be623519460d4ca): (a) our own files ship in the APK under assets/fm/
  (game/game.toml as committed at HEAD, without the uncommitted multitap_analog line; psxrecomp/bios/700B01.toml; the
  release meshes from work\assets_test) and are unpacked into private storage once per versionCode (files/.bundle_version);
  (b) IMPORT: on every start, each of setup's 8 files found in /sdcard/Android/data/<pkg>/files/import (made by the app via
  getExternalFilesDir) is checked by size + SHA-256 (fm_dump_ids.h pins; m48t58.bin by size only), copied in (.part +
  rename) and deleted from import/; a missing m48t58.bin becomes an all-zero one. import/STATUS.txt lists each file:
  imported / ok (imported earlier) / MISSING / WRONG FILE. Logcat tag FightingManiaVR ("import <name>: ...").
  NOT YET CHECKED ON THE HEADSET: that the app can read files adb pushed into its own Android/data folder (it made the folder
  itself this time, unlike 2026-11-23).
- Icon without aapt2: port/android/arsc.py writes a minimal resources.arsc (package 0x7f, type mipmap, entry ic_launcher ->
  res/mipmap/ic_launcher.png, default config; @mipmap/ic_launcher = 0x7f010000); axml.py gains T_REF and the icon attr;
  make_manifest.py sets application android:icon and takes --release (debuggable false). port/android/zipapk.py zips the
  APK with resources.arsc and PNGs stored and 4-byte aligned (required from targetSdk 30; there is no zipalign here).
  androguard reads both APKs back: versionCode 21, icon resolves, dev debuggable=true, release debuggable=false, v2+v3 signed.
  Icon: port/android/res/ic_launcher.png (256 px, original art: a red boxing glove and "VR"; no Konami or anime art).
- Keys (outside the repo): work\quest\keys\fmvr-dev.keystore (dev, password fmvrdev) and fmvr-release.keystore (PKCS12,
  RSA 4096, alias fmvr, 100 years) + release_password.txt (random). BACK BOTH RELEASE FILES UP: a lost release key means
  players must uninstall (losing settings and scores) to take an update.
- port/android/build_apk.sh [dev|release] (the cloud packaging script) and port/android/install/install_to_quest.ps1 + .bat
  (player install: finds adb in PATH / platform-tools next to it / the Android SDK / SideQuest; -Mame <MAME folder> runs
  FightingManiaVR-setup.exe, -Data <setup folder>, -ApkOnly; installs, starts the app once so it makes its import folder,
  pushes the files, starts it again and prints STATUS.txt; a different-key build is only replaced after a y/N question).
- README.md: new section "Playing on a Meta Quest (standalone)": install script, SideQuest steps (Install APK file from
  folder; start once; Manage files on the headset -> Android/data/com.corriedivitt.fightingmaniavr/files/import; start
  again; STATUS.txt), and playing with your hands. Status row 6-9 updated.
- md5s on the PC: quest_src_s2b 3d684e426c7996ce026f3fc2d509c0e6; axml.py 8d2008059b9e11abe1076a05153895d5, make_manifest.py
  a6bfbf074b3d92bbf949dce94ba69910, arsc.py 6062b61eeea6625e3be09d843c7ebcab, zipapk.py d996767fa2e7c916880efe70b51d19e6,
  build_apk.sh ac6eb65afda9324d6acdd60874d7361a, ic_launcher.png ec0c79477de5ba049be0dfd8251753ff, install_to_quest.ps1
  56dab903f68d1db9bdcb806a0d4a15c1, .bat cb2c239ccdd70492c916e5230621e532, README.md 0a98c18a82632181652376ef2fdd489b,
  release keystore fd9cbdfb47763b7357d8f66d16225d59.
- APKs (both v0.21, same libmain.so): work\quest\FightingManiaVR.apk (dev) bb98131bc785c8a23cccc1f3cae68e41, 24.3 MB (the
  bundled meshes add ~9 MB); work\quest\FightingManiaVR-release.apk 35e9dd135349d2524f46c53cbdac0b9c. v0.20 kept as
  work\quest\FightingManiaVR-v0.20.apk (7250ee6c25af7243569a4a3400c62128).
- Decided to profile v0.21 itself (it still has the profiler) so one headset session tests the profile, the hand
  features and the exit fix together.

### 10:15: v0.21 first run: black screen - quest_vr.ps1's RTC backup broke files\user (fixed)
- User: "neither test ran, I got a black screen". console: "cannot launch with selected mods: cannot create mods
  directory: File exists" / "start refused (mods)". The key-change backup in quest_vr.ps1 listed files\user with ls and
  copied every entry with cat; mods and scph1001 are FOLDERS the runtime makes, so they came back as 37/41-byte files.
  The RTC, settings and memory cards came through intact. The bundle unpack did run (files\assets, game.toml, 700B01.toml
  dated 10:10). v0.21 itself never got to the scene.
- quest_vr.ps1 e82ad59c86b4214502aa9b3893aae60d: backs up files only (find -maxdepth 1 -type f) and restores only the
  names it saved; every run now does `run-as <pkg> rm -f files/user/mods files/user/scph1001` (repairs this; rm -f leaves
  real folders alone). work\quest\user_backup still holds the two junk files; they are no longer restored.

### 10:22: v0.21 run 2 results; v0.22 dynamic resolution (built, not yet run)
v0.21 ran (user: "done"). Log: hand extensions all on ("tracking 1 mesh 1 aim 1 data-source 1 simultaneous 1"),
"simultaneous hands and controllers: on (0)", "skinned hand shader ready (lit by the room and the lamps)" (the new GLSL
compiled on the Adreno). Meta's left palm pinch opened and closed the menu; the touch menu worked (PLACE AND COMFORT, then
FLOOR ADJUST down 9 times, +0.36 -> +0.27 m: to ask whether that was meant). 56 PUNCH, 32 HIT, 0 NO HIT; 2 coasts.
12 of the punches read 12.00 m/s (the speed clamp): the ball jumps when tracking comes back after a gap; harmless so far,
watch for false punches. No FORTIFY/fatal signal in logcat (whether the app was quit with the Meta button: to ask).
User's saved settings: CABINET OFF, screen 0 - so the whole room is seen.
PROFILE (play log after 20 s, 5 s stages; scene GPU ms / XR fps):
  everything 10.4 / 61 | no hands 11.8 / 58 | no pads 9.9 / 66 | no cabinet body 11.6 / 56 (cabinet already off) |
  no picture/panel 8.5 / 70 | NO ROOM 3.4 / 72 | no lamps+bake 8.5 / 68 | no pop-outs 10.1 / 65 | 70% eye 7.5 / 71 | clear 0.3 / 72.
=> with the cabinet off the ROOM costs ~6.4 ms (it was ~free with the cabinet in front of it). Scene CPU rises from ~1.5 ms
to ~9 ms only in the GPU-heavy stages: the CPU waiting on the GPU, a symptom, not a separate cost.
v0.22 (versionCode 22, md5 1b99b4eba0934e4ac296591bfe40b17b) - DYNAMIC RESOLUTION:
- Runtime: psx_openxr_set_render_scale / psx_openxr_render_scale / psx_openxr_eye_extent; mod API
  psx_mod_openxr_render_scale(0.5..1). openxr_copy_scene draws the scene into the lower-left w*s x h*s of the swapchain
  image (viewport + scissor, so the clear and the tiler skip the rest; the depth buffer stays full size) and reports it;
  the projection views' imageRect carry that size to the compositor.
- fm_vr.c dynres_update (every frame, from the display intervals): a missed frame (> 1.45 x the period) shrinks 5%
  (at most every 0.25 s) down to FM573_VR_DYNRES_MIN (0.70); after s_calm_need s (3 s, doubled up to 24 s when a miss follows
  a grow within 1.5 s, eased back 1 s per good grow) it grows 2.5%. FM573_VR_DYNRES=0 = off. Default on Android, off on
  the PC. Off during profiler stages 3/18. Play log "DYNRES on (smallest 70%)", "DYNRES eye image N%"; PERF lines end "res 0.xx".
- Sources (quest_src_s2c ab5ead336887d325eb0ef9550b82e033): fm_vr.c 6ad19b7a5f81597ae5c79f171d3f7e74, make_manifest.py
  b752e1ca76f85589792c84f5862f7a74, psx_openxr.c 41b008ffc1125d5290f8287c7683aeef, gpu_gl_renderer.c
  9ea2fa0b79a3349e6a5ebb8ca1eb8aa6, psx_openxr.h e245e1b9caa7ddb363264fdcbf03ee55, mod_plugins.h c519d5ad5eb11fb19d5e5024cd8fa135.
- If dynamic resolution sits low a lot with the cabinet off: a lean shader of its own for the room (the one big shader's
  register use may limit the GPU for every pixel), or the room's procedural floor/walls baked into textures.

### 10:26: user on v0.21: hands "still feel pretty laggy... interacting with the menu is difficult; some haptics and sound
feedback would help". (The floor steps were meant; the run was ended with Enter, so the exit fix is still unconfirmed.)
v0.22 rebuilt (still versionCode 22, not yet run; md5 a80e412b1dbf3f5e7ce2a51b7f1e20ec; fm_vr.c 8d40a3a746ee918dd4bd8d00d2c5ed93):
menu touch feedback - a fingertip CURSOR on the panel for the nearest bare fingertip within 8 cm (3.2 cm wide far away,
1 cm on contact, white -> green, darker rim), HOVER: the line under the fingertip is selected and lit before the press,
with a quiet tick when it changes; a CLICK (0.85) on contact and a TICK (0.30) on lift. Bare hands cannot vibrate; the
buzz stays for a hand holding a controller. Laggy-feeling hands: expected to improve with steady 72 fps (dynamic res);
the hand joints are already located for the predicted display time.

### 10:47: v0.22 results; v0.23 (exit crash, round 2; hold to repeat) built, not yet run
User on v0.22: "the hands did feel better", did not notice the picture changing, "the menu did feel better"; asked for
hold-to-repeat on menu values; quit with the Meta button.
- DYNAMIC RESOLUTION WORKS: play log after 20 s: avg 71.2 fps, 89% of samples at 70+ (v0.20: 61.8, 32%), scene GPU 7.4 ms,
  eye image 70-95%, average 74%. The user did not notice the softer picture. 118 PUNCH, 98 HIT.
- EXIT CRASH STILL THERE: Meta button -> onPause, nativePause, surfaceDestroyed, onStop, onDestroy; then the AAudio stream
  s#1 went to STARTED again (thread 12171, 10:43:03.363) and that callback thread hit FORTIFY "pthread_mutex_lock called on
  a destroyed mutex" 66 ms later, while the OpenXR instance was being destroyed. The v0.21 atexit closed only the runtime's
  own stream; fm_sfx.c (cabinet sounds) opens a SECOND SDL audio stream on the same AAudio device, so the device and its
  callback thread stayed alive through exit(), when the libraries' static destructors run.
  v0.23: the atexit handler (main.cpp, Android) also quits SDL's audio subsystem (SDL_QuitSubSystem(SDL_INIT_AUDIO) until
  SDL_WasInit says 0, at most 8 times): every device closed, AAudio stream stopped, callback thread joined. It prints
  "psxrecomp: audio closed at exit" (logcat tag fm573-out) so the next log shows whether it ran.
- HOLD TO REPEAT (menu_touch_update): a finger kept on a value's left/right half steps again after 0.4 s, then every 0.15 s,
  every 0.07 s once held 1.5 s; each step ticks.
- v0.23 (versionCode 23) md5 f574adf85e01537bd282e4e7b1ab34ea. Sources quest_src_s2d dcc29c92a4318fdd86cf44ea5825fabf:
  fm_vr.c 356f0edc599beb969ae15dc4dcb1b323, make_manifest.py bcc58e6b54ac3e905fb26f704ae4d7a6, main.cpp 1e04d5e274223f5039d6fec20a709928.

### 11:08: v0.23 results; v0.24 (no double presses on the cabinet buttons) built, not yet run
User on v0.23: "That felt a lot smoother", quit with the Meta button: EXIT CRASH FIXED - logcat "psxrecomp: audio closed at
exit", then the process died normally, no FORTIFY. Goal 3 done.
User: the physical Start / Select L / Select R buttons double press: "my hand goes through them and then it double presses
when I lift up" (log: start lamp on/off pairs at 65.7-68.2 s). Cause (hits_update): a held button was dropped as soon as the
ball's centre went below the button (c[1] < BUTTON_Y), and pressed again on the way back up.
v0.24 (versionCode 24, md5 3a88004a5c0a640a280b5fdc9f46e9cc; fm_vr.c e0c002a0a7fa5fc36a80a6247e27e460, make_manifest.py
5419b4e01de1bcaa14d9e3782bf81748, quest_src_s2e 819f6ed6c2a80e2b6919c85bc43bebe8): a held button stays held while the
ball's lowest point is under 2 cm above the button top and the ball is within its radius + 2 cm sideways, however deep the
hand goes; and s_btn_armed[hand][button]: after a press a button only re-arms once that hand's ball has been 3 cm clear
above it or off to the side (radius + 3 cm), so lifting out cannot press it again.

### 13:09: v0.24 result; v0.25 fingertips press the cabinet buttons (built, not yet run)
User on v0.24: "the buttons are improved but they can't be pressed with fingers". Cause: a bare hand pressed with the mitt
ball (7 cm, centred 2 cm in front of the palm joint); a pointing finger reaches past it.
v0.25 (versionCode 25, md5 070b118bc45d3f019d100aa0457087b2; fm_vr.c 79a14002e0533747db49a6fb8a37e4df, make_manifest.py
ffe36d0087f09b0074e1c193888708be, quest_src_s2f b7bfe6ee1d749886f9c49936eeac52df): hits_update tests several probes per hand:
the mitt ball, plus on a bare tracked hand (not coasting) the five fingertips (joints 5/10/15/20/25) as balls of the joint's
own radius (0.6-2 cm, else 0.9 cm), pressing anywhere within 3.2 cm of a button's axis. Same rules as v0.24 over all probes:
held while any probe is within 2 cm above / radius + 2 cm sideways; re-armed only when every probe is 3 cm clear.
Option plates and sliders still use the mitt ball only.

### 13:25: LOCKED IN; polish before the player APK
User: "lock in all changes so far. let's go with the polish before finishing the player APK".
- Fork psxrecomp sys573 231ffe12 "Native Quest VR: GLES/OpenXR scene, hand tracking, dynamic resolution, exit fix".
- Game repo main 3e63002 "Native Quest VR build: Meta hands, bare-hand controls, 72 fps, player APK tooling" (submodule
  bumped). game/game.toml's multitap_analog line left out (still a local change). The user pushes, fork first.
- (Delete permission was granted for F:\FightingMania this session so git can remove its own .lock files.)

### 13:30: v0.26 polish: fingertips on every plate control; carpet baked into a texture (built, not yet run)
- hand_reach(hnd, glove, frame, x, y, z, ymin): the nearest of the mitt ball and (bare tracked hand, not coasting) the five
  fingertips (FINGERTIP_R 0.9 cm), returned as a mitt-ball distance so each control keeps its own press/release distances.
  Used by the hand panel arrows, the plate fold icons (probes from above the top only), the autoplay button, the picture
  and POP panels. Sliders: a bare hand's index fingertip can take and drag a knob (used when it is on the track).
- carpet_bake (Android default; FM573_VR_CARPET_TEX=0 = procedural): once, before eye 0's clear, the main shader's own
  pattern functions (cut from k_fs, h1 .. scatter) draw the carpet into a 2048 x 2048 RGBA8 mipmapped texture over the floor
  (uv = floor metres, -2.5..2.5 x -1.9..3.0; ~2.4 mm a texel), rgb = dyes, a = fibre tone; trilinear + 4x anisotropy.
  Mode 4 reads it on unit 2 (u_carpet, u_carpet_r; z = 0 means procedural). Light and blacklight stay live. The bake
  disables the dynamic-resolution scissor while it draws and restores the eye's target. Log: "[fm_vr] carpet baked into a
  2048 x 2048 texture in N ms", play log "CARPET baked into a texture". Memory ~22 MB.
- v0.26 (versionCode 26) md5 57295585dc01826ec35263e5c2253ff7; fm_vr.c f22d092bd13347c146d661c69c60417f, make_manifest.py
  473a23feb5d7be5012cf55438b5a4b3b (quest_src_s2g edb640914a3f48e97a440c016517903c).
- Next if the room is still costly: its own lean shader (the uber-shader's register use), the den furniture/walls.

### 14:20: v0.26 profile (pushed: fork 231ffe12, game 3e63002 - the user ran the PowerShell push lines)
Carpet baked on the headset in 50 ms ("carpet baked into a 2048 x 2048 texture in 50 ms"). Profile after 20 s (hands; the
user switched from cabinet off / wall screen to cabinet on / monitor during the run; dynamic resolution on, profiler stages
3/18 excepted): everything 71.5 fps / scene GPU 6.47 ms at image 0.83 | no hands 6.84 | no pads 5.71 | no cabinet body 6.28 |
no picture/panel 4.67 | NO ROOM 3.33 | no lamps+bake 4.53 | no pop-outs 5.19 | 70% eye 4.69 | clear 0.19.
=> room now ~3.1 ms at ~85% image (v0.21: 6.4 ms at full size, ~4.6 ms scaled to 85%): the carpet texture saved ~1.5 ms.
Remaining big parts: room 3.1, picture/panel 1.8, lamps+bake 1.9. Dynamic resolution average ~0.85.

### 14:28: v0.27 the room's own lean program (built, not yet run)
User: fingertips on the plates "work well", the carpet "looks fine"; go on with the room shader.
- k_fs gains #ifndef FM_ROOM guards: the room copy leaves out modes 1, 13, 14, 11, 12 (game picture, sprites, layers, CRT,
  screen-light zones), 3 (marquee dots), 5 (arcade walls), 6 (cut-out art, the only discard left) and the procedural carpet
  (it reads the baked texture only). The main program is unchanged: its preprocessed text is identical (whitespace aside) to
  v0.26's. Room copy 7.3 KB vs 11.1 KB; braces/parens balanced in both (checked with cpp -P; no glslang here).
- gl_setup builds s_rprog from "#version 330 core\n#define FM_ROOM 1\n" + k_fs body; samplers u_tex 0, u_bk 1, u_carpet 2.
  FM_LOC_LIST / fm_locs: the uniform-location globals saved as s_loc_main and s_loc_room.
- room_prog_begin (den + baked carpet only): load the room locations, use s_rprog, send the per-eye values again (linear,
  eye, front 0, blacklight glow, time, fade, bake_bind, profiler stage 16, carpet_bind), reset the lamp cache and send all
  lamps; room_prog_end restores the main locations and program and resets the cache. FM573_VR_ROOM_PROG=0 = off.
  Log "[fm_vr] room program ready / not available / off".
- v0.27 (versionCode 27) md5 517668de852f0f4d66c285369c86e5aa; fm_vr.c 2a2ec9294db6d3af8442011852509c5c, make_manifest.py
  542ce59e73feca9bc760ffa0e8f507b3 (quest_src_s2h 0050db90e42bbeab6df3d999faf4ddb6).

### 15:20: v0.27 result; v0.28 headset refresh rate option (built, not yet run)
v0.27 (user: "It looked good"): "[fm_vr] room program ready", carpet baked in 3 ms. Profile after 20 s: everything 70.9 fps /
7.20 ms at image 0.74, NO ROOM 6.18 ms => the room now ~1.0 ms (v0.26 3.1, v0.21 6.4). All samples: 71.8 fps, 98% at 70+,
image avg 0.80 (settings differed from v0.26's run, so the image sizes are not directly comparable).
User: "add an option to change the refresh rate of the headset so I can try 90 and 120hz".
v0.28 (versionCode 28, md5 f8ecf71725da53db7fb63e301f699e60):
- Runtime (Android): XR_FB_display_refresh_rate enabled when offered; after session creation the rates are listed and the
  current one read ("psxrecomp: OpenXR refresh rates: 72 80 90 120 Hz (now 72)"); a request is applied at the start of
  events() on the XR thread ("refresh rate N Hz asked (result)"); XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB
  updates it ("refresh rate A -> B Hz"). API psx_openxr_refresh_rates / _refresh_rate / _request_refresh_rate, mod API
  psx_mod_openxr_refresh_rates(out, max) / psx_mod_openxr_refresh_rate() / psx_mod_openxr_request_refresh_rate(hz).
- fm_vr.c: PICTURE > REFRESH RATE steps through the offered rates (sorted), shows "N HZ" (or HEADSET when unknown), saved as
  "refresh N" in vr_settings.txt and asked again at start; FM573_VR_HZ for one run; play log "REFRESH RATE ...", PERF lines
  end "hz N". Dynamic resolution relearns the display period when the rate changes. Note: at 90 Hz the frame budget is
  11.1 ms, at 120 Hz 8.3 ms; dynamic resolution still stops at 70%, so 120 may miss frames; the game itself stays 60 fps.
- quest_vr.ps1 (27b8f42845b3a27ed4bea3d1bba259ea): -Hz N.
- Sources (quest_src_s2i 6c9e0ca71793461e46ee6e9f78bd46f6): fm_vr.c e854d0713006408e1de3e4432c833233, make_manifest.py
  5d04b764f16c65a92759b43527ded0ec, psx_openxr.c df658338920e46980d8e84e918f46063, gpu_gl_renderer.c
  31c418639c8cf82a99acd49cbbdb4308, psx_openxr.h e5f97c530e192f0dc2dc3686bef7fa84, mod_plugins.h b171f8c73439ed4d340a8d05a0867150.

### 16:12: 90 Hz result; v0.29 (performance levels, lower dynres floor at 90/120, ROOM HEIGHT slider); Punch Mania 2 needs its CHD
v0.28 at 90 Hz (user: "it can't keep up"): rates offered 72 80 90 120; at 90 Hz 79.9 fps avg, only 48% of samples at 88+,
image pinned at the 70% floor, scene GPU just 6.3 ms of the 11.1 ms budget, scene CPU ~8 ms (waiting on the GPU), and the GAME
fell to 53.6 fps (60 at 72 Hz). 120 Hz: 113 fps avg, 42% at 118+, game 49 fps. => the whole GPU (game renderer + scene +
compositor) is the limit, not our scene alone. The runtime had never asked the Quest for higher clocks.
v0.29 (versionCode 29, md5 cb7ec244ce92c8a02a8d0a8a7f9f3571):
- Runtime: XR_EXT_performance_settings: CPU and GPU SUSTAINED_HIGH after session creation (PSX_XR_PERF=boost / default).
  Log "OpenXR performance level sustained high: CPU r, GPU r".
- Dynamic resolution's smallest size follows the rate (unless FM573_VR_DYNRES_MIN): 70% at 72/80 Hz, 60% at 90, 55% at 120.
- ROOM HEIGHT slider (user asked: "a slider to the right of the pad slider that sets the room height"; asked: floor level):
  a fifth plate on the right (plate 8, beyond PADS; PLATES 9, plate_side()/plate_slot() in fm_vr_model.h, plate_at/
  plates_layout/plate_centre_x/fm_model_plate use them; plates_folded saved < 512), slider 4 at SLIDER_X5, green knob,
  label "ROOM / HEIGHT". It sets the floor adjust over -0.60..+0.60 m; the room only moves when the knob is let go (the plates
  move with the room). Log "ROOM HEIGHT slider: floor +x.xx m". The menu's FLOOR ADJUST and the both-grips move stay.
- Sources (quest_src_s2j b02ddf7e7727df37ecdc41ca11831cc9): fm_vr.c 5f8a47681eeff21f617ab6b84c6554b0, fm_vr_model.c
  0ac2c097a0d811339822f2e563fd17ce, fm_vr_model.h 78b0377650950810118821c3bf11dc89, make_manifest.py
  94d926dd213e2100549087404f2b5460, psx_openxr.c 3530595c1d11ca73c02c9343595f62db.
PUNCH MANIA 2: the user added tools\gamefiles\pnchmn2.zip (gqa09ja.27m / .31m 2 MB flash pages, gqa09ja.u1 cartridge
EEPROM, gqa09ja.u6 id). MAME's pnchmn2 also needs the disc CHD a09jaa02 (marked BAD_DUMP), the set is MACHINE_NOT_WORKING
in MAME, and its machine adds a 64 MB PC card in slot 2 (pnchmn2 = pnchmn + pccard2_64mb). The game program comes from the
disc (as MAIN_EA.DAT did for Fighting Mania), so nothing can be done without the CHD. A second game is a project of its own:
dump check in MAME, program extraction, a second static recompilation (~380 shards), runtime573 card-2 support, test,
then a game switch (separate data + generated code; e.g. two builds or both in one runtime chosen at start).

### 16:22: v0.29 result; v0.30 (FLOOR ADJUST handle, cabinet body on the lean program); Punch Mania 2 disc read
v0.29 at 90 Hz (user: "felt a little better", thought cabinet off held 90 more): "OpenXR performance level sustained
high: CPU 0, GPU 0" (accepted). Split by the cabinet setting: CABINET OFF 88.1 fps avg, 84% of samples at 88+, game 59.9 |
CABINET ON 79.0 fps, 56%. Image ~0.62 either way. So the cabinet body in the big shader was the cost.
v0.30 (versionCode 30, md5 2f983c396ade0f37d1f322225f29e72d; fm_vr.c 3f3dcb9c6c9e215f5927378895744ff3, make_manifest.py
aae4491c53e044dd87c07eceaf86bfa4, quest_src_s2k a121e4807a48d4d4cff8168290a6c633):
- room_prog_begin(for_room): 0 = the cabinet body (mode 0) also draws with the lean FM_ROOM program (needs only s_rprog);
  1 = the room (den + baked carpet). SPEC_PAINT is sent to it.
- The ROOM HEIGHT slider is now "FLOOR / ADJUST" and a handle (user: "rename it floor adjust and make it adjust the floor
  height in real time just like when I use the grips"): take the knob, the floor follows the hand's height in XR space 1:1
  at once (s_floor_grab_y / s_floor_grab_adj, clamped +-1.5 m), the plates move with it so the knob stays under the hand; a
  tick every 2 cm; let go and it rests mid-track. Log "FLOOR ADJUST handle: floor +x.xx m".
PUNCH MANIA 2 (the user added tools\gamefiles\a09jaa02.chd, 103.6 MB, CHD v4): read in the cloud with libchdr (the fork's
vendored one; ~/chd/dump.c writes 2048-byte sectors): track 1 MODE1 57,694 frames + track 2 AUDIO 2,850 frames; ISO9660 with
CARD1.DAT 32 MB (lba 21), CARD2.DAT 64 MB (lba 16405), MAIN.DAT 16 MB (lba 49173), PSX.EXE 366,592 (the installer).
MAIN.DAT starts "GQA09\0 JAA" with the PS-X EXE at 0x24 (same layout as MAIN_EA.DAT): pc 0x80010008, text at 0x80010000,
0x130800 bytes; EXE (header + text) 1,249,280 bytes, SHA1 002407186f9b2395ad64178271f3d6587f2bdf75. Built in
"D:\sys573\hokuto2\" with the same Konami/PsyQ libs (ATAPI lib Jun 29 2000); has HOKUTO2 (NORMAL) and (NETWORK) modes.
Reuse: 700B01 BIOS + its recompiled code, runtime573 (flash banking already decodes device 2 = card slot 2), the fork,
setup's CHD reader, tools/gen_game_seeds.py (takes any EXE), the whole VR/Quest layer. New: card slot 2 (64 MB) in the
runtime, a second game.toml + seeds + recompile (~1.25 MB text), PM2's own addresses for fm_board.c's game hooks
(warning skip, free play byte, attract states: 24 FM-specific addresses today) and the pop-out sprite rules, setup pins
for PM2's files, and the switch (likely a second libmain-style library chosen at start on the Quest, a second exe on PC).
MAME lists pnchmn2 as NOT WORKING with a BAD_DUMP disc: why is the first thing to find out.

## SESSION END 2026-11-24 16:35 - state for the next session (Punch Mania 2)

v0.30 RESULT (user: "better but there were still a few frame drops"): 90 Hz CABINET ON 84.5 fps avg, 59% of samples at
88+ (v0.29: 79.0 / 56%); CABINET OFF 89.9 fps, 100% at 88+. At 72 Hz everything holds (v0.27: 98% at 70+). The FLOOR
ADJUST handle was used (8 log lines). Exit clean ("audio closed at exit").

This session (Quest refinement, all four goals): see the entries above from "SESSION 2026-11-24 (2)". In short:
- Steady 72 fps in fights: Meta's hand mesh, dynamic resolution (v0.22), carpet baked into a texture (v0.26), a lean shader
  program for the room (v0.27) and the cabinet body (v0.30), CPU/GPU sustained-high clocks (v0.29). Refresh-rate option
  72/80/90/120 (PICTURE > REFRESH RATE, quest_vr.ps1 -Hz). 90 Hz holds with the cabinet off; with it on ~84 fps.
- Bare hands: Meta's palm-pinch menu gesture, touch menu with cursor/hover/sounds/hold-to-repeat, coin/test/recentre on the
  GAME page, simultaneous hands + controllers, lit hands, punch lead/coast, fingertips on the cabinet buttons (no double
  presses) and on every plate control, FLOOR ADJUST handle on a fifth right plate.
- Exit crash fixed (all of SDL's audio closed in an atexit handler).
- Player APK built (release key, icon, bundled files, import folder with SHA-256 checks, install_to_quest, README with
  SideQuest steps) but NOT YET TRIED on the headset (needs a fresh install, which wipes the app's data).

COMMITS: locked in at 13:25 (fork sys573 231ffe12, game main 3e63002; pushed by the user). Everything since (v0.26-v0.30:
fm_vr.c, fm_vr_model.c/.h, make_manifest.py, psx_openxr.c refresh rate + performance levels, gpu_gl_renderer.c, psx_openxr.h,
mod_plugins.h) is on the PC UNCOMMITTED; commit only when the user says "lock it in". game/game.toml's multitap_analog line
must never be committed. Latest APK work\quest\FightingManiaVR.apk = v0.30 (2f983c396ade0f37d1f322225f29e72d).

Cloud build (gone with the container): rebuild as in "09:20: cloud build rebuilt" above (tarballs in work\tmp, PC files over
them, FM_NDK_KIT in the environment), APK with port/android/build_apk.sh [dev|release] (needs the bundle files staged:
work\tmp\bundle\game.toml from `git show HEAD:game/game.toml`, psxrecomp\bios\700B01.toml, work\assets_test\*; keys in
work\quest\keys). Note: device_commit_files often lands an APK late: always re-check the md5 and resend.

NEXT SESSION: PUNCH MANIA 2 (t1001). Known so far (16:22 entry above): a09jaa02.chd read; MAIN.DAT / CARD1.DAT 32 MB /
CARD2.DAT 64 MB / PSX.EXE; program GQA09 JAA at MAIN.DAT+0x24 (pc 0x80010008, text 0x130800); extracted to
work\pm2\GQA09_JAA_main.exe (d0663bfbdcc76f5d96846747f6be87e3, SHA1 of header+text 002407186f9b2395ad64178271f3d6587f2bdf75),
CHD reader work\pm2\chd_dump.c (bb0a6ad72cd2399697d90b84abaca905; libchdr from psxrecomp/third_party). tools\gamefiles\
pnchmn2.zip has the cartridge (gqa09ja.u1 EEPROM, .u6 id) and two 2 MB flash pages (.27m/.31m). MAME: pnchmn2 = pnchmn +
pccard2_64mb, NOT WORKING, disc BAD_DUMP. Plan:
 1. Why MAME calls it not working (MAME source/notes, the network mode, the dump) - and try it in the user's MAME 0.289.
 2. Card slot 2 (64 MB) in runtime573 / the fork's board hook; check the onboard + card page decode for device 2.
 3. Second game folder (game_pm2/: game.toml with id GQA09-JAA, entry 0x80010008, text 0x130800; seeds from
    tools/gen_game_seeds.py on the PM2 EXE), recompile, boot in a flat window on the PC (setup support for PM2's files).
 4. Find PM2's own addresses for fm_board.c's game hooks (warning skip, free play, attract states) and the sprite rules,
    or make those hooks per game; the pads, lamps, motors and marquee should be the same hardware.
 5. The switch between the two games (PC: second exe or launcher choice; Quest: second game library in the APK chosen at
    start, a GAME option in the pause menu that restarts into the other one).
Smaller open items: 90 Hz with the cabinet on (~84 fps; next lever: game picture 1x above 72 Hz, or more of the scene on the
lean program); the player APK test; launcher issues (t1102).

## SESSION 2026-11-24 (3): Punch Mania 2 (t1001)

### 16:50: why MAME says "not working" / "bad dump"; card slot 2; PM2 set up as a second game (built on the PC: NOT YET)
GOAL 1 - MAME's labels (source read: mamedev/mame tag mame0289, src/mame/konami/ksys573.cpp):
- NOT WORKING: `pnchmn2` has the same flags and comment as every Fighting Mania set, `MACHINE_IMPERFECT_SOUND |
  MACHINE_NOT_WORKING ... /* artwork/network */`. fghtmn carries it too and installs and plays in the user's 0.289, so it is
  a driver-wide caution (pad artwork, the network mode), not a fault found in this game.
- BAD_DUMP disc: 114 of the 173 discs in ksys573.cpp carry it, Fighting Mania's 918xxb02 included. a09jaa02.chd is CHD v4
  with the old track metadata (CHTR, "TRACK:1 TYPE:MODE1 SUBTYPE:RW_RAW FRAMES:57694" + audio 2850); MAME flags discs
  ripped that way (mametesters 04953). The user's CHD header SHA1 = MAME's b085fbe76d5ef87578744b45b874b5f79147e586.
- The user's pnchmn2.zip is the pre-0.260 set: gqa09ja.u1 CRC e1e4108f (MAME 0.200-0.230 list it), 0.260+ want 5923bba3.
  The two files differ ONLY in the X76F041 configuration registers at offset 28: 00 00 ac 00 -> ff ff 20 09 (found by
  trying it: the patched file has MAME's CRC and SHA1 97b09977...). .27m/.31m/.u6 match 0.289.
- Machine: pnchmn2 = pnchmn + `pccard2_64mb`, which is NOT one card: KONAMI_DUAL_PCCARD (bus/pccard/konami_dual.cpp,
  "Konami Dual PC Card Adapter (PWB0000085455)"), two 32 MB Fujitsu cards (slots 3 and 4) picked by bit 24 of the word
  offset = one flat 64 MB space in the slot-2 window (banks 0x20-0x2F). The install writes card 1, then cards 3 and 4.
- MAME test files made: tools\mame\roms\pnchmn2.zip (u1 in the 0.289 form, md5 af611291110fb51c7b89aac95e211dac; the
  original in tools\gamefiles is untouched) and roms\pnchmn2\a09jaa02.chd. Run: `.\mame.exe pnchmn2 -window -nothrottle`,
  F3 after the install. RESULT: not yet reported. When nvram\pnchmn2 exists, compare its chips with data573_pm2 (the
  authoritative check of card1/card2; chip names to be read from that folder).
- scan573.py on the PM2 EXE: 1758 functions, 448 hardware refs, the SAME device regions as Fighting Mania (no new board).

DISC FILES (corrected): work\pm2\chd_dump.c had a bug: it took any sector starting 00 FF for a raw one, which is wrong on
a cooked MODE1 disc and corrupted CARD1.DAT (MAIN.DAT and CARD2.DAT were not affected). Fixed (track type from the
metadata, full 12-byte sync; md5 26dfadaec94fd895e9668ea0739ae688). Right values:
  MAIN.DAT  16 MB md5 2db019bea3a25ddd7c690bcd29e49d5b (573 CRC at 0x20 = 8e86a4e7, matches the program)
  CARD1.DAT 32 MB md5 caedb549487b5f4d978d8830a0d69a80   CARD2.DAT 64 MB md5 3280f9621f50b0b11068e45bca038c15
  PSX.EXE 366,592 md5 98a6304742314b4f8b2e365398334fea (the installer). Both cards start "VAGp" + "\data573\punch2\".
The fork's ISO reader had the matching bug: ISOReader::ReadSector took cooked MODE1 CHD frames at offset 16. Fixed in
psxrecomp/runtime/src/iso_reader.cpp (MODE1 / MODE2_FORM1 offset 0, MODE1_RAW 16, MODE2 / FORM_MIX 8, MODE2_RAW 24;
md5 25b3edc273613a55d4f9429607ee11a4, the file has CRLF line ends). Fighting Mania's disc is MODE2_RAW: unchanged.

GOAL 2 - card slot 2: runtime573 sys573_config gains card2 / card2_size (up to 64 MB, device 2 pages 0-15; card detect
IN1 bit 27 was already wired). New test test_card2 (all 16 pages, both window ends, card 1 past 32 MB, device 3, size
refusal): "all runtime573 tests passed" (gcc, Linux). Nothing in the fork needed changing for the card.

GOAL 3 - second game (all written on the PC through the device shell; md5s below):
- game_pm2/: game.toml (id GQA09-JAA, entry 0x80010008, text 0x130800, out_stem pnchmn2, debug port 4371, title
  "Punch Mania 2 VR"; 2fd1ac02ab37931532cbda2759d94b7b), seeds.txt (2,400 seeds from tools/gen_game_seeds.py;
  8b58975e3bd2bbd4aab8d0633ea9373f), .gitignore (generated/), GQA09_JAA_main.exe (the user's, gitignored).
- data573_pm2/ (gitignored, added to .gitignore): main_flash.bin, card1.bin, card2.bin = the three disc files above;
  cart_eeprom.bin = gqa09ja.u1 in the 0.260+ form (1f45f32443417ce95ccf53114c702e31), cart_id.bin, h8_response.bin (same
  as Fighting Mania's), m48t58.bin all zeros (Fighting Mania sets a blank one up itself; PM2 not yet known).
- port/CMakeLists.txt: -DFM_GAME=fm|pm2 (default fm). pm2 = game_pm2/, data573_pm2/, PunchMania2VR.exe, port 4371,
  define FM_GAME_PM2. One build folder per game: build\port (fm, untouched cache) and build\port_pm2.
- port/fm_board.c: FM_GAME_PM2 -> loads card2.bin (64 MB), label "GQA09 JAA", board-data check with PM2's hashes, and
  FM_HAS_GAME_HOOKS 0: the warning skip and the free-play hold are OFF (they write to Fighting Mania's RAM addresses).
  New FM573_FAST_BOOT_FRAMES (fast-boot length; PM2's boot check covers 112 MB, length not measured). Log line
  "[fm573] board: GQA09 JAA, data in ... (cards 1 and 2)". Syntax-checked for both games with stub SDL headers.
- port/fm_dump_ids.h: PM2_ID_* (u1 new + old SHA-256, MAIN/CARD1/CARD2, CHD SHA1, EXE 1,249,280 bytes
  be9bb52397abf441b8abbe76183d50c4baf2a9d7ba2940b82da81acef52a362e).
- port/fm_setup.cpp: `--game pm2` (pnchmn2.zip, sys573.zip, a09jaa02.chd -> main_flash/card1/card2/cart/h8/BIOS +
  GQA09_JAA_main.exe); accepts the old u1 and writes the current form with a note. Built and run on Linux against the
  user's files: PM2 "Setup complete", output identical to data573_pm2; Fighting Mania setup still "Setup complete".
- New in F:\FightingMania: build_pm2.bat (recompile if game_pm2\generated is empty or "regen", configure build\port_pm2
  with -DPSX_OPENXR=ON -DFM_GAME=pm2, build; logs in work\pm2), play_pm2_flat.bat (console to logs\console_pm2.txt),
  setup_pm2_test.bat (setup --game pm2 into work\setup_test_pm2).
- md5: fm_board.c 2361f9abe50151dcdcbe7646038124b8, fm_setup.cpp b44c932e68475474aab3ba34bd05b1a1, fm_dump_ids.h
  319213272a3571dbc49039d1f4cf91e5, port/CMakeLists.txt 3a74370acc04421a3181607992c210fb, sys573.c
  30a5fa9036f66c5eb36a4558b4851541, sys573.h b6f4522740dce6ebee9ce3dedf1380d7, test_sys573.c
  136a89e928592132f3f2755de5e00244.
NOT YET DONE ON THE PC: build_fm.bat (Fighting Mania must still build and play: fm_board.c, sys573, setup changed),
build_pm2.bat (first recompile of PM2 with strict = true, first full build), play_pm2_flat.bat (first boot). Unknowns
for the first boot: whether the 2,400 seeds cover the program (strict recompile / dispatch misses), the cartridge check
with this EEPROM, the blank RTC, the card flash IDs, and anything the "network" mode touches.
All of this is UNCOMMITTED (with v0.26-v0.30). The fork now has one more changed file (iso_reader.cpp).

GOAL 4 - plan for the switch (to be agreed with the user; nothing built):
- PC: two programs, FightingManiaVR.exe and PunchMania2VR.exe, each with its own generated code and data folder (the
  recompiled code is static, so one process cannot hold both without name clashes: both programs load at 0x80010000).
  A GAME line in the VR pause menu (and the launcher) writes the choice to the settings file and restarts into the other
  exe; start scripts pick the saved game. Setup runs once per game (`--game pm2`), each into its own data folder.
- Quest: one APK with two game libraries (libmain.so = Fighting Mania, libmain_pm2.so = Punch Mania 2); the Java
  activity reads the saved choice before loading the library; the pause menu's GAME line saves it and restarts the
  activity. Import folder gets a pm2 sub-folder with its own SHA-256 list. APK grows by about one game library.
- Shared and unchanged: BIOS + its recompiled code, runtime573, the fork, the whole VR layer (cabinet, pads, hands,
  menu). Per game: fm_board.c's hooks (PM2 addresses to find: warning skip, free play, attract states), the pop-out
  sprite rules, marquee/cabinet art choice, RTC file (m48t58.bin per game in the user folder).

### 18:40: first PC builds; PM2 start refused by the marquee mod (fixed, not yet rebuilt); MAME install matches
- User ran the hand-off: build_fm.bat OK; build_pm2.bat OK (recompile strict: 247 shards, 4,250 dispatch entries;
  PunchMania2VR.exe linked). User agreed the switch plan (goal 4 as written above).
- play_pm2_flat.bat did not open a window: "cannot launch with selected mods: package does not target this game/image:
  fm.marquee" / "start refused (mods)". The preloaded mod's manifest only named GQ918-EAA. Fix: a second
  `[[target]] game_id = "GQA09-JAA"` in port/mods/preloaded/packages/fm.marquee/1.0.0/manifest.toml
  (md5 b474360337fb90b456c9eaf0b0ccc8e0). The mod catalog is staged at build time: build_pm2.bat again, then play.
- MAME 0.289 installed pnchmn2 (nvram\pnchmn2 written). Its chips, interleaved (Nl even / Nu odd; slot3 then slot4),
  are IDENTICAL to data573_pm2: main_flash 2db019be..., card1 caedb549..., card2 3280f962.... So setup's disc-file route
  is right for PM2 too. The cartridge EEPROM after MAME's run differs from ours in one byte: offset 30 (CR register)
  0xAC instead of 0x20, i.e. the installer/game rewrites the configuration register itself. MAME's m48t58 after the
  install starts "GQA09", 0x20, "JAA" (6,926 non-zero bytes); ours is blank: watch for an RTC complaint at first boot.
  Whether MAME reached the game after F3: not yet reported by the user.

### 18:55: PUNCH MANIA 2 BOOTS AND RUNS in a flat window on the PC (user: "it ran well")
console_pm2.txt: "[fm573] board: GQA09 JAA ... (cards 1 and 2)", "bios phase: end=game_entry frame=355", then 11,591 frames
(3 min 13 s) until the window was closed (exit_origin sdl_window_close). No flash write complaints, no fatal halt, no
interpreter fallbacks (midblock_count 0), and the blank RTC was accepted (no complaint logged). So the 2,400 seeds, the
cartridge EEPROM in the 0.260+ form, card slot 2 and the blank m48t58 all hold. Goals 1-3 of this session are done.
New: F:\FightingMania\play_pm2_vr.bat (PM2 in PC VR; FM573_ASSETS=repo\data573 for the models, settings and RTC in
data573_pm2; console logs\console_pm2_vr.txt): NOT YET RUN. In VR the FM-only hooks stay off; the pop-out sprite rules
are Fighting Mania's and may pick the wrong sprites or none in PM2 (POP plate: set GOOD / COMBO to 0 if so).
NEXT: (a) PM2 in PC VR; (b) the switch, as agreed (PC first: GAME line in the pause menu that saves the choice and
restarts into the other exe; then the Quest's second game library); (c) PM2's own addresses for warning skip / free
play / attract states and its sprite rules.

### 19:10: PM2 in PC VR works (user: "ran pretty well... played very nicely"); slow startup fixed (not yet rebuilt)
play_pm2_vr.bat, play log play_20261124_185647.txt (446 s, 26,073 frames, 120 Hz steady): cabinet, pads, hands, plates,
FLOOR ADJUST all worked with PM2. User: "the startup was slow and some of the 3d effects we built didn't work as you
predicted". Startup: the fast boot ended at frame 2,850 (Fighting Mania's length) but PM2's boot runs to about frame
8,300 (first Start lamp blink at f8300, 119.5 s into the log): 91 s of the boot at normal speed. Fix: fm_board.c
FM_FAST_BOOT_DEFAULT per game (pm2 8250, fm 2850; FM573_FAST_BOOT_FRAMES still overrides); md5
0c7f5e5d0186e416074de1bd99319c15. Needs build_pm2.bat. 3D effects: the pop-out GOOD / COMBO rules (set to 2 = move in this run) are
Fighting Mania's sprite rules; PM2 needs its own (census run: play_vr_census.bat equivalent for PM2 to be made).

### 19:35: the game switch, PC side (written, NOT YET BUILT OR RUN); user chose the switch before PM2's polish
- port/fm_vr.c (md5 ccb76279ae536d34b6498f925efcf92a): GAME page gains MI_SWITCH_GAME, "PLAY PUNCH MANIA 2" in the
  Fighting Mania build and "PLAY FIGHTING MANIA" in the PM2 build (FM_GAME_PM2). First press arms it ("SURE? PRESS
  AGAIN"; any other line or reopening the menu disarms), second press: writes "fm" / "pm2" into $FM573_SWITCH_FILE,
  creates "<file>.go", saves the settings, closes the menu and pushes SDL_QUIT (the runtime's own window-close path).
  Without FM573_SWITCH_FILE the line shows no value and only logs "GAME SWITCH: not available". Log "GAME SWITCH: next
  game ...", console "[fm_vr] game switch: ...". fm_vr.c could not be syntax-checked here (needs GL/SDL headers).
- port/fm_board.c (md5 c5923bb7009c2bb71ada9a535a1d5616): FM_RTC_USER_NAME: in $FM573_USER the PM2 build keeps its RTC
  as m48t58_pm2.bin, so both games can share one user folder. FM_FAST_BOOT_DEFAULT (see 19:10).
- F:\FightingMania\play_vr_games.bat (md5 2c7c4129376727352d3f09acb20afb08): loop: reads work\game_choice.txt
  (fm default; argument fm / pm2 sets it), starts that game's exe, and starts again while "<file>.go" exists. Fighting
  Mania runs exactly as play_vr.bat; PM2 runs with FM573_ASSETS and FM573_USER = repo\data573 (shared vr_settings.txt
  and models; scores in data573\m48t58_pm2.bin, saved because FM573_USER is set).
- To do on the PC: build_fm.bat, build_pm2.bat, play_vr_games.bat; switch both ways.
- Then: Quest (second game library libmain_pm2.so, the activity reads the choice file and restarts), release layout
  (launcher / start script per game, setup --game pm2), then PM2's hooks and sprite rules.

### 20:10: PC switch WORKS (user: "the switching worked, although going out of the room really breaks the illusion");
### options window no longer clips into things; the Quest side of the switch (v0.31, building in the cloud)
User: the switch works on the PC; leaving the room on a switch breaks the illusion: to work on AFTER the Quest test.
User asked: "the options window can clip into things. Please make it pop out in front of something if it was going to clip".
- MENU PLACEMENT (port/fm_vr.c): the fixed meshes' positions are now also kept on the CPU (fm_coll: cabinet, topper,
  room + den furniture + posters, walls, each plate; coll_add at upload). menu_open calls menu_clear_dist: the pyramid
  from the eye through the panel's edges (backing + 1 cm) at MENU_DIST (0.60 m, 8 cm below eye level), every triangle
  clipped to it (Sutherland-Hodgman, 5 planes incl. f > 2 cm), nearest point kept; plus boxes for the game picture (all
  screen modes), the floating tube's casing and the pads' sweep (x +-RECESS_HALF, SHELF_H..RECESS_TOP_H, 25 cm in front
  of the pad plane). Hands and gloves are left out. The panel goes to min(0.60, hit - MENU_GAP 0.045) and is scaled by
  d / 0.60 (s_menu_w; drawing and touch use it), so it keeps its apparent size. Below MENU_NEAR 0.30 m it stays at 0.30
  and is drawn without the depth test (s_menu_ontop). Log "MENU placed 0.44 m ahead (something at 0.49 m), N ms".
  Tested in a Linux harness on the real cabinet + den meshes (40k vertices, cabinet frame): facing the cabinet at the
  play spot: hit 0.485 -> panel 0.44 m (before: 0.60, inside the marquee); 1 m back: 0.60 (clear); facing the right wall
  from 0.4 m: 0.34 m; nose 15 cm from a wall: 0.30 m on top. Not yet tried in the headset.
- QUEST SWITCH (versionCode 31, "0.31-vr"):
  - Two libraries in one APK: lib/arm64-v8a/libmain.so (Fighting Mania, ~/qb) and libmain_pm2.so (Punch Mania 2,
    ~/qb_pm2/libmain.so renamed; build_apk.sh adds it when present, plus assets/fm/game_pm2/game.toml).
  - FightingManiaActivity.java (0511147fa6da471dac526fc348a07739): reads files/user/game_choice.txt; "pm2" starts PM2
    if libmain_pm2.so is in the APK and its files are in place, else Fighting Mania (logged). getLibraries() = main /
    main_pm2, --bios data(_pm2)/700b01.22g, --game game(_pm2)/game.toml, FM573_DATA data(_pm2), FM573_SWITCH_FILE =
    user/game_choice.txt. Import: PM2's nine files (setup --game pm2) in import/pm2/ with their own SHA-256 pins;
    STATUS.txt covers both games. logs/console_last.txt is renamed console_prev.txt at each start (a switch keeps the
    first game's console). switchGame() (called from native) starts RestartActivity with this process's pid.
  - RestartActivity.java (new, d8d80a73bc64fd7d49773d842bb22acd): no window (Theme.NoDisplay), own process ":restart",
    not in recents; waits until /proc/<pid> is gone (up to 4 s, then kills it), starts FightingManiaActivity with
    NEW_TASK | CLEAR_TASK, finishes and exits. (The ProcessPhoenix pattern: a new process is needed because both games'
    recompiled code is static code for the same addresses.)
  - make_manifest.py (c1557f5dc998cd50a4190b506eab23b8) declares it; axml.py (873cdb11cae65da288d125e712e11315) gains
    the process / excludeFromRecents / noHistory attribute ids.
  - fm_vr.c game_switch on Android: after writing the choice, calls the activity's switchGame through JNI
    (SDL_GetAndroidJNIEnv / SDL_GetAndroidActivity); if that fails it puts the choice back and does not quit; then
    SDL_QUIT as on the PC (the runtime's exit path: audio closed, RTC saved). fm_vr.c md5 fb29e131322c7f6121bb979143cf230e.
  - work\quest\quest_vr.ps1 (d2e229b44b805fc0b9556643982371c7; the v0.30 one kept as quest_vr_v030.ps1): also copies
    repo\data573_pm2 + game_pm2\GQA09_JAA_main.exe + 700b01.22g into files/data_pm2 and files/game_pm2 when they are
    there; -Game fm|pm2 writes the starting choice; the wait loop allows up to 8 s with no app process (a switch);
    pulls console_quest_prev.txt and play_quest_prev.txt too.
- CLOUD BUILD rebuilt this session: ~/q = q_src.tgz + q_game.tgz + work\tmp\q3\q_delta_s3.tgz (cc1eecceabfda095465dca6fb0ab4d92:
  every source file changed since q_src.tgz, RestartActivity.java, game_pm2/game.toml, game/game.toml from HEAD) +
  q_game_pm2.tgz (e97e5821495fa43ffd8a8519c02a9172, PM2's generated C). ~/ndk as before, deps cloned again. Configure
  as at 09:20 with -DFM_GAME=fm -> ~/qb and -DFM_GAME=pm2 -> ~/qb_pm2 (FETCHCONTENT_SOURCE_DIR_PSX_OPENXR_SDK =
  ~/deps/openxr/psx_openxr_sdk-src). Java: javac --release 11 (SDL 3.4.10's org/libsdl/app + both activities), d8
  --min-api 32 -> ~/apk/java/dex/classes.dex (106,416 bytes).
- BUILT: ~/qb/libmain.so 53,525,976 (Fighting Mania), ~/qb_pm2/libmain.so 42,040,200 (PM2), no errors, both export
  SDL_main; full builds about 10 min each on 2 cores. APK v0.31 (dev key, same as v0.30: installs over it and keeps
  files/user), 36,681,176 bytes, md5 1972ae9f10bfe5a065be1eb9ca9dd55f, in work\quest\FightingManiaVR.apk (checked on
  the PC). v0.30 kept as work\quest\FightingManiaVR-v0.30.apk (2f983c396ade0f37d1f322225f29e72d).
  NOT YET RUN on the headset.

### 20:55: Quest switch WORKS (user: "Switching worked"); v0.32: controllers, coin button, PM2 free play (built, not yet run)
User on v0.31: "The left quest menu button should open the options menu. The options menu should be navigable with the
controllers. There needs to be a way to insert coins without going into the menu, make the red button down where the coin
slot is an insert coin button. Also free play on [Punch Mania 2] isn't working."
- CONTROLLERS: play_quest.txt showed "left/right hand: hand tracking ON/off" flickering several times a second while
  the controllers were held, and a tracked hand's buttons, triggers and sticks are scrubbed (scene_draw), so the Menu
  button and the sticks never arrived. Fixes:
  - fm_vr.c controllers_vs_hands(): per hand, a controller used in the last CTL_HOLD_MS 3000 (any button, trigger or
    grip > 0.10, stick > 0.25; not while the hand's aim state shows a pinch, the system gesture or Meta's menu gesture,
    which the Quest turns into made-up presses) holds that hand: its joints are ignored (hj.active and s_hj.active set
    to 0), so no scrub, no palm-placed glove, no touch menu for it. Log "left controller in hand: hand tracking ignored
    for this hand" / "... left alone: hand tracking may take over".
  - psx_openxr.c (fork; md5 7bc171a26ae2d6561bbc01620029ca8f): XrHandTrackingDataSourceStateEXT chained into
    xrLocateHandJointsEXT when the data-source extension is on; a hand whose state is active with a source other than
    UNOBSTRUCTED is not reported as a tracked hand.
- COIN BUTTON (fm_vr.c): the coin-slot lamp is now a red push button (COIN_BTN_X -0.002, Y 0.581, on the coin door face
  z -(LOWER_DEPTH + 0.0105), 3.4 cm across, 1 cm proud, a dark ring), pressed along -z by the mitt ball or a fingertip
  (same probes as Start/Select), sinks 8 mm and lights while held, re-arms 3 cm clear. A press = s_coin_request++ (a
  6-frame coin pulse, as Y / the menu's INSERT COIN), click + buzz, log "COIN (coin button, left/right hand)". Only with
  the cabinet shown. Not in the pause menu's placement shapes (it is on the cabinet body, which is).
- PM2 FREE PLAY (fm_board.c, md5 1c65e6a6de6397ad7fd8c765da2d1684): PM2's byte is 0x80377EEB. Found by reading the EXE:
  the "FREE PLAY" string 0x800D4B04 is used only by 0x800705B8, in the credit-line routine 0x8007054C (lui 0x8037;
  lb 0x7EEB), which is Fighting Mania's 0x80066E40 instruction for instruction; the byte has the same four readers as
  0x801DAB02 in Fighting Mania (COIN OPTIONS copy 0x80056C90, coin/start logic 0x80060F18, credit lines 0x80070550 and
  0x80070898). FM_FREE_PLAY_ADDR per game; in PM2 the byte is held from frame 8,400 on (after the boot; its top state
  word is not known yet). The warning skip stays Fighting Mania only.
- fm_vr.c md5 5394017272af4b9d75980eedce255d5b; make_manifest.py versionCode 32 "0.32-vr" (63ded40bc08a35afe0ad7c9a751c72d8).
  APK v0.32 md5 e2ac99530dcf5f73bca661d8cc96ef71 (36,685,271 bytes) in work\quest\FightingManiaVR.apk; v0.31 kept as
  FightingManiaVR-v0.31.apk. The PC builds need build_fm.bat + build_pm2.bat for all of this (and the menu placement).
NEXT (user): leaving the room on a switch breaks the illusion; then PM2's warning skip and pop-out sprite rules.

### 21:05: v0.32 works (user: "those changes worked, lock them in"); LOCKED IN
Fork psxrecomp573 sys573 23684a11 "Quest: refresh rate + performance levels, held controllers win over hands, cooked CHD
reads" (v0.26-v0.32 runtime changes: mod_plugins.h, psx_openxr.h, gpu_gl_renderer.c, psx_openxr.c, iso_reader.cpp). Game
repo main: the commit carrying this entry (Punch Mania 2 as a second game, card slot 2, setup --game pm2, the game
switch on PC and Quest, menu placement, controllers vs hands, coin button, PM2 free play, Quest v0.26-v0.32; submodule
bumped). game/game.toml's multitap_analog line left out (still a local change). The user pushes, fork first.
GIT FROM THE DEVICE SHELL: the user's Windows git uses core.autocrlf=true, so the working tree has CRLF files while the
repo stores LF; the Linux git here does not see that setting. A plain `git add` from here stored iso_reader.cpp with CRLF
(every line changed); fixed by amending with an LF blob (git hash-object -w + update-index --cacheinfo). autocrlf=true
on the command line does not help once the index holds CRLF. Use a normalising add (tr -d '\r' | hash-object) for every
text file whose committed version is LF. `git status` from here shows ~2,500 files modified (line endings only): ignore
it; check `git diff --cached --stat` before committing. Delete permission is needed (git's lock files).

## SESSION 2026-12-20: native Valve Steam Frame build (SteamOS, Linux arm64)
Detail and evidence: docs\HYPOTHESES.md sections S4 (Frame build, flicker) and S5 (slowdown), F1-F27 (the ledger is the record
for this session; this entry is the summary).
- PIVOT (owner): a native Steam Frame version of Fighting Mania VR. No Arcade Kit import; F:\ArcadeKit, F:\Keyboardmania and
  F:\VibRibbonVR were only read.
- BUILD ROUTE: cross-build in WSL Ubuntu (aarch64 g++ 15.2, arm64 sysroot + SDL 3.4.10 in /root/frame_work), scripts in
  port\frame\ (untracked): build_vr.sh / check_vr.sh (~8 min), run_frame_vr.bat <mode> (ssh/scp to the headset; the owner types the
  password; the run is detached and the logs fetched after it), fetch_frame_vr_logs.bat. Logs in work\frame\logs\run_*.
  C:\Users\corri\.wslconfig limits WSL to memory=16GB (owner approved).
- FORK (Linux-only, `#if defined(__linux__) && !defined(__ANDROID__)`; Windows/Android preprocess identical apart from __LINE__):
  openxr_dependency.cmake option PSX_OPENXR_LINUX; psx_openxr.c GLX binding (XrGraphicsBindingOpenGLXlibKHR, GL 4.6 on Zink/Turnip),
  Valve Frame controller bindings, Touch-profile refusal non-fatal; gpu_gl_renderer.c fence helpers. On the Frame: SteamVR 2.19.7,
  72 Hz, eyes 1728x1728 with dynamic resolution (floor 0.70).
- FLICKER SOLVED: the eye released last was shown unfinished (blind test: drawing right first moved it to the left eye). glFinish
  fixed it but cost too much; glFlush after release failed. FIX: FM573_XR_FENCE, one fence after the last eye's draw, waited
  (50 ms timeout) before its release; ON by default on Linux (FM573_XR_FENCE=0 turns it off). Owner: "no flicker or anything
  uncomfortable". Smoke runs: 0 timeouts, clean exits.
- SLOWDOWN (owner: "game goes slow-motion" in heavy punching): the leather gloves (vr_hand_realistic.fmm) cost ~3 ms and are now
  skipped on Quest and Frame (port\fm_vr.c, `__ANDROID__||__linux__`; saved hand slots keep the PC's numbering). Ruled out: pad-lamp
  merge, mirror vsync, game stepped per XR frame. Remaining cost under heavy punching accepted for now; hunt stopped at the skeptic's
  stop condition. Side finding: the game runs ~74-90 fps for ~30 s after boot (catch-up after boot stalls; owner not yet asked
  whether it looks fast).
- PC: FightingManiaVR.exe 99045c8469c5a217657913ad2c1d1175 and PunchMania2VR.exe 92214f8f993706dd49a33eea9ca0ef58 rebuilt; owner
  smoke runs fine (PC flat, PC VR, Frame). The PM2 switch only works when started from play_vr_games.bat (it sets
  FM573_SWITCH_FILE): expected, not a fault.
- QUEST v0.33 (make_manifest.py bumped): built ON THE PC with the Android NDK 27.3.13750724 + build-tools 35.0.1 (no cloud kit),
  same dev key as v0.32, classes.dex reused from v0.32, staged in work\quest033. work\quest\FightingManiaVR.apk md5
  2c424cf27a905898aed6a227547e14ec (also -v0.33.apk; v0.32 kept, e2ac99530dcf5f73bca661d8cc96ef71). NOT YET RUN on the headset.

## SESSION END 2026-12-20 - state for the next session (launcher / builder)

RESULTS: native Steam Frame VR build of Fighting Mania works (flicker fixed by the fence, gloves skipped, slowdown accepted).
PC FM + PM2 exes and Quest v0.33 rebuilt from today's code.

COMMITS: NONE this session. Uncommitted: fork psxrecomp (openxr_dependency.cmake, gpu_gl_renderer.c, psx_openxr.c; all Linux-only),
game repo port\fm_vr.c (hand skip), port\android\make_manifest.py (0.33). Untracked: port\frame\ (Frame scripts) and
docs\HYPOTHESES.md (the coordinator ledger): decide at lock-in whether they go in. game/game.toml's multitap_analog line: never.

LATEST PROGRAMS: Frame work\frame\out\FightingManiaVR_vr 9e340a6a7f960fa674a5e701a1d10fac; PC as above; Quest APK v0.33
2c424cf27a905898aed6a227547e14ec (Windows-NDK route, unproven until run).

OWNER RUNS PENDING (the owner will do them later):
 a. PC PM2 switch: `& 'F:\FightingMania\play_vr_games.bat'`, pause > GAME > PLAY PUNCH MANIA 2 (twice). Does it switch?
 b. Quest v0.33: `powershell -ExecutionPolicy Bypass -File F:\FightingMania\work\quest\quest_vr.ps1` (USB). Picture + sound,
    pads, gloves gone, PM2 switch? Logs (work\quest\console_quest.txt, play_quest.txt, logcat) to a fresh investigator.

NEXT SESSION PLAN:
 1. Read docs\HYPOTHESES.md FIRST (open list item 1), then this block.
 2. Work on the LAUNCHER / BUILDER (repo\recomp-ui, t1102), the owner's choice. Start by asking the owner what is wrong or wanted
    in it, then send one investigator on its current state. Why first: the owner chose it; it is also where the new build routes
    (Frame cross-build, Quest on the PC's NDK) could be offered to players instead of hand-run scripts.
 3. Fit in the two owner runs above when the owner has them; then lock in this session's work if they pass.

### 2026-12-21: launcher pickers, Quest MAME-file install, MAME folder window (v0.34-v0.38)

- PC launcher and setup: the MAME and marquee pickers start in the launcher's own folder and use the Explorer folder dialog
  (port\fm_pick_folder.h, IFileOpenDialog; tinyfd elsewhere). Owner: works. Launcher tested in PCVR on both headsets.
- Quest prepared-files import (test 1) works. Android fm-setup (libfmsetup.so, JNI nativeSetup over fm_setup_core) gives files
  md5-identical to the PC setup (FM 1.27 s, PM2 2.77 s).
- v0.34 raw MAME import: the five MAME files dropped flat into files/import set up BOTH games at start (start blocked 4.3 s, no
  ANR); outputs match the PC. Owner: "it loaded fast and both games worked".
- v0.35-0.38 MAME folder window (MameFolderActivity, 2D panel 1024x640dp, process :files): Storage Access Framework folder pick
  (returns without the Meta button), persisted read grant, complete sets copied to cache/mame, set up, copies deleted. Opens by
  itself on first start when FM's files are missing (FM573_NO_FOLDER_PROMPT=1 in files/env.txt turns that off), and from the
  pause menu GAME > CHOOSE MAME FOLDER (press twice). v0.37: two buttons, Start Fighting Mania / Start Punch Mania 2 (write
  game_choice.txt). v0.38: the window gets its own taskAffinity, so it opens wide from the pause menu too (log: isTaskRoot=true).
  All confirmed by the owner on the headset.
- README: install steps per platform and the exact MAME files per game.

## SESSION END 2026-12-21 - state for the next session

RESULTS: Quest players can install from raw MAME files (import folder or any folder via the folder window); launcher pickers fixed.
COMMITS: this session's lock-in (fork first, then game repo with the submodule bump; game.toml multitap_analog left out);
includes the 2026-12-20 Frame work, the launcher sources, fm_setup_core, the Android folder window and docs\HYPOTHESES.md.
LATEST APKs: work\quest\FightingManiaVR-v0.38.apk (dev key) 9f71ea1102d2ff95acd223a333fc74d0;
FightingManiaVR-release-v0.38.apk (release key) 703e9c67ecbb4a4fbeac7d91b34278cc. Headset runs the v0.38 dev build.
ON THE HEADSET: files/aside_* folders hold old game folders from the tests; delete only with the owner's OK.
STILL UNTESTED: the release APK on a fresh install (needs the dev build uninstalled: wipes app data; back up and ask first);
PC PM2 switch via play_vr_games.bat.

NEXT SESSION PLAN:
 1. Read docs\HYPOTHESES.md FIRST, then this block.
 2. Release v0.38 fresh-install test (back up, uninstall dev, install release, MAME folder route end to end). Why first: it is the
    route a new player takes and the only part of the Quest install not yet run.
 3. Then the launcher/builder work the owner wants next (ask first).


### 2026-12-21/22: release fresh install (v0.39 VR defaults), PC VR runtime choice

- Release v0.38 fresh install on the Quest 3 (dev data backed up first: work\quest\backup_dev038_20261221_224345, md5-checked; owner OK'd the
  uninstall): the folder window and setup worked, but the game was black with sound. Cause: a fresh install has no files/env.txt (only ever
  pushed by quest_vr.ps1), so FM573_VR was unset and fm_vr.c:6116 never started OpenXR. Every APK so far needed that file.
- v0.39 (Java + manifest; libs = v0.38): FightingManiaActivity sets built-in defaults with Os.setenv before env.txt is read (FM573_RENDERER=opengl,
  PSX_INTERNAL_RESOLUTION=480, PSX_SUPERSAMPLE=1, PSX_HOST_SAMPLER=0, PSX_OPENXR_ENABLE=1, FM573_VR=1, PSX_XR_FOVEATION=3, PSX_XR_EYE_SCALE=1,
  FM573_VR_REAL_HANDS=0, PSX_XR_SIMULTANEOUS=1; "default K=V" log lines); env.txt still overrides each line. Owner, release v0.39 fresh install
  (test9): folder window, setup, both start buttons and the in-game switch all in VR. Dev FightingManiaVR-v0.39.apk 477e7b892076f005e3a0d7c322c1539c,
  release FightingManiaVR-release-v0.39.apk cbc4898d060637ccc8b0ac9d2d970533. The headset runs release v0.39.
- Tool note: the AudioStreamBuilder "2D activity" logcat line also appears in VR game processes; it is not evidence of a flat start.
- PC launcher: a full test folder was first staged from an old build (C:\FMtest6/7: launcher before the Explorer picker fix). Stage test folders
  from build\port. With the Steam Frame on SteamVR, the games started flat: Windows' active OpenXR runtime is Virtual Desktop, which fails at
  xrGetSystem (XR_ERROR_FORM_FACTOR_UNAVAILABLE, -35) with no VD headset, and the Windows build swallowed the error.
- Fork psx_openxr.c (_WIN32 only): prints "OpenXR <stage> failed (XrResult N)", "start-up stopped at: <stage>", and "runtime in use: <name>
  (version); XR_RUNTIME_JSON=...". Launcher: DISPLAY > "VR runtime" (System default, or any runtime from HKLM Khronos AvailableRuntimes) sets
  XR_RUNTIME_JSON for the game; logged in launcher.txt; saved as set.xr. Owner (C:\FMtest9): both games in VR on the Frame with SteamVR chosen.
  md5 FM 8ddf0af9aed52ce6fe39bcab504e4667, PM2 70e6f379a1acdc8abc59b15450764b74, launcher a959d13cae58175a15bf319e9e7d1141.
- Owner decisions: built-in VR defaults on Android; README Legal wording kept as is; VR runtime choice + Windows XR log line.
- Owner confirmed: release v0.39 "Start Punch Mania 2" from the folder window; PC PM2 from the launcher.

## SESSION END 2026-12-22 - state for the next session

RESULTS: a new Quest player can install the release APK and play both games in VR; PC players with a non-default OpenXR runtime can pick
SteamVR (or another) in the launcher; Windows logs why VR did not start.
COMMITS: this lock-in: fork (psx_openxr.c Windows XR log lines) first, then the game repo with the submodule bump (v0.39 Android defaults,
launcher VR runtime, docs); game.toml multitap_analog left out.
LATEST APKs: work\quest\FightingManiaVR-v0.39.apk (dev) 477e7b892076f005e3a0d7c322c1539c; FightingManiaVR-release-v0.39.apk (release)
cbc4898d060637ccc8b0ac9d2d970533. Headset runs release v0.39 (to go back to a dev build: uninstall first; dev data backup above).
PC test folder: C:\FMtest9 (current builds). Obsolete, owner may delete: C:\FMtest6_check, C:\FMtest7, C:\FMtest8.
STILL UNTESTED: from the full launcher test: settings kept across restart, Reset VR options, PC pause-menu switch loop. Steam Frame README steps.

NEXT SESSION PLAN:
 1. Read docs\HYPOTHESES.md FIRST, then this block.
 2. Ask the user if there is anything else they want to do first. If not then go to the next two steps.
 3. Finish the C:\FMtest9 launcher checks (VR runtime = SteamVR): settings kept after closing and reopening, Reset VR options, the pause-menu
    switch loop and quit back to the launcher. Why first: they close the launcher test so the next launcher changes start from a known state.
 4. Then ask the owner what to change next on the launcher/builder; after that, the Steam Frame README steps end to end.

### 2026-12-22 (afternoon): SteamVR black headset fixed, pop-out checked, v0.40 released
- SteamVR black headset (PC VR, Steam Frame via SteamVR): SteamVR's xrEndFrame sometimes fails with -2 and leaves another GL context
  current on our scene thread; after that every frame was empty. Fix: the scene thread rebinds its own context after each XR call
  (Windows, on by default; FM573_XR_CTX_RESTORE=0 = off). With it, 4 of 4 mid-play faults cost one frame each; without it 5 of 5 went
  black. Why SteamVR does it is unknown (not chased). Diagnostics behind switches: FM573_XR_DIAG, FM573_XR_CTX_FAULT, FM573_POP_DIAG.
- Pop-out: changing GOOD/COMBO mid-match works in fights (proven with FM573_POP_DIAG). The tutorial (Initiation) uses its own big coaching
  signs (LATE/EARLY/X), which the pop-out never covered: shipped as a known limitation (README). Pause-menu pop-out changes are now logged.
  Census lesson: a verdict about census shots must quote the picture it looked at (shots 098-115 were a fight, not the tutorial).
- PC pause-menu game switch FM -> PM2 from the launcher: works.
- v0.40: Quest native libs rebuilt on the PC (NDK 27.3, work\quest033\qb_fm/qb_pm2; unset RETCOMM_TOOLCHAIN_DIR and the retcomm PATH
  entry in that shell), staging work\quest040. Linux/Frame build (WSL build_vr.sh) compiles; binary work\frame\out\FightingManiaVR_vr
  92291cb218fb1a3f10237bb056e53eac (not run on the Frame; old one kept as .pre040).

## SESSION END 2026-12-22 15:45 - state for the next session
- Commits: fork 351a7712 on sys573 (context restore + switch-gated diagnostics); game repo on main (fm_vr.c menu pop-out logs, v0.40
  bump, README release/limitations, ledger, this handoff) with the submodule bumped. multitap_analog in game/game.toml left out (local).
- Pushed and released by the coordinator at the owner's request: GitHub release v0.40 (Windows zip with the Quest APK inside, separate
  Quest APK, SHA256SUMS). Staging work\release_v0.40.
- Headset: release v0.40 (0c5231de7a34a5d2511d9aec77e60431), smoke-tested (both games). Dev v0.40 ec5d8174ec4765e9500a30d779c68b03.
- Test folders: C:\FMtest13 = the shipped PC code (FM cd4fe369511a2d1b3af8d57d88ea6e48, PM2 7777951273d31036306385e95af46c73). Obsolete,
  the owner may delete: C:\FMtest6_check, C:\FMtest7..C:\FMtest12.
- Evidence: work\pc_tests\fmtest11_runA/runB, fmtest13_popdiag, fmtest13_s9check; work\quest\p1_popout_release039_20261222,
  smoke_release040_20261222; repo\logs\census_tutorial_flat (tutorial = shots before 094).
- NEXT SESSION: read docs\HYPOTHESES.md FIRST (SESSION END 2026-12-22 afternoon, open list). Then: (1) run the v0.40 Steam Frame binary
  and walk the Frame README steps end to end, because it's the only platform of this release not run; (2) finish the launcher checks
  (settings across restart, Reset VR options); (3) ask the owner what's next on the launcher/builder. Optional: tutorial coaching-sign
  pop-out (decode census shots ~050-093; watch the TIME digits at rank 1020).

### 2026-12-22 late: after the v0.40 lock-in
- Clean-up (owner-approved, Recycle Bin, ~10 GB): old Quest stagings quest033r-038, APKs before v0.39, Quest test logs test1-7, the
  dev038 data backup, old Frame builds, work\tmp, the Ghidra zip, MAME's iocheck.avi, repo freeze dumps. Details in HYPOTHESES.md.
- The game repo is now public (the fork already was). No secrets or game files in either history; the fork's history keeps upstream's
  recompiled PS1 BIOS files (removed upstream in October; not in HEAD).
- Uncommitted: these two notes (HYPOTHESES.md, handoff.md) and game/game.toml's multitap_analog (never committed). Commit the docs with
  the next lock-in.
- NEXT SESSION is unchanged: read docs\HYPOTHESES.md first, then run the v0.40 Steam Frame build and walk the Frame README steps (the only
  platform in v0.40 not run), then the launcher checks, then ask the owner what's next. Small README fix: add install_to_quest.ps1 to
  the release file table.

### 2026-12-31: lighter on low-end Quest headsets (S10, v0.41 test builds, uncommitted)
- Why: a player reports the game runs poorly on a Quest 2. No numbers from that headset yet; the owner was away, no headset attached.
- New: rooms PLAIN (one light) and VOID; pause-menu page GRAPHICS (PRESET STANDARD/LOW/LOWEST, RENDER SCALE, LOWEST SCALE, PAD DETAIL,
  LIGHTING, SPEED FIXES, GAME WINDOW, GAME RESOLUTION); SPEED_REPORT.txt in the Quest's import folder. Defaults look as before.
- SPEED FIXES = non-blocking screen-light readback, dynamic resolution that uses the real refresh rate, view culling, small meshes in one
  draw, audited idle skip (identical output in both games). Never use PSX_IDLE_SKIP=1: it changes Fighting Mania's timing.
- Per eye in the den: STANDARD 605 draws / 189k triangles, LOW 222 / 47k. No speed gain is measured on any headset yet.
- The published v0.40 Windows zip is a tar archive; a real zip with the same files is in work\release_v0.40_fixed (not uploaded).
- Builds, md5s, patches and open checks: HYPOTHESES.md S10. Patches: work\lowend\s10_game_repo.patch and s10_fork.patch.
- NEXT: read HYPOTHESES.md S10, then the owner checks listed there, before any more optimisation.
- 2026-12-31 later: owner's Quest 3 run on LOWEST: 72.0 fps, 0 late frames in two fights (v0.40 STANDARD on 22 Dec: 70.2 avg, 39 late in 22 s;
  different moments). Owner: a Quest 2 starts on LOWEST (once, the player's choice is kept). v0.42 installed on the Quest 3; release APK
  f060b4e20247da805a6d444bed2c36a1. Put SEND_LOGS.txt in the import folder to get the play logs out of a release build. Uncommitted.
- 2026-12-31 v0.43 (on the owner's Quest 3; release APK 2f6e733d434188c42febc4fd322f588d): GRAPHICS > EXTRA LIGHTS, five switches, all off in LOWEST; owner: gloves
  look fine. Light test: all off saves ~1 ms GPU a frame on the Quest 3 (5.19 -> 4.20, noisy). PC and Frame builds match. Before a release:
  black screenshots on PopnPC, run the Frame build, a real Quest 2. Uncommitted.

## SESSION END 2026-12-31 - state for the next session
- Locked in at v0.43: fork commit on sys573 (Quest only: FM573_XR_NOHOLD and a drawable-size log line), then the game repo on main with the
  submodule bumped. multitap_analog in game/game.toml left out (local). The entries of 2026-12-31 above that say "uncommitted" are in it.
- Results: S10 in HYPOTHESES.md. LOWEST holds 72 fps on the owner's Quest 3; the extra lights cost ~1 ms GPU a frame (noisy, one run).
- Builds: Quest release v0.43 2f6e733d434188c42febc4fd322f588d (installed), dev 3a038971b5371c0d4729fcee6c016f5a; PC C:\FMtest14 FM
  9668612074846fe9bf20934fbfe4e9a3, PM2 3d1f43be3e7439fd42ec5ba322e7df5e; Frame 42a4c2ee45699e9fdbd794a8c45e5f1d (never run).
- The low-detail pads (vr_pad_shell_low.fmm, vr_pad_led_low.fmm) are git-ignored: tools/make_vr_pads_low.py makes them from the full pads.
- Not released. The v0.40 Windows zip on GitHub is really a tar archive; a real zip and checksum are in work\release_v0.40_fixed, not uploaded.
- NEXT SESSION: read docs\HYPOTHESES.md FIRST (S10 and SESSION END 2026-12-31). Then (1) a SPEED_REPORT.txt from a real Quest 2, because every
  number so far is from a Quest 3; (2) why PopnPC's screenshots are black, because it is the low-end PC and may show a real fault; (3) run the
  Frame build; (4) PC VR quick look with C:\FMtest14; (5) release files as REAL zips, tested with Expand-Archive.

### 2026-12-31 after the lock-in: v0.43 released
- GitHub release v0.43 (Windows zip, Quest APK, SHA256SUMS) with the note "untested on Quest 2, feedback appreciated". Staging work\release_v0.43.
- PopnPC's black screenshots were a capture fault there, not the game. Next: wait for the Quest 2 player's SPEED_REPORT.txt.
- These notes, the ledger and the README status line were committed and pushed after the release.
