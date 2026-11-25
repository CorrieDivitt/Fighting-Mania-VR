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

static void test_h8(void) {
    /* MAME ksys573: OUT0 bit 8 rising edges step the H8 answer, IN1 bits
     * 4-7 read its low nibble, and it holds on the last byte. */
    static const uint8_t resp[4] = { 0xC0, 0x05, 0x0A, 0x3F };
    sys573_config c;
    memset(&c, 0, sizeof c);
    c.main_flash = g_main; c.main_flash_size = SYS573_MAIN_FLASH_SIZE;
    c.nvram = g_nvram; c.now_us = clock_us;
    c.h8_response = resp; c.h8_response_size = sizeof resp;
    sys573 *s = sys573_create(&c);
    CHECK(s != NULL);
    CHECK((r16(s, 0x1F400004u) & 0xF0) == 0x00);          /* 0xC0: low nibble 0 */
    w16(s, 0x1F400000u, 0x0100);                           /* rising edge */
    CHECK((r16(s, 0x1F400004u) & 0xF0) == 0x50);
    w16(s, 0x1F400000u, 0x0100);                           /* level, no edge */
    CHECK((r16(s, 0x1F400004u) & 0xF0) == 0x50);
    w16(s, 0x1F400000u, 0x0000);
    w16(s, 0x1F400000u, 0x0100);
    CHECK((r16(s, 0x1F400004u) & 0xF0) == 0xA0);
    for (int i = 0; i < 6; i++) { w16(s, 0x1F400000u, 0); w16(s, 0x1F400000u, 0x0100); }
    CHECK((r16(s, 0x1F400004u) & 0xF0) == 0xF0);          /* holds on 0x3F */
    sys573_reset(s);
    CHECK((r16(s, 0x1F400004u) & 0xF0) == 0x00);
    sys573_destroy(s);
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
    CHECK(sys573_read(s, 0x1F400004u, 4) & (1u << 27));     /* slot 2 card detect: 1 = empty */
    sys573_destroy(s);
}

/* Punch Mania 2: a 64 MB space in slot 2 (two 32 MB cards on the dual
 * adapter), pages 0-15 of device 2. */
static void test_card2(void) {
    uint32_t size = 64u << 20;
    uint8_t *card2 = (uint8_t *)malloc(size);
    for (uint32_t i = 0; i < size; i++) card2[i] = (uint8_t)(i * 11 + (i >> 22) * 3 + 5);
    sys573_config c;
    memset(&c, 0, sizeof c);
    c.main_flash = g_main; c.main_flash_size = SYS573_MAIN_FLASH_SIZE;
    c.card1 = g_card; c.card1_size = 32u << 20;
    c.card2 = card2; c.card2_size = size;
    c.nvram = g_nvram; c.now_us = clock_us;
    sys573 *s = sys573_create(&c);
    CHECK(s != NULL);
    CHECK(!(sys573_read(s, 0x1F400004u, 4) & (3u << 26)));  /* both cards present */
    for (int page = 0; page < 16; page++) {
        bank(s, 2, page);
        uint32_t a = (uint32_t)page * SYS573_FLASH_PAGE + 0x3FFFFE;
        CHECK(r16(s, 0x1F3FFFFEu) == (uint16_t)(card2[a] | card2[a + 1] << 8));
        CHECK(r16(s, 0x1F000000u) == (uint16_t)(card2[a - 0x3FFFFE] | card2[a - 0x3FFFFD] << 8));
    }
    bank(s, 1, 8);                                    /* past card 1's 32 MB */
    CHECK(r16(s, 0x1F000000u) == 0xFFFF);
    bank(s, 3, 0);                                    /* no device 3 */
    CHECK(r16(s, 0x1F000000u) == 0xFFFF);
    sys573_destroy(s);
    c.card2_size = (64u << 20) + 2;                   /* too large: refused */
    CHECK(sys573_create(&c) == NULL);
    free(card2);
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
    CHECK((r16(s, 0x1F400004u) & 0x08) != 0);                    /* DIP4 off: CD-ROM boot (MAME default is ON = flash) */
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

    /* A glove against the face (VR): the pad cannot pass it, a soft push
     * moves it a little and the motor brings it back, a punch knocks it most
     * of the way in and it comes back out. Left bottom is still driven out. */
    g_now += 1000000;
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM) - 150.0) < 0.01);
    sys573_set_pad_push(s, SYS573_PAD_LEFT_BOTTOM, 140.0, -50.0);      /* a soft push, 10 units in */
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM) - 140.0) < 0.01);
    sys573_set_pad_push(s, SYS573_PAD_LEFT_BOTTOM, 140.0, 0.0);        /* the glove stops there */
    g_now += 500000;                                                   /* held against the motor */
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM) - 140.0) < 0.01);
    sys573_set_pad_push(s, SYS573_PAD_LEFT_BOTTOM, 1000.0, 0.0);       /* let go */
    g_now += 16667;
    {
        double p = sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM);     /* never dropped 15: not a hit */
        CHECK(p > 135.0 && p < 150.0);
    }
    g_now += 500000;
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM) - 150.0) < 0.01);
    sys573_set_pad_push(s, SYS573_PAD_LEFT_BOTTOM, 130.0, -1200.0);    /* a punch: 20 units in one frame */
    CHECK(game_adc_read(s, SYS573_PAD_LEFT_BOTTOM) == 255 - 130);
    sys573_set_pad_push(s, SYS573_PAD_LEFT_BOTTOM, 1000.0, 0.0);       /* the glove is gone */
    g_now += 50000;
    {
        double p = sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM);     /* still flying in */
        CHECK(p < 100.0 && p >= 50.0);
    }
    g_now += 2000000;                                                  /* and the motor brings it back */
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_LEFT_BOTTOM) - 150.0) < 0.01);

    /* The motor runs a pad into its out stop: a small bounce back, then it
     * is pressed home and lies still. Right top: "+" bit 0x08 of byte 2. */
    w16(s, 0x1F640090u, 0x20 | 0x08);
    g_now += 480000;                                                   /* 96 units out, not there yet */
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_RIGHT_TOP) - 146.0) < 0.01);
    g_now += 50000;                                                    /* arrived 30 ms ago: bounced back */
    {
        double p = sys573_pad_position(s, SYS573_PAD_RIGHT_TOP);
        CHECK(p < 149.5 && p > 145.0);                                 /* a couple of units, no more */
    }
    g_now += 1000000;
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_RIGHT_TOP) - 150.0) < 0.01);
    g_now += 1000000;                                                  /* still pressed against the stop */
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_RIGHT_TOP) - 150.0) < 0.01);
    sys573_set_pad_speed(s, 100.0);                                    /* half speed: 1 s for the swing */
    w16(s, 0x1F640090u, 0x20 | 0x10);                                  /* right top "-": drive in */
    g_now += 500000;
    CHECK(fabs(sys573_pad_position(s, SYS573_PAD_RIGHT_TOP) - 100.0) < 0.01);
    sys573_set_pad_speed(s, 200.0);
    g_now += 1000000;
    w16(s, 0x1F640090u, 0x20);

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
/* The marquee display, driven the way the game drives it: per row, 64 dots
 * on bits 3 and 4 clocked by bit 2, then the row number on bits 3-6 and a
 * strobe on bit 0 (with clock pulses inside it that carry no dot). */
static void dm_row(sys573 *s, int row, uint64_t red, uint64_t green) {
    for (int i = 63; i >= 0; i--) {
        uint8_t v = (uint8_t)((((red >> i) & 1) << 3) | (((green >> i) & 1) << 4));
        sys573_write(s, 0x1F600000u, v, 2);
        sys573_write(s, 0x1F600000u, v | 4u, 2);
    }
    uint8_t a = (uint8_t)(4u | ((unsigned)row << 3));
    static const uint8_t k_strobe[7] = { 0, 1, 5, 7, 5, 1, 0 };
    sys573_write(s, 0x1F600000u, a, 2);
    for (int i = 0; i < 7; i++) sys573_write(s, 0x1F600000u, (uint8_t)((a & 0x78u) | k_strobe[i]), 2);
}

static void test_dotmatrix(void) {
    sys573 *s = make(0);
    const sys573_outputs *o = sys573_get_outputs(s);
    CHECK(o->dot_frames == 0);
    for (int row = 0; row < SYS573_DOT_ROWS; row++)
        dm_row(s, row, 0x8000000000000001ull + ((uint64_t)row << 20), 0x00FF00FF00FF00FFull ^ (uint64_t)row);
    CHECK(o->dot_frames == 1);
    for (int row = 0; row < SYS573_DOT_ROWS; row++) {
        CHECK(o->dot_red[row] == 0x8000000000000001ull + ((uint64_t)row << 20));
        CHECK(o->dot_green[row] == (0x00FF00FF00FF00FFull ^ (uint64_t)row));
    }
    /* One row on its own replaces only that row and is not a refresh. */
    dm_row(s, 5, ~0ull, 0);
    CHECK(o->dot_red[5] == ~0ull && o->dot_green[5] == 0);
    CHECK(o->dot_red[4] == 0x8000000000000001ull + (4ull << 20));
    CHECK(o->dot_frames == 1);
    sys573_destroy(s);
}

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


/* ---- cartridge chips through the 0x1F6A0000 lines (no game data) ---- */

static uint16_t g_sec;                               /* current line state */
static void sec(sys573 *s, int bit, int v) {
    g_sec = (uint16_t)(v ? (g_sec | (1u << bit)) : (g_sec & ~(1u << bit)));
    w16(s, 0x1F6A0000u, g_sec);
}
static int in1_bit(sys573 *s, int bit) {
    return (int)((sys573_read(s, 0x1F400004u, 4) >> bit) & 1u);
}

/* DS2401 1-wire: d4 drives the line low when set; IN1 bit 14 reads it. */
static void ow_low(sys573 *s, uint64_t us) { sec(s, 4, 1); g_now += us; }
static void ow_release(sys573 *s, uint64_t us) { sec(s, 4, 0); g_now += us; }

static void test_ds2401(void) {
    static const uint8_t id[8] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x01 };
    sys573_config c;
    memset(&c, 0, sizeof c);
    c.main_flash = g_main; c.main_flash_size = SYS573_MAIN_FLASH_SIZE;
    c.nvram = g_nvram; c.now_us = clock_us; c.cart_id = id;
    g_now = 0; g_sec = 0;
    sys573 *s = sys573_create(&c);
    w16(s, 0x1F6A0000u, 0);

    ow_low(s, 500);                                   /* reset pulse */
    ow_release(s, 60);
    CHECK(in1_bit(s, 14) == 0);                       /* presence pulse */
    g_now += 200;
    CHECK(in1_bit(s, 14) == 1);

    for (int i = 0; i < 8; i++) {                     /* READ ROM 0x33, LSB first */
        if ((0x33 >> i) & 1) { ow_low(s, 5); ow_release(s, 70); }
        else                 { ow_low(s, 70); ow_release(s, 5); }
    }
    uint8_t got[8] = { 0 };
    for (int b = 0; b < 64; b++) {                    /* read slots */
        ow_low(s, 2);
        ow_release(s, 8);
        if (in1_bit(s, 14)) got[b / 8] |= (uint8_t)(1u << (b % 8));
        g_now += 60;
    }
    for (int i = 0; i < 8; i++) CHECK(got[i] == id[7 - i]);  /* last byte first */
    sys573_destroy(s);
}

/* X76F041 two-wire: d0 SDA, d1 SCL, d2 CS (low = selected); IN1 bit 18 reads SDA. */
static void x_start(sys573 *s) { sec(s, 1, 0); sec(s, 0, 1); sec(s, 1, 1); sec(s, 0, 0); sec(s, 1, 0); }
static void x_send(sys573 *s, int byte) {
    for (int i = 7; i >= 0; i--) { sec(s, 0, (byte >> i) & 1); sec(s, 1, 1); sec(s, 1, 0); }
    sec(s, 0, 1); sec(s, 1, 1); sec(s, 1, 0);         /* acknowledge clock */
}
static int x_recv(sys573 *s) {
    int v = 0;
    for (int i = 0; i < 8; i++) { sec(s, 1, 1); v = (v << 1) | in1_bit(s, 18); sec(s, 1, 0); }
    sec(s, 0, 0); sec(s, 1, 1); sec(s, 1, 0);         /* master acknowledge */
    return v;
}

static void test_x76f041(void) {
    static uint8_t img[SYS573_CART_EEPROM_SIZE];
    memset(img, 0, sizeof img);
    img[0] = 0x19; img[1] = 0x55; img[2] = 0xAA; img[3] = 0x55;   /* response to reset */
    for (int i = 0; i < 8; i++) img[12 + i] = (uint8_t)(0xA0 + i);  /* read password */
    img[28] = 0x44;                                   /* BCR1 low nibble: Y = reads need the password */
    memcpy(img + 36, "GQ918EAA", 8);                  /* first data bytes */
    sys573_config c;
    memset(&c, 0, sizeof c);
    c.main_flash = g_main; c.main_flash_size = SYS573_MAIN_FLASH_SIZE;
    c.nvram = g_nvram; c.now_us = clock_us;
    c.cart_eeprom = img; c.cart_eeprom_size = sizeof img;
    g_now = 0; g_sec = 0;
    sys573 *s = sys573_create(&c);
    w16(s, 0x1F6A0000u, 0);                           /* CS low: selected */

    /* Read block 0 with the read password. Ack polling is a START then 0xC0,
     * repeated until the device acknowledges; the START also resets the byte
     * counter, so data starts at the address sent. */
    x_start(s);
    x_send(s, 0x20);                                  /* READ, blocks 0-1 */
    x_send(s, 0x00);                                  /* address 0 */
    for (int i = 0; i < 8; i++) x_send(s, 0xA0 + i);
    x_start(s);                                       /* ack polling: START, 0xC0 */
    x_send(s, 0xC0);                                  /* verify: password OK */
    char got[9] = { 0 };
    for (int i = 0; i < 8; i++) got[i] = (char)x_recv(s);
    CHECK(strcmp(got, "GQ918EAA") == 0);

    /* Wrong password: the device NAKs (SDA stays high) and gives no data. */
    sec(s, 0, 0); sec(s, 1, 1); sec(s, 0, 1); sec(s, 1, 0);   /* stop */
    x_start(s);
    x_send(s, 0x20);
    x_send(s, 0x00);
    for (int i = 0; i < 8; i++) x_send(s, 0x00);
    x_start(s);
    for (int i = 7; i >= 0; i--) { sec(s, 0, (0xC0 >> i) & 1); sec(s, 1, 1); sec(s, 1, 0); }
    sec(s, 0, 1); sec(s, 1, 1);
    CHECK(in1_bit(s, 18) == 1);                       /* NAK */
    sec(s, 1, 0);

    uint8_t saved[SYS573_CART_EEPROM_SIZE];
    sys573_save_cartridge(s, saved);
    CHECK(memcmp(saved, img, sizeof img) == 0);
    sys573_destroy(s);
}

int main(void) {
    g_main = (uint8_t *)malloc(SYS573_MAIN_FLASH_SIZE);
    g_card = (uint8_t *)malloc(32u << 20);
    for (uint32_t i = 0; i < SYS573_MAIN_FLASH_SIZE; i++) g_main[i] = (uint8_t)(i * 7 + (i >> 22));
    for (uint32_t i = 0; i < (32u << 20); i++) g_card[i] = (uint8_t)(i * 13 + (i >> 22) + 1);

    test_bank_switching();
    test_card2();
    test_h8();
    test_flash_id();
    test_inputs();
    test_pads_and_adc();
    test_lamps();
    test_misc_outputs();
    test_dotmatrix();
    test_rtc();
    test_ds2401();
    test_x76f041();

    free(g_main); free(g_card);
    if (g_fail) { printf("%d check(s) failed\n", g_fail); return 1; }
    printf("all runtime573 tests passed\n");
    return 0;
}
