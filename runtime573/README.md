# runtime573

C99 library for the Konami System 573 hardware that Fighting Mania uses outside the PS1 chipset: everything in the Expansion 1 region `0x1F000000-0x1F7FFFFF`. A host runtime (the PSXRecomp fork, milestone R3) forwards those reads and writes to `sys573_read()` / `sys573_write()`. See `docs/runtime-plan.md` for the plan and milestones.

## What is modelled

| Device | Address | Notes |
| --- | --- | --- |
| Flash / PC card window | `0x1F000000-0x1F3FFFFF` | 4 MB pages selected by the control register. Onboard flash = `MAIN_xx.DAT` (pages 0-3), card slot 1 = `SOUND_xx.DAT`. AMD autoselect returns Fujitsu 0x04 / 0xAD. Program and erase are logged, not applied |
| Inputs IN0-IN3 | `0x1F400000-0x1F40000F` | Buttons, DIP switches, coin, service, card-detect, ADC data lines |
| Control register | `0x1F500000` | Bits 0-3 page, 4-5 device, 6 cartridge SDA direction |
| Watchdog | `0x1F5C0000` | Counted |
| Dot-matrix port | `0x1F600000` | Last byte and write count |
| M48T58 RTC / NVRAM | `0x1F620000-0x1F623FFF` | 8 KB on byte lanes 0 and 2; clock follows host UTC plus the offset the game sets |
| I/O board | `0x1F640010`, `0x1F640080-0x1F640098` | 7-segment word; output bytes decoded into lamps and per-pad motor direction |
| Security cartridge | `0x1F6A0000` | ADC0838 (the six pad positions). DS2401 and X76F041 are milestone R2 |

The pad model is MAME's: positions move between 50 (rest) and 150 (out) at 200 units/s in the commanded direction, and a press holds a pad at 50. The ADC reports `255 - position`.

## Build and test

```
cmake -S runtime573 -B build/runtime573
cmake --build build/runtime573
ctest --test-dir build/runtime573 -C Debug --output-on-failure
```

The tests drive each device with the same sequences the game's own routines use (flash ID read, ADC read, lamp and motor writes, RTC set) and need no game data.

## Licence notes

`src/adc0838.c` is ported from MAME (BSD-3-Clause, copyright smf); see `LICENSES/MAME-BSD-3-Clause.txt`.
