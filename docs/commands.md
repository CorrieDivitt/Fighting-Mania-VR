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
