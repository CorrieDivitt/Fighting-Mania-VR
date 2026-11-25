/* sys573.h - Konami System 573 hardware outside the PS1 chipset.
 *
 * Models the devices Fighting Mania (GQ918) and Punch Mania 2 (GQA09) use in the PS1 Expansion 1
 * region, physical 0x1F000000-0x1F7FFFFF. A host runtime (PSXRecomp fork)
 * forwards every access in that range to sys573_read()/sys573_write().
 *
 * The library owns no game data: the caller passes the flash images from the
 * user's own dump and an NVRAM buffer it persists itself.
 */
#ifndef SYS573_H
#define SYS573_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SYS573_EXP1_BASE       0x1F000000u
#define SYS573_EXP1_END        0x1F7FFFFFu
#define SYS573_FLASH_PAGE      0x00400000u   /* 4 MB window at 0x1F000000 */
#define SYS573_MAIN_FLASH_SIZE 0x01000000u   /* 16 MB onboard (MAIN_xx.DAT) */
#define SYS573_CARD_MAX_SIZE   0x04000000u   /* 64 MB per PC card slot      */
#define SYS573_NVRAM_SIZE      0x2000u       /* M48T58: 8 KB incl. clock    */

/* Buttons for sys573_set_buttons(): 1 = held. */
enum {
    SYS573_BTN_SELECT_L   = 1u << 0,
    SYS573_BTN_SELECT_R   = 1u << 1,
    SYS573_BTN_START      = 1u << 2,
    SYS573_BTN_TEST       = 1u << 3,
    SYS573_BTN_SERVICE    = 1u << 4,
    SYS573_BTN_COIN       = 1u << 5,
    SYS573_BTN_SKIP_CHECK = 1u << 6
};

/* Pads, in the order the game uses everywhere (and the ADC channel number). */
enum {
    SYS573_PAD_LEFT_TOP = 0,
    SYS573_PAD_LEFT_MIDDLE,
    SYS573_PAD_LEFT_BOTTOM,
    SYS573_PAD_RIGHT_TOP,
    SYS573_PAD_RIGHT_MIDDLE,
    SYS573_PAD_RIGHT_BOTTOM,
    SYS573_PAD_COUNT
};

/* Marquee dot-matrix display. */
#define SYS573_DOT_ROWS 16
#define SYS573_DOT_COLS 64

/* Lamp bits for sys573_outputs.lamps: 1 = lit. Pad lamps use bit = pad index. */
enum {
    SYS573_LAMP_START  = 1u << 6,
    SYS573_LAMP_SELECT = 1u << 7
};

typedef struct sys573_config {
    const uint8_t *main_flash;   /* MAIN_xx.DAT, SYS573_MAIN_FLASH_SIZE bytes */
    uint32_t       main_flash_size;
    const uint8_t *card1;        /* SOUND_xx.DAT, or NULL for no card */
    uint32_t       card1_size;
    /* PC card slot 2, or NULL for none. Punch Mania 2 (GQA09) has Konami's
     * dual PC card adapter here (PWB0000085455: two 32 MB cards, slots 3 and
     * 4), which the game sees as one flat 64 MB space: CARD2.DAT. */
    const uint8_t *card2;
    uint32_t       card2_size;
    uint8_t       *nvram;        /* SYS573_NVRAM_SIZE bytes, caller-owned */
    /* Guest time in microseconds; drives the pad motor model and the 1-wire
     * timing of the DS2401. Must be monotonic. */
    uint64_t (*now_us)(void *user);
    void      *user;
    /* DIP switches 1-4, bit n set = switch n+1 ON. DIP 2 ON selects the
     * game's built-in pad simulation; DIP 4 ON boots from flash, OFF from
     * CD-ROM (MAME ksys573 "Start Up Device", default ON = Flash ROM). */
    uint8_t    dip_on;
    /* Security cartridge (GX700-PWB(J)): the X76F041 image (548 bytes, the
     * gqXXXxxx.u1 file) and the DS2401 serial number (8 bytes, .u6). Either
     * may be NULL: a blank EEPROM fails the game's cartridge check. */
    const uint8_t *cart_eeprom;
    uint32_t       cart_eeprom_size;
    const uint8_t *cart_id;
    /* H8/3644 microcontroller (18E) start-up answer. Its firmware is not
     * dumped; MAME models it as this per-BIOS table (h8a01.bin for 700A01,
     * h8b01.bin for 700B01, 64 bytes): OUT0 bit 8 rising edges step through
     * it and IN1 bits 4-7 read the low nibble of the current byte. NULL
     * reads 0, and the BIOS GX700 CHECK then marks 18E BAD. */
    const uint8_t *h8_response;
    uint32_t       h8_response_size;
    /* Optional log sink for unexpected accesses. */
    void (*log)(void *user, const char *msg);
} sys573_config;

typedef struct sys573_outputs {
    uint8_t  lamps;                     /* bit = pad index, plus START/SELECT */
    int8_t   motor[SYS573_PAD_COUNT];   /* +1 driving out, -1 in, 0 off */
    uint16_t seg7;                      /* raw I/O board 7-segment word */
    uint8_t  dotmatrix_last;            /* last byte written to 0x1F600000 */
    uint32_t dotmatrix_writes;
    /* The marquee's dot-matrix display as the game last loaded it: 16 rows
     * of 64 two-colour LEDs. Per row, bit 63 is the first dot the game sent
     * (taken as the left end) and bit 0 the last. A dot lit in both is
     * orange. dot_frames counts complete refreshes (row 15 loaded). */
    uint64_t dot_red[SYS573_DOT_ROWS];
    uint64_t dot_green[SYS573_DOT_ROWS];
    uint32_t dot_frames;
    uint32_t watchdog_kicks;
    uint8_t  io_out[4];                 /* raw I/O board output bytes 0-3 */
} sys573_outputs;

typedef struct sys573 sys573;

/* Allocates and resets a machine. Returns NULL on bad config. */
sys573 *sys573_create(const sys573_config *cfg);
void    sys573_destroy(sys573 *s);
void    sys573_reset(sys573 *s);

/* 1 if phys is in the Expansion 1 region this library serves. */
int      sys573_handles(uint32_t phys);
/* size is 1, 2 or 4 bytes; phys must be naturally aligned. */
uint32_t sys573_read(sys573 *s, uint32_t phys, int size);
void     sys573_write(sys573 *s, uint32_t phys, uint32_t value, int size);

void sys573_set_buttons(sys573 *s, uint32_t buttons);
/* Holds a pad at rest while pressed, as a punch does (MAME's model). */
void sys573_set_pad_pressed(sys573 *s, int pad, int pressed);
/* Something pushing on a pad's face (a glove, in VR). The pad cannot be
 * further out than `limit` (game units, 50 = rest .. 150 = fully out; 150 or
 * more = nothing in the way), and while it is held back it moves at
 * `velocity` units per second (negative = being pushed in). When the push
 * ends the pad keeps that speed, loses it over about a tenth of a second,
 * bounces a little if it reaches its rest stop, and the motor takes over
 * again. Call it again whenever the push changes. The game sees the result
 * through the ADC like any other pad movement: a drop of more than 15 units
 * between two of its samples, or a pad pushed back past 65% of its travel,
 * is a hit; a slow, short push is not. */
void sys573_set_pad_push(sys573 *s, int pad, double limit, double velocity);
/* How fast the motors swing the pads, in game units per second (the whole
 * swing is 100 units). Default 200, MAME's value, which is not measured from
 * a real cabinet. Ignored outside 20..2000. A pad that the motor runs into
 * its out stop bounces back a couple of units before it is pressed home. */
void sys573_set_pad_speed(sys573 *s, double units_per_second);
/* Current pad position in game units: 50 = rest, 150 = fully out. */
double sys573_pad_position(sys573 *s, int pad);

const sys573_outputs *sys573_get_outputs(const sys573 *s);

/* Current cartridge EEPROM contents (548 bytes), for the host to persist if
 * the game writes to it. */
#define SYS573_CART_EEPROM_SIZE 548u
void sys573_save_cartridge(const sys573 *s, uint8_t out[SYS573_CART_EEPROM_SIZE]);

#ifdef __cplusplus
}
#endif

#endif
