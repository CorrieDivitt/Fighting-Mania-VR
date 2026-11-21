/* game_tests.c - runs the game's own hardware routines from the user's
 * GQ918_EAA_main.exe against runtime573, in a small MIPS interpreter.
 *
 *   game_tests <GQ918_EAA_main.exe> <gq918eaa.u1> <gq918eaa.u6>
 *
 * None of these files are in the repo; they come from the user's dump
 * (the executable from MAIN_EA.DAT, the other two from fghtmn.zip).
 */
#include "sys573.h"
#include "mips_mini.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Routines in GQ918 EAA (addresses from docs/handoff.md). */
#define FN_FLASH_READ_ID   0x801191CCu
#define FN_ADC_READ        0x8002F218u
#define FN_CART_READ       0x80114CE0u   /* boot: (key 0x8013C250, out buffer) */
#define FN_DS2401_READ     0x80117F38u   /* reset, READ ROM (0x33), 8 bytes */
#define CART_KEY           0x8013C250u
#define FN_DOTMATRIX_WRITE 0x8006B2E4u   /* bit-bangs the marquee display, once a frame */
#define DOTMATRIX_STATE    0x802D54E0u   /* +0 image, +4 width, +8 height, +0xC colour table,
                                            +0x10 table row size, +0x18 table row, +0x1C x, +0x20 y */
#define OUTPUTS_INHIBIT    0x801435A4u

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static uint8_t *load(const char *path, uint32_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = (uint8_t *)malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { printf("cannot read %s\n", path); exit(2); }
    fclose(f);
    *size = (uint32_t)n;
    return b;
}

static void logmsg(void *u, const char *m) { (void)u; printf("  [sys573] %s\n", m); }

static const mips_stub k_stubs[] = {
    { 0x80134E74u, MIPS_STUB_VSYNC, 0, 0 },   /* libetc VSync */
    { 0x80119FB4u, MIPS_STUB_CONST, 1, 10 },  /* critical section enter */
    { 0x80119FC4u, MIPS_STUB_CONST, 0, 10 },  /* critical section exit */
};

int main(int argc, char **argv) {
    if (argc < 4) {
        printf("usage: %s <GQ918_EAA_main.exe> <gq918eaa.u1> <gq918eaa.u6>\n", argv[0]);
        return 2;
    }
    uint32_t exe_size, ee_size, id_size;
    uint8_t *exe = load(argv[1], &exe_size);
    uint8_t *ee = load(argv[2], &ee_size);
    uint8_t *id = load(argv[3], &id_size);
    if (ee_size != SYS573_CART_EEPROM_SIZE || id_size != 8) { printf("bad cartridge file sizes\n"); return 2; }

    static mips_cpu cpu;
    cpu.ram = (uint8_t *)calloc(1, MIPS_RAM_SIZE);
    cpu.stubs = k_stubs;
    cpu.nstubs = (int)(sizeof k_stubs / sizeof k_stubs[0]);
    if (!mips_load_psx_exe(&cpu, exe, exe_size)) { printf("not a PS-X EXE\n"); return 2; }

    uint8_t *flash = (uint8_t *)calloc(1, SYS573_MAIN_FLASH_SIZE);
    static uint8_t nvram[SYS573_NVRAM_SIZE];
    sys573_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.main_flash = flash; cfg.main_flash_size = SYS573_MAIN_FLASH_SIZE;
    cfg.nvram = nvram;
    cfg.now_us = mips_now_us; cfg.user = &cpu;
    cfg.cart_eeprom = ee; cfg.cart_eeprom_size = ee_size;
    cfg.cart_id = id;
    cfg.log = logmsg;
    cpu.hw = sys573_create(&cfg);
    CHECK(cpu.hw != NULL);

    /* 1. flash_read_id(device 0, page 0): Fujitsu 29F016A answers type 2. */
    uint32_t v = mips_call(&cpu, FN_FLASH_READ_ID, 0, 0, 0, 0, 1000000);
    printf("flash_read_id(0,0) = %u%s%s\n", v, cpu.fault ? "  fault: " : "", cpu.fault ? cpu.fault : "");
    CHECK(!cpu.fault && v == 2);

    /* 2. adc0838_read_channel: rest = 255-50; left bottom driven out = 255-150. */
    v = mips_call(&cpu, FN_ADC_READ, 2, 0, 0, 0, 1000000);
    printf("adc(2) at rest = %u\n", v);
    CHECK(!cpu.fault && v == 205);
    sys573_write(cpu.hw, 0x1F640090u, 0x20, 2);
    cpu.cycles += (uint64_t)MIPS_CPU_HZ;          /* one second */
    v = mips_call(&cpu, FN_ADC_READ, 2, 0, 0, 0, 1000000);
    printf("adc(2) driven out = %u\n", v);
    CHECK(!cpu.fault && v == 105);
    sys573_write(cpu.hw, 0x1F640090u, 0xFF, 2);

    /* 3. Cartridge EEPROM read with the game's key, as at boot. */
    uint32_t buf = 0x80300000u;
    memset(cpu.ram + (buf & (MIPS_RAM_SIZE - 1)), 0xCC, 64);
    v = mips_call(&cpu, FN_CART_READ, CART_KEY, buf, 0, 0, 50000000);
    printf("cart_read = %d%s%s, bios calls %u\n  data:", (int)v,
           cpu.fault ? "  fault: " : "", cpu.fault ? cpu.fault : "", cpu.bios_calls);
    for (int i = 0; i < 16; i++) printf(" %02x", cpu.ram[(buf & (MIPS_RAM_SIZE - 1)) + i]);
    printf("\n");
    CHECK(!cpu.fault && v == 0);

    /* 4. DS2401 serial number over 1-wire, with the game's own timing loops. */
    uint32_t idbuf = 0x80300100u;
    uint8_t *idram = cpu.ram + (idbuf & (MIPS_RAM_SIZE - 1));
    memset(idram, 0xCC, 8);
    v = mips_call(&cpu, FN_DS2401_READ, idbuf, 0, 0, 0, 50000000);
    printf("ds2401_read = %d%s%s\n  id:  ", (int)v, cpu.fault ? "  fault: " : "", cpu.fault ? cpu.fault : "");
    for (int i = 0; i < 8; i++) printf(" %02x", idram[i]);
    printf("\n  file:");
    for (int i = 0; i < 8; i++) printf(" %02x", id[7 - i]);
    printf("\n");
    CHECK(!cpu.fault && v == 0);
    /* The chip sends the file's last byte first (family code 0x01 leads). */
    for (int i = 0; i < 8; i++) CHECK(idram[i] == id[7 - i]);

    /* 4b. The marquee: a 64 x 16 picture of colour codes 0-3 through the game's
     * own dotmatrix_write must come out dot for dot, also when scrolled. */
    {
        uint32_t img = 0x80310000u, tab = 0x80311000u;
        uint8_t *pix = cpu.ram + (img & (MIPS_RAM_SIZE - 1));
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 64; x++) pix[y * 64 + x] = (uint8_t)((x * 7 + y * 3 + (x >> 3)) & 3);
        for (int i = 0; i < 4; i++) cpu.ram[(tab & (MIPS_RAM_SIZE - 1)) + i] = (uint8_t)i;
        mips_write(&cpu, OUTPUTS_INHIBIT, 0, 4);
        for (int pass = 0; pass < 2; pass++) {
            int sx = pass ? 5 : 0, sy = pass ? 3 : 0;
            mips_write(&cpu, DOTMATRIX_STATE + 0x00, img, 4);
            mips_write(&cpu, DOTMATRIX_STATE + 0x04, 64, 4);
            mips_write(&cpu, DOTMATRIX_STATE + 0x08, 16, 4);
            mips_write(&cpu, DOTMATRIX_STATE + 0x0C, tab, 4);
            mips_write(&cpu, DOTMATRIX_STATE + 0x10, 4, 4);
            mips_write(&cpu, DOTMATRIX_STATE + 0x18, 0, 4);
            mips_write(&cpu, DOTMATRIX_STATE + 0x1C, (uint32_t)sx, 4);
            mips_write(&cpu, DOTMATRIX_STATE + 0x20, (uint32_t)sy, 4);
            uint32_t before = sys573_get_outputs(cpu.hw)->dot_frames;
            (void)mips_call(&cpu, FN_DOTMATRIX_WRITE, 0, 0, 0, 0, 2000000);
            const sys573_outputs *o = sys573_get_outputs(cpu.hw);
            int bad = 0;
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 64; x++) {
                    int want = pix[((y + sy) & 15) * 64 + ((x + sx) & 63)];
                    int got = (int)((o->dot_red[y] >> (63 - x)) & 1) | (int)(((o->dot_green[y] >> (63 - x)) & 1) << 1);
                    if (got != want) bad++;
                }
            printf("dotmatrix_write, scroll %d,%d: %d of 1024 dots wrong, %u refresh(es), %u port writes%s%s\n", sx, sy, bad,
                   o->dot_frames - before, o->dotmatrix_writes, cpu.fault ? "  fault: " : "", cpu.fault ? cpu.fault : "");
            CHECK(!cpu.fault && bad == 0 && o->dot_frames - before == 1);
        }
    }

    /* 5. A blank EEPROM must fail the same read (the check is real). */
    sys573_destroy(cpu.hw);
    cfg.cart_eeprom = NULL; cfg.cart_eeprom_size = 0;
    cpu.hw = sys573_create(&cfg);
    v = mips_call(&cpu, FN_CART_READ, CART_KEY, buf, 0, 0, 50000000);
    printf("cart_read with a blank EEPROM = %d (expected nonzero)\n", (int)v);
    CHECK(!cpu.fault && v != 0);

    sys573_destroy(cpu.hw);
    if (g_fail) { printf("%d check(s) failed\n", g_fail); return 1; }
    printf("all game routine checks passed\n");
    return 0;
}
