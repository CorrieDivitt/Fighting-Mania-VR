#!/usr/bin/env python3
"""Build the System 573 data files the runtime loads, from your own MAME set.

Inputs (all yours, never committed):
  --nvram  MAME nvram/fghtmn folder (onboard flash, PC card, M48T58 as the
           game left them after its install)
  --zip    MAME fghtmn.zip (security cartridge gq918eaa.u1 / .u6)
  --bios-zip MAME sys573.zip (the H8 answer table for the chosen BIOS)
  --bios   700b01 (default) or 700a01
Output (--out folder):
  main_flash.bin  16 MiB onboard flash, 4 pages of 4 MiB
  card1.bin       32 MiB PC card in slot 1, 8 pages of 4 MiB
  cart_eeprom.bin 548 bytes X76F041 image
  cart_id.bin     8 bytes DS2401 serial
  m48t58.bin      8 KiB RTC/NVRAM
  h8_response.bin 64 bytes: MAME's stand-in for the undumped H8 (18E)
                  firmware, h8b01.bin for 700B01, h8a01.bin for 700A01

Chip pairs. Each 4 MiB page is two 2 MiB chips on one 16-bit bus: the first
chip of a pair holds the even bytes, the second the odd bytes. Page 0 of the
onboard flash (31m even, 27m odd) is verified below: it must hold the PS-X EXE
at 0x24 with a matching System 573 CRC. The order of the other onboard pages
(31l/27l, 31j/27j, 31h/27h) and of the card pairs (Nl even, Nu odd) follows
MAME's chip naming and is checked against the running game later.
"""
import argparse, os, struct, sys, zipfile

ONBOARD = [("29f016a.31m", "29f016a.27m"), ("29f016a.31l", "29f016a.27l"),
           ("29f016a.31j", "29f016a.27j"), ("29f016a.31h", "29f016a.27h")]
CARD = [("pccard1_32mb_%dl" % n, "pccard1_32mb_%du" % n) for n in range(1, 9)]
CHIP = 2 * 1024 * 1024


def interleave(even, odd):
    out = bytearray(len(even) * 2)
    out[0::2] = even
    out[1::2] = odd
    return bytes(out)


def build(nvram, pairs):
    data = bytearray()
    for e, o in pairs:
        a = open(os.path.join(nvram, e), "rb").read()
        b = open(os.path.join(nvram, o), "rb").read()
        if len(a) != CHIP or len(b) != CHIP:
            sys.exit("%s/%s: expected %d bytes each" % (e, o, CHIP))
        data += interleave(a, b)
    return bytes(data)


def crc573(exe, length):
    crc, off = 0xFFFFFFFF, 0
    while off < length:
        crc ^= exe[off]
        for _ in range(8):
            crc = (crc >> 1) ^ (0xEDB88320 if crc & 1 else 0)
        off = off << 1 if off else 1
    return ~crc & 0xFFFFFFFF


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--nvram", required=True)
    ap.add_argument("--zip", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--set", default="gq918eaa", help="cartridge file stem")
    ap.add_argument("--bios-zip", required=True)
    ap.add_argument("--bios", default="700b01", choices=["700b01", "700a01"])
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    flash = build(a.nvram, ONBOARD)
    exe = flash[0x24:]
    if exe[:8] != b"PS-X EXE":
        sys.exit("onboard flash page 0 has no PS-X EXE at 0x24: wrong chip order?")
    pc, gp, t_addr, t_size = struct.unpack("<4I", exe[0x10:0x20])
    stored = struct.unpack("<I", flash[0x20:0x24])[0]
    calc = crc573(exe, t_size)
    if stored != calc:
        sys.exit("flash CRC mismatch: stored %08X, calculated %08X" % (stored, calc))
    print("main_flash.bin: pc %08X t_addr %08X size %X crc %08X OK" % (pc, t_addr, t_size, calc))
    open(os.path.join(a.out, "main_flash.bin"), "wb").write(flash)

    card = build(a.nvram, CARD)
    print("card1.bin: %d bytes, %d non-erased" % (len(card), sum(1 for x in card[:0x100000] if x != 0xFF)))
    open(os.path.join(a.out, "card1.bin"), "wb").write(card)

    rtc = open(os.path.join(a.nvram, "m48t58"), "rb").read()
    if len(rtc) != 8192:
        sys.exit("m48t58: expected 8192 bytes, got %d" % len(rtc))
    open(os.path.join(a.out, "m48t58.bin"), "wb").write(rtc)

    z = zipfile.ZipFile(a.zip)
    eeprom = z.read(a.set + ".u1")
    ident = z.read(a.set + ".u6")
    if len(eeprom) != 548 or len(ident) != 8:
        sys.exit("cartridge files have the wrong size")
    open(os.path.join(a.out, "cart_eeprom.bin"), "wb").write(eeprom)
    open(os.path.join(a.out, "cart_id.bin"), "wb").write(ident)
    print("cartridge: %s.u1 / .u6 OK" % a.set)

    h8_name = {"700b01": "h8b01.bin", "700a01": "h8a01.bin"}[a.bios]
    h8 = zipfile.ZipFile(a.bios_zip).read(h8_name)
    if len(h8) != 64:
        sys.exit("%s: expected 64 bytes" % h8_name)
    open(os.path.join(a.out, "h8_response.bin"), "wb").write(h8)
    print("h8_response.bin: %s OK" % h8_name)


if __name__ == "__main__":
    main()
