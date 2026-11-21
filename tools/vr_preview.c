/*
 * vr_preview.c - draw the VR cabinet (port/fm_vr.c) with no headset, to PPM
 * images, for checking the model. Development tool, not part of the game.
 *
 * Linux, SDL2 (a hidden window; under Xvfb if there is no display):
 *   gcc -std=c99 -O1 -o /tmp/vr_preview tools/vr_preview.c port/fm_vr.c \
 *       -Iport -Iruntime573/include -Ipsxrecomp/runtime/include \
 *       $(sdl2-config --cflags --libs) -lGL -lm
 *   FM573_DATA=data573 /tmp/vr_preview out_prefix [pad_out 0..1] [lamps hex]
 * The board and OpenXR calls fm_vr.c makes are replaced by the stubs below.
 */
#include "fm_vr.h"
#include "sys573.h"
#include "mod_plugins.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double s_pos = 150.0;
static sys573_outputs s_out;
double sys573_pad_position(sys573 *s, int pad) { (void)s; (void)pad; return s_pos; }
const sys573_outputs *sys573_get_outputs(const sys573 *s) { (void)s; return &s_out; }
int psx_mod_openxr_enable(int on) { (void)on; return 0; }
int psx_mod_openxr_scene(PSXModOpenXRSceneDraw d, void *u, double n, double f) { (void)d; (void)u; (void)n; (void)f; return 0; }
int psx_mod_openxr_haptic(uint32_t h, float a, uint32_t ms) { (void)h; (void)a; (void)ms; return 0; }

static void look_at(float *m, const float *eye, const float *at) {
    float f[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
    float l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (int i = 0; i < 3; i++) f[i] /= l;
    float s[3] = { -f[2], 0, f[0] };                       /* f x up(0,1,0) */
    l = sqrtf(s[0] * s[0] + s[2] * s[2]); s[0] /= l; s[2] /= l;
    float u[3] = { s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0] };
    memset(m, 0, 16 * sizeof(float));
    m[0] = s[0]; m[4] = s[1]; m[8] = s[2];
    m[1] = u[0]; m[5] = u[1]; m[9] = u[2];
    m[2] = -f[0]; m[6] = -f[1]; m[10] = -f[2];
    m[12] = -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]);
    m[13] = -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]);
    m[14] = f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2];
    m[15] = 1;
}

int main(int argc, char **argv) {
    const char *prefix = argc > 1 ? argv[1] : "vr_preview";
    if (argc > 2) s_pos = 50.0 + 100.0 * atof(argv[2]);
    s_out.lamps = argc > 3 ? (uint8_t)strtoul(argv[3], NULL, 16) : 0;
    const int W = 900, H = 900;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_Window *win = SDL_CreateWindow("vr_preview", 0, 0, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : NULL;
    if (!ctx) { fprintf(stderr, "GL: %s\n", SDL_GetError()); return 1; }
    fm_vr_poll((sys573 *)&s_out, 0);     /* any non-NULL board: the stubs ignore it */

    /* Eye at standing height where the player stands (the scene's origin is
     * the head at recentre with identity pose), plus two outside views. */
    const float views[4][6] = {
        { 0.0f, 0.0f, 0.0f,    0.0f, -0.35f, -1.0f },   /* player's eye */
        { 1.3f, 0.1f, 0.6f,    0.0f, -0.35f, -0.9f },   /* front right */
        { -0.05f, 0.9f, -0.35f, 0.0f, -0.4f, -0.72f },  /* looking down into the recess */
        { 0.0f, -0.55f, 0.15f,  0.0f, -0.85f, -0.55f }, /* the button shelf */
    };
    unsigned char *px = (unsigned char *)malloc((size_t)W * H * 3), *row = (unsigned char *)malloc((size_t)W * 3);
    for (int v = 0; v < 4; v++) {
        PSXModOpenXRSceneEye e;
        memset(&e, 0, sizeof e);
        e.struct_size = sizeof e; e.width = W; e.height = H;
        look_at(e.view, views[v], views[v] + 3);
        float n = 0.05f, f = 50.0f, t = tanf(0.5f * 1.2f);   /* about 69 degrees */
        e.projection[0] = 1 / t; e.projection[5] = 1 / t;
        e.projection[10] = -(f + n) / (f - n); e.projection[11] = -1; e.projection[14] = -2 * f * n / (f - n);
        e.hands.struct_size = sizeof e.hands;
        e.input.struct_size = sizeof e.input;
        glViewport(0, 0, W, H);
        if (!fm_vr_debug_draw(&e)) { fprintf(stderr, "scene_draw failed\n"); return 1; }
        glFinish();
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px);
        char path[512];
        snprintf(path, sizeof path, "%s_%d.ppm", prefix, v);
        FILE *o = fopen(path, "wb");
        if (!o) return 1;
        fprintf(o, "P6\n%d %d\n255\n", W, H);
        for (int y = H - 1; y >= 0; y--) { memcpy(row, px + (size_t)y * W * 3, (size_t)W * 3); fwrite(row, 1, (size_t)W * 3, o); }
        fclose(o);
    }
    return 0;
}
