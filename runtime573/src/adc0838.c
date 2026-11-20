/* adc0838.c - National ADC0838 serial A/D converter.
 *
 * State machine ported from MAME src/devices/machine/adc083x.cpp
 * (license BSD-3-Clause, copyright-holders smf), reduced to the ADC0838 with
 * SE tied low. See LICENSES/MAME-BSD-3-Clause.txt.
 *
 * Protocol as Fighting Mania drives it (0x8002F218): CS low, clock in a start
 * bit, then SGL, ODD, SELECT1, SELECT0 on rising edges. Data comes out on
 * falling edges, MSB first while SARS is high, then LSB first after SARS
 * drops; the game keeps only the LSB-first copy.
 */
#include "adc0838.h"

enum {
    ST_IDLE,
    ST_WAIT_FOR_START,
    ST_SHIFT_MUX,
    ST_MUX_SETTLE,
    ST_OUTPUT_MSB_FIRST,
    ST_WAIT_FOR_SE,
    ST_OUTPUT_LSB_FIRST,
    ST_FINISHED
};

#define ADC0838_MUX_BITS 4

void adc0838_reset(adc0838 *a, adc0838_sample_fn fn, void *user) {
    a->cs = 1; a->clk = 0; a->di = 0;
    a->sars = 1; a->dout = 1;
    a->sgl = a->odd = a->sel1 = a->sel0 = 0;
    a->state = ST_IDLE; a->bit = 0; a->output = 0;
    a->sample = fn; a->user = user;
}

void adc0838_cs(adc0838 *a, int state) {
    state = state != 0;
    if (a->cs == 0 && state) {            /* deselect */
        a->state = ST_IDLE;
        a->sars = 1;
        a->dout = 1;
    }
    if (a->cs != 0 && !state) {           /* select */
        a->state = ST_WAIT_FOR_START;
        a->sars = 1;
        a->dout = 1;
    }
    a->cs = state;
}

static uint8_t convert(adc0838 *a) {
    int ch = a->odd + a->sel0 * 2 + a->sel1 * 4;
    /* Single-ended against COM (tied to ground on the cartridge). Differential
     * mode is not used by the game; treat it the same way. */
    return a->sample ? a->sample(a->user, ch) : 0;
}

void adc0838_clk(adc0838 *a, int state) {
    state = state != 0;
    if (a->cs == 0) {
        if (a->clk == 0 && state) {       /* rising edge: shift in */
            switch (a->state) {
            case ST_WAIT_FOR_START:
                if (a->di) {
                    a->state = ST_SHIFT_MUX;
                    a->sars = 0;
                    a->sgl = a->odd = a->sel1 = a->sel0 = 0;
                    a->bit = 0;
                }
                break;
            case ST_SHIFT_MUX:
                switch (a->bit) {
                case 0: if (a->di) a->sgl = 1;  break;
                case 1: if (a->di) a->odd = 1;  break;
                case 2: if (a->di) a->sel1 = 1; break;
                case 3: if (a->di) a->sel0 = 1; break;
                }
                if (++a->bit == ADC0838_MUX_BITS)
                    a->state = ST_MUX_SETTLE;
                break;
            case ST_WAIT_FOR_SE:
                a->sars = 0;
                a->state = ST_OUTPUT_LSB_FIRST;
                a->bit = 1;
                break;
            default:
                break;
            }
        }
        if (a->clk != 0 && !state) {      /* falling edge: shift out */
            switch (a->state) {
            case ST_MUX_SETTLE:
                a->output = convert(a);
                a->state = ST_OUTPUT_MSB_FIRST;
                a->bit = 7;
                a->sars = 1;
                a->dout = 0;
                break;
            case ST_OUTPUT_MSB_FIRST:
                a->dout = (a->output >> a->bit) & 1;
                if (--a->bit < 0)
                    a->state = ST_WAIT_FOR_SE;
                break;
            case ST_OUTPUT_LSB_FIRST:
                a->dout = (a->output >> a->bit) & 1;
                if (++a->bit == 8)
                    a->state = ST_FINISHED;
                break;
            case ST_FINISHED:
                a->state = ST_IDLE;
                a->dout = 0;
                break;
            default:
                break;
            }
        }
    }
    a->clk = state;
}

void adc0838_di(adc0838 *a, int state) { a->di = state != 0; }
int  adc0838_do(const adc0838 *a) { return a->dout; }
int  adc0838_sars(const adc0838 *a) { return a->sars; }
