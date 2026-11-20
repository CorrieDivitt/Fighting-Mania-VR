/* mips_mini.h - small MIPS R3000A interpreter for testing runtime573 against
 * the game's own routines. Not part of the port: it runs single functions
 * from the user's GQ918 executable with 0x1F000000-0x1F7FFFFF routed to
 * sys573, and just enough PS1 I/O (root counters) for timing loops. */
#ifndef MIPS_MINI_H
#define MIPS_MINI_H

#include <stdint.h>
#include "sys573.h"

#define MIPS_RAM_SIZE 0x00400000u          /* 573: 4 MB */
#define MIPS_CPU_HZ   33868800.0

enum { MIPS_STUB_CONST, MIPS_STUB_VSYNC };

typedef struct mips_stub {
    uint32_t addr;       /* function entry to replace */
    int      kind;       /* MIPS_STUB_CONST or MIPS_STUB_VSYNC */
    uint32_t ret;        /* CONST: value returned in v0 */
    uint64_t cycles;     /* CONST: time the call takes */
} mips_stub;

/* PS1 timing for MIPS_STUB_VSYNC (libetc VSync): NTSC line and frame. */
#define MIPS_CYCLES_PER_LINE  2154u
#define MIPS_CYCLES_PER_FRAME 564480u

typedef struct mips_cpu {
    uint32_t r[32], pc, hi, lo;
    uint8_t *ram;
    uint8_t scratch[0x400];
    sys573 *hw;
    uint64_t cycles;
    const mips_stub *stubs;
    int nstubs;
    uint32_t bios_calls;
    const char *fault;    /* set on an unsupported instruction or access */
    uint32_t fault_pc;
} mips_cpu;

/* Loads a PS-X EXE image (header + text) into cpu->ram. Returns 1 on success. */
int  mips_load_psx_exe(mips_cpu *c, const uint8_t *exe, uint32_t size);
/* Calls fn(a0..a3) and runs until it returns. Returns v0, or sets c->fault. */
uint32_t mips_call(mips_cpu *c, uint32_t fn, uint32_t a0, uint32_t a1,
                   uint32_t a2, uint32_t a3, uint64_t max_instructions);
uint64_t mips_now_us(void *cpu);

uint32_t mips_read(mips_cpu *c, uint32_t addr, int size);
void     mips_write(mips_cpu *c, uint32_t addr, uint32_t v, int size);

#endif
