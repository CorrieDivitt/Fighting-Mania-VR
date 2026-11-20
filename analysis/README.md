# Static analysis of the main program

Input: `GQ918_EAA_main.exe`, the PS-X EXE extracted from `MAIN_EA.DAT` (not in this repo). SHA1 `2ac7ba69d1a5a31d63c41aa2a31edb1a583dc8a5`, load address `0x80010000`, entry `0x8002CCFC`.

| File | Contents |
| --- | --- |
| `scan573.py` | Scanner (Python 3 + capstone). Linear-sweep disassembly, function starts from JAL targets, per-function constant propagation so `lui`/offset accesses resolve to absolute addresses. Usage: `scan573.py <exe> <outdir>` |
| `hwsummary.txt` | Every System 573 hardware address the code reads or writes, with the functions that touch it |
| `hwrefs.tsv` | Same, one row per instruction (408 accesses to 573 hardware, 12 to PS1 I/O) |
| `hwconsts.tsv` | Hardware addresses built in a register (pointer passing) |
| `jal_targets.txt` | 2,075 JAL targets: a floor for the recompiler's function seed list. Functions reached only through pointer tables are missing |
| `FM_ApplyLabels.java` | Ghidra script that names about 100 functions and globals (boot, bank switching, file system, pads, motors, lamps, judging, sound). Run after auto-analysis |

The scanner does not see accesses through pointer tables, such as the motor ports at `0x8013C140` and the output port table at `0x80143574`; those are listed in `docs/handoff.md`.

## Ghidra setup

Ghidra 12.2 with JDK 25 and the ghidra_psx_ldr 2026.11.08 release. Import with the PSX executable loader, set main RAM to 4 MB in the loader options, let the PsyQ signature analyzer run (the libraries date from 1998), then run `FM_ApplyLabels.java` from Script Manager.
