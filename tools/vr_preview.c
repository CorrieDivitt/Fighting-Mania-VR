/*
 * vr_preview.c - draw the VR cabinet (port/fm_vr.c) with no headset, to PPM
 * images, for checking the model. Development tool, not part of the game.
 *
 * Linux, SDL2 (a hidden window; under Xvfb if there is no display):
 *   gcc -std=gnu99 -O1 -o /tmp/vr_preview tools/vr_preview.c port/fm_vr.c port/fm_vr_model.c port/fm_sfx.c \
 *       -Iport -Iruntime573/include -Ipsxrecomp/runtime/include \
 *       $(sdl2-config --cflags --libs) -lGL -lm \
 *       -Wl,--wrap=glDrawArrays,--wrap=glDrawElements,--wrap=SDL_GL_GetProcAddress
 *   FM573_DATA=data573 /tmp/vr_preview out_prefix [pad_out 0..1] [lamps hex] [gloves 0/1] [selftest 0/1]
 * Writes out_prefix_0.ppm ... _14.ppm: player's eye, front right, down into the
 * recess, the control panel, the left side, the marquee, the room from behind
 * the player, the player's eye looking down at the gloves, and a close view of
 * the top left pad, the room light slider (_9), the pad lamp slider (_10) the back of the top left pad (_11), the POP topper from the player's eye (_12),
 * the instruction card close up (_13), the whole machine from the back of the room (_14),
 * and in the den (the default room) the retro TV corner (_15), the bookshelf (_16), the back wall (_17),
 * the hand panel (_18) and the player's eye turned right toward the performance monitor (_19). FM573_VR_PERF=1 shows the performance monitor in every view.
 * The topper and the card need data573/vr_art_topper.fmt and vr_art_card.fmt
 * (tools/make_vr_art.py). With gloves = 1
 * the left glove rests on Start and the right one is on the top right pad.
 * With selftest = 1 it instead drives the floor grab, the light slider and
 * the glove fit with made-up controller input and checks what was saved.
 * The board and OpenXR calls fm_vr.c makes are replaced by the stubs below.
 * Each saved view also prints "COUNT view N: D draws, T triangles" (one eye),
 * split by shader program; the linker --wrap options above do the counting.
 * RENDER SCALE makes the saved views smaller, as the headset's eye image.
 * FM573_VR_MENU_OPEN=10 opens the pause menu's GRAPHICS page; compile with
 * -DFM_VR_QUEST_MENU to show the Quest's two extra lines on it.
 * FM573_PREVIEW_KEYS=... then presses the menu's buttons (see main).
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
static int s_buzzes;
int psx_mod_openxr_haptic(uint32_t h, float a, uint32_t ms) { (void)h; (void)a; (void)ms; s_buzzes++; return 0; }
void psx_mod_openxr_recenter(void) {}
uint32_t psx_mod_display_height(void) { return 240; }
int psx_mod_hold(int (*keep)(void *), void *user) { (void)keep; (void)user; return 0; }
void sys573_set_pad_speed(sys573 *s, double units) { (void)s; (void)units; }
int fm_board_skip_warnings(int set) { static int on = 1; if (set >= 0) on = set; return on; }
int fm_image_load_fit(const char *path, float aspect, int max_w, unsigned char **out, int *w, int *h) { (void)path; (void)aspect; (void)max_w; *out = 0; *w = *h = 0; return 0; }
int fm_board_free_play(int set) { static int on = 1; if (set >= 0) on = set; return on; }
int fm_board_idle_skip(int set) { static int on; if (set >= 0) on = set; return on; }
int fm_board_fast_booting(void) { return 0; }
/* Sprite layers: FM573_PREVIEW_SPRITES=file gives the game's sprites
 * (int32 count; per sprite int32 layer, w, h, float x0, y0, x1, y1 on the
 * picture, then w*h RGBA). Made from a census with your own game; never commit one. */
int psx_mod_sprite_rules(const PSXModSpriteRule *r, int n) { (void)r; (void)n; return 1; }
uint8_t psx_mod_read_byte(uint32_t a) { return a == 0x80180A2Cu ? 3 : 0; }   /* "in play", for the depth layers */
int psx_mod_sprite_frame(PSXModSprite *out, int max, uint8_t *pool, uint32_t pool_texels, uint32_t *seq) {
    static PSXModSprite sp[64]; static uint8_t *px; static uint32_t used; static int n = -1;
    if (n < 0) {
        n = 0;
        px = (uint8_t *)malloc((size_t)PSX_MOD_SPRITE_POOL * 4u);
        const char *fn = getenv("FM573_PREVIEW_SPRITES");
        FILE *f = fn && *fn && px ? fopen(fn, "rb") : NULL;
        int32_t cnt = 0;
        if (f && fread(&cnt, 4, 1, f) == 1)
            for (int i = 0; i < cnt && n < 64; i++) {
                int32_t hd[3]; float b[4];
                if (fread(hd, 4, 3, f) != 3 || fread(b, 4, 4, f) != 4) break;
                PSXModSprite *o = &sp[n];
                memset(o, 0, sizeof *o);
                /* hd[0]: layer tag | draw-order key << 8 */
                o->layer = (uint8_t)(hd[0] & 0xFF); o->key = (uint16_t)(hd[0] >> 8);
                o->w = (uint16_t)hd[1]; o->h = (uint16_t)hd[2];
                o->nv = 4; o->flags = PSX_MOD_SPRITE_TEXTURED;
                for (int c = 0; c < 4; c++) o->color[c] = 0x808080;
                o->s[0] = 0; o->t[0] = 0; o->s[1] = 1; o->t[1] = 0; o->s[2] = 0; o->t[2] = 1; o->s[3] = 1; o->t[3] = 1;
                o->x[0] = b[0]; o->y[0] = b[1]; o->x[1] = b[2]; o->y[1] = b[1];
                o->x[2] = b[0]; o->y[2] = b[3]; o->x[3] = b[2]; o->y[3] = b[3];
                if (used + (uint32_t)o->w * o->h > PSX_MOD_SPRITE_POOL) break;
                o->pix = used;
                if (fread(px + (size_t)used * 4u, 4, (size_t)o->w * o->h, f) != (size_t)o->w * o->h) break;
                used += (uint32_t)o->w * o->h;
                n++;
            }
        if (f) fclose(f);
    }
    if (seq) *seq = 1;
    int k = n < max ? n : max;
    if (out) for (int i = 0; i < k; i++) out[i] = sp[i];
    if (pool && px) memcpy(pool, px, (size_t)(used < pool_texels ? used : pool_texels) * 4u);
    return out ? k : n;
}
static int s_mirror_keep;
int psx_mod_openxr_mirror_vsync(int keep) { if (keep >= 0) s_mirror_keep = keep ? 1 : 0; return s_mirror_keep; }
int psx_mod_openxr_hand_joints(PSXModOpenXRHandJoints *j) { (void)j; return 0; }
int psx_mod_openxr_hand_mesh(uint32_t hand, PSXModOpenXRHandMesh *m) { (void)hand; (void)m; return 0; }
int psx_mod_openxr_refresh_rates(float *out, int max) { (void)out; (void)max; return 0; }
float psx_mod_openxr_refresh_rate(void) { return 0.0f; }
void psx_mod_openxr_request_refresh_rate(float hz) { (void)hz; }
static float s_render_scale = 1.0f;   /* as the runtime: the views are drawn (and saved) that much smaller */
void psx_mod_openxr_render_scale(float scale) { s_render_scale = scale < 0.5f ? 0.5f : scale > 1.0f ? 1.0f : scale; }

/* ------------------------------------------------- draw and triangle counts */
/* The draws are GL 1.1 calls fm_vr.c links to directly, glUseProgram and
 * glCreateProgram come through SDL_GL_GetProcAddress: all wrapped here.
 * Programs are named by the order fm_vr.c creates them. */
#define NPROG 8
static const char *const k_prog[NPROG] = { "main", "hands", "skinned", "room", "carpet-bake", "prog6", "prog7", "other" };
static GLuint s_prog_id[NPROG - 1];
static int s_nprog, s_cur = NPROG - 1;
static long s_draws[NPROG], s_tris[NPROG];
static PFNGLUSEPROGRAMPROC s_real_use;
static PFNGLCREATEPROGRAMPROC s_real_create;
static GLuint APIENTRY count_create(void) {
    GLuint p = s_real_create();
    if (s_nprog < NPROG - 1) s_prog_id[s_nprog++] = p;
    return p;
}
static void APIENTRY count_use(GLuint p) {
    s_cur = NPROG - 1;
    for (int i = 0; i < s_nprog; i++) if (s_prog_id[i] == p) s_cur = i;
    s_real_use(p);
}
void *__real_SDL_GL_GetProcAddress(const char *name);
void *__wrap_SDL_GL_GetProcAddress(const char *name) {
    void *p = __real_SDL_GL_GetProcAddress(name);
    if (p && !strcmp(name, "glUseProgram")) { s_real_use = (PFNGLUSEPROGRAMPROC)p; return (void *)count_use; }
    if (p && !strcmp(name, "glCreateProgram")) { s_real_create = (PFNGLCREATEPROGRAMPROC)p; return (void *)count_create; }
    return p;
}
static void count_add(GLenum mode, GLsizei n) {
    s_draws[s_cur]++;
    if (mode == GL_TRIANGLES) s_tris[s_cur] += n / 3;
    else if ((mode == GL_TRIANGLE_STRIP || mode == GL_TRIANGLE_FAN) && n > 2) s_tris[s_cur] += n - 2;
}
void __real_glDrawArrays(GLenum mode, GLint first, GLsizei n);
void __wrap_glDrawArrays(GLenum mode, GLint first, GLsizei n) { count_add(mode, n); __real_glDrawArrays(mode, first, n); }
void __real_glDrawElements(GLenum mode, GLsizei n, GLenum type, const void *idx);
void __wrap_glDrawElements(GLenum mode, GLsizei n, GLenum type, const void *idx) { count_add(mode, n); __real_glDrawElements(mode, n, type, idx); }
static void count_print(int view) {
    long d = 0, t = 0;
    for (int i = 0; i < NPROG; i++) { d += s_draws[i]; t += s_tris[i]; }
    printf("COUNT view %d: %ld draws, %ld triangles |", view, d, t);
    for (int i = 0; i < NPROG; i++) if (s_draws[i]) printf(" %s %ld/%ld", k_prog[i], s_draws[i], s_tris[i]);
    printf("\n");
}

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
    const int W0 = 900, W = W0, H = W0;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_Window *win = SDL_CreateWindow("vr_preview", 0, 0, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : NULL;
    if (!ctx) { fprintf(stderr, "GL: %s\n", SDL_GetError()); return 1; }
    /* A made-up marquee picture: an orange frame, red stripes, a green block
     * and an orange checker, so every colour and both directions show. */
    for (int y = 0; y < SYS573_DOT_ROWS; y++)
        for (int x = 0; x < SYS573_DOT_COLS; x++) {
            int edge = x == 0 || y == 0 || x == SYS573_DOT_COLS - 1 || y == SYS573_DOT_ROWS - 1;
            int red = edge || (x >= 3 && x < 22 && ((x + y) % 4) < 2 && y >= 2 && y < 14) || (x >= 44 && x < 61 && ((x ^ y) & 1) && y >= 2 && y < 14);
            int green = edge || (x >= 25 && x < 41 && y >= 3 && y < 13 && !(x == 30 && y > 8)) || (x >= 44 && x < 61 && ((x ^ y) & 1) && y >= 2 && y < 14);
            if (red) s_out.dot_red[y] |= 1ull << (63 - x);
            if (green) s_out.dot_green[y] |= 1ull << (63 - x);
        }
    s_out.dot_frames = 1;
    fm_vr_poll((sys573 *)&s_out, 0);     /* any non-NULL board: the stubs ignore it */

    /* A stand-in for the game picture: colour bars over a grey ramp. */
    GLuint tex = 0;
    {
        static unsigned char img[48][64][4];
        static const unsigned char bars[8][3] = { {235,235,235}, {235,235,16}, {16,235,235}, {16,235,16},
                                                  {235,16,235}, {235,16,16}, {16,16,235}, {16,16,16} };
        for (int y = 0; y < 48; y++)
            for (int x = 0; x < 64; x++) {
                const unsigned char *c = bars[x / 8];
                unsigned char g = (unsigned char)(x * 4);
                img[y][x][0] = y < 12 ? g : c[0]; img[y][x][1] = y < 12 ? g : c[1];
                img[y][x][2] = y < 12 ? g : c[2]; img[y][x][3] = 255;
            }
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 48, 0, GL_RGBA, GL_UNSIGNED_BYTE, img);
        /* FM573_PREVIEW_PICTURE=file.ppm (binary P6): use it as the game's
         * picture instead of the bars (your own screenshot; never commit one). */
        const char *pic = getenv("FM573_PREVIEW_PICTURE");
        FILE *pf = pic && *pic ? fopen(pic, "rb") : NULL;
        int pw = 0, ph = 0, pmax = 0;
        if (pf && fscanf(pf, "P6 %d %d %d", &pw, &ph, &pmax) == 3 && pw > 0 && ph > 0 && pw <= 4096 && ph <= 4096 && pmax == 255) {
            unsigned char *rgb = (unsigned char *)malloc((size_t)pw * ph * 3), *rgba = (unsigned char *)malloc((size_t)pw * ph * 4);
            fgetc(pf);
            if (rgb && rgba && fread(rgb, 3, (size_t)pw * ph, pf) == (size_t)pw * ph) {
                for (int y = 0; y < ph; y++)        /* bottom row first, like the runtime's picture */
                    for (int x = 0; x < pw; x++) {
                        const unsigned char *in = rgb + ((size_t)(ph - 1 - y) * pw + x) * 3;
                        unsigned char *out = rgba + ((size_t)y * pw + x) * 4;
                        out[0] = in[0]; out[1] = in[1]; out[2] = in[2]; out[3] = 255;
                    }
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pw, ph, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
            }
            free(rgb); free(rgba);
        }
        if (pf) fclose(pf);
    }
    int gloves = argc > 4 ? atoi(argv[4]) : 0;

    /* Eye positions and targets in the scene's own space: the origin is the
     * head at recentre (identity pose), 1.65 m above the floor and 0.40 m in
     * front of the cabinet. */
#define NVIEWS 20
    const float views[NVIEWS][6] = {
        { 0.0f, 0.0f, 0.0f,    0.0f, -0.35f, -1.0f },   /* player's eye */
        { 1.5f, 0.0f, 0.75f,   0.0f, -0.55f, -0.8f },   /* front right */
        { 0.0f, 0.22f, 0.10f,  0.0f, -0.45f, -0.95f },  /* looking down into the recess */
        { 0.0f, -0.45f, 0.05f, 0.0f, -0.82f, -0.60f },  /* the control panel */
        { -2.2f, -0.6f, -0.9f, 0.0f, -0.7f, -1.0f },    /* the left side */
        { 0.0f, -0.15f, 0.25f, 0.0f, 0.18f, -0.60f },   /* the marquee */
        { 1.6f, 0.2f, 2.4f,    0.0f, -0.6f, -1.0f },    /* the room, from behind the player */
        { 0.0f, 0.0f, 0.0f,    0.0f, -0.75f, -0.75f },  /* player's eye, looking down at the gloves */
        { -0.06f, -0.06f, -0.36f, -0.22f, -0.137f, -0.70f }, /* close on the top left pad and its lamp */
        { 0.20f, -0.30f, -0.05f, 0.47f, -0.50f, -0.74f },   /* the room light slider on the right side */
        { -0.26f, -0.30f, -0.05f, -0.53f, -0.50f, -0.74f }, /* the pad lamp and blacklight sliders on the left side */
        { -0.16f, -0.10f, -0.86f, -0.22f, -0.137f, -0.70f }, /* the back of the top left pad, from inside the recess */
        { 0.0f, 0.0f, 0.0f,    0.0f, 0.60f, -0.64f },   /* player's eye, looking up at the POP topper */
        { 0.0f, -0.50f, -0.40f, 0.0f, -0.66f, -0.985f }, /* close on the instruction card under the monitor */
        { 0.0f, 0.35f, 2.20f,  0.0f, -0.25f, -0.60f },  /* the whole machine from the back of the room */
        { -0.60f, -0.05f, 2.10f, 1.70f, -0.90f, 0.85f }, /* the den's retro corner: TV, beanbag, rug */
        { 0.40f, -0.20f, 1.80f, -2.30f, -0.75f, 0.45f },  /* the den's bookshelf and left wall */
        { 0.00f, -0.10f, 0.20f,  0.0f, 0.40f, -1.20f },   /* looking up at the back wall: posters, pot lights, lamp */
        { 0.42f, -0.42f, -0.10f, 0.615f, -0.48f, -0.75f }, /* the hand panel beside the room light slider */
        { 0.0f, 0.0f, 0.0f,    0.55f, -0.20f, -0.75f },  /* player's eye turned right: the performance monitor */
    };
    if (argc > 5 && atoi(argv[5])) {
        /* Self-test of the two in-headset controls, with made-up controller
         * data: push the light slider to the top, then hold both grips and
         * raise the hands 0.20 m. fm_vr.c saves both to FM573_DATA/vr_settings.txt
         * (point FM573_DATA at a scratch folder holding the .fmm files). */
        const float knob_y = 1.0f + 0.3f * 0.57735f;
        const float steps[8][8] = {
            /* left palm xyz,           right palm xyz (scene space),            grips, - */
            { -0.3f, -0.5f, -0.3f,  0.495f, knob_y - 1.65f, -0.649f,  0, 0 },   /* right glove on the knob */
            { -0.3f, -0.5f, -0.3f,  0.495f, 1.20f - 1.65f, -0.649f,  0, 0 },
            { -0.3f, -0.5f, -0.3f,  0.495f, 1.34f - 1.65f, -0.649f,  0, 0 },    /* pushed past the top */
            { -0.3f, -0.5f, -0.3f,  0.200f, 1.34f - 1.65f, -0.300f,  0, 0 },    /* let go */
            { -0.2f, -0.5f, -0.3f,  0.200f, -0.5f, -0.300f,  1, 0 },            /* both grips */
            { -0.2f, -0.4f, -0.3f,  0.200f, -0.4f, -0.300f,  1, 0 },
            { -0.2f, -0.3f, -0.3f,  0.200f, -0.3f, -0.300f,  1, 0 },            /* hands 0.20 m higher */
            { -0.2f, -0.3f, -0.3f,  0.200f, -0.3f, -0.300f,  0, 0 },            /* release */
        };
        for (int i = 0; i < 8; i++) {
            PSXModOpenXRSceneEye e;
            memset(&e, 0, sizeof e);
            e.struct_size = sizeof e; e.width = W; e.height = H; e.frame = (uint64_t)i;
            look_at(e.view, views[0], views[0] + 3);
            e.projection[0] = e.projection[5] = 1; e.projection[10] = -1; e.projection[11] = -1; e.projection[14] = -0.1f;
            e.hands.struct_size = sizeof e.hands; e.hands.focused = 1;
            e.input.struct_size = sizeof e.input; e.input.focused = 1;
            e.input.squeeze[0] = e.input.squeeze[1] = steps[i][6];
            for (int h = 0; h < 2; h++)
                for (int k = 0; k < 2; k++) {
                    PSXModTrackedPose *p = &e.hands.pose[h][k];
                    p->active = 1; p->flags = 15u;
                    memcpy(p->position_m, &steps[i][h * 3], 3 * sizeof(float));
                    p->orientation_xyzw[3] = 1;
                }
            if (!fm_vr_debug_draw(&e)) { fprintf(stderr, "scene_draw failed\n"); return 1; }
        }
        /* Glove fit: hold X 1.2 s, let go, right stick up 1 s (tip +40
         * degrees), left stick up 0.5 s (slide 3 cm forward), X again: saved. */
        for (int i = 0; i < 87 + 72 + 36 + 2; i++) {
            PSXModOpenXRSceneEye e;
            memset(&e, 0, sizeof e);
            e.struct_size = sizeof e; e.width = W; e.height = H; e.frame = (uint64_t)(100 + i);
            look_at(e.view, views[0], views[0] + 3);
            e.projection[0] = e.projection[5] = 1; e.projection[10] = -1; e.projection[11] = -1; e.projection[14] = -0.1f;
            e.hands.struct_size = sizeof e.hands; e.hands.focused = 1;
            e.input.struct_size = sizeof e.input; e.input.focused = 1;
            e.input.active[0] = e.input.active[1] = 1;
            if (i < 86) e.input.buttons[0] = PSX_MOD_XR_PRIMARY;
            else if (i < 87) e.input.buttons[0] = 0;
            else if (i < 87 + 72) e.input.stick[1][1] = 1.0f;
            else if (i < 87 + 72 + 36) e.input.stick[0][1] = 1.0f;
            else if (i == 87 + 72 + 36 + 1) e.input.buttons[0] = PSX_MOD_XR_PRIMARY;
            if (!fm_vr_debug_draw(&e)) { fprintf(stderr, "scene_draw failed\n"); return 1; }
        }
        const char *dir = getenv("FM573_DATA");
        char path[512];
        float fl = -9, li = -9, gp = -99, gf = -9, v;
        char key[32];
        snprintf(path, sizeof path, "%s/vr_settings.txt", dir && *dir ? dir : "data573");
        FILE *sf = fopen(path, "r");
        while (sf && fscanf(sf, "%31s %f", key, &v) == 2) {
            if (!strcmp(key, "floor")) fl = v;
            if (!strcmp(key, "light")) li = v;
            if (!strcmp(key, "glove_pitch")) gp = v;
            if (!strcmp(key, "glove_fwd")) gf = v;
        }
        if (sf) fclose(sf);
        int ok = fabsf(fl - 0.20f) < 0.001f && fabsf(li - 3.0f) < 0.001f && fabsf(gp - 40.0f) < 1.0f && fabsf(gf - 0.030f) < 0.002f;
        printf("selftest: floor %.3f (want 0.200), light %.3f (want 3.000), glove pitch %.1f (want 40), glove forward %.3f (want 0.030), %d vibrations: %s\n",
               (double)fl, (double)li, (double)gp, (double)gf, s_buzzes, ok ? "PASS" : "FAIL");
        return ok ? 0 : 1;
    }
    unsigned char *px = (unsigned char *)malloc((size_t)W * H * 3), *row = (unsigned char *)malloc((size_t)W * 3);
    /* With FM573_VR_PERF=1, draw 60 frames first (11.1 ms apart) so the
     * performance monitor has something to show in the views. */
    uint64_t when = 1000000000ull;
    const char *perf = getenv("FM573_VR_PERF");
    int warm = perf && *perf && *perf != '0' ? 60 : 2;   /* 2: one-time setup draws stay out of the counts */
    /* FM573_PREVIEW_KEYS=udlrab...: the pause menu driven with made-up sticks
     * and buttons before the views (with FM573_VR_MENU_OPEN): u/d/l/r the
     * right stick, a the A button, b the B button. One frame each, then one
     * with nothing held. */
    const char *keys = getenv("FM573_PREVIEW_KEYS");
    for (int i = 0, n = keys ? (int)strlen(keys) * 2 + 2 : 0; i < n; i++) {
        PSXModOpenXRSceneEye e;
        memset(&e, 0, sizeof e);
        when += 11111111ull;
        e.predicted_time = when; e.struct_size = sizeof e; e.width = W0; e.height = W0;
        look_at(e.view, views[0], views[0] + 3);
        e.projection[0] = e.projection[5] = 1; e.projection[10] = -1; e.projection[11] = -1; e.projection[14] = -0.1f;
        e.hands.struct_size = sizeof e.hands; e.hands.focused = 1;
        e.input.struct_size = sizeof e.input; e.input.focused = 1;
        e.input.active[0] = e.input.active[1] = 1;
        e.game_texture = tex; e.game_width = 64; e.game_height = 48;
        const char k = i >= 2 && !(i & 1) ? keys[i / 2 - 1] : 0;
        if (k == 'u') e.input.stick[1][1] = 1.0f;
        if (k == 'd') e.input.stick[1][1] = -1.0f;
        if (k == 'l') e.input.stick[1][0] = -1.0f;
        if (k == 'r') e.input.stick[1][0] = 1.0f;
        if (k == 'a') e.input.buttons[1] = PSX_MOD_XR_PRIMARY;
        if (k == 'b') e.input.buttons[1] = PSX_MOD_XR_SECONDARY;
        glViewport(0, 0, W0, W0);
        if (!fm_vr_debug_draw(&e)) { fprintf(stderr, "scene_draw failed\n"); return 1; }
    }
    for (int v = -warm; v < NVIEWS; v++) {
        const int W = (int)((float)W0 * s_render_scale + 0.5f) & ~1, H = W;
        PSXModOpenXRSceneEye e;
        memset(&e, 0, sizeof e);
        when += 11111111ull;
        e.predicted_time = when;
        e.struct_size = sizeof e; e.width = W; e.height = H;
        int vv = v < 0 ? 0 : v;
        look_at(e.view, views[vv], views[vv] + 3);
        for (int k = 0; k < 3; k++) e.eye_position_m[k] = views[vv][k];
        float n = 0.05f, f = 50.0f, t = tanf(0.5f * 1.2f);   /* about 69 degrees */
        e.projection[0] = 1 / t; e.projection[5] = 1 / t;
        e.projection[10] = -(f + n) / (f - n); e.projection[11] = -1; e.projection[14] = -2 * f * n / (f - n);
        e.hands.struct_size = sizeof e.hands;
        e.input.struct_size = sizeof e.input;
        e.game_texture = tex; e.game_width = 64; e.game_height = 48;
        if (gloves) {
            /* Left: tipped 30 degrees down, the mitt resting on Start. Right:
             * level, knuckles on the top right pad. Aim = the punch line; the
             * grip pose is the same place, tipped up as on a real controller. */
            const float pos[2][3] = { { 0.0f, 0.940f - 1.65f, -0.173f - 0.40f }, { 0.18f, 1.50f - 1.65f, -0.185f - 0.40f } };
            const float pitch[2] = { -0.5236f, 0.0f };
            e.hands.focused = 1;
            for (int h = 0; h < 2; h++)
                for (int k = 0; k < 2; k++) {
                    PSXModTrackedPose *p = &e.hands.pose[h][k];
                    float a = pitch[h] + (k == PSX_MOD_XR_GRIP_POSE ? 0.87f : 0.0f);
                    p->active = 1; p->flags = 15u;
                    memcpy(p->position_m, pos[h], sizeof pos[h]);
                    p->orientation_xyzw[0] = sinf(a * 0.5f); p->orientation_xyzw[3] = cosf(a * 0.5f);
                }
        }
        glViewport(0, 0, W, H);
        memset(s_draws, 0, sizeof s_draws);
        memset(s_tris, 0, sizeof s_tris);
        if (!fm_vr_debug_draw(&e)) { fprintf(stderr, "scene_draw failed\n"); return 1; }
        if (v < 0) continue;
        count_print(v);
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
