/* adc0838.h - National ADC0838 8-channel serial A/D converter.
 * Behaviour follows MAME's adc083x device (BSD-3-Clause, copyright smf). */
#ifndef ADC0838_H
#define ADC0838_H

#include <stdint.h>

typedef uint8_t (*adc0838_sample_fn)(void *user, int channel);

typedef struct adc0838 {
    int cs, clk, di, sars, dout;
    int sgl, odd, sel1, sel0;
    int state, bit;
    uint8_t output;
    adc0838_sample_fn sample;  /* returns the 0-255 conversion for a channel */
    void *user;
} adc0838;

void adc0838_reset(adc0838 *a, adc0838_sample_fn fn, void *user);
void adc0838_cs(adc0838 *a, int state);
void adc0838_clk(adc0838 *a, int state);
void adc0838_di(adc0838 *a, int state);
int  adc0838_do(const adc0838 *a);
int  adc0838_sars(const adc0838 *a);

#endif
