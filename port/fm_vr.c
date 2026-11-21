/*
 * fm_vr.c - the Fighting Mania cabinet in VR (R7).
 *
 * Draws through psxrecomp573's host scene layer (psx_mod_openxr_scene): the
 * cabinet at its real size with the game on its monitor, the six punch pads
 * swinging out on their hinges and lighting as the game drives them, the
 * Start and Select buttons with their lamps, and gloves on the controllers.
 * A fist that reaches a swung-out pad punches it; a fist on a button presses it.
 *
 * Touch buttons: either stick left/right = Select L/R, A = Start, Y = coin,
 * right stick click = Test (buttons_update below).
 *
 * Threads: scene_draw runs on psxrecomp's XR thread (its own shared GL
 * context, at the headset's frame rate); fm_vr_poll and the fm_vr_pads /
 * fm_vr_buttons readers run on the emulation thread. They share only the
 * published bit masks.
 *
 * Opt-in: set FM573_VR=1 (and PSX_OPENXR_ENABLE=1 for the GL 4.6 context
 * OpenXR needs) on a build configured with -DPSX_OPENXR=ON. Without a headset
 * or runtime the game stays flat, as before.
 *
 * Placement: the player stands FM_VR_STAND in front of the cabinet, where the
 * head was at recentre, with the floor FM_VR_EYE_HEIGHT below that point (XR
 * LOCAL space has no floor). FM573_VR_HEIGHT overrides it in metres.
 *
 * Sizes come from Konami's operator's manual (GQ918-JA, p.8 elevations):
 * 870 x 1,240 x 1,905 mm, pad rows and hinge line measured off the drawings.
 * The pad is jencolr's replica shell (tools/make_vr_models.py writes
 * data573/vr_pad_shell.fmm and vr_pad_led.fmm from the Thingiverse STLs,
 * CC BY-SA); without those files a plain block stands in. The cabinet body
 * is still plain boxes.
 */
#include "fm_vr.h"

#include "sys573.h"
#include "mod_plugins.h"
#include "psx_sdl.h"
#if defined(PSX_SDL3)
#include <SDL3/SDL_opengl.h>
#else
#include <SDL_opengl.h>
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FM573_DATA_DIR
#define FM573_DATA_DIR "data573"
#endif

/* ---------------------------------------------------------------- layout */
/* Cabinet frame: origin on the floor at the middle of the cabinet's front,
 * +x right, +y up, -z into the cabinet. Metres. */
#define CAB_W        0.870f
#define CAB_H        1.905f
#define CAB_D        1.240f
#define FM_VR_STAND  0.45f    /* head at recentre to the cabinet front */
#define FM_VR_EYE_HEIGHT 1.65f
/* The pads hang on a plane that leans back: at SHELF_H it is DECK_Z0 behind
 * the front, and it recedes DECK_SLOPE per metre of height (13.7 degrees). */
#define SHELF_H      0.765f
#define DECK_Z0      0.150f
#define DECK_SLOPE   0.2447f
#define RECESS_TOP_H 1.690f   /* underside of the marquee box */
static const float k_row_h[3] = { 1.513f, 1.265f, 1.017f };   /* pad row heights */
#define HINGE_X      0.312f   /* hinge axis from the centre line */
#define PAD_GAP      0.018f   /* hinge axis to the pad's near edge */
#define PAD_LEN      0.225f   /* pad, hinge side to far side */
#define PAD_WIDE     0.194f
#define PAD_THICK    0.075f
#define PAD_SWING    1.5708f  /* folded against the side wall to facing the player */
#define PAD_HIT_R    0.125f   /* a fist this close to a pad's centre is on it */
#define PAD_HIT_MIN  0.25f    /* the pad must be at least this far out (0..1) */
#define MONITOR_W    0.406f   /* 20-inch 4:3 picture */
#define MONITOR_H    0.305f
#define MONITOR_BACK 0.270f   /* behind the hinge plane */
#define BUTTON_Y     0.815f   /* top of the shelf the buttons sit on */
#define BUTTON_Z    -0.070f
#define BUTTON_DX    0.075f   /* Select buttons either side of Start */
#define BUTTON_HIT_R 0.045f

/* ------------------------------------------------------------- GL loading */
#define GLF(type, name) static type p_##name;
GLF(PFNGLCREATESHADERPROC, glCreateShader)
GLF(PFNGLSHADERSOURCEPROC, glShaderSource)
GLF(PFNGLCOMPILESHADERPROC, glCompileShader)
GLF(PFNGLGETSHADERIVPROC, glGetShaderiv)
GLF(PFNGLCREATEPROGRAMPROC, glCreateProgram)
GLF(PFNGLATTACHSHADERPROC, glAttachShader)
GLF(PFNGLLINKPROGRAMPROC, glLinkProgram)
GLF(PFNGLGETPROGRAMIVPROC, glGetProgramiv)
GLF(PFNGLDELETESHADERPROC, glDeleteShader)
GLF(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation)
GLF(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)
GLF(PFNGLUSEPROGRAMPROC, glUseProgram)
GLF(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv)
GLF(PFNGLUNIFORM4FPROC, glUniform4f)
GLF(PFNGLUNIFORM1IPROC, glUniform1i)
GLF(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)
GLF(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)
GLF(PFNGLGENBUFFERSPROC, glGenBuffers)
GLF(PFNGLBINDBUFFERPROC, glBindBuffer)
GLF(PFNGLBUFFERDATAPROC, glBufferData)
GLF(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)
GLF(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)
GLF(PFNGLACTIVETEXTUREPROC, glActiveTexture)
GLF(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)

static int gl_load(void) {
#define L(name) if (!(p_##name = (void *)SDL_GL_GetProcAddress(#name))) return 0;
    L(glCreateShader) L(glShaderSource) L(glCompileShader) L(glGetShaderiv)
    L(glCreateProgram) L(glAttachShader) L(glLinkProgram) L(glGetProgramiv)
    L(glDeleteShader) L(glBindAttribLocation) L(glGetUniformLocation) L(glUseProgram)
    L(glUniformMatrix4fv) L(glUniform4f) L(glUniform1i) L(glGenVertexArrays)
    L(glBindVertexArray) L(glGenBuffers) L(glBindBuffer) L(glBufferData)
    L(glEnableVertexAttribArray) L(glVertexAttribPointer) L(glActiveTexture)
    L(glBindFramebuffer)
#undef L
    return 1;
}

/* ---------------------------------------------------------------- shaders */
/* mode 0: lit colour, 1: game texture (u_color.rgb = brightness), 2: unlit
 * colour. Colours are display-encoded sRGB; a linear-only swapchain gets them
 * decoded (u_linear). */
static const char *k_vs =
    "#version 330 core\n"
    "in vec3 a_pos; in vec3 a_nrm; in vec2 a_uv;\n"
    "uniform mat4 u_mvp; uniform mat4 u_model;\n"
    "out vec3 v_nrm; out vec2 v_uv;\n"
    "void main(){ v_nrm = mat3(u_model) * a_nrm; v_uv = a_uv;\n"
    "  gl_Position = u_mvp * vec4(a_pos, 1.0); }\n";
static const char *k_fs =
    "#version 330 core\n"
    "in vec3 v_nrm; in vec2 v_uv; out vec4 o;\n"
    "uniform vec4 u_color; uniform int u_mode; uniform int u_linear; uniform sampler2D u_tex;\n"
    "void main(){ vec3 c;\n"
    "  if (u_mode == 1) c = texture(u_tex, v_uv).rgb * u_color.rgb;\n"
    "  else if (u_mode == 2) c = u_color.rgb;\n"
    "  else { vec3 n = normalize(v_nrm);\n"
    "    float l = 0.35 + 0.65 * max(dot(n, normalize(vec3(0.3, 0.8, 0.5))), 0.0);\n"
    "    c = u_color.rgb * l; }\n"
    "  if (u_linear != 0) c = pow(max(c, vec3(0.0)), vec3(2.2));\n"
    "  o = vec4(c, 1.0); }\n";

typedef struct { float m[16]; } mat4;

static mat4 m_mul(mat4 a, mat4 b) {
    mat4 r;
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    return r;
}
static mat4 m_identity(void) { mat4 r; memset(&r, 0, sizeof r); r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
static mat4 m_translate(float x, float y, float z) { mat4 r = m_identity(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
static mat4 m_scale(float x, float y, float z) { mat4 r = m_identity(); r.m[0] = x; r.m[5] = y; r.m[10] = z; return r; }
static mat4 m_quat(const float q[4]) {
    float x = q[0], y = q[1], z = q[2], w = q[3];
    mat4 r = m_identity();
    r.m[0] = 1 - 2 * (y * y + z * z); r.m[4] = 2 * (x * y - z * w);     r.m[8] = 2 * (x * z + y * w);
    r.m[1] = 2 * (x * y + z * w);     r.m[5] = 1 - 2 * (x * x + z * z); r.m[9] = 2 * (y * z - x * w);
    r.m[2] = 2 * (x * z - y * w);     r.m[6] = 2 * (y * z + x * w);     r.m[10] = 1 - 2 * (x * x + y * y);
    return r;
}

/* Unit cube centred on the origin (36 vertices: pos, normal, uv). The +Z face
 * carries uv 0..1 so a scaled cube doubles as the screen quad. */
static const float k_cube[] = {
#define F(nx,ny,nz, ax,ay,az, bx,by,bz, cx,cy,cz, dx,dy,dz) \
    ax,ay,az,nx,ny,nz,0,0, bx,by,bz,nx,ny,nz,1,0, cx,cy,cz,nx,ny,nz,1,1, \
    ax,ay,az,nx,ny,nz,0,0, cx,cy,cz,nx,ny,nz,1,1, dx,dy,dz,nx,ny,nz,0,1,
    F(0,0,1,  -.5f,-.5f,.5f,  .5f,-.5f,.5f,  .5f,.5f,.5f,  -.5f,.5f,.5f)
    F(0,0,-1,  .5f,-.5f,-.5f, -.5f,-.5f,-.5f, -.5f,.5f,-.5f, .5f,.5f,-.5f)
    F(1,0,0,   .5f,-.5f,.5f,  .5f,-.5f,-.5f,  .5f,.5f,-.5f,  .5f,.5f,.5f)
    F(-1,0,0, -.5f,-.5f,-.5f, -.5f,-.5f,.5f, -.5f,.5f,.5f, -.5f,.5f,-.5f)
    F(0,1,0,  -.5f,.5f,.5f,   .5f,.5f,.5f,   .5f,.5f,-.5f, -.5f,.5f,-.5f)
    F(0,-1,0, -.5f,-.5f,-.5f, .5f,-.5f,-.5f, .5f,-.5f,.5f, -.5f,-.5f,.5f)
#undef F
};

static int s_ready = -1;            /* -1 not tried, 0 failed, 1 ready */
static GLuint s_prog;
static GLint u_mvp, u_model, u_color, u_mode, u_linear, u_tex;
static sys573 *s_board;
static volatile uint32_t s_vr_pads;     /* pads a fist is on, bit = pad */
static volatile uint32_t s_vr_touch;    /* cabinet buttons a fist is on (SYS573_BTN_*) */

/* A drawable: its own VAO/VBO, 8 floats per vertex (pos, normal, uv). */
typedef struct { GLuint vao, vbo; GLsizei count; } fm_mesh;
static fm_mesh s_cube, s_cyl, s_prism, s_pad_shell, s_pad_led;

static GLuint compile(GLenum type, const char *src) {
    GLuint sh = p_glCreateShader(type);
    p_glShaderSource(sh, 1, &src, NULL);
    p_glCompileShader(sh);
    GLint ok = 0;
    p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) { p_glDeleteShader(sh); return 0; }
    return sh;
}

static void mesh_upload(fm_mesh *m, const float *v8, size_t vertices) {
    p_glGenVertexArrays(1, &m->vao);
    p_glBindVertexArray(m->vao);
    p_glGenBuffers(1, &m->vbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vertices * 8 * sizeof(float)), v8, GL_STATIC_DRAW);
    for (GLuint i = 0; i < 3; i++) p_glEnableVertexAttribArray(i);
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)0);
    p_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(3 * sizeof(float)));
    p_glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(6 * sizeof(float)));
    m->count = (GLsizei)vertices;
}

/* Upright prism with n sides: radius 1 around +z, from z = 0 to z = 1, flat
 * side faces and a cap at z = 1. n = 24 reads as a cylinder. */
static void mesh_prism(fm_mesh *m, int n) {
    float *v = (float *)malloc((size_t)n * 9 * 8 * sizeof(float));
    if (!v) return;
    size_t k = 0;
#define PV(px,py,pz,nx,ny,nz) do { v[k++]=(px); v[k++]=(py); v[k++]=(pz); v[k++]=(nx); v[k++]=(ny); v[k++]=(nz); v[k++]=0; v[k++]=0; } while (0)
    for (int i = 0; i < n; i++) {
        float a0 = 6.2831853f * (float)i / (float)n, a1 = 6.2831853f * (float)(i + 1) / (float)n;
        float x0 = cosf(a0), y0 = sinf(a0), x1 = cosf(a1), y1 = sinf(a1);
        float am = (a0 + a1) * 0.5f, nx = cosf(am), ny = sinf(am);
        PV(x0, y0, 0, nx, ny, 0); PV(x1, y1, 0, nx, ny, 0); PV(x1, y1, 1, nx, ny, 0);
        PV(x0, y0, 0, nx, ny, 0); PV(x1, y1, 1, nx, ny, 0); PV(x0, y0, 1, nx, ny, 0);
        PV(0, 0, 1, 0, 0, 1);     PV(x0, y0, 1, 0, 0, 1);   PV(x1, y1, 1, 0, 0, 1);
    }
#undef PV
    mesh_upload(m, v, k / 8);
    free(v);
}

/* tools/make_vr_models.py output: "FMM1", uint32 count, count x 6 floats. */
static void mesh_load(fm_mesh *m, const char *name) {
    const char *dir = getenv("FM573_DATA");
    if (!dir || !*dir) dir = FM573_DATA_DIR;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char magic[4];
    uint32_t n = 0;
    if (fread(magic, 1, 4, f) == 4 && memcmp(magic, "FMM1", 4) == 0 &&
        fread(&n, 4, 1, f) == 1 && n > 0 && n <= 3000000u && n % 3u == 0) {
        float *in = (float *)malloc((size_t)n * 6 * sizeof(float));
        float *v = (float *)malloc((size_t)n * 8 * sizeof(float));
        if (in && v && fread(in, 6 * sizeof(float), n, f) == n) {
            for (uint32_t i = 0; i < n; i++) {
                memcpy(v + (size_t)i * 8, in + (size_t)i * 6, 6 * sizeof(float));
                v[(size_t)i * 8 + 6] = v[(size_t)i * 8 + 7] = 0;
            }
            mesh_upload(m, v, n);
        }
        free(in); free(v);
    }
    fclose(f);
}

static int gl_setup(void) {
    if (!gl_load()) return 0;
    GLuint vs = compile(GL_VERTEX_SHADER, k_vs), fs = compile(GL_FRAGMENT_SHADER, k_fs);
    if (!vs || !fs) return 0;
    s_prog = p_glCreateProgram();
    p_glAttachShader(s_prog, vs); p_glAttachShader(s_prog, fs);
    p_glBindAttribLocation(s_prog, 0, "a_pos");
    p_glBindAttribLocation(s_prog, 1, "a_nrm");
    p_glBindAttribLocation(s_prog, 2, "a_uv");
    p_glLinkProgram(s_prog);
    p_glDeleteShader(vs); p_glDeleteShader(fs);
    GLint ok = 0;
    p_glGetProgramiv(s_prog, GL_LINK_STATUS, &ok);
    if (!ok) return 0;
    u_mvp = p_glGetUniformLocation(s_prog, "u_mvp");
    u_model = p_glGetUniformLocation(s_prog, "u_model");
    u_color = p_glGetUniformLocation(s_prog, "u_color");
    u_mode = p_glGetUniformLocation(s_prog, "u_mode");
    u_linear = p_glGetUniformLocation(s_prog, "u_linear");
    u_tex = p_glGetUniformLocation(s_prog, "u_tex");
    mesh_upload(&s_cube, k_cube, sizeof k_cube / (8 * sizeof(float)));
    mesh_prism(&s_cyl, 24);
    mesh_prism(&s_prism, 3);
    mesh_load(&s_pad_shell, "vr_pad_shell.fmm");
    mesh_load(&s_pad_led, "vr_pad_led.fmm");
    return s_cube.count > 0;
}

/* ------------------------------------------------------------- the world */
static mat4 m_rot_x(float a) {
    mat4 r = m_identity();
    r.m[5] = cosf(a); r.m[6] = sinf(a); r.m[9] = -sinf(a); r.m[10] = cosf(a);
    return r;
}
static mat4 m_rot_z(float a) {
    mat4 r = m_identity();
    r.m[0] = cosf(a); r.m[1] = sinf(a); r.m[4] = -sinf(a); r.m[5] = cosf(a);
    return r;
}
static void m_point(const mat4 *m, float x, float y, float z, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = m->m[i] * x + m->m[4 + i] * y + m->m[8 + i] * z + m->m[12 + i];
}

/* Cabinet frame in raw XR LOCAL space: the recentre point turned to the
 * head's yaw at recentre and dropped to the floor is where the player stands;
 * the cabinet's front is FM_VR_STAND ahead of it. */
static mat4 cabinet_frame(const PSXModOpenXRSceneEye *e) {
    float q[4] = { 0, 0, 0, 1 };
    float px = 0, py = 0, pz = 0;
    if (e->origin_valid) {
        double x = e->origin_orientation_xyzw[0], y = e->origin_orientation_xyzw[1];
        double z = e->origin_orientation_xyzw[2], w = e->origin_orientation_xyzw[3];
        /* Forward (-z) rotated by the origin, flattened: yaw only. */
        double fx = -2 * (x * z + y * w), fz = -(1 - 2 * (x * x + y * y));
        double yaw = atan2(-fx, -fz);
        q[1] = (float)sin(yaw / 2); q[3] = (float)cos(yaw / 2);
        px = (float)e->origin_position_m[0]; py = (float)e->origin_position_m[1];
        pz = (float)e->origin_position_m[2];
    }
    float height = FM_VR_EYE_HEIGHT;
    const char *h = getenv("FM573_VR_HEIGHT");
    if (h && *h) { float v = (float)atof(h); if (v > 0.5f && v < 2.5f) height = v; }
    return m_mul(m_mul(m_translate(px, py - height, pz), m_quat(q)), m_translate(0, 0, -FM_VR_STAND));
}

static mat4 s_vp, s_cab, s_deck;   /* view-projection; cabinet frame; pad plane */

static void draw_mesh(const fm_mesh *mesh, mat4 model, float r, float g, float b, int mode) {
    if (!mesh->count) return;
    mat4 mvp = m_mul(s_vp, model);
    p_glBindVertexArray(mesh->vao);
    p_glUniformMatrix4fv(u_mvp, 1, GL_FALSE, mvp.m);
    p_glUniformMatrix4fv(u_model, 1, GL_FALSE, model.m);
    p_glUniform4f(u_color, r, g, b, 1);
    p_glUniform1i(u_mode, mode);
    glDrawArrays(GL_TRIANGLES, 0, mesh->count);
}

/* A box given by its centre and size, in the frame `f`. */
static void draw_box_in(mat4 f, float x, float y, float z, float sx, float sy, float sz,
                        float r, float g, float b, int mode) {
    draw_mesh(&s_cube, m_mul(f, m_mul(m_translate(x, y, z), m_scale(sx, sy, sz))), r, g, b, mode);
}

/* How far out a pad is, 0 (folded against the side wall) to 1 (facing the
 * player), from the board's position value: 50 at rest, 150 fully out. */
static float pad_out(int pad) {
    if (!s_board) return 0;
    double t = (sys573_pad_position(s_board, pad) - 50.0) / 100.0;
    return t < 0 ? 0.0f : t > 1 ? 1.0f : (float)t;
}

/* Pad frame in XR space: x from the hinge-side edge along the pad, y across
 * it, z out of its face. Pads 0-2 are the left column top to bottom, 3-5 the
 * right. The hinge axis runs up the leaning pad plane. */
static mat4 pad_frame(int pad, float out) {
    float side = pad < 3 ? 1.0f : -1.0f;              /* +1: swings toward +x */
    float a = out * PAD_SWING, sn = sinf(a), cs = cosf(a);
    float cos_t = 1.0f / sqrtf(1.0f + DECK_SLOPE * DECK_SLOPE);
    mat4 m = m_identity();
    /* columns: pad x = radial, pad y = normal x radial, pad z = normal */
    m.m[0] = side * sn; m.m[1] = 0;    m.m[2] = -cs;
    m.m[4] = 0;         m.m[5] = side; m.m[6] = 0;
    m.m[8] = side * cs; m.m[9] = 0;    m.m[10] = sn;
    m.m[12] = -side * HINGE_X + m.m[0] * PAD_GAP;
    m.m[13] = (k_row_h[pad % 3] - SHELF_H) / cos_t;
    m.m[14] = m.m[2] * PAD_GAP;
    return m_mul(s_deck, m);
}

/* Punches and button presses. Fist positions are in XR space. Evaluated once
 * per frame (eye 0, XR thread). Each fist that newly lands on a pad gets a
 * vibration: strong on a lit pad (the one to hit), lighter on any other. */
static uint32_t s_hand_pads[2], s_hand_buttons[2];
static const float k_button_x[3] = { -BUTTON_DX, 0.0f, BUTTON_DX };
static const uint32_t k_button_bit[3] = { SYS573_BTN_SELECT_L, SYS573_BTN_START, SYS573_BTN_SELECT_R };

static void hits_update(const float fist[2][3], const int fist_ok[2]) {
    uint32_t pads = 0, buttons = 0;
    uint8_t lamps = s_board ? sys573_get_outputs(s_board)->lamps : 0;
    float centre[SYS573_PAD_COUNT][3], out[SYS573_PAD_COUNT], button[3][3];
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        out[pad] = pad_out(pad);
        mat4 f = pad_frame(pad, out[pad]);
        m_point(&f, PAD_LEN * 0.5f, 0, PAD_THICK * 0.6f, centre[pad]);
    }
    for (int i = 0; i < 3; i++) m_point(&s_cab, k_button_x[i], BUTTON_Y + 0.01f, BUTTON_Z, button[i]);
    for (int hnd = 0; hnd < 2; hnd++) {
        uint32_t on_pads = 0, on_buttons = 0;
        for (int pad = 0; pad < SYS573_PAD_COUNT && fist_ok[hnd]; pad++) {
            float dx = fist[hnd][0] - centre[pad][0], dy = fist[hnd][1] - centre[pad][1];
            float dz = fist[hnd][2] - centre[pad][2];
            if (out[pad] >= PAD_HIT_MIN && dx * dx + dy * dy + dz * dz < PAD_HIT_R * PAD_HIT_R)
                on_pads |= 1u << pad;
        }
        for (int i = 0; i < 3 && fist_ok[hnd]; i++) {
            float dx = fist[hnd][0] - button[i][0], dy = fist[hnd][1] - button[i][1];
            float dz = fist[hnd][2] - button[i][2];
            if (dx * dx + dy * dy + dz * dz < BUTTON_HIT_R * BUTTON_HIT_R) on_buttons |= k_button_bit[i];
        }
        uint32_t fresh = on_pads & ~s_hand_pads[hnd];
        if (fresh) {
            int lit = (fresh & lamps & 0x3Fu) != 0;
            (void)psx_mod_openxr_haptic((uint32_t)hnd, lit ? 1.0f : 0.5f, lit ? 80u : 40u);
        }
        if (on_buttons & ~s_hand_buttons[hnd]) (void)psx_mod_openxr_haptic((uint32_t)hnd, 0.4f, 30u);
        s_hand_pads[hnd] = on_pads; s_hand_buttons[hnd] = on_buttons;
        pads |= on_pads; buttons |= on_buttons;
    }
    s_vr_pads = pads;
    s_vr_touch = buttons;
}

static void buttons_update(const PSXModOpenXRInput *in, uint64_t frame);

static void draw_cabinet(const PSXModOpenXRSceneEye *e, uint8_t lamps) {
    const float body[3] = { 0.13f, 0.13f, 0.15f }, trim[3] = { 0.05f, 0.05f, 0.06f };
    float cos_t = 1.0f / sqrtf(1.0f + DECK_SLOPE * DECK_SLOPE);
    float deck_len = (RECESS_TOP_H - SHELF_H) / cos_t;        /* along the pad plane */
    /* Floor. */
    draw_box_in(s_cab, 0, -0.005f, 0.2f, 4, 0.01f, 4, 0.18f, 0.18f, 0.2f, 0);
    /* Lower body and the shelf across its top that carries the buttons. */
    draw_box_in(s_cab, 0, SHELF_H * 0.5f, -0.03f - (CAB_D - 0.03f) * 0.5f, CAB_W, SHELF_H, CAB_D - 0.03f,
                body[0], body[1], body[2], 0);
    draw_box_in(s_cab, 0, SHELF_H + 0.02f, -0.075f, 0.56f, 0.05f, 0.15f, trim[0], trim[1], trim[2], 0);
    /* Coin door. */
    draw_box_in(s_cab, 0, 0.42f, -0.025f, 0.19f, 0.50f, 0.012f, 0.3f, 0.3f, 0.32f, 0);
    /* Upper body behind the recess, and the marquee box on top. */
    draw_box_in(s_cab, 0, (SHELF_H + CAB_H) * 0.5f, -0.72f - (CAB_D - 0.72f) * 0.5f, CAB_W, CAB_H - SHELF_H,
                CAB_D - 0.72f, body[0], body[1], body[2], 0);
    float marquee_h = CAB_H - RECESS_TOP_H;
    draw_box_in(s_cab, 0, RECESS_TOP_H + marquee_h * 0.5f, -0.15f - (CAB_D - 0.15f) * 0.5f, CAB_W, marquee_h,
                CAB_D - 0.15f, body[0], body[1], body[2], 0);
    /* Marquee: the dot-matrix display (dark until it is decoded) and a
     * speaker each side. */
    draw_box_in(s_cab, 0, RECESS_TOP_H + marquee_h * 0.5f, -0.147f, 0.44f, 0.10f, 0.006f, 0.08f, 0.01f, 0.01f, 2);
    for (int i = -1; i <= 1; i += 2)
        draw_mesh(&s_cyl, m_mul(s_cab, m_mul(m_translate((float)i * 0.33f, RECESS_TOP_H + marquee_h * 0.5f, -0.15f),
                                             m_scale(0.05f, 0.05f, 0.006f))), 0.02f, 0.02f, 0.02f, 0);
    /* Side columns of the recess (the pads hinge on their inner faces), its
     * floor, and the back wall with the monitor. All in the pad plane. */
    for (int i = -1; i <= 1; i += 2)
        draw_box_in(s_deck, (float)i * 0.385f, deck_len * 0.5f, -0.15f, 0.10f, deck_len, 0.42f,
                    body[0], body[1], body[2], 0);
    draw_box_in(s_deck, 0, deck_len * 0.5f, -MONITOR_BACK - 0.035f, 0.69f, deck_len, 0.05f, trim[0], trim[1], trim[2], 0);
    float mon_y = (k_row_h[1] - SHELF_H) / cos_t;
    draw_box_in(s_deck, 0, mon_y, -MONITOR_BACK - 0.008f, MONITOR_W + 0.05f, MONITOR_H + 0.05f, 0.012f,
                0.01f, 0.01f, 0.01f, 0);
    if (e->game_texture) {
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, e->game_texture);
        draw_box_in(s_deck, 0, mon_y, -MONITOR_BACK, MONITOR_W, MONITOR_H, 0.002f, 1, 1, 1, 1);
    }
    /* Start (round, green lamp) between the two Select arrows (one lamp). */
    int start_lit = (lamps & SYS573_LAMP_START) != 0, select_lit = (lamps & SYS573_LAMP_SELECT) != 0;
    mat4 up = m_rot_x(-1.5708f);    /* prism axis +z -> +y */
    draw_mesh(&s_cyl, m_mul(s_cab, m_mul(m_translate(0, BUTTON_Y, BUTTON_Z), m_mul(up, m_scale(0.028f, 0.028f, 0.018f)))),
              start_lit ? 0.2f : 0.03f, start_lit ? 1.0f : 0.22f, start_lit ? 0.3f : 0.05f, start_lit ? 2 : 0);
    for (int i = -1; i <= 1; i += 2) {
        /* A 3-sided prism has a corner on +x: turn it to point outward. */
        mat4 turn = m_rot_z(i > 0 ? 0.0f : 3.14159265f);
        draw_mesh(&s_prism, m_mul(s_cab, m_mul(m_translate((float)i * BUTTON_DX, BUTTON_Y, BUTTON_Z),
                                               m_mul(up, m_mul(turn, m_scale(0.03f, 0.03f, 0.018f))))),
                  select_lit ? 1.0f : 0.25f, select_lit ? 0.75f : 0.16f, select_lit ? 0.1f : 0.02f, select_lit ? 2 : 0);
    }
}

static void draw_pads(uint8_t lamps) {
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        mat4 f = pad_frame(pad, pad_out(pad));
        int lit = (lamps >> pad) & 1;
        /* Hinge bracket on the column. */
        mat4 hinge = pad_frame(pad, 0);
        draw_mesh(&s_cube, m_mul(hinge, m_mul(m_translate(-PAD_GAP, 0, 0.0f), m_scale(0.03f, 0.10f, 0.03f))),
                  0.35f, 0.35f, 0.37f, 0);
        if (s_pad_shell.count) {
            draw_mesh(&s_pad_shell, f, lit ? 1.0f : 0.85f, lit ? 0.45f : 0.36f, lit ? 0.12f : 0.07f, 0);
            /* The LED board behind the pad's window glows red when lit. */
            draw_mesh(&s_pad_led, f, lit ? 1.0f : 0.25f, lit ? 0.08f : 0.02f, lit ? 0.05f : 0.02f, lit ? 2 : 0);
            if (lit)   /* light spilling through the window, so a lit pad reads at a glance */
                draw_mesh(&s_cube, m_mul(f, m_mul(m_translate(0.041f, 0, PAD_THICK * 0.5f), m_scale(0.034f, 0.12f, PAD_THICK * 0.7f))),
                          1.0f, 0.12f, 0.06f, 2);
        } else {
            draw_mesh(&s_cube, m_mul(f, m_mul(m_translate(PAD_LEN * 0.5f, 0, PAD_THICK * 0.5f),
                                              m_scale(PAD_LEN, PAD_WIDE, PAD_THICK))),
                      lit ? 1.0f : 0.85f, lit ? 0.25f : 0.36f, lit ? 0.15f : 0.07f, lit ? 2 : 0);
        }
    }
}

static int scene_draw(const PSXModOpenXRSceneEye *e, void *user) {
    (void)user;
    if (s_ready < 0) s_ready = gl_setup();
    if (!s_ready) return 0;
    mat4 view, proj;
    memcpy(view.m, e->view, sizeof view.m);
    memcpy(proj.m, e->projection, sizeof proj.m);
    s_vp = m_mul(proj, view);
    s_cab = cabinet_frame(e);
    s_deck = m_mul(s_cab, m_mul(m_translate(0, SHELF_H, -DECK_Z0), m_rot_x(-atanf(DECK_SLOPE))));

    glClearColor(0.05f, 0.05f, 0.07f, 1);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    p_glUseProgram(s_prog);
    p_glUniform1i(u_linear, e->linear_target ? 1 : 0);
    p_glUniform1i(u_tex, 0);

    uint8_t lamps = s_board ? sys573_get_outputs(s_board)->lamps : 0;
    draw_cabinet(e, lamps);
    draw_pads(lamps);

    /* Controllers: a simple glove (fist, thumb, cuff) at each grip pose, in
     * raw XR space. If the grip pose is not tracked but the aim pose is, the
     * glove is drawn blue at the aim pose and still punches. */
    const PSXModOpenXRHands hands = e->hands;   /* located with this frame's views */
    float fist[2][3] = { { 0 } };
    int fist_ok[2] = { 0, 0 }, pose_kind[2] = { -1, -1 }, pose_active[2] = { 0, 0 };
    if (hands.struct_size == sizeof hands && hands.focused) {
        for (int hnd = 0; hnd < 2; hnd++) {
            const PSXModTrackedPose *g = NULL;
            for (int k = 0; k < 2 && !g; k++) {
                const PSXModTrackedPose *c = &hands.pose[hnd][k];
                if (c->active) pose_active[hnd] = 1;
                if (c->active && (c->flags & 3u) == 3u) { g = c; pose_kind[hnd] = k; }
            }
            if (!g) continue;
            mat4 at = m_mul(m_translate(g->position_m[0], g->position_m[1], g->position_m[2]),
                            m_quat(g->orientation_xyzw));
            float r = pose_kind[hnd] == PSX_MOD_XR_GRIP_POSE ? 0.8f : 0.15f;
            float gg = pose_kind[hnd] == PSX_MOD_XR_GRIP_POSE ? 0.1f : 0.35f;
            float b = pose_kind[hnd] == PSX_MOD_XR_GRIP_POSE ? 0.1f : 0.9f;
            float side = hnd ? 1.0f : -1.0f;
            /* Grip space: -z forward along the fist, +y up, +x to the right. */
            draw_mesh(&s_cube, m_mul(at, m_mul(m_translate(0, 0.01f, -0.04f), m_scale(0.09f, 0.09f, 0.11f))), r, gg, b, 0);
            draw_mesh(&s_cube, m_mul(at, m_mul(m_translate(-side * 0.05f, 0.0f, -0.05f), m_scale(0.025f, 0.04f, 0.07f))), r, gg, b, 0);
            draw_mesh(&s_cube, m_mul(at, m_mul(m_translate(0, 0, 0.05f), m_scale(0.07f, 0.07f, 0.06f))), 0.9f, 0.9f, 0.9f, 0);
            m_point(&at, 0, 0.01f, -0.10f, fist[hnd]);   /* the punching point: the front of the fist */
            fist_ok[hnd] = 1;
        }
    }
    /* Controller status lights on the front of the lower body, left and right:
     * red = the XR session is not focused (no controller data at all),
     * orange = focused, the controller's pose action is not even active
     *          (asleep, or the headset is using hand tracking),
     * yellow = pose action active but not tracked (out of view),
     * green = tracked grip pose, blue = only the aim pose is tracked.
     * A small blue square above = a button or trigger on that hand is down. */
    for (int hnd = 0; hnd < 2; hnd++) {
        float r = 0.9f, g = 0.1f, b = 0.1f;
        if (hands.focused) { r = 1.0f; g = 0.55f; b = 0.0f; }
        if (hands.focused && pose_active[hnd]) { r = 1.0f; g = 0.95f; b = 0.1f; }
        if (pose_kind[hnd] == PSX_MOD_XR_GRIP_POSE) { r = 0.1f; g = 0.85f; b = 0.2f; }
        if (pose_kind[hnd] == PSX_MOD_XR_AIM_POSE) { r = 0.15f; g = 0.35f; b = 0.9f; }
        float x = hnd ? 0.33f : -0.33f;
        draw_box_in(s_cab, x, 0.70f, -0.025f, 0.025f, 0.025f, 0.01f, r, g, b, 2);
        if (e->input.buttons[hnd] || e->input.trigger[hnd] > 0.5f)
            draw_box_in(s_cab, x, 0.735f, -0.025f, 0.02f, 0.02f, 0.01f, 0.2f, 0.4f, 1.0f, 2);
    }
    if (e->eye == 0) {
        hits_update(fist, fist_ok);
        buttons_update(&e->input, e->frame);
    }
    return 1;
}

/* Test hook for tools/vr_preview.c: draw one eye with no headset. */
int fm_vr_debug_draw(const PSXModOpenXRSceneEye *e) { return scene_draw(e, NULL); }

/* ------------------------------------------------------- controller buttons */
/* Touch controls for testing without the keyboard:
 *   either stick pushed left = Select L, pushed right = Select R
 *   A = Start     Y = coin (one 0.1 s pulse per press)     right stick click = Test
 * Read from the sample the scene layer takes on the presenting thread before
 * each XR frame (PSXModOpenXRSceneEye.input); calling psx_mod_openxr_input
 * from the emulation thread can land inside an open XR frame and clear the
 * controller poses (the first version did, and the controllers went dead). */
#define STICK_ON  0.6f
#define STICK_OFF 0.4f
#define COIN_PULSE_FRAMES 6u

static volatile uint32_t s_vr_buttons;
static int s_stick_held[2], s_coin_was_down;
static uint64_t s_coin_until;

static void buttons_update(const PSXModOpenXRInput *in, uint64_t frame) {
    uint32_t b = 0;
    if (in->focused) {
        /* Either stick: left = Select L, right = Select R. s_stick_held is
         * -1 / 0 / +1 per stick, with hysteresis so a stick resting near the
         * threshold does not chatter. */
        for (int hnd = 0; hnd < 2; hnd++) {
            float x = in->active[hnd] ? in->stick[hnd][0] : 0.0f;
            int held = s_stick_held[hnd];
            if (held < 0) held = x < -STICK_OFF ? -1 : 0;
            else if (held > 0) held = x > STICK_OFF ? 1 : 0;
            if (!held) held = x < -STICK_ON ? -1 : x > STICK_ON ? 1 : 0;
            s_stick_held[hnd] = held;
            if (held < 0) b |= SYS573_BTN_SELECT_L;
            if (held > 0) b |= SYS573_BTN_SELECT_R;
        }
        if (in->buttons[1] & PSX_MOD_XR_PRIMARY) b |= SYS573_BTN_START;   /* A */
        if (in->buttons[1] & PSX_MOD_XR_STICK) b |= SYS573_BTN_TEST;      /* right stick click */
        int coin = (in->buttons[0] & PSX_MOD_XR_SECONDARY) != 0;          /* Y */
        if (coin && !s_coin_was_down) s_coin_until = frame + COIN_PULSE_FRAMES;
        s_coin_was_down = coin;
    } else {
        s_stick_held[0] = s_stick_held[1] = 0;
        s_coin_was_down = 0;
    }
    if (frame < s_coin_until) b |= SYS573_BTN_COIN;
    s_vr_buttons = b;
}

/* ------------------------------------------------------------------ hooks */
static int s_vr_state = -1;   /* -1 unchecked, 0 off, 1 registered */

void fm_vr_poll(sys573 *board, uint64_t frame) {
    (void)frame;
    s_board = board;
    if (s_vr_state < 0) {
        const char *e = getenv("FM573_VR");
        s_vr_state = 0;
        if (!e || !*e || *e == '0') return;
        if (!psx_mod_openxr_enable(1)) return;
        if (!psx_mod_openxr_scene(scene_draw, NULL, 0.05, 50.0)) { psx_mod_openxr_enable(0); return; }
        s_vr_state = 1;
    }
}

uint32_t fm_vr_pads(void) { return s_vr_state == 1 ? s_vr_pads : 0; }
uint32_t fm_vr_buttons(void) { return s_vr_state == 1 ? (s_vr_buttons | s_vr_touch) : 0; }
