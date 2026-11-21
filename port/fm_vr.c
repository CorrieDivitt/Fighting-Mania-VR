/*
 * fm_vr.c - the Fighting Mania cabinet in VR (R7).
 *
 * Draws through psxrecomp573's host scene layer (psx_mod_openxr_scene): a
 * real-size cabinet with the game on its screen, the six punch pads moving
 * and lighting as the game drives them, and the player's controllers. A
 * controller that enters a pad's face counts as a punch on that pad.
 *
 * Touch buttons: either stick left/right = Select L/R, A = Start, Y = coin, right stick click =
 * Test (buttons_update below).
 *
 * Threads: scene_draw runs on psxrecomp's XR thread (its own shared GL
 * context, at the headset's frame rate); fm_vr_poll and
 * the fm_vr_pads/fm_vr_buttons readers run on the emulation thread. They share
 * only the two published bit masks.
 *
 * Opt-in: set FM573_VR=1 (and PSX_OPENXR_ENABLE=1 for the GL 4.6 context
 * OpenXR needs) on a build configured with -DPSX_OPENXR=ON. Without a headset
 * or runtime the game stays flat, as before.
 *
 * Placement: the cabinet stands in front of where the head was at recentre,
 * facing the player, with the floor FM_VR_EYE_HEIGHT below that point (XR
 * LOCAL space has no floor). FM573_VR_HEIGHT overrides it in metres.
 *
 * Geometry is boxes for now; the pad shell mesh and the cabinet model replace
 * them in t706. Every size below is an estimate until measured from photos.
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
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- layout */
/* Cabinet: about 1.88 m high, 0.86 m wide, 1.22 m deep (6'2" x 34" x 4'). */
#define CAB_W        0.86f
#define CAB_H        1.88f
#define CAB_D        1.22f
#define CAB_DISTANCE 0.95f   /* from the recentre point to the cabinet front */
#define SCREEN_W     0.52f   /* visible picture, 4:3 */
#define SCREEN_Y     1.42f   /* picture centre above the floor */
#define PAD_X        0.33f   /* pad column centre from the cabinet centre line */
#define PAD_TOP_Y    1.72f
#define PAD_STEP_Y   0.28f
#define PAD_FACE     0.17f   /* square pad face, side */
#define PAD_THICK    0.07f
#define PAD_TRAVEL   0.14f   /* how far a fully out pad stands proud of the front */
#define HIT_DEPTH    0.06f   /* a fist this far behind the face of an extended pad hits it */
#define FM_VR_EYE_HEIGHT 1.65f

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
static GLuint s_prog, s_vao, s_vbo;
static GLint u_mvp, u_model, u_color, u_mode, u_linear, u_tex;
static sys573 *s_board;
static volatile uint32_t s_vr_pads; /* pads a controller is inside, bit = pad */

static GLuint compile(GLenum type, const char *src) {
    GLuint sh = p_glCreateShader(type);
    p_glShaderSource(sh, 1, &src, NULL);
    p_glCompileShader(sh);
    GLint ok = 0;
    p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) { p_glDeleteShader(sh); return 0; }
    return sh;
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
    p_glGenVertexArrays(1, &s_vao);
    p_glBindVertexArray(s_vao);
    p_glGenBuffers(1, &s_vbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, sizeof k_cube, k_cube, GL_STATIC_DRAW);
    for (GLuint i = 0; i < 3; i++) p_glEnableVertexAttribArray(i);
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)0);
    p_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(3 * sizeof(float)));
    p_glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(6 * sizeof(float)));
    return 1;
}

/* ------------------------------------------------------------- the world */
/* World frame: the recentre point, turned to face the head's yaw at recentre,
 * dropped to the floor. +x right, +y up, -z toward the cabinet. */
static mat4 world_frame(const PSXModOpenXRSceneEye *e) {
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
    return m_mul(m_translate(px, py - height, pz), m_quat(q));
}

/* Pad centre (rest position) in world-frame coordinates. */
static void pad_rest(int pad, float out[3]) {
    int left = pad < 3, row = pad % 3;
    out[0] = left ? -PAD_X : PAD_X;
    out[1] = PAD_TOP_Y - row * PAD_STEP_Y;
    out[2] = -CAB_DISTANCE + PAD_THICK * 0.5f;
}

static float pad_extension(int pad) {
    if (!s_board) return 0;
    double p = sys573_pad_position(s_board, pad);          /* 50 rest .. 150 out */
    double t = (p - 50.0) / 100.0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return (float)t * PAD_TRAVEL;
}

static mat4 s_vp, s_world;

static void draw_box(mat4 model, float r, float g, float b, int mode) {
    mat4 mvp = m_mul(s_vp, model);
    p_glUniformMatrix4fv(u_mvp, 1, GL_FALSE, mvp.m);
    p_glUniformMatrix4fv(u_model, 1, GL_FALSE, model.m);
    p_glUniform4f(u_color, r, g, b, 1);
    p_glUniform1i(u_mode, mode);
    glDrawArrays(GL_TRIANGLES, 0, 36);
}

static void draw_world_box(float x, float y, float z, float sx, float sy, float sz,
                           float r, float g, float b, int mode) {
    draw_box(m_mul(s_world, m_mul(m_translate(x, y, z), m_scale(sx, sy, sz))), r, g, b, mode);
}

/* Hit test: a controller inside an extended pad's face volume. Positions in
 * world-frame coordinates. Evaluated once per frame (eye 0, presenting thread).
 * Each fist that newly enters a pad gets a vibration: strong on a lit pad
 * (the one to hit), lighter on any other. */
static uint32_t s_hand_pads[2];

static void hits_update(const float hand[2][3], const int hand_ok[2]) {
    uint32_t pads = 0;
    uint8_t lamps = s_board ? sys573_get_outputs(s_board)->lamps : 0;
    for (int hnd = 0; hnd < 2; hnd++) {
        uint32_t mine = 0;
        for (int pad = 0; pad < SYS573_PAD_COUNT && hand_ok[hnd]; pad++) {
            float c[3];
            pad_rest(pad, c);
            float face_z = c[2] + PAD_THICK * 0.5f + pad_extension(pad);
            const float *p = hand[hnd];
            if (fabsf(p[0] - c[0]) < PAD_FACE * 0.6f && fabsf(p[1] - c[1]) < PAD_FACE * 0.6f &&
                p[2] < face_z + 0.02f && p[2] > face_z - HIT_DEPTH - PAD_TRAVEL)
                mine |= 1u << pad;
        }
        uint32_t fresh = mine & ~s_hand_pads[hnd];
        if (fresh) {
            int lit = (fresh & lamps & 0x3Fu) != 0;
            (void)psx_mod_openxr_haptic((uint32_t)hnd, lit ? 1.0f : 0.5f, lit ? 80u : 40u);
        }
        s_hand_pads[hnd] = mine;
        pads |= mine;
    }
    s_vr_pads = pads;
}

static void buttons_update(const PSXModOpenXRInput *in, uint64_t frame);

static int scene_draw(const PSXModOpenXRSceneEye *e, void *user) {
    (void)user;
    if (s_ready < 0) s_ready = gl_setup();
    if (!s_ready) return 0;
    mat4 view, proj;
    memcpy(view.m, e->view, sizeof view.m);
    memcpy(proj.m, e->projection, sizeof proj.m);
    s_vp = m_mul(proj, view);
    s_world = world_frame(e);

    glClearColor(0.05f, 0.05f, 0.07f, 1);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    p_glUseProgram(s_prog);
    p_glBindVertexArray(s_vao);
    p_glUniform1i(u_linear, e->linear_target ? 1 : 0);
    p_glUniform1i(u_tex, 0);

    /* Floor and cabinet body (behind the front face). */
    draw_world_box(0, -0.005f, -1.0f, 4, 0.01f, 4, 0.18f, 0.18f, 0.2f, 0);
    draw_world_box(0, CAB_H * 0.5f, -CAB_DISTANCE - CAB_D * 0.5f, CAB_W, CAB_H, CAB_D,
                   0.12f, 0.12f, 0.14f, 0);
    /* Screen bezel and picture. */
    float sh = SCREEN_W * 0.75f;
    draw_world_box(0, SCREEN_Y, -CAB_DISTANCE + 0.005f, SCREEN_W + 0.06f, sh + 0.06f, 0.01f,
                   0.02f, 0.02f, 0.02f, 0);
    if (e->game_texture) {
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, e->game_texture);
        draw_world_box(0, SCREEN_Y, -CAB_DISTANCE + 0.012f, SCREEN_W, sh, 0.002f, 1, 1, 1, 1);
    }

    /* Pads: housing, moving face, lamp. */
    uint8_t lamps = s_board ? sys573_get_outputs(s_board)->lamps : 0;
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        float c[3];
        pad_rest(pad, c);
        float ext = pad_extension(pad);
        draw_world_box(c[0], c[1], c[2] - PAD_THICK * 0.5f, PAD_FACE + 0.03f, PAD_FACE + 0.03f, 0.01f,
                       0.3f, 0.3f, 0.32f, 0);
        int lit = (lamps >> pad) & 1;
        draw_world_box(c[0], c[1], c[2] + ext, PAD_FACE, PAD_FACE, PAD_THICK,
                       lit ? 1.0f : 0.55f, lit ? 0.25f : 0.1f, lit ? 0.15f : 0.1f, lit ? 2 : 0);
        if (ext > 0.005f) /* the arm the pad swings out on */
            draw_world_box(c[0], c[1], c[2] + ext * 0.5f - PAD_THICK * 0.5f, 0.03f, 0.03f, ext,
                           0.4f, 0.4f, 0.42f, 0);
    }

    /* Controllers: a simple glove (fist, thumb, cuff) at each grip pose, in
     * raw LOCAL space. If the grip pose is not tracked but the aim pose is,
     * the glove is drawn blue at the aim pose and still punches. */
    const PSXModOpenXRHands hands = e->hands;   /* located with this frame's views */
    float hand_world[2][3] = { { 0 } };
    int hand_ok[2] = { 0, 0 }, pose_kind[2] = { -1, -1 }, pose_active[2] = { 0, 0 };
    if (hands.struct_size == sizeof hands && hands.focused) {
        /* Inverse of the world frame's rigid part, to test hits in cabinet terms. */
        mat4 w = s_world, inv = m_identity();
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) inv.m[j * 4 + i] = w.m[i * 4 + j];
        for (int i = 0; i < 3; i++)
            inv.m[12 + i] = -(inv.m[i] * w.m[12] + inv.m[4 + i] * w.m[13] + inv.m[8 + i] * w.m[14]);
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
            draw_box(m_mul(at, m_mul(m_translate(0, 0.01f, -0.04f), m_scale(0.09f, 0.09f, 0.11f))), r, gg, b, 0);
            draw_box(m_mul(at, m_mul(m_translate(-side * 0.05f, 0.0f, -0.05f), m_scale(0.025f, 0.04f, 0.07f))), r, gg, b, 0);
            draw_box(m_mul(at, m_mul(m_translate(0, 0, 0.05f), m_scale(0.07f, 0.07f, 0.06f))),
                     0.9f, 0.9f, 0.9f, 0);
            /* The punching point: the front of the fist. */
            float fx = 0, fy = 0.01f, fz = -0.10f;
            float px = at.m[0] * fx + at.m[4] * fy + at.m[8] * fz + at.m[12];
            float py = at.m[1] * fx + at.m[5] * fy + at.m[9] * fz + at.m[13];
            float pz = at.m[2] * fx + at.m[6] * fy + at.m[10] * fz + at.m[14];
            for (int i = 0; i < 3; i++)
                hand_world[hnd][i] = inv.m[i] * px + inv.m[4 + i] * py + inv.m[8 + i] * pz + inv.m[12 + i];
            hand_ok[hnd] = 1;
        }
    }
    /* Controller status lights under the screen, left and right hand:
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
        float x = hnd ? 0.06f : -0.06f, y = SCREEN_Y - SCREEN_W * 0.375f - 0.07f;
        draw_world_box(x, y, -CAB_DISTANCE + 0.02f, 0.04f, 0.04f, 0.02f, r, g, b, 2);
        if (e->input.buttons[hnd] || e->input.trigger[hnd] > 0.5f)
            draw_world_box(x, y + 0.05f, -CAB_DISTANCE + 0.02f, 0.03f, 0.03f, 0.02f, 0.2f, 0.4f, 1.0f, 2);
    }
    if (e->eye == 0) {
        hits_update(hand_world, hand_ok);
        buttons_update(&e->input, e->frame);
    }
    return 1;
}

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
uint32_t fm_vr_buttons(void) { return s_vr_state == 1 ? s_vr_buttons : 0; }
