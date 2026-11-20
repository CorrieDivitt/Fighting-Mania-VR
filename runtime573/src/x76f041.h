/* x76f041.h - Xicor X76F041 password-protected serial flash (the security
 * cartridge's EEPROM). Behaviour follows MAME's x76f041 device
 * (BSD-3-Clause, copyright smf). */
#ifndef X76F041_H
#define X76F041_H

#include <stdint.h>
#include <stddef.h>

/* Image layout, as in MAME's NVRAM file and the gqXXXxxx.u1 dumps. */
#define X76F041_IMAGE_SIZE 548

typedef struct x76f041 {
    int cs, rst, scl, sdaw, sdar;
    int state;
    int shift, bit, byte, command, address;
    int password_accepted;
    uint8_t write_buffer[8];
    uint8_t response_to_reset[4];
    uint8_t write_password[8];
    uint8_t read_password[8];
    uint8_t configuration_password[8];
    uint8_t configuration_registers[8];
    uint8_t data[512];
    uint8_t password_temp[16];
} x76f041;

/* Loads a 548-byte image (NULL gives MAME's blank default). Returns 0 on
 * a wrong size. */
int  x76f041_load(x76f041 *x, const uint8_t *image, size_t size);
/* Writes the current contents back in the same layout. */
void x76f041_save(const x76f041 *x, uint8_t out[X76F041_IMAGE_SIZE]);
void x76f041_reset(x76f041 *x);

void x76f041_write_cs(x76f041 *x, int state);
void x76f041_write_rst(x76f041 *x, int state);
void x76f041_write_scl(x76f041 *x, int state);
void x76f041_write_sda(x76f041 *x, int state);
int  x76f041_read_sda(const x76f041 *x);

#endif
