/* ds2401.h - Dallas DS2401 silicon serial number (1-wire).
 * Behaviour follows MAME's ds2401 device (BSD-3-Clause, copyright smf).
 * MAME runs it on timers; here every line access first catches up to the
 * caller's guest time in microseconds. */
#ifndef DS2401_H
#define DS2401_H

#include <stdint.h>

#define DS2401_NEVER UINT64_MAX

typedef struct ds2401 {
    int state, bit, byte;
    uint8_t shift;
    int rx, tx;
    uint8_t data[8];
    uint64_t main_at;    /* next main_tick, or DS2401_NEVER */
    uint64_t reset_at;   /* next reset_tick, or DS2401_NEVER */
} ds2401;

void ds2401_init(ds2401 *d, const uint8_t id[8]);  /* id may be NULL (zeros) */
void ds2401_write(ds2401 *d, uint64_t now_us, int state);
int  ds2401_read(ds2401 *d, uint64_t now_us);

#endif
