/* sfx_preview.c - write the VR cabinet sounds (port/fm_sfx.c) to a WAV file
 * to listen to without a headset: soft, medium and hard punches, a punch with
 * its pad knocked back onto the stop, the knock alone, hits the game takes
 * (thud then the success sound), a button click and slider ticks.
 *
 *   gcc -std=c99 -O1 -DFM_SFX_NO_SDL -Iport -o sfx_preview tools/sfx_preview.c port/fm_sfx.c -lm
 *   sfx_preview vr_sounds.wav
 */
#include "fm_sfx.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 48000

static float *g_buf;
static int g_len;

static void put(int kind, float gain, double at_s, unsigned seed) {
    int n = RATE / 2, start = (int)(at_s * RATE);
    float tmp[RATE / 2];
    fm_sfx_render(kind, gain, seed, tmp, n, RATE);
    for (int i = 0; i < n && start + i < g_len; i++) g_buf[start + i] += tmp[i];
}

static void w32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void w16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "vr_sounds.wav";
    g_len = RATE * 12;
    g_buf = (float *)calloc((size_t)g_len, sizeof(float));
    double t = 0.2;
    const float punches[5] = { 0.2f, 0.45f, 0.7f, 0.95f, 1.2f };   /* soft tap .. hardest punch */
    for (int i = 0; i < 5; i++, t += 0.55) put(FM_SFX_THUD, punches[i], t, 10u + (unsigned)i);
    t += 0.3;
    for (int i = 0; i < 3; i++, t += 0.6) {                         /* punch, pad knocked onto its stop */
        put(FM_SFX_THUD, 0.95f, t, 20u + (unsigned)i);
        put(FM_SFX_CLACK, 0.5f, t + 0.07, 30u + (unsigned)i);
    }
    t += 0.3;
    for (int i = 0; i < 3; i++, t += 0.6) put(FM_SFX_CLACK, 0.55f, t, 60u + (unsigned)i);   /* the knock alone */
    t += 0.3;
    for (int i = 0; i < 3; i++, t += 0.8) {                         /* a hit the game takes */
        put(FM_SFX_THUD, 0.95f, t, 70u + (unsigned)i);
        put(FM_SFX_SMACK, 0.8f, t + 0.10, 80u + (unsigned)i);
    }
    t += 0.3;
    for (int i = 0; i < 3; i++, t += 0.35) put(FM_SFX_CLICK, 0.8f, t, 40u);
    t += 0.2;
    for (int i = 0; i < 8; i++, t += 0.09) put(FM_SFX_TICK, 0.5f, t, 50u);
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    fwrite("RIFF", 1, 4, f); w32(f, 36u + (uint32_t)g_len * 2u); fwrite("WAVEfmt ", 1, 8, f);
    w32(f, 16); w16(f, 1); w16(f, 1); w32(f, RATE); w32(f, RATE * 2); w16(f, 2); w16(f, 16);
    fwrite("data", 1, 4, f); w32(f, (uint32_t)g_len * 2u);
    float peak = 0;
    for (int i = 0; i < g_len; i++) {
        float x = g_buf[i] / (1.0f + (g_buf[i] < 0 ? -g_buf[i] : g_buf[i]) * 0.6f);
        if ((x < 0 ? -x : x) > peak) peak = x < 0 ? -x : x;
        int v = (int)(x * 30000.0f);
        w16(f, (uint16_t)(int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v));
    }
    fclose(f);
    printf("wrote %s (%.1f s, peak %.2f)\n", path, (double)g_len / RATE, (double)peak);
    return 0;
}
