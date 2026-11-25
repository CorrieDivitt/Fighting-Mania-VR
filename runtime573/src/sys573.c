/* sys573.c - Konami System 573 Expansion 1 devices for Fighting Mania.
 *
 * Register layout follows MAME src/mame/konami/ksys573.cpp and the game's own
 * code (see docs/handoff.md, "Static analysis of the main program").
 */
#include "sys573.h"
#include "adc0838.h"
#include "ds2401.h"
#include "x76f041.h"

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>

/* ---------------------------------------------------------------- flash */

enum { FL_READ, FL_UNLOCK1, FL_UNLOCK2, FL_AUTOSELECT, FL_PROGRAM,
       FL_ERASE1, FL_ERASE2, FL_ERASE3 };

/* Two 8-bit 29F016A chips per 16-bit word (low byte and high byte), as on
 * the board. MAME's onboard chips answer Fujitsu 0x04 / 0xAD; the game
 * accepts that (flash_read_id, 0x801191CC). */
#define FLASH_MFR 0x04u
#define FLASH_DEV 0xADu

typedef struct flash_dev {
    const uint8_t *data;
    uint32_t size;
    int state;
    uint32_t ignored_writes;   /* program/erase attempts, not applied */
} flash_dev;

/* --------------------------------------------------------------- M48T58 */

#define RTC_CONTROL 0x1FF8u
#define RTC_W_BIT   0x80u
#define RTC_R_BIT   0x40u

/* -------------------------------------------------------------- machine */

#define PAD_REST     50.0
#define PAD_OUT      150.0
#define PAD_SPEED    200.0   /* units per second, MAME's value (not measured); sys573_set_pad_speed */
/* A pad something is pushing on (sys573_set_pad_push). None of these are
 * measured from a real cabinet. */
#define PAD_NO_LIMIT   1.0e9
#define PAD_KNOCK_TAU  0.080   /* s: a knocked pad loses the punch's speed over about this long */
#define PAD_BOUNCE     0.30    /* share of its speed a pad keeps when it hits the rest stop */
#define PAD_BOUNCE_OUT 0.60    /* and the out stop: with the motor still pushing, about 2 units of bounce */
#define PAD_BOUNCE_AWAY 1.0    /* units a pad must have been clear of a stop to bounce on it */
#define PAD_BOUNCE_MIN 60.0    /* units/s: slower than this it just stops */
#define PAD_STEP       0.002   /* s: integration step while a pad is disturbed */
#define PAD_MAX_DT     0.250   /* s: longest stretch integrated in steps */

struct sys573 {
    sys573_config cfg;
    uint16_t control;        /* 0x1F500000 */
    uint16_t security;       /* 0x1F6A0000 last write */
    uint32_t buttons;
    flash_dev flash[3];      /* 0 onboard, 1 card slot 1, 2 card slot 2 */
    adc0838 adc;
    x76f041 eeprom;
    ds2401 serial;
    /* pads */
    double pad_pos[SYS573_PAD_COUNT];
    double pad_knock[SYS573_PAD_COUNT];     /* speed a push left it with, on top of the motor's (units/s) */
    double pad_limit[SYS573_PAD_COUNT];     /* something in the way: no further out than this */
    double pad_push_vel[SYS573_PAD_COUNT];  /* and how fast that something is moving (units/s) */
    /* dot matrix: last port value and the 64-dot shift registers */
    uint8_t dm_prev;
    uint64_t dm_red, dm_green;
    int pad_off_rest[SYS573_PAD_COUNT];     /* has been clear of the rest stop / the out stop */
    int pad_off_out[SYS573_PAD_COUNT];
    double pad_speed;                       /* motor speed, units/s */
    int pad_pressed[SYS573_PAD_COUNT];
    uint64_t pad_last_us;
    /* rtc */
    int64_t rtc_offset_s;    /* guest clock = host clock + offset */
    int rtc_frozen;          /* R or W bit set: registers hold */
    sys573_outputs out;
    uint32_t log_count;
    /* H8 start-up answer (MAME ksys573 h8_clk_w / h8_dN_r) */
    uint32_t h8_index;
    int h8_clk;
};

static void s573_log(sys573 *s, const char *fmt, uint32_t a, uint32_t b) {
    char buf[160];
    if (!s->cfg.log || s->log_count > 200) return;
    s->log_count++;
    snprintf(buf, sizeof buf, fmt, (unsigned)a, (unsigned)b);
    s->cfg.log(s->cfg.user, buf);
}

static uint64_t now_us(sys573 *s) {
    return s->cfg.now_us ? s->cfg.now_us(s->cfg.user) : 0;
}

/* ----------------------------------------------------------- pad model */

/* Motor bits per pad on the I/O board: output byte (2 = 0x90, 3 = 0x98),
 * "+" (out) bit and "-" (in) bit. Taken from the game's pad table at
 * 0x8013C0E0 and matching MAME's output wiring. */
static const struct { uint8_t byte, plus, minus; } k_motor[SYS573_PAD_COUNT] = {
    { 2, 0x80, 0x01 },  /* left top */
    { 2, 0x40, 0x02 },  /* left middle */
    { 2, 0x20, 0x04 },  /* left bottom */
    { 2, 0x08, 0x10 },  /* right top */
    { 3, 0x01, 0x08 },  /* right middle */
    { 3, 0x02, 0x04 },  /* right bottom */
};

/* Lamp bits in output byte 1 (0x88); a lamp is lit when its bit is 0. */
static const uint8_t k_lamp_bit[SYS573_PAD_COUNT] = { 0x20, 0x02, 0x40, 0x08, 0x10, 0x04 };
#define LAMP_BIT_START  0x01
#define LAMP_BIT_SELECT 0x80

/* One pad over `time` seconds while it is pushed, knocked or bouncing: the
 * motor's speed plus what a push or a stop left it with, which dies away; a
 * bounce off either end stop; and never further out than whatever is in the
 * way. A pad bounces on a stop only after it has been clear of it, so one
 * that the motor is holding against a stop lies still. */
static void pad_disturbed(sys573 *s, int i, double drive, double time, double *pos, double *knock) {
    double p = *pos, k = *knock;
    double left = time > PAD_MAX_DT ? PAD_MAX_DT : time;
    for (;;) {
        double h = left > PAD_STEP ? PAD_STEP : left;
        if (h > 0.0) {
            double decay = exp(-h / PAD_KNOCK_TAU);
            p += drive * h + k * PAD_KNOCK_TAU * (1.0 - decay);
            k *= decay;
            if (fabs(k) < 1.0) k = 0.0;
        }
        if (p > PAD_REST + PAD_BOUNCE_AWAY) s->pad_off_rest[i] = 1;
        if (p < PAD_OUT - PAD_BOUNCE_AWAY) s->pad_off_out[i] = 1;
        if (p <= PAD_REST) {
            double v = drive + k;
            p = PAD_REST;
            if (s->pad_off_rest[i] && v < -PAD_BOUNCE_MIN) k = -v * PAD_BOUNCE - drive;
            else if (k < 0.0) k = 0.0;
            s->pad_off_rest[i] = 0;
        }
        if (p >= PAD_OUT) {
            double v = drive + k;
            p = PAD_OUT;
            if (s->pad_off_out[i] && v > PAD_BOUNCE_MIN) k = -v * PAD_BOUNCE_OUT - drive;
            else if (k > 0.0) k = 0.0;
            s->pad_off_out[i] = 0;
        }
        if (p > s->pad_limit[i]) {
            p = s->pad_limit[i] < PAD_REST ? PAD_REST : s->pad_limit[i];
            if (k > s->pad_push_vel[i] - drive) k = s->pad_push_vel[i] - drive;
        }
        left -= h;
        if (left <= 0.0) break;
    }
    if (time > PAD_MAX_DT) {            /* a long gap: the knock is spent, the motor does the rest */
        k = 0.0;
        p += drive * (time - PAD_MAX_DT);
        if (p <= PAD_REST) { p = PAD_REST; s->pad_off_rest[i] = 0; }
        if (p >= PAD_OUT) { p = PAD_OUT; s->pad_off_out[i] = 0; }
        if (p > s->pad_limit[i]) p = s->pad_limit[i] < PAD_REST ? PAD_REST : s->pad_limit[i];
    }
    *pos = p;
    *knock = k;
}

static void pads_update(sys573 *s) {
    uint64_t t = now_us(s);
    double dt = (t > s->pad_last_us) ? (double)(t - s->pad_last_us) / 1e6 : 0.0;
    s->pad_last_us = t;
    for (int i = 0; i < SYS573_PAD_COUNT; i++) {
        if (s->pad_pressed[i]) {
            s->pad_pos[i] = PAD_REST;
            s->pad_knock[i] = 0.0;
            s->pad_off_rest[i] = 0; s->pad_off_out[i] = 1;
            continue;
        }
        double drive = s->pad_speed * s->out.motor[i];
        double p = s->pad_pos[i], k = s->pad_knock[i];
        if (k == 0.0 && s->pad_limit[i] >= PAD_OUT) {
            /* Undisturbed: the motor alone at a steady speed, as in MAME, up
             * to the moment it runs the pad into its out stop. */
            double p0 = p;
            p = p0 + drive * dt;
            if (p0 < PAD_OUT - PAD_BOUNCE_AWAY) s->pad_off_out[i] = 1;
            if (p > PAD_REST + PAD_BOUNCE_AWAY) s->pad_off_rest[i] = 1;
            if (p <= PAD_REST) { p = PAD_REST; s->pad_off_rest[i] = 0; }
            if (p >= PAD_OUT) {
                double after = drive > 0.0 ? dt - (PAD_OUT - p0) / drive : 0.0;   /* time left after arriving */
                p = PAD_OUT;
                if (s->pad_off_out[i] && drive > PAD_BOUNCE_MIN) {
                    /* It arrives at speed: a small bounce back off the stop,
                     * then the motor presses it home. */
                    s->pad_off_out[i] = 0;
                    k = -drive * PAD_BOUNCE_OUT - drive;
                    pad_disturbed(s, i, drive, after > 0.0 ? after : 0.0, &p, &k);
                }
                s->pad_off_out[i] = p < PAD_OUT - PAD_BOUNCE_AWAY;
            }
        } else {
            pad_disturbed(s, i, drive, dt, &p, &k);
        }
        s->pad_pos[i] = p;
        s->pad_knock[i] = k;
    }
}

static void decode_motors(sys573 *s) {
    for (int i = 0; i < SYS573_PAD_COUNT; i++) {
        uint8_t b = s->out.io_out[k_motor[i].byte];
        int plus = (b & k_motor[i].plus) != 0;
        int minus = (b & k_motor[i].minus) != 0;
        s->out.motor[i] = (int8_t)(plus && !minus ? 1 : (minus && !plus ? -1 : 0));
    }
}

static void decode_lamps(sys573 *s) {
    uint8_t b = s->out.io_out[1];
    uint8_t lamps = 0;
    for (int i = 0; i < SYS573_PAD_COUNT; i++)
        if (!(b & k_lamp_bit[i])) lamps |= (uint8_t)(1u << i);
    if (!(b & LAMP_BIT_START))  lamps |= SYS573_LAMP_START;
    if (!(b & LAMP_BIT_SELECT)) lamps |= SYS573_LAMP_SELECT;
    s->out.lamps = lamps;
}

/* ADC0838 conversion for a channel: the cartridge reads 255 - position. */
static uint8_t adc_sample(void *user, int ch) {
    sys573 *s = (sys573 *)user;
    if (ch >= SYS573_PAD_COUNT) return 0;
    pads_update(s);
    int v = (int)(255.0 - s->pad_pos[ch]);
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

/* ---------------------------------------------------------- dot matrix */

/* The marquee display hangs off one output port, 0x1F600000, which the game
 * bit-bangs (dotmatrix_write, 0x8006B2E4, once a frame). From that routine:
 *   bit 2      shift clock: a dot is taken on its rising edge
 *   bit 3, 4   the dot being shifted in: red, green (both = orange). Which of
 *              the two is red is inferred: the test screen shows RED, GREEN,
 *              ORANGE in that order and the colour codes are 1, 2, 3.
 *   bits 3-6   after the 64 dots of a row: that row's number, 0-15
 *   bit 0      row strobe: on its rising edge the 64 dots go to that row
 *   bit 1      pulsed inside the strobe (taken as output enable; not needed)
 *   bit 7      flips once per refresh (not needed)
 * Rows are sent top first. The clock is also pulsed while the strobe is high;
 * those pulses carry no dot. */
#define DM_STROBE 0x01u
#define DM_CLOCK  0x04u
#define DM_RED    0x08u
#define DM_GREEN  0x10u

static void dotmatrix_port(sys573 *s, uint8_t v) {
    uint8_t rose = (uint8_t)(v & (uint8_t)~s->dm_prev);
    s->dm_prev = v;
    if ((rose & DM_CLOCK) && !(v & DM_STROBE)) {
        s->dm_red = (s->dm_red << 1) | ((v & DM_RED) ? 1u : 0u);
        s->dm_green = (s->dm_green << 1) | ((v & DM_GREEN) ? 1u : 0u);
    }
    if (rose & DM_STROBE) {
        int row = (v >> 3) & 15;
        s->out.dot_red[row] = s->dm_red;
        s->out.dot_green[row] = s->dm_green;
        if (row == SYS573_DOT_ROWS - 1) s->out.dot_frames++;
    }
}

/* --------------------------------------------------------------- flash */

static flash_dev *cur_flash(sys573 *s, uint32_t *page) {
    uint32_t bank = s->control & 0x3Fu;
    *page = bank & 0x0Fu;
    return &s->flash[(bank >> 4) & 3u];   /* device 3 does not exist */
}

static uint16_t flash_read16(sys573 *s, uint32_t off) {
    uint32_t page;
    if (((s->control >> 4) & 3u) == 3u) return 0xFFFF;
    flash_dev *f = cur_flash(s, &page);
    if (f->state == FL_AUTOSELECT) {
        uint32_t chip_addr = (off >> 1) & 0xFFu;
        uint8_t v = chip_addr == 0 ? FLASH_MFR : (chip_addr == 1 ? FLASH_DEV : 0);
        return (uint16_t)(v | (v << 8));
    }
    uint32_t a = page * SYS573_FLASH_PAGE + off;
    if (!f->data || a + 2 > f->size) return 0xFFFF;   /* no chip there */
    return (uint16_t)(f->data[a] | (f->data[a + 1] << 8));
}

static void flash_write16(sys573 *s, uint32_t off, uint16_t v) {
    uint32_t page;
    if (((s->control >> 4) & 3u) == 3u) return;
    flash_dev *f = cur_flash(s, &page);
    uint8_t cmd = (uint8_t)v;                 /* both chips get the same */
    uint32_t chip_addr = (off >> 1) & 0x7FFu;

    if (cmd == 0xF0 || cmd == 0xFF) {         /* AMD / Intel reset */
        f->state = FL_READ;
        return;
    }
    switch (f->state) {
    case FL_READ:
    case FL_AUTOSELECT:
        if (cmd == 0xAA && chip_addr == 0x555) f->state = FL_UNLOCK1;
        else if (cmd == 0x90) f->state = FL_AUTOSELECT;    /* Intel style */
        else s573_log(s, "flash: write %04x at window+%x ignored", v, off);
        break;
    case FL_UNLOCK1:
        f->state = (cmd == 0x55 && chip_addr == 0x2AA) ? FL_UNLOCK2 : FL_READ;
        break;
    case FL_UNLOCK2:
        if (chip_addr != 0x555) { f->state = FL_READ; break; }
        if (cmd == 0x90) f->state = FL_AUTOSELECT;
        else if (cmd == 0xA0) f->state = FL_PROGRAM;
        else if (cmd == 0x80) f->state = FL_ERASE1;
        else f->state = FL_READ;
        break;
    case FL_PROGRAM:
        f->ignored_writes++;
        s573_log(s, "flash: program %04x at window+%x not applied", v, off);
        f->state = FL_READ;
        break;
    case FL_ERASE1:
        f->state = (cmd == 0xAA) ? FL_ERASE2 : FL_READ;
        break;
    case FL_ERASE2:
        f->state = (cmd == 0x55) ? FL_ERASE3 : FL_READ;
        break;
    case FL_ERASE3:
        f->ignored_writes++;
        s573_log(s, "flash: erase command %02x at window+%x not applied", cmd, off);
        f->state = FL_READ;
        break;
    }
}

/* -------------------------------------------------------------- M48T58 */

static uint8_t bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static int unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

static void rtc_latch(sys573 *s) {
    /* Copy the guest clock into the clock registers 0x1FF9-0x1FFF. */
    time_t t = time(NULL) + (time_t)s->rtc_offset_s;
    struct tm tmv;
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    uint8_t *n = s->cfg.nvram;
    n[0x1FF9] = (uint8_t)((n[0x1FF9] & 0x80) | bcd(tmv.tm_sec));
    n[0x1FFA] = bcd(tmv.tm_min);
    n[0x1FFB] = bcd(tmv.tm_hour);
    n[0x1FFC] = (uint8_t)((n[0x1FFC] & 0xF8) | (tmv.tm_wday + 1));
    n[0x1FFD] = bcd(tmv.tm_mday);
    n[0x1FFE] = bcd(tmv.tm_mon + 1);
    n[0x1FFF] = bcd(tmv.tm_year % 100);
}

static void rtc_store(sys573 *s) {
    /* The game set the clock: keep the difference from host time. */
    uint8_t *n = s->cfg.nvram;
    struct tm tmv;
    memset(&tmv, 0, sizeof tmv);
    tmv.tm_sec = unbcd(n[0x1FF9] & 0x7F);
    tmv.tm_min = unbcd(n[0x1FFA] & 0x7F);
    tmv.tm_hour = unbcd(n[0x1FFB] & 0x3F);
    tmv.tm_mday = unbcd(n[0x1FFD] & 0x3F);
    tmv.tm_mon = unbcd(n[0x1FFE] & 0x1F) - 1;
    tmv.tm_year = unbcd(n[0x1FFF]) + 100;     /* 2000-2099 */
#if defined(_WIN32)
    time_t guest = _mkgmtime(&tmv);
#else
    time_t guest = timegm(&tmv);
#endif
    s->rtc_offset_s = (int64_t)guest - (int64_t)time(NULL);
}

static uint8_t rtc_read(sys573 *s, uint32_t off) {
    if (off >= 0x1FF9 && !s->rtc_frozen) rtc_latch(s);
    return s->cfg.nvram[off];
}

static void rtc_write(sys573 *s, uint32_t off, uint8_t v) {
    if (off == RTC_CONTROL) {
        int was_w = (s->cfg.nvram[off] & RTC_W_BIT) != 0;
        if ((v & (RTC_W_BIT | RTC_R_BIT)) && !s->rtc_frozen) rtc_latch(s);
        s->rtc_frozen = (v & (RTC_W_BIT | RTC_R_BIT)) != 0;
        s->cfg.nvram[off] = v;
        if (was_w && !(v & RTC_W_BIT)) rtc_store(s);
        return;
    }
    s->cfg.nvram[off] = v;
}

/* ---------------------------------------------------------- input ports */

static uint32_t in1(sys573 *s) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++)                       /* DIP: 0 = ON */
        if (!(s->cfg.dip_on & (1u << i))) v |= 1u << i;
    if (s->cfg.h8_response && s->cfg.h8_response_size)
        v |= (uint32_t)(s->cfg.h8_response[s->h8_index] & 0x0Fu) << 4;   /* H8 d0-d3 */
    if (adc0838_do(&s->adc))   v |= 1u << 8;
    if (adc0838_sars(&s->adc)) v |= 1u << 9;
    v |= 1u << 12;                                    /* "Network?" off */
    if (ds2401_read(&s->serial, now_us(s))) v |= 1u << 14;
    if (x76f041_read_sda(&s->eeprom))       v |= 1u << 18;
    if (!(s->buttons & SYS573_BTN_COIN)) v |= 1u << 24;
    v |= 1u << 25;                                    /* coin 2 unused */
    if (!s->flash[1].data) v |= 1u << 26;             /* card detect: 0 = present */
    if (!s->flash[2].data) v |= 1u << 27;
    if (!(s->buttons & SYS573_BTN_SERVICE)) v |= 1u << 28;
    return v;
}

static uint16_t in2(sys573 *s) {
    uint16_t v = 0xFFFF;                              /* all active low */
    if (s->buttons & SYS573_BTN_SELECT_L)   v = (uint16_t)(v & ~(1u << 0));
    if (s->buttons & SYS573_BTN_SELECT_R)   v = (uint16_t)(v & ~(1u << 1));
    if (s->buttons & SYS573_BTN_SKIP_CHECK) v = (uint16_t)(v & ~(1u << 13));
    if (s->buttons & SYS573_BTN_START)      v = (uint16_t)(v & ~(1u << 15));
    return v;
}

static uint32_t in3(sys573 *s) {
    uint32_t v = 0x0F000F00u;                         /* defined bits idle high */
    if (s->buttons & SYS573_BTN_TEST) v &= ~(1u << 10);
    return v;
}

/* 16-bit view of 0x1F400000-0x1F40000F. */
static uint16_t ports_read16(sys573 *s, uint32_t off) {
    switch (off & 0xE) {
    case 0x0: case 0x2: return 0xFFFF;                /* IN0 unused */
    case 0x4: return (uint16_t)in1(s);
    case 0x6: return (uint16_t)(in1(s) >> 16);
    case 0x8: return in2(s);
    case 0xA: return 0;                               /* JVS reply buffer */
    case 0xC: return (uint16_t)in3(s);
    default:  return (uint16_t)(in3(s) >> 16);
    }
}

/* ------------------------------------------------- security cartridge */

static void security_write(sys573 *s, uint16_t v) {
    s->security = v;
    /* Lines in MAME's order (d0 first), each device after the X76F041 on a
     * shared line, as MAME's GX700-PWB(J) cartridge wires them:
     *   d0 X76F041 SDA + ADC0838 CS     d1 X76F041 SCL + ADC0838 CLK
     *   d2 X76F041 CS                   d3 X76F041 RST
     *   d4 DS2401 (inverted)            d5 ADC0838 DI */
    x76f041_write_sda(&s->eeprom, v & 1);
    adc0838_cs(&s->adc, v & 1);
    x76f041_write_scl(&s->eeprom, (v >> 1) & 1);
    adc0838_clk(&s->adc, (v >> 1) & 1);
    x76f041_write_cs(&s->eeprom, (v >> 2) & 1);
    x76f041_write_rst(&s->eeprom, (v >> 3) & 1);
    ds2401_write(&s->serial, now_us(s), !((v >> 4) & 1));
    adc0838_di(&s->adc, (v >> 5) & 1);
}

/* ----------------------------------------------------- 16-bit dispatch */

static uint16_t read16(sys573 *s, uint32_t phys) {
    if (phys < 0x1F400000u) return flash_read16(s, phys - 0x1F000000u);
    if (phys < 0x1F400010u) return ports_read16(s, phys - 0x1F400000u);
    if (phys == 0x1F500000u) return s->control;
    if (phys >= 0x1F620000u && phys < 0x1F624000u) {
        uint32_t off = phys - 0x1F620000u;
        return (off & 1u) ? 0 : rtc_read(s, off >> 1);
    }
    if (phys == 0x1F6A0000u) return s->security;
    /* I/O board reads, JVS, 0x1F520000 and unmapped: MAME returns 0. */
    return 0;
}

static void write16(sys573 *s, uint32_t phys, uint16_t v) {
    if (phys < 0x1F400000u) { flash_write16(s, phys - 0x1F000000u, v); return; }
    if (phys == 0x1F400000u) {
        /* OUT0: bits 0-2 ADC0834 (not fitted on this game), bit 8 H8 clock.
         * A rising edge steps the H8 answer, holding on the last byte. */
        int clk = (v >> 8) & 1;
        if (clk != s->h8_clk) {
            if (clk && s->h8_index + 1 < s->cfg.h8_response_size) s->h8_index++;
            s->h8_clk = clk;
        }
        return;
    }
    if (phys < 0x1F400010u) return;                   /* OUT0 high half, IN ports */
    if (phys == 0x1F500000u) { s->control = v; return; }
    if (phys == 0x1F560000u) return;                  /* ATAPI reset */
    if (phys == 0x1F5C0000u) { s->out.watchdog_kicks++; return; }
    if (phys == 0x1F600000u) {
        s->out.dotmatrix_last = (uint8_t)v;
        s->out.dotmatrix_writes++;
        dotmatrix_port(s, (uint8_t)v);
        return;
    }
    if (phys >= 0x1F620000u && phys < 0x1F624000u) {
        uint32_t off = phys - 0x1F620000u;
        if (!(off & 1u)) rtc_write(s, off >> 1, (uint8_t)v);
        return;
    }
    if (phys == 0x1F640010u) { s->out.seg7 = v; return; }
    if (phys >= 0x1F640080u && phys <= 0x1F640098u && !(phys & 7u)) {
        int idx = (int)((phys - 0x1F640080u) >> 3);
        pads_update(s);                               /* settle before direction changes */
        s->out.io_out[idx] = (uint8_t)v;
        if (idx == 1) decode_lamps(s);
        if (idx >= 2) decode_motors(s);
        return;
    }
    if (phys == 0x1F6A0000u) { security_write(s, v); return; }
    s573_log(s, "sys573: write %04x to %08x ignored", v, phys);
}

/* ----------------------------------------------------------- public API */

int sys573_handles(uint32_t phys) {
    return phys >= SYS573_EXP1_BASE && phys <= SYS573_EXP1_END;
}

uint32_t sys573_read(sys573 *s, uint32_t phys, int size) {
    switch (size) {
    case 1: {
        uint16_t w = read16(s, phys & ~1u);
        return (phys & 1u) ? (uint32_t)(w >> 8) : (uint32_t)(w & 0xFF);
    }
    case 2:
        return read16(s, phys);
    default:
        return (uint32_t)read16(s, phys) | ((uint32_t)read16(s, phys + 2) << 16);
    }
}

void sys573_write(sys573 *s, uint32_t phys, uint32_t value, int size) {
    switch (size) {
    case 1:
        /* Byte writes land on one lane of a 16-bit device. */
        write16(s, phys & ~1u, (uint16_t)((phys & 1u) ? (value & 0xFF) << 8 : (value & 0xFF)));
        break;
    case 2:
        write16(s, phys, (uint16_t)value);
        break;
    default:
        write16(s, phys, (uint16_t)value);
        write16(s, phys + 2, (uint16_t)(value >> 16));
        break;
    }
}

void sys573_reset(sys573 *s) {
    s->control = 0;
    s->security = 0;
    s->h8_index = 0;
    s->h8_clk = 0;
    for (int i = 0; i < 3; i++) s->flash[i].state = FL_READ;
    adc0838_reset(&s->adc, adc_sample, s);
    x76f041_reset(&s->eeprom);
    ds2401_init(&s->serial, s->cfg.cart_id);
    for (int i = 0; i < SYS573_PAD_COUNT; i++) {
        s->pad_pos[i] = PAD_REST;
        s->pad_knock[i] = 0.0;
        s->pad_limit[i] = PAD_NO_LIMIT;
        s->pad_push_vel[i] = 0.0;
        s->pad_off_rest[i] = 0;
        s->pad_off_out[i] = 1;
        s->pad_pressed[i] = 0;
    }
    if (!(s->pad_speed > 0.0)) s->pad_speed = PAD_SPEED;
    s->pad_last_us = now_us(s);
    s->dm_prev = 0; s->dm_red = s->dm_green = 0;
    s->rtc_frozen = 0;
    memset(&s->out, 0, sizeof s->out);
    memset(s->out.io_out, 0xFF, sizeof s->out.io_out);  /* outputs off */
    decode_lamps(s);
    decode_motors(s);
}

sys573 *sys573_create(const sys573_config *cfg) {
    if (!cfg || !cfg->main_flash || cfg->main_flash_size != SYS573_MAIN_FLASH_SIZE || !cfg->nvram)
        return NULL;
    if (cfg->cart_eeprom && cfg->cart_eeprom_size != SYS573_CART_EEPROM_SIZE)
        return NULL;
    if (cfg->card1 && (cfg->card1_size == 0 || cfg->card1_size > SYS573_CARD_MAX_SIZE))
        return NULL;
    if (cfg->card2 && (cfg->card2_size == 0 || cfg->card2_size > SYS573_CARD_MAX_SIZE))
        return NULL;
    sys573 *s = (sys573 *)calloc(1, sizeof *s);
    if (!s) return NULL;
    s->cfg = *cfg;
    if (!x76f041_load(&s->eeprom, cfg->cart_eeprom, cfg->cart_eeprom_size)) {
        free(s);
        return NULL;
    }
    s->flash[0].data = cfg->main_flash;
    s->flash[0].size = cfg->main_flash_size;
    s->flash[1].data = cfg->card1;
    s->flash[1].size = cfg->card1 ? cfg->card1_size : 0;
    s->flash[2].data = cfg->card2;
    s->flash[2].size = cfg->card2 ? cfg->card2_size : 0;
    sys573_reset(s);
    return s;
}

void sys573_destroy(sys573 *s) { free(s); }

void sys573_set_buttons(sys573 *s, uint32_t buttons) { s->buttons = buttons; }

void sys573_set_pad_pressed(sys573 *s, int pad, int pressed) {
    if (pad < 0 || pad >= SYS573_PAD_COUNT) return;
    pads_update(s);
    s->pad_pressed[pad] = pressed != 0;
    if (pressed) { s->pad_pos[pad] = PAD_REST; s->pad_knock[pad] = 0.0; }
}

void sys573_set_pad_speed(sys573 *s, double units_per_second) {
    if (!(units_per_second >= 20.0 && units_per_second <= 2000.0)) return;
    pads_update(s);
    s->pad_speed = units_per_second;
}

void sys573_set_pad_push(sys573 *s, int pad, double limit, double velocity) {
    if (pad < 0 || pad >= SYS573_PAD_COUNT) return;
    pads_update(s);                     /* up to now under the old push */
    if (!(limit < PAD_OUT)) {           /* nothing in the way (also NaN) */
        s->pad_limit[pad] = PAD_NO_LIMIT;
        s->pad_push_vel[pad] = 0.0;
        return;
    }
    s->pad_limit[pad] = limit < PAD_REST ? PAD_REST : limit;
    s->pad_push_vel[pad] = velocity == velocity ? velocity : 0.0;
    pads_update(s);                     /* and the new one takes hold at once */
}

double sys573_pad_position(sys573 *s, int pad) {
    if (pad < 0 || pad >= SYS573_PAD_COUNT) return 0.0;
    pads_update(s);
    return s->pad_pos[pad];
}

const sys573_outputs *sys573_get_outputs(const sys573 *s) { return &s->out; }

void sys573_save_cartridge(const sys573 *s, uint8_t out[SYS573_CART_EEPROM_SIZE]) {
    x76f041_save(&s->eeprom, out);
}
