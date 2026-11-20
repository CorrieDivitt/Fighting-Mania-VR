/* x76f041.c - Xicor X76F041 Secure SerialFlash.
 *
 * Ported from MAME src/devices/machine/x76f041.cpp (license BSD-3-Clause,
 * copyright-holders smf). Same state machine and the same simplifications
 * MAME makes (commands processed on rising SCL edges, no write timing).
 * See LICENSES/MAME-BSD-3-Clause.txt.
 *
 * Four 128-byte blocks guarded by read, write and configuration passwords.
 */
#include "x76f041.h"

#include <string.h>

enum {
    CR_RETRY_COUNTER_ENABLE_BIT = 0x04,
    CR_RETRY_COUNTER_RESET_BIT  = 0x08,
    CR_UNAUTHORIZED_ACCESS_BITS = 0xC0
};
enum { CONFIG_BCR1 = 0, CONFIG_BCR2 = 1, CONFIG_CR = 2, CONFIG_RR = 3, CONFIG_RC = 4 };
enum { BCR_X = 8, BCR_Y = 4, BCR_Z = 2, BCR_T = 1 };
enum {
    COMMAND_WRITE = 0x00,
    COMMAND_READ = 0x20,
    COMMAND_WRITE_USE_CONFIGURATION_PASSWORD = 0x40,
    COMMAND_READ_USE_CONFIGURATION_PASSWORD = 0x60,
    COMMAND_CONFIGURATION = 0x80
};
enum {
    CONFIGURATION_PROGRAM_WRITE_PASSWORD = 0x00,
    CONFIGURATION_PROGRAM_READ_PASSWORD = 0x10,
    CONFIGURATION_PROGRAM_CONFIGURATION_PASSWORD = 0x20,
    CONFIGURATION_RESET_WRITE_PASSWORD = 0x30,
    CONFIGURATION_RESET_READ_PASSWORD = 0x40,
    CONFIGURATION_PROGRAM_CONFIGURATION_REGISTERS = 0x50,
    CONFIGURATION_READ_CONFIGURATION_REGISTERS = 0x60,
    CONFIGURATION_MASS_PROGRAM = 0x70,
    CONFIGURATION_MASS_ERASE = 0x80
};
enum {
    STATE_STOP,
    STATE_RESPONSE_TO_RESET,
    STATE_LOAD_COMMAND,
    STATE_LOAD_ADDRESS,
    STATE_LOAD_PASSWORD,
    STATE_VERIFY_PASSWORD,
    STATE_READ_DATA,
    STATE_WRITE_DATA,
    STATE_CONFIGURATION_WRITE_DATA,
    STATE_READ_CONFIGURATION_REGISTERS,
    STATE_WRITE_CONFIGURATION_REGISTERS,
    STATE_PROGRAM_WRITE_PASSWORD,
    STATE_PROGRAM_READ_PASSWORD,
    STATE_PROGRAM_CONFIGURATION_PASSWORD,
    STATE_RESET_WRITE_PASSWORD,
    STATE_RESET_READ_PASSWORD,
    STATE_MASS_PROGRAM,
    STATE_MASS_ERASE
};

int x76f041_load(x76f041 *x, const uint8_t *image, size_t size) {
    memset(x, 0, sizeof *x);
    if (!image) {
        static const uint8_t rtr[4] = { 0x19, 0x55, 0xAA, 0x55 };
        memcpy(x->response_to_reset, rtr, 4);
        x76f041_reset(x);
        return 1;
    }
    if (size != X76F041_IMAGE_SIZE) return 0;
    const uint8_t *p = image;
    memcpy(x->response_to_reset, p, 4); p += 4;
    memcpy(x->write_password, p, 8); p += 8;
    memcpy(x->read_password, p, 8); p += 8;
    memcpy(x->configuration_password, p, 8); p += 8;
    memcpy(x->configuration_registers, p, 8); p += 8;
    memcpy(x->data, p, 512);
    x76f041_reset(x);
    return 1;
}

void x76f041_save(const x76f041 *x, uint8_t out[X76F041_IMAGE_SIZE]) {
    uint8_t *p = out;
    memcpy(p, x->response_to_reset, 4); p += 4;
    memcpy(p, x->write_password, 8); p += 8;
    memcpy(p, x->read_password, 8); p += 8;
    memcpy(p, x->configuration_password, 8); p += 8;
    memcpy(p, x->configuration_registers, 8); p += 8;
    memcpy(p, x->data, 512);
}

void x76f041_reset(x76f041 *x) {
    memset(x->write_buffer, 0, sizeof x->write_buffer);
    memset(x->password_temp, 0, sizeof x->password_temp);
    x->cs = x->rst = x->scl = x->sdaw = x->sdar = 0;
    x->state = STATE_STOP;
    x->shift = x->bit = x->byte = x->command = x->address = 0;
    x->password_accepted = 0;
}

void x76f041_write_cs(x76f041 *x, int state) {
    state = state != 0;
    if (x->cs != 0 && state == 0) x->state = STATE_STOP;            /* enable */
    if (x->cs == 0 && state != 0) { x->state = STATE_STOP; x->sdar = 0; }  /* disable */
    x->cs = state;
}

void x76f041_write_rst(x76f041 *x, int state) {
    state = state != 0;
    if (x->rst == 0 && state != 0 && x->cs == 0) {
        x->state = STATE_RESPONSE_TO_RESET;
        x->bit = 0;
        x->byte = 0;
    }
    x->rst = state;
}

static uint8_t *password(x76f041 *x) {
    switch (x->command & 0xE0) {
    case COMMAND_WRITE: return x->write_password;
    case COMMAND_READ:  return x->read_password;
    case COMMAND_CONFIGURATION:
        if (x->address == CONFIGURATION_PROGRAM_WRITE_PASSWORD) return x->write_password;
        if (x->address == CONFIGURATION_PROGRAM_READ_PASSWORD)  return x->read_password;
        return x->configuration_password;
    default:
        return x->configuration_password;
    }
}

static void password_ok(x76f041 *x) {
    if (x->configuration_registers[CONFIG_CR] & CR_RETRY_COUNTER_RESET_BIT)
        x->configuration_registers[CONFIG_RC] = 0;
    switch (x->command & 0xE0) {
    case COMMAND_WRITE: x->state = STATE_WRITE_DATA; break;
    case COMMAND_READ:  x->state = STATE_READ_DATA;  break;
    case COMMAND_WRITE_USE_CONFIGURATION_PASSWORD: x->state = STATE_CONFIGURATION_WRITE_DATA; break;
    case COMMAND_READ_USE_CONFIGURATION_PASSWORD:  x->state = STATE_READ_DATA; break;
    case COMMAND_CONFIGURATION:
        switch (x->address) {
        case CONFIGURATION_PROGRAM_WRITE_PASSWORD:         x->state = STATE_PROGRAM_WRITE_PASSWORD; x->byte = 0; break;
        case CONFIGURATION_PROGRAM_READ_PASSWORD:          x->state = STATE_PROGRAM_READ_PASSWORD; x->byte = 0; break;
        case CONFIGURATION_PROGRAM_CONFIGURATION_PASSWORD: x->state = STATE_PROGRAM_CONFIGURATION_PASSWORD; x->byte = 0; break;
        case CONFIGURATION_RESET_WRITE_PASSWORD:           x->state = STATE_RESET_WRITE_PASSWORD; break;
        case CONFIGURATION_RESET_READ_PASSWORD:            x->state = STATE_RESET_READ_PASSWORD; break;
        case CONFIGURATION_PROGRAM_CONFIGURATION_REGISTERS: x->state = STATE_WRITE_CONFIGURATION_REGISTERS; x->byte = 0; break;
        case CONFIGURATION_READ_CONFIGURATION_REGISTERS:   x->state = STATE_READ_CONFIGURATION_REGISTERS; x->byte = 0; break;
        case CONFIGURATION_MASS_PROGRAM:                   x->state = STATE_MASS_PROGRAM; break;
        case CONFIGURATION_MASS_ERASE:                     x->state = STATE_MASS_ERASE; break;
        default: break;
        }
        break;
    }
}

static int retry_exhausted(const x76f041 *x) {
    const uint8_t *cr = x->configuration_registers;
    return (cr[CONFIG_CR] & CR_RETRY_COUNTER_ENABLE_BIT) != 0 && cr[CONFIG_RR] == cr[CONFIG_RC];
}

static void deny(x76f041 *x) {
    x->state = STATE_STOP;
    x->sdar = 1;
    x->byte = 0;
}

static void load_address(x76f041 *x) {
    x->address = x->shift;
    if (retry_exhausted(x) && (x->configuration_registers[CONFIG_CR] & CR_UNAUTHORIZED_ACCESS_BITS) == 0x80) {
        deny(x);                                           /* no commands at all */
        return;
    }
    if ((x->command & 0xE0) == COMMAND_CONFIGURATION) {
        if (x->address == CONFIGURATION_RESET_WRITE_PASSWORD ||
            x->address == CONFIGURATION_RESET_READ_PASSWORD ||
            x->address == CONFIGURATION_MASS_PROGRAM ||
            x->address == CONFIGURATION_MASS_ERASE) {
            password_ok(x);
        } else {
            x->state = STATE_LOAD_PASSWORD;
            x->byte = 0;
        }
        return;
    }
    if (retry_exhausted(x)) {                              /* configuration only */
        deny(x);
        return;
    }
    int bcr = x->configuration_registers[(x->command & 1) ? CONFIG_BCR2 : CONFIG_BCR1];
    if (x->address & 0x80) bcr >>= 4;
    if (((x->command & 0xE0) == COMMAND_READ && (bcr & BCR_Z) && (bcr & BCR_T)) ||
        ((x->command & 0xE0) == COMMAND_WRITE && (bcr & BCR_Z))) {
        deny(x);
    } else if (((x->command & 0xE0) == COMMAND_WRITE && !(bcr & BCR_X)) ||
               ((x->command & 0xE0) == COMMAND_READ && !(bcr & BCR_Y))) {
        password_ok(x);
    } else {
        x->state = STATE_LOAD_PASSWORD;
        x->byte = 0;
    }
}

static int data_offset(const x76f041 *x) {
    int block_offset = ((x->command & 1) << 8) + x->address;
    return (block_offset & 0x180) | ((block_offset + x->byte) & 0x7F);
}

static void program_password(x76f041 *x, uint8_t *dest) {
    x->password_temp[x->byte++] = (uint8_t)x->shift;
    if (x->byte == (int)sizeof x->password_temp) {
        /* Sent twice; stored only if both copies match. */
        if (memcmp(&x->password_temp[0], &x->password_temp[8], 8) == 0)
            memcpy(dest, x->password_temp, 8);
        else
            x->sdar = 1;
        memset(x->password_temp, 0, sizeof x->password_temp);
        x->byte = 0;
    }
}

static void byte_received(x76f041 *x) {
    x->sdar = 0;                                           /* acknowledge */
    switch (x->state) {
    case STATE_LOAD_COMMAND:
        x->command = x->shift;
        x->state = STATE_LOAD_ADDRESS;
        break;
    case STATE_LOAD_ADDRESS:
        load_address(x);
        break;
    case STATE_LOAD_PASSWORD:
        x->write_buffer[x->byte++] = (uint8_t)x->shift;
        if (x->byte == (int)sizeof x->write_buffer) {
            x->state = STATE_VERIFY_PASSWORD;
            /* Checked once here: the verify acknowledge is polled many times. */
            x->password_accepted = memcmp(password(x), x->write_buffer, 8) == 0;
            if (!x->password_accepted &&
                (x->configuration_registers[CONFIG_CR] & CR_RETRY_COUNTER_ENABLE_BIT))
                x->configuration_registers[CONFIG_RC]++;
        }
        break;
    case STATE_VERIFY_PASSWORD:
        if (x->shift == 0xC0) {
            if (x->password_accepted) password_ok(x);
            else x->sdar = 1;
        }
        break;
    case STATE_WRITE_DATA:
        x->write_buffer[x->byte++] = (uint8_t)x->shift;
        if (x->byte == (int)sizeof x->write_buffer) {
            int bcr = x->configuration_registers[(x->command & 1) ? CONFIG_BCR2 : CONFIG_BCR1];
            if (x->address & 0x80) bcr >>= 4;
            if ((bcr & (BCR_Z | BCR_T)) == BCR_T) {
                /* Program-only mode: bits can be set, not cleared. */
                for (x->byte = 0; x->byte < 8; x->byte++) {
                    if (x->write_buffer[x->byte] < x->data[data_offset(x)]) {
                        x->sdar = 1;
                        x->byte = 0;
                        return;
                    }
                }
            }
            for (x->byte = 0; x->byte < 8; x->byte++)
                x->data[data_offset(x)] = x->write_buffer[x->byte];
            x->byte = 0;
        }
        break;
    case STATE_CONFIGURATION_WRITE_DATA:
        x->data[data_offset(x)] = (uint8_t)x->shift;
        x->byte++;
        break;
    case STATE_WRITE_CONFIGURATION_REGISTERS:
        x->configuration_registers[x->byte++] = (uint8_t)x->shift;
        if (x->byte == (int)sizeof x->configuration_registers) x->byte = 0;
        break;
    case STATE_PROGRAM_WRITE_PASSWORD:         program_password(x, x->write_password); break;
    case STATE_PROGRAM_READ_PASSWORD:          program_password(x, x->read_password); break;
    case STATE_PROGRAM_CONFIGURATION_PASSWORD: program_password(x, x->configuration_password); break;
    case STATE_RESET_WRITE_PASSWORD: memset(x->write_password, 0, 8); break;
    case STATE_RESET_READ_PASSWORD:  memset(x->read_password, 0, 8); break;
    case STATE_MASS_PROGRAM:
    case STATE_MASS_ERASE: {
        uint8_t fill = x->state == STATE_MASS_ERASE ? 0xFF : 0x00;
        memset(x->data, fill, sizeof x->data);
        memset(x->configuration_password, fill, 8);
        memset(x->configuration_registers, fill, 8);
        memset(x->write_password, fill, 8);
        memset(x->read_password, fill, 8);
        break;
    }
    default:
        break;
    }
}

void x76f041_write_scl(x76f041 *x, int state) {
    state = state != 0;
    if (x->cs == 0) {
        switch (x->state) {
        case STATE_STOP:
            break;
        case STATE_RESPONSE_TO_RESET:
            if (x->scl != 0 && state == 0) {
                x->sdar = (x->response_to_reset[x->byte] >> x->bit) & 1;
                if (++x->bit == 8) {
                    x->bit = 0;
                    if (++x->byte == (int)sizeof x->response_to_reset) x->byte = 0;
                }
            }
            break;
        case STATE_READ_DATA:
        case STATE_READ_CONFIGURATION_REGISTERS:
            if (x->scl == 0 && state != 0) {
                if (x->bit < 8) {
                    if (x->bit == 0)
                        x->shift = (x->state == STATE_READ_DATA)
                                       ? x->data[data_offset(x)]
                                       : x->configuration_registers[x->byte & 7];
                    x->sdar = (x->shift >> 7) & 1;
                    x->shift = (x->shift << 1) & 0xFF;
                    x->bit++;
                } else {
                    x->bit = 0;
                    x->sdar = 0;
                    if (x->sdaw == 0) x->byte++;           /* master acknowledged */
                }
            }
            break;
        default:                                           /* all byte-receiving states */
            if (x->scl == 0 && state != 0) {
                if (x->bit < 8) {
                    x->shift = ((x->shift << 1) | (x->sdaw ? 1 : 0)) & 0xFF;
                    x->bit++;
                } else {
                    byte_received(x);
                    x->bit = 0;
                    x->shift = 0;
                }
            }
            break;
        }
    }
    x->scl = state;
}

void x76f041_write_sda(x76f041 *x, int state) {
    state = state != 0;
    if (x->cs == 0 && x->scl != 0) {
        if (x->sdaw == 0 && state != 0) {                  /* stop condition */
            x->state = STATE_STOP;
            x->sdar = 0;
        }
        if (x->sdaw != 0 && state == 0) {                  /* start condition */
            switch (x->state) {
            case STATE_STOP:      x->state = STATE_LOAD_COMMAND; break;
            case STATE_READ_DATA: x->state = STATE_LOAD_ADDRESS; break;
            default: break;
            }
            x->bit = 0;
            x->byte = 0;
            x->shift = 0;
            x->sdar = 0;
        }
    }
    x->sdaw = state;
}

int x76f041_read_sda(const x76f041 *x) {
    return x->cs != 0 ? 1 : x->sdar;
}
