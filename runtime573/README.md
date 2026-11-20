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
| Security cartridge | `0x1F6A0000` | ADC0838 (the six pad positions), DS2401 serial number (1-wire, timed from guest microseconds), X76F041 password-protected EEPROM loaded from the user's `gq918eaa.u1` |

The pad model is MAME's: positions move between 50 (rest) and 150 (out) at 200 units/s in the commanded direction, and a press holds a pad at 50. The ADC reports `255 - position`.

## Build and test

```
cmake -S runtime573 -B build/runtime573
cmake --build build/runtime573
ctest --test-dir build/runtime573 -C Debug --output-on-failure
```

The unit tests drive each device with the same sequences the game's own routines use (flash ID read, ADC read, lamp and motor writes, RTC set, 1-wire serial read, EEPROM read with password) and need no game data.

## Testing against the game's own code

`fm_game_tests` loads the user's `GQ918_EAA_main.exe` into a small MIPS interpreter (`tools/mips_mini.c`, test-only) and calls the game's real routines with the 573 region routed to this library:

| Routine | Address | Expected |
| --- | --- | --- |
| `flash_read_id(0, 0)` | `0x801191CC` | 2 (Fujitsu 29F016A) |
| `adc0838_read_channel(2)` | `0x8002F218` | 205 at rest, 105 driven out |
| Cartridge read with the game's key | `0x80114CE0` | 0, region code "EA" copied out; nonzero with a blank EEPROM |
| DS2401 read | `0x80117F38` | 0, the 8-byte ID (sent last byte first) |

Configure with the three files from the user's dump to register it as a CTest test:

```
cmake -S runtime573 -B build/runtime573 -DFM_EXE=F:/FightingMania/work/GQ918_EAA_main.exe -DFM_CART_EEPROM=F:/FightingMania/work/cart/gq918eaa.u1 -DFM_CART_ID=F:/FightingMania/work/cart/gq918eaa.u6
```

The interpreter models SIO1's status register with DSR set: on the 573 the cartridge reports itself through that line, and without it the game's cartridge routine returns -12 (no cartridge).

## Licence notes

`src/adc0838.c`, `src/ds2401.c` and `src/x76f041.c` are ported from MAME (BSD-3-Clause, copyright smf); see `LICENSES/MAME-BSD-3-Clause.txt`.
