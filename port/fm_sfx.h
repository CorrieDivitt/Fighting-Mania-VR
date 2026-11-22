/* fm_sfx.h - the cabinet's own sounds in VR: what a real machine makes on
 * its own, apart from the game's speakers (a glove thumping a pad, a pad
 * knocked back against its stop, the click of a button). Synthesised, no
 * recordings; played on a second SDL audio stream next to the game's. */
#pragma once

enum {
    FM_SFX_THUD,     /* glove on a padded pad; gain = how hard (0..1.2), also how bright */
    FM_SFX_CLACK,    /* a pad knocked back against its rest stop */
    FM_SFX_CLICK,    /* a Start/Select button going down */
    FM_SFX_TICK,     /* a slider notch or a glove-fit step */
    FM_SFX_SMACK,    /* the game took a hit on a lit pad: a bright, rising crack */
    FM_SFX_KINDS
};

/* Open the stream (once; later calls do nothing). volume: 0 silent .. 2. */
void fm_sfx_init(float volume);
void fm_sfx_set_volume(float volume);   /* any time: 0 silent .. 2 */
float fm_sfx_volume(void);
/* Start a sound. pan: -1 left .. +1 right. Safe from any thread. */
void fm_sfx_play(int kind, float gain, float pan);

/* The synthesiser alone, for tools/sfx_preview.c: `n` mono samples of one
 * sound at `rate` Hz into `out`. seed varies the noise. */
void fm_sfx_render(int kind, float gain, unsigned seed, float *out, int n, int rate);
