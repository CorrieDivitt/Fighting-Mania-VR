/*
 * fm_board.c - Konami System 573 board for the psxrecomp573 runtime.
 *
 * Wires runtime573 (the 573 hardware outside the PS1 chipset) into the fork's
 * hooks:
 *   - Expansion 1 (0x1F000000-0x1F7FFFFF) -> sys573_read / sys573_write
 *   - SIO1 status reports DSR + TX ready: the security cartridge is present
 *   - guest time for the pad motors and the DS2401 1-wire timing comes from
 *     the runtime's global guest-cycle counter, never the host clock
 * 4 MiB main RAM comes from the BIOS profile (bios/700B01.toml main_ram_bytes).
 *
 * The machine is built on the first Expansion 1 access, from the data files
 * tools/make_573_data.py writes. Folder: $FM573_DATA, else FM573_DATA_DIR
 * (set by port/CMakeLists.txt). A missing or wrong-sized file halts the
 * runtime with the reason; nothing is faked.
 *
 * DIP switches: $FM573_DIP (hex, bit n = switch n+1 ON), else 0x08: switch 4
 * ON = boot from flash, MAME's default ("Start Up Device").
 */
#include "sys573.h"

#include "psx_exp1.h"
#include "sio.h"
#include "psx_cycles.h"
#include "crash_trace.h"
#include "mod_plugins.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FM573_DATA_DIR
#define FM573_DATA_DIR "data573"
#endif

#define PSX_CPU_HZ 33868800u

static sys573 *s_board;
static uint8_t *s_main_flash;
static uint8_t *s_card1;
static uint8_t s_nvram[8192];
static uint8_t s_cart_eeprom[SYS573_CART_EEPROM_SIZE];
static uint8_t s_cart_id[8];
static uint8_t s_h8_response[64];

static void board_fatal(const char *what, const char *file) {
    static char reason[256];
    snprintf(reason, sizeof reason, "System 573 data: %s (%s)", what, file);
    psx_fatal_halt(reason);
}

static void load_exact(const char *dir, const char *name, uint8_t *dst, size_t size) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f)
        board_fatal("cannot open", path);
    size_t got = fread(dst, 1, size, f);
    int extra = fgetc(f);
    fclose(f);
    if (got != size || extra != EOF)
        board_fatal("wrong size", path);
}

static uint64_t board_now_us(void *user) {
    (void)user;
    return psx_get_cycle_count() * 1000000ull / PSX_CPU_HZ;
}

static sys573 *board_get(void) {
    if (s_board)
        return s_board;
    const char *dir = getenv("FM573_DATA");
    if (!dir || !*dir)
        dir = FM573_DATA_DIR;
    s_main_flash = (uint8_t *)malloc(16u << 20);
    s_card1 = (uint8_t *)malloc(32u << 20);
    if (!s_main_flash || !s_card1)
        board_fatal("out of memory", dir);
    load_exact(dir, "main_flash.bin", s_main_flash, 16u << 20);
    load_exact(dir, "card1.bin", s_card1, 32u << 20);
    load_exact(dir, "m48t58.bin", s_nvram, sizeof s_nvram);
    load_exact(dir, "cart_eeprom.bin", s_cart_eeprom, sizeof s_cart_eeprom);
    load_exact(dir, "cart_id.bin", s_cart_id, sizeof s_cart_id);
    load_exact(dir, "h8_response.bin", s_h8_response, sizeof s_h8_response);

    sys573_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.main_flash = s_main_flash;
    cfg.main_flash_size = 16u << 20;
    cfg.card1 = s_card1;
    cfg.card1_size = 32u << 20;
    cfg.nvram = s_nvram;
    cfg.now_us = board_now_us;
    const char *dip = getenv("FM573_DIP");
    cfg.dip_on = dip ? (uint8_t)strtoul(dip, NULL, 16) : 0x08u;
    cfg.cart_eeprom = s_cart_eeprom;
    cfg.cart_eeprom_size = sizeof s_cart_eeprom;
    cfg.cart_id = s_cart_id;
    cfg.h8_response = s_h8_response;
    cfg.h8_response_size = sizeof s_h8_response;
    s_board = sys573_create(&cfg);
    if (!s_board)
        board_fatal("sys573_create refused the configuration", dir);
    return s_board;
}

static uint32_t board_read(void *user, uint32_t phys, int size) {
    (void)user;
    return sys573_read(board_get(), phys, size);
}

static void board_write(void *user, uint32_t phys, uint32_t value, int size) {
    (void)user;
    sys573_write(board_get(), phys, value, size);
}

PSX_MOD_CONSTRUCTOR(fm_board_register) {
    static const psx_exp1_device dev = { board_read, board_write, NULL };
    psx_exp1_register(&dev);
    sio1_set_board_status(0x0085u);
}
