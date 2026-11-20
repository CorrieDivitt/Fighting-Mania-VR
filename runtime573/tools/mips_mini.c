/* mips_mini.c - see mips_mini.h. Integer R3000A subset, no load delays,
 * no exceptions or interrupts; COP0/COP2 accesses read as zero. Each
 * instruction counts one CPU cycle. */
#include "mips_mini.h"

#include <string.h>

#define RETURN_SENTINEL 0xDEAD0000u

uint64_t mips_now_us(void *cpu) {
    mips_cpu *c = (mips_cpu *)cpu;
    return (uint64_t)((double)c->cycles * 1e6 / MIPS_CPU_HZ);
}

static uint32_t timer_value(mips_cpu *c, int n) {
    switch (n) {
    case 0:  return (uint32_t)(c->cycles) & 0xFFFF;
    case 1:  return (uint32_t)(c->cycles / MIPS_CYCLES_PER_LINE) & 0xFFFF;
    default: return (uint32_t)(c->cycles / 8) & 0xFFFF;      /* sysclk/8 */
    }
}

uint32_t mips_read(mips_cpu *c, uint32_t addr, int size) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (p < 0x00800000u) {
        uint32_t o = p & (MIPS_RAM_SIZE - 1);
        uint32_t v = c->ram[o];
        if (size > 1) v |= (uint32_t)c->ram[o + 1] << 8;
        if (size > 2) v |= (uint32_t)c->ram[o + 2] << 16 | (uint32_t)c->ram[o + 3] << 24;
        return v;
    }
    if (sys573_handles(p)) return sys573_read(c->hw, p, size);
    if (p >= 0x1F800000u && p < 0x1F800400u) {
        uint32_t o = p - 0x1F800000u, v = c->scratch[o];
        if (size > 1) v |= (uint32_t)c->scratch[o + 1] << 8;
        if (size > 2) v |= (uint32_t)c->scratch[o + 2] << 16 | (uint32_t)c->scratch[o + 3] << 24;
        return v;
    }
    /* SIO1 status: on the 573 the security cartridge pulls DSR (bit 7) to
     * say it is plugged in; TX ready/empty bits set. */
    if (p == 0x1F801054u) return 0x0085u;
    if (p >= 0x1F801100u && p < 0x1F801130u && (p & 0xF) == 0)
        return timer_value(c, (int)((p - 0x1F801100u) >> 4));
    return 0;                                /* other PS1 I/O, BIOS: zero */
}

void mips_write(mips_cpu *c, uint32_t addr, uint32_t v, int size) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (p < 0x00800000u) {
        uint32_t o = p & (MIPS_RAM_SIZE - 1);
        c->ram[o] = (uint8_t)v;
        if (size > 1) c->ram[o + 1] = (uint8_t)(v >> 8);
        if (size > 2) { c->ram[o + 2] = (uint8_t)(v >> 16); c->ram[o + 3] = (uint8_t)(v >> 24); }
        return;
    }
    if (sys573_handles(p)) { sys573_write(c->hw, p, v, size); return; }
    if (p >= 0x1F800000u && p < 0x1F800400u) {
        uint32_t o = p - 0x1F800000u;
        c->scratch[o] = (uint8_t)v;
        if (size > 1) c->scratch[o + 1] = (uint8_t)(v >> 8);
        if (size > 2) { c->scratch[o + 2] = (uint8_t)(v >> 16); c->scratch[o + 3] = (uint8_t)(v >> 24); }
    }
}

int mips_load_psx_exe(mips_cpu *c, const uint8_t *exe, uint32_t size) {
    if (size < 0x800 || memcmp(exe, "PS-X EXE", 8) != 0) return 0;
    uint32_t t_addr = exe[0x18] | exe[0x19] << 8 | exe[0x1A] << 16 | (uint32_t)exe[0x1B] << 24;
    uint32_t t_size = exe[0x1C] | exe[0x1D] << 8 | exe[0x1E] << 16 | (uint32_t)exe[0x1F] << 24;
    uint32_t off = t_addr & (MIPS_RAM_SIZE - 1);
    if (t_size > size - 0x800 || off + t_size > MIPS_RAM_SIZE) return 0;
    memcpy(c->ram + off, exe + 0x800, t_size);
    c->r[28] = exe[0x14] | exe[0x15] << 8 | exe[0x16] << 16 | (uint32_t)exe[0x17] << 24;  /* gp */
    return 1;
}

static int32_t sx16(uint32_t v) { return (int32_t)(int16_t)(v & 0xFFFF); }

static const mips_stub *find_stub(mips_cpu *c, uint32_t pc) {
    for (int i = 0; i < c->nstubs; i++)
        if (c->stubs[i].addr == pc) return &c->stubs[i];
    return 0;
}

uint32_t mips_call(mips_cpu *c, uint32_t fn, uint32_t a0, uint32_t a1,
                   uint32_t a2, uint32_t a3, uint64_t max_instructions) {
    uint32_t *r = c->r;
    r[4] = a0; r[5] = a1; r[6] = a2; r[7] = a3;
    r[29] = 0x803FFF00u;                      /* stack at the top of 4 MB */
    r[31] = RETURN_SENTINEL;
    c->pc = fn;
    c->fault = 0;
    uint32_t npc = fn + 4;

    for (uint64_t n = 0; n < max_instructions; n++) {
        uint32_t pc = c->pc;
        if (pc == RETURN_SENTINEL) return r[2];
        if (pc == 0xA0 || pc == 0xB0 || pc == 0xC0) {      /* BIOS call: no-op */
            c->bios_calls++;
            r[2] = 0;
            c->pc = r[31]; npc = c->pc + 4;
            continue;
        }
        {
            const mips_stub *st = find_stub(c, pc);
            if (st) {
                if (st->kind == MIPS_STUB_VSYNC) {
                    /* VSync(n): n > 0 just returns the line counter; 0 waits
                     * for the next frame (n > 1 waits n frames, not modelled). */
                    if (r[4] == 0)
                        c->cycles += MIPS_CYCLES_PER_FRAME - c->cycles % MIPS_CYCLES_PER_FRAME;
                    r[2] = (uint32_t)(c->cycles / MIPS_CYCLES_PER_LINE) & 0xFFFF;
                    c->cycles += 20;
                } else {
                    r[2] = st->ret;
                    c->cycles += st->cycles;
                }
                c->pc = r[31]; npc = c->pc + 4;
                continue;
            }
        }
        uint32_t ins = mips_read(c, pc, 4);
        uint32_t op = ins >> 26, rs = (ins >> 21) & 31, rt = (ins >> 16) & 31;
        uint32_t rd = (ins >> 11) & 31, sa = (ins >> 6) & 31, fn6 = ins & 63;
        uint32_t imm = ins & 0xFFFF;
        int32_t simm = sx16(imm);
        uint32_t branch = 0, taken = 0, delay_target = 0;
        c->cycles++;

        switch (op) {
        case 0x00:
            switch (fn6) {
            case 0x00: r[rd] = r[rt] << sa; break;
            case 0x02: r[rd] = r[rt] >> sa; break;
            case 0x03: r[rd] = (uint32_t)((int32_t)r[rt] >> sa); break;
            case 0x04: r[rd] = r[rt] << (r[rs] & 31); break;
            case 0x06: r[rd] = r[rt] >> (r[rs] & 31); break;
            case 0x07: r[rd] = (uint32_t)((int32_t)r[rt] >> (r[rs] & 31)); break;
            case 0x08: branch = 1; taken = 1; delay_target = r[rs]; break;
            case 0x09: { uint32_t t = r[rs]; r[rd] = pc + 8; branch = 1; taken = 1; delay_target = t; break; }
            case 0x0C: case 0x0D: c->fault = "syscall/break"; c->fault_pc = pc; return 0;
            case 0x10: r[rd] = c->hi; break;
            case 0x11: c->hi = r[rs]; break;
            case 0x12: r[rd] = c->lo; break;
            case 0x13: c->lo = r[rs]; break;
            case 0x18: { int64_t m = (int64_t)(int32_t)r[rs] * (int32_t)r[rt]; c->lo = (uint32_t)m; c->hi = (uint32_t)(m >> 32); break; }
            case 0x19: { uint64_t m = (uint64_t)r[rs] * r[rt]; c->lo = (uint32_t)m; c->hi = (uint32_t)(m >> 32); break; }
            case 0x1A: {
                int32_t a = (int32_t)r[rs], b = (int32_t)r[rt];
                if (b == 0) { c->lo = a >= 0 ? 0xFFFFFFFFu : 1u; c->hi = (uint32_t)a; }
                else if (a == INT32_MIN && b == -1) { c->lo = (uint32_t)a; c->hi = 0; }
                else { c->lo = (uint32_t)(a / b); c->hi = (uint32_t)(a % b); }
                break;
            }
            case 0x1B:
                if (r[rt] == 0) { c->lo = 0xFFFFFFFFu; c->hi = r[rs]; }
                else { c->lo = r[rs] / r[rt]; c->hi = r[rs] % r[rt]; }
                break;
            case 0x20: case 0x21: r[rd] = r[rs] + r[rt]; break;
            case 0x22: case 0x23: r[rd] = r[rs] - r[rt]; break;
            case 0x24: r[rd] = r[rs] & r[rt]; break;
            case 0x25: r[rd] = r[rs] | r[rt]; break;
            case 0x26: r[rd] = r[rs] ^ r[rt]; break;
            case 0x27: r[rd] = ~(r[rs] | r[rt]); break;
            case 0x2A: r[rd] = (int32_t)r[rs] < (int32_t)r[rt]; break;
            case 0x2B: r[rd] = r[rs] < r[rt]; break;
            default: c->fault = "special"; c->fault_pc = pc; return 0;
            }
            break;
        case 0x01: {
            int link = (rt & 0x1E) == 0x10;
            int cond = (rt & 1) ? (int32_t)r[rs] >= 0 : (int32_t)r[rs] < 0;
            if (link) r[31] = pc + 8;
            branch = 1; taken = cond; delay_target = pc + 4 + ((uint32_t)simm << 2);
            break;
        }
        case 0x02: branch = 1; taken = 1; delay_target = (npc & 0xF0000000u) | ((ins & 0x3FFFFFFu) << 2); break;
        case 0x03: r[31] = pc + 8; branch = 1; taken = 1; delay_target = (npc & 0xF0000000u) | ((ins & 0x3FFFFFFu) << 2); break;
        case 0x04: branch = 1; taken = r[rs] == r[rt]; delay_target = pc + 4 + ((uint32_t)simm << 2); break;
        case 0x05: branch = 1; taken = r[rs] != r[rt]; delay_target = pc + 4 + ((uint32_t)simm << 2); break;
        case 0x06: branch = 1; taken = (int32_t)r[rs] <= 0; delay_target = pc + 4 + ((uint32_t)simm << 2); break;
        case 0x07: branch = 1; taken = (int32_t)r[rs] > 0; delay_target = pc + 4 + ((uint32_t)simm << 2); break;
        case 0x08: case 0x09: r[rt] = r[rs] + (uint32_t)simm; break;
        case 0x0A: r[rt] = (int32_t)r[rs] < simm; break;
        case 0x0B: r[rt] = r[rs] < (uint32_t)simm; break;
        case 0x0C: r[rt] = r[rs] & imm; break;
        case 0x0D: r[rt] = r[rs] | imm; break;
        case 0x0E: r[rt] = r[rs] ^ imm; break;
        case 0x0F: r[rt] = imm << 16; break;
        case 0x10: case 0x12:                            /* COP0 / COP2 */
            if (rs == 0 || rs == 2) r[rt] = 0;          /* mfc / cfc */
            break;
        case 0x20: r[rt] = (uint32_t)(int32_t)(int8_t)mips_read(c, r[rs] + (uint32_t)simm, 1); break;
        case 0x21: r[rt] = (uint32_t)(int32_t)(int16_t)mips_read(c, r[rs] + (uint32_t)simm, 2); break;
        case 0x23: r[rt] = mips_read(c, r[rs] + (uint32_t)simm, 4); break;
        case 0x24: r[rt] = mips_read(c, r[rs] + (uint32_t)simm, 1); break;
        case 0x25: r[rt] = mips_read(c, r[rs] + (uint32_t)simm, 2); break;
        case 0x22: case 0x26: {                          /* lwl / lwr */
            uint32_t a = r[rs] + (uint32_t)simm, w = mips_read(c, a & ~3u, 4), s = (a & 3) * 8;
            if (op == 0x22) r[rt] = (r[rt] & (0x00FFFFFFu >> s)) | (w << (24 - s));
            else r[rt] = (r[rt] & ~(0xFFFFFFFFu >> s)) | (w >> s);
            break;
        }
        case 0x28: mips_write(c, r[rs] + (uint32_t)simm, r[rt], 1); break;
        case 0x29: mips_write(c, r[rs] + (uint32_t)simm, r[rt], 2); break;
        case 0x2B: mips_write(c, r[rs] + (uint32_t)simm, r[rt], 4); break;
        case 0x2A: case 0x2E: {                          /* swl / swr */
            uint32_t a = r[rs] + (uint32_t)simm, w = mips_read(c, a & ~3u, 4), s = (a & 3) * 8;
            if (op == 0x2A) w = (w & (0xFFFFFF00u << s)) | (r[rt] >> (24 - s));
            else w = (w & ~(0xFFFFFFFFu << s)) | (r[rt] << s);
            mips_write(c, a & ~3u, w, 4);
            break;
        }
        case 0x32: case 0x3A: break;                     /* lwc2 / swc2 */
        default: c->fault = "opcode"; c->fault_pc = pc; return 0;
        }
        r[0] = 0;

        /* Two-register PC: the instruction after a branch (its delay slot)
         * always runs, then control moves to the target. */
        c->pc = npc;
        npc = (branch && taken) ? delay_target : npc + 4;
    }
    c->fault = "instruction budget exhausted";
    c->fault_pc = c->pc;
    return 0;
}
