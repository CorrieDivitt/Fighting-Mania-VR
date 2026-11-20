/* Unit tests for runtime573. Each test drives the hardware the way the game's
 * own code does (addresses from docs/handoff.md). No game data needed. */
#include "sys573.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static uint64_t g_now;
static uint64_t clock_us(void *u) { (void)u; return g_now; }

static uint8_t *g_main, *g_card;
static uint8_t g_nvram[SYS573_NVRAM_SIZE];

static sys573 *make(uint8_t dip) {
    sys573_config c;
    memset(&c, 0, sizeof c);
    c.main_flash = g_main; c.main_flash_size = SYS573_MAIN_FLASH_SIZE;
    c.card1 = g_card; c.card1_size = 32u << 20;
    c.nvram = g_nvram;
    c.now_us = clock_us;
    c.dip_on = dip;
    g_now = 0;
    return sys573_create(&c);
}

static void w16(sys573 *s, uint32_t a, uint16_t v) { sys573_write(s, a, v, 2); }
static uint16_t r16(sys573 *s, uint32_t a) { return (uint16_t)sys573_read(s, a, 2); }

/* bank_set_device / bank_set_page as the game does: keep bit 6 set. */
static void bank(sys573 *s, int dev, int page) {
    w16(s, 0x1F500000u, (uint16_t)(0x40 | (dev << 4) | page));
}

static void test_bank_switching(void) {
    sys573 *s = make(0);
    CHECK(s != NULL);
    for (int page = 0; page < 4; page++) {
        bank(s, 0, page);
        uint32_t a = (uint32_t)page * SYS573_FLASH_PAGE + 0x1234;
        CHECK(r16(s, 0x1F001234u) == (uint16_t)(g_main[a] | g_main[a + 1] << 8));
    }
    bank(s, 0, 4);                                    /* past the 16 MB */
    CHECK(r16(s, 0x1F000000u) == 0xFFFF);
    bank(s, 1, 7);                                    /* last page of the card */
    uint32_t a = 7u * SYS573_FLASH_PAGE + 0x100;
    CHECK(sys573_read(s, 0x1F000100u, 4) ==
          (uint32_t)(g_card[a] | g_card[a + 1] << 8 | g_card[a + 2] << 16 | (uint32_t)g_card[a + 3] << 24));
    bank(s, 2, 0);                                    /* empty slot 2 */
    CHECK(r16(s, 0x1F000000u) == 0xFFFF);
    CHECK(r16(s, 0x1F500000u) == 0x60);
    sys573_destroy(s);
}

/* flash_read_id (0x801191CC): two 0xFFFF resets, AMD autoselect, read ID. */
static void test_flash_id(void) {
    sys573 *s = make(0);
    bank(s, 0, 0);
    w16(s, 0x1F000000u, 0xFFFF);
    w16(s, 0x1F000000u, 0xFFFF);
    w16(s, 0x1F000AAAu, 0xAAAA);
    w16(s, 0x1F000554u, 0x5555);
    w16(s, 0x1F000AAAu, 0x9090);
    CHECK(r16(s, 0x1F000000u) == 0x0404);
    CHECK(r16(s, 0x1F000002u) == 0xADAD);
    w16(s, 0x1F000000u, 0xF0F0);
    CHECK(r16(s, 0x1F000000u) == (uint16_t)(g_main[0] | g_main[1] << 8));
    sys573_destroy(s);
}

/* pccard_detect_mask (0x80119190) and io_read_inputs. */
static void test_inputs(void) {
    sys573 *s = make(0);
    CHECK((((uint16_t)~r16(s, 0x1F400006u)) >> 10 & 3) == 1);   /* slot 1 only */
    CHECK((r16(s, 0x1F400004u) & 0x0F) == 0x0F);                 /* DIPs off */
    CHECK((r16(s, 0x1F400004u) & 0x08) != 0);                    /* DIP4 off: flash boot */
    sys573_set_buttons(s, SYS573_BTN_START | SYS573_BTN_SELECT_L | SYS573_BTN_TEST);
    CHECK(r16(s, 0x1F400008u) == (uint16_t)(0xFFFF & ~0x8001));
    CHECK((r16(s, 0x1F40000Cu) & 0x0400) == 0);
    sys573_destroy(s);
    s = make(1u << 1);                                            /* DIP 2 ON */
    CHECK((r16(s, 0x1F400004u) & 0x02) == 0);
    sys573_destroy(s);
}

/* adc0838_read_channel (0x8002F218), bit for bit. */
static int game_adc_read(sys573 *s, int ch) {
    const uint32_t sec = 0x1F6A0000u;
    uint16_t odd = (uint16_t)((ch & 1) << 5);
    uint16_t sel1 = (uint16_t)((ch << 3) & 0x20);
    uint16_t sel0 = (uint16_t)((ch << 4) & 0x20);
    w16(s, sec, 0x24); w16(s, sec, 0x26);             /* start bit */
    w16(s, sec, 0x24); w16(s, sec, 0x26);             /* SGL */
    w16(s, sec, odd | 4);  w16(s, sec, odd | 6);
    w16(s, sec, sel1 | 4); w16(s, sec, sel1 | 6);
    w16(s, sec, sel0 | 4); w16(s, sec, sel0 | 6);
    int value = 0, mask = 1, n = 30;
    w16(s, sec, 4);
    for (; n > 0; n--) {
        w16(s, sec, 6);
        uint16_t in = r16(s, 0x1F400004u);
        w16(s, sec, 4);
        if (in & 0x200) continue;                     /* SARS: MSB-first copy */
        if (in & 0x100) value |= mask;
        mask <<= 1;
        if (!(mask & 0xFF)) break;
    }
    w16(s, sec, 5);
    return n > 0 ? value : -1;
}

static void test_pads_and_adc(void) {
    sys573 *s = make(0);
    for (int ch = 0; ch < 6; ch++)                    /* all at rest */
        CHECK(game_adc_read(s, ch) == 255 - 50);

    /* Drive left bottom out: "+" bit 0x20 of output byte 2, "-" bit clear. */
    w16(s, 0x1F640090u, 0x20);
    CHECK(sys573_get_outputs(s)->motor[SYS573_PAD_LEFT_BOTTOM] == 1);
    CHECK(sys573_get_outputs(s)->motor[SYS573_PAD_LEFT_TOP] == 0);
    g_now += 250000;                                  /* 0.25 s at 200 units/s */
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM) - 100.0) < 0.01);
    g_now += 1000000;
    CHECK(game_adc_read(s, SYS573_PAD_LEFT_BOTTOM) == 255 - 150);
    CHECK(game_adc_read(s, SYS573_PAD_LEFT_TOP) == 255 - 50);

    /* A punch holds it at rest; the motor pushes it back out on release. */
    sys573_set_pad_pressed(s, SYS573_PAD_LEFT_BOTTOM, 1);
    CHECK(game_adc_read(s, SYS573_PAD_LEFT_BOTTOM) == 255 - 50);
    sys573_set_pad_pressed(s, SYS573_PAD_LEFT_BOTTOM, 0);
    g_now += 100000;
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM) - 70.0) < 0.01);

    /* Right middle "-" (byte 3 bit 0x08) drives in; already at rest. */
    w16(s, 0x1F640098u, 0x08);
    CHECK(sys573_get_outputs(s)->motor[SYS573_PAD_RIGHT_MIDDLE] == -1);
    sys573_destroy(s);
}

/* lamps_write (0x8002EFFC): lit when the bit is 0. */
static void test_lamps(void) {
    sys573 *s = make(0);
    CHECK(sys573_get_outputs(s)->lamps == 0);
    w16(s, 0x1F640088u, (uint16_t)(0xFF & ~(0x20 | 0x01)));   /* left top + start */
    CHECK(sys573_get_outputs(s)->lamps == ((1u << SYS573_PAD_LEFT_TOP) | SYS573_LAMP_START));
    w16(s, 0x1F640088u, (uint16_t)(0xFF & ~0x04));            /* right bottom */
    CHECK(sys573_get_outputs(s)->lamps == (1u << SYS573_PAD_RIGHT_BOTTOM));
    sys573_destroy(s);
}

static void test_misc_outputs(void) {
    sys573 *s = make(0);
    w16(s, 0x1F640010u, 0x4F01);                      /* "01" on the 7-seg */
    CHECK(sys573_get_outputs(s)->seg7 == 0x4F01);
    w16(s, 0x1F5C0000u, 0);
    w16(s, 0x1F5C0000u, 0);
    CHECK(sys573_get_outputs(s)->watchdog_kicks == 2);
    sys573_write(s, 0x1F600000u, 0x85, 1);
    CHECK(sys573_get_outputs(s)->dotmatrix_last == 0x85);
    CHECK(r16(s, 0x1F520000u) == 0);
    sys573_destroy(s);
}

/* M48T58: byte lanes 0 and 2 of each word; clock registers at 0x1FF8. */
static void test_rtc(void) {
    sys573 *s = make(0);
    w16(s, 0x1F620020u, 0x5A);                        /* NVRAM byte 0x10 */
    w16(s, 0x1F620022u, 0xA5);                        /* NVRAM byte 0x11 */
    CHECK(g_nvram[0x10] == 0x5A && g_nvram[0x11] == 0xA5);
    CHECK(sys573_read(s, 0x1F620020u, 4) == 0x00A5005Au);
    CHECK(sys573_read(s, 0x1F620021u, 1) == 0);       /* odd lane unmapped */

    /* Set 2000-03-15 12:34:00 the way a clock write works: W bit, regs, clear W. */
    const uint32_t base = 0x1F620000u + 0x1FF8u * 2;
    w16(s, base, 0x80);
    w16(s, base + 2, 0x00);  w16(s, base + 4, 0x34);  w16(s, base + 6, 0x12);
    w16(s, base + 10, 0x15); w16(s, base + 12, 0x03); w16(s, base + 14, 0x00);
    w16(s, base, 0x00);
    CHECK((r16(s, base + 14) & 0xFF) == 0x00);       /* year 00 */
    CHECK((r16(s, base + 12) & 0xFF) == 0x03);       /* March */
    CHECK((r16(s, base + 6) & 0xFF) == 0x12);        /* hour */
    sys573_destroy(s);
}

int main(void) {
    g_main = (uint8_t *)malloc(SYS573_MAIN_FLASH_SIZE);
    g_card = (uint8_t *)malloc(32u << 20);
    for (uint32_t i = 0; i < SYS573_MAIN_FLASH_SIZE; i++) g_main[i] = (uint8_t)(i * 7 + (i >> 22));
    for (uint32_t i = 0; i < (32u << 20); i++) g_card[i] = (uint8_t)(i * 13 + (i >> 22) + 1);

    test_bank_switching();
    test_flash_id();
    test_inputs();
    test_pads_and_adc();
    test_lamps();
    test_misc_outputs();
    test_rtc();

    free(g_main); free(g_card);
    if (g_fail) { printf("%d check(s) failed\n", g_fail); return 1; }
    printf("all runtime573 tests passed\n");
    return 0;
}
