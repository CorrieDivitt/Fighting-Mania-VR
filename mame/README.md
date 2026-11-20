# MAME test bench

MAME 0.289 runs `fghtmn` to gameplay but stock MAME produces no sound. Two gaps in MAME's PlayStation SPU emulation cause it:

1. MAME never raises the SPU interrupt. The game's music engine is clocked by that interrupt (voice 7 reaching SPU address 0x1738; callback at 0x8006C450).
2. MAME never reports SPU DMA transfers as complete through the BIOS event that `SpuIsTransferCompleted` (0x8013A934) tests, so music never starts after a cutscene.

`debugscripts/sound_fix_test2.txt` patches the game in RAM at the program entry: the per-frame SPU kick calls the IRQ callback directly, and `SpuIsTransferCompleted` always returns 1. With both patches all sound plays. No game file is changed.

## Files

| Path | Contents |
| --- | --- |
| `fm_sound.bat` | Launches MAME with both sound patches. Set `MAME_DIR` if MAME is not in `F:\FightingMania\tools\mame` |
| `debugscripts/sound_trace*.txt` | The three diagnostic traces that found the two gaps |
| `debugscripts/sound_fix_test.txt` | Patch 1 only (intro and cutscene audio) |
| `debugscripts/sound_fix_trace.txt` | Patch 1 plus logging |
| `debugscripts/sound_fix_test2.txt` | Both patches |
| `debugscripts/spu_watch*.txt` | Earlier SPU and bank-register watch scripts |
| `logs/` | The logs those scripts produced |

## Which log came from which script

| Log | Script |
| --- | --- |
| `error_banktrace.log` | `spu_watch4.txt` (bank register writes) |
| `spu_log1-3.txt` | `spu_watch*.txt` (SPU registers and DMA) |
| `error_soundtrace1.log` | `sound_trace.txt` |
| `error_soundtrace2.log` | `sound_trace2.txt` |
| `error_soundtrace3.log` | `sound_trace3.txt` |
| `error_soundfix1.log` | `sound_fix_test.txt` |
| `error_soundfix2.log` | `sound_fix_trace.txt` |
