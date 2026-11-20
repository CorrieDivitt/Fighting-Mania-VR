#!/usr/bin/env python3
"""Scan a PS-X EXE for System 573 hardware accesses.

Linear-sweep disassembly with capstone, function starts from JAL targets,
and per-function constant propagation of lui/addiu/ori/addu so that
loads/stores through base registers resolve to absolute addresses.

Usage: scan573.py <exe> <outdir>
Writes: funcs.txt, hwrefs.tsv, hwsummary.txt, disasm.txt
"""
import struct, sys, os, collections
from capstone import Cs, CS_ARCH_MIPS, CS_MODE_MIPS32, CS_MODE_LITTLE_ENDIAN
from capstone import mips

exe, outdir = sys.argv[1], sys.argv[2]
os.makedirs(outdir, exist_ok=True)
raw = open(exe, 'rb').read()
assert raw[:8] == b'PS-X EXE', 'not a PS-X EXE'
pc0, gp0, t_addr, t_size = struct.unpack_from('<IIII', raw, 0x10)
text = raw[0x800:0x800 + t_size]
BASE = t_addr
END = BASE + len(text)
print(f'entry {pc0:08x} gp {gp0:08x} load {t_addr:08x} size {t_size:#x}')

md = Cs(CS_ARCH_MIPS, CS_MODE_MIPS32 + CS_MODE_LITTLE_ENDIAN)
md.detail = True
md.skipdata = True

insns = {}
for i in md.disasm(text, BASE):
    insns[i.address] = i

# ---- function starts: JAL targets + entry
starts = {pc0}
for a, i in insns.items():
    if i.mnemonic == 'jal':
        t = i.operands[0].imm
        if BASE <= t < END:
            starts.add(t)
starts = sorted(starts)

def phys(v):
    return v & 0x1fffffff

def region(p):
    if 0x1f000000 <= p < 0x1f400000: return 'flash/pccard window'
    if 0x1f400000 <= p < 0x1f480000: return '056879 I/O (IN0-IN3/OUT0)'
    if 0x1f480000 <= p < 0x1f4c0000: return 'ATA cs0'
    if 0x1f4c0000 <= p < 0x1f500000: return 'ATA cs1'
    if 0x1f500000 <= p < 0x1f560000: return 'control/bank register'
    if 0x1f560000 <= p < 0x1f5c0000: return 'ATAPI reset'
    if 0x1f5c0000 <= p < 0x1f600000: return 'watchdog'
    if 0x1f600000 <= p < 0x1f620000: return 'LAMPS (OUT2 port)'
    if 0x1f620000 <= p < 0x1f640000: return 'M48T58 RTC/NVRAM'
    if 0x1f640000 <= p < 0x1f680000: return 'I/O board GX700-PWB(F)'
    if 0x1f680000 <= p < 0x1f6a0000: return 'JVS'
    if 0x1f6a0000 <= p < 0x1f6c0000: return 'security cartridge lines'
    if 0x1f800000 <= p < 0x1f801000: return 'PS1 scratchpad'
    if 0x1f801000 <= p < 0x1f803000: return 'PS1 I/O'
    return None

LOADS = {'lb','lbu','lh','lhu','lw','lwl','lwr','lwc2'}
STORES = {'sb','sh','sw','swl','swr','swc2'}
func_of = {}
refs = []        # (func, addr, kind, mnem, phys, value_desc, text)
consts = []      # registers materialised to hw addresses (pointer passing)
rn = lambda r: md.reg_name(r)

for fi, fs in enumerate(starts):
    fe = starts[fi + 1] if fi + 1 < len(starts) else END
    regs = {'zero': 0}
    a = fs
    clear_next = 0
    while a < fe:
        if clear_next == 1:
            clear_next = 2
        elif clear_next == 2:
            for k in ['v0','v1','a0','a1','a2','a3','t0','t1','t2','t3','t4','t5','t6','t7','t8','t9','at']:
                regs.pop(k, None)
            clear_next = 0
        i = insns.get(a)
        a += 4
        if i is None or i.id == 0:
            regs = {'zero': 0}; continue
        func_of[i.address] = fs
        m = i.mnemonic; ops = i.operands
        def val(op):
            if op.type == mips.MIPS_OP_REG: return regs.get(rn(op.reg))
            if op.type == mips.MIPS_OP_IMM: return op.imm & 0xffffffff
            return None
        dst = rn(ops[0].reg) if ops and ops[0].type == mips.MIPS_OP_REG else None
        nv = None
        if m == 'lui':
            nv = (ops[1].imm << 16) & 0xffffffff
        elif m in ('addiu', 'addi') and len(ops) == 3:
            b = val(ops[1]); nv = None if b is None else (b + ops[2].imm) & 0xffffffff
        elif m == 'ori' and len(ops) == 3:
            b = val(ops[1]); nv = None if b is None else (b | (ops[2].imm & 0xffff))
        elif m in ('addu', 'or', 'move') :
            vs = [val(o) for o in ops[1:]]
            if m == 'move': nv = vs[0]
            elif None not in vs:
                nv = (vs[0] + vs[1]) & 0xffffffff if m == 'addu' else (vs[0] | vs[1])
        elif m == 'li':
            nv = ops[1].imm & 0xffffffff
        if m in ('jal', 'jalr'):
            clear_next = 1
        if m in LOADS or m in STORES:
            mem = ops[1] if len(ops) > 1 and ops[1].type == mips.MIPS_OP_MEM else None
            if mem is not None:
                b = regs.get(rn(mem.mem.base))
                if b is not None:
                    ea = (b + mem.mem.disp) & 0xffffffff
                    p = phys(ea); r = region(p)
                    if r and not r.startswith('PS1'):
                        vdesc = ''
                        if m in STORES:
                            v = regs.get(dst)
                            vdesc = f'{v:#x}' if v is not None else f'reg {dst}'
                        refs.append((fs, i.address, 'W' if m in STORES else 'R', m, p, r, vdesc,
                                     f'{i.mnemonic} {i.op_str}'))
                    elif r:
                        refs.append((fs, i.address, 'W' if m in STORES else 'R', m, p, r, '', f'{i.mnemonic} {i.op_str}'))
            if m in LOADS and dst:
                regs.pop(dst, None)
            continue
        if dst and m not in ('jr','jal','jalr','j','b','beq','bne','beqz','bnez','bgez','bltz','blez','bgtz','sw','nop'):
            if nv is None:
                regs.pop(dst, None)
            else:
                regs[dst] = nv
                p = phys(nv); r = region(nv & 0x1fffffff) if (nv >> 29) in (4, 5, 0) else None
                if r and not r.startswith('PS1') and m not in ('lui',):
                    consts.append((fs, i.address, p, r, f'{i.mnemonic} {i.op_str}'))

with open(f'{outdir}/funcs.txt', 'w') as f:
    for s in starts: f.write(f'{s:08x}\n')
with open(f'{outdir}/hwrefs.tsv', 'w') as f:
    f.write('func\taddr\trw\tphys\tregion\tstored\tinsn\n')
    for r in refs:
        f.write(f'{r[0]:08x}\t{r[1]:08x}\t{r[2]}\t{r[4]:08x}\t{r[5]}\t{r[6]}\t{r[7]}\n')
with open(f'{outdir}/hwconsts.tsv', 'w') as f:
    f.write('func\taddr\tphys\tregion\tinsn\n')
    for c in consts:
        f.write(f'{c[0]:08x}\t{c[1]:08x}\t{c[2]:08x}\t{c[3]}\t{c[4]}\n')

# summary: per physical register, which functions read / write it
by = collections.defaultdict(lambda: {'R': set(), 'W': set(), 'n': 0})
for r in refs:
    if r[5].startswith('PS1'): continue
    d = by[r[4]]; d[r[2]].add(r[0]); d['n'] += 1
with open(f'{outdir}/hwsummary.txt', 'w') as f:
    for p in sorted(by):
        d = by[p]
        f.write(f'{p:08x}  {region(p):28s} n={d["n"]:4d}  R:{" ".join(f"{x:08x}" for x in sorted(d["R"]))}  W:{" ".join(f"{x:08x}" for x in sorted(d["W"]))}\n')
with open(f'{outdir}/disasm.txt', 'w') as f:
    sset = set(starts)
    for a in sorted(insns):
        i = insns[a]
        if a in sset: f.write(f'\n; ---- FUN_{a:08x}\n')
        f.write(f'{a:08x}  {i.mnemonic:8s} {i.op_str}\n')
print(f'{len(starts)} functions, {len(refs)} hw refs, {len(consts)} hw pointer consts')
