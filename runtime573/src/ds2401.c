/* ds2401.c - Dallas DS2401 silicon serial number.
 *
 * Ported from MAME src/devices/machine/ds2401.cpp (license BSD-3-Clause,
 * copyright-holders smf). MAME's two device timers become deadlines that are
 * run when the guest next touches the line. See LICENSES/MAME-BSD-3-Clause.txt.
 */
#include "ds2401.h"

#include <string.h>

enum {
    STATE_IDLE,
    STATE_RESET,
    STATE_RESET1,
    STATE_RESET2,
    STATE_COMMAND,
    STATE_READROM
};

#define COMMAND_READROM        0x33
#define COMMAND_READROM_COMPAT 0x0F

/* Timings in microseconds (MAME's values). */
#define T_SAMP 30
#define T_RDV  30
#define T_RSTL 480
#define T_PDH  30
#define T_PDL  120

void ds2401_init(ds2401 *d, const uint8_t id[8]) {
    memset(d, 0, sizeof *d);
    if (id) memcpy(d->data, id, 8);
    d->state = STATE_IDLE;
    d->rx = 1;
    d->tx = 1;
    d->main_at = DS2401_NEVER;
    d->reset_at = DS2401_NEVER;
}

static void reset_tick(ds2401 *d) {
    d->state = STATE_RESET;
    d->reset_at = DS2401_NEVER;
}

static void main_tick(ds2401 *d, uint64_t t) {
    d->main_at = DS2401_NEVER;
    switch (d->state) {
    case STATE_RESET1:                    /* presence pulse */
        d->tx = 0;
        d->state = STATE_RESET2;
        d->main_at = t + T_PDL;
        break;
    case STATE_RESET2:
        d->tx = 1;
        d->bit = 0;
        d->shift = 0;
        d->state = STATE_COMMAND;
        break;
    case STATE_COMMAND:                   /* sample one command bit */
        d->shift >>= 1;
        if (d->rx) d->shift |= 0x80;
        if (++d->bit == 8) {
            if (d->shift == COMMAND_READROM || d->shift == COMMAND_READROM_COMPAT) {
                d->bit = 0;
                d->byte = 0;
                d->state = STATE_READROM;
            } else {
                d->state = STATE_IDLE;
            }
        }
        break;
    case STATE_READROM:
        d->tx = 1;
        if (d->byte == 8) d->state = STATE_IDLE;
        break;
    default:
        break;
    }
}

/* Run every deadline up to now, earliest first. */
static void catch_up(ds2401 *d, uint64_t now) {
    for (;;) {
        uint64_t next = d->main_at < d->reset_at ? d->main_at : d->reset_at;
        if (next == DS2401_NEVER || next > now) return;
        if (d->reset_at <= d->main_at) reset_tick(d);
        else main_tick(d, d->main_at);
    }
}

void ds2401_write(ds2401 *d, uint64_t now, int state) {
    state = state != 0;
    catch_up(d, now);
    if (!state && d->rx) {                /* falling edge: start of a slot */
        switch (d->state) {
        case STATE_COMMAND:
            d->main_at = now + T_SAMP;
            break;
        case STATE_READROM:
            if (!d->bit) d->shift = d->data[7 - d->byte];
            d->tx = d->shift & 1;
            d->shift >>= 1;
            if (++d->bit == 8) {
                d->bit = 0;
                d->byte++;
            }
            d->main_at = now + T_RDV;
            break;
        default:
            break;
        }
        d->reset_at = now + T_RSTL;
    } else if (state && !d->rx) {         /* rising edge */
        if (d->state == STATE_RESET) {
            d->state = STATE_RESET1;
            d->main_at = now + T_PDH;
        }
        d->reset_at = DS2401_NEVER;
    }
    d->rx = state;
}

int ds2401_read(ds2401 *d, uint64_t now) {
    catch_up(d, now);
    return d->tx && d->rx;
}
