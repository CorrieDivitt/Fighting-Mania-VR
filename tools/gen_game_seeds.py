#!/usr/bin/env python3
"""Seed list for recompiling GQ918_EAA_main.exe (psxrecomp-game seeds.txt).

Sources, all derived from the EXE itself:
  - the entry point from the PS-X EXE header
  - every JAL target inside the text
  - code addresses the program builds with lui + addiu/ori, and code
    pointers stored as data words, when the target follows a function
    epilogue (`jr $ra` two words earlier) - the PsyQ layout of a function
    start reached only through a pointer
Writes one 0xADDRESS per line."""
import struct, sys

exe_path, out_path = sys.argv[1], sys.argv[2]
d = open(exe_path, "rb").read()
pc, gp, t_addr, t_size = struct.unpack("<4I", d[0x10:0x20])
text = d[0x800:0x800 + t_size]
w = struct.unpack("<%dI" % (len(text) // 4), text)
lo, hi = t_addr, t_addr + t_size

def after_epilogue(a):
    i = (a - lo) // 4
    return i >= 2 and w[i - 2] == 0x03E00008

seeds = {pc}
for i, x in enumerate(w):
    if x >> 26 == 3:
        t = ((lo + i * 4 + 4) & 0xF0000000) | ((x & 0x3FFFFFF) << 2)
        if lo <= t < hi:
            seeds.add(t)
lui = {}
for i, x in enumerate(w):
    op = x >> 26
    if op == 0x0F:
        lui[(x >> 16) & 31] = ((x & 0xFFFF) << 16, i)
    elif op in (0x09, 0x0D):
        rs = (x >> 21) & 31
        if rs in lui and i - lui[rs][1] <= 8:
            l = x & 0xFFFF
            v = (lui[rs][0] + ((l ^ 0x8000) - 0x8000)) & 0xFFFFFFFF if op == 0x09 else lui[rs][0] | l
            if lo <= v < hi and not v & 3 and after_epilogue(v):
                seeds.add(v)
    if lo <= x < hi and not x & 3 and after_epilogue(x):
        seeds.add(x)
with open(out_path, "w") as f:
    for a in sorted(seeds):
        f.write("0x%08X\n" % a)
print("entry %08X text %08X+%X seeds %d" % (pc, t_addr, t_size, len(seeds)))
