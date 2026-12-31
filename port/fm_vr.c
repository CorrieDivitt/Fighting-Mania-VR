/*
 * fm_vr.c - the Fighting Mania cabinet in VR (R7).
 *
 * Draws through psxrecomp573's host scene layer (psx_mod_openxr_scene): the
 * cabinet at its real size in a dim room, with the game on its monitor, the
 * six punch pads swinging out on their hinges and lighting as the game drives
 * them, the Start and Select buttons with their lamps, and a boxing glove on
 * each controller. A glove pushes a pad back on its hinge: the game reads the
 * pad's position as on the real machine, so a punch that knocks it back is a
 * hit and a gentle push only moves it. A glove put down on a button presses it.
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
 * head was at recentre, with the floor FM_VR_EYE_HEIGHT below that point.
 *
 * In the headset:
 *   Hold both grip buttons and move your hands up or down: the world (floor
 *   and cabinet) moves with them. Let go to leave it there.
 *   Push the knob on the plate at the cabinet's right side up or down with a
 *   glove: it brightens or dims the room lights. The one on the left side
 *   does the same for the pad lamps.
 *   Hold the left stick pressed in for a second: recentre (the cabinet comes
 *   to stand in front of where you are looking).
 *   Hold X for a second: glove fit. The gloves turn amber and a white marker
 *   shows the controller itself; right stick up/down tips the gloves, left
 *   stick up/down slides them along the fist, right stick left/right raises
 *   or lowers them, a stick pressed in resets, X again saves and ends it.
 * Punching a pad buzzes the controller and thuds, both as hard as the punch
 * was fast; a second, full pulse follows when the game takes the hit.
 * The floor height, both sliders and the glove fit are remembered in
 * <data folder>/vr_settings.txt for the next start.
 *
 * Settings, all optional, read once at start (they win over the saved file):
 *   FM573_VR_HEIGHT       eye height in metres (default 1.65)
 *   FM573_VR_FLOOR        raise (+) or lower (-) the floor, metres
 *   FM573_VR_HEADSET_FLOOR=1  stand the cabinet on the headset's own floor
 *                         level (the STAGE space) instead of the eye-height
 *                         estimate. Off by default: through Virtual Desktop it
 *                         came out far too low on the first try (2026-11-21).
 *   FM573_VR_STAND        head to the cabinet's front in metres (default 0.40)
 *   FM573_VR_LIGHT        room light level, 0 to 3 (default 1; the slider's start)
 *   FM573_VR_GLOVE_PITCH  tip the gloves up (+) or down (-), degrees (default:
 *                         the saved glove fit, else 0)
 *   FM573_VR_HAPTICS      controller vibration strength, 0 off to 1 full (default 1)
 *   FM573_VR_SUCCESS_SOUND=1  a bright extra sound when the game takes a hit
 *                         on a lit pad (default off)
 *   FM573_VR_SFX          volume of the cabinet's own sounds (punch thuds, pad
 *                         clacks, button clicks), 0 off to 2 (default 1)
 *   FM573_VR_LAMP         pad lamp brightness, 0 to 2 (default 1; the left slider's start)
 *   FM573_VR_PAD_SNAP=1   the old pad rule instead of the hinge physics: a glove
 *                         touching a pad counts as a full punch
 *   FM573_VR_GLOVES=red   red gloves instead of the machine's black ones
 *   FM573_VR_DOT          marquee display fixes, added together: 1 mirror it
 *                         left to right, 2 turn it upside down, 4 swap red
 *                         and green
 *   FM573_VR_BLACKLIGHT   how strongly the carpet and wall patterns glow under
 *                         the room's blacklight tubes: 0 off, 1 normal, up to 2
 *   FM573_VR_MARQUEE_LIGHT how much light the marquee throws on the cabinet
 *                         and the gloves: 0 none, 1 normal, up to 4
 *   FM573_VR_PAD_FLEX     how much a pad eases in and overshoots when the motor
 *                         starts and stops it: 0 none, 1 default, up to 4
 *
 * Models: the cabinet and room are built in fm_vr_model.c from the operator's
 * manual drawings (GQ918-JA, p.8 and p.10). The pad is jencolr's replica shell
 * and the glove is ayumi ikeda's "boxing gloves": tools/make_vr_models.py
 * writes data573/vr_pad_shell.fmm, vr_pad_led.fmm and vr_glove.fmm from your
 * own downloads (CC BY-SA and CC BY). Without those files plain stand-ins are
 * drawn.
 *
 * Light: there is no ambient term. Everything is lit by the lamps on the
 * room's walls, the monitor's glow and the cabinet's own lamps (lit pads,
 * Start, Select), so a lit pad is the brightest thing in view.
 */
#include "fm_vr.h"
#include "fm_vr_model.h"
#include "fm_sfx.h"

#include "sys573.h"
#include "mod_plugins.h"
#include "psx_sdl.h"
#if defined(PSX_SDL3)
#include <SDL3/SDL_opengl.h>
#else
#include <SDL_opengl.h>
#endif

#if defined(__ANDROID__)
#include <jni.h>
#endif
#include <math.h>
#include <stdarg.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define FM_MKDIR(p) _mkdir(p)
#else
#define FM_MKDIR(p) mkdir(p, 0755)
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FM573_DATA_DIR
#define FM573_DATA_DIR "data573"
#endif

/* Folders (release layout, 2026-11-22). Each falls back to the game-data folder
 * ($FM573_DATA, else FM573_DATA_DIR), so a dev checkout keeps everything in data573:
 *   $FM573_ASSETS  our shipped files: pad, glove and hand meshes, vr_hands.txt, photo art
 *   $FM573_USER    the player's own files: vr_settings.txt (the game's RTC is kept there too, fm_board.c) */
static const char *dir_data(void) {
    const char *d = getenv("FM573_DATA");
    return d && *d ? d : FM573_DATA_DIR;
}
static const char *dir_assets(void) {
    const char *d = getenv("FM573_ASSETS");
    return d && *d ? d : dir_data();
}
static const char *dir_user(void) {
    const char *d = getenv("FM573_USER");
    return d && *d ? d : dir_data();
}

/* ---------------------------------------------------------------- layout */
/* The cabinet's own measurements are in fm_vr_model.h. */
#define FM_VR_STAND  0.40f    /* head at recentre to the cabinet's front (the roll) */
#define FM_VR_EYE_HEIGHT 1.65f
static const float k_row_h[3] = { 1.513f, 1.265f, 1.017f };   /* pad row heights */
#define HINGE_X      0.312f   /* hinge axis from the centre line */
#define PAD_GAP      0.018f   /* hinge axis to the pad's near edge */
#define PAD_LEN      0.225f   /* pad, hinge side to far side */
#define PAD_WIDE     0.194f
#define PAD_THICK    0.075f
#define PAD_SWING    1.5708f  /* folded against the side wall to facing the player */
#define PAD_HIT_R    0.125f   /* a fist this close to a pad's centre is on it */
#define PAD_HIT_MIN  0.25f    /* the pad must be at least this far out (0..1) */
#define PAD_LAMP_X   0.041f   /* the LED board in the pad's pocket: along the pad from its hinge edge */
#define PAD_LAMP_Z   0.044f   /*   and its top, above the back plate (the face is at 0.070 to 0.075) */
/* Gloves. Glove frame: origin in the palm (the controller's grip point), -z
 * out through the knuckles, +y the thumb side. */
#define GLOVE_FRONT    0.070f /* palm to the punch point at the front of the knuckles */
#define GLOVE_BALL_Z  -0.020f /* the mitt, as a ball, for pressing buttons */
#define GLOVE_BALL_R   0.070f
#define GRIP_TO_AIM    0.87f  /* radians from the grip pose's -z down to the punch line,
                                 used only when the aim pose is not tracked */
#define BUTTON_PRESS_R 0.055f /* a glove this near a button's axis can press it */
#define BUTTON_TRAVEL  0.008f /* how far a pressed button sinks */
#define GRAB_ON        0.75f  /* both grips squeezed this far: the world follows the hands */
#define GRAB_OFF       0.40f
#define LIGHT_MAX      3.0f   /* room light level with the slider at the top */
#define LAMP_MAX       2.0f   /* pad lamp brightness with its slider at the top */
#define BLACKLIGHT_MAX 1.4f   /* blacklight strength with its slider at the top; the knob follows a square law
                                 (level = max x travel^2) for finer control at the low end; 1 = normal */
#define PAD_FACE       0.068f /* the pad's face above its back plate, where a glove meets it */
#define PAD_RED        0.80f, 0.10f, 0.08f   /* the pads are red on the real machine */
#define PUSH_NONE      1000.0f /* pad limit meaning "nothing in the way" (game units) */
#define RECENTRE_HOLD  1.0f   /* seconds to hold the left stick in */
#define FIT_HOLD       1.0f   /* seconds to hold X for the glove fit */
#define FIT_PITCH_MAX  75.0f  /* glove fit limits: degrees of tilt ... */
#define FIT_MOVE_MAX   0.12f  /* ... and metres of slide or lift */
#define FIT_PITCH_RATE 40.0f  /* degrees per second with a stick fully over */
#define FIT_MOVE_RATE  0.06f  /* metres per second */
/* Highlights from the lamps (shader u_spec: strength, sharpness). */
#define SPEC_PAINT     0.20f, 24.0f   /* the cabinet: semi-gloss paint, vinyl roll, metal */
#define SPEC_PAD       0.55f, 48.0f   /* the pads: glossy moulded plastic */
#define SPEC_GLOVE     0.22f, 14.0f   /* the gloves: leather (soft, broad sheen) */
#define SPEC_CORD      0.35f, 30.0f   /* the glove cords: rubber */
/* Glove cords: a rope of CORD_N points, from the glove holder on the panel,
 * over the roll, hanging in front of the cabinet to the glove's cuff. */
#define CORD_N         28
#define CORD_R         0.0065f /* radius */
#define CORD_LEN       1.60f  /* default length, metres (FM573_VR_CORD_LEN) */
#define CORD_CUFF      0.110f /* palm to where the cord leaves the glove, along the glove's +z */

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
GLF(PFNGLUNIFORMMATRIX3FVPROC, glUniformMatrix3fv)
GLF(PFNGLUNIFORM4FPROC, glUniform4f)
GLF(PFNGLUNIFORM2FPROC, glUniform2f)
GLF(PFNGLUNIFORM3FPROC, glUniform3f)
GLF(PFNGLUNIFORM1IPROC, glUniform1i)
GLF(PFNGLUNIFORM1FPROC, glUniform1f)
GLF(PFNGLUNIFORM4FVPROC, glUniform4fv)
GLF(PFNGLUNIFORM3FVPROC, glUniform3fv)
GLF(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)
GLF(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)
GLF(PFNGLGENBUFFERSPROC, glGenBuffers)
GLF(PFNGLBINDBUFFERPROC, glBindBuffer)
GLF(PFNGLBUFFERDATAPROC, glBufferData)
GLF(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)
GLF(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)
GLF(PFNGLACTIVETEXTUREPROC, glActiveTexture)
GLF(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)
GLF(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap)   /* optional: art textures */
GLF(PFNGLTEXIMAGE3DPROC, glTexImage3D)             /* optional: the baked room light */
GLF(PFNGLGENQUERIESPROC, glGenQueries)            /* optional: GPU timing for the performance monitor */
GLF(PFNGLBEGINQUERYPROC, glBeginQuery)
GLF(PFNGLENDQUERYPROC, glEndQuery)
GLF(PFNGLGETQUERYOBJECTIVPROC, glGetQueryObjectiv)
GLF(PFNGLGETQUERYOBJECTUI64VPROC, glGetQueryObjectui64v)
GLF(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)          /* optional: the screen's light (reads the picture's colours) */
GLF(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)
GLF(PFNGLMAPBUFFERRANGEPROC, glMapBufferRange)
GLF(PFNGLUNMAPBUFFERPROC, glUnmapBuffer)
GLF(PFNGLBLENDEQUATIONPROC, glBlendEquation)    /* optional: the game's subtractive sprites */
GLF(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)    /* optional: rebuilding the room from the pause menu */
GLF(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)
GLF(PFNGLFENCESYNCPROC, glFenceSync)            /* optional: FM573_VR_SCRRING */
GLF(PFNGLCLIENTWAITSYNCPROC, glClientWaitSync)
GLF(PFNGLDELETESYNCPROC, glDeleteSync)

static int gl_load(void) {
#define L(name) if (!(p_##name = (void *)SDL_GL_GetProcAddress(#name))) return 0;
    L(glCreateShader) L(glShaderSource) L(glCompileShader) L(glGetShaderiv)
    L(glCreateProgram) L(glAttachShader) L(glLinkProgram) L(glGetProgramiv)
    L(glDeleteShader) L(glBindAttribLocation) L(glGetUniformLocation) L(glUseProgram)
    L(glUniformMatrix4fv) L(glUniformMatrix3fv) L(glUniform4f) L(glUniform2f) L(glUniform3f) L(glUniform1i) L(glUniform1f) L(glUniform4fv)
    L(glUniform3fv) L(glGenVertexArrays)
    L(glBindVertexArray) L(glGenBuffers) L(glBindBuffer) L(glBufferData)
    L(glEnableVertexAttribArray) L(glVertexAttribPointer) L(glActiveTexture)
    L(glBindFramebuffer)
#undef L
    p_glGenerateMipmap = (PFNGLGENERATEMIPMAPPROC)SDL_GL_GetProcAddress("glGenerateMipmap");
    p_glTexImage3D = (PFNGLTEXIMAGE3DPROC)SDL_GL_GetProcAddress("glTexImage3D");
    p_glGenFramebuffers = (PFNGLGENFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glGenFramebuffers");
    p_glFramebufferTexture2D = (PFNGLFRAMEBUFFERTEXTURE2DPROC)SDL_GL_GetProcAddress("glFramebufferTexture2D");
    p_glMapBufferRange = (PFNGLMAPBUFFERRANGEPROC)SDL_GL_GetProcAddress("glMapBufferRange");
    p_glUnmapBuffer = (PFNGLUNMAPBUFFERPROC)SDL_GL_GetProcAddress("glUnmapBuffer");
    p_glBlendEquation = (PFNGLBLENDEQUATIONPROC)SDL_GL_GetProcAddress("glBlendEquation");
    p_glDeleteBuffers = (PFNGLDELETEBUFFERSPROC)SDL_GL_GetProcAddress("glDeleteBuffers");
    p_glDeleteVertexArrays = (PFNGLDELETEVERTEXARRAYSPROC)SDL_GL_GetProcAddress("glDeleteVertexArrays");
    p_glFenceSync = (PFNGLFENCESYNCPROC)SDL_GL_GetProcAddress("glFenceSync");
    p_glClientWaitSync = (PFNGLCLIENTWAITSYNCPROC)SDL_GL_GetProcAddress("glClientWaitSync");
    p_glDeleteSync = (PFNGLDELETESYNCPROC)SDL_GL_GetProcAddress("glDeleteSync");
    p_glGenQueries = (PFNGLGENQUERIESPROC)SDL_GL_GetProcAddress("glGenQueries");
    p_glBeginQuery = (PFNGLBEGINQUERYPROC)SDL_GL_GetProcAddress("glBeginQuery");
    p_glEndQuery = (PFNGLENDQUERYPROC)SDL_GL_GetProcAddress("glEndQuery");
    p_glGetQueryObjectiv = (PFNGLGETQUERYOBJECTIVPROC)SDL_GL_GetProcAddress("glGetQueryObjectiv");
    p_glGetQueryObjectui64v = (PFNGLGETQUERYOBJECTUI64VPROC)SDL_GL_GetProcAddress("glGetQueryObjectui64v");
    if (!p_glGetQueryObjectiv)      /* GLES 3: only the unsigned form exists (same layout for 0/1) */
        p_glGetQueryObjectiv = (PFNGLGETQUERYOBJECTIVPROC)SDL_GL_GetProcAddress("glGetQueryObjectuiv");
    if (!p_glGetQueryObjectiv)
        p_glGetQueryObjectiv = (PFNGLGETQUERYOBJECTIVPROC)SDL_GL_GetProcAddress("glGetQueryObjectivEXT");
    if (!p_glGetQueryObjectui64v)   /* GLES: EXT_disjoint_timer_query */
        p_glGetQueryObjectui64v = (PFNGLGETQUERYOBJECTUI64VPROC)SDL_GL_GetProcAddress("glGetQueryObjectui64vEXT");
    return 1;
}

/* ---------------------------------------------------------------- shaders */
/* mode 0: lit by the scene's lamps (no ambient), 1: game texture (u_color.rgb
 * = brightness), 2: unlit colour (lamps, the things that glow), 3: LED dot
 * matrix (u_dots = columns, rows across uv 0..1; u_tex has one texel per
 * dot, red channel = red LED on, green channel = green LED on, both =
 * orange; u_color = a dot that is off). A lit dot has a hotter centre and a
 * soft halo that spills a little onto its neighbours and the dark between
 * them, as LEDs behind a smoked window do. Colour = u_color x the vertex colour. Colours are display-encoded sRGB; a linear-only swapchain
 * gets them decoded (u_linear). A lamp is xyz = position, w = reach in
 * metres (its light halves at that distance), with a colour. A lamp may be
 * one-sided (u_ldir: xyz = the way it shines, w = how soft the edge is, in
 * metres; w = 0: it shines all round): it lights only what is on that side
 * of it and within about one and a half times its reach, since nothing here
 * casts a shadow and its light would otherwise pass through walls. In the same way a glowing thing
 * (mode 2) can be one-faced (u_front: xyz = the way it faces, w = 1): seen
 * from behind (u_eye, the eye's position) it is dark.
 * 4: the carpet and 5: the walls, patterns made here from v_uv in metres,
 * lit by the lamps like mode 0, plus a fluorescent glow of their neon
 * colours scaled by u_glow (the blacklight).
 * 6: printed artwork (u_tex, RGBA): lit by the lamps like mode 0, plus u_glow
 * of its own colour (light that reaches it from nowhere in particular);
 * where alpha is under 0.5 (outside a card's rounded corners) nothing is drawn.
 * Mode 0 also takes a highlight from each lamp (Blinn-Phong, u_spec = strength,
 * sharpness; strength 0 = none), set per thing drawn: paint, plastic, leather.
 * A face seen from its back is lit as if it faced the eye (nothing culls).
 * Den (FM573_VR_ROOM, default): 7 the CRT's picture, an original little
 * pixel scene with scanlines (unlit, u_time in seconds); 8 a wooden plank
 * floor and 9 panelled walls with wallpaper above, made here from v_uv in
 * metres, lit by the lamps, highlights scaled by u_spec. 10: the den's
 * posters, lit like mode 0 and glowing under the blacklight (u_glow) in
 * their own colours, the brighter inks the most. */
#define MAX_LIGHTS 40
static const char *k_vs =
    "#version 330 core\n"
    "in vec3 a_pos; in vec3 a_nrm; in vec2 a_uv; in vec3 a_col;\n"
    "uniform mat4 u_mvp; uniform mat4 u_model; uniform mat4 u_bake_m;\n"
    "out vec3 v_nrm; out vec2 v_uv; out vec3 v_col; out vec3 v_wpos; out vec3 v_bp;\n"
    "void main(){ v_nrm = mat3(u_model) * a_nrm; v_uv = a_uv; v_col = a_col;\n"
    "  v_wpos = (u_model * vec4(a_pos, 1.0)).xyz;\n"
    "  v_bp = (u_bake_m * vec4(v_wpos, 1.0)).xyz;\n"
    "  gl_Position = u_mvp * vec4(a_pos, 1.0); }\n";
static const char *k_fs =
    "#version 330 core\n"
    "in vec3 v_nrm; in vec2 v_uv; in vec3 v_col; in vec3 v_wpos; in vec3 v_bp; out vec4 o;\n"
    /* The baked room light (bake_build): six 3D textures over the room, the
     * light from the room's fixed lamps on a surface facing +x, -x, +y, -y,
     * +z, -z; a surface's light is the three it faces, weighted by n^2. */
    "uniform mat3 u_bake_r; uniform float u_bake_k;\n"
    "uniform sampler3D u_bk; uniform vec2 u_bake_c; uniform vec2 u_fade;\n"
    "uniform vec4 u_color; uniform int u_mode; uniform int u_linear; uniform sampler2D u_tex;\n"
    "uniform int u_nl; uniform vec4 u_lpos[40]; uniform vec3 u_lcol[40]; uniform vec4 u_ldir[40];\n"
    "uniform vec2 u_dots; uniform vec3 u_eye; uniform vec4 u_front; uniform float u_glow; uniform vec2 u_spec; uniform float u_time; uniform float u_mq;\n"
    "uniform vec4 u_crt;\n"
    "uniform sampler2D u_carpet; uniform vec4 u_carpet_r;\n"   /* the baked carpet (carpet_bake): xy floor uv of texel 0, zw 1 / size; z 0 = procedural */   /* the game picture as a CRT: strength 0..2, scanlines, phosphor triads across, curvature */
    /* Room patterns (modes 4, 5): neon shapes scattered one per cell of a
     * grid, each cell's shape, colour, size, place and turn from a hash of
     * the cell; nearby cells are looked at too so shapes cross cell edges.
     * Edges are softened by the pixel's footprint (fwidth) so the pattern
     * does not shimmer at a distance. An original pattern in the style of
     * 80s/90s arcade carpets, not a copy of one. */
    "float h1(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
    "vec3 neon(float k) { k = floor(k * 5.0);\n"
    "  return k < 1.0 ? vec3(1.0, 0.12, 0.72) : k < 2.0 ? vec3(0.10, 0.92, 1.0) : k < 3.0 ? vec3(1.0, 0.92, 0.12)\n"
    "       : k < 4.0 ? vec3(0.30, 1.0, 0.22) : vec3(0.62, 0.30, 1.0); }\n"
    "float shape(vec2 q, float kind, float s, float w) {\n"
    "  if (kind < 0.26) return abs(length(q) - s) - w;\n"                                   /* ring */
    "  if (kind < 0.50) { vec2 a = abs(q); float t = max(a.x * 0.866 + q.y * 0.5, -q.y) - s * 0.5;\n"
    "    return abs(t) - w; }\n"                                                             /* triangle outline */
    "  if (kind < 0.74) { float z = (abs(fract(q.x / (s * 0.5)) - 0.5) * 2.0 - 0.5) * s * 0.45;\n"
    "    return max(abs(q.y - z) - w, abs(q.x) - s); }\n"                                    /* zigzag */
    "  if (kind < 0.88) { vec2 a = abs(q); return min(max(a.x - w * 1.3, a.y - s * 0.7), max(a.y - w * 1.3, a.x - s * 0.7)); }\n" /* plus */
    "  return length(q) - s * 0.35; }\n"                                                      /* dot */
    "vec3 scatter(vec2 p, float cell, float fill, float w) {\n"
    "  vec3 col = vec3(0.0); float aa = max(fwidth(p.x), fwidth(p.y)) * 1.2;\n"
    "  vec2 c0 = floor(p / cell);\n"
    "  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {\n"
    "    vec2 id = c0 + vec2(i, j);\n"
    "    if (h1(id + 0.37) > fill) continue;\n"
    "    vec2 ctr = (id + 0.2 + 0.6 * vec2(h1(id + 1.3), h1(id + 2.9))) * cell;\n"
    "    float a = h1(id + 4.1) * 6.2832; vec2 q = p - ctr; q = vec2(cos(a) * q.x + sin(a) * q.y, -sin(a) * q.x + cos(a) * q.y);\n"
    "    float s = cell * (0.16 + 0.14 * h1(id + 5.7));\n"
    "    float d = shape(q, h1(id + 7.3), s, w);\n"
    "    float k = smoothstep(aa, -aa, d) * clamp(w * 3.0 / aa, 0.0, 1.0);\n"
    "    col = max(col, neon(h1(id + 9.1)) * k); }\n"
    "  return col; }\n"
    "vec3 dot_colour(vec2 on) { return on.r > 0.5 ? (on.g > 0.5 ? vec3(1.0, 0.55, 0.05) : vec3(1.0, 0.10, 0.05))\n"
    "                                            : (on.g > 0.5 ? vec3(0.15, 1.0, 0.20) : vec3(0.0)); }\n"
    "void main(){ vec3 c; vec3 base = u_color.rgb * v_col;\n"
    "#ifndef FM_ROOM\n"   /* the room's own copy (room_prog) keeps only what the room draws */
    "  if (u_mode == 1) c = texture(u_tex, v_uv).rgb * u_color.rgb;\n"
    /* Mode 11, the game picture on a CRT tube: the glass bulges a little
     * (the picture bows, the corners are round and darker), bright parts
     * bleed into their surroundings, each scanline is a bright band with a
     * dark gap, and the phosphor stripes show from close up. Scanlines and
     * stripes fade out by themselves when they get too fine for the
     * headset's pixels (fwidth), so they never shimmer from a distance. */
    "  else if (u_mode == 13) { vec4 t = texture(u_tex, v_uv); if (t.a < 0.5) discard;\n"   /* a popped-out game sprite */
    "    c = t.rgb * u_color.rgb; }\n"
    "  else if (u_mode == 14) { vec4 t = v_uv.x < -0.5 ? vec4(1.0) : texture(u_tex, v_uv); if (t.a < 0.5) discard;\n"   /* the general layers: atlas texels (or none) x the game's colours */
    "    c = min(t.rgb * v_col, vec3(1.0)); }\n"
    "  else if (u_mode == 11) { float k = u_crt.x; vec2 cc = v_uv - 0.5; float r2 = dot(cc, cc);\n"
    "    vec2 uv = 0.5 + cc * (1.0 + u_crt.w * (r2 - 0.25));\n"
    "    vec2 ed = abs(uv - 0.5) * 2.0; float rc = 0.07;\n"
    "    float inside = (1.0 - smoothstep(0.80, 1.0, length(max(ed - (1.0 - rc), 0.0)) / rc)) * step(ed.x, 1.0) * step(ed.y, 1.0);\n"
    "    vec3 t = texture(u_tex, clamp(uv, 0.0, 1.0)).rgb; vec3 hl = vec3(0.0);\n"
    "    for (int i = 0; i < 8; i++) { float a = float(i) * 0.7854 + 0.39;\n"
    "      hl += texture(u_tex, clamp(uv + vec2(cos(a) * 0.012, sin(a) * 0.016) * (1.0 + 0.5 * float(i & 1)), 0.003, 0.997)).rgb; }\n"
    "    t += max(hl * 0.125 - 0.30, 0.0) * 0.45 * k;\n"
    "    vec3 lin = t * t; float lum = dot(lin, vec3(0.3, 0.6, 0.1));\n"
    "    float ly = uv.y * u_crt.y, vis = clamp(1.0 - fwidth(ly) * 1.7, 0.0, 1.0);\n"
    "    float gap = min(0.80 * k, 0.95) * (1.0 - 0.55 * lum) * vis;\n"
    "    lin *= (1.0 - gap * (0.5 - 0.5 * cos(6.2832 * ly))) * (1.0 + 0.60 * gap);\n"
    "    float mx = uv.x * u_crt.z, visx = clamp(1.0 - fwidth(mx) * 2.2, 0.0, 1.0) * 0.22 * k;\n"
    "    lin *= 1.0 + visx * cos(6.2832 * (mx - vec3(0.0, 0.3333, 0.6667)));\n"
    "    lin *= 1.0 - 0.42 * k * r2;\n"
    "    c = sqrt(max(lin, vec3(0.0))) * inside * u_color.rgb; }\n"
    /* Mode 12, not drawn in the world: the picture's average colour per
     * zone, into a tiny target (u_dots = its size) that is read back for
     * the screen's light. */
    "  else if (u_mode == 12) { vec3 a = vec3(0.0); vec2 f = floor(gl_FragCoord.xy);\n"
    "    for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++)\n"
    "      a += texture(u_tex, (f + (vec2(float(i), float(j)) + 0.5) / 8.0) / u_dots).rgb;\n"
    "    c = a / 64.0; }\n"
    "  else\n"
    "#endif\n"
    "  if (u_mode == 2) { c = base;\n"
    "    if (u_front.w > 0.5 && dot(u_eye - v_wpos, u_front.xyz) < 0.0) c = vec3(0.01); }\n"
    "  else if (u_mode == 7) {\n"                                                                   /* the den's CRT */
    "    vec2 p = floor(v_uv * vec2(160.0, 120.0)) / vec2(160.0, 120.0); float t = u_time;\n"
    "    vec3 sky = mix(vec3(0.20, 0.42, 0.90), vec3(0.55, 0.78, 1.0), p.y);\n"
    "    for (int i = 0; i < 3; i++) { float cx = fract(0.17 + float(i) * 0.37 + t * 0.012 * (1.0 + float(i) * 0.3)) * 1.4 - 0.2;\n"
    "      vec2 d = (p - vec2(cx, 0.78 - float(i) * 0.09)) * vec2(1.0, 2.6);\n"
    "      if (length(d) < 0.06 || length(d - vec2(0.05, 0.02)) < 0.05) sky = vec3(0.97); }\n"
    "    float hill = 0.30 + 0.06 * sin(p.x * 7.0 + 1.3) + 0.03 * sin(p.x * 17.0);\n"
    "    if (p.y < hill) sky = vec3(0.18, 0.55, 0.22) * (0.85 + 0.15 * step(0.5, fract(p.x * 12.0)));\n"
    "    if (p.y < 0.17) sky = vec3(0.55, 0.32, 0.15) * (0.9 + 0.1 * step(0.5, fract(p.x * 20.0 + step(0.5, fract(p.y * 25.0)) * 0.5)));\n"
    "    if (p.y < 0.19 && p.y >= 0.17) sky = vec3(0.25, 0.70, 0.25);\n"
    "    vec2 hb = vec2(0.30 + 0.20 * sin(t * 0.6), 0.19 + abs(sin(t * 2.4)) * 0.14);\n"
    "    if (abs(p.x - hb.x) < 0.025 && p.y > hb.y && p.y < hb.y + 0.065) sky = vec3(0.90, 0.15, 0.15);\n"
    "    if (abs(p.x - 0.70) < 0.08 && abs(p.y - 0.46) < 0.018) sky = vec3(0.85, 0.55, 0.20);\n"
    "    vec2 q = v_uv - 0.5; float vig = smoothstep(0.78, 0.30, length(q * vec2(1.0, 1.25)));\n"
    "    float scan = 0.78 + 0.22 * sin(v_uv.y * 3.14159 * 240.0);\n"
    "    float roll = 1.0 + 0.06 * smoothstep(0.06, 0.0, abs(fract(v_uv.y - t * 0.05) - 0.5));\n"
    "    c = sky * scan * vig * roll * u_color.rgb * (0.97 + 0.03 * sin(t * 50.0)); }\n"
    "#ifndef FM_ROOM\n"
    "  else if (u_mode == 3) { vec2 cell = floor(v_uv * u_dots), g = fract(v_uv * u_dots) - 0.5;\n"
    "    vec2 on = texture(u_tex, (cell + 0.5) / u_dots).rg;\n"
    "    vec3 led = dot_colour(on);\n"
    "    float r = length(g), lit = max(on.r, on.g);\n"
    "    c = mix(base, led, lit) * smoothstep(0.42, 0.28, r)\n"
    "      + lit * led * vec3(0.45, 0.55, 0.45) * smoothstep(0.20, 0.0, r) + vec3(0.006);\n"
    "    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {\n"
    "      vec2 nc = cell + vec2(dx, dy);\n"
    "      if (nc.x < 0.0 || nc.y < 0.0 || nc.x >= u_dots.x || nc.y >= u_dots.y) continue;\n"
    "      vec2 n = texture(u_tex, (nc + 0.5) / u_dots).rg;\n"
    "      vec2 d = g - vec2(dx, dy);\n"
    "      c += dot_colour(n) * max(n.r, n.g) * 0.28 * exp(-4.5 * dot(d, d)); }\n"
    "    c *= u_mq; }\n"
    "#endif\n"   /* marquee brightness (pause menu) */
    "  else { vec3 n = normalize(v_nrm); vec3 l = vec3(0.0), sp = vec3(0.0); vec3 vd = normalize(u_eye - v_wpos);\n"
    "    if (dot(n, vd) < 0.0) n = -n;\n"
    "#ifdef FM_SIMPLE\n"   /* LIGHTING SIMPLE: at most 4 lamps (lamps_cap picks them), no highlights */
    "    for (int i = 0; i < 4; i++) { if (i >= u_nl) break; vec3 d = u_lpos[i].xyz - v_wpos; float r2 = dot(d, d);\n"
    "#else\n"
    "    for (int i = 0; i < u_nl; i++) { vec3 d = u_lpos[i].xyz - v_wpos; float r2 = dot(d, d);\n"
    "#endif\n"
    "      float nl = (dot(n, d) * inversesqrt(r2 + 1e-6) + 0.3) / 1.3;\n"
    "      float reach = u_lpos[i].w;\n"
    "      if (u_ldir[i].w > 0.0 && r2 > 3.0625 * reach * reach) continue;\n"   /* one-sided: dark past 1.75 x reach (below), so skip it */
    "      float side = 1.0;\n"
    "      if (u_ldir[i].w > 0.0) side = clamp(0.5 - dot(d, u_ldir[i].xyz) / u_ldir[i].w, 0.0, 1.0)\n"
    "        * (1.0 - smoothstep(1.35 * reach, 1.75 * reach, sqrt(r2)));\n"
    "      else side = 1.0 - smoothstep(u_fade.x, u_fade.y, r2 / (reach * reach));\n"
    "      float att = side / (1.0 + r2 / (reach * reach));\n"
    "      l += u_lcol[i] * (att * max(nl, 0.0));\n"
    "#ifndef FM_SIMPLE\n"
    "      if (u_spec.x > 0.0 && dot(n, d) > 0.0) { vec3 hv = normalize(d * inversesqrt(r2 + 1e-6) + vd);\n"
    "        sp += u_lcol[i] * (att * pow(max(dot(n, hv), 0.0), u_spec.y)); }\n"
    "#endif\n"
    "    }\n"
    "    if (u_bake_k > 0.0) { vec3 nb = u_bake_r * n; vec3 w = nb * nb;\n"
    "      float ty = clamp(v_bp.y, u_bake_c.x, u_bake_c.y) * 0.16666667;\n"   /* the six volumes are stacked along y */
    "      vec3 bx = texture(u_bk, vec3(v_bp.x, ty + (nb.x >= 0.0 ? 0.0 : 0.16666667), v_bp.z)).rgb;\n"
    "      vec3 by = texture(u_bk, vec3(v_bp.x, ty + (nb.y >= 0.0 ? 0.33333333 : 0.5), v_bp.z)).rgb;\n"
    "      vec3 bz = texture(u_bk, vec3(v_bp.x, ty + (nb.z >= 0.0 ? 0.66666667 : 0.83333333), v_bp.z)).rgb;\n"
    "      l += (bx * w.x + by * w.y + bz * w.z) * u_bake_k; }\n"
    "    if (u_mode == 4) {\n"                                                                   /* carpet */
    "      vec2 p = v_uv; float fib; vec3 dye;\n"
    "#ifdef FM_ROOM\n"
    "      { vec4 t = texture(u_carpet, (p - u_carpet_r.xy) * u_carpet_r.zw); dye = t.rgb; fib = 0.75 + 0.5 * t.a; }\n"
    "#else\n"
    "      if (u_carpet_r.z > 0.0) { vec4 t = texture(u_carpet, (p - u_carpet_r.xy) * u_carpet_r.zw); dye = t.rgb; fib = 0.75 + 0.5 * t.a; }\n"
    "      else { fib = 0.75 + 0.5 * h1(floor(p * 220.0));\n"
    "        dye = max(scatter(p, 0.42, 0.85, 0.011), scatter(p + 7.7, 0.19, 0.70, 0.007) * 0.85); }\n"
    "#endif\n"
    "      vec3 dark = vec3(0.020, 0.018, 0.045) * fib;\n"
    "      c = mix(dark, dye * 0.55, step(0.001, dot(dye, dye))) * l + dye * fib * u_glow * 0.55;\n"
    "#ifndef FM_ROOM\n"
    "    } else if (u_mode == 5) {\n"                                                            /* walls */
    "      vec2 p = v_uv; float y = p.y, aa = fwidth(y) * 1.2;\n"
    "      vec3 wall = y < 1.0 ? vec3(0.045, 0.030, 0.085) : vec3(0.070, 0.035, 0.110);\n"
    "      vec2 dd = abs(fract(vec2(p.x + p.y, p.x - p.y) * 2.5) - 0.5);\n"                    /* lower wall: dark diamonds */
    "      if (y < 0.94) wall *= 0.85 + 0.35 * step(0.25, min(dd.x, dd.y));\n"
    "      vec3 glow = vec3(0.0);\n"
    "      glow += vec3(1.0, 0.12, 0.72) * smoothstep(aa, -aa, abs(y - 1.000) - 0.026);\n"   /* three racing stripes */
    "      glow += vec3(0.10, 0.92, 1.0) * smoothstep(aa, -aa, abs(y - 1.085) - 0.020);\n"
    "      glow += vec3(1.0, 0.92, 0.12) * smoothstep(aa, -aa, abs(y - 1.155) - 0.012);\n"
    "      if (y > 1.30 && y < 2.45) glow += scatter(p, 0.55, 0.45, 0.010) * 0.55;\n"         /* sparse neon shapes up high */
    "      float grid = max(smoothstep(aa, -aa, abs(y - 2.50) - 0.004),\n"
    "                       smoothstep(fwidth(p.x) * 1.2, -fwidth(p.x) * 1.2, abs(fract(p.x * 2.0) - 0.5) * 0.5 - 0.0025) * step(2.46, y));\n"
    "      glow += vec3(0.62, 0.30, 1.0) * grid * 0.6;\n"                                    /* a thin violet line and ticks under the ceiling */
    "      c = (wall + glow * 0.35) * l + glow * u_glow * 0.45;\n"
    "#endif\n"
    "    } else if (u_mode == 8) {\n"                                                            /* den: wooden floor */
    "      vec2 p = v_uv; float w = 0.14, len = 1.25; float row = floor(p.y / w), off = h1(vec2(row, 3.1)) * len;\n"
    "      vec2 id = vec2(floor((p.x + off) / len), row);\n"
    "      float tone = 0.72 + 0.38 * h1(id);\n"
    "      float grain = 0.86 + 0.14 * sin((p.x + off) * 4.0 + h1(id + 1.7) * 20.0 + sin(fract(p.y / w) * 9.0 + h1(id) * 6.0) * 2.5);\n"
    "      vec3 wood = vec3(0.44, 0.27, 0.15) * tone * grain * (0.94 + 0.12 * h1(floor(vec2(p.x * 80.0, p.y * 700.0))));\n"
    "      float d = min(w * 0.5 - abs(fract(p.y / w) - 0.5) * w, len * 0.5 - abs(fract((p.x + off) / len) - 0.5) * len);\n"
    "      wood *= mix(0.35, 1.0, smoothstep(0.0, 0.0015 + fwidth(p.y), d));\n"
    "      c = wood * l + sp * u_spec.x;\n"
    "    } else if (u_mode == 9) {\n"                                                            /* den: walls */
    "      vec2 p = v_uv; vec3 c0;\n"
    "      if (p.y < 0.92) { float bx = fract(p.x / 0.12); vec3 wd = vec3(0.30, 0.18, 0.10) * (0.85 + 0.25 * h1(vec2(floor(p.x / 0.12), 9.0)));\n"
    "        c0 = wd * mix(0.45, 1.0, smoothstep(0.0, 0.03 + fwidth(p.x / 0.12), min(bx, 1.0 - bx))); }\n"
    "      else if (p.y < 0.98) c0 = vec3(0.36, 0.22, 0.12) * (p.y < 0.935 ? 0.7 : 1.0);\n"
    "      else { float st = smoothstep(0.40, 0.60, abs(fract(p.x * 5.0) - 0.5) * 2.0);\n"
    "        c0 = mix(vec3(0.16, 0.23, 0.19), vec3(0.20, 0.28, 0.23), st);\n"
    "        vec2 m = abs(fract(vec2(p.x * 5.0 + 0.5, p.y * 3.0)) - 0.5); if (m.x + m.y < 0.06) c0 *= 1.35; }\n"
    "      c = c0 * l + sp * u_spec.x;\n"
    "    } else if (u_mode == 10) {\n"                                                           /* den posters: fluorescent inks */
    "      c = base * l + sp * u_spec.x + base * base * u_glow * 0.85;\n"
    "#ifndef FM_ROOM\n"
    "    } else if (u_mode == 6) { vec4 t = texture(u_tex, v_uv);\n"                          /* printed art */
    "      if (t.a < 0.5) discard;\n"
    "      c = t.rgb * u_color.rgb * (l + vec3(u_glow));\n"
    "#endif\n"
    "    } else c = base * l + sp * u_spec.x; }\n"
    "  if (u_linear != 0) c = pow(max(c, vec3(0.0)), vec3(2.2));\n"
    "  o = vec4(c, u_color.a); }\n";

/* The tracked hand's own small shader (2026-11-24): the Quest profiler showed
 * the jointed hands, close to the eyes and drawn from some 80 overlapping
 * pieces with the full lamp shader, cost 6-9 ms of the 13.9 ms frame. Lit
 * from the viewer only; no lamps, no baked light, no discard. */
static const char *k_hvs =
    "#version 330 core\n"
    "in vec3 a_pos; in vec3 a_nrm;\n"
    "uniform mat4 u_mvp; uniform mat4 u_model;\n"
    "out vec3 v_n; out vec3 v_p;\n"
    "void main(){ v_n = mat3(u_model) * a_nrm; v_p = (u_model * vec4(a_pos, 1.0)).xyz;\n"
    "  gl_Position = u_mvp * vec4(a_pos, 1.0); }\n";
static const char *k_hfs =
    "#version 330 core\n"
    "in vec3 v_n; in vec3 v_p; out vec4 o;\n"
    "uniform vec3 u_col; uniform vec3 u_eye; uniform int u_lin;\n"
    "void main(){ float k = 0.25 + 0.75 * abs(dot(normalize(v_n), normalize(u_eye - v_p)));\n"
    "  vec3 c = u_col * k;\n"
    "  if (u_lin != 0) c = pow(c, vec3(2.2));\n"
    "  o = vec4(c, 1.0); }\n";
/* Meta's own hand mesh (the headset's XR_FB_hand_tracking_mesh, as in the
 * Quick & Crash project), bent on the GPU by the 26 tracked joints: one draw
 * per hand. Same fragment shader as above (v_n, v_p). */
static const char *k_skvs =
    "#version 330 core\n"
    "in vec3 a_pos; in vec3 a_nrm; in vec4 a_bi; in vec4 a_bw;\n"
    "uniform mat4 u_vp; uniform mat4 u_j[26];\n"
    "out vec3 v_n; out vec3 v_p;\n"
    "void main(){ ivec4 i = ivec4(clamp(a_bi, 0.0, 25.0)); vec4 w = a_bw / max(dot(a_bw, vec4(1.0)), 1e-4);\n"
    "  mat4 s = u_j[i.x] * w.x + u_j[i.y] * w.y + u_j[i.z] * w.z + u_j[i.w] * w.w;\n"
    "  vec4 p = s * vec4(a_pos, 1.0); v_p = p.xyz; v_n = mat3(s) * a_nrm;\n"
    "  gl_Position = u_vp * p; }\n";
/* Meta's hand, lit (2026-11-24, session 2): the room's baked light (the
 * same three lookups as the main shader) and the HAND_LAMPS live lamps that
 * reach the hand most (pad glow, screen, marquee, TV), diffuse only, plus a
 * little light from the viewer so a hand is never black. FM573_VR_HAND_LIGHT=0:
 * the old viewer-lit hand. */
#define HAND_LAMPS 4
static const char *k_skfs =
    "#version 330 core\n"
    "in vec3 v_n; in vec3 v_p; out vec4 o;\n"
    "uniform vec3 u_col; uniform vec3 u_eye; uniform int u_lin; uniform float u_fill;\n"
    "uniform int u_hn; uniform vec4 u_hl[4]; uniform vec3 u_hc[4];\n"
    "uniform mat4 u_bake_m; uniform mat3 u_bake_r; uniform float u_bake_k; uniform sampler3D u_bk; uniform vec2 u_bake_c;\n"
    "void main(){ vec3 n = normalize(v_n); vec3 vd = normalize(u_eye - v_p); if (dot(n, vd) < 0.0) n = -n;\n"
    "  vec3 l = vec3(u_fill * (0.35 + 0.65 * dot(n, vd)));\n"
    "  for (int i = 0; i < 4; i++) { if (i >= u_hn) break; vec3 d = u_hl[i].xyz - v_p; float r2 = dot(d, d);\n"
    "    float nl = (dot(n, d) * inversesqrt(r2 + 1e-6) + 0.3) / 1.3; float rr = u_hl[i].w * u_hl[i].w;\n"
    "    l += u_hc[i] * (max(nl, 0.0) / (1.0 + r2 / rr)); }\n"
    "  if (u_bake_k > 0.0) { vec3 bp = (u_bake_m * vec4(v_p, 1.0)).xyz; vec3 nb = u_bake_r * n; vec3 w = nb * nb;\n"
    "    float ty = clamp(bp.y, u_bake_c.x, u_bake_c.y) * 0.16666667;\n"
    "    vec3 bx = texture(u_bk, vec3(bp.x, ty + (nb.x >= 0.0 ? 0.0 : 0.16666667), bp.z)).rgb;\n"
    "    vec3 by = texture(u_bk, vec3(bp.x, ty + (nb.y >= 0.0 ? 0.33333333 : 0.5), bp.z)).rgb;\n"
    "    vec3 bz = texture(u_bk, vec3(bp.x, ty + (nb.z >= 0.0 ? 0.66666667 : 0.83333333), bp.z)).rgb;\n"
    "    l += (bx * w.x + by * w.y + bz * w.z) * u_bake_k; }\n"
    "  vec3 c = u_col * l;\n"
    "  if (u_lin != 0) c = pow(max(c, vec3(0.0)), vec3(2.2));\n"
    "  o = vec4(c, 1.0); }\n";
static GLuint s_hprog, s_skprog;
static int s_sk_lit;                   /* s_skprog is the lit one (k_skfs) */
static GLint uh_mvp, uh_model, uh_col, uh_eye, uh_lin;
static GLint us_vp, us_j, us_col, us_eye, us_lin, us_fill, us_hn, us_hl, us_hc, us_bake_m, us_bake_r, us_bake_k, us_bk, us_bake_c;
typedef struct { GLuint vao, vbo, ebo; GLsizei count; uint32_t gen; } fm_skin_mesh;
static fm_skin_mesh s_meta_hand[2];
static float s_eye_now[3];
static int s_linear_now;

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
static GLint u_bake_m, u_bake_r, u_bake_k, u_bake_c, u_bk, u_fade, u_carpet, u_carpet_r;
/* The room's own program (2026-11-24, session 2): k_fs built with FM_ROOM,
 * which leaves out everything the room does not draw (the game picture and
 * its CRT, sprites, cut-out art, the marquee dots, the procedural carpet), so
 * the GPU needs fewer registers for each room pixel. The draw code reads the
 * uniform locations from the globals above; room_locs swaps the whole set. */
#define FM_LOC_LIST(X) X(u_mvp) X(u_model) X(u_color) X(u_mode) X(u_linear) X(u_tex) X(u_nl) X(u_lpos) X(u_lcol) \
    X(u_ldir) X(u_eye) X(u_front) X(u_glow) X(u_spec) X(u_time) X(u_mq) X(u_bake_m) X(u_bake_r) X(u_bake_k) \
    X(u_bake_c) X(u_bk) X(u_fade) X(u_carpet) X(u_carpet_r) X(u_crt) X(u_dots)
#define FM_LOC_FIELD(n) GLint n;
typedef struct { FM_LOC_LIST(FM_LOC_FIELD) } fm_locs;
static fm_locs s_loc_main, s_loc_room;
static GLuint s_rprog;
static int s_room_prog_want = 1, s_room_prog_on;   /* FM573_VR_ROOM_PROG=0: the room with the main program */
static GLint u_mvp, u_model, u_color, u_mode, u_linear, u_tex, u_nl, u_lpos, u_lcol, u_ldir, u_dots, u_eye, u_front, u_glow, u_spec, u_time, u_crt, u_mq;
static sys573 *s_board;
static volatile uint32_t s_vr_pads;     /* pads a fist is on, bit = pad */
static volatile uint32_t s_vr_touch;    /* cabinet buttons a glove is on (SYS573_BTN_*) */
/* Autoplay (testing aid, t604): the button on the far-left plate turns it on
 * and off. While on, every pad the game lights is hit for you after a short
 * random delay (FM573_AUTOPLAY_MS="min,max", default 60,140 ms), and Start is
 * pressed when its lamp has been on for a moment (to start, continue and pick
 * on the course select; it still needs credits). Works like the keyboard's
 * pad keys. Each hit is an "AUTO hit" line in the play log. Off at start. */
static volatile int s_autoplay;
static volatile uint32_t s_auto_pads, s_auto_buttons;   /* held by the autoplayer now */
static volatile uint32_t s_auto_thud;                   /* pads hit since the XR thread last looked */
/* The picture (the three buttons on the far-right plate; saved in
 * vr_settings.txt as screen / crt / glow; FM573_VR_SCREEN, FM573_VR_CRT,
 * FM573_VR_GLOW set them for one run):
 *   screen  0 the cabinet's 20-inch monitor, 1 a big tube filling the recess
 *           at the glass, 2 big and close: just behind the pads,
 *           3 floating: the cabinet is gone (the pads, the buttons and the
 *           side plates stay) and a 1.6 m tube hangs in the air behind the pads,
 *           4 wall: the cabinet is gone and the picture is projected on the
 *           wall behind where it stood at the floating size (1.6 m),
 *           5 projector: the same, 3 m wide (both flat pictures: no CRT look)
 *   crt     the CRT look: 0 off (the plain picture), 1 subtle, 2 strong
 *   glow    the picture's own colours lighting the cabinet, the gloves and
 *           the floor in front: 0 off (a constant soft glow), 1 soft, 2 full */
#define SCREEN_MODES 6
#define SCREEN_BARE 3    /* from this mode on the cabinet is not drawn */
#define SCREEN_WALL 4    /* from this mode on the picture is projected on the back wall */
static int s_screen_mode, s_crt = 1, s_glow = 1;
static int s_cab_on = 1;            /* the cabinet drawn (CABINET button; follows the screen mode until pressed) */
static int s_cab_saved;             /* vr_settings.txt had a cabinet line */
static float s_pad_see;             /* pads see-through 0 solid .. 1 most see-through (right slider plate) */
#define PAD_SEE_MIN_ALPHA 0.15f      /* the pads at the top of the slider */
static const struct { float w, h, y, depth; } k_screen[SCREEN_MODES] = {   /* depth: behind the pad plane */
    { MONITOR_W, MONITOR_H, MONITOR_Y, MONITOR_BACK },
    { 0.640f, 0.480f, 1.300f, GLASS_BACK - 0.004f },
    { 0.640f, 0.480f, 1.265f, 0.045f },       /* right behind the pads, level with their middle row */
    { 1.600f, 1.200f, 1.400f, 0.750f },       /* floating: about 1.5 m from the player's eyes */
    { 1.600f, 1.200f, 1.400f, ROOM_BACK - 0.030f - PAD_PLANE_DEPTH },   /* on the wall, the floating size */
    { 3.000f, 2.250f, 1.300f, ROOM_BACK - 0.030f - PAD_PLANE_DEPTH },   /* on the wall behind the cabinet, 3 m */
};
static volatile uint32_t s_disp_lines;        /* the game's picture height in lines (emulation thread) */
#define SCR_ZX 2
#define SCR_ZY 2
static float s_scr_light[SCR_ZX * SCR_ZY][3]; /* the picture's light per zone (bottom row first), eased */
static int s_scr_have;                        /* zone colours have been read at least once */
/* Pop-out (t901): game sprites taken off the picture and drawn in the room,
 * through the runtime's sprite layers (psx_mod_sprite_rules). Each has three
 * settings (the buttons on the far-left POP plate; saved as pop_good and
 * pop_combo; FM573_VR_POP_GOOD / FM573_VR_POP_COMBO for one run):
 * 0 off (as the game draws it), 1 copy (on the picture AND popped out),
 * 2 move (only popped out).
 *   GOOD   GOOD! and BAD! appear on the face of the pad that was hit, where
 *          it stood while lit (the game's place for them tells the pad).
 *   COMBO  the combo number and its COMBO label come forward to the depth of
 *          the pads' back faces, keeping their layout from the picture. */
static int s_pop_good = 2, s_pop_combo = 2;
static int s_pop_depth = 0;   /* general depth (off for new players, 2026-11-22): 0 off, 1..POP_DEPTH_LEVELS-1 the spacing (k_pop_step) */
#define POP_DEPTH_LEVELS 5
static float s_pad_lit_out[SYS573_PAD_COUNT] = { 0.85f, 0.85f, 0.85f, 0.85f, 0.85f, 0.85f };   /* pad's opening while lit */
enum { POP_LAYER_JUDGE = 1, POP_LAYER_COMBO = 2, POP_LAYER_GENERAL = 3, POP_LAYER_KEEP = 4 };   /* KEEP: matched only to stay in the picture */
static void pop_rules_apply(void);
enum { LABEL_SCREEN, LABEL_CRT, LABEL_GLOW, LABEL_AUTO, LABEL_GOOD, LABEL_COMBO, LABEL_DEPTH, LABEL_CAB, LABEL_PADS, LABEL_LAMPS, LABEL_BLACK, LABEL_HEIGHT, LABEL_N };   /* lit labels on the plates */
static void label_draw(int which, float x, float y);
static volatile uint32_t s_vr_buttons;  /* cabinet buttons held on the Touch controllers */
/* Gloves against pads, for the emulation thread (fm_vr_pad_pushes): the
 * furthest in each pad has been held since the last time it was taken. */
static volatile float s_push_limit[SYS573_PAD_COUNT], s_push_vel[SYS573_PAD_COUNT];
static volatile uint32_t s_push_seq, s_push_taken;
static volatile uint32_t s_recentre_request;

/* A drawable: its own VAO/VBO, FM_VTX floats per vertex (pos, normal, uv,
 * colour). */
/* A mesh is drawn in chunks of about a metre (big meshes: the room, the
 * cabinet), each with a bounding sphere in the mesh's own space, so each
 * chunk gets only the lamps that can reach it (lamps_for_chunk). */
typedef struct { GLint first; GLsizei count; float c[3], r; } fm_chunk;
/* vao_s ...: the same vertices chunked for LIGHTING SIMPLE (mesh_whole). */
typedef struct { GLuint vao, vbo; GLsizei count; int nch; fm_chunk *ch; GLuint vao_s, vbo_s; int nch_s; fm_chunk *ch_s; int tried_s; } fm_mesh;
static mat4 s_vp, s_cab, s_deck;   /* view-projection; cabinet frame; pad plane */
/* Option plates (fm_model_plate): each one's frame takes the cabinet-frame
 * coordinates it was designed in (beside the side panels) to its place on
 * an arc round the player, turned to face them (plates_layout). A folded
 * plate shows only its line icon. */
static mat4 s_plate[PLATES];
static fm_mesh s_plate_mesh[PLATES];
static uint32_t s_plates_folded;     /* bit k: plate k folded to its icon (saved) */
static float s_plate_r = 0.75f;      /* arc radius round the player, metres (FM573_VR_PLATE_R) */
static float s_plate_a0 = 1.2217f;   /* angle of the first plate from straight ahead, radians (70 degrees, clear of the cabinet; FM573_VR_PLATE_ANGLE) */
#define PLATE_A_MIN 30.0f            /* degrees: beside the cabinet (smaller angles reach into it) */
#define PLATE_A_MAX 140.0f           /* degrees: behind you (the last plates meet at 180) */
static int plate_at(float x) {       /* the plate a cabinet-frame x lies on */
    int i = (int)floorf((fabsf(x) - CAB_W * 0.5f) / SLIDER_PLATE_W);
    if (x > 0) { i = i < 0 ? 0 : i > 4 ? 4 : i; return i == 4 ? 8 : i; }
    i = i < 0 ? 0 : i > 3 ? 3 : i;
    return 4 + i;
}
static int plate_open(int k) { return !(s_plates_folded & (1u << k)); }
static int s_menu_open;               /* the pause menu is open (pause menu section) */
static uint32_t s_coin_request, s_test_request;   /* from the pause menu: a coin / a Test press (buttons_update) */
static int s_menu_bare;               /* a hand is tracked bare: the menu is used by touch */
static float s_hz_want;               /* the headset refresh rate asked for (PICTURE > REFRESH RATE; FM573_VR_HZ), 0 = the headset's own */
static int s_cursor_on, s_cursor_down; /* the fingertip cursor on the menu panel (menu_touch_update) */
static float s_cursor_x, s_cursor_y, s_cursor_z;
static fm_mesh s_sphere;
static fm_mesh s_card, s_cube, s_cyl, s_prism, s_pad_shell, s_pad_led, s_pad_shell_low, s_pad_led_low, s_cabinet, s_room, s_room_floor, s_room_walls, s_glove[2];
static int s_glove_plain;   /* 1: the stand-in glove (it carries its own colours) */
/* Hand options, cycled with the hand panel on the cabinet's right side.
 * 0 and 1 are the boxing gloves of vr_glove.fmm in black and red; the rest
 * come from data573/vr_hands.txt (tools/make_vr_hands.py): one mesh each,
 * colours baked in, mirrored for the right hand. Each has its own punch
 * point at the front of its knuckles. */
#define HAND_MAX 10
static fm_mesh s_hand_mesh[HAND_MAX][2];
static char s_hand_title[HAND_MAX][48] = { "Boxing gloves (black)", "Boxing gloves (red)" };
static int s_hand_real = -1;           /* the option "Your hands" (hand tracking), or -1 */
static PSXModOpenXRHandJoints s_hj;    /* this frame's hand joints */
static float s_hand_lead = 0.020f;     /* bare hands: the punch ball leads the palm along its velocity, s (FM573_VR_HAND_LEAD) */
static float s_hand_coast = 0.080f;    /* bare hands: the ball coasts on through a tracking gap mid-punch, s (FM573_VR_HAND_COAST) */
static int s_hand_coasting[2];         /* this frame the hand is coasting (not drawn) */
#define FINGERTIP_R 0.009f             /* a fingertip as a small ball, for the plates (hand_reach) */
#define FM_POSE_PALM 2                 /* glove placed from a tracked hand's palm (pose_kind) */
static float s_hand_front[HAND_MAX];   /* palm to the front of the knuckles, metres (0: GLOVE_FRONT) */
static int s_hand_n = 2, s_hand = 1;   /* new players start with the red boxing gloves */
/* The Quest and the Steam Frame build leave the leather gloves (vr_hands.txt entry "realistic", ~307k triangles) out: too heavy
 * for them (S5). s_hand_skip is the slot that entry would have had, -1 if nothing was skipped. The settings file keeps the full
 * numbering (as on the PC), so a file moves between builds; hand_saved_index / hand_from_saved map to and from the shorter list. */
#if defined(__ANDROID__) || defined(__linux__)
static int s_hand_skip = -1;
static int s_hand_from_file;           /* s_hand was read from vr_settings.txt (settings_load) */
static int hand_saved_index(int h) { return s_hand_skip >= 0 && h >= s_hand_skip ? h + 1 : h; }
#endif
/* FM573_VR_BENCH=1: the glove benchmark. Every 6 s the next hand option is
 * drawn (all of them, then none at all as the baseline), and the scene's
 * average GPU and CPU time over the last 5 s of each is written to the play
 * log as a BENCH line, for BENCH_ROUNDS rounds, then it stops and the hand
 * chosen on the panel is back. Stand still looking at the cabinet while it
 * runs.
 * s_bench_hand: the option being measured (s_hand_n = no hands), or -1. */
#define BENCH_ROUNDS 2   /* the benchmark stops by itself after this many rounds */
static int s_bench_on, s_bench_hand = -1, s_bench_round;
/* A/B test of the runtime's desktop-mirror vsync fix (t712): "fix" = the
 * desktop mirror swaps without vsync while the headset runs, "old" = it
 * waits for the monitor as before. FM573_VR_AB=<seconds> alternates the two
 * in blocks of that length during one session; with the performance monitor
 * shown, touching its screen with a glove switches by hand. Every switch is
 * an "AB" line in the play log and each PERF line ends with "ab fix|old";
 * tools/analyse_play_log.py compares the two. */
static float s_ab_period;      /* FM573_VR_AB: seconds per block, 0 = by hand only */
static int s_ab_mode = -1;     /* 0 fix, 1 old; -1 not asked yet */
static int s_ab_block;
static uint64_t s_ab_since;    /* performance counter at the last switch */
static int s_ab_touch[2];      /* per glove: on the monitor's screen */
static int s_perf_at_ok;       /* the monitor has been placed (s_perf_at valid) */
static double s_bench_t, s_bench_gpu, s_bench_cpu, s_bench_late;
static int s_bench_n, s_bench_gpu_n;
static uint32_t s_bench_tris;
static GLuint s_dot_tex;    /* the marquee's dots: SYS573_DOT_COLS x SYS573_DOT_ROWS, see shader mode 3 */
/* Cabinet artwork from the user's own photos (tools/make_vr_art.py writes
 * them to data573; never committed). 0 = not there: plain colours as before. */
static GLuint s_art_topper, s_art_card;
static fm_mesh s_topper;
static fm_mesh s_den, s_den_glow, s_den_screen, s_den_posters;
static int s_plain_floor;            /* -Sweep A/B: the carpet without its pattern, to measure what the pattern costs */
/* FM573_VR_ROOM and vr_settings.txt "room". PLAIN and VOID are the light ones
 * for slower headsets: no textures, no furniture, one lamp; VOID draws no room. */
enum { ROOM_ARCADE, ROOM_DEN, ROOM_PLAIN, ROOM_VOID, ROOM_STYLES };
static const char *const k_room_log[ROOM_STYLES] = { "arcade", "den", "plain", "void" };
static const char *const k_room_menu[ROOM_STYLES] = { "ARCADE", "DEN", "PLAIN", "VOID" };
static int s_room_style = ROOM_DEN;
static float s_time;                 /* seconds, for the CRT's picture */
static float s_topper_gain = 1.0f;   /* FM573_VR_TOPPER: 0 no topper, 1 normal, up to 2 brighter */
static float s_card_on = 1.0f;       /* FM573_VR_CARD: 0 hides the instruction card */
static float s_cord_on = 0.0f, s_cord_len = CORD_LEN;   /* FM573_VR_CORDS (off by default until the options menu), FM573_VR_CORD_LEN */
static float s_topper_col[2][3];     /* average colour of the left and right halves of the topper art */
static int s_dot_flags;     /* FM573_VR_DOT: 1 mirror left-right, 2 upside down, 4 swap red and green */
static float s_mq_gain = 1.0f;   /* marquee brightness: its dots and the light they throw (pause menu; FM573_VR_MARQUEE_LIGHT) */
static float s_blacklight = 1.0f; /* FM573_VR_BLACKLIGHT (draw_room) */

#if defined(__ANDROID__)
/* Meta Quest (2026-11-23): OpenGL ES 3.2. The shaders are written as GLSL 330
 * core; the version line becomes 320 es with default precisions (checked with
 * glslangValidator as GLSL ES 3.20). glClearDepth is glClearDepthf there. */
void glClearDepthf(float depth);
#define glClearDepth(d) glClearDepthf((float)(d))
static const char *gles_source(const char *src, char *buf, size_t cap) {
    static const char hdr[] = "#version 320 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler3D;\n";
    const char *body = src;
    if (!strncmp(body, "#version", 8)) { const char *nl = strchr(body, '\n'); body = nl ? nl + 1 : body; }
    if (strlen(hdr) + strlen(body) + 1 > cap) return src;
    snprintf(buf, cap, "%s%s", hdr, body);
    return buf;
}
#endif

static GLuint compile(GLenum type, const char *src) {
    GLuint sh = p_glCreateShader(type);
#if defined(__ANDROID__)
    static char es[16384];
    src = gles_source(src, es, sizeof es);
#endif
    p_glShaderSource(sh, 1, &src, NULL);
    p_glCompileShader(sh);
    GLint ok = 0;
    p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        PFNGLGETSHADERINFOLOGPROC info = (PFNGLGETSHADERINFOLOGPROC)SDL_GL_GetProcAddress("glGetShaderInfoLog");
        if (info) info(sh, sizeof log, NULL, log);
        printf("[fm_vr] shader compile failed: %s\n", log);
        p_glDeleteShader(sh);
        return 0;
    }
    return sh;
}

/* Sort the triangles into cells of about a metre and give each cell's
 * run of vertices a bounding sphere. Returns the reordered copy (caller
 * frees) or NULL to keep the vertices as they are (one chunk). */
#define FM_CHUNK_MAX 128
/* LIGHTING SIMPLE picks 4 lamps per chunk, so two chunks sharing one smooth
 * surface show the join: a tall cylinder's two triangles per facet fell in
 * different cells and drew dark lines down the cabinet's posts. For each
 * triangle, the point that chooses its cell: the middle of the smooth surface
 * it belongs to (triangles joined by vertices with the same place and normal),
 * or its own centroid where that surface is over WHOLE_MAX metres long (a
 * room's floor or wall needs different lamps in different places). */
#define WHOLE_MAX 2.5f
static int whole_root(int *up, int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }
static float *mesh_whole(const float *v, size_t vertices) {
    const size_t tris = vertices / 3;
    size_t cap = 16;
    while (cap < vertices * 2) cap *= 2;
    int *slot = (int *)malloc(cap * sizeof(int)), *up = (int *)malloc(tris * sizeof(int));
    float *box = (float *)malloc(tris * 6 * sizeof(float)), *mid = (float *)malloc(tris * 3 * sizeof(float));
    if (!slot || !up || !box || !mid) { free(slot); free(up); free(box); free(mid); return NULL; }
    memset(slot, -1, cap * sizeof(int));
    for (size_t t = 0; t < tris; t++) up[t] = (int)t;
    for (size_t i = 0; i < vertices; i++) {
        int32_t key[6];
        for (int k = 0; k < 6; k++) key[k] = (int32_t)floorf(v[i * FM_VTX + k] * (k < 3 ? 10000.0f : 100.0f) + 0.5f);
        uint32_t h = 2166136261u;
        for (int k = 0; k < 6; k++) h = (h ^ (uint32_t)key[k]) * 16777619u;
        for (size_t at = h & (cap - 1);; at = (at + 1) & (cap - 1)) {
            if (slot[at] < 0) { slot[at] = (int)i; break; }
            const float *o = &v[(size_t)slot[at] * FM_VTX];
            int k = 0;
            while (k < 6 && (int32_t)floorf(o[k] * (k < 3 ? 10000.0f : 100.0f) + 0.5f) == key[k]) k++;
            if (k < 6) continue;
            up[whole_root(up, (int)(i / 3))] = whole_root(up, slot[at] / 3);
            break;
        }
    }
    for (size_t t = 0; t < tris; t++)
        for (int k = 0; k < 3; k++) { box[t * 6 + k] = 1e30f; box[t * 6 + 3 + k] = -1e30f; }
    for (size_t i = 0; i < vertices; i++) {
        float *b = &box[(size_t)whole_root(up, (int)(i / 3)) * 6];
        for (int k = 0; k < 3; k++) {
            const float x = v[i * FM_VTX + k];
            if (x < b[k]) b[k] = x;
            if (x > b[3 + k]) b[3 + k] = x;
        }
    }
    for (size_t t = 0; t < tris; t++) {
        const float *b = &box[(size_t)whole_root(up, (int)t) * 6];
        const int whole = b[3] - b[0] <= WHOLE_MAX && b[4] - b[1] <= WHOLE_MAX && b[5] - b[2] <= WHOLE_MAX;
        for (int k = 0; k < 3; k++)
            mid[t * 3 + k] = whole ? 0.5f * (b[k] + b[3 + k])
                                   : (v[(t * 3) * FM_VTX + k] + v[(t * 3 + 1) * FM_VTX + k] + v[(t * 3 + 2) * FM_VTX + k]) / 3.0f;
    }
    free(slot); free(up); free(box);
    return mid;
}

/* mid: per triangle, the point that chooses its cell (NULL: its centroid). */
static float *mesh_chunk(fm_mesh *m, const float *v, size_t vertices, const float *mid) {
    m->nch = 0; m->ch = NULL;
    const size_t tris = vertices / 3;
    if (!tris) return NULL;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    for (size_t i = 0; i < vertices; i++)
        for (int k = 0; k < 3; k++) {
            const float x = v[i * FM_VTX + k];
            if (x < lo[k]) lo[k] = x;
            if (x > hi[k]) hi[k] = x;
        }
    /* About a metre for a room; an eighth of the mesh for smaller things
     * (the cabinet: 30 cm), so short-reach lamps stay on few chunks. */
    float emax = 0;
    for (int k = 0; k < 3; k++) if (hi[k] - lo[k] > emax) emax = hi[k] - lo[k];
    float cell = emax / 8.0f < 0.25f ? 0.25f : emax / 8.0f > 1.0f ? 1.0f : emax / 8.0f;
    int n[3];
    for (;;) {
        for (int k = 0; k < 3; k++) { n[k] = (int)ceilf((hi[k] - lo[k]) / cell - 0.05f); if (n[k] < 1) n[k] = 1; }
        if (n[0] * n[1] * n[2] <= FM_CHUNK_MAX) break;
        cell *= 1.25f;
    }
    const int cells = n[0] * n[1] * n[2];
    int *tc = (int *)malloc(tris * sizeof(int));
    int *cnt = (int *)calloc((size_t)cells + 1, sizeof(int));
    float *out = cells > 1 ? (float *)malloc(vertices * FM_VTX * sizeof(float)) : NULL;
    fm_chunk *ch = (fm_chunk *)calloc((size_t)cells, sizeof(fm_chunk));
    if (!tc || !cnt || !ch || (cells > 1 && !out)) { free(tc); free(cnt); free(out); free(ch); return NULL; }
    for (size_t t = 0; t < tris; t++) {
        int id = 0;
        for (int k = 2; k >= 0; k--) {
            const float cx = mid ? mid[t * 3 + k]
                                 : (v[(t * 3) * FM_VTX + k] + v[(t * 3 + 1) * FM_VTX + k] + v[(t * 3 + 2) * FM_VTX + k]) / 3.0f;
            int q = (int)((cx - lo[k]) / cell);
            if (q < 0) q = 0;
            if (q >= n[k]) q = n[k] - 1;
            id = id * n[k] + q;
        }
        tc[t] = id; cnt[id + 1]++;
    }
    for (int i = 0; i < cells; i++) cnt[i + 1] += cnt[i];   /* first triangle of each cell */
    int nch = 0;
    for (int i = 0; i < cells; i++) {
        if (cnt[i + 1] == cnt[i]) continue;
        fm_chunk *c = &ch[nch++];
        c->first = cnt[i] * 3; c->count = (cnt[i + 1] - cnt[i]) * 3;
    }
    if (out) {
        int *at = (int *)malloc((size_t)cells * sizeof(int));
        if (!at) { free(tc); free(cnt); free(out); free(ch); return NULL; }
        memcpy(at, cnt, (size_t)cells * sizeof(int));
        for (size_t t = 0; t < tris; t++)
            memcpy(out + (size_t)(at[tc[t]]++) * 3 * FM_VTX, v + t * 3 * FM_VTX, 3 * FM_VTX * sizeof(float));
        free(at);
    }
    const float *src = out ? out : v;
    for (int i = 0; i < nch; i++) {   /* each chunk's sphere: its box's centre and half-diagonal */
        fm_chunk *c = &ch[i];
        float a[3] = { 1e30f, 1e30f, 1e30f }, b[3] = { -1e30f, -1e30f, -1e30f };
        for (GLint j = c->first; j < c->first + c->count; j++)
            for (int k = 0; k < 3; k++) {
                const float x = src[(size_t)j * FM_VTX + k];
                if (x < a[k]) a[k] = x;
                if (x > b[k]) b[k] = x;
            }
        float r2 = 0;
        for (int k = 0; k < 3; k++) { c->c[k] = 0.5f * (a[k] + b[k]); r2 += 0.25f * (b[k] - a[k]) * (b[k] - a[k]); }
        c->r = sqrtf(r2);
    }
    free(tc); free(cnt);
    m->nch = nch; m->ch = ch;
    return out;
}

static void mesh_buffer(GLuint *vao, GLuint *vbo, const float *v, size_t vertices) {
    const GLsizei stride = FM_VTX * sizeof(float);
    p_glGenVertexArrays(1, vao);
    p_glBindVertexArray(*vao);
    p_glGenBuffers(1, vbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, *vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vertices * FM_VTX * sizeof(float)), v, GL_STATIC_DRAW);
    for (GLuint i = 0; i < 4; i++) p_glEnableVertexAttribArray(i);
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void *)0);
    p_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void *)(3 * sizeof(float)));
    p_glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void *)(6 * sizeof(float)));
    p_glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, (void *)(8 * sizeof(float)));
}

static void mesh_upload(fm_mesh *m, const float *v, size_t vertices) {
    float *sorted = mesh_chunk(m, v, vertices, NULL);
    mesh_buffer(&m->vao, &m->vbo, sorted ? sorted : v, vertices);
    m->count = (GLsizei)vertices;
    free(sorted);
    m->vao_s = m->vbo_s = 0; m->nch_s = 0; m->ch_s = NULL; m->tried_s = 0;
}

#ifndef GL_MAP_READ_BIT
#define GL_MAP_READ_BIT 0x0001
#endif
/* The second copy for LIGHTING SIMPLE, made the first time it draws the mesh
 * (GL thread) from the vertices read back out of the mesh's buffer, so it takes
 * no memory while SIMPLE is off. On any failure the normal chunks are drawn. */
static void mesh_whole_make(fm_mesh *m) {
    m->tried_s = 1;
    if (m->nch <= 1 || !p_glMapBufferRange || !p_glUnmapBuffer) return;
    const size_t vertices = (size_t)m->count, bytes = vertices * FM_VTX * sizeof(float);
    float *v = (float *)malloc(bytes);
    if (!v) return;
    p_glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    const void *p = p_glMapBufferRange(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, GL_MAP_READ_BIT);
    int got = 0;
    if (p) { memcpy(v, p, bytes); got = p_glUnmapBuffer(GL_ARRAY_BUFFER) != 0; }
    float *mid = got ? mesh_whole(v, vertices) : NULL;
    if (mid) {
        fm_mesh w = { 0 };
        float *ws = mesh_chunk(&w, v, vertices, mid);
        free(mid);
        if (w.nch) {
            mesh_buffer(&m->vao_s, &m->vbo_s, ws ? ws : v, vertices);
            m->nch_s = w.nch; m->ch_s = w.ch;
        } else free(w.ch);
        free(ws);
    }
    free(v);
}

/* Let a mesh go (to build it again). */
static void mesh_free(fm_mesh *m) {
    if (m->vbo && p_glDeleteBuffers) p_glDeleteBuffers(1, &m->vbo);
    if (m->vao && p_glDeleteVertexArrays) p_glDeleteVertexArrays(1, &m->vao);
    if (m->vbo_s && p_glDeleteBuffers) p_glDeleteBuffers(1, &m->vbo_s);
    if (m->vao_s && p_glDeleteVertexArrays) p_glDeleteVertexArrays(1, &m->vao_s);
    m->vao = m->vbo = m->vao_s = m->vbo_s = 0; m->count = 0;
    free(m->ch); m->ch = NULL; m->nch = 0;
    free(m->ch_s); m->ch_s = NULL; m->nch_s = 0; m->tried_s = 0;
}

/* Upload vertices given as `in_stride` floats each (6: pos, normal; 8: + uv;
 * FM_VTX: + colour), filling what is missing with uv 0 and white. mirror_x
 * flips the mesh left to right (the other hand's glove). */
static void mesh_upload_from(fm_mesh *m, const float *in, size_t vertices, int in_stride, int mirror_x) {
    float *v = (float *)malloc(vertices * FM_VTX * sizeof(float));
    if (!v) return;
    for (size_t i = 0; i < vertices; i++) {
        float *o = v + i * FM_VTX;
        const float *s = in + i * (size_t)in_stride;
        o[6] = o[7] = 0; o[8] = o[9] = o[10] = 1;
        memcpy(o, s, (size_t)in_stride * sizeof(float));
        if (mirror_x) { o[0] = -o[0]; o[3] = -o[3]; }
    }
    mesh_upload(m, v, vertices);
    free(v);
}

/* A unit sphere (the tracked hand's joints). */
static void mesh_sphere(fm_mesh *m) {
    enum { RINGS = 8, SEGS = 12 };
    float *v = (float *)malloc((size_t)RINGS * SEGS * 6 * 8 * sizeof(float));
    if (!v) return;
    size_t k = 0;
    for (int r = 0; r < RINGS; r++)
        for (int g = 0; g < SEGS; g++) {
            const int idx[6][2] = { { r, g }, { r + 1, g }, { r + 1, g + 1 }, { r, g }, { r + 1, g + 1 }, { r, g + 1 } };
            for (int i = 0; i < 6; i++) {
                const float a = 3.14159265f * (float)idx[i][0] / RINGS, b = 6.2831853f * (float)idx[i][1] / SEGS;
                const float x = sinf(a) * cosf(b), y = cosf(a), z = sinf(a) * sinf(b);
                v[k++] = x; v[k++] = y; v[k++] = z; v[k++] = x; v[k++] = y; v[k++] = z; v[k++] = 0; v[k++] = 0;
            }
        }
    mesh_upload_from(m, v, k / 8, 8, 0);
    free(v);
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
    mesh_upload_from(m, v, k / 8, 8, 0);
    free(v);
}

/* tools/make_vr_models.py output: "FMM1", uint32 count, count x 6 floats
 * (position, normal). A second mesh, if given, gets the same data mirrored. */
static void mesh_load(fm_mesh *m, fm_mesh *mirrored, const char *name) {
    const char *dir = dir_assets();
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char magic[4];
    uint32_t n = 0;
    if (fread(magic, 1, 4, f) == 4 && memcmp(magic, "FMM1", 4) == 0 &&
        fread(&n, 4, 1, f) == 1 && n > 0 && n <= 3000000u && n % 3u == 0) {
        float *in = (float *)malloc((size_t)n * 6 * sizeof(float));
        if (in && fread(in, 6 * sizeof(float), n, f) == n) {
            mesh_upload_from(m, in, n, 6, 0);
            if (mirrored) mesh_upload_from(mirrored, in, n, 6, 1);
        }
        free(in);
    }
    fclose(f);
}

/* tools/make_vr_art.py output: "FMT1", uint32 width, height, then RGBA bytes,
 * bottom row first. Returns 0 if the file is not there. Mipmapped, so the art
 * does not shimmer from a distance. avg (optional): the average colour of the
 * left and right halves. */
static GLuint tex_upload(const uint8_t *px, const uint32_t wh[2], float avg[2][3], const char *name) {
    GLuint tex = 0;
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)wh[0], (GLsizei)wh[1], 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* CLAMP_TO_EDGE */);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            if (p_glGenerateMipmap) {
                p_glGenerateMipmap(GL_TEXTURE_2D);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            } else {
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            }
            if (avg) {
                double sum[2][3] = { { 0 } };
                size_t cnt[2] = { 0, 0 };
                for (uint32_t y = 0; y < wh[1]; y += 4)
                    for (uint32_t x = 0; x < wh[0]; x += 4) {
                        const uint8_t *t = &px[((size_t)y * wh[0] + x) * 4];
                        int half = x >= wh[0] / 2;
                        for (int k = 0; k < 3; k++) sum[half][k] += t[k] / 255.0;
                        cnt[half]++;
                    }
                for (int h = 0; h < 2; h++)
                    for (int k = 0; k < 3; k++) avg[h][k] = cnt[h] ? (float)(sum[h][k] / (double)cnt[h]) : 0.0f;
            }
            printf("[fm_vr] cabinet art: %s (%u x %u)\n", name, wh[0], wh[1]);
    return tex;
}

static GLuint tex_load(const char *name, float avg[2][3]) {
    const char *dir = dir_assets();
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char magic[4];
    uint32_t wh[2] = { 0, 0 };
    GLuint tex = 0;
    if (fread(magic, 1, 4, f) == 4 && memcmp(magic, "FMT1", 4) == 0 && fread(wh, 4, 2, f) == 2 &&
        wh[0] > 0 && wh[1] > 0 && wh[0] <= 4096 && wh[1] <= 4096) {
        size_t n = (size_t)wh[0] * wh[1] * 4;
        uint8_t *px = (uint8_t *)malloc(n);
        if (px && fread(px, 1, n, f) == n) tex = tex_upload(px, wh, avg, name);
        free(px);
    }
    fclose(f);
    return tex;
}

/* The marquee (POP topper) image the player picked in the launcher (the
 * fm.marquee mod, read in fm_board.c), or FM573_VR_TOPPER_IMAGE: a PNG, JPEG
 * or WebP, cropped to the topper's shape. It takes the place of the photo art
 * (vr_art_topper.fmt). Set from the emulation thread, loaded on the drawing
 * thread when the generation changes. */
int fm_image_load_fit(const char *path, float aspect, int max_w, uint8_t **out, int *out_w, int *out_h);
static char s_marquee_path[1024];
static volatile int s_marquee_gen, s_marquee_loaded = -1;

void fm_vr_marquee_image(const char *path) {
    snprintf(s_marquee_path, sizeof s_marquee_path, "%s", path ? path : "");
    s_marquee_gen++;
}

static GLuint marquee_load(void) {
    uint8_t *px = NULL;
    int w = 0, h = 0;
    if (!s_marquee_path[0] || !fm_image_load_fit(s_marquee_path, TOPPER_ART_ASPECT, 1024, &px, &w, &h)) return 0;
    uint32_t wh[2] = { (uint32_t)w, (uint32_t)h };
    GLuint tex = tex_upload(px, wh, s_topper_col, "marquee image");
    free(px);
    return tex;
}

/* make_vr_hands.py output: "FMM2", uint32 count, count x 9 floats (position,
 * normal, colour). Loads the left hand and its mirror image. Returns the
 * distance from the palm to the front of the knuckles, or 0 if the file is
 * not there. */
static float hand_load(fm_mesh *left, fm_mesh *right, const char *name) {
    const char *dir = dir_assets();
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0.0f;
    char magic[4];
    uint32_t n = 0;
    float front = 0.0f;
    if (fread(magic, 1, 4, f) == 4 && memcmp(magic, "FMM2", 4) == 0 &&
        fread(&n, 4, 1, f) == 1 && n > 0 && n <= 3000000u && n % 3u == 0) {
        float *in = (float *)malloc((size_t)n * 9 * sizeof(float));
        float *v = (float *)malloc((size_t)n * FM_VTX * sizeof(float));
        if (in && v && fread(in, 9 * sizeof(float), n, f) == n) {
            float zmin = 0.0f;
            for (uint32_t i = 0; i < n; i++) {
                const float *s9 = in + (size_t)i * 9;
                float *o = v + (size_t)i * FM_VTX;
                memcpy(o, s9, 6 * sizeof(float));
                o[6] = o[7] = 0.0f;
                memcpy(o + 8, s9 + 6, 3 * sizeof(float));
                if (s9[2] < zmin) zmin = s9[2];
            }
            mesh_upload_from(left, v, n, FM_VTX, 0);
            mesh_upload_from(right, v, n, FM_VTX, 1);
            front = -zmin;
        }
        free(in); free(v);
    }
    fclose(f);
    return front;
}

static void hands_load(void) {
    const char *dir = dir_assets();
    char path[1024], line[160];
    snprintf(path, sizeof path, "%s/vr_hands.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (s_hand_n < HAND_MAX && fgets(line, sizeof line, f)) {
        char name[48], file[96];
        if (sscanf(line, "%47s", name) != 1) continue;
        const char *title = line + strlen(name);
        while (*title == ' ' || *title == '\t') title++;
        snprintf(file, sizeof file, "vr_hand_%s.fmm", name);
#if defined(__ANDROID__) || defined(__linux__)
        if (!strcmp(name, "realistic")) {
            if (s_hand_skip < 0) s_hand_skip = s_hand_n;
            printf("[fm_vr] hand skipped on this build: %s (too heavy); the hand list is one shorter from slot %d\n", name, s_hand_skip);
            continue;
        }
#endif
        float front = hand_load(&s_hand_mesh[s_hand_n][0], &s_hand_mesh[s_hand_n][1], file);
        if (front <= 0.0f) continue;
        snprintf(s_hand_title[s_hand_n], sizeof s_hand_title[0], "%s", title);
        s_hand_title[s_hand_n][strcspn(s_hand_title[s_hand_n], "\r\n")] = 0;
        s_hand_front[s_hand_n] = front < 0.03f ? 0.03f : front > 0.14f ? 0.14f : front;
        printf("[fm_vr] hand %d: %s (%s)\n", s_hand_n, s_hand_title[s_hand_n], file);
        s_hand_n++;
    }
    fclose(f);
}

/* Palm to the punch point of the hand in use. */
static float hand_front(void) { return s_hand >= 2 && s_hand_front[s_hand] > 0.0f ? s_hand_front[s_hand] - 0.005f : GLOVE_FRONT; }

static float env_float(const char *name, float fallback, float lo, float hi) {
    const char *s = getenv(name);
    if (!s || !*s) return fallback;
    float v = (float)atof(s);
    return v < lo ? lo : v > hi ? hi : v;
}

static float s_stand = FM_VR_STAND, s_eye_height = FM_VR_EYE_HEIGHT, s_light = 1.0f, s_glove_pitch;
static float s_floor_adjust;      /* how far the world has been raised (+) or lowered */
static float s_lamp = 1.0f;       /* pad lamp brightness, 0..LAMP_MAX */
static int s_perf_on;              /* performance monitor shown (B held 1 s; FM573_VR_PERF=1) */
static int s_perf_count;           /* count triangles drawn (eye 0) */
static uint32_t s_perf_tris;
static uint32_t s_perf_draws;      /* draw calls, counted with them */
/* Speed switches, all off by default (ints a menu can set; env for one run):
 * FM573_VR_SCRRING     the screen light's read-back through 4 fenced buffers, never waiting
 * FM573_VR_DYNPERIOD   dynamic resolution takes the display period from the refresh rate
 * FM573_VR_CULL        chunks outside the eye's view are not drawn */
static int s_opt_scrring, s_opt_dynperiod, s_opt_cull;
/* FM573_VR_ONEDRAW      a small lit box, cylinder or prism is one draw, its lamps picked for the whole of it */
static int s_opt_onedraw;
static int s_env_scrring = -1, s_env_dynperiod = -1, s_env_cull = -1, s_env_onedraw = -1;   /* -1: not set */
#define ONEDRAW_MAX 0.6f   /* metres, the longest side */

/* The pause menu's GRAPHICS page (vr_settings.txt, written only when not the
 * default, so an untouched file stays as it was). Every default is today's look. */
static void log_line(const char *fmt, ...);
#include "fm_vr_lighttest.h"   /* XL_ bits and the light test */
static unsigned s_xlights = XL_ALL;   /* GRAPHICS > EXTRA LIGHTS: the lamps that only light the surroundings */
static fm_lt s_lt;                    /* the light test (FM573_LIGHT_TEST) */
static int s_lt_mask = -1;            /* the lights it draws with now; -1 = the player's own */
static int s_focused_now;             /* XR input focus, this frame */
static int s_gfx_scale = 100;      /* RENDER SCALE, percent 50..100 */
static int s_report_eye_w, s_report_eye_h;   /* the eye image's size, for the speed report */
static int s_simple_live;          /* LIGHTING SIMPLE and its shader is the one in use (lit_select) */
static int s_gfx_floor;            /* LOWEST SCALE, percent; 0 = AUTO (by refresh rate) */
static int s_gfx_pads_low;         /* PAD DETAIL LOW */
static int s_gfx_simple;           /* LIGHTING SIMPLE */
static int s_gfx_speed;            /* SPEED FIXES: the four switches above (their env variables win) */
static int s_gfx_default;          /* "gfx_default 1": the Quest activity set LOWEST once (QuestDefaults.java); kept on save */
static int s_window_px;            /* GAME WINDOW: 0 full, 960 small (read by the Quest activity at the next start) */
static int s_game_res;             /* GAME RESOLUTION: 0 normal, 240 the PS1's own lines (the activity, next start) */
#if defined(__ANDROID__) || defined(FM_VR_QUEST_MENU)   /* FM_VR_QUEST_MENU: vr_preview's picture of the Quest's page */
#define FM_GFX_QUEST 1
#else
#define FM_GFX_QUEST 0
#endif
static void speed_apply(void) {
    s_opt_scrring = s_env_scrring >= 0 ? s_env_scrring : s_gfx_speed;
    s_opt_dynperiod = s_env_dynperiod >= 0 ? s_env_dynperiod : s_gfx_speed;
    s_opt_cull = s_env_cull >= 0 ? s_env_cull : s_gfx_speed;
    s_opt_onedraw = s_env_onedraw >= 0 ? s_env_onedraw : s_gfx_speed;
    fm_board_idle_skip(s_gfx_speed);   /* FM573_IDLE_SKIP wins there */
}
static int env_switch(const char *name) {
    const char *v = getenv(name);
    return v && *v ? atof(v) >= 1.0 : -1;
}
typedef struct { int scale, floor, pads_low, simple, speed, window_px, game_res, crt, glow; unsigned lights; } fm_gfx;
#define GFX_PRESETS 3
static const char *const k_preset_name[GFX_PRESETS + 1] = { "STANDARD", "LOW", "LOWEST", "CUSTOM" };
static const fm_gfx k_preset[GFX_PRESETS] = {
    { 100,  0, 0, 0, 0,   0,   0, 1, 1, XL_ALL },
    { 100, 60, 1, 0, 1, 960,   0, 0, 1, XL_ALL },
    {  80, 50, 1, 1, 1, 960, 240, 0, 0, 0 },
};
static float s_frustum[6][4];      /* this eye's planes, from s_vp: xyz = unit normal into view, w */
static void frustum_from_vp(const float *m) {
    for (int p = 0; p < 6; p++) {
        const int row = p / 2;
        const float s = (p & 1) ? -1.0f : 1.0f;
        float *f = s_frustum[p];
        for (int k = 0; k < 4; k++) f[k] = m[k * 4 + 3] + s * m[k * 4 + row];
        const float l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        for (int k = 0; k < 4; k++) f[k] = l > 1e-9f ? f[k] / l : 0.0f;
    }
}
static int sphere_in_view(const float c[3], float r) {
    for (int p = 0; p < 6; p++)
        if (s_frustum[p][0] * c[0] + s_frustum[p][1] * c[1] + s_frustum[p][2] * c[2] + s_frustum[p][3] < -r) return 0;
    return 1;
}

/* ------------------------------------------------------------- play log */
/* One file per session, logs/play_YYYYMMDD_HHMMSS.txt (FM573_LOG_DIR sets
 * the folder, relative to where the game runs: the repo; FM573_LOG=0 turns it
 * off). Every line starts with the seconds since the start and the game's
 * frame count. Written from the render thread, flushed line by line so a
 * crash loses nothing. What goes in it: the settings at the start and on
 * every change; twice a second the headset's frame rate, late frames, scene
 * CPU and GPU time, the game's speed (emulated 60ths per second: 60 = full
 * speed), the longest wait between two of the game's input reads (emu_gap),
 * triangles, lamps and the hand in use; each late frame and each emulation stall; each punch (hand,
 * pad, speed, lit or not, how long it had been lit) and whether the game
 * took it; lit pads nobody touched; markers dropped with the left menu
 * button; recentres, focus and tracking changes. */
static FILE *s_log;
static uint64_t s_log_t0;
static volatile uint32_t s_game_frames;    /* the game's own clock in 60ths of a second (emulated time; fm_vr_poll) */
static volatile float s_emu_worst_ms;      /* slowest emulation frame since the render thread last looked */
static volatile uint32_t s_emu_stalls;     /* emulation frames over 50 ms */
static const char *const k_pad_name[6] = { "LT", "LM", "LB", "RT", "RM", "RB" };   /* left/right column, top/middle/bottom */

static double log_now(void) {
    return s_log_t0 ? (double)(SDL_GetPerformanceCounter() - s_log_t0) / (double)SDL_GetPerformanceFrequency() : 0.0;
}
static void log_line(const char *fmt, ...) {
    if (!s_log) return;
    /* One write per line: the XR thread and the emulation thread both log. */
    char line[768];
    int k = snprintf(line, sizeof line, "%9.3f f%-7u ", log_now(), (unsigned)s_game_frames);
    va_list ap;
    va_start(ap, fmt);
    if (k > 0 && k < (int)sizeof line) vsnprintf(line + k, sizeof line - (size_t)k, fmt, ap);
    va_end(ap);
    fprintf(s_log, "%s\n", line);
    fflush(s_log);
}
static int s_pad_snap;            /* FM573_VR_PAD_SNAP: touch = punch, no hinge physics */
static float s_flex = 1.0f;       /* FM573_VR_PAD_FLEX: how loosely the drawn pads follow the board (pads_seen_update) */
static int s_gloves_red;          /* FM573_VR_GLOVES=red */
static int s_headset_floor;       /* FM573_VR_HEADSET_FLOOR: use the runtime's floor level */
static float s_glove_fwd, s_glove_up;   /* glove fit: slid forward along the fist / raised, metres */
static float s_haptic_gain = 1.0f;      /* FM573_VR_HAPTICS */
static int s_success_sound;             /* FM573_VR_SUCCESS_SOUND=1: the bright sound on a hit the game takes */
static float s_sfx_vol = 1.0f;          /* cabinet sounds' volume 0..2 (FM573_VR_SFX; pause menu) */
static float s_pad_speed;               /* pad motor speed, game units/s; 0 = the board's own (FM573_PAD_SPEED) */
static volatile int s_pad_speed_apply;  /* hand s_pad_speed to the board on the emulation thread */
static int s_auto_lo = 60, s_auto_hi = 140;   /* autoplay's delay after a pad lights, ms (FM573_AUTOPLAY_MS) */
static int s_skip_saved = -1;           /* Start skips the warning screens: saved choice, -1 none */
static int s_free_saved = -1;           /* free play (fm_board.c, on by default): saved choice, -1 none */
static int s_vsync_saved = -1;          /* desktop mirror vsync: saved choice, -1 none (runtime default) */

/* A vibration on one controller, scaled by FM573_VR_HAPTICS. */
static void buzz(uint32_t hand, float amp, uint32_t ms) {
    amp *= s_haptic_gain;
    if (amp > 1.0f) amp = 1.0f;
    if (amp > 0.01f) (void)psx_mod_openxr_haptic(hand, amp, ms);
}

/* What the player sets in the headset, kept between runs. */
static void settings_path(char *path, size_t n) {
    const char *dir = dir_user();
    snprintf(path, n, "%s/vr_settings.txt", dir);
}

#define XL_N 5   /* in the XL_ bits' order */
static const char *const k_xl_key[XL_N] = { "xlight_marquee", "xlight_topper", "xlight_buttons", "xlight_hand", "xlight_tv" };
static const char *const k_xl_word[XL_N] = { "marquee", "topper", "buttons", "hand panel", "tv" };

static void settings_load(void) {
    char path[1024], key[32];
    float v;
    settings_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fscanf(f, "%31s %f", key, &v) == 2) {
        if (!(v == v)) continue;
        if (!strcmp(key, "floor") && v > -1.5f && v < 1.5f) s_floor_adjust = v;
        if (!strcmp(key, "light") && v >= 0.0f && v <= LIGHT_MAX) s_light = v;
        if (!strcmp(key, "lamp") && v >= 0.0f && v <= LAMP_MAX) s_lamp = v;
        if (!strcmp(key, "blacklight") && v >= 0.0f) s_blacklight = v > BLACKLIGHT_MAX ? BLACKLIGHT_MAX : v;
        if (!strcmp(key, "hand") && v >= 0.0f && v < (float)HAND_MAX) s_hand = (int)v;
#if defined(__ANDROID__) || defined(__linux__)
        if (!strcmp(key, "hand") && v >= 0.0f && v < (float)HAND_MAX) s_hand_from_file = 1;
#endif
        if (!strcmp(key, "perf")) s_perf_on = v > 0.5f;
        if (!strcmp(key, "screen") && v >= 0.0f && v < (float)SCREEN_MODES) s_screen_mode = (int)v;
        if (!strcmp(key, "cabinet")) { s_cab_on = v > 0.5f; s_cab_saved = 1; }
        if (!strcmp(key, "pad_see") && v >= 0.0f && v <= 1.0f) s_pad_see = v;
        if (!strcmp(key, "plates_folded") && v >= 0.0f && v < 512.0f) s_plates_folded = (uint32_t)v;
        if (!strcmp(key, "plate_r") && v >= 0.5f && v <= 1.5f) s_plate_r = v;
        if (!strcmp(key, "refresh") && v >= 50.0f && v <= 200.0f) s_hz_want = v;
        if (!strcmp(key, "plate_angle") && v >= PLATE_A_MIN && v <= PLATE_A_MAX) s_plate_a0 = v / 57.29578f;
        if (!strcmp(key, "room")) s_room_style = v > 2.5f ? ROOM_VOID : v > 1.5f ? ROOM_PLAIN : v > 0.5f ? ROOM_DEN : ROOM_ARCADE;
        if (!strcmp(key, "topper") && v >= 0.0f && v <= 2.0f) s_topper_gain = v;
        if (!strcmp(key, "card")) s_card_on = v > 0.5f ? 1.0f : 0.0f;
        if (!strcmp(key, "marquee_light") && v >= 0.0f && v <= 4.0f) s_mq_gain = v;
        if (!strcmp(key, "dot") && v >= 0.0f && v <= 7.0f) s_dot_flags = (int)v;
        if (!strcmp(key, "cords")) s_cord_on = v > 0.5f ? 1.0f : 0.0f;
        if (!strcmp(key, "cord_len") && v >= 0.8f && v <= 3.0f) s_cord_len = v;
        if (!strcmp(key, "pad_flex") && v >= 0.0f && v <= 4.0f) s_flex = v;
        if (!strcmp(key, "pad_snap")) s_pad_snap = v > 0.5f;
        if (!strcmp(key, "pad_speed") && v >= 20.0f && v <= 2000.0f) { s_pad_speed = v; s_pad_speed_apply = 1; }
        if (!strcmp(key, "haptics") && v >= 0.0f && v <= 1.0f) s_haptic_gain = v;
        if (!strcmp(key, "sfx") && v >= 0.0f && v <= 2.0f) s_sfx_vol = v;
        if (!strcmp(key, "success_sound")) s_success_sound = v > 0.5f;
        if (!strcmp(key, "stand") && v >= 0.0f && v <= 1.5f) s_stand = v;
        if (!strcmp(key, "eye_height") && v >= 0.5f && v <= 2.5f) s_eye_height = v;
        if (!strcmp(key, "headset_floor")) s_headset_floor = v > 0.5f;
        if (!strcmp(key, "auto_lo") && v >= 0.0f && v <= 2000.0f) s_auto_lo = (int)v;
        if (!strcmp(key, "auto_hi") && v >= 0.0f && v <= 2000.0f) s_auto_hi = (int)v;
        if (!strcmp(key, "skip_warnings")) s_skip_saved = v > 0.5f;
        if (!strcmp(key, "free_play")) s_free_saved = v > 0.5f;
        if (!strcmp(key, "mirror_vsync")) s_vsync_saved = v > 0.5f;
        if (!strcmp(key, "render_scale") && v >= 50.0f && v <= 100.0f) s_gfx_scale = (int)(v + 0.5f);
        if (!strcmp(key, "scale_floor") && (v == 0.0f || (v >= 50.0f && v <= 100.0f))) s_gfx_floor = (int)v;
        if (!strcmp(key, "pad_detail")) s_gfx_pads_low = v > 0.5f;
        if (!strcmp(key, "lighting")) s_gfx_simple = v > 0.5f;
        if (!strcmp(key, "speed_fixes")) s_gfx_speed = v > 0.5f;
        if (!strcmp(key, "gfx_default")) s_gfx_default = v > 0.5f;
        for (int i = 0; i < XL_N; i++)   /* no line = on */
            if (!strcmp(key, k_xl_key[i])) s_xlights = v > 0.5f ? s_xlights | (1u << i) : s_xlights & ~(1u << i);
        /* The menu knows FULL (0) and SMALL (960); any other height the activity accepts (4:3, 480 to 1440, so a
         * multiple of 3) shows as FULL and is kept. */
        if (!strcmp(key, "window_px"))
            s_window_px = v >= 480.0f && v <= 1440.0f && v == (float)(int)v && (int)v % 3 == 0 ? (int)v : 0;
        if (!strcmp(key, "game_res")) s_game_res = v == 240.0f ? 240 : 0;
        if (!strcmp(key, "crt") && v >= 0.0f && v <= 2.0f) s_crt = (int)v;
        if (!strcmp(key, "glow") && v >= 0.0f && v <= 2.0f) s_glow = (int)v;
        if (!strcmp(key, "pop_good") && v >= 0.0f && v <= 2.0f) s_pop_good = (int)v;
        if (!strcmp(key, "pop_combo") && v >= 0.0f && v <= 2.0f) s_pop_combo = (int)v;
        if (!strcmp(key, "pop_depth") && v >= 0.0f && v < (float)POP_DEPTH_LEVELS) s_pop_depth = (int)v;
        if (!strcmp(key, "glove_pitch") && fabsf(v) <= FIT_PITCH_MAX) s_glove_pitch = v * 0.0174533f;
        if (!strcmp(key, "glove_fwd") && fabsf(v) <= FIT_MOVE_MAX) s_glove_fwd = v;
        if (!strcmp(key, "glove_up") && fabsf(v) <= FIT_MOVE_MAX) s_glove_up = v;
    }
    fclose(f);
}

static int gfx_preset(void) {   /* which preset the values match; GFX_PRESETS = none (CUSTOM) */
    for (int i = 0; i < GFX_PRESETS; i++) {
        const fm_gfx *p = &k_preset[i];
        if (s_gfx_scale == p->scale && s_gfx_floor == p->floor && s_gfx_pads_low == p->pads_low && s_gfx_simple == p->simple &&
            s_gfx_speed == p->speed && s_crt == p->crt && s_glow == p->glow && s_xlights == p->lights &&
            (!FM_GFX_QUEST || ((s_window_px == 960) == (p->window_px > 0) && s_game_res == p->game_res)))
            return i;
    }
    return GFX_PRESETS;
}
static const char *gfx_text(void) {
    static char t[384];
    char fl[8];
    if (s_gfx_floor) snprintf(fl, sizeof fl, "%d%%", s_gfx_floor); else snprintf(fl, sizeof fl, "auto");
    snprintf(t, sizeof t, "graphics %s: render scale %d%%, lowest scale %s, pad detail %s, lighting %s, speed fixes %s, game window %s, game resolution %s",
             k_preset_name[gfx_preset()], s_gfx_scale, fl, s_gfx_pads_low ? "low" : "full", s_gfx_simple ? "simple" : "full",
             s_gfx_speed ? "on" : "off", s_window_px == 960 ? "small" : s_window_px ? "hand-set" : "full", s_game_res ? "low" : "normal");
    size_t k = strlen(t);
    k += (size_t)snprintf(t + k, sizeof t - k, ", extra lights %s", s_xlights == XL_ALL ? "on" : s_xlights ? "on except" : "off");
    for (int i = 0, first = 1; s_xlights && i < XL_N; i++)
        if (!(s_xlights & (1u << i))) { k += (size_t)snprintf(t + k, sizeof t - k, "%s %s", first ? "" : ",", k_xl_word[i]); first = 0; }
    return t;
}

static void settings_save(void) {
    log_line("SETTINGS floor %+.3f m, room light %.2f, pad lamps %.2f, blacklight %.2f, hand %d, perf monitor %s, glove fit %.1f deg %.3f m %.3f m, screen %d, crt %d, glow %d, pop good %d combo %d depth %d, cabinet %s, pads see-through %.2f, %s",
             (double)s_floor_adjust, (double)s_light, (double)s_lamp, (double)s_blacklight, s_hand, s_perf_on ? "on" : "off",
             (double)(s_glove_pitch / 0.0174533f), (double)s_glove_fwd, (double)s_glove_up, s_screen_mode, s_crt, s_glow, s_pop_good, s_pop_combo, s_pop_depth, s_cab_on ? "on" : "off", (double)s_pad_see, gfx_text());
    char path[1024];
    settings_path(path, sizeof path);
    FILE *f = fopen(path, "w");
    if (!f) return;
#if defined(__ANDROID__) || defined(__linux__)
    const int hand_now = s_hand;
    s_hand = hand_saved_index(s_hand);   /* the file keeps the full list's numbering */
#endif
    fprintf(f, "floor %.4f\nlight %.4f\nlamp %.4f\nblacklight %.4f\nhand %d\nperf %d\nglove_pitch %.2f\nglove_fwd %.4f\nglove_up %.4f\nscreen %d\ncrt %d\nglow %d\npop_good %d\npop_combo %d\npop_depth %d\ncabinet %d\npad_see %.3f\nplates_folded %u\nplate_r %.3f\n",
            (double)s_floor_adjust, (double)s_light, (double)s_lamp, (double)s_blacklight, s_hand, s_perf_on,
            (double)(s_glove_pitch / 0.0174533f), (double)s_glove_fwd, (double)s_glove_up, s_screen_mode, s_crt, s_glow, s_pop_good, s_pop_combo, s_pop_depth, s_cab_on, (double)s_pad_see,
            (unsigned)s_plates_folded, (double)s_plate_r);
#if defined(__ANDROID__) || defined(__linux__)
    s_hand = hand_now;
#endif
    fprintf(f, "room %d\ntopper %.2f\ncard %d\nmarquee_light %.2f\ndot %d\ncords %d\ncord_len %.2f\npad_flex %.2f\npad_snap %d\n"
               "haptics %.2f\nsfx %.2f\nsuccess_sound %d\nstand %.3f\neye_height %.3f\nheadset_floor %d\nauto_lo %d\nauto_hi %d\n",
            s_room_style, (double)s_topper_gain, s_card_on > 0.5f, (double)s_mq_gain, s_dot_flags, s_cord_on > 0.5f, (double)s_cord_len,
            (double)s_flex, s_pad_snap, (double)s_haptic_gain, (double)s_sfx_vol, s_success_sound, (double)s_stand, (double)s_eye_height,
            s_headset_floor, s_auto_lo, s_auto_hi);
    fprintf(f, "plate_angle %.1f\n", (double)(s_plate_a0 * 57.29578f));
    if (s_pad_speed > 0.0f) fprintf(f, "pad_speed %.1f\n", (double)s_pad_speed);
    if (s_skip_saved >= 0) fprintf(f, "skip_warnings %d\n", s_skip_saved);
    if (s_free_saved >= 0) fprintf(f, "free_play %d\n", s_free_saved);
    if (s_vsync_saved >= 0) fprintf(f, "mirror_vsync %d\n", s_vsync_saved);
    if (s_hz_want > 0.0f) fprintf(f, "refresh %.0f\n", (double)s_hz_want);
    if (s_gfx_default) fprintf(f, "gfx_default 1\n");
    if (s_gfx_scale != 100) fprintf(f, "render_scale %d\n", s_gfx_scale);
    if (s_gfx_floor) fprintf(f, "scale_floor %d\n", s_gfx_floor);
    if (s_gfx_pads_low) fprintf(f, "pad_detail 1\n");
    if (s_gfx_simple) fprintf(f, "lighting 1\n");
    if (s_gfx_speed) fprintf(f, "speed_fixes 1\n");
    if (s_window_px > 0) fprintf(f, "window_px %d\n", s_window_px);   /* the activity reads these two */
    if (s_game_res) fprintf(f, "game_res %d\n", s_game_res);
    for (int i = 0; i < XL_N; i++)
        if (!(s_xlights & (1u << i))) fprintf(f, "%s 0\n", k_xl_key[i]);
    fclose(f);
}

/* Start this session's play log (see "play log" above). */
static void log_open(void) {
    const char *off = getenv("FM573_LOG");
    if (off && *off == '0') return;
    const char *dir = getenv("FM573_LOG_DIR");
    if (!dir || !*dir) dir = "logs";
    FM_MKDIR(dir);
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    char path[1024], stamp[32];
    strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", lt);
    snprintf(path, sizeof path, "%s/play_%s.txt", dir, stamp);
    s_log = fopen(path, "w");
    if (!s_log) { printf("[fm_vr] play log: could not open %s\n", path); return; }
    s_log_t0 = SDL_GetPerformanceCounter();
    printf("[fm_vr] play log: %s\n", path);
    strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", lt);
    fprintf(s_log, "Fighting Mania VR play log, started %s\n", stamp);
    fprintf(s_log, "Columns: seconds since start, game frame, event. Pads: L/R column, T/M/B row.\n");
    fprintf(s_log, "Room %s; hand %d (%s); cords %s; topper %s; card %s; success sound %s; haptics %.2f\n",
            k_room_log[s_room_style], s_hand, s_hand_title[s_hand], s_cord_on > 0.0f ? "on" : "off",
            s_art_topper ? "on" : "off", s_art_card ? "on" : "off", s_success_sound ? "on" : "off", (double)s_haptic_gain);
    if (s_ab_period > 0.0f)
        fprintf(s_log, "A/B test: desktop mirror vsync fix and old behaviour alternate every %.0f s (FM573_VR_AB)\n", (double)s_ab_period);
    fprintf(s_log, "Picture: screen %d (0 monitor, 1 big, 2 close, 3 floating, 4 wall, 5 projector), CRT look %d, screen glow %d; pop-out GOOD %d COMBO %d (0 off, 1 copy, 2 move), depth layers %d (0 off); cabinet %s, pads see-through %.2f\n", s_screen_mode, s_crt, s_glow, s_pop_good, s_pop_combo, s_pop_depth, s_cab_on ? "on" : "off", (double)s_pad_see);
    fprintf(s_log, "Clock: SDL_GetTicks %u ms at 0.000 (to line up with the console's hitch lines)\n", (unsigned)SDL_GetTicks());
    fprintf(s_log, "Hands available:");
    for (int i = 0; i < s_hand_n; i++) fprintf(s_log, " %d=%s;", i, s_hand_title[i]);
    fprintf(s_log, "\n");
    log_line("SETTINGS floor %+.3f m, room light %.2f, pad lamps %.2f, blacklight %.2f, pad speed env %s",
             (double)s_floor_adjust, (double)s_light, (double)s_lamp, (double)s_blacklight,
             getenv("FM573_PAD_SPEED") ? getenv("FM573_PAD_SPEED") : "(default)");
    log_line("SETTINGS %s", gfx_text());
}

static void speed_log(void) {
    if (s_opt_scrring || s_opt_dynperiod || s_opt_cull || s_opt_onedraw)
        log_line("SPEED switches: screen-light ring %d, dynres period from refresh rate %d, view cull %d, one draw %d",
                 s_opt_scrring, s_opt_dynperiod, s_opt_cull, s_opt_onedraw);
}
static const fm_mesh *pad_shell(void) { return s_gfx_pads_low && s_pad_shell_low.count ? &s_pad_shell_low : &s_pad_shell; }
static const fm_mesh *pad_led(void) { return s_gfx_pads_low && s_pad_led_low.count ? &s_pad_led_low : &s_pad_led; }
static void pads_log(void) {
    if (!s_gfx_pads_low) return;
    if (!s_pad_shell_low.count) log_line("PAD DETAIL low: vr_pad_shell_low.fmm is missing, the full pad is drawn");
    if (!s_pad_led_low.count) log_line("PAD DETAIL low: vr_pad_led_low.fmm is missing, the full lamp board is drawn");
    log_line("PAD DETAIL low: pad %u triangles, lamp board %u", (unsigned)(pad_shell()->count / 3), (unsigned)(pad_led()->count / 3));
}

static float s_room_lo[3], s_room_hi[3];   /* the room's box, cabinet frame (for the bake) */
static void room_bounds_add(const fm_vbuf *b) {
    for (size_t i = 0; i < b->count; i++)
        for (int k = 0; k < 3; k++) {
            const float x = b->v[i * FM_VTX + k];
            if (x < s_room_lo[k]) s_room_lo[k] = x;
            if (x > s_room_hi[k]) s_room_hi[k] = x;
        }
}
/* Positions of the scene's fixed meshes, kept on the CPU for the pause menu's
 * placement (menu_clear_dist): 3 floats per vertex, triangle lists, each in
 * the frame its mesh is drawn in (cabinet frame; a plate's own frame). */
typedef struct { float *p; size_t n; } fm_coll;
static fm_coll s_coll_cab, s_coll_topper, s_coll_room, s_coll_walls, s_coll_plate[PLATES];
static void coll_clear(fm_coll *c) { free(c->p); c->p = NULL; c->n = 0; }
static void coll_add(fm_coll *c, const fm_vbuf *b) {
    if (!b->count) return;
    float *np = (float *)realloc(c->p, (c->n + b->count) * 3 * sizeof(float));
    if (!np) return;
    c->p = np;
    for (size_t i = 0; i < b->count; i++) memcpy(&c->p[(c->n + i) * 3], &b->v[i * FM_VTX], 3 * sizeof(float));
    c->n += b->count;
}
static void bake_build(void);
/* The room, built again when the pause menu changes it. */
static void room_build(void) {
    for (int k = 0; k < 3; k++) { s_room_lo[k] = 1e30f; s_room_hi[k] = -1e30f; }
    fm_mesh *const all[5] = { &s_room, &s_den, &s_den_glow, &s_den_screen, &s_den_posters };
    for (int i = 0; i < 5; i++) mesh_free(all[i]);
    fm_vbuf b;
    fm_vbuf_init(&b);
    if (s_room_style == ROOM_DEN) fm_model_room_den(&b);
    else if (s_room_style == ROOM_ARCADE) fm_model_room(&b);
    else if (s_room_style == ROOM_PLAIN) fm_model_room_plain(&b);   /* VOID: nothing */
    room_bounds_add(&b);
    coll_clear(&s_coll_room);
    coll_add(&s_coll_room, &b);
    if (b.count) mesh_upload(&s_room, b.v, b.count);
    fm_vbuf_free(&b);
    if (s_room_style == 1) {
        void (*const build[4])(fm_vbuf *) = { fm_model_den, fm_model_den_glow, fm_model_den_screen, fm_model_den_posters };
        fm_mesh *const dst[4] = { &s_den, &s_den_glow, &s_den_screen, &s_den_posters };
        for (int i = 0; i < 4; i++) {
            fm_vbuf_init(&b);
            build[i](&b);
            room_bounds_add(&b);
            coll_add(&s_coll_room, &b);
            if (b.count) mesh_upload(dst[i], b.v, b.count);
            fm_vbuf_free(&b);
        }
    }
    bake_build();
}

/* The artwork from the user's photos, loaded when first wanted (at start,
 * or when the pause menu turns the topper or the card on). */
static void art_ensure(void) {
    static int s_tried_topper, s_tried_card;
    if (s_marquee_loaded != s_marquee_gen) {   /* a new marquee image was chosen (or cleared) */
        s_marquee_loaded = s_marquee_gen;
        if (s_art_topper) { glDeleteTextures(1, &s_art_topper); s_art_topper = 0; }
        s_tried_topper = 0;
    }
    if (s_topper_gain > 0.0f && !s_art_topper && !s_tried_topper) {
        s_tried_topper = 1;
        s_art_topper = marquee_load();
        if (!s_art_topper) s_art_topper = tex_load("vr_art_topper.fmt", s_topper_col);
        if (s_art_topper && !s_topper.count) {
            fm_vbuf b;
            fm_vbuf_init(&b);
            fm_model_topper(&b);
            coll_clear(&s_coll_topper);
            coll_add(&s_coll_topper, &b);
            if (b.count) mesh_upload(&s_topper, b.v, b.count);
            fm_vbuf_free(&b);
        }
    }
    if (s_card_on > 0.0f && !s_art_card && !s_tried_card) {
        s_tried_card = 1;
        s_art_card = tex_load("vr_art_card.fmt", NULL);
    }
}

/* LIGHTING SIMPLE: the main and room programs again with FM_SIMPLE defined,
 * built when first chosen. */
static GLuint s_prog_full, s_prog_simple, s_rprog_full, s_rprog_simple;
static fm_locs s_loc_full, s_loc_room_full, s_loc_simple, s_loc_room_simple;
static GLuint lit_build(const char *defines, fm_locs *l) {
    const char *nl = strchr(k_fs, '\n');
    static char src[32768];
    const int n = nl ? snprintf(src, sizeof src, "#version 330 core\n%s%s", defines, nl + 1) : -1;
    if (n <= 0 || n >= (int)sizeof src) return 0;
    GLuint v = compile(GL_VERTEX_SHADER, k_vs), f = compile(GL_FRAGMENT_SHADER, src), p = 0;
    if (v && f) {
        p = p_glCreateProgram();
        p_glAttachShader(p, v); p_glAttachShader(p, f);
        p_glBindAttribLocation(p, 0, "a_pos");
        p_glBindAttribLocation(p, 1, "a_nrm");
        p_glBindAttribLocation(p, 2, "a_uv");
        p_glBindAttribLocation(p, 3, "a_col");
        p_glLinkProgram(p);
        GLint ok = 0;
        p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) p = 0;
    }
    if (v) p_glDeleteShader(v);
    if (f) p_glDeleteShader(f);
    if (!p) return 0;
#define FM_LOC_NEW(n) l->n = p_glGetUniformLocation(p, #n);
    FM_LOC_LIST(FM_LOC_NEW)
    p_glUseProgram(p);
    if (l->u_tex >= 0) p_glUniform1i(l->u_tex, 0);
    if (l->u_bk >= 0) p_glUniform1i(l->u_bk, 1);
    if (l->u_carpet >= 0) p_glUniform1i(l->u_carpet, 2);
    if (l->u_bake_k >= 0) p_glUniform1f(l->u_bake_k, 0.0f);
    return p;
}
/* Before the frame's first draw: the programs of the LIGHTING setting. */
static void lit_select(void) {
    static int s_now, s_tried;
    if (s_gfx_simple == s_now) return;
    if (s_gfx_simple && !s_tried) {
        s_tried = 1;
        s_prog_simple = lit_build("#define FM_SIMPLE 1\n", &s_loc_simple);
        if (s_rprog_full) s_rprog_simple = lit_build("#define FM_ROOM 1\n#define FM_SIMPLE 1\n", &s_loc_room_simple);
        log_line("LIGHTING simple shaders %s", s_prog_simple ? "built" : "failed to build: the full ones stay");
    }
    s_now = s_gfx_simple;
    const int use = s_gfx_simple && s_prog_simple;
    s_simple_live = use;
    s_prog = use ? s_prog_simple : s_prog_full;
    s_rprog = use ? s_rprog_simple : s_rprog_full;
    s_loc_main = use ? s_loc_simple : s_loc_full;
    s_loc_room = use ? s_loc_room_simple : s_loc_room_full;
#define FM_LOC_PICK(n) n = s_loc_main.n;
    FM_LOC_LIST(FM_LOC_PICK)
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
    p_glBindAttribLocation(s_prog, 3, "a_col");
    p_glLinkProgram(s_prog);
    p_glDeleteShader(vs); p_glDeleteShader(fs);
    GLint ok = 0;
    p_glGetProgramiv(s_prog, GL_LINK_STATUS, &ok);
    if (!ok) return 0;
    {   /* the tracked hand's shader; without it the hand falls back to the main one */
        GLuint hv = compile(GL_VERTEX_SHADER, k_hvs), hf = compile(GL_FRAGMENT_SHADER, k_hfs);
        if (hv && hf) {
            s_hprog = p_glCreateProgram();
            p_glAttachShader(s_hprog, hv); p_glAttachShader(s_hprog, hf);
            p_glBindAttribLocation(s_hprog, 0, "a_pos");
            p_glBindAttribLocation(s_hprog, 1, "a_nrm");
            p_glLinkProgram(s_hprog);
            p_glDeleteShader(hv); p_glDeleteShader(hf);
            GLint hok = 0;
            p_glGetProgramiv(s_hprog, GL_LINK_STATUS, &hok);
            if (!hok) s_hprog = 0;
            else {
                uh_mvp = p_glGetUniformLocation(s_hprog, "u_mvp"); uh_model = p_glGetUniformLocation(s_hprog, "u_model");
                uh_col = p_glGetUniformLocation(s_hprog, "u_col"); uh_eye = p_glGetUniformLocation(s_hprog, "u_eye");
                uh_lin = p_glGetUniformLocation(s_hprog, "u_lin");
            }
        }
        printf("[fm_vr] hand shader %s\n", s_hprog ? "ready" : "not available (using the main one)");
        const char *hl = getenv("FM573_VR_HAND_LIGHT");
        GLuint sv = compile(GL_VERTEX_SHADER, k_skvs), sf = 0;
        if (!(hl && *hl == '0')) { sf = compile(GL_FRAGMENT_SHADER, k_skfs); s_sk_lit = sf != 0; }
        if (!sf) sf = compile(GL_FRAGMENT_SHADER, k_hfs);
        if (sv && sf) {
            s_skprog = p_glCreateProgram();
            p_glAttachShader(s_skprog, sv); p_glAttachShader(s_skprog, sf);
            p_glBindAttribLocation(s_skprog, 0, "a_pos");
            p_glBindAttribLocation(s_skprog, 1, "a_nrm");
            p_glBindAttribLocation(s_skprog, 2, "a_bi");
            p_glBindAttribLocation(s_skprog, 3, "a_bw");
            p_glLinkProgram(s_skprog);
            p_glDeleteShader(sv); p_glDeleteShader(sf);
            GLint sok = 0;
            p_glGetProgramiv(s_skprog, GL_LINK_STATUS, &sok);
            if (!sok) s_skprog = 0;
            else {
                us_vp = p_glGetUniformLocation(s_skprog, "u_vp"); us_j = p_glGetUniformLocation(s_skprog, "u_j");
                us_col = p_glGetUniformLocation(s_skprog, "u_col"); us_eye = p_glGetUniformLocation(s_skprog, "u_eye");
                us_lin = p_glGetUniformLocation(s_skprog, "u_lin");
                us_fill = p_glGetUniformLocation(s_skprog, "u_fill");
                us_hn = p_glGetUniformLocation(s_skprog, "u_hn"); us_hl = p_glGetUniformLocation(s_skprog, "u_hl");
                us_hc = p_glGetUniformLocation(s_skprog, "u_hc");
                us_bake_m = p_glGetUniformLocation(s_skprog, "u_bake_m"); us_bake_r = p_glGetUniformLocation(s_skprog, "u_bake_r");
                us_bake_k = p_glGetUniformLocation(s_skprog, "u_bake_k"); us_bk = p_glGetUniformLocation(s_skprog, "u_bk");
                us_bake_c = p_glGetUniformLocation(s_skprog, "u_bake_c");
                p_glUseProgram(s_skprog);
                if (us_bk >= 0) p_glUniform1i(us_bk, 1);
                p_glUseProgram(s_prog);
            }
        }
        if (!s_skprog) s_sk_lit = 0;
        printf("[fm_vr] skinned hand shader %s%s\n", s_skprog ? "ready" : "not available", s_sk_lit ? " (lit by the room and the lamps)" : "");
    }
    u_mvp = p_glGetUniformLocation(s_prog, "u_mvp");
    u_model = p_glGetUniformLocation(s_prog, "u_model");
    u_color = p_glGetUniformLocation(s_prog, "u_color");
    u_mode = p_glGetUniformLocation(s_prog, "u_mode");
    u_linear = p_glGetUniformLocation(s_prog, "u_linear");
    u_tex = p_glGetUniformLocation(s_prog, "u_tex");
    u_nl = p_glGetUniformLocation(s_prog, "u_nl");
    u_lpos = p_glGetUniformLocation(s_prog, "u_lpos");
    u_lcol = p_glGetUniformLocation(s_prog, "u_lcol");
    u_ldir = p_glGetUniformLocation(s_prog, "u_ldir");
    u_eye = p_glGetUniformLocation(s_prog, "u_eye");
    u_front = p_glGetUniformLocation(s_prog, "u_front");
    u_glow = p_glGetUniformLocation(s_prog, "u_glow");
    u_spec = p_glGetUniformLocation(s_prog, "u_spec");
    u_time = p_glGetUniformLocation(s_prog, "u_time");
    u_mq = p_glGetUniformLocation(s_prog, "u_mq");
    u_bake_m = p_glGetUniformLocation(s_prog, "u_bake_m");
    u_bake_r = p_glGetUniformLocation(s_prog, "u_bake_r");
    u_bake_k = p_glGetUniformLocation(s_prog, "u_bake_k");
    u_bake_c = p_glGetUniformLocation(s_prog, "u_bake_c");
    u_bk = p_glGetUniformLocation(s_prog, "u_bk");
    u_fade = p_glGetUniformLocation(s_prog, "u_fade");
    /* The light volume's sampler on unit 1 (always: two sampler types on
     * unit 0 would make every draw fail). */
    p_glUseProgram(s_prog);
    p_glUniform1i(u_bk, 1);
    u_carpet = p_glGetUniformLocation(s_prog, "u_carpet");
    u_carpet_r = p_glGetUniformLocation(s_prog, "u_carpet_r");
    if (u_carpet >= 0) p_glUniform1i(u_carpet, 2);
    p_glUniform1f(u_bake_k, 0.0f);
    u_crt = p_glGetUniformLocation(s_prog, "u_crt");
    u_dots = p_glGetUniformLocation(s_prog, "u_dots");
#define FM_LOC_SAVE(n) s_loc_main.n = n;
    FM_LOC_LIST(FM_LOC_SAVE)
    {   /* the room's program: the same shaders with FM_ROOM defined */
        const char *nl = strchr(k_fs, '\n');
        static char rsrc[16384];
        const int n = nl ? snprintf(rsrc, sizeof rsrc, "#version 330 core\n#define FM_ROOM 1\n%s", nl + 1) : -1;
        { const char *rp = getenv("FM573_VR_ROOM_PROG"); if (rp && *rp) s_room_prog_want = *rp != '0'; }
        GLuint rv = 0, rf = 0;
        if (s_room_prog_want && n > 0 && n < (int)sizeof rsrc) { rv = compile(GL_VERTEX_SHADER, k_vs); rf = compile(GL_FRAGMENT_SHADER, rsrc); }
        if (rv && rf) {
            s_rprog = p_glCreateProgram();
            p_glAttachShader(s_rprog, rv); p_glAttachShader(s_rprog, rf);
            p_glBindAttribLocation(s_rprog, 0, "a_pos");
            p_glBindAttribLocation(s_rprog, 1, "a_nrm");
            p_glBindAttribLocation(s_rprog, 2, "a_uv");
            p_glBindAttribLocation(s_rprog, 3, "a_col");
            p_glLinkProgram(s_rprog);
            GLint rok = 0;
            p_glGetProgramiv(s_rprog, GL_LINK_STATUS, &rok);
            if (!rok) s_rprog = 0;
        }
        if (rv) p_glDeleteShader(rv);
        if (rf) p_glDeleteShader(rf);
        if (s_rprog) {
#define FM_LOC_ROOM(n) s_loc_room.n = p_glGetUniformLocation(s_rprog, #n);
            FM_LOC_LIST(FM_LOC_ROOM)
            p_glUseProgram(s_rprog);
            if (s_loc_room.u_tex >= 0) p_glUniform1i(s_loc_room.u_tex, 0);
            if (s_loc_room.u_bk >= 0) p_glUniform1i(s_loc_room.u_bk, 1);
            if (s_loc_room.u_carpet >= 0) p_glUniform1i(s_loc_room.u_carpet, 2);
            p_glUseProgram(s_prog);
        }
        printf("[fm_vr] room program %s\n", s_rprog ? "ready" : s_room_prog_want ? "not available (the main one draws the room)" : "off");
    }
    s_prog_full = s_prog; s_loc_full = s_loc_main; s_rprog_full = s_rprog; s_loc_room_full = s_loc_room;
    mesh_upload_from(&s_cube, k_cube, sizeof k_cube / (8 * sizeof(float)), 8, 0);
    mesh_upload_from(&s_card, k_cube, 6, 8, 0);   /* the cube's front face alone: a flat card */
    mesh_prism(&s_cyl, 24);
    mesh_sphere(&s_sphere);
    mesh_prism(&s_prism, 3);
    mesh_load(&s_pad_shell, NULL, "vr_pad_shell.fmm");
    mesh_load(&s_pad_led, NULL, "vr_pad_led.fmm");
    mesh_load(&s_pad_shell_low, NULL, "vr_pad_shell_low.fmm");   /* PAD DETAIL LOW (tools/make_vr_pads_low.py) */
    mesh_load(&s_pad_led_low, NULL, "vr_pad_led_low.fmm");
    /* Gloves: the mesh is the left hand; the right is its mirror image. */
    mesh_load(&s_glove[0], &s_glove[1], "vr_glove.fmm");
    fm_vbuf b;
    if (!s_glove[0].count) {
        fm_vbuf_init(&b);
        fm_model_glove(&b);
        if (b.count) {
            mesh_upload_from(&s_glove[0], b.v, b.count, FM_VTX, 0);
            mesh_upload_from(&s_glove[1], b.v, b.count, FM_VTX, 1);
            s_glove_plain = 1;
        }
        fm_vbuf_free(&b);
    }
    fm_vbuf_init(&b);
    fm_model_cabinet(&b);
    coll_add(&s_coll_cab, &b);
    if (b.count) mesh_upload(&s_cabinet, b.v, b.count);
    fm_vbuf_free(&b);
    for (int k = 0; k < PLATES; k++) {
        fm_vbuf_init(&b);
        fm_model_plate(&b, k);
        coll_add(&s_coll_plate[k], &b);
        if (b.count) mesh_upload(&s_plate_mesh[k], b.v, b.count);
        fm_vbuf_free(&b);
    }
    settings_load();   /* first: the env variables below override saved settings for one run */
    s_topper_gain = env_float("FM573_VR_TOPPER", s_topper_gain, 0.0f, 2.0f);
    { const char *m = getenv("FM573_VR_TOPPER_IMAGE"); if (m && *m) fm_vr_marquee_image(m); }
    s_card_on = env_float("FM573_VR_CARD", s_card_on, 0.0f, 1.0f);
    s_cord_on = env_float("FM573_VR_CORDS", s_cord_on, 0.0f, 1.0f);
    s_cord_len = env_float("FM573_VR_CORD_LEN", s_cord_len, 0.8f, 3.0f);
    art_ensure();
    { const char *r = getenv("FM573_VR_ROOM");
      if (r && *r) s_room_style = !SDL_strcasecmp(r, "plain") ? ROOM_PLAIN : !SDL_strcasecmp(r, "void") ? ROOM_VOID
                                : (*r == 'a' || *r == 'A' || *r == '0') ? ROOM_ARCADE : ROOM_DEN; }
    room_build();
    fm_vbuf_init(&b);
    fm_model_room_floor(&b);
    if (b.count) mesh_upload(&s_room_floor, b.v, b.count);
    fm_vbuf_free(&b);
    fm_vbuf_init(&b);
    fm_model_room_walls(&b);
    coll_add(&s_coll_walls, &b);
    if (b.count) mesh_upload(&s_room_walls, b.v, b.count);
    fm_vbuf_free(&b);
    s_eye_height = env_float("FM573_VR_HEIGHT", s_eye_height, 0.5f, 2.5f);
    { const char *h = getenv("FM573_VR_HEADSET_FLOOR"); if (h && *h) s_headset_floor = *h != '0'; }
    s_floor_adjust = env_float("FM573_VR_FLOOR", s_floor_adjust, -1.5f, 1.5f);
    s_env_scrring = env_switch("FM573_VR_SCRRING");
    s_env_dynperiod = env_switch("FM573_VR_DYNPERIOD");
    s_env_cull = env_switch("FM573_VR_CULL");
    s_env_onedraw = env_switch("FM573_VR_ONEDRAW");
    speed_apply();
    s_stand = env_float("FM573_VR_STAND", s_stand, 0.0f, 1.5f);
    s_light = env_float("FM573_VR_LIGHT", s_light, 0.0f, LIGHT_MAX);
    s_lamp = env_float("FM573_VR_LAMP", s_lamp, 0.0f, LAMP_MAX);
    { const char *h = getenv("FM573_VR_PAD_SNAP"); if (h && *h) s_pad_snap = *h != '0'; }
    s_flex = env_float("FM573_VR_PAD_FLEX", s_flex, 0.0f, 4.0f);
    s_dot_flags = (int)env_float("FM573_VR_DOT", (float)s_dot_flags, 0.0f, 7.0f);
    s_mq_gain = env_float("FM573_VR_MARQUEE_LIGHT", s_mq_gain, 0.0f, 4.0f);
    s_blacklight = env_float("FM573_VR_BLACKLIGHT", s_blacklight, 0.0f, BLACKLIGHT_MAX);
    {
        static const uint8_t blank[SYS573_DOT_ROWS * SYS573_DOT_COLS * 4];
        glGenTextures(1, &s_dot_tex);
        glBindTexture(GL_TEXTURE_2D, s_dot_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* CLAMP_TO_EDGE */);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SYS573_DOT_COLS, SYS573_DOT_ROWS, 0, GL_RGBA, GL_UNSIGNED_BYTE, blank);
    }
    { const char *h = getenv("FM573_VR_GLOVES"); s_gloves_red = h && (*h == 'r' || *h == 'R'); }
    hands_load();
    /* Hand tracking: one more option, the player's own hands drawn from
     * their tracked joints (put the controllers down). */
    memset(&s_hj, 0, sizeof s_hj); s_hj.struct_size = sizeof s_hj;
    if (psx_mod_openxr_hand_joints(&s_hj) && s_hj.supported && s_hand_n < HAND_MAX) {
        s_hand_real = s_hand_n++;
        snprintf(s_hand_title[s_hand_real], sizeof s_hand_title[0], "Your hands (hand tracking)");
        s_hand_front[s_hand_real] = 0.065f;
        printf("[fm_vr] hand %d: %s\n", s_hand_real, s_hand_title[s_hand_real]);
    }
#if defined(__ANDROID__) || defined(__linux__)
    if (s_hand_from_file && s_hand_skip >= 0) {   /* a saved number is in the full list's numbering */
        if (s_hand == s_hand_skip) { s_hand = 1; log_line("saved hand %d is not on this build; using hand 1", s_hand_skip); printf("[fm_vr] saved hand %d is not on this build; using hand 1\n", s_hand_skip); }
        else if (s_hand > s_hand_skip) s_hand--;
    }
#endif
    if (s_hand >= s_hand_n) s_hand = 0;
    if (s_gloves_red) s_hand = 1;
    s_hand = (int)env_float("FM573_VR_HAND", (float)s_hand, 0.0f, (float)(s_hand_n - 1));
    { const char *h = getenv("FM573_VR_REAL_HANDS"); if (h && *h == '1' && s_hand_real >= 0) s_hand = s_hand_real; }
    { const char *h = getenv("FM573_VR_HAND_LEAD"); if (h && *h) s_hand_lead = (float)atof(h); }
    { const char *h = getenv("FM573_VR_HAND_COAST"); if (h && *h) s_hand_coast = (float)atof(h); }
    { const char *h = getenv("FM573_VR_PERF"); if (h && *h) s_perf_on = *h != '0'; }
    { const char *h = getenv("FM573_VR_BENCH"); s_bench_on = h && *h && *h != '0'; }
    s_screen_mode = (int)env_float("FM573_VR_SCREEN", (float)s_screen_mode, 0.0f, (float)(SCREEN_MODES - 1));
    if (!s_cab_saved) s_cab_on = s_screen_mode < SCREEN_BARE;   /* settings from before the CABINET button */
    { const char *ev = getenv("FM573_VR_SCREEN"); if (ev && *ev && !getenv("FM573_VR_CABINET")) s_cab_on = s_screen_mode < SCREEN_BARE; }
    s_cab_on = env_float("FM573_VR_CABINET", (float)s_cab_on, 0.0f, 1.0f) > 0.5f;
    s_pad_see = env_float("FM573_VR_PAD_SEE", s_pad_see, 0.0f, 1.0f);
    s_plate_r = env_float("FM573_VR_PLATE_R", s_plate_r, 0.5f, 1.5f);
    s_plate_a0 = env_float("FM573_VR_PLATE_ANGLE", s_plate_a0 * 57.29578f, PLATE_A_MIN, PLATE_A_MAX) / 57.29578f;
    s_crt = (int)env_float("FM573_VR_CRT", (float)s_crt, 0.0f, 2.0f);
    s_glow = (int)env_float("FM573_VR_GLOW", (float)s_glow, 0.0f, 2.0f);
    s_pop_good = (int)env_float("FM573_VR_POP_GOOD", (float)s_pop_good, 0.0f, 2.0f);
    s_pop_combo = (int)env_float("FM573_VR_POP_COMBO", (float)s_pop_combo, 0.0f, 2.0f);
    s_pop_depth = (int)env_float("FM573_VR_POP_DEPTH", (float)s_pop_depth, 0.0f, (float)(POP_DEPTH_LEVELS - 1));
    s_ab_period = env_float("FM573_VR_AB", 0.0f, 0.0f, 3600.0f);
    if (s_ab_period > 0.0f && s_ab_period < 5.0f) s_ab_period = 5.0f;
    log_open();
    speed_log();
    pads_log();
    s_glove_pitch = env_float("FM573_VR_GLOVE_PITCH", s_glove_pitch / 0.0174533f, -FIT_PITCH_MAX, FIT_PITCH_MAX) * 0.0174533f;
    s_haptic_gain = env_float("FM573_VR_HAPTICS", s_haptic_gain, 0.0f, 1.0f);
    { const char *h = getenv("FM573_VR_SUCCESS_SOUND"); if (h && *h) s_success_sound = *h != '0'; }
    s_sfx_vol = env_float("FM573_VR_SFX", s_sfx_vol, 0.0f, 2.0f);
    fm_sfx_init(s_sfx_vol);
    { const char *e = getenv("FM573_AUTOPLAY_MS"); int a, b2;
      if (e && sscanf(e, "%d,%d", &a, &b2) == 2 && a >= 0 && b2 >= a && b2 <= 2000) { s_auto_lo = a; s_auto_hi = b2; } }
    if (getenv("FM573_PAD_SPEED") && *getenv("FM573_PAD_SPEED")) s_pad_speed_apply = 0;   /* the board took the env value */
    if (s_skip_saved >= 0 && !getenv("FM573_SKIP_WARNINGS")) fm_board_skip_warnings(s_skip_saved);
    if (s_free_saved >= 0 && !getenv("FM573_FREE_PLAY")) fm_board_free_play(s_free_saved);
    if (s_vsync_saved >= 0 && !getenv("PSX_OPENXR_MIRROR_VSYNC") && s_ab_period <= 0.0f) psx_mod_openxr_mirror_vsync(s_vsync_saved);
    return s_cube.count > 0 && s_cabinet.count > 0;
}

/* ------------------------------------------------------------- the world */
static mat4 m_rot_x(float a) {
    mat4 r = m_identity();
    r.m[5] = cosf(a); r.m[6] = sinf(a); r.m[9] = -sinf(a); r.m[10] = cosf(a);
    return r;
}
static mat4 m_rot_y(float a) {
    mat4 r = m_identity();
    r.m[0] = cosf(a); r.m[2] = -sinf(a); r.m[8] = sinf(a); r.m[10] = cosf(a);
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
/* A point in XR space seen from a rigid frame (rotation + translation). */
static void m_point_into(const mat4 *m, const float p[3], float out[3]) {
    float d[3] = { p[0] - m->m[12], p[1] - m->m[13], p[2] - m->m[14] };
    for (int i = 0; i < 3; i++) out[i] = m->m[i * 4] * d[0] + m->m[i * 4 + 1] * d[1] + m->m[i * 4 + 2] * d[2];
}

/* Cabinet frame in raw XR LOCAL space: the recentre point turned to the
 * head's yaw at recentre and dropped to the floor is where the player stands;
 * the cabinet's front is s_stand ahead of it. The floor is s_eye_height below
 * the head at recentre (or, with FM573_VR_HEADSET_FLOOR=1, the runtime's own
 * floor level), moved by s_floor_adjust: what the player set with the grips. */
/* Each plate on an arc of radius s_plate_r round where the player stands
 * (s_stand in front of the roll), the first s_plate_a0 from straight ahead,
 * the next ones a plate's width (and a little) further round, each turned
 * to face the player; heights are kept. */
static void plates_layout(void) {
    const float pz = s_stand - ROLL_DEPTH;                 /* the player, in the cabinet frame */
    const float step = (SLIDER_PLATE_W + 0.018f) / s_plate_r;
    for (int k = 0; k < PLATES; k++) {
        const float sx = plate_side(k), xc = sx * (CAB_W * 0.5f + ((float)plate_slot(k) + 0.5f) * SLIDER_PLATE_W);
        const float th = sx * (s_plate_a0 + (float)plate_slot(k) * step);
        mat4 m = m_translate(s_plate_r * sinf(th), 0, pz - s_plate_r * cosf(th));
        m = m_mul(m, m_rot_y(-th));
        m = m_mul(m, m_translate(-xc, 0, SLIDER_DEPTH));
        s_plate[k] = m_mul(s_cab, m);
    }
}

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
    float floor_y = py - s_eye_height;
    int real_floor = e->floor_valid && s_headset_floor;
    if (real_floor) floor_y = e->floor_y_m;
    static int s_floor_said = -1;
    if (s_floor_said != (int)e->floor_valid) {   /* once, for the log: what the headset says its floor is */
        s_floor_said = (int)e->floor_valid;
        if (e->floor_valid)
            fprintf(stderr, "[fm_vr] floor: the headset puts its floor %.2f m below the head at recentre; using %.2f m%s\n",
                    (double)(py - e->floor_y_m), (double)(py - floor_y), real_floor ? " (the headset's)" : " (eye height)");
        else
            fprintf(stderr, "[fm_vr] floor: no floor level from the headset; using %.2f m below the head at recentre\n",
                    (double)(py - floor_y));
    }
    return m_mul(m_mul(m_translate(px, floor_y + s_floor_adjust, pz), m_quat(q)), m_translate(0, 0, -s_stand));
}



/* Which lamps can light a sphere (XR space): a one-sided lamp is cut off
 * in the shader past 1.75 x its reach; an all-round one fades as
 * 1 / (1 + (d / reach)^2), under 2% past 7 x its reach. Bit i = lamp i. */
static int s_nlights;           /* (defined with the lamps below) */
static float s_lpos[MAX_LIGHTS * 4], s_lcol[MAX_LIGHTS * 3], s_ldir[MAX_LIGHTS * 4];
static uint64_t s_lamps_sent;   /* the set the shader has now */
static int s_lamp_cull = -1;    /* FM573_VR_LAMP_CULL=0 turns it off (A/B) */
/* Fewer, cheaper lamps (the Quest's default; FM573_VR_LAMPS_LITE=0/1): the
 * picture's four zone lamps become one, the marquee's four one, a lit pad's
 * two one; and an all-round lamp's light fades to nothing between 3 and 4.5
 * times its reach (it was under 10% there), so it is left out beyond that. */
static int s_lamps_lite = -1;
static float s_cull_all = 7.0f;  /* an all-round lamp is left out past this many times its reach */
static int lamps_lite(void) {
    if (s_lamps_lite < 0) {
        const char *v = getenv("FM573_VR_LAMPS_LITE");
#if defined(__ANDROID__)
        s_lamps_lite = !(v && *v == '0');
#else
        s_lamps_lite = v && *v == '1';
#endif
        s_cull_all = s_lamps_lite ? 4.5f : 7.0f;
    }
    return s_lamps_lite;
}
static double s_perf_lamp_tris; /* sum of lamps x triangles, for "lamps per triangle" */
static uint64_t lamps_for_sphere(const float c[3], float r) {
    uint64_t mask = 0;
    for (int i = 0; i < s_nlights; i++) {
        const float *p = &s_lpos[i * 4];
        const float reach = p[3] * (s_ldir[i * 4 + 3] > 0.0f ? 1.75f : s_cull_all) + r;
        const float dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2];
        if (dx * dx + dy * dy + dz * dz <= reach * reach) mask |= 1ull << i;
    }
    return mask;
}
static void lamps_send(uint64_t mask) {
    if (mask == s_lamps_sent) return;
    float pos[MAX_LIGHTS * 4], col[MAX_LIGHTS * 3], dir[MAX_LIGHTS * 4];
    int n = 0;
    for (int i = 0; i < s_nlights; i++)
        if (mask & (1ull << i)) {
            memcpy(&pos[n * 4], &s_lpos[i * 4], 4 * sizeof(float));
            memcpy(&col[n * 3], &s_lcol[i * 3], 3 * sizeof(float));
            memcpy(&dir[n * 4], &s_ldir[i * 4], 4 * sizeof(float));
            n++;
        }
    p_glUniform1i(u_nl, n);
    if (n) {
        p_glUniform4fv(u_lpos, n, pos);
        p_glUniform3fv(u_lcol, n, col);
        p_glUniform4fv(u_ldir, n, dir);
    }
    s_lamps_sent = mask;
}
static int popcount64(uint64_t x) { int n = 0; while (x) { x &= x - 1; n++; } return n; }
/* LIGHTING SIMPLE: of the lamps that reach a sphere, the 4 giving it the most
 * light half way from its centre to its near side. */
#define SIMPLE_LAMPS 4
#define BIG_SURFACE 0.6f   /* metres, a sphere's radius: above this it keeps the room's lamp */
static int s_room_lamp = -1;   /* PLAIN and VOID: the one room lamp's index, else -1 */
static uint64_t lamps_cap(uint64_t mask, const float c[3], float r) {
    if (!s_simple_live || popcount64(mask) <= SIMPLE_LAMPS) return mask;
    /* A floor or ceiling is wider than any small lamp near its middle: without
     * this the room lamp loses its place to them and the surface goes black. */
    const uint64_t room = r > BIG_SURFACE && s_room_lamp >= 0 ? mask & (1ull << s_room_lamp) : 0;
    float score[MAX_LIGHTS];
    for (int i = 0; i < s_nlights; i++) {
        score[i] = -1.0f;
        if (!(mask & (1ull << i))) continue;
        const float *p = &s_lpos[i * 4], *q = &s_ldir[i * 4], *k = &s_lcol[i * 3];
        const float dx = c[0] - p[0], dy = c[1] - p[1], dz = c[2] - p[2];
        if (q[3] > 0.0f && dx * q[0] + dy * q[1] + dz * q[2] + r < -0.5f * q[3]) continue;   /* wholly behind a one-sided lamp */
        float d = sqrtf(dx * dx + dy * dy + dz * dz) - 0.5f * r;   /* at the nearest point, small pad lamps crowded out the rest */
        d = d > 0.0f ? d / p[3] : 0.0f;
        score[i] = (k[0] + k[1] + k[2]) / (1.0f + d * d);
    }
    uint64_t out = room;
    if (room) score[s_room_lamp] = -1.0f;
    for (int n = room ? 1 : 0; n < SIMPLE_LAMPS; n++) {
        int best = -1;
        for (int i = 0; i < s_nlights; i++)
            if (score[i] > 0.0f && (best < 0 || score[i] > score[best])) best = i;
        if (best < 0) break;
        out |= 1ull << best;
        score[best] = -1.0f;
    }
    return out;
}

static void draw_mesh_a(const fm_mesh *mesh, mat4 model, float r, float g, float b, float a, int mode) {
    if (!mesh->count) return;
    mat4 mvp = m_mul(s_vp, model);
    p_glBindVertexArray(mesh->vao);
    p_glUniformMatrix4fv(u_mvp, 1, GL_FALSE, mvp.m);
    p_glUniformMatrix4fv(u_model, 1, GL_FALSE, model.m);
    p_glUniform4f(u_color, r, g, b, a);
    p_glUniform1i(u_mode, mode);
    if (s_lamp_cull < 0) { const char *v = getenv("FM573_VR_LAMP_CULL"); s_lamp_cull = !(v && *v == '0'); }
    /* Modes 1, 2, 3, 7 and 11-14 are not lit by the lamps. */
    const int lit = !(mode == 1 || mode == 2 || mode == 3 || mode == 7 || (mode >= 11 && mode <= 14));
    if (!s_lamp_cull || !lit || mesh->nch <= 0) {
        if (lit && s_lamp_cull) lamps_send(s_nlights >= 64 ? ~0ull : ((1ull << s_nlights) - 1));
        glDrawArrays(GL_TRIANGLES, 0, mesh->count);
        if (s_perf_count) {
            s_perf_draws++;
            s_perf_tris += (uint32_t)mesh->count / 3u;
            if (lit) s_perf_lamp_tris += (double)s_nlights * (double)(mesh->count / 3);
        }
        return;
    }
    /* The model's largest scale, for the spheres' radii. */
    float sc = 0;
    for (int k = 0; k < 3; k++) {
        const float l = model.m[k * 4] * model.m[k * 4] + model.m[k * 4 + 1] * model.m[k * 4 + 1] + model.m[k * 4 + 2] * model.m[k * 4 + 2];
        if (l > sc) sc = l;
    }
    sc = sqrtf(sc);
    /* LIGHTING SIMPLE: always one pick for these, whatever their size (a
     * cylinder's facets are separate chunks, and 4 lamps each gave stripes). */
    if ((s_opt_onedraw || s_simple_live) && (mesh == &s_cube || mesh == &s_cyl || mesh == &s_prism)) {
        /* The unit box is 1 x 1 x 1 round the origin; the prisms 2 x 2 x 1 from z = 0. */
        const float *m = model.m;
        const float ext[3] = { mesh == &s_cube ? 1.0f : 2.0f, mesh == &s_cube ? 1.0f : 2.0f, 1.0f };
        float longest = 0, r2 = 0;
        for (int k = 0; k < 3; k++) {
            const float l = ext[k] * sqrtf(m[k * 4] * m[k * 4] + m[k * 4 + 1] * m[k * 4 + 1] + m[k * 4 + 2] * m[k * 4 + 2]);
            if (l > longest) longest = l;
            r2 += 0.25f * l * l;
        }
        if (s_simple_live || longest < ONEDRAW_MAX) {
            const float z = mesh == &s_cube ? 0.0f : 0.5f, rad = sqrtf(r2);
            const float w[3] = { m[8] * z + m[12], m[9] * z + m[13], m[10] * z + m[14] };
            if (s_opt_cull && !sphere_in_view(w, rad * 1.05f)) return;
            const uint64_t mask = lamps_cap(lamps_for_sphere(w, rad), w, rad);
            lamps_send(mask);
            glDrawArrays(GL_TRIANGLES, 0, mesh->count);
            if (s_perf_count) {
                s_perf_draws++;
                s_perf_tris += (uint32_t)mesh->count / 3u;
                s_perf_lamp_tris += (double)popcount64(mask) * (double)(mesh->count / 3);
            }
            return;
        }
    }
    if (s_simple_live && !mesh->tried_s) { mesh_whole_make((fm_mesh *)mesh); p_glBindVertexArray(mesh->vao); }
    const int whole = s_simple_live && mesh->vao_s;
    const fm_chunk *chunks = whole ? mesh->ch_s : mesh->ch;
    const int nch = whole ? mesh->nch_s : mesh->nch;
    if (whole) p_glBindVertexArray(mesh->vao_s);
    for (int i = 0; i < nch; i++) {
        const fm_chunk *c = &chunks[i];
        const float *m = model.m;
        const float w[3] = { m[0] * c->c[0] + m[4] * c->c[1] + m[8] * c->c[2] + m[12],
                             m[1] * c->c[0] + m[5] * c->c[1] + m[9] * c->c[2] + m[13],
                             m[2] * c->c[0] + m[6] * c->c[1] + m[10] * c->c[2] + m[14] };
        if (s_opt_cull && !sphere_in_view(w, c->r * sc * 1.05f)) continue;
        const uint64_t mask = lamps_cap(lamps_for_sphere(w, c->r * sc), w, c->r * sc);
        lamps_send(mask);
        glDrawArrays(GL_TRIANGLES, c->first, c->count);
        if (s_perf_count) {
            s_perf_draws++;
            s_perf_tris += (uint32_t)c->count / 3u;
            s_perf_lamp_tris += (double)popcount64(mask) * (double)(c->count / 3);
        }
    }
}

static void draw_mesh(const fm_mesh *mesh, mat4 model, float r, float g, float b, int mode) {
    draw_mesh_a(mesh, model, r, g, b, 1.0f, mode);
}

/* A box given by its centre and size, in the frame `f`. */
static void draw_box_in(mat4 f, float x, float y, float z, float sx, float sy, float sz,
                        float r, float g, float b, int mode) {
    draw_mesh(&s_cube, m_mul(f, m_mul(m_translate(x, y, z), m_scale(sx, sy, sz))), r, g, b, mode);
}

/* ----------------------------------------------------------------- lamps */
static float s_lpos[MAX_LIGHTS * 4], s_lcol[MAX_LIGHTS * 3], s_ldir[MAX_LIGHTS * 4];
static int s_nlights;

static void light_add(const mat4 *frame, float x, float y, float z, float reach, float r, float g, float b) {
    if (s_nlights >= MAX_LIGHTS) return;
    m_point(frame, x, y, z, &s_lpos[s_nlights * 4]);
    s_lpos[s_nlights * 4 + 3] = reach;
    s_lcol[s_nlights * 3] = r; s_lcol[s_nlights * 3 + 1] = g; s_lcol[s_nlights * 3 + 2] = b;
    memset(&s_ldir[s_nlights * 4], 0, 4 * sizeof(float));
    s_nlights++;
}

/* Make the lamp just added one-sided: it shines along the frame's +z only,
 * fading out over `soft` metres around its own level. */
static void light_one_sided(const mat4 *frame, float soft) {
    if (!s_nlights) return;
    float *d = &s_ldir[(s_nlights - 1) * 4];
    d[0] = frame->m[8]; d[1] = frame->m[9]; d[2] = frame->m[10]; d[3] = soft;
}

/* The room's lamps: an upright light bar on the wall and the soft pool it
 * throws. Cabinet frame. The two behind the player are whiter and reach
 * further: they are what shows the cabinet's front and the gloves. */
typedef struct { float x, y, z, reach, r, g, b; int on_side_wall; } room_lamp;
#define WALL_OFF 0.30f
static const room_lamp k_room_lamps[8] = {
    { -ROOM_HALF_W + WALL_OFF, 1.25f, -0.70f, 1.40f, 0.40f, 0.50f, 1.00f, 1 },
    {  ROOM_HALF_W - WALL_OFF, 1.25f, -0.70f, 1.40f, 0.40f, 0.50f, 1.00f, 1 },
    { -ROOM_HALF_W + WALL_OFF, 1.25f,  1.50f, 1.40f, 0.40f, 0.50f, 1.00f, 1 },
    {  ROOM_HALF_W - WALL_OFF, 1.25f,  1.50f, 1.40f, 0.40f, 0.50f, 1.00f, 1 },
    { -1.45f, 1.25f, -ROOM_BACK + WALL_OFF, 1.40f, 0.40f, 0.50f, 1.00f, 0 },
    {  1.45f, 1.25f, -ROOM_BACK + WALL_OFF, 1.40f, 0.40f, 0.50f, 1.00f, 0 },
    { -1.25f, 1.35f, ROOM_FRONT - WALL_OFF, 2.40f, 0.66f, 0.72f, 0.95f, 0 },
    {  1.25f, 1.35f, ROOM_FRONT - WALL_OFF, 2.40f, 0.66f, 0.72f, 0.95f, 0 },
};

/* The den's lamps: warm. The floor lamp in the back left corner, then the
 * recessed pot lights (k_den_pots), each shining down only (lights_update).
 * The TV's own light is added in lights_update. */
#define DEN_POT_COL 0.72f, 0.62f, 0.47f
#define DEN_POT_REACH 1.80f

/* Blacklight: violet tubes along the top of every wall. Their light is what
 * makes the carpet and wall paint glow (u_glow), on whatever the room-light
 * slider says; FM573_VR_BLACKLIGHT sets how strongly (0 off .. 2). */

/* Switch to the room's program for draw_room and back (the den with the
 * baked carpet, whose copy has no procedural carpet, and the plain room). Per-eye values are
 * sent to it again; the lamp cache is reset both ways. */
static void lamps_send(uint64_t mask);
static void carpet_bind(void);
static int lamps_lite(void);
static void bake_bind(void);
static int s_carpet_state;            /* (defined with carpet_bake) */
static int s_sweep_stage;             /* (defined with the profiler) */
/* for_room 0: the cabinet body (mode 0 only, 2026-11-24: at 90 Hz the
 * cabinet in the big shader cost 88 -> 79 fps); 1: the room (the den with
 * the baked carpet, or the plain room). */
static int room_prog_begin(int for_room) {
    s_room_prog_on = 0;
    if (!s_rprog || (for_room && s_room_style != ROOM_PLAIN && (s_room_style != ROOM_DEN || s_carpet_state != 1))) return 0;
#define FM_LOC_LOAD_ROOM(n) n = s_loc_room.n;
    FM_LOC_LIST(FM_LOC_LOAD_ROOM)
    p_glUseProgram(s_rprog);
    p_glUniform1i(u_linear, s_linear_now);
    p_glUniform3f(u_eye, s_eye_now[0], s_eye_now[1], s_eye_now[2]);
    p_glUniform4f(u_front, 0, 0, 0, 0);
    p_glUniform1f(u_glow, s_blacklight);
    p_glUniform1f(u_time, s_time);
    if (lamps_lite()) p_glUniform2f(u_fade, 9.0f, 20.25f); else p_glUniform2f(u_fade, 1e8f, 1e9f);
    bake_bind();
    if (s_sweep_stage == 16) p_glUniform1f(u_bake_k, 0.0f);
    carpet_bind();
    s_lamps_sent = 1ull << 62;   /* never a real mask (at most 40 lamps) */
    lamps_send(s_nlights >= 64 ? ~0ull : ((1ull << s_nlights) - 1));
    s_room_prog_on = 1;
    return 1;
}
static void room_prog_end(void) {
    if (!s_room_prog_on) return;
#define FM_LOC_LOAD_MAIN(n) n = s_loc_main.n;
    FM_LOC_LIST(FM_LOC_LOAD_MAIN)
    p_glUseProgram(s_prog);
    s_lamps_sent = 1ull << 62;
    s_room_prog_on = 0;
}

static void draw_room(void) {
    if (s_room_style == ROOM_VOID) return;
    if (s_room_style == ROOM_PLAIN) {
        p_glUniform2f(u_spec, 0.0f, 1.0f);   /* matte */
        draw_mesh(&s_room, s_cab, 1, 1, 1, 0);
        return;
    }
    if (s_room_style == 1) {   /* the den */
        /* Lamps you can see (the shade, the pot lights' lenses) go with the
         * room-light slider, down to dark. */
        float k = s_light > 1.3f ? 1.3f : s_light;
        p_glUniform2f(u_spec, 0.0f, 1.0f);
        draw_mesh(&s_room, s_cab, 1, 1, 1, 0);
        p_glUniform1f(u_glow, s_blacklight);           /* the arcade carpet, wall to wall, glowing under the blacklight */
        if (s_plain_floor) draw_mesh(&s_room_floor, s_cab, 0.030f, 0.027f, 0.060f, 0);
        else draw_mesh(&s_room_floor, s_cab, 1, 1, 1, 4);
        p_glUniform2f(u_spec, 0.06f, 12.0f);
        draw_mesh(&s_room_walls, s_cab, 1, 1, 1, 9);
        if (s_blacklight > 0.0f) {                     /* one blacklight tube along the top of the back wall */
            float t = 0.35f + 0.35f * (s_blacklight > 1.0f ? 1.0f : s_blacklight);
            draw_box_in(s_cab, 0, ROOM_H - 0.09f, -ROOM_BACK + 0.05f, 2.0f * ROOM_HALF_W - 1.2f, 0.030f, 0.030f,
                        0.40f * t, 0.12f * t, 1.0f * t, 2);
        }
        p_glUniform2f(u_spec, 0.12f, 20.0f);
        draw_mesh(&s_den, s_cab, 1, 1, 1, 0);
        p_glUniform2f(u_spec, 0.10f, 30.0f);
        p_glUniform1f(u_glow, s_blacklight);
        draw_mesh(&s_den_posters, s_cab, 1, 1, 1, 10);
        p_glUniform2f(u_spec, 0.12f, 20.0f);
        draw_mesh(&s_den_glow, s_cab, k, k, k, 2);
        p_glUniform1f(u_time, s_time);
        draw_mesh(&s_den_screen, s_cab, 0.85f, 0.85f, 0.85f, 7);
        return;
    }
    draw_mesh(&s_room, s_cab, 1, 1, 1, 0);
    p_glUniform1f(u_glow, s_blacklight);
    draw_mesh(&s_room_floor, s_cab, 1, 1, 1, 4);
    draw_mesh(&s_room_walls, s_cab, 1, 1, 1, 5);
    if (s_blacklight > 0.0f) {
        float k = 0.35f + 0.35f * (s_blacklight > 1.0f ? 1.0f : s_blacklight), y = ROOM_H - 0.06f;
        float w = 2.0f * ROOM_HALF_W - 0.6f, d = ROOM_BACK + ROOM_FRONT - 0.6f, zc = (ROOM_FRONT - ROOM_BACK) * 0.5f;
        draw_box_in(s_cab, 0, y, -ROOM_BACK + 0.05f, w, 0.035f, 0.035f, 0.40f * k, 0.12f * k, 1.0f * k, 2);
        draw_box_in(s_cab, 0, y, ROOM_FRONT - 0.05f, w, 0.035f, 0.035f, 0.40f * k, 0.12f * k, 1.0f * k, 2);
        draw_box_in(s_cab, -ROOM_HALF_W + 0.05f, y, zc, 0.035f, 0.035f, d, 0.40f * k, 0.12f * k, 1.0f * k, 2);
        draw_box_in(s_cab, ROOM_HALF_W - 0.05f, y, zc, 0.035f, 0.035f, d, 0.40f * k, 0.12f * k, 1.0f * k, 2);
    }
    for (int i = 0; i < 8; i++) {
        const room_lamp *l = &k_room_lamps[i];
        float k = 0.60f * (s_light > 1.0f ? 1.0f : s_light);   /* the bar itself: a soft glow, not a glare */
        float wx = l->on_side_wall ? (l->x < 0 ? -ROOM_HALF_W + 0.02f : ROOM_HALF_W - 0.02f) : l->x;
        float wz = l->on_side_wall ? l->z : (l->z < 0 ? -ROOM_BACK + 0.02f : ROOM_FRONT - 0.02f);
        draw_box_in(s_cab, wx, l->y, wz, l->on_side_wall ? 0.03f : 0.05f, 0.90f, l->on_side_wall ? 0.05f : 0.03f,
                    l->r * k, l->g * k, l->b * k, 2);
    }
}

/* How far out a pad is, 0 (folded against the side wall) to 1 (facing the
 * player), from the board's position value: 50 at rest, 150 fully out. */
static float pad_out(int pad) {
    if (!s_board) return 0;
    double t = (sys573_pad_position(s_board, pad) - 50.0) / 100.0;
    return t < 0 ? 0.0f : t > 1 ? 1.0f : (float)t;
}

/* Where a glove is holding each pad this frame, in game units (PUSH_NONE:
 * nothing in the way). The pad is drawn no further out than this, so it gives
 * under the glove at once, without waiting for the board to catch up. */
static float s_touch_limit[SYS573_PAD_COUNT] = { PUSH_NONE, PUSH_NONE, PUSH_NONE, PUSH_NONE, PUSH_NONE, PUSH_NONE };

/* What the eye sees of a pad's swing. The board moves a pad at a dead-steady
 * speed and stops it dead (MAME's model; in play the game cuts the motor at
 * 85% of the travel, well short of the end stop). A real pad has weight and
 * its arm some give: it eases into a swing, runs a little past where the
 * motor leaves it and settles back (video of a real cabinet, 2026-11-21).
 * So the drawn pad follows the board's position like a weight on a stiff
 * spring: FLEX_W rad/s, damping FLEX_Z, about 3 units of overshoot at 120
 * units/s. Only the picture: the game still reads the board's position.
 * While a glove holds the pad, or the board moves it faster than a motor can
 * (it has been knocked), the drawn pad is the board's, with no lag.
 * Game units (50 rest .. 150 out). Once per frame (eye 0, XR thread). */
#define FLEX_W     25.0f
#define FLEX_Z     0.25f
#define FLEX_FAST  260.0f   /* units/s: quicker than this is a knock, not the motor */
static float s_pad_seen[SYS573_PAD_COUNT], s_pad_seen_v[SYS573_PAD_COUNT], s_pad_board[SYS573_PAD_COUNT];
static int s_pad_seen_ok;

static void pads_seen_update(float dt) {
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        float m = 50.0f + 100.0f * pad_out(pad);
        float mv = s_pad_seen_ok && dt > 0 ? (m - s_pad_board[pad]) / dt : 0.0f;
        /* Knocked back onto the rest stop faster than the motor ever moves
         * it: the frame clacks (the board's own bounce comes back off it). */
        if (s_pad_seen_ok && m < 50.5f && s_pad_board[pad] >= 50.5f && mv < -FLEX_FAST) {
            float g = 0.15f - mv / 2500.0f;
            fm_sfx_play(FM_SFX_CLACK, g > 0.7f ? 0.7f : g, pad < 3 ? -0.5f : 0.5f);
        }
        s_pad_board[pad] = m;
        if (!s_pad_seen_ok || s_flex <= 0.0f || s_touch_limit[pad] < PUSH_NONE || fabsf(mv) > FLEX_FAST) {
            s_pad_seen[pad] = m;
            s_pad_seen_v[pad] = mv < -FLEX_FAST ? -FLEX_FAST : mv > FLEX_FAST ? FLEX_FAST : mv;
            continue;
        }
        float x = s_pad_seen[pad], v = s_pad_seen_v[pad], w = FLEX_W / sqrtf(s_flex), h = dt / 4.0f;
        for (int i = 0; i < 4; i++) {
            v += (-w * w * (x - m) - 2.0f * FLEX_Z * w * v) * h;
            x += v * h;
            if (x > 150.0f) { x = 150.0f; if (v > 0) v = -0.5f * v; }   /* the end stops */
            if (x < 50.0f) { x = 50.0f; if (v < 0) v = 0.0f; }
        }
        s_pad_seen[pad] = x; s_pad_seen_v[pad] = v;
    }
    s_pad_seen_ok = 1;
}

static float pad_shown(int pad) {
    float out = s_pad_seen_ok ? (s_pad_seen[pad] - 50.0f) / 100.0f : pad_out(pad);
    float held = (s_touch_limit[pad] - 50.0f) / 100.0f;
    if (held < out) out = held;
    return out < 0 ? 0.0f : out > 1 ? 1.0f : out;
}

/* Pad frame in XR space: x from the hinge-side edge along the pad, y across
 * it, z out of its face. Pads 0-2 are the left column top to bottom, 3-5 the
 * right. The hinge axes stand upright on the pad plane. */
static mat4 pad_frame(int pad, float out) {
    float side = pad < 3 ? 1.0f : -1.0f;              /* +1: swings toward +x */
    float a = out * PAD_SWING, sn = sinf(a), cs = cosf(a);
    mat4 m = m_identity();
    /* columns: pad x = radial, pad y = normal x radial, pad z = normal */
    m.m[0] = side * sn; m.m[1] = 0;    m.m[2] = -cs;
    m.m[4] = 0;         m.m[5] = side; m.m[6] = 0;
    m.m[8] = side * cs; m.m[9] = 0;    m.m[10] = sn;
    m.m[12] = -side * HINGE_X + m.m[0] * PAD_GAP;
    m.m[13] = k_row_h[pad % 3];
    m.m[14] = m.m[2] * PAD_GAP;
    return m_mul(s_deck, m);
}

/* The marquee's dot matrix lights what is in front of it: the rim and the
 * speaker panels beside it, the tops of the bars, the gloves when they are up
 * high, a little of the player's side of the room. The display is split into
 * MQ_ZONES zones across; each is a one-sided lamp in front of its part of the
 * window, coloured by its lit dots and as bright as the share of them lit, so
 * a word that scrolls across carries its light with it. Brightened only
 * slowly (MQ_TAU) and dimmed a little slower, as a big light source reads to
 * the eye, so flashing animations do not strobe the cabinet. Eye 0 only. */
#define MQ_ZONES 4
#define MQ_REACH 0.30f
#define MQ_GAIN  1.2f      /* a zone with every dot lit, red */
#define MQ_TAU   0.04f
static float s_mq_light[MQ_ZONES][3];
static float s_mq_dt;      /* time since the last update, set by scene_draw */

static int bits64(uint64_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }

static void marquee_lights_update(void) {
    float want[MQ_ZONES][3];
    memset(want, 0, sizeof want);
    if (s_board) {
        const sys573_outputs *o = sys573_get_outputs(s_board);
        for (int z = 0; z < MQ_ZONES; z++) {
            int w = SYS573_DOT_COLS / MQ_ZONES;
            uint64_t mask = (w >= 64 ? ~0ull : ((1ull << w) - 1)) << (SYS573_DOT_COLS - w * (z + 1));
            int nr = 0, ng = 0;
            for (int row = 0; row < SYS573_DOT_ROWS; row++) {
                nr += bits64(o->dot_red[row] & mask);
                ng += bits64(o->dot_green[row] & mask);
            }
            if (s_dot_flags & 4) { int t = nr; nr = ng; ng = t; }
            float fr = (float)nr / (float)(w * SYS573_DOT_ROWS), fg = (float)ng / (float)(w * SYS573_DOT_ROWS);
            int zz = (s_dot_flags & 1) ? MQ_ZONES - 1 - z : z;
            /* red LED light, green LED light; both lit add up to orange */
            float k = MQ_GAIN * s_mq_gain;
            want[zz][0] = k * (1.00f * fr + 0.15f * fg);
            want[zz][1] = k * (0.08f * fr + 0.85f * fg);
            want[zz][2] = k * (0.03f * fr + 0.12f * fg);
        }
    }
    static int s_first = 1;
    float dt = s_first ? 1e9f : s_mq_dt > 0.1f ? 0.1f : s_mq_dt;   /* the first time: straight to it */
    s_first = 0;
    for (int z = 0; z < MQ_ZONES; z++)
        for (int c = 0; c < 3; c++) {
            float tau = want[z][c] > s_mq_light[z][c] ? MQ_TAU : 2.0f * MQ_TAU;
            s_mq_light[z][c] += (want[z][c] - s_mq_light[z][c]) * (1.0f - expf(-dt / tau));
        }
}

static void marquee_lights(void) {
    mat4 mq;
    fm_model_marquee_frame(mq.m);
    mq = m_mul(s_cab, mq);
    if (lamps_lite()) {
        float c[3] = { 0, 0, 0 };
        for (int z = 0; z < MQ_ZONES; z++) for (int k = 0; k < 3; k++) c[k] += s_mq_light[z][k] / (float)MQ_ZONES;
        if (c[0] + c[1] + c[2] < 0.004f) return;
        light_add(&mq, 0, 0, MARQUEE_LED_Z + 0.025f, MQ_REACH * 1.5f, c[0] * 1.8f, c[1] * 1.8f, c[2] * 1.8f);
        light_one_sided(&mq, 0.020f);
        return;
    }
    for (int z = 0; z < MQ_ZONES; z++) {
        const float *c = s_mq_light[z];
        if (c[0] + c[1] + c[2] < 0.004f) continue;
        float x = MARQUEE_LED_W * (((float)z + 0.5f) / (float)MQ_ZONES - 0.5f);
        light_add(&mq, x, 0, MARQUEE_LED_Z + 0.025f, MQ_REACH, c[0], c[1], c[2]);
        light_one_sided(&mq, 0.020f);
    }
}

/* FM573_VR_SWEEP=1: after 20 s, the baked room light off / on every 15 s (an A/B
 * that looks the same in the headset), logged as "SWEEP stage 5 / 6".
 * FM573_VR_SWEEP=2 (Quest performance work): after 20 s, step through
 * cheaper versions of the scene every 15 s and log each change, so one run
 * shows where the GPU time goes. 0 full, 1 lamps capped at 4, 2 no lamps
 * (no per-pixel lighting loop), 3 70% of the eye image (fill-rate check),
 * 4 clear only (what the rest of the frame costs). */
static int s_bake_ab_off;   /* (with the baked room light below) */
static int s_sweep = -1, s_sweep_stage = 0;
/* Dynamic resolution (2026-11-24, session 2): the Quest profile showed the
 * scene just over budget in fights (61 fps; 70% eye image = 71 fps). When
 * frames are missed the eye image shrinks 5% a side, down to s_dyn_min; after
 * 3 s with none missed it grows back 2.5%. FM573_VR_DYNRES=0: off (always full
 * size); FM573_VR_DYNRES_MIN (default 0.70). Default on (Quest), off on the PC. */
#if defined(__ANDROID__)
static int s_dyn_on = 1;
#else
static int s_dyn_on = 0;
#endif
static float s_dyn = 1.0f, s_dyn_min = 0.70f, s_dyn_calm = 0.0f, s_dyn_logged = 1.0f;
static uint32_t s_dyn_down_n, s_dyn_up_n;
static void dynres_update(float ivl_s) {
    static float s_period = 0.0f, s_since_down = 1e9f, s_since_up = 1e9f, s_calm_need = 3.0f;
    static int s_env_done;
    if (!s_env_done) {
        s_env_done = 1;
        const char *h = getenv("FM573_VR_DYNRES"); if (h && *h) s_dyn_on = *h != '0';
        h = getenv("FM573_VR_DYNRES_MIN");
        if (h && *h) { s_dyn_min = (float)atof(h); if (s_dyn_min < 0.5f) s_dyn_min = 0.5f; if (s_dyn_min > 1.0f) s_dyn_min = 1.0f; }
        log_line("DYNRES %s (smallest %.0f%%)", s_dyn_on ? "on" : "off", (double)(s_dyn_min * 100.0f));
        /* The refresh rate chosen in the menu (saved), or FM573_VR_HZ for one run. */
        h = getenv("FM573_VR_HZ");
        if (h && *h && atof(h) >= 50.0) s_hz_want = (float)atof(h);
        if (s_hz_want > 0.0f) { psx_mod_openxr_request_refresh_rate(s_hz_want); log_line("REFRESH RATE %.0f Hz asked (saved / FM573_VR_HZ)", (double)s_hz_want); }
    }
    if (!s_dyn_on || s_sweep_stage == 18 || s_sweep_stage == 3 || s_lt_mask >= 0) return;
    static float s_grace;   /* FM573_VR_DYNPERIOD: misses not counted, just after a rate change */
    {   /* a new refresh rate: learn the period again */
        static float s_hz_seen;
        const float hz = psx_mod_openxr_refresh_rate();
        if (hz != s_hz_seen) {
            if (s_hz_seen > 0.0f) { log_line("REFRESH RATE now %.0f Hz", (double)hz); s_grace = 0.5f; }
            s_hz_seen = hz; s_period = 0.0f; s_dyn_calm = 0.0f;
        }
    }
    /* The display period: the shortest recent interval, slowly forgotten. */
    if (s_period <= 0.0f || ivl_s < s_period) s_period = ivl_s;
    else s_period += (ivl_s - s_period) * 0.002f;
    int from_hz = 0;   /* the learned period reads a steady half rate as the display's own */
    if (s_opt_dynperiod) {
        const float hz = psx_mod_openxr_refresh_rate();
        if (hz >= 50.0f) { s_period = 1.0f / hz; from_hz = 1; }
    }
    /* The smallest size: lower at higher refresh rates (90 Hz leaves 11.1 ms a
     * frame, 120 Hz 8.3 ms; at 90 Hz the image sat at 70% and still missed
     * frames, 2026-11-24), unless FM573_VR_DYNRES_MIN says. */
    {   static int s_min_env = -1;
        if (s_min_env < 0) { const char *h = getenv("FM573_VR_DYNRES_MIN"); s_min_env = h && *h; }
        if (!s_min_env) {
            const float hz = psx_mod_openxr_refresh_rate();
            /* A chosen LOWEST SCALE only ever lowers AUTO's floor: at 120 Hz AUTO is already 55%. */
            s_dyn_min = hz >= 110.0f ? 0.55f : hz >= 85.0f ? 0.60f : 0.70f;
            if (s_gfx_floor && (float)s_gfx_floor * 0.01f < s_dyn_min) s_dyn_min = (float)s_gfx_floor * 0.01f;
            if (s_dyn < s_dyn_min) s_dyn = s_dyn_min < (float)s_gfx_scale * 0.01f ? s_dyn_min : (float)s_gfx_scale * 0.01f;
        }
    }
    const float cap = (float)s_gfx_scale * 0.01f;            /* RENDER SCALE: the ceiling */
    const float low = s_dyn_min < cap ? s_dyn_min : cap;
    s_since_down += ivl_s; s_since_up += ivl_s;
    if (from_hz && s_grace > 0.0f) { s_grace -= ivl_s; return; }
    if (ivl_s > s_period * 1.45f) {                  /* a missed frame */
        s_dyn_calm = 0.0f;
        /* Missed soon after growing: that size was too big; wait longer before trying again. */
        if (s_since_up < 1.5f) { s_calm_need *= 2.0f; if (s_calm_need > 24.0f) s_calm_need = 24.0f; s_since_up = 1e9f; }
        if (s_since_down > 0.25f && s_dyn > low + 1e-3f) {
            s_dyn -= 0.05f; if (s_dyn < low) s_dyn = low;
            s_since_down = 0.0f; s_dyn_down_n++;
            psx_mod_openxr_render_scale(s_dyn);
        }
    } else {
        s_dyn_calm += ivl_s;
        if (s_dyn_calm > s_calm_need && s_dyn < cap - 0.001f) {
            s_dyn += 0.025f; if (s_dyn > cap) s_dyn = cap;
            s_dyn_calm = 0.0f; s_dyn_up_n++; s_since_up = 0.0f;
            if (s_calm_need > 3.0f) s_calm_need -= 1.0f;
            psx_mod_openxr_render_scale(s_dyn);
        }
    }
    if (fabsf(s_dyn - s_dyn_logged) > 0.049f || (s_dyn >= 0.999f && s_dyn_logged < 0.999f)) {
        log_line("DYNRES eye image %.0f%% (down %u, up %u so far)", (double)(s_dyn * 100.0f), (unsigned)s_dyn_down_n, (unsigned)s_dyn_up_n);
        s_dyn_logged = s_dyn;
    }
}
/* RENDER SCALE or LOWEST SCALE changed (or a saved one at the start): the eye
 * image starts again from the new ceiling. Nothing is asked of the runtime
 * while both are at their defaults. */
static void scale_apply(void) {
    static int s_scale_was = 100, s_floor_was;
    if (s_gfx_scale == s_scale_was && s_gfx_floor == s_floor_was) return;
    s_scale_was = s_gfx_scale; s_floor_was = s_gfx_floor;
    s_dyn = s_dyn_logged = (float)s_gfx_scale * 0.01f;
    s_dyn_calm = 0.0f;
    psx_mod_openxr_render_scale(s_dyn);
    log_line("RENDER SCALE %d%%%s", s_gfx_scale, s_dyn_on ? " (the ceiling: dynamic resolution on)" : " (fixed)");
}
static int sweep_stage(void) {
    if (s_sweep < 0) { const char *v = getenv("FM573_VR_SWEEP"); s_sweep = (v && *v >= '1' && *v <= '3') ? *v - '0' : 0; }
    if (!s_sweep) return 0;
    static Uint64 t0 = 0;
    const Uint64 now = SDL_GetTicks();
    if (!t0) t0 = now;
    const double t = (double)(now - t0) / 1000.0;
    /* FM573_VR_SWEEP=3, the profiler: from the start, 5 s per stage, round and
     * round; each stage leaves one part of the scene out (10 = everything). */
    if (s_sweep == 3) {
        static const char *const k_part[10] = { "everything", "no hands", "no pads", "no cabinet body", "no picture / panel / marquee",
                                                "no room", "no lamps, no baked light", "no pop-outs", "70% eye image", "clear only" };
        const int st3 = 10 + (int)(t / 5.0) % 10;
        if (st3 != s_sweep_stage) {
            s_sweep_stage = st3;
            log_line("SWEEP stage %d: %s", st3, k_part[st3 - 10]);
        }
        return s_sweep_stage;
    }
    int st = s_sweep == 1 ? (t < 20.0 ? 6 : 5 + ((int)((t - 20.0) / 15.0) + 1) % 2)
                          : (t < 20.0 ? 0 : (int)((t - 20.0) / 15.0) % 5);
    if (st != s_sweep_stage || t0 == now) {
        static const char *const k_name[7] = { "full scene", "lamps capped at 4", "no lamps (no lighting loop)", "70% eye image", "clear only",
                                               "carpet pattern OFF (plain floor)", "carpet pattern ON" };
        if (st >= 5) s_plain_floor = st == 5;
        s_sweep_stage = st;
        log_line("SWEEP stage %d: %s", st, k_name[st]);
        fprintf(stdout, "[fm_vr] SWEEP stage %d: %s (t %.1f s)\n", st, k_name[st], t);
    }
    return s_sweep_stage;
}

/* ------------------------------------------------- baked room light
 * The room's fixed lamps (the den's ceiling pots; the arcade's eight lamps)
 * never move against the room and the cabinet: only the ROOM LIGHT slider
 * scales them. On the Quest their light is worked out once - the shader's
 * own formula (diffuse) at the centre of every 10 cm cell of the room, for a
 * surface facing each of the six axis directions - into six 3D textures; the
 * shader then reads three of them instead of looping over those lamps.
 * Exact for walls, floor and ceiling at the cells; lights the gloves too.
 * Lost: those lamps' specular glints. FM573_VR_BAKE=0/1 (default: Quest on,
 * PC off). The main lamp, the TV and all the small lamps stay live. */
static GLuint s_bake_tex;
static float s_bake_clamp[2];
static int s_bake_want = -1, s_bake_ok;   /* s_bake_ab_off: the -Sweep A/B turns it off for a while */
static float s_bake_lo[3], s_bake_size[3];
typedef struct { float p[3], reach, c[3], d[4]; } bake_lamp;
static int bake_lamps(bake_lamp *out) {
    int n = 0;
    if (s_room_style == 0)
        for (int i = 0; i < 8; i++) {
            const room_lamp *l = &k_room_lamps[i];
            bake_lamp *b = &out[n++];
            b->p[0] = l->x; b->p[1] = l->y; b->p[2] = l->z; b->reach = l->reach;
            b->c[0] = l->r; b->c[1] = l->g; b->c[2] = l->b;
            b->d[0] = b->d[1] = b->d[2] = b->d[3] = 0;
        }
    else {
        static const float pot[3] = { DEN_POT_COL };
        for (int i = 0; i < DEN_POTS; i++) {
            bake_lamp *b = &out[n++];
            b->p[0] = k_den_pots[i][0]; b->p[1] = ROOM_H - 0.04f; b->p[2] = k_den_pots[i][1]; b->reach = DEN_POT_REACH;
            memcpy(b->c, pot, sizeof pot);
            b->d[0] = 0; b->d[1] = -1; b->d[2] = 0; b->d[3] = 0.10f;   /* shining down (the cabinet frame's -y) */
        }
        bake_lamp *b = &out[n++];   /* the den's main lamp (its diffuse light; its glints are lost) */
        b->p[0] = DEN_LAMP_X; b->p[1] = DEN_LAMP_Y; b->p[2] = DEN_LAMP_Z; b->reach = 1.60f;
        b->c[0] = 1.00f; b->c[1] = 0.68f; b->c[2] = 0.38f;
        b->d[0] = b->d[1] = b->d[2] = b->d[3] = 0;
    }
    return n;
}
static float bake_smooth(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static void bake_build(void) {
    if (s_bake_want < 0) {
        const char *v = getenv("FM573_VR_BAKE");
#if defined(__ANDROID__)
        s_bake_want = !(v && *v == '0');
#else
        s_bake_want = v && *v == '1';
#endif
    }
    s_bake_ok = 0;
    if (s_room_style == ROOM_PLAIN || s_room_style == ROOM_VOID) {   /* one live lamp: nothing to bake, the volume is given back */
        if (s_bake_tex) { glDeleteTextures(1, &s_bake_tex); s_bake_tex = 0; }
        return;
    }
    if (!s_bake_want || !p_glTexImage3D || s_room_lo[0] > s_room_hi[0]) return;
    const Uint64 t0 = SDL_GetTicks();
    bake_lamp lamp[16];
    const int nl = bake_lamps(lamp);
    float lo[3], ext[3], emax = 0;
    for (int k = 0; k < 3; k++) {
        lo[k] = s_room_lo[k] - 0.15f; ext[k] = s_room_hi[k] - s_room_lo[k] + 0.30f;
        if (ext[k] > emax) emax = ext[k];
    }
    const float cell = emax / 64.0f > 0.10f ? emax / 64.0f : 0.10f;
    int n[3];
    for (int k = 0; k < 3; k++) {
        n[k] = (int)ceilf(ext[k] / cell);
        if (n[k] < 2) n[k] = 2;
        if (n[k] > 64) n[k] = 64;
        s_bake_size[k] = (float)n[k] * cell; s_bake_lo[k] = lo[k];
    }
    GLint max3d = 0;
    glGetIntegerv(0x8073 /* GL_MAX_3D_TEXTURE_SIZE */, &max3d);
    if (6 * n[1] > max3d) return;
    const size_t cells = (size_t)n[0] * n[1] * n[2];
    float *px = (float *)malloc(cells * 6 * 3 * sizeof(float));
    if (!px) return;
    static const float k_dir[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    if (!s_bake_tex) glGenTextures(1, &s_bake_tex);
    while (glGetError() != GL_NO_ERROR) {}
    for (int f = 0; f < 6; f++) {
        const float *N = k_dir[f];
        for (int z = 0; z < n[2]; z++)
            for (int y = 0; y < n[1]; y++)
                for (int x = 0; x < n[0]; x++) {
                    const size_t at = ((size_t)z * (size_t)(6 * n[1]) + (size_t)(f * n[1] + y)) * (size_t)n[0] + (size_t)x;
                    const float P[3] = { lo[0] + ((float)x + 0.5f) * cell, lo[1] + ((float)y + 0.5f) * cell, lo[2] + ((float)z + 0.5f) * cell };
                    float l[3] = { 0, 0, 0 };
                    for (int i = 0; i < nl; i++) {   /* the shader's lamp formula, diffuse part */
                        const bake_lamp *b = &lamp[i];
                        const float d[3] = { b->p[0] - P[0], b->p[1] - P[1], b->p[2] - P[2] };
                        const float r2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                        const float nl_ = ((N[0] * d[0] + N[1] * d[1] + N[2] * d[2]) / sqrtf(r2 + 1e-6f) + 0.3f) / 1.3f;
                        if (nl_ <= 0) continue;
                        float side = 1.0f;
                        if (b->d[3] > 0) {
                            if (r2 > 3.0625f * b->reach * b->reach) continue;
                            side = 0.5f - (d[0] * b->d[0] + d[1] * b->d[1] + d[2] * b->d[2]) / b->d[3];
                            side = side < 0 ? 0 : side > 1 ? 1 : side;
                            side *= 1.0f - bake_smooth(1.35f * b->reach, 1.75f * b->reach, sqrtf(r2));
                        }
                        const float att = side / (1.0f + r2 / (b->reach * b->reach)) * nl_;
                        l[0] += b->c[0] * att; l[1] += b->c[1] * att; l[2] += b->c[2] * att;
                    }
                    px[at * 3] = l[0]; px[at * 3 + 1] = l[1]; px[at * 3 + 2] = l[2];
                }
    }
    /* One texture, the six volumes stacked along y (the shader keeps each
     * lookup half a cell inside its own volume); a packed float format. */
    glBindTexture(0x806F /* GL_TEXTURE_3D */, s_bake_tex);
    glTexParameteri(0x806F, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(0x806F, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(0x806F, GL_TEXTURE_WRAP_S, 0x812F /* CLAMP_TO_EDGE */);
    glTexParameteri(0x806F, GL_TEXTURE_WRAP_T, 0x812F);
    glTexParameteri(0x806F, 0x8072 /* WRAP_R */, 0x812F);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    p_glTexImage3D(0x806F, 0, 0x8C3A /* GL_R11F_G11F_B10F */, n[0], 6 * n[1], n[2], 0, GL_RGB, GL_FLOAT, px);
    glBindTexture(0x806F, 0);
    s_bake_clamp[0] = 0.5f / (float)n[1]; s_bake_clamp[1] = 1.0f - 0.5f / (float)n[1];
    free(px);
    s_bake_ok = glGetError() == GL_NO_ERROR;
    fprintf(stdout, "[fm_vr] baked room light %s: %d lamps into %dx%dx%d cells of %.0f cm in %u ms\n",
            s_bake_ok ? "ready" : "FAILED", nl, n[0], n[1], n[2], (double)(cell * 100.0f), (unsigned)(SDL_GetTicks() - t0));
    log_line("BAKE %s: %d lamps, %dx%dx%d cells of %.0f cm", s_bake_ok ? "ready" : "failed", nl, n[0], n[1], n[2], (double)(cell * 100.0f));
}

/* Each eye: where the room's light volume sits (XR space -> its texture
 * coordinates; XR normals -> the cabinet frame), and its textures. */
static mat4 m_inv_rigid(mat4 a);
static void bake_bind(void) {
    if (!s_bake_ok || s_bake_ab_off) { p_glUniform1f(u_bake_k, 0.0f); return; }
    const mat4 inv = m_inv_rigid(s_cab);   /* XR space -> cabinet frame */
    const mat4 tc = m_mul(m_scale(1.0f / s_bake_size[0], 1.0f / s_bake_size[1], 1.0f / s_bake_size[2]),
                          m_translate(-s_bake_lo[0], -s_bake_lo[1], -s_bake_lo[2]));
    const mat4 bm = m_mul(tc, inv);
    p_glUniformMatrix4fv(u_bake_m, 1, GL_FALSE, bm.m);
    const float r3[9] = { inv.m[0], inv.m[1], inv.m[2], inv.m[4], inv.m[5], inv.m[6], inv.m[8], inv.m[9], inv.m[10] };
    p_glUniformMatrix3fv(u_bake_r, 1, GL_FALSE, r3);
    p_glUniform1f(u_bake_k, s_light);
    p_glUniform2f(u_bake_c, s_bake_clamp[0], s_bake_clamp[1]);
    p_glActiveTexture(GL_TEXTURE1);
    glBindTexture(0x806F, s_bake_tex);
    p_glActiveTexture(GL_TEXTURE0);
}

/* All the lamps for this frame, in XR space, handed to the shader. */
static void lights_update(uint8_t lamps) {
    const unsigned xl = s_lt_mask >= 0 ? (unsigned)s_lt_mask : s_xlights;
    s_nlights = 0;
    if (s_room_style == 0)
        for (int i = 0; i < 8; i++) {
            const room_lamp *l = &k_room_lamps[i];
            if (s_bake_ok && !s_bake_ab_off) break;   /* in the baked room light */
            light_add(&s_cab, l->x, l->y, l->z, l->reach, l->r * s_light, l->g * s_light, l->b * s_light);
        }
    if (s_room_style == 1) {
        if (!(s_bake_ok && !s_bake_ab_off))   /* otherwise in the baked room light */
            light_add(&s_cab, DEN_LAMP_X, DEN_LAMP_Y, DEN_LAMP_Z, 1.60f, 1.00f * s_light, 0.68f * s_light, 0.38f * s_light);
        static const float pot[3] = { DEN_POT_COL };
        for (int i = 0; i < DEN_POTS && !(s_bake_ok && !s_bake_ab_off); i++) {
            light_add(&s_cab, k_den_pots[i][0], ROOM_H - 0.04f, k_den_pots[i][1], DEN_POT_REACH,
                      pot[0] * s_light, pot[1] * s_light, pot[2] * s_light);
            float *d = &s_ldir[(s_nlights - 1) * 4];      /* shining down: the cabinet frame's -y */
            d[0] = -s_cab.m[4]; d[1] = -s_cab.m[5]; d[2] = -s_cab.m[6]; d[3] = 0.10f;
        }
        /* The CRT's glow on the beanbag and the rug: bluish, a slight
         * flicker, shining out of the screen only. */
        float f = 0.92f + 0.05f * sinf(s_time * 7.3f) + 0.03f * sinf(s_time * 23.0f);
        if (xl & XL_TV) {
            light_add(&s_cab, DEN_TV_FRONT_X - 0.20f, DEN_TV_Y, DEN_TV_Z, 0.90f, 0.22f * f, 0.32f * f, 0.55f * f);
            float *d = &s_ldir[(s_nlights - 1) * 4];
            d[0] = -s_cab.m[0]; d[1] = -s_cab.m[1]; d[2] = -s_cab.m[2]; d[3] = 0.06f;   /* the cabinet frame's -x */
        }
    }
    /* PLAIN: the one room lamp, under the ceiling behind the player, so the
     * cabinet's front and the gloves are lit. VOID: a weak one close in, so
     * the cabinet, plates and hands stay readable. Both follow ROOM LIGHT. */
    s_room_lamp = s_room_style == ROOM_PLAIN || s_room_style == ROOM_VOID ? s_nlights : -1;
    if (s_room_style == ROOM_PLAIN)
        light_add(&s_cab, 0.0f, ROOM_H - 0.20f, 0.90f, 2.20f, 1.15f * s_light, 1.08f * s_light, 0.98f * s_light);
    if (s_room_style == ROOM_VOID)
        light_add(&s_cab, 0.0f, 2.10f, 1.10f, 1.50f, 0.75f * s_light, 0.75f * s_light, 0.78f * s_light);
    /* The picture's light on the recess, the pads, the control panel and
     * the gloves: one lamp per zone of the picture in that zone's colour,
     * shining out of the screen only. With the glow off (or before the first
     * colours are read) a constant soft glow, as before. */
    if (s_glow > 0 && s_scr_have) {
        const float w = k_screen[s_screen_mode].w, h = k_screen[s_screen_mode].h;
        /* A bigger picture throws its light further. */
        const float size = w / 0.64f < 1.0f ? 1.0f : w / 0.64f > 3.0f ? 3.0f : w / 0.64f;
        const float reach = (s_glow > 1 ? 0.55f : 0.45f) * powf(size, 0.9f);
        if (lamps_lite()) {   /* one lamp in the picture's average colour */
            float c[3] = { 0, 0, 0 };
            for (int i = 0; i < SCR_ZX * SCR_ZY; i++) for (int k = 0; k < 3; k++) c[k] += s_scr_light[i][k] / (float)(SCR_ZX * SCR_ZY);
            if (c[0] + c[1] + c[2] >= 0.004f) {
                light_add(&s_deck, 0, k_screen[s_screen_mode].y, -k_screen[s_screen_mode].depth + 0.03f, reach * 1.25f, c[0] * 1.6f, c[1] * 1.6f, c[2] * 1.6f);
                light_one_sided(&s_deck, 0.05f);
            }
        } else
        for (int zy = 0; zy < SCR_ZY; zy++)
            for (int zx = 0; zx < SCR_ZX; zx++) {
                const float *c = s_scr_light[zy * SCR_ZX + zx];
                if (c[0] + c[1] + c[2] < 0.004f) continue;
                light_add(&s_deck, w * (((float)zx + 0.5f) / SCR_ZX - 0.5f), k_screen[s_screen_mode].y + h * (((float)zy + 0.5f) / SCR_ZY - 0.5f),
                          -k_screen[s_screen_mode].depth + 0.03f, reach, c[0], c[1], c[2]);
                light_one_sided(&s_deck, 0.05f);
            }
    } else {
        light_add(&s_deck, 0, MONITOR_Y, -GLASS_BACK + 0.10f, 0.30f, 0.42f, 0.48f, 0.60f);
    }
    /* A lit pad: its lamp is down in the pocket on the pad's hinge side, so
     * the light stays on the pocket's walls and does not wash over the face. */
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++)
        if ((lamps >> pad) & 1) {
            mat4 f = pad_frame(pad, pad_shown(pad));
            /* Brightness: up to 1 the lamp just gets stronger; past 1 it turns
             * white-hot and its light reaches a little further out of the pocket. */
            float over = s_lamp > 1.0f ? s_lamp - 1.0f : 0.0f, k = s_lamp * (1.0f + 0.4f * over);
            if (lamps_lite()) {
                light_add(&f, PAD_LAMP_X, 0, PAD_LAMP_Z + 0.004f, 0.046f + 0.012f * over, 3.4f * k, 0.26f * k, 0.13f * k);
                light_one_sided(&f, 0.006f);
            } else
            for (int i = -1; i <= 1; i += 2) {
                /* Just above the LED board, shining out of the face only: the
                 * back of the pad and the wall behind it stay dark. */
                light_add(&f, PAD_LAMP_X, (float)i * 0.034f, PAD_LAMP_Z + 0.004f, 0.034f + 0.010f * over,
                          2.6f * k, 0.20f * k, 0.10f * k);
                light_one_sided(&f, 0.006f);
            }
        }
    if (s_cab_on && (xl & XL_MARQUEE)) marquee_lights();
    /* The lit POP topper: two soft lamps in front of its face in the colours
     * of the art's left and right halves, shining toward the player (the
     * ceiling, the marquee's top, gloves raised high). */
    if (s_art_topper && s_cab_on && (xl & XL_TOPPER))
        for (int i = 0; i < 2; i++) {
            float k = 0.22f * s_topper_gain;
            light_add(&s_cab, i ? 0.22f : -0.22f, TOPPER_ART_Y, -(TOPPER_ART_DEPTH - 0.07f), 0.35f,
                      s_topper_col[i][0] * k, s_topper_col[i][1] * k, s_topper_col[i][2] * k);
            light_one_sided(&s_cab, 0.040f);
        }
    if (s_autoplay && plate_open(6) && (xl & XL_BUTTONS))   /* the autoplay button's green glow */
        light_add(&s_plate[6], AUTOPANEL_X, AUTOPANEL_BTN_Y + 0.05f, -(SLIDER_DEPTH - 0.10f), 0.10f, 0.10f, 0.55f, 0.18f);
    /* A small lamp in the hand panel's window, so the turning hand shows. */
    if (plate_open(1) && (xl & XL_HAND)) light_add(&s_plate[1], HANDPANEL_X, HANDPANEL_WIN_Y + 0.07f, -(SLIDER_DEPTH - 0.12f), 0.10f, 0.60f, 0.60f, 0.65f);
    if ((lamps & SYS573_LAMP_START) && (xl & XL_BUTTONS))
        light_add(&s_cab, 0, BUTTON_Y + 0.06f, -BUTTON_DEPTH, 0.09f, 0.15f, 0.8f, 0.25f);
    if ((lamps & SYS573_LAMP_SELECT) && (xl & XL_BUTTONS))
        for (int i = -1; i <= 1; i += 2)
            light_add(&s_cab, (float)i * BUTTON_DX, BUTTON_Y + 0.06f, -BUTTON_DEPTH, 0.09f, 0.8f, 0.55f, 0.08f);
    if (s_sweep_stage == 1 && s_nlights > 4) s_nlights = 4;
    if (s_sweep_stage == 2 || s_sweep_stage == 16) s_nlights = 0;
    s_lamps_sent = s_nlights >= 64 ? ~0ull : ((1ull << s_nlights) - 1);
    p_glUniform1i(u_nl, s_nlights);
    if (s_nlights) {
        p_glUniform4fv(u_lpos, s_nlights, s_lpos);
        p_glUniform3fv(u_lcol, s_nlights, s_lcol);
        p_glUniform4fv(u_ldir, s_nlights, s_ldir);
    }
}

/* ---------------------------------------------------------------- gloves */
/* Where a hand's glove goes: its palm at the grip pose, its knuckles along
 * the aim pose's forward line (for a Touch controller that is the line of
 * the forearm, so the knuckles lead a punch). With no aim pose the grip
 * pose is tipped down by a fixed angle instead; with no grip pose the aim
 * pose is used, moved back from the controller's nose to the palm.
 * The glove fit (glove_fit_update) then tips it by s_glove_pitch about the
 * palm and moves it s_glove_fwd along the knuckle line and s_glove_up toward
 * the thumb, so it can be made to sit on the hand with any controller. The
 * punch point and the mitt ball go with it: you hit with what you see.
 * kind: PSX_MOD_XR_GRIP_POSE or PSX_MOD_XR_AIM_POSE (what gave the position). */
/* The glove frame of a tracked hand (hand tracking): the palm joint has -z
 * toward the fingers and +y out of the back of the hand, so the thumb side
 * (the glove frame's +y) is its -x on the right hand and +x on the left. */
static int palm_frame(int hnd, mat4 *out) {
    if (!s_hj.supported || !s_hj.active[hnd] || !s_hj.valid[hnd][0]) return 0;
    const float *p = s_hj.position_m[hnd][0];
    *out = m_mul(m_translate(p[0], p[1], p[2]), m_mul(m_quat(s_hj.orientation_xyzw[hnd][0]), m_rot_z(hnd ? 1.5708f : -1.5708f)));
    return 1;
}

/* The player's own hand from its tracked joints: a ball at every joint, a
 * round bone between neighbours, a slab for the palm. */
static void hand_piece(const fm_mesh *mesh, mat4 model, float r, float g, float b) {
    if (!s_hprog) { draw_mesh(mesh, model, r, g, b, 0); return; }
    if (!mesh->count) return;
    mat4 mvp = m_mul(s_vp, model);
    p_glBindVertexArray(mesh->vao);
    p_glUniformMatrix4fv(uh_mvp, 1, GL_FALSE, mvp.m);
    p_glUniformMatrix4fv(uh_model, 1, GL_FALSE, model.m);
    glDrawArrays(GL_TRIANGLES, 0, mesh->count);
    if (s_perf_count) { s_perf_draws++; s_perf_tris += (uint32_t)mesh->count / 3u; }
}
/* Upload Meta's mesh for one hand (again when the runtime fetched a new one). */
static int meta_hand_upload(int hnd, const PSXModOpenXRHandMesh *hm) {
    fm_skin_mesh *m = &s_meta_hand[hnd];
    if (m->gen == hm->generation && m->vao) return 1;
    const size_t vc = hm->vertex_count;
    float *v = (float *)malloc(vc * 14 * sizeof(float));
    uint16_t *ix = (uint16_t *)malloc((size_t)hm->index_count * sizeof(uint16_t));
    if (!v || !ix) { free(v); free(ix); return 0; }
    for (size_t i = 0; i < vc; i++) {
        float *o = v + i * 14;
        memcpy(o, hm->position + i * 3, 3 * sizeof(float));
        memcpy(o + 3, hm->normal + i * 3, 3 * sizeof(float));
        for (int k = 0; k < 4; k++) { o[6 + k] = (float)hm->blend_index[i * 4 + k]; o[10 + k] = hm->blend_weight[i * 4 + k]; }
    }
    for (uint32_t i = 0; i < hm->index_count; i++) {
        const int16_t x = hm->index[i];
        ix[i] = (uint16_t)(x < 0 || (size_t)x >= vc ? 0 : x);
    }
    if (!m->vao) { p_glGenVertexArrays(1, &m->vao); p_glGenBuffers(1, &m->vbo); p_glGenBuffers(1, &m->ebo); }
    p_glBindVertexArray(m->vao);
    p_glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vc * 14 * sizeof(float)), v, GL_STATIC_DRAW);
    p_glBindBuffer(0x8893 /* GL_ELEMENT_ARRAY_BUFFER */, m->ebo);
    p_glBufferData(0x8893, (GLsizeiptr)(hm->index_count * sizeof(uint16_t)), ix, GL_STATIC_DRAW);
    const GLsizei stride = 14 * sizeof(float);
    for (GLuint a = 0; a < 4; a++) p_glEnableVertexAttribArray(a);
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void *)0);
    p_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void *)(3 * sizeof(float)));
    p_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void *)(6 * sizeof(float)));
    p_glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void *)(10 * sizeof(float)));
    p_glBindVertexArray(0);
    free(v); free(ix);
    m->count = (GLsizei)hm->index_count;
    m->gen = hm->generation;
    printf("[fm_vr] Meta hand mesh %s uploaded: %u vertices, %u triangles\n", hnd ? "right" : "left",
           (unsigned)vc, (unsigned)(hm->index_count / 3));
    log_line("HAND MESH %s: Meta's hand mesh, %u vertices, %u triangles", hnd ? "right" : "left",
             (unsigned)vc, (unsigned)(hm->index_count / 3));
    return 1;
}

/* The player's own hand as Meta's hand mesh. Returns 0 when there is none
 * (the jointed hand is drawn instead). */
/* The lit hand's light: the room's bake (as bake_bind) and the live lamps
 * that reach the palm most. Needs s_skprog in use. */
static mat4 m_inv_rigid(mat4 a);
static void hand_lights_bind(const float palm[3]) {
    float hl[HAND_LAMPS * 4], hc[HAND_LAMPS * 3], score[HAND_LAMPS];
    int n = 0;
    for (int i = 0; i < s_nlights; i++) {
        const float *lp = &s_lpos[i * 4], *lc = &s_lcol[i * 3];
        const float dx = lp[0] - palm[0], dy = lp[1] - palm[1], dz = lp[2] - palm[2], r2 = dx * dx + dy * dy + dz * dz;
        const float reach = lp[3] > 1e-3f ? lp[3] : 1e-3f;
        if (s_ldir[i * 4 + 3] > 0.0f && r2 > 3.0625f * reach * reach) continue;   /* one-sided, out of reach */
        const float sc = (lc[0] + lc[1] + lc[2]) / (1.0f + r2 / (reach * reach));
        int at = n < HAND_LAMPS ? n++ : -1;
        if (at < 0) {   /* replace the weakest if this one is stronger */
            int w = 0;
            for (int k = 1; k < HAND_LAMPS; k++) if (score[k] < score[w]) w = k;
            if (sc <= score[w]) continue;
            at = w;
        }
        score[at] = sc;
        memcpy(&hl[at * 4], lp, 4 * sizeof(float));
        memcpy(&hc[at * 3], lc, 3 * sizeof(float));
    }
    p_glUniform1i(us_hn, n);
    if (n) { p_glUniform4fv(us_hl, n, hl); p_glUniform3fv(us_hc, n, hc); }
    p_glUniform1f(us_fill, 0.30f);
    if (!s_bake_ok || s_bake_ab_off || s_sweep_stage == 16) { p_glUniform1f(us_bake_k, 0.0f); return; }
    const mat4 inv = m_inv_rigid(s_cab);
    const mat4 tc = m_mul(m_scale(1.0f / s_bake_size[0], 1.0f / s_bake_size[1], 1.0f / s_bake_size[2]),
                          m_translate(-s_bake_lo[0], -s_bake_lo[1], -s_bake_lo[2]));
    const mat4 bm = m_mul(tc, inv);
    p_glUniformMatrix4fv(us_bake_m, 1, GL_FALSE, bm.m);
    const float r3[9] = { inv.m[0], inv.m[1], inv.m[2], inv.m[4], inv.m[5], inv.m[6], inv.m[8], inv.m[9], inv.m[10] };
    p_glUniformMatrix3fv(us_bake_r, 1, GL_FALSE, r3);
    p_glUniform1f(us_bake_k, s_light);
    p_glUniform2f(us_bake_c, s_bake_clamp[0], s_bake_clamp[1]);
    p_glActiveTexture(GL_TEXTURE1);
    glBindTexture(0x806F, s_bake_tex);
    p_glActiveTexture(GL_TEXTURE0);
}

static int draw_meta_hand(int hnd) {
    if (!s_skprog || !s_hj.valid[hnd][0]) return 0;
    PSXModOpenXRHandMesh hm; memset(&hm, 0, sizeof hm); hm.struct_size = sizeof hm;
    if (!psx_mod_openxr_hand_mesh((uint32_t)hnd, &hm) || hm.joint_count == 0 || hm.joint_count > PSX_MOD_XR_HAND_JOINTS) return 0;
    if (!meta_hand_upload(hnd, &hm)) return 0;
    const float sc = s_hj.scale[hnd] > 0.5f && s_hj.scale[hnd] < 2.0f ? s_hj.scale[hnd] : 1.0f;
    float jm[PSX_MOD_XR_HAND_JOINTS * 16];
    mat4 palm_skin = m_identity();
    for (uint32_t j = 0; j < PSX_MOD_XR_HAND_JOINTS; j++) {
        mat4 skin;
        const uint32_t src = (j < hm.joint_count && s_hj.valid[hnd][j]) ? j : 0u;   /* a lost joint follows the palm */
        if (j < hm.joint_count) {
            const float *p = s_hj.position_m[hnd][src];
            const mat4 pose = m_mul(m_translate(p[0], p[1], p[2]), m_quat(s_hj.orientation_xyzw[hnd][src]));
            const float *bp = hm.bind_position + src * 3;
            const mat4 bind = m_mul(m_translate(bp[0], bp[1], bp[2]), m_quat(hm.bind_orientation_xyzw + src * 4));
            skin = m_mul(pose, m_mul(m_scale(sc, sc, sc), m_inv_rigid(bind)));
            if (j == 0) palm_skin = skin;
        } else skin = palm_skin;
        memcpy(jm + j * 16, skin.m, sizeof skin.m);
    }
    p_glUseProgram(s_skprog);
    p_glUniformMatrix4fv(us_vp, 1, GL_FALSE, s_vp.m);
    p_glUniformMatrix4fv(us_j, PSX_MOD_XR_HAND_JOINTS, GL_FALSE, jm);
    p_glUniform3f(us_eye, s_eye_now[0], s_eye_now[1], s_eye_now[2]);
    p_glUniform1i(us_lin, s_linear_now);
    if (s_sk_lit) {
        p_glUniform3f(us_col, 0.85f, 0.66f, 0.55f);   /* Quick & Crash's skin colour, now lit */
        hand_lights_bind(s_hj.position_m[hnd][0]);
    } else {
        p_glUniform3f(us_col, 0.85f * 0.85f, 0.66f * 0.85f, 0.55f * 0.85f);
    }
    p_glBindVertexArray(s_meta_hand[hnd].vao);
    glDrawElements(GL_TRIANGLES, s_meta_hand[hnd].count, 0x1403 /* GL_UNSIGNED_SHORT */, (void *)0);
    p_glBindVertexArray(0);
    p_glUseProgram(s_prog);
    if (s_perf_count) { s_perf_draws++; s_perf_tris += (uint32_t)s_meta_hand[hnd].count / 3u; }
    return 1;
}

static void draw_real_hand_pieces(int hnd);
static void draw_real_hand(int hnd) {
    if (draw_meta_hand(hnd)) return;
    if (s_hprog) {
        p_glUseProgram(s_hprog);
        p_glUniform3f(uh_col, 0.78f * 0.8f, 0.82f * 0.8f, 0.92f * 0.8f);
        p_glUniform3f(uh_eye, s_eye_now[0], s_eye_now[1], s_eye_now[2]);
        p_glUniform1i(uh_lin, s_linear_now);
    }
    draw_real_hand_pieces(hnd);
    if (s_hprog) p_glUseProgram(s_prog);
}
static void draw_real_hand_pieces(int hnd) {
    static const int k_chain[5][6] = { { 1, 2, 3, 4, 5, -1 }, { 1, 6, 7, 8, 9, 10 }, { 1, 11, 12, 13, 14, 15 },
                                       { 1, 16, 17, 18, 19, 20 }, { 1, 21, 22, 23, 24, 25 } };
    const float cr = 0.78f, cg = 0.82f, cb = 0.92f;
    for (int c = 0; c < 5; c++)
        for (int i = 0; i < 6; i++) {
            const int j = k_chain[c][i];
            if (j < 0 || !s_hj.valid[hnd][j]) break;
            const float *p = s_hj.position_m[hnd][j];
            float r = s_hj.radius_m[hnd][j];
            r = r < 0.005f ? 0.005f : r > 0.022f ? 0.022f : r;
            if (i > 0 || c == 0) hand_piece(&s_sphere, m_mul(m_translate(p[0], p[1], p[2]), m_scale(r, r, r)), cr, cg, cb);
            if (i == 0) continue;
            const float *a = s_hj.position_m[hnd][k_chain[c][i - 1]];
            float d[3] = { p[0] - a[0], p[1] - a[1], p[2] - a[2] };
            const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (len < 1e-4f) continue;
            const float z[3] = { d[0] / len, d[1] / len, d[2] / len };
            const float up[3] = { fabsf(z[1]) < 0.9f ? 0.0f : 1.0f, fabsf(z[1]) < 0.9f ? 1.0f : 0.0f, 0.0f };
            float x[3] = { up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0] };
            const float xl = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
            x[0] /= xl; x[1] /= xl; x[2] /= xl;
            const float y[3] = { z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
            mat4 m = m_identity();   /* the cylinder's +z along the bone */
            for (int k = 0; k < 3; k++) { m.m[k] = x[k] * r; m.m[4 + k] = y[k] * r; m.m[8 + k] = d[k]; m.m[12 + k] = a[k]; }
            hand_piece(&s_cyl, m, cr, cg, cb);
        }
    if (s_hj.valid[hnd][0]) {
        const float *p = s_hj.position_m[hnd][0];
        const mat4 palm = m_mul(m_translate(p[0], p[1], p[2]), m_quat(s_hj.orientation_xyzw[hnd][0]));
        hand_piece(&s_cube, m_mul(palm, m_mul(m_translate(0, -0.002f, 0.004f), m_scale(0.072f, 0.022f, 0.078f))), cr, cg, cb);
    }
}

static int glove_frame(const PSXModOpenXRHands *h, int hnd, mat4 *out, int *kind, int *active) {
    const PSXModTrackedPose *g = &h->pose[hnd][PSX_MOD_XR_GRIP_POSE], *a = &h->pose[hnd][PSX_MOD_XR_AIM_POSE];
    int g_ok = g->active && (g->flags & 3u) == 3u, a_ok = a->active && (a->flags & 3u) == 3u;
    *active = g->active || a->active;
    *kind = -1;
    if (!g_ok && !a_ok) return 0;
    mat4 rot = a_ok ? m_quat(a->orientation_xyzw) : m_mul(m_quat(g->orientation_xyzw), m_rot_x(-GRIP_TO_AIM));
    rot = m_mul(rot, m_rot_x(s_glove_pitch));
    float p[3];
    if (g_ok) {
        p[0] = g->position_m[0]; p[1] = g->position_m[1]; p[2] = g->position_m[2];
    } else {
        m_point(&rot, 0, -0.02f, 0.06f, p);
        p[0] += a->position_m[0]; p[1] += a->position_m[1]; p[2] += a->position_m[2];
    }
    *out = m_mul(m_translate(p[0], p[1], p[2]), m_mul(rot, m_translate(0, s_glove_up, -s_glove_fwd)));
    *kind = g_ok ? PSX_MOD_XR_GRIP_POSE : PSX_MOD_XR_AIM_POSE;
    return 1;
}

/* Moving the world: with both grips held, the floor (and the cabinet on it)
 * rises and falls with the hands, as if the player had hold of it. Only the
 * height changes. Once per frame (eye 0), before the cabinet frame is built.
 * Returns 1 while the world is held. */
static int s_grab;
static float s_grab_hand_y, s_grab_adjust;

static int grab_update(const PSXModOpenXRInput *in, const mat4 glove[2], const int glove_ok[2]) {
    float lo = in->squeeze[0] < in->squeeze[1] ? in->squeeze[0] : in->squeeze[1];
    int both = in->focused && glove_ok[0] && glove_ok[1];
    float hand_y = both ? (glove[0].m[13] + glove[1].m[13]) * 0.5f : 0.0f;
    if (!s_grab) {
        if (both && lo > GRAB_ON) {
            s_grab = 1; s_grab_hand_y = hand_y; s_grab_adjust = s_floor_adjust;
            for (uint32_t h = 0; h < 2; h++) buzz(h, 0.6f, 40u);
        }
    } else if (!in->focused || lo < GRAB_OFF) {
        s_grab = 0;
        settings_save();
        for (uint32_t h = 0; h < 2; h++) buzz(h, 0.3f, 25u);
    } else if (both) {   /* a hand out of view: the world waits where it is */
        float v = s_grab_adjust + (hand_y - s_grab_hand_y);
        s_floor_adjust = v < -1.5f ? -1.5f : v > 1.5f ? 1.5f : v;
    }
    return s_grab;
}

/* Gloves against pads: the hinge physics' input. The mitt is a ball; a pad
 * is a slab swinging on an upright hinge. For each glove and pad this finds
 * how far out the pad can be without its face passing through the ball
 * (the ball's direction from the hinge, less the angle the face and the
 * ball's radius take up), and how fast that limit is moving. The board
 * (runtime573, sys573_set_pad_push) holds the pad to the limit and gives it
 * the glove's speed, so the game sees a knocked-back pad exactly as it sees
 * one on the real machine: a fast drop is a hit, a gentle push is not.
 * A glove that was in front of a pad on the last frame still counts if it has
 * since gone through the face, so a fast punch cannot slip past.
 * Once per frame (eye 0, XR thread), after the cabinet frame is built. */
static float s_reach_prev[SYS573_PAD_COUNT][2];   /* last frame's limit angle per glove */
/* Feel of a punch (t403). A glove landing on a pad gives a vibration and a
 * thud as strong as the glove was fast (its mitt's speed in m/s over the last
 * frame): a tap is a light buzz and a soft thump, a full punch shakes the
 * controller and lands with a heavy thud. A lit pad (the one to hit) adds to
 * the buzz. If the pad's lamp goes out within HIT_CONFIRM_S of the landing,
 * the game has taken it as a hit (the lamp stays lit while the pad waits
 * for its punch; inferred from play, not read from the game's judging), and
 * a second, full-strength pulse follows, and with FM573_VR_SUCCESS_SOUND=1 a
 * bright success sound (off by default, the user's choice 2026-11-21). */
#define HIT_CONFIRM_S 0.25f
static float s_ball_prev[2][3], s_hand_speed[2];
static int s_ball_have[2];
/* s_contact_age: seconds since a glove landed on a lit pad; < 0: none */
static int s_contact_hand[SYS573_PAD_COUNT];
static float s_contact_age[SYS573_PAD_COUNT] = { -1, -1, -1, -1, -1, -1 };
static double s_lit_since[SYS573_PAD_COUNT];   /* play log: when each pad's lamp came on (0: off) */
static float s_since_release[SYS573_PAD_COUNT] = { 9, 9, 9, 9, 9, 9 };   /* seconds since a glove last left each pad */
#define RECONTACT_S 0.12f   /* a new contact sooner than this after the last one is the same punch (the pad bouncing on the glove) */
static int s_lit_touched[SYS573_PAD_COUNT];    /* a glove landed on it while lit */

/* Play log: lamps on and off; a lit pad that goes out untouched is logged
 * as a miss (the game counts it as the opponent's hit). Once a frame. */
static void log_lamps(uint8_t lamps) {
    static uint8_t s_prev;
    if (!s_log) { s_prev = lamps; return; }
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        int now = (lamps >> pad) & 1, was = (s_prev >> pad) & 1;
        if (now && !was) { s_lit_since[pad] = log_now(); s_lit_touched[pad] = 0; log_line("LIT %s", k_pad_name[pad]); }
        if (!now && was) {
            double ms = s_lit_since[pad] > 0.0 ? (log_now() - s_lit_since[pad]) * 1000.0 : 0.0;
            if (!s_lit_touched[pad]) log_line("MISS %s: lamp went out after %.0f ms, untouched", k_pad_name[pad], ms);
            else log_line("OUT %s after %.0f ms", k_pad_name[pad], ms);
            s_lit_since[pad] = 0.0;
        }
    }
    if ((lamps & 0xC0u) != (s_prev & 0xC0u))
        log_line("BUTTON LAMPS start %s select %s", (lamps & SYS573_LAMP_START) ? "on" : "off", (lamps & SYS573_LAMP_SELECT) ? "on" : "off");
    s_prev = lamps;
}
static int s_reach_have[SYS573_PAD_COUNT][2], s_front[SYS573_PAD_COUNT][2], s_touching[SYS573_PAD_COUNT];

static void pads_touch_update(const mat4 glove[2], const int glove_ok[2], float dt, uint8_t lamps) {
    float limit[SYS573_PAD_COUNT], vel[SYS573_PAD_COUNT], shown[SYS573_PAD_COUNT];
    int by[SYS573_PAD_COUNT];
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        shown[pad] = pad_shown(pad) * PAD_SWING;      /* the pad's angle as last drawn */
        limit[pad] = PUSH_NONE; vel[pad] = 0; by[pad] = 0;
    }
    const float need = PAD_FACE + GLOVE_BALL_R;       /* hinge plane to the ball's centre at contact */
    for (int hnd = 0; hnd < 2; hnd++) {
        float ball[3], c[3];
        if (glove_ok[hnd]) {
            m_point(&glove[hnd], 0, 0, GLOVE_BALL_Z, ball);
            m_point_into(&s_deck, ball, c);           /* pad plane frame: x right, y up, z toward the player */
            float sp = 0.0f;
            if (s_ball_have[hnd] && dt > 0) {
                float dx = ball[0] - s_ball_prev[hnd][0], dy = ball[1] - s_ball_prev[hnd][1], dz = ball[2] - s_ball_prev[hnd][2];
                sp = sqrtf(dx * dx + dy * dy + dz * dz) / dt;
            }
            s_hand_speed[hnd] = sp > 12.0f ? 12.0f : sp;
            memcpy(s_ball_prev[hnd], ball, sizeof ball);
        }
        s_ball_have[hnd] = glove_ok[hnd];
        for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
            if (!glove_ok[hnd] || s_pad_snap) { s_reach_have[pad][hnd] = s_front[pad][hnd] = 0; continue; }
            float side = pad < 3 ? 1.0f : -1.0f;
            float in = side * c[0] + HINGE_X;         /* from the hinge toward the centre line */
            float rho = sqrtf(in * in + c[2] * c[2]), phi = atan2f(c[2], in);
            float amax = phi + 1.5708f - asinf(rho > need ? need / rho : 1.0f);
            float gap = phi + 1.5708f - shown[pad];   /* > 0: the ball is on the face's side of the pad */
            float along = rho > need ? sqrtf(rho * rho - need * need) : 0.0f;   /* where on the pad it meets */
            int level = fabsf(c[1] - k_row_h[pad % 3]) < PAD_WIDE * 0.5f + 0.035f;
            int in_front = gap > 0.0f && gap < 2.6f;
            int on_pad = along > PAD_GAP - 0.03f && along < PAD_GAP + PAD_LEN + 0.03f;
            float v = 0.0f;
            if (s_reach_have[pad][hnd] && dt > 0) {
                v = (amax - s_reach_prev[pad][hnd]) / dt * (100.0f / PAD_SWING);
                v = v < -4000.0f ? -4000.0f : v > 4000.0f ? 4000.0f : v;
            }
            if (level && on_pad && (in_front || s_front[pad][hnd])) {
                float units = 50.0f + 100.0f * (amax < 0 ? 0.0f : amax / PAD_SWING);
                if (units < limit[pad]) { limit[pad] = units; vel[pad] = v; by[pad] = hnd; }
            }
            s_reach_prev[pad][hnd] = amax; s_reach_have[pad][hnd] = level;
            s_front[pad][hnd] = level && in_front && rho < PAD_GAP + PAD_LEN + 0.15f;
        }
    }
    uint32_t taken = s_push_taken;
    static uint32_t s_taken_seen;
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        float board = 50.0f + 100.0f * pad_out(pad);
        int touching = limit[pad] < board + 0.5f && limit[pad] < 150.0f;
        if (!touching) { limit[pad] = PUSH_NONE; vel[pad] = 0; }
        int lit = (lamps >> pad) & 1;
        if (!touching) s_since_release[pad] += dt;
        if (touching && !s_touching[pad] && s_since_release[pad] < RECONTACT_S) {
            /* The pad bounced off the glove and came back onto it: the same
             * punch, so no second thud, buzz or log line (the game still sees
             * the pad's real movement). */
            s_since_release[pad] = 0.0f;
        } else if (touching && !s_touching[pad]) {
            s_since_release[pad] = 0.0f;
            float speed = s_hand_speed[by[pad]];
            float amp = 0.30f + 0.25f * speed + (lit ? 0.25f : 0.0f);
            if (amp > 1.0f) amp = 1.0f;
            buzz((uint32_t)by[pad], amp, (uint32_t)(40.0f + 80.0f * amp));
            float loud = 0.10f + 0.24f * speed;
            fm_sfx_play(FM_SFX_THUD, loud > 1.2f ? 1.2f : loud, pad < 3 ? -0.5f : 0.5f);
            if (lit) s_lit_touched[pad] = 1;
            log_line("PUNCH %s hand on %s, %.2f m/s, %s", by[pad] ? "right" : "left", k_pad_name[pad], (double)speed,
                     lit ? "lit" : "not lit");
            if (lit && s_lit_since[pad] > 0.0) log_line("  %s had been lit %.0f ms", k_pad_name[pad], (log_now() - s_lit_since[pad]) * 1000.0);
            s_contact_age[pad] = lit ? 0.0f : -1.0f;
            s_contact_hand[pad] = by[pad];
        } else if (s_contact_age[pad] >= 0.0f) {
            s_contact_age[pad] += dt;
            if (!lit && s_contact_age[pad] <= HIT_CONFIRM_S) {
                buzz((uint32_t)s_contact_hand[pad], 1.0f, 90u);   /* the game took it */
                log_line("HIT %s taken by the game (lamp out %.0f ms after contact)", k_pad_name[pad], (double)s_contact_age[pad] * 1000.0);
                if (s_success_sound) fm_sfx_play(FM_SFX_SMACK, 0.8f, pad < 3 ? -0.4f : 0.4f);
                s_contact_age[pad] = -1.0f;
            } else if (s_contact_age[pad] > HIT_CONFIRM_S) {
                log_line("NO HIT %s: touched while lit, lamp still on after %.0f ms", k_pad_name[pad], HIT_CONFIRM_S * 1000.0);
                s_contact_age[pad] = -1.0f;
            }
        }
        if (touching) s_since_release[pad] = 0.0f;
        s_touching[pad] = touching;
        s_touch_limit[pad] = limit[pad];
        /* Hand over to the emulation thread: keep the furthest in since it last looked. */
        if (taken != s_taken_seen || limit[pad] < s_push_limit[pad]) {
            s_push_limit[pad] = limit[pad];
            s_push_vel[pad] = vel[pad];
        }
    }
    s_taken_seen = taken;
    s_push_seq++;
}

/* The two sliders: 0 = room lights (right side), 1 = pad lamps (left side).
 * A glove that touches a knob takes hold of it; the knob then follows that
 * glove's height until the glove moves away. The room light level goes with
 * the square of the knob's travel, so the low end is fine-grained; the lamp
 * brightness goes straight with it. Once per frame (eye 0), after the cabinet
 * frame is built. */
#define SLIDERS 5
static int s_slider_hand[SLIDERS] = { -1, -1, -1, -1, -1 };   /* the hand on each knob, or -1: room light, pad lamps, blacklight, pads see-through, room height */
/* FLOOR ADJUST (slider 4, plate 8; user 2026-11-24): a handle, as the
 * both-grips move. Take the knob and move the hand up or down: the floor (the
 * room, the cabinet and these plates with it) follows the hand 1:1 at once, so
 * the knob stays under the hand; let go and it rests in the middle again. */
#define FLOOR_SLIDE_MIN (-1.5f)
#define FLOOR_SLIDE_MAX 1.5f
static float s_floor_grab_y, s_floor_grab_adj;   /* the hand's height (XR space) and the floor adjust when taken */
static float s_slider_tick[SLIDERS];

static float slider_pos(int i) {            /* 0 bottom .. 1 top */
    if (i == 4) return 0.5f;   /* FLOOR ADJUST is a handle: its knob rests in the middle */
    return i == 0 ? sqrtf(s_light / LIGHT_MAX) : i == 1 ? s_lamp / LAMP_MAX : i == 2 ? sqrtf(s_blacklight / BLACKLIGHT_MAX) : s_pad_see;
}
static float slider_x(int i) { return i == 0 ? SLIDER_X : i == 1 ? -SLIDER_X : i == 2 ? -SLIDER_X3 : i == 3 ? SLIDER_X4 : SLIDER_X5; }

static void sliders_update(const mat4 glove[2], const int glove_ok[2]) {
    for (int i = 0; i < SLIDERS; i++) {
        float x = slider_x(i);
        if (!plate_open(plate_at(x))) { s_slider_hand[i] = -1; continue; }
        float knob_y = SLIDER_Y0 + (SLIDER_Y1 - SLIDER_Y0) * slider_pos(i);
        for (int hnd = 0; hnd < 2; hnd++) {
            if (s_slider_hand[i] >= 0 && s_slider_hand[i] != hnd) continue;
            int busy = 0;
            for (int o = 0; o < SLIDERS; o++) if (o != i && s_slider_hand[o] == hnd) busy = 1;
            if (s_slider_hand[i] < 0 && busy) continue;   /* busy with another knob */
            float ball[3], c[3] = { 0, 0, 0 }, wy = 0.0f;   /* wy: the probe's height in XR space */
            int near_plate = 0;
            if (glove_ok[hnd]) {
                m_point(&glove[hnd], 0, 0, GLOVE_BALL_Z, ball);
                m_point_into(&s_plate[plate_at(x)], ball, c);
                float reach = s_slider_hand[i] == hnd ? 0.11f : 0.058f;    /* a held knob is not dropped easily; the two left tracks are 0.12 m apart */
                near_plate = fabsf(c[0] - x) < reach && c[2] > -SLIDER_DEPTH - 0.03f &&
                             c[2] < -SLIDER_DEPTH + GLOVE_BALL_R + 0.05f &&
                             c[1] > SLIDER_Y0 - 0.10f && c[1] < SLIDER_Y1 + 0.10f;
                wy = ball[1];
                /* A bare hand: the index fingertip can take and drag the knob
                 * too (2026-11-24); it is used when it is on the track. */
                if (s_hj.supported && s_hj.active[hnd] && !s_hand_coasting[hnd] && s_hj.valid[hnd][10]) {
                    float t[3];
                    m_point_into(&s_plate[plate_at(x)], s_hj.position_m[hnd][10], t);
                    int tip_near = fabsf(t[0] - x) < reach && t[2] > -SLIDER_DEPTH - 0.03f &&
                                   t[2] < -SLIDER_DEPTH + FINGERTIP_R + 0.05f &&
                                   t[1] > SLIDER_Y0 - 0.10f && t[1] < SLIDER_Y1 + 0.10f;
                    if (tip_near && (!near_plate || fabsf(t[1] - knob_y) < fabsf(c[1] - knob_y))) { memcpy(c, t, sizeof t); near_plate = 1; wy = s_hj.position_m[hnd][10][1]; }
                }
            }
            if (s_slider_hand[i] == hnd && !near_plate) {
                s_slider_hand[i] = -1;
                if (i == 4) log_line("FLOOR ADJUST handle: floor %+.2f m", (double)s_floor_adjust);
                settings_save();
                continue;
            }
            if (s_slider_hand[i] < 0 && near_plate && fabsf(c[1] - knob_y) < 0.06f) {
                s_slider_hand[i] = hnd;
                s_slider_tick[i] = slider_pos(i);
                if (i == 4) { s_floor_grab_y = wy; s_floor_grab_adj = s_floor_adjust; s_slider_tick[i] = 0.0f; }
                buzz((uint32_t)hnd, 0.5f, 30u);
            }
            if (s_slider_hand[i] == hnd && i == 4) {   /* FLOOR ADJUST: the floor follows the hand */
                float v = s_floor_grab_adj + (wy - s_floor_grab_y);
                s_floor_adjust = v < FLOOR_SLIDE_MIN ? FLOOR_SLIDE_MIN : v > FLOOR_SLIDE_MAX ? FLOOR_SLIDE_MAX : v;
                float moved = s_floor_adjust - s_floor_grab_adj;
                if (fabsf(moved - s_slider_tick[i]) >= 0.02f) {   /* a light tick every 2 cm */
                    s_slider_tick[i] = moved;
                    buzz((uint32_t)hnd, 0.25f, 15u);
                    fm_sfx_play(FM_SFX_TICK, 0.35f, 0.7f);
                }
                continue;
            }
            if (s_slider_hand[i] == hnd) {
                float t = (c[1] - SLIDER_Y0) / (SLIDER_Y1 - SLIDER_Y0);
                t = t < 0 ? 0.0f : t > 1 ? 1.0f : t;
                if (i == 0) s_light = LIGHT_MAX * t * t;
                else if (i == 1) s_lamp = LAMP_MAX * t;
                else if (i == 2) s_blacklight = BLACKLIGHT_MAX * t * t;
                else if (i == 3) s_pad_see = t;

                if (fabsf(t - s_slider_tick[i]) >= 0.05f) {    /* a light tick every twentieth of the travel */
                    s_slider_tick[i] = t;
                    buzz((uint32_t)hnd, 0.25f, 15u);
                    fm_sfx_play(FM_SFX_TICK, 0.35f, (i == 0 || i == 3 || i == 4) ? 0.7f : -0.7f);
                }
            }
        }
    }
}

/* Button presses, and with FM573_VR_PAD_SNAP=1 the old pad rule, from the
 * gloves' frames in XR space. Evaluated once per frame (eye 0, XR thread).
 *
 * Pads (old rule only; the default is pads_touch_update above): the front of
 * the knuckles within PAD_HIT_R of a swung-out pad's centre is on it and
 * counts as a full punch. A glove that newly lands on a pad gets a vibration:
 * strong on a lit pad (the one to hit), lighter on any other.
 *
 * Buttons: the mitt is taken as a ball. Putting it down on a button (any
 * part of it: knuckles, the underside, the side) presses the button under
 * the ball's centre; of two buttons in reach the nearer one wins, so the
 * wide glove never presses two. A pressed button stays pressed until the
 * glove lifts clear, sinks, lights, and gives a firm click. */
static uint32_t s_hand_pads[2], s_hand_buttons[2];
static int s_btn_armed[2][3] = { { 1, 1, 1 }, { 1, 1, 1 } };   /* a button may be pressed again (hits_update) */

/* Fingertips on the plates (2026-11-24): how near a hand is to a point
 * (x, y, z) in `frame`, as a mitt-ball distance: the nearest of the mitt ball
 * and, on a bare tracked hand, the five fingertips, each measured to its
 * surface and given back as if it were the ball (+ GLOVE_BALL_R). So every
 * plate control keeps its own press and release distances. Probes below
 * `ymin` in the frame are left out (the fold icons take touches from above). */
static float hand_reach(int hnd, const mat4 *glove, const mat4 *frame, float x, float y, float z, float ymin) {
    float best = 1e9f, p[3], c[3];
    m_point(glove, 0, 0, GLOVE_BALL_Z, p);
    m_point_into(frame, p, c);
    if (c[1] >= ymin) {
        float dx = c[0] - x, dy = c[1] - y, dz = c[2] - z;
        best = sqrtf(dx * dx + dy * dy + dz * dz);
    }
    if (s_hj.supported && s_hj.active[hnd] && !s_hand_coasting[hnd]) {
        static const int k_tips[5] = { 5, 10, 15, 20, 25 };
        for (int k = 0; k < 5; k++) {
            if (!s_hj.valid[hnd][k_tips[k]]) continue;
            m_point_into(frame, s_hj.position_m[hnd][k_tips[k]], c);
            if (c[1] < ymin) continue;
            float dx = c[0] - x, dy = c[1] - y, dz = c[2] - z;
            float d = sqrtf(dx * dx + dy * dy + dz * dz) - FINGERTIP_R + GLOVE_BALL_R;
            if (d < best) best = d;
        }
    }
    return best;
}
/* The coin button (user, 2026-11-24: "make the red button down where the
 * coin slot is an insert coin button"): a red push button on the coin door,
 * where the little coin lamp was, facing the player. A glove or a fingertip
 * pushed into it inserts a coin (as Y on the controller), with a click and a
 * buzz; it sinks while held and must be let go (3 cm clear) to press again.
 * Only with the cabinet shown. */
#define COIN_BTN_X    (-0.002f)
#define COIN_BTN_Y    0.581f
#define COIN_BTN_FACE (-(LOWER_DEPTH + 0.006f - 0.0165f))   /* the coin door's face (z, cabinet frame) */
#define COIN_BTN_D    0.034f   /* diameter */
#define COIN_BTN_H    0.010f   /* how far it stands out */
static int s_coin_btn_down[2], s_coin_btn_armed[2] = { 1, 1 };
static const float k_button_x[3] = { -BUTTON_DX, 0.0f, BUTTON_DX };
static const uint32_t k_button_bit[3] = { SYS573_BTN_SELECT_L, SYS573_BTN_START, SYS573_BTN_SELECT_R };

static void hits_update(const mat4 glove[2], const int glove_ok[2]) {
    uint32_t pads = 0, buttons = 0;
    uint8_t lamps = s_board ? sys573_get_outputs(s_board)->lamps : 0;
    float centre[SYS573_PAD_COUNT][3], out[SYS573_PAD_COUNT];
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        out[pad] = pad_out(pad);
        mat4 f = pad_frame(pad, out[pad]);
        m_point(&f, PAD_LEN * 0.5f, 0, PAD_THICK * 0.6f, centre[pad]);
    }
    for (int hnd = 0; hnd < 2; hnd++) {
        uint32_t on_pads = 0, on_buttons = 0;
        if (glove_ok[hnd]) {
            float fist[3], ball[3], c[3];
            m_point(&glove[hnd], 0, 0, -hand_front(), fist);
            for (int pad = 0; pad < SYS573_PAD_COUNT && s_pad_snap; pad++) {
                float dx = fist[0] - centre[pad][0], dy = fist[1] - centre[pad][1], dz = fist[2] - centre[pad][2];
                if (out[pad] >= PAD_HIT_MIN && dx * dx + dy * dy + dz * dz < PAD_HIT_R * PAD_HIT_R)
                    on_pads |= 1u << pad;
            }
            m_point(&glove[hnd], 0, 0, GLOVE_BALL_Z, ball);
            m_point_into(&s_cab, ball, c);                      /* the ball in the cabinet frame */
            /* What can press: the mitt as a ball, and on a bare tracked hand
             * also its five fingertips as small balls (user, 2026-11-24: "they
             * can't be pressed with fingers"). */
            float pp[6][3], pr[6], preach[6];
            int np = 0;
            memcpy(pp[np], c, sizeof c); pr[np] = GLOVE_BALL_R; preach[np] = BUTTON_PRESS_R; np++;
            if (s_hj.supported && s_hj.active[hnd] && !s_hand_coasting[hnd]) {
                static const int k_tips[5] = { 5, 10, 15, 20, 25 };
                for (int k = 0; k < 5; k++) {
                    const int j = k_tips[k];
                    if (!s_hj.valid[hnd][j]) continue;
                    m_point_into(&s_cab, s_hj.position_m[hnd][j], pp[np]);
                    pr[np] = s_hj.radius_m[hnd][j] > 0.006f && s_hj.radius_m[hnd][j] < 0.02f ? s_hj.radius_m[hnd][j] : 0.009f;
                    preach[np] = 0.032f;                       /* a fingertip anywhere on the cap */
                    np++;
                }
            }
            int best = -1;
            float best_d = 1e9f;
            /* No double presses (user, 2026-11-24): a hand pushed right through
             * a button used to release it when the ball's centre went below the
             * button, then press it again on the way back up. Now a held button
             * stays held below too, until every probe has lifted 2 cm clear above
             * it or moved off sideways; and a button only re-arms once every
             * probe has been 3 cm clear above it or off to the side. */
            for (int i = 0; i < 3; i++) {
                const int held = (s_hand_buttons[hnd] & k_button_bit[i]) != 0;
                const float top0 = BUTTON_Y + BUTTON_H;
                int clear = 1, hold_ok = 0, press_ok = 0;
                float dmin = 1e9f;
                for (int q = 0; q < np; q++) {
                    const float r = pr[q];
                    const float dx = pp[q][0] - k_button_x[i], dz = pp[q][2] + BUTTON_DEPTH, d = sqrtf(dx * dx + dz * dz);
                    const float under = d < r ? sqrtf(r * r - d * d) : 0.0f;
                    const float skin = pp[q][1] - under;           /* the probe's lowest point over the button's axis */
                    if (!(d > r + 0.03f || skin > top0 + 0.030f)) clear = 0;
                    if (d < r + 0.02f && skin < top0 + 0.020f) { hold_ok = 1; if (d < dmin) dmin = d; }
                    if (d < preach[q] && pp[q][1] >= BUTTON_Y && skin < top0 + 0.003f) { press_ok = 1; if (d < dmin) dmin = d; }
                }
                if (clear) s_btn_armed[hnd][i] = 1;
                if (held ? hold_ok : (press_ok && s_btn_armed[hnd][i])) {
                    if (dmin < best_d) { best = i; best_d = dmin; }
                }
            }
            if (best >= 0 && !(s_hand_buttons[hnd] & k_button_bit[best])) s_btn_armed[hnd][best] = 0;
            if (best >= 0) on_buttons = k_button_bit[best];
            /* The coin button: the same probes, pushed in along -z. */
            if (s_cab_on) {
                const float top = COIN_BTN_FACE + COIN_BTN_H;
                int clear = 1, hold_ok = 0, press_ok = 0;
                for (int q = 0; q < np; q++) {
                    const float r = pr[q];
                    const float dx = pp[q][0] - COIN_BTN_X, dy = pp[q][1] - COIN_BTN_Y, d = sqrtf(dx * dx + dy * dy);
                    const float under = d < r ? sqrtf(r * r - d * d) : 0.0f;
                    const float skin = pp[q][2] - under;          /* the probe's point nearest the door, over the button */
                    if (!(d > r + 0.03f || skin > top + 0.030f)) clear = 0;
                    if (d < r + 0.02f && skin < top + 0.020f && pp[q][2] > COIN_BTN_FACE - 0.05f) hold_ok = 1;
                    if (d < (q ? 0.030f : BUTTON_PRESS_R) && pp[q][2] > COIN_BTN_FACE - 0.03f && skin < top + 0.003f) press_ok = 1;
                }
                if (clear) s_coin_btn_armed[hnd] = 1;
                const int down = s_coin_btn_down[hnd] ? hold_ok : (press_ok && s_coin_btn_armed[hnd]);
                if (down && !s_coin_btn_down[hnd]) {
                    s_coin_btn_armed[hnd] = 0;
                    s_coin_request++;
                    buzz((uint32_t)hnd, 0.8f, 45u);
                    fm_sfx_play(FM_SFX_CLICK, 0.7f, 0.0f);
                    log_line("COIN (coin button, %s hand)", hnd ? "right" : "left");
                }
                s_coin_btn_down[hnd] = down;
            } else {
                s_coin_btn_down[hnd] = 0;
            }
        } else {
            s_coin_btn_down[hnd] = 0;
        }
        uint32_t fresh = on_pads & ~s_hand_pads[hnd];
        if (fresh) {
            int lit = (fresh & lamps & 0x3Fu) != 0;
            buzz((uint32_t)hnd, lit ? 1.0f : 0.5f, lit ? 80u : 40u);
        }
        if (on_buttons & ~s_hand_buttons[hnd]) {
            buzz((uint32_t)hnd, 0.8f, 45u);
            fm_sfx_play(FM_SFX_CLICK, 0.7f, 0.0f);
        }
        s_hand_pads[hnd] = on_pads; s_hand_buttons[hnd] = on_buttons;
        pads |= on_pads; buttons |= on_buttons;
    }
    s_vr_pads = pads;
    s_vr_touch = buttons;
}

static void buttons_update(const PSXModOpenXRInput *in, uint64_t frame);

/* Glove fit, for any controller: hold X for a second and the gloves turn
 * amber and a small white marker shows where the controller really is. Then
 *   right stick up / down      tip the gloves up / down
 *   left stick up / down       slide them forward / back along the fist
 *   right stick right / left   raise / lower them
 *   either stick pressed in    back to the default fit
 *   X                          done (the fit is saved in vr_settings.txt)
 * Both gloves get the same fit, mirrored. While fitting, the sticks do not
 * press Select, the right stick click is not Test and the left stick does
 * not recentre. Once per frame (eye 0). */
static int s_fit;                   /* 1: fitting */
static float s_fit_hold, s_fit_step[3];
static uint32_t s_fit_prev_buttons[2];

static float stick_dz(float v) { return fabsf(v) < 0.2f ? 0.0f : (v - (v > 0 ? 0.2f : -0.2f)) / 0.8f; }

static void glove_fit_update(const PSXModOpenXRInput *in, float dt) {
    uint32_t b0 = in->focused && !s_menu_open ? in->buttons[0] : 0, b1 = in->focused && !s_menu_open ? in->buttons[1] : 0;
    int x_down = (b0 & PSX_MOD_XR_PRIMARY) != 0, x_was = (s_fit_prev_buttons[0] & PSX_MOD_XR_PRIMARY) != 0;
    if (!s_fit) {
        s_fit_hold = x_down ? s_fit_hold + dt : 0.0f;
        if (s_fit_hold >= FIT_HOLD) {
            s_fit = 1; s_fit_hold = -1e9f;              /* wait for X to come up before it can end */
            s_fit_step[0] = s_glove_pitch / 0.0174533f; s_fit_step[1] = s_glove_fwd; s_fit_step[2] = s_glove_up;
            for (uint32_t h = 0; h < 2; h++) buzz(h, 0.6f, 80u);
            fm_sfx_play(FM_SFX_TICK, 0.6f, 0.0f);
        }
    } else {
        if (x_down && !x_was) {
            s_fit = 0; s_fit_hold = 0;
            settings_save();
            for (uint32_t h = 0; h < 2; h++) buzz(h, 0.4f, 40u);
            fm_sfx_play(FM_SFX_TICK, 0.6f, 0.0f);
        } else {
            float pitch = s_glove_pitch / 0.0174533f;
            pitch += stick_dz(in->stick[1][1]) * FIT_PITCH_RATE * dt;
            s_glove_fwd += stick_dz(in->stick[0][1]) * FIT_MOVE_RATE * dt;
            s_glove_up += stick_dz(in->stick[1][0]) * FIT_MOVE_RATE * dt;
            if (((b0 | b1) & PSX_MOD_XR_STICK) && !((s_fit_prev_buttons[0] | s_fit_prev_buttons[1]) & PSX_MOD_XR_STICK)) {
                pitch = 0; s_glove_fwd = s_glove_up = 0;
                for (uint32_t h = 0; h < 2; h++) buzz(h, 0.5f, 50u);
            }
            pitch = pitch < -FIT_PITCH_MAX ? -FIT_PITCH_MAX : pitch > FIT_PITCH_MAX ? FIT_PITCH_MAX : pitch;
            s_glove_fwd = s_glove_fwd < -FIT_MOVE_MAX ? -FIT_MOVE_MAX : s_glove_fwd > FIT_MOVE_MAX ? FIT_MOVE_MAX : s_glove_fwd;
            s_glove_up = s_glove_up < -FIT_MOVE_MAX ? -FIT_MOVE_MAX : s_glove_up > FIT_MOVE_MAX ? FIT_MOVE_MAX : s_glove_up;
            s_glove_pitch = pitch * 0.0174533f;
            /* A tick every 5 degrees or 1 cm, felt in the hand doing it. */
            if (fabsf(pitch - s_fit_step[0]) >= 5.0f) { s_fit_step[0] = pitch; buzz(1, 0.25f, 12u); fm_sfx_play(FM_SFX_TICK, 0.3f, 0.4f); }
            if (fabsf(s_glove_fwd - s_fit_step[1]) >= 0.01f) { s_fit_step[1] = s_glove_fwd; buzz(0, 0.25f, 12u); fm_sfx_play(FM_SFX_TICK, 0.3f, -0.4f); }
            if (fabsf(s_glove_up - s_fit_step[2]) >= 0.01f) { s_fit_step[2] = s_glove_up; buzz(1, 0.25f, 12u); fm_sfx_play(FM_SFX_TICK, 0.3f, 0.4f); }
        }
    }
    s_fit_prev_buttons[0] = b0; s_fit_prev_buttons[1] = b1;
}

/* ------------------------------------------------------------ hand panel */
/* Beside the room light plate on the right: put a glove on the upper
 * button for the next hand, the lower one for the previous. A row of dots
 * shows which of them is in use, and the window above turns a small model of
 * it. The choice is saved (vr_settings.txt "hand"). */
static int s_hp_held[2] = { -1, -1 };   /* per glove: the button it holds down (0 next, 1 previous) */

static void hand_panel_update(const mat4 glove[2], const int glove_ok[2]) {
    const float by[2] = { HANDPANEL_NEXT_Y, HANDPANEL_PREV_Y }, bz = -(SLIDER_DEPTH - 0.012f);
    for (int hnd = 0; hnd < 2; hnd++) {
        if (!glove_ok[hnd] || s_fit || !plate_open(1)) { s_hp_held[hnd] = -1; continue; }
        float d[2];
        for (int k = 0; k < 2; k++) d[k] = hand_reach(hnd, &glove[hnd], &s_plate[1], HANDPANEL_X, by[k], bz, -1e9f);
        if (s_hp_held[hnd] >= 0) {
            if (d[s_hp_held[hnd]] > GLOVE_BALL_R + 0.035f) s_hp_held[hnd] = -1;   /* let go: lift clear */
            continue;
        }
        int k = d[0] < d[1] ? 0 : 1;
        if (d[k] < GLOVE_BALL_R + 0.008f && s_hp_held[1 - hnd] != k) {
            s_hp_held[hnd] = k;
            s_hand = (s_hand + (k == 0 ? 1 : s_hand_n - 1)) % s_hand_n;
            log_line("HAND %d: %s", s_hand, s_hand_title[s_hand]);
            buzz((uint32_t)hnd, 0.8f, 45u);
            fm_sfx_play(FM_SFX_CLICK, 0.8f, 0.8f);
            printf("[fm_vr] hand %d: %s\n", s_hand, s_hand_title[s_hand]);
            settings_save();
        }
    }
}

static void hand_panel_draw(void) {
    const float x = HANDPANEL_X, zf = -SLIDER_DEPTH;
    /* Buttons: an up arrow (next) over a down arrow (previous). */
    for (int k = 0; k < 2; k++) {
        int held = s_hp_held[0] == k || s_hp_held[1] == k;
        float y = k == 0 ? HANDPANEL_NEXT_Y : HANDPANEL_PREV_Y, h = held ? 0.006f : 0.014f, g = held ? 1.0f : 0.45f;
        mat4 m = m_mul(s_plate[1], m_mul(m_translate(x, y, zf), m_mul(m_rot_z(k == 0 ? 1.5708f : -1.5708f), m_scale(0.032f, 0.032f, h))));
        draw_mesh(&s_prism, m, 0.15f * g, 0.75f * g, 0.85f * g, 2);
    }
    /* Dots: one per hand, the one in use bright. */
    float span = 0.014f * (float)(s_hand_n - 1);
    for (int i = 0; i < s_hand_n; i++) {
        float k = i == s_hand ? 1.0f : 0.18f;
        draw_box_in(s_plate[1], x - span * 0.5f + 0.014f * (float)i, HANDPANEL_DOT_Y, zf + 0.001f, 0.008f, 0.008f, 0.002f, k, k, k, 2);
    }
    /* The hand in use, small, turning in the window. */
    const fm_mesh *hm = s_hand >= 2 ? &s_hand_mesh[s_hand][0] : &s_glove[0];
    float r = s_hand == 1 ? 0.80f : s_hand == 0 ? 0.13f : 1.0f, g = s_hand == 1 ? 0.07f : s_hand == 0 ? 0.13f : 1.0f,
          b = s_hand == 1 ? 0.06f : s_hand == 0 ? 0.14f : 1.0f;
    mat4 m = m_mul(s_plate[1], m_mul(m_translate(x, HANDPANEL_WIN_Y, zf + 0.055f),
                                m_mul(m_rot_y(s_time * 0.8f), m_mul(m_rot_x(1.5708f), m_scale(0.40f, 0.40f, 0.40f)))));
    draw_mesh(hm, m, r, g, b, 0);
}

/* ------------------------------------------------------ plate fold icons */
/* A short line icon just above each plate: touching it folds the plate away
 * to just that icon, touching it again brings the plate back. Saved. */
#define FOLD_Y   (SLIDER_Y1 + 0.075f + 0.030f)   /* the icon's centre, above the plate's top */
static int s_fold_held[2] = { -1, -1 };          /* per glove: the icon it is on */
static float plate_centre_x(int k) {
    return plate_side(k) * (CAB_W * 0.5f + ((float)plate_slot(k) + 0.5f) * SLIDER_PLATE_W);
}

static void plates_fold_update(const mat4 glove[2], const int glove_ok[2]) {
    for (int hnd = 0; hnd < 2; hnd++) {
        if (!glove_ok[hnd] || s_fit) { s_fold_held[hnd] = -1; continue; }
        int best = -1;
        float best_d = 1e9f, held_d = 1e9f;
        for (int k = 0; k < PLATES; k++) {
            const float bx = plate_centre_x(k), bzz = -(SLIDER_DEPTH - 0.012f);
            float d = hand_reach(hnd, &glove[hnd], &s_plate[k], bx, FOLD_Y, bzz, -1e9f);
            if (k == s_fold_held[hnd]) held_d = d;
            float da = hand_reach(hnd, &glove[hnd], &s_plate[k], bx, FOLD_Y, bzz, FOLD_Y - 0.035f);   /* from above the plate's top only */
            if (da < best_d) { best_d = da; best = k; }
        }
        if (s_fold_held[hnd] >= 0) {
            if (held_d > GLOVE_BALL_R + 0.035f) s_fold_held[hnd] = -1;   /* let go: lift clear */
            continue;
        }
        if (best >= 0 && best_d < GLOVE_BALL_R + 0.006f && s_fold_held[1 - hnd] != best) {
            s_fold_held[hnd] = best;
            s_plates_folded ^= 1u << best;
            log_line("PLATE %d %s", best, plate_open(best) ? "opened" : "folded");
            buzz((uint32_t)hnd, 0.7f, 40u);
            fm_sfx_play(FM_SFX_CLICK, 0.7f, best < 4 ? 0.8f : -0.8f);
            settings_save();
        }
    }
}

static void plates_fold_draw(void) {
    for (int k = 0; k < PLATES; k++) {
        const float x = plate_centre_x(k), zf = -SLIDER_DEPTH;
        const int open = plate_open(k), held = s_fold_held[0] == k || s_fold_held[1] == k;
        /* A small dark tab with a line on it; the line glows brighter while
         * the plate is folded, so it can be found again. */
        draw_box_in(s_plate[k], x, FOLD_Y, zf - 0.006f, 0.070f, 0.026f, 0.012f, 0.045f, 0.045f, 0.050f, 0);
        float g = held ? 1.0f : open ? 0.45f : 0.85f;
        draw_box_in(s_plate[k], x, FOLD_Y, zf + 0.001f, 0.050f, 0.006f, 0.002f, 0.55f * g, 0.85f * g, 0.95f * g, 2);
    }
}

/* ---------------------------------------------------------- autoplay panel */
static int s_ap_held[2];   /* per glove: on the autoplay button */

static void autoplay_panel_update(const mat4 glove[2], const int glove_ok[2]) {
    const float bz = -(SLIDER_DEPTH - 0.012f);
    for (int hnd = 0; hnd < 2; hnd++) {
        if (!glove_ok[hnd] || s_fit || !plate_open(6)) { s_ap_held[hnd] = 0; continue; }
        float d = hand_reach(hnd, &glove[hnd], &s_plate[6], AUTOPANEL_X, AUTOPANEL_BTN_Y, bz, -1e9f);
        if (s_ap_held[hnd]) { if (d > GLOVE_BALL_R + 0.040f) s_ap_held[hnd] = 0; continue; }
        if (d < GLOVE_BALL_R + 0.010f && !s_ap_held[1 - hnd]) {
            s_ap_held[hnd] = 1;
            s_autoplay = !s_autoplay;
            log_line("AUTOPLAY %s (button on the left plate)", s_autoplay ? "on" : "off");
            printf("[fm_vr] autoplay %s\n", s_autoplay ? "on" : "off");
            buzz((uint32_t)hnd, 0.8f, 45u);
            fm_sfx_play(FM_SFX_CLICK, 0.8f, -0.8f);
        }
    }
    /* The autoplayer's hits, heard: a thud from the pad's side. */
    uint32_t t = s_auto_thud;
    if (t) {
        s_auto_thud = 0;
        for (int i = 0; i < SYS573_PAD_COUNT; i++)
            if (t & (1u << i)) fm_sfx_play(FM_SFX_THUD, 0.7f, i < 3 ? -0.4f : 0.4f);
    }
}

static void autoplay_panel_draw(void) {
    const float x = AUTOPANEL_X, zf = -SLIDER_DEPTH;
    const int on = s_autoplay, held = s_ap_held[0] || s_ap_held[1];
    float h = held ? 0.008f : 0.018f;
    draw_mesh(&s_cyl, m_mul(s_plate[6], m_mul(m_translate(x, AUTOPANEL_BTN_Y, zf), m_scale(0.040f, 0.040f, h))),
              on ? 0.15f : 0.30f, on ? 0.95f : 0.30f, on ? 0.30f : 0.32f, on ? 2 : 0);
    /* A "play" triangle (a 3-sided prism has a corner on +x), green while on. */
    float k = on ? 1.0f : 0.10f;
    draw_mesh(&s_prism, m_mul(s_plate[6], m_mul(m_translate(x, AUTOPANEL_ICON_Y, zf + 0.001f), m_scale(0.040f, 0.040f, 0.004f))),
              0.15f * k, 0.95f * k, 0.30f * k, 2);
    label_draw(LABEL_AUTO, x, AUTOPANEL_ICON_Y + 0.085f);
}

/* ----------------------------------------------------- performance monitor */
/* Hold B (right controller) for a second, or FM573_VR_PERF=1, to show a small
 * screen on a post above the room light slider (right side of the cabinet): the headset's frame rate and frame time,
 * frames that came late (longer than 1.5 display periods), the scene's CPU
 * and GPU time per frame (both eyes), the game's own frame rate, triangles
 * and lamps per eye, and a graph of the last 128 frame times (green on time,
 * yellow a little late, red late). Saved (vr_settings.txt "perf"). */
#define PERF_PANEL_X 0.580f   /* the monitor's screen: centre, above the room light slider */
#define PERF_PANEL_Y 1.465f
#define PERF_W 320
#define PERF_H 160
#define PERF_HIST 128
static GLuint s_perf_tex;
static uint8_t s_perf_px[PERF_W * PERF_H * 4];
static float s_perf_hist[PERF_HIST];       /* frame intervals, ms */
static int s_perf_hist_at;
static double s_perf_win_ms, s_perf_cpu_ms, s_perf_gpu_ms, s_perf_worst;
static int s_perf_win_frames, s_perf_late, s_perf_gpu_frames;
static uint64_t s_perf_cpu_ticks;          /* this frame's scene CPU time so far, both eyes */
static uint32_t s_perf_tris_shown, s_perf_draws_shown;
static double s_perf_lpt_shown;
static uint64_t s_perf_light_ticks;   /* time in screen_light_update (its read-back can wait for the GPU) */
static uint32_t s_game_frames_seen;
static GLuint s_perf_q[8];
static int s_perf_q_state[8];              /* 0 free, 1 waiting for its result */
static int s_perf_q_next;
static mat4 s_perf_at;                     /* the panel's place this frame (from eye 0) */
static float s_perf_b_held;

static const struct { char c; uint8_t rows[7]; } k_font[] = {
    { '!', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } },
    { '%', { 0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13 } },
    { '+', { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } },
    { '<', { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 } },
    { '>', { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 } },
    { '(', { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 } },
    { ')', { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 } },
    { '-', { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } },
    { '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C } },
    { '/', { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } },
    { '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
    { '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { '2', { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } },
    { '3', { 0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E } },
    { '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
    { '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
    { '6', { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } },
    { '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
    { '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
    { '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
    { ':', { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 } },
    { 'A', { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
    { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
    { 'D', { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C } },
    { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
    { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
    { 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
    { 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { 'J', { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C } },
    { 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
    { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
    { 'M', { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } },
    { 'N', { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 } },
    { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
    { 'Q', { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } },
    { 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
    { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
    { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'V', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } },
    { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A } },
    { 'X', { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
    { 'Y', { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } },
    { 'Z', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },
};

/* Where perf_text and perf_rect draw: the monitor's image, or a label's. */
static uint8_t *s_txt_px = s_perf_px;
static int s_txt_w = PERF_W, s_txt_h = PERF_H;

static void perf_text(int x, int y, const char *t, int scale, uint8_t r, uint8_t g, uint8_t b) {
    for (; *t; t++, x += 6 * scale) {
        char ch = (char)(*t >= 'a' && *t <= 'z' ? *t - 32 : *t);
        const uint8_t *rows = NULL;
        for (size_t i = 0; i < sizeof k_font / sizeof k_font[0]; i++)
            if (k_font[i].c == ch) { rows = k_font[i].rows; break; }
        if (!rows) continue;
        for (int ry = 0; ry < 7; ry++)
            for (int rx = 0; rx < 5; rx++)
                if (rows[ry] & (1 << (4 - rx)))
                    for (int sy = 0; sy < scale; sy++)
                        for (int sx = 0; sx < scale; sx++) {
                            int px = x + rx * scale + sx, py = y + ry * scale + sy;
                            if (px < 0 || py < 0 || px >= s_txt_w || py >= s_txt_h) continue;
                            uint8_t *o = &s_txt_px[((s_txt_h - 1 - py) * s_txt_w + px) * 4];
                            o[0] = r; o[1] = g; o[2] = b; o[3] = 255;
                        }
    }
}

static void perf_rect(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            if (x < 0 || y < 0 || x >= s_txt_w || y >= s_txt_h) continue;
            uint8_t *o = &s_txt_px[((s_txt_h - 1 - y) * s_txt_w + x) * 4];
            o[0] = r; o[1] = g; o[2] = b; o[3] = 255;
        }
}

/* Collect GPU timings that are ready (never waits). */
#if defined(_WIN32)
extern void psx_xrdiag_gpu_note(void);   /* FM573_XR_DIAG=1: counts timer results that came back */
#endif
static void perf_gpu_collect(void) {
    if (!p_glGetQueryObjectiv || !p_glGetQueryObjectui64v) return;
    for (int i = 0; i < 8; i++) {
        if (s_perf_q_state[i] != 1) continue;
        GLint ready = 0;
        p_glGetQueryObjectiv(s_perf_q[i], 0x8867 /* GL_QUERY_RESULT_AVAILABLE */, &ready);
        if (!ready) continue;
        GLuint64 ns = 0;
        p_glGetQueryObjectui64v(s_perf_q[i], 0x8866 /* GL_QUERY_RESULT */, &ns);
        s_perf_gpu_ms += (double)ns * 1e-6;
        s_perf_gpu_frames++;
#if defined(_WIN32)
        psx_xrdiag_gpu_note();
#endif
        if (s_lt.on) lt_gpu(&s_lt, 2.0 * (double)ns * 1e-6);   /* a query covers one eye */
        if (s_bench_on && s_bench_t > 1.0) { s_bench_gpu += (double)ns * 1e-6; s_bench_gpu_n++; }
        s_perf_q_state[i] = 0;
    }
}

static int perf_gpu_begin(void) {   /* returns the query used, or -1 */
    if (!p_glGenQueries || !p_glBeginQuery || !p_glEndQuery) return -1;
    if (!s_perf_q[0]) p_glGenQueries(8, s_perf_q);
    int i = s_perf_q_next;
    if (s_perf_q_state[i] != 0) return -1;   /* all in flight: skip this one */
    s_perf_q_next = (i + 1) % 8;
    p_glBeginQuery(0x88BF /* GL_TIME_ELAPSED */, s_perf_q[i]);
    return i;
}
static void perf_gpu_end(int i) {
    if (i < 0) return;
    p_glEndQuery(0x88BF);
    s_perf_q_state[i] = 1;
}

#if FM_GFX_QUEST && !defined(_WIN32)
/* The speed report (Quest; FM573_SPEED_REPORT=0 turns it off): a small text
 * file in $FM573_REPORT_DIR (the app's import folder, beside STATUS.txt), the one place a player can copy from, one
 * line per 10 s of play, the last 15 minutes; the session before is kept as
 * SPEED_REPORT_PREVIOUS.txt. The render thread only adds up numbers and makes
 * the text; a short-lived thread of its own writes the file, so a slow disk
 * cannot hold a frame. Nothing personal in it and nothing is sent. */
#define REPORT_LINES 90            /* 90 x 10 s */
#define REPORT_LINE 320
typedef struct { char path[600], prev[600], text[REPORT_LINES * REPORT_LINE + 4096]; int first; } report_job;
static volatile int s_report_busy;
static int report_write(void *arg) {
    report_job *j = (report_job *)arg;
    if (j->first) rename(j->path, j->prev);   /* the session before (none yet: nothing happens) */
    char tmp[620];
    snprintf(tmp, sizeof tmp, "%s.tmp", j->path);
    FILE *f = fopen(tmp, "w");
    if (f) {
        fchmod(fileno(f), 0660);   /* the app's umask gives 0600, which adb and USB cannot read */
        const int ok = fputs(j->text, f) >= 0;
        if (fclose(f) == 0 && ok) rename(tmp, j->path);
    }
    free(j);
    s_report_busy = 0;
    return 0;
}
static void report_window(double ms, int frames, double cpu_ms, double gpu_ms, int gpu_n, uint32_t game_frames,
                          double held_ms, int booting, int testing) {
    static int s_on = -1, s_at, s_count, s_first = 1, s_n, s_gpu_n, s_boot, s_test;
    static double s_ms, s_cpu, s_gpu, s_total_s, s_held;
    static uint32_t s_game_from;
    static char s_ring[REPORT_LINES][REPORT_LINE], s_gfx[384], s_renderer[128], s_path[600], s_prev[600];
    if (s_on < 0) {
        const char *off = getenv("FM573_SPEED_REPORT"), *dir = getenv("FM573_REPORT_DIR");
        s_on = !(off && *off == '0') && dir && *dir;
        if (s_on) {
            snprintf(s_path, sizeof s_path, "%s/SPEED_REPORT.txt", dir);
            snprintf(s_prev, sizeof s_prev, "%s/SPEED_REPORT_PREVIOUS.txt", dir);
            const char *r = (const char *)glGetString(GL_RENDERER);
            snprintf(s_renderer, sizeof s_renderer, "%s", r ? r : "?");
        }
    }
    if (!s_on) return;
    /* The game's clock is counted from this window's start: s_game_frames_seen,
     * which perf_frame moves on after this call. The very first window has none. */
    static int s_started;
    if (!s_started) { s_started = 1; return; }
    /* A window with seconds between two frames is the headset off or asleep, not play. */
    if (s_n == 0 || ms > 3000.0) { s_n = 0; s_ms = s_cpu = s_gpu = s_held = 0.0; s_gpu_n = s_boot = s_test = 0; s_game_from = s_game_frames_seen; if (ms > 3000.0) return; }
    s_ms += ms; s_n += frames; s_cpu += cpu_ms; s_gpu += gpu_ms; s_gpu_n += gpu_n;
    s_held += held_ms; s_boot |= booting; s_test |= testing;
    if (s_ms < 10000.0) return;
    const double secs = s_ms * 0.001;
    s_total_s += secs;
    const char *gfx = gfx_text();
    if (strcmp(gfx, s_gfx)) {   /* a change of settings is a line of its own */
        if (s_gfx[0]) {
            snprintf(s_ring[s_at], REPORT_LINE, "changed: %.300s\n", gfx);
            s_at = (s_at + 1) % REPORT_LINES; if (s_count < REPORT_LINES) s_count++;
        }
        snprintf(s_gfx, sizeof s_gfx, "%s", gfx);
    }
    char gpu[16] = "-";
    if (s_gpu_n) snprintf(gpu, sizeof gpu, "%.1f", 2.0 * s_gpu / s_gpu_n);   /* a query covers one eye */
    /* Game speed over the time the game was let run: the pause menu holds it. */
    const double run = secs - s_held * 0.001;
    char game[16] = "-";
    if (run >= 1.0) snprintf(game, sizeof game, "%.0f%%", (double)(game_frames - s_game_from) / run / 60.0 * 100.0);
    snprintf(s_ring[s_at], REPORT_LINE, "%.1f min: xr %.1f fps of %.0f Hz, game %s, cpu %.1f ms, gpu %s ms, scale %.2f, tris %u, draws %u, room %s, cabinet %s%s%s%s\n",
             s_total_s / 60.0, s_n / secs, (double)psx_mod_openxr_refresh_rate(), game, s_cpu / s_n, gpu,
             (double)(s_dyn_on && s_lt_mask < 0 ? s_dyn : (float)s_gfx_scale * 0.01f), (unsigned)s_perf_tris_shown, (unsigned)s_perf_draws_shown,
             k_room_menu[s_room_style], s_cab_on ? "on" : "off", s_held > 0.0 ? ", menu open" : "", s_boot ? ", starting" : "",
             s_test ? ", light test" : "");
    s_held = 0.0; s_boot = s_test = 0;
    s_at = (s_at + 1) % REPORT_LINES; if (s_count < REPORT_LINES) s_count++;
    s_n = 0;
    if (s_report_busy) return;   /* the last write is still going: the next one has these lines too */
    report_job *j = (report_job *)malloc(sizeof *j);
    if (!j) return;
    memcpy(j->path, s_path, sizeof j->path);
    memcpy(j->prev, s_prev, sizeof j->prev);
    j->first = s_first;
    const char *info = getenv("FM573_REPORT_INFO");   /* app version, game, headset, Android (the activity) */
    size_t k = (size_t)snprintf(j->text, 2048, "Fighting Mania VR speed report. No personal data; nothing is sent anywhere.\n"
        "%.600s\nGL renderer: %s\neye size now: %d x %d, refresh %.0f Hz\ngraphics now: %.400s\nroom now: %s, cabinet %s\n\n",
        info && *info ? info : "app: ?", s_renderer, s_report_eye_w, s_report_eye_h, (double)psx_mod_openxr_refresh_rate(),
        s_gfx, k_room_menu[s_room_style], s_cab_on ? "on" : "off");
    if (k > 2000) k = 2000;
    for (int i = 0; i < s_count; i++) {
        const char *l = s_ring[(s_at - s_count + i + REPORT_LINES) % REPORT_LINES];
        const size_t len = strlen(l);
        memcpy(j->text + k, l, len);
        k += len;
    }
    if (s_lt.done) k += (size_t)snprintf(j->text + k, sizeof j->text - k, "\n%s", s_lt.summary);
    j->text[k] = 0;
    s_report_busy = 1;
    SDL_Thread *t = SDL_CreateThread(report_write, "fm_speed_report", j);
    if (t) { SDL_DetachThread(t); s_first = 0; } else { free(j); s_report_busy = 0; }
}
#endif

/* Once a frame (eye 0): this frame's interval; every half second, redraw the
 * panel's text and graph. */
static void perf_frame(double interval_ms) {
    /* The display's period: the median of the recent intervals (the
     * shortest one, used at first, let one early frame mark every normal
     * frame late: 1,118 false "late" frames in the first play log). */
    float period_ms = 11.1f;
    {
        float v[PERF_HIST];
        int n = 0;
        for (int i = 0; i < PERF_HIST; i++) if (s_perf_hist[i] > 3.0f) v[n++] = s_perf_hist[i];
        if (n >= 8) {
            for (int i = 1; i < n; i++) { float x = v[i]; int j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
            period_ms = v[n / 2];
        } else if (interval_ms > 3.0) period_ms = (float)interval_ms;
    }
    s_perf_hist[s_perf_hist_at] = (float)interval_ms;
    s_perf_hist_at = (s_perf_hist_at + 1) % PERF_HIST;
    s_perf_win_ms += interval_ms;
    s_perf_win_frames++;
    if (interval_ms > s_perf_worst) s_perf_worst = interval_ms;
    if (interval_ms > 1.5 * period_ms) {
        s_perf_late++;
        log_line("LATE frame %.1f ms (display period %.1f ms), lamps %d", interval_ms, period_ms, s_nlights);
    }
    double cpu_now = (double)s_perf_cpu_ticks * 1000.0 / (double)SDL_GetPerformanceFrequency();
    s_perf_cpu_ms += cpu_now;
    s_perf_cpu_ticks = 0;
    if (s_bench_on) {
        s_bench_t += interval_ms * 0.001;
        if (s_bench_hand < 0) { s_bench_hand = 0; s_bench_t = 0.0; log_line("BENCH start: %d hand options, then none; 6 s each", s_hand_n); }
        if (s_bench_t > 1.0) {   /* skip the first second after a switch */
            s_bench_cpu += cpu_now; s_bench_n++;
            if (interval_ms > 1.5 * period_ms) s_bench_late += 1.0;
            s_bench_tris = s_perf_tris;
        }
        if (s_bench_t >= 6.0) {
            log_line("BENCH %s: gpu %.3f ms cpu %.3f ms per frame, %u triangles per eye, %.1f late frames/s",
                     s_bench_hand < s_hand_n ? s_hand_title[s_bench_hand] : "no hands",
                     s_bench_gpu_n ? 2.0 * s_bench_gpu / s_bench_gpu_n : -1.0, s_bench_n ? s_bench_cpu / s_bench_n : -1.0,
                     (unsigned)s_bench_tris, s_bench_late / 5.0);
            s_bench_gpu = s_bench_cpu = s_bench_late = 0.0; s_bench_n = s_bench_gpu_n = 0; s_bench_t = 0.0;
            if (++s_bench_hand > s_hand_n) {
                s_bench_hand = 0;
                log_line("BENCH round %d done", ++s_bench_round);
                if (s_bench_round >= BENCH_ROUNDS) {   /* then stop: the hand chosen on the panel is back */
                    s_bench_on = 0;
                    s_bench_hand = -1;
                    log_line("BENCH finished after %d rounds; back to hand %d (%s)", s_bench_round, s_hand, s_hand_title[s_hand]);
                }
            }
        }
    }
    s_perf_lpt_shown = s_perf_tris ? s_perf_lamp_tris / (double)s_perf_tris : 0.0;
    s_perf_tris_shown = s_perf_tris;
    s_perf_draws_shown = s_perf_draws;
    s_perf_tris = 0; s_perf_lamp_tris = 0; s_perf_draws = 0;
    perf_gpu_collect();
    /* The pause menu holds the game; the start runs fast forwarded (the speed report marks both). */
    static double s_win_held_ms;
    static int s_win_boot, s_win_test, s_lt_env = -1;
    const int booting = fm_board_fast_booting();
    if (s_menu_open) s_win_held_ms += interval_ms;
    s_win_boot |= booting;
    if (s_lt_env < 0) {
        const char *v = getenv("FM573_LIGHT_TEST");
        s_lt_env = v && *v == '1';
        s_lt.on = s_lt_env;
        if (s_lt.on) log_line("LIGHT TEST asked for: starts when the game runs, the menu is shut and the headset is focused");
    }
    if (s_lt.on) {
        const char *why = booting ? "the game is starting" : s_menu_open ? "menu open" :
                          !s_focused_now ? "headset not focused" : interval_ms > 250.0 ? "a gap between frames" : NULL;
        const int m = lt_frame(&s_lt, interval_ms, why, cpu_now, s_nlights, s_gfx_scale);
        if ((m >= 0) != (s_lt_mask >= 0)) {   /* its eye size is the RENDER SCALE ceiling; then the player's again */
            const float own = s_dyn_on ? s_dyn : (float)s_gfx_scale * 0.01f;
            const float use = m >= 0 ? (float)s_gfx_scale * 0.01f : own;
            psx_mod_openxr_render_scale(use);
            log_line("LIGHT TEST %s: eye image %.0f%%", m >= 0 ? "running, dynamic resolution paused" : "stopped, the player's lights and resolution are back",
                     (double)(use * 100.0f));
        }
        s_lt_mask = m;
        s_win_test |= m >= 0;
    }
    if (s_perf_win_ms < 500.0 || !s_perf_win_frames) return;
#if FM_GFX_QUEST && !defined(_WIN32)
    report_window(s_perf_win_ms, s_perf_win_frames, s_perf_cpu_ms, s_perf_gpu_ms, s_perf_gpu_frames, s_game_frames,
                  s_win_held_ms, s_win_boot, s_win_test);
#endif
    s_win_held_ms = 0.0;
    s_win_boot = s_win_test = 0;
    char line[64];
    double avg = s_perf_win_ms / s_perf_win_frames, secs = s_perf_win_ms * 0.001;
    uint32_t gf = s_game_frames;
    memset(s_perf_px, 0, sizeof s_perf_px);
    perf_rect(0, 0, PERF_W, PERF_H, 6, 8, 16);
    perf_rect(0, 0, PERF_W, 2, 60, 70, 110);
    snprintf(line, sizeof line, "XR %5.1f FPS %5.1f MS", 1000.0 / avg, avg);
    perf_text(6, 6, line, 2, 230, 240, 255);
    int late_per_s = (int)((double)s_perf_late / secs + 0.5);
    snprintf(line, sizeof line, "LATE %d/S WORST %.1f", late_per_s, s_perf_worst);
    perf_text(6, 24, line, 2, late_per_s ? 255 : 120, late_per_s ? 110 : 230, late_per_s ? 90 : 120);
    double gpu = s_perf_gpu_frames ? 2.0 * s_perf_gpu_ms / s_perf_gpu_frames : -1.0;   /* a query covers one eye */
    if (gpu >= 0.0) snprintf(line, sizeof line, "CPU %.1f GPU %.1f MS", s_perf_cpu_ms / s_perf_win_frames, gpu);
    else snprintf(line, sizeof line, "CPU %.1f MS GPU --", s_perf_cpu_ms / s_perf_win_frames);
    perf_text(6, 42, line, 2, 230, 240, 255);
    snprintf(line, sizeof line, "SPEED %.0f%%", (double)(gf - s_game_frames_seen) / secs / 60.0 * 100.0);
    perf_text(6, 60, line, 2, 230, 240, 255);
    if (s_ab_mode >= 0) {   /* the A/B mode; touch the screen to switch */
        snprintf(line, sizeof line, "AB %s%s", s_ab_mode ? "OLD" : "FIX", s_ab_period > 0.0f ? " AUTO" : "");
        perf_text(6 + 12 * 12, 60, line, 2, s_ab_mode ? 255 : 90, s_ab_mode ? 170 : 230, s_ab_mode ? 60 : 120);
    }
    snprintf(line, sizeof line, "TRIS %uK DR %u LAMPS %d", (unsigned)((s_perf_tris_shown + 500) / 1000), (unsigned)s_perf_draws_shown, s_nlights);
    perf_text(6, 78, line, 2, 230, 240, 255);
    /* Graph: the last 128 frame times; the line is one display period. */
    int gx = 6, gy = 98, gh = 56, gw = PERF_W - 12;
    perf_rect(gx, gy, gx + gw, gy + gh, 14, 16, 28);
    float top = 2.5f * period_ms;
    for (int i = 0; i < PERF_HIST; i++) {
        float v = s_perf_hist[(s_perf_hist_at + i) % PERF_HIST];
        if (v <= 0.0f) continue;
        int hgt = (int)((v > top ? top : v) / top * (float)gh);
        uint8_t r = 60, g = 220, b = 90;
        if (v > 1.2f * period_ms) { r = 240; g = 200; b = 60; }
        if (v > 1.5f * period_ms) { r = 255; g = 70; b = 60; }
        int x0 = gx + i * gw / PERF_HIST, x1 = gx + (i + 1) * gw / PERF_HIST;
        perf_rect(x0, gy + gh - hgt, x1 > x0 + 1 ? x1 - 1 : x1, gy + gh, r, g, b);
    }
    int ly = gy + gh - (int)(period_ms / top * (float)gh);
    perf_rect(gx, ly, gx + gw, ly + 1, 200, 200, 220);
    if (s_lt.on) {   /* the light test, in the empty top of the graph */
        if (s_lt.done) snprintf(line, sizeof line, "LIGHT TEST DONE");
        else if (s_lt.running) snprintf(line, sizeof line, "LIGHT TEST %d/%d %c", s_lt.round + 1, LT_ROUNDS, 'A' + s_lt.state);
        else snprintf(line, sizeof line, "LIGHT TEST WAITING");
        perf_rect(gx, gy, gx + gw, gy + 18, 6, 8, 16);
        perf_text(gx, gy + 2, line, 2, 255, 220, 120);
    }
    if (!s_perf_tex) {
        glGenTextures(1, &s_perf_tex);
        glBindTexture(GL_TEXTURE_2D, s_perf_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, PERF_W, PERF_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, s_perf_px);
    } else {
        glBindTexture(GL_TEXTURE_2D, s_perf_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, PERF_W, PERF_H, GL_RGBA, GL_UNSIGNED_BYTE, s_perf_px);
    }
    {
        float emu_worst = s_emu_worst_ms;
        s_emu_worst_ms = 0.0f;
        log_line("PERF xr %.1f fps %.2f ms late %d worst %.1f ms cpu %.2f gpu %.2f ms game %.1f fps emu_gap %.1f ms emu_stalls %u tris %u lamps %d lpt %.1f scr %.2f ms sw %d hand %d ab %s res %.2f hz %.0f draws %u",
                 1000.0 / avg, avg, s_perf_late, s_perf_worst, s_perf_cpu_ms / s_perf_win_frames, gpu,
                 (double)(gf - s_game_frames_seen) / secs, (double)emu_worst, (unsigned)s_emu_stalls,
                 (unsigned)s_perf_tris_shown, s_nlights, s_perf_lpt_shown,
                 (double)s_perf_light_ticks * 1000.0 / (double)SDL_GetPerformanceFrequency() / (s_perf_win_frames > 0 ? s_perf_win_frames : 1), s_sweep_stage, s_bench_hand >= 0 ? s_bench_hand : s_hand,
                 s_ab_mode < 0 ? "-" : s_ab_mode ? "old" : "fix", (double)(s_dyn_on ? s_dyn : (float)s_gfx_scale * 0.01f), (double)psx_mod_openxr_refresh_rate(),
                 (unsigned)s_perf_draws_shown);
        fflush(stdout); fflush(stderr);   /* so the console capture (play_vr_test.bat) keeps up */
    }
    s_game_frames_seen = gf;
    s_perf_win_ms = s_perf_cpu_ms = s_perf_gpu_ms = s_perf_worst = 0.0; s_perf_light_ticks = 0;
    s_perf_win_frames = s_perf_late = s_perf_gpu_frames = 0;
}

/* ------------------------------------------------------------ plate labels */
/* Small lit labels on the plates, drawn once with the monitor's font. */
#define LABEL_W 80
#define LABEL_H 16
#define LABEL_LINES_MAX 2
static GLuint s_label_tex[LABEL_N];
static int s_label_lines[LABEL_N];

static void labels_make(void) {
    /* A '\n' makes a two-line label (the pad lamp and blacklight sliders, 2026-11-22). */
    static const char *const text[LABEL_N] = { "SCREEN", "CRT", "GLOW", "AUTO", "GOOD", "COMBO", "DEPTH", "CABINET", "PADS",
                                               "PAD\nLAMPS", "BLACK\nLIGHT", "FLOOR\nADJUST" };
    static uint8_t px[LABEL_W * LABEL_H * LABEL_LINES_MAX * 4];
    for (int i = 0; i < LABEL_N; i++) {
        char line[LABEL_LINES_MAX][16];
        int lines = 0;
        for (const char *s = text[i]; *s && lines < LABEL_LINES_MAX; lines++) {
            size_t len = strcspn(s, "\n");
            if (len > sizeof line[0] - 1) len = sizeof line[0] - 1;
            memcpy(line[lines], s, len); line[lines][len] = 0;
            s += len; if (*s == '\n') s++;
        }
        if (!lines) { line[0][0] = 0; lines = 1; }
        s_label_lines[i] = lines;
        int h = LABEL_H * lines;
        memset(px, 0, sizeof px);
        s_txt_px = px; s_txt_w = LABEL_W; s_txt_h = h;
        perf_rect(0, 0, LABEL_W, h, 10, 10, 14);
        for (int l = 0; l < lines; l++)
            perf_text((LABEL_W - (int)strlen(line[l]) * 12 + 2) / 2, 1 + LABEL_H * l, line[l], 2, 235, 235, 220);
        s_txt_px = s_perf_px; s_txt_w = PERF_W; s_txt_h = PERF_H;
        glGenTextures(1, &s_label_tex[i]);
        glBindTexture(GL_TEXTURE_2D, s_label_tex[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, LABEL_W, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
}

static void label_draw(int which, float x, float y) {
    if (!s_label_tex[0]) labels_make();
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_label_tex[which]);
    draw_box_in(s_plate[plate_at(x)], x, y, -(SLIDER_DEPTH - 0.0015f), 0.095f, 0.019f * (float)s_label_lines[which], 0.001f, 0.8f, 0.8f, 0.8f, 1);
}

/* ----------------------------------------------------------- picture panel */
/* The far-right plate: three buttons, each stepping one setting of the
 * picture through its three values (dots under the button show which):
 * SCREEN (monitor / big / close / floating / projector: five dots), CRT (off
 * / subtle / strong), GLOW (off / soft / full). Saved. */
static int s_pp_held[2] = { -1, -1 };   /* per glove: the button it holds down */
#define PP_BUTTONS 4
static const float k_pp_y[PP_BUTTONS] = { PICPANEL_ROW0_Y, PICPANEL_ROW1_Y, PICPANEL_ROW2_Y, PICPANEL_ROW3_Y };

static void picture_panel_update(const mat4 glove[2], const int glove_ok[2]) {
    const float bz = -(SLIDER_DEPTH - 0.012f);
    for (int hnd = 0; hnd < 2; hnd++) {
        if (!glove_ok[hnd] || s_fit || !plate_open(2)) { s_pp_held[hnd] = -1; continue; }
        float d[PP_BUTTONS];
        int k = 0;
        for (int i = 0; i < PP_BUTTONS; i++) {
            d[i] = hand_reach(hnd, &glove[hnd], &s_plate[2], PICPANEL_X, k_pp_y[i], bz, -1e9f);
            if (d[i] < d[k]) k = i;
        }
        if (s_pp_held[hnd] >= 0) {
            if (d[s_pp_held[hnd]] > GLOVE_BALL_R + 0.035f) s_pp_held[hnd] = -1;   /* let go: lift clear */
            continue;
        }
        if (d[k] < GLOVE_BALL_R + 0.008f && s_pp_held[1 - hnd] != k) {
            static const char *const what[PP_BUTTONS] = { "SCREEN", "CRT", "GLOW", "CABINET" };
            int *v = k == 0 ? &s_screen_mode : k == 1 ? &s_crt : k == 2 ? &s_glow : &s_cab_on;
            s_pp_held[hnd] = k;
            *v = (*v + 1) % (k == 0 ? SCREEN_MODES : k == 3 ? 2 : 3);
            if (k == 0) s_cab_on = s_screen_mode < SCREEN_BARE;   /* a new screen place brings its usual cabinet; CABINET overrides */
            log_line("PICTURE %s %d", what[k], *v);
            printf("[fm_vr] picture: %s %d\n", what[k], *v);
            buzz((uint32_t)hnd, 0.8f, 45u);
            fm_sfx_play(FM_SFX_CLICK, 0.8f, 0.8f);
            settings_save();
        }
    }
}

static void picture_panel_draw(void) {
    const float x = PICPANEL_X, zf = -SLIDER_DEPTH;
    static const float col[PP_BUTTONS][3] = { { 0.25f, 0.65f, 1.00f }, { 0.35f, 0.95f, 0.45f }, { 1.00f, 0.70f, 0.20f }, { 0.85f, 0.85f, 0.90f } };
    for (int i = 0; i < PP_BUTTONS; i++) {
        int v = i == 0 ? s_screen_mode : i == 1 ? s_crt : i == 2 ? s_glow : s_cab_on;
        int held = s_pp_held[0] == i || s_pp_held[1] == i;
        float g = held ? 1.0f : 0.40f;
        draw_mesh(&s_cyl, m_mul(s_plate[2], m_mul(m_translate(x, k_pp_y[i], zf), m_scale(0.027f, 0.027f, held ? 0.006f : 0.014f))),
                  col[i][0] * g, col[i][1] * g, col[i][2] * g, 2);
        const int nd = i == 0 ? SCREEN_MODES : i == 3 ? 2 : 3;
        for (int d = 0; d < nd; d++) {
            float k = d == v ? 1.0f : 0.15f;
            draw_box_in(s_plate[2], x + (nd > 5 ? 0.015f : 0.018f) * ((float)d - 0.5f * (float)(nd - 1)), k_pp_y[i] - 0.040f, zf + 0.001f, 0.009f, 0.009f, 0.002f,
                        col[i][0] * k, col[i][1] * k, col[i][2] * k, 2);
        }
        label_draw(i == 3 ? LABEL_CAB : i, x, k_pp_y[i] + 0.041f);
    }
}

/* ------------------------------------------------------- the screen's light */
/* Once per frame (eye 0) the picture is averaged into SCR_ZX x SCR_ZY
 * zones on the graphics card (shader mode 12) and read back through a pixel
 * buffer one frame later, so nothing waits. lights_update() turns the zones
 * into lamps. The colours are eased so a flashing picture does not strobe
 * the room. Leaves the eye's framebuffer bound and its viewport set. */
#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER 0x88EB
#endif
#ifndef GL_STREAM_READ
#define GL_STREAM_READ 0x88E1
#endif
#ifndef GL_MAP_READ_BIT
#define GL_MAP_READ_BIT 0x0001
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
static GLuint s_scr_fbo, s_scr_tex, s_scr_pbo[2];
static int s_scr_pending[2], s_scr_at;

/* The carpet baked once (2026-11-24, session 2): with the cabinet off the
 * floor fills much of the view, and its pattern (two 3 x 3 scatter() loops per
 * pixel, mode 4) was the room's big cost on the Quest. The same pattern
 * functions draw it once into a 2048 x 2048 mipmapped texture over the floor
 * (5 x 4.9 m, ~2.4 mm a texel; the fibre grain is 4.5 mm): rgb = the dyes,
 * a = the fibre tone. Mode 4 then reads it; light and blacklight stay live.
 * FM573_VR_CARPET_TEX=0: the procedural carpet. Default on Android. */
#if defined(__ANDROID__)
static int s_carpet_want = 1;
#else
static int s_carpet_want = 0;
#endif
static int s_carpet_state;            /* 0 not tried, 1 ready, -1 failed / off */
static GLuint s_carpet_tex;
#define CARPET_TEX 2048
static void carpet_bind(void) {
    if (u_carpet_r < 0) return;
    if (s_carpet_state != 1) { p_glUniform4f(u_carpet_r, 0, 0, 0, 0); return; }
    p_glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, s_carpet_tex);
    p_glActiveTexture(GL_TEXTURE0);
    p_glUniform4f(u_carpet_r, -ROOM_HALF_W, -ROOM_BACK, 1.0f / (2.0f * ROOM_HALF_W), 1.0f / (ROOM_BACK + ROOM_FRONT));
}
static void carpet_bake(const PSXModOpenXRSceneEye *e) {
    if (s_carpet_state) return;
    s_carpet_state = -1;
    { const char *c = getenv("FM573_VR_CARPET_TEX"); if (c && *c) s_carpet_want = *c != '0'; }
    if (!s_carpet_want || !p_glGenFramebuffers || !p_glFramebufferTexture2D || !p_glGenerateMipmap) return;
    const uint64_t t0 = SDL_GetPerformanceCounter();
    /* The pattern functions, cut from the main shader so the bake is the same carpet. */
    const char *a = strstr(k_fs, "float h1(vec2 p)"), *b = strstr(k_fs, "vec3 dot_colour(");
    if (!a || !b || b <= a) return;
    static char fs[8192];
    int n = snprintf(fs, sizeof fs, "#version 330 core\nin vec2 v_p; out vec4 o;\n%.*s"
        "void main(){ vec2 p = v_p; float fib = 0.75 + 0.5 * h1(floor(p * 220.0));\n"
        "  vec3 dye = max(scatter(p, 0.42, 0.85, 0.011), scatter(p + 7.7, 0.19, 0.70, 0.007) * 0.85);\n"
        "  o = vec4(clamp(dye, 0.0, 1.0), (fib - 0.75) / 0.5); }\n", (int)(b - a), a);
    if (n <= 0 || n >= (int)sizeof fs) return;
    static const char *vs =
        "#version 330 core\n"
        "uniform vec4 u_r; out vec2 v_p;\n"
        "void main(){ vec2 q = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);\n"
        "  v_p = u_r.xy + (q * 0.5 + 0.5) * u_r.zw; gl_Position = vec4(q, 0.0, 1.0); }\n";
    GLuint sv = compile(GL_VERTEX_SHADER, vs), sf = compile(GL_FRAGMENT_SHADER, fs);
    if (!sv || !sf) { printf("[fm_vr] carpet bake: shader failed, procedural carpet\n"); return; }
    GLuint prog = p_glCreateProgram();
    p_glAttachShader(prog, sv); p_glAttachShader(prog, sf);
    p_glLinkProgram(prog);
    p_glDeleteShader(sv); p_glDeleteShader(sf);
    GLint ok = 0;
    p_glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { printf("[fm_vr] carpet bake: link failed, procedural carpet\n"); return; }
    glGenTextures(1, &s_carpet_tex);
    glBindTexture(GL_TEXTURE_2D, s_carpet_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, CARPET_TEX, CARPET_TEX, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, 4.0f);
    (void)glGetError();   /* anisotropy is an extension: ignore it if refused */
    GLuint fbo = 0, vao = 0;
    p_glGenFramebuffers(1, &fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_carpet_tex, 0);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    glViewport(0, 0, CARPET_TEX, CARPET_TEX);
    p_glUseProgram(prog);
    p_glUniform4f(p_glGetUniformLocation(prog, "u_r"), -ROOM_HALF_W, -ROOM_BACK, 2.0f * ROOM_HALF_W, ROOM_BACK + ROOM_FRONT);
    p_glGenVertexArrays(1, &vao);
    p_glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    p_glBindVertexArray(0);
    p_glGenerateMipmap(GL_TEXTURE_2D);
    p_glBindFramebuffer(GL_FRAMEBUFFER, e->framebuffer);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glViewport(0, 0, (GLsizei)e->width, (GLsizei)e->height);
    p_glUseProgram(s_prog);
    s_carpet_state = glGetError() == GL_NO_ERROR ? 1 : -1;
    {   /* the bake's own objects: it can run again after PLAIN or VOID */
        PFNGLDELETEPROGRAMPROC del_prog = (PFNGLDELETEPROGRAMPROC)SDL_GL_GetProcAddress("glDeleteProgram");
        PFNGLDELETEFRAMEBUFFERSPROC del_fbo = (PFNGLDELETEFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glDeleteFramebuffers");
        if (del_prog) del_prog(prog);
        if (del_fbo) del_fbo(1, &fbo);
        if (p_glDeleteVertexArrays) p_glDeleteVertexArrays(1, &vao);
    }
    printf("[fm_vr] carpet baked into a %d x %d texture in %.0f ms%s\n", CARPET_TEX, CARPET_TEX,
           (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency(),
           s_carpet_state == 1 ? "" : " (GL error: procedural carpet)");
    log_line("CARPET %s", s_carpet_state == 1 ? "baked into a texture" : "bake failed, procedural");
}

/* FM573_VR_SCRRING: four buffers, each with a fence; a buffer is mapped only
 * once its fence has signalled (polled, zero timeout), so the CPU never waits
 * for the GPU. Nothing ready: the lamps keep their colours; all four still
 * busy: no new read this frame. */
#define SCR_RING 4
static GLuint s_ring_pbo[SCR_RING];
static GLsync s_ring_fence[SCR_RING];
static int s_ring_tail, s_ring_n;   /* oldest pending, how many pending */
static void scr_ring_drop(void) {
    if (!s_ring_pbo[0]) return;
    for (int i = 0; i < SCR_RING; i++) {
        if (s_ring_fence[i]) p_glDeleteSync(s_ring_fence[i]);
        s_ring_fence[i] = 0;
    }
    if (p_glDeleteBuffers) p_glDeleteBuffers(SCR_RING, s_ring_pbo);
    memset(s_ring_pbo, 0, sizeof s_ring_pbo);
    s_ring_tail = s_ring_n = 0;
}
static void screen_light_update(const PSXModOpenXRSceneEye *e, float dt) {
    float want[SCR_ZX * SCR_ZY][3];
    int fresh = 0;
    if (s_glow <= 0 || !e->game_texture || !p_glGenFramebuffers || !p_glFramebufferTexture2D || !p_glMapBufferRange || !p_glUnmapBuffer) {
        if (s_glow <= 0) { s_scr_have = 0; scr_ring_drop(); }
        return;
    }
    const int ring = s_opt_scrring && p_glFenceSync && p_glClientWaitSync && p_glDeleteSync;
    if (!ring) scr_ring_drop();
    if (!s_scr_fbo) {
        glGenTextures(1, &s_scr_tex);
        glBindTexture(GL_TEXTURE_2D, s_scr_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SCR_ZX, SCR_ZY, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        p_glGenFramebuffers(1, &s_scr_fbo);
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_scr_fbo);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_scr_tex, 0);
        p_glGenBuffers(2, s_scr_pbo);
        for (int i = 0; i < 2; i++) {
            p_glBindBuffer(GL_PIXEL_PACK_BUFFER, s_scr_pbo[i]);
            p_glBufferData(GL_PIXEL_PACK_BUFFER, SCR_ZX * SCR_ZY * 4, NULL, GL_STREAM_READ);
        }
        p_glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    /* Last frame's zones, if they were asked for. */
    int prev = 1 - s_scr_at;
    GLuint from = s_scr_pending[prev] ? s_scr_pbo[prev] : 0;
    if (ring) {
        if (!s_ring_pbo[0]) {
            p_glGenBuffers(SCR_RING, s_ring_pbo);
            for (int i = 0; i < SCR_RING; i++) {
                p_glBindBuffer(GL_PIXEL_PACK_BUFFER, s_ring_pbo[i]);
                p_glBufferData(GL_PIXEL_PACK_BUFFER, SCR_ZX * SCR_ZY * 4, NULL, GL_STREAM_READ);
            }
            p_glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        }
        from = 0;
        s_scr_pending[0] = s_scr_pending[1] = 0;
        while (s_ring_n > 0) {   /* the newest of those that have arrived */
            const GLenum w = p_glClientWaitSync(s_ring_fence[s_ring_tail], 0, 0);
            if (w != GL_ALREADY_SIGNALED && w != GL_CONDITION_SATISFIED) {
                if (w == GL_WAIT_FAILED) { scr_ring_drop(); from = 0; }   /* its buffers are gone */
                break;
            }
            p_glDeleteSync(s_ring_fence[s_ring_tail]);
            s_ring_fence[s_ring_tail] = 0;
            from = s_ring_pbo[s_ring_tail];
            s_ring_tail = (s_ring_tail + 1) % SCR_RING;
            s_ring_n--;
        }
    }
    if (from) {
        p_glBindBuffer(GL_PIXEL_PACK_BUFFER, from);
        const uint8_t *px = (const uint8_t *)p_glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, SCR_ZX * SCR_ZY * 4, GL_MAP_READ_BIT);
        if (px) {
            /* The lamp's colour: the zone's average, bright parts counting
             * for more (display values to light), times the strength. */
            const float gain = s_glow > 1 ? 1.5f : 0.75f;
            for (int z = 0; z < SCR_ZX * SCR_ZY; z++)
                for (int c = 0; c < 3; c++) want[z][c] = gain * powf((float)px[z * 4 + c] / 255.0f, 1.6f);
            fresh = 1;
            p_glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        }
        s_scr_pending[prev] = 0;
    }
    if (ring && (!s_ring_pbo[0] || s_ring_n >= SCR_RING)) { p_glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); goto ease; }
    /* This frame's zones: draw, then ask for them (read next frame). */
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_scr_fbo);
    glViewport(0, 0, SCR_ZX, SCR_ZY);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, e->game_texture);
    {
        mat4 full = m_scale(4.0f, 4.0f, 0.0f);   /* any face of the cube covers the target; the shader goes by pixel */
        p_glUniform1i(u_linear, 0);
        p_glUniform2f(u_dots, (float)SCR_ZX, (float)SCR_ZY);
        p_glBindVertexArray(s_cube.vao);
        p_glUniformMatrix4fv(u_mvp, 1, GL_FALSE, full.m);
        p_glUniformMatrix4fv(u_model, 1, GL_FALSE, full.m);
        p_glUniform4f(u_color, 1, 1, 1, 1);
        p_glUniform1i(u_mode, 12);
        glDrawArrays(GL_TRIANGLES, 0, s_cube.count);
        p_glUniform1i(u_linear, e->linear_target ? 1 : 0);
    }
    const int slot = (s_ring_tail + s_ring_n) % SCR_RING;
    p_glBindBuffer(GL_PIXEL_PACK_BUFFER, ring ? s_ring_pbo[slot] : s_scr_pbo[s_scr_at]);
    glReadPixels(0, 0, SCR_ZX, SCR_ZY, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    if (ring) {
        s_ring_fence[slot] = p_glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        if (s_ring_fence[slot]) s_ring_n++;
    } else {
        s_scr_pending[s_scr_at] = 1;
        s_scr_at = prev;
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, e->framebuffer);
    glViewport(0, 0, (GLsizei)e->width, (GLsizei)e->height);
    glEnable(GL_DEPTH_TEST);
ease:
    if (!fresh) return;
    if (!s_scr_have) dt = 1e9f;   /* the first time: straight to it */
    s_scr_have = 1;
    if (dt > 0.1f && dt < 1e8f) dt = 0.1f;
    for (int z = 0; z < SCR_ZX * SCR_ZY; z++)
        for (int c = 0; c < 3; c++) {
            float tau = want[z][c] > s_scr_light[z][c] ? 0.05f : 0.11f;
            s_scr_light[z][c] += (want[z][c] - s_scr_light[z][c]) * (1.0f - expf(-dt / tau));
        }
}

/* ---------------------------------------------------------------- pop-out */
/* The textures each sprite comes from, found in the sprite census
 * (tools/gpu_census.py, docs/handoff.md 2026-11-21 22:37 and 22:48):
 *   GOOD!  page (384,0) texels (96,216)-(175,255)
 *   BAD!   page (384,0) texels (176,176)-(255,215)
 *   combo digits: palette (448,239), page (448,0) row v 172-211 and one on
 *          page (384,0) at (176,0)-(199,39)
 *   COMBO label: page (384,0) (32,240)-(79,255) */
static void pop_rules_apply(void) {
    PSXModSpriteRule r[8];
    int n = 0;
    memset(r, 0, sizeof r);
    #define POP_RULE(px, py, a, b, c, d, cx, cy, lay, on) \
        do { if (on) { r[n].page_x = px; r[n].page_y = py; r[n].u0 = a; r[n].v0 = b; r[n].u1 = c; r[n].v1 = d; \
             r[n].clut_x = cx; r[n].clut_y = cy; r[n].ot0 = -1; r[n].ot1 = -1; r[n].y_max = -1; \
             r[n].layer = lay; r[n].hide = (uint8_t)((on) == 2); n++; } } while (0)
    /* The judgement labels OK!, BAD!, GOOD! and MISS share one block of page (384,0). */
    POP_RULE(384, 0, 96, 176, 255, 255, -1, -1, POP_LAYER_JUDGE, s_pop_good);
    /* Combo digits: the game swaps digits into free texture slots as they are
     * needed (only six were in the census, one of them on another page), so
     * they are known by their palette, which nothing else uses. */
    POP_RULE(PSX_MOD_SPRITE_ANY_PAGE, 0, 0, 0, 255, 255, 448, 239, POP_LAYER_COMBO, s_pop_combo);
    POP_RULE(384, 0, 32, 240, 79, 255, -1, -1, POP_LAYER_COMBO, s_pop_combo);
    /* CREDIT / coin text along the bottom (8 x 8 font, page (320,256), the
     * last ranks 1021-1023): left in the picture, the back layer, always. */
    if (s_pop_depth > 0) {
        POP_RULE(320, 256, 0, 0, 255, 255, -1, -1, POP_LAYER_KEEP, 1);
        r[n - 1].ot0 = 1021; r[n - 1].ot1 = 1023;
    }
    /* The general depth rule: everything else the game draws, on every
     * screen, except the frame's backmost layer, which stays in the picture
     * (the picture is the backmost layer anyway). */
    if (s_pop_depth > 0) {
        POP_RULE(PSX_MOD_SPRITE_ANY_PAGE, 0, 0, 0, 255, 255, -1, -1, POP_LAYER_GENERAL, 2);
        r[n - 1].keep_base = 1;
    }
    #undef POP_RULE
    if (!psx_mod_sprite_rules(r, n)) log_line("POP rules refused");
}

#define POP_MAX 1024
#define POP_SPECIAL_MAX 32
#define POP_ATLAS 2048
static PSXModSprite s_pop[POP_MAX];
static uint8_t s_pop_pool[PSX_MOD_SPRITE_POOL * 4u];
static int s_pop_n;
static uint32_t s_pop_seq = 0xFFFFFFFFu;
static GLuint s_spec_tex[POP_SPECIAL_MAX];   /* GOOD!/COMBO pieces, one texture each */
static int s_spec_idx[POP_MAX];              /* s_pop index -> texture, -1 none */
static GLuint s_atlas;                       /* everything on the general layers, packed */
static uint8_t s_atlas_px[POP_ATLAS * POP_ATLAS * 4];
static int s_atlas_xy[POP_MAX][2];           /* each textured draw's place in the atlas (-1: did not fit) */
static fm_mesh s_layer_mesh;
#define POP_LAYER_RUNS 1024
static struct { int first, count, blend; } s_layer_run[POP_LAYER_RUNS];
static int s_layer_nrun;
static int s_layer_count;                    /* layers on screen (for the log and the cap) */
static int s_layers_dirty = 1;               /* the layers need working out again (pop_layers_compute) */

/* Eye 0: take the game's newest draws; the special ones into their own
 * textures (flipped so the art's top row is at the texture's top), the rest
 * packed into one atlas. */
static void pop_update(void) {
    static int s_applied;
    if (!s_applied) { s_applied = 1; pop_rules_apply(); }
    uint32_t seq = 0;
    psx_mod_sprite_frame(NULL, 0, NULL, 0, &seq);
    if (seq == s_pop_seq) return;
    s_pop_n = psx_mod_sprite_frame(s_pop, POP_MAX, s_pop_pool, PSX_MOD_SPRITE_POOL, &s_pop_seq);
    s_layers_dirty = 1;
    static uint8_t flip[PSX_MOD_SPRITE_MAX_W * PSX_MOD_SPRITE_MAX_H * 4];
    int ns = 0, ax = 0, ay = 0, shelf = 0;
    for (int i = 0; i < s_pop_n; i++) {
        const PSXModSprite *sp = &s_pop[i];
        s_spec_idx[i] = -1;
        s_atlas_xy[i][0] = s_atlas_xy[i][1] = -1;
        if (!(sp->flags & PSX_MOD_SPRITE_TEXTURED) || !sp->w || !sp->h) continue;
        const uint8_t *src = s_pop_pool + (size_t)sp->pix * 4u;
        const size_t row = (size_t)sp->w * 4;
        if (sp->layer == POP_LAYER_JUDGE || sp->layer == POP_LAYER_COMBO) {
            if (ns >= POP_SPECIAL_MAX) continue;
            if (!s_spec_tex[ns]) {
                glGenTextures(1, &s_spec_tex[ns]);
                glBindTexture(GL_TEXTURE_2D, s_spec_tex[ns]);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
            }
            for (int y = 0; y < sp->h; y++) memcpy(flip + (size_t)(sp->h - 1 - y) * row, src + (size_t)y * row, row);
            glBindTexture(GL_TEXTURE_2D, s_spec_tex[ns]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sp->w, sp->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, flip);
            s_spec_idx[i] = ns++;
            if (sp->layer == POP_LAYER_JUDGE ? s_pop_good != 1 : s_pop_combo != 1) continue;
            /* copy mode: also drawn on its general layer below (falls through) */
        }
        /* Shelf packing, a texel of gap between neighbours. */
        if (ax + sp->w > POP_ATLAS) { ax = 0; ay += shelf + 1; shelf = 0; }
        if (ay + sp->h > POP_ATLAS) continue;
        for (int y = 0; y < sp->h; y++)
            memcpy(s_atlas_px + ((size_t)(ay + y) * POP_ATLAS + (size_t)ax) * 4, src + (size_t)y * row, row);
        s_atlas_xy[i][0] = ax; s_atlas_xy[i][1] = ay;
        ax += sp->w + 1;
        if (sp->h > shelf) shelf = sp->h;
    }
    int rows = ay + shelf;
    if (rows > 0) {
        if (!s_atlas) {
            glGenTextures(1, &s_atlas);
            glBindTexture(GL_TEXTURE_2D, s_atlas);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, POP_ATLAS, POP_ATLAS, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        }
        glBindTexture(GL_TEXTURE_2D, s_atlas);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, POP_ATLAS, rows, GL_RGBA, GL_UNSIGNED_BYTE, s_atlas_px);
    }
}

#define POP_JUDGE_M_PER_PX 0.00225f  /* GOOD! (64 px on the picture) about 0.14 m across */
#define POP_JUDGE_Z        0.004f    /* at the pads' back plates (the deck's pad plane) */
#define POP_JUDGE_CLEAR    0.012f    /* kept this far in front of a pad that is still open */
#define POP_COMBO_M_PER_PX 0.0025f   /* the combo: a digit (24 x 40 px) 6 x 10 cm */
#define POP_COMBO_BACK     0.5f      /* the combo: this share of the way from the pad plane to the screen */
/* General depth: metres between neighbouring layers (DEPTH button). Every
 * draw-order key the game uses in a frame is a layer; the backmost stays in
 * the picture, each next one a step in front. */
static const float k_pop_step[POP_DEPTH_LEVELS] = { 0.0f, 0.020f, 0.040f, 0.060f, 0.080f };
#define POP_LAYERS_MAX 16            /* more layers than this share the same total depth */

/* GOOD!, BAD!, OK!, MISS on the pads and the combo, as cards. */
static void pop_draw(void) {
    for (int i = 0; i < s_pop_n; i++) {
        const PSXModSprite *sp = &s_pop[i];
        if (s_spec_idx[i] < 0) continue;
        int nv = sp->nv;
        float x0 = sp->x[0], x1 = sp->x[0], y0 = sp->y[0], y1 = sp->y[0];
        for (int k = 1; k < nv; k++) {
            if (sp->x[k] < x0) x0 = sp->x[k];
            if (sp->x[k] > x1) x1 = sp->x[k];
            if (sp->y[k] < y0) y0 = sp->y[k];
            if (sp->y[k] > y1) y1 = sp->y[k];
        }
        const float cx = 0.5f * (x0 + x1), cy = 0.5f * (y0 + y1), w = x1 - x0, h = y1 - y0;
        if (w < 1.0f || h < 1.0f) continue;
        mat4 at;
        if (sp->layer == POP_LAYER_JUDGE) {
            if (!s_pop_good) continue;
            /* The pad: the game puts the label beside the hit pad's icon:
             * left or right half, and its row by height. Drawn straight
             * (facing the player) where the pad's centre is when fully open,
             * at the back plates; while that pad is still open it stays just
             * in front of the pad so the pad cannot bury it. */
            int pad = (cx >= 160.0f ? 3 : 0) + (cy < 139.0f ? 0 : cy < 180.0f ? 1 : 2);
            float side = pad < 3 ? 1.0f : -1.0f;
            float px = -side * (HINGE_X - PAD_GAP - PAD_LEN * 0.5f);
            float a = pad_shown(pad) * PAD_SWING;
            float front = -cosf(a) * PAD_GAP + sinf(a) * (PAD_FACE + 0.035f);   /* the open pad's nearest face */
            float z = front + POP_JUDGE_CLEAR > POP_JUDGE_Z ? front + POP_JUDGE_CLEAR : POP_JUDGE_Z;
            at = m_mul(s_deck, m_mul(m_translate(px, k_row_h[pad % 3], z),
                                     m_scale(w * POP_JUDGE_M_PER_PX, h * POP_JUDGE_M_PER_PX, 0.001f)));
        } else {
            if (!s_pop_combo) continue;
            /* Between the pads' back faces (the deck's z = 0) and the screen. */
            at = m_mul(s_deck, m_mul(m_translate((cx - 160.0f) * POP_COMBO_M_PER_PX,
                                                 k_screen[s_screen_mode].y - (cy - 120.0f) * POP_COMBO_M_PER_PX,
                                                 -POP_COMBO_BACK * k_screen[s_screen_mode].depth),
                                     m_scale(w * POP_COMBO_M_PER_PX, h * POP_COMBO_M_PER_PX, 0.001f)));
        }
        float k = (float)(sp->color[0] & 0xFF) / 128.0f;   /* the game's brightness (0x80 = as drawn) */
        if (sp->flags & PSX_MOD_SPRITE_RAW) k = 1.0f;
        k = k < 0.2f ? 0.2f : k > 1.6f ? 1.6f : k;
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s_spec_tex[s_spec_idx[i]]);
        draw_mesh(&s_card, at, k, k, k, 13);   /* a flat card: a box's thin sides smeared its edge pixels into a dotted rim */
    }
}

/* Whether a draw goes on the general layers (GOOD!/COMBO only in copy mode). */
static int pop_general(const PSXModSprite *sp) {
    return sp->layer == POP_LAYER_GENERAL ||
           (sp->layer == POP_LAYER_JUDGE && s_pop_good == 1) || (sp->layer == POP_LAYER_COMBO && s_pop_combo == 1);
}

/* Whether the textured quad p has an opaque texel at picture point (x, y)
 * (an upright sprite: corners 0 and 3 opposite, possibly mirrored). */
static int pop_opaque_at(int pi, float x, float y) {
    const PSXModSprite *p = &s_pop[pi];
    if (!(p->flags & PSX_MOD_SPRITE_TEXTURED) || p->nv != 4 || !p->w || !p->h) return 0;
    float dx = p->x[3] - p->x[0], dy = p->y[3] - p->y[0];
    if (fabsf(dx) < 1.0f || fabsf(dy) < 1.0f) return 0;
    float fx = (x - p->x[0]) / dx, fy = (y - p->y[0]) / dy;
    if (fx < 0.0f || fx >= 1.0f || fy < 0.0f || fy >= 1.0f) return 0;
    int u = (int)((p->s[0] + fx * (p->s[3] - p->s[0])) * (float)p->w);
    int v = (int)((p->t[0] + fy * (p->t[3] - p->t[0])) * (float)p->h);
    if (u < 0 || v < 0 || u >= p->w || v >= p->h) return 0;
    return s_pop_pool[((size_t)p->pix + (size_t)v * p->w + (size_t)u) * 4u + 3u] != 0;
}

/* Each general draw's layer (1 = the first in front of the picture; 0 = not
 * on the general layers). Every draw-order key is a layer, except that a
 * draw lying on a lower layer's art keeps that layer: if five points inside
 * it (its middle and four points a quarter in from its corners) all fall on
 * opaque texels of draws of one lower key, it is a part of them (a boss's
 * mouth, its eyes) and goes with them. Recomputed for each new frame and
 * when a setting changes. */
static int s_pop_layer[POP_MAX];
#define POP_PARENT_LOOKBACK 160
static void pop_layers_compute(void) {
    static uint16_t ekey[POP_MAX], keys[POP_MAX];
    int nk = 0;
    for (int i = 0; i < s_pop_n; i++) {
        const PSXModSprite *sp = &s_pop[i];
        s_pop_layer[i] = 0;
        ekey[i] = sp->key;
        if (!pop_general(sp) || sp->key == 0xFFFF) continue;
        float x0 = sp->x[0], x1 = sp->x[0], y0 = sp->y[0], y1 = sp->y[0];
        for (int k = 1; k < sp->nv; k++) {
            if (sp->x[k] < x0) x0 = sp->x[k];
            if (sp->x[k] > x1) x1 = sp->x[k];
            if (sp->y[k] < y0) y0 = sp->y[k];
            if (sp->y[k] > y1) y1 = sp->y[k];
        }
        const float qx = 0.25f * (x1 - x0), qy = 0.25f * (y1 - y0);
        const float pts[5][2] = { { 0.5f * (x0 + x1), 0.5f * (y0 + y1) }, { x0 + qx, y0 + qy }, { x1 - qx, y0 + qy },
                                  { x0 + qx, y1 - qy }, { x1 - qx, y1 - qy } };
        /* The nearest lower key whose art covers all five points. */
        int stop = i - POP_PARENT_LOOKBACK < 0 ? 0 : i - POP_PARENT_LOOKBACK;
        for (int j = i - 1; j >= stop; j--) {
            const PSXModSprite *pj = &s_pop[j];
            if (!pop_general(pj) || pj->key == 0xFFFF || pj->key >= sp->key) continue;
            const uint16_t lk = pj->key;
            int all = 1;
            for (int k = 0; k < 5 && all; k++) {
                int hit = 0;
                for (int m = j; m >= stop && !hit; m--)
                    if (s_pop[m].key == lk && pop_general(&s_pop[m])) hit = pop_opaque_at(m, pts[k][0], pts[k][1]);
                all = hit;
            }
            if (all) { ekey[i] = ekey[j]; break; }
            /* not this key: skip the rest of its draws */
            while (j > stop && s_pop[j - 1].key == lk) j--;
        }
        int found = 0;
        for (int k = 0; k < nk; k++) if (keys[k] == ekey[i]) { found = 1; break; }
        if (!found) keys[nk++] = ekey[i];
    }
    for (int a = 1; a < nk; a++) { uint16_t v = keys[a]; int b = a - 1; while (b >= 0 && keys[b] > v) { keys[b + 1] = keys[b]; b--; } keys[b + 1] = v; }
    for (int i = 0; i < s_pop_n; i++) {
        if (!pop_general(&s_pop[i]) || s_pop[i].key == 0xFFFF) continue;
        for (int k = 0; k < nk; k++) if (keys[k] == ekey[i]) { s_pop_layer[i] = k + 1; break; }
    }
    s_layer_count = nk;
    s_layers_dirty = 0;
}

/* Blend of a draw: 0 opaque, 1 average, 2 add, 3 subtract, 4 add a quarter. */
static int pop_blend(const PSXModSprite *sp) { return sp->semi ? 1 + sp->abr : 0; }

/* The general layers: every other draw of the game's frame at its own
 * depth in front of the picture, in the game's order (back to front), each
 * over its place on the picture. Drawn after the gloves without writing
 * depth: the game's own order decides what covers what among them, and the
 * scene's depth (gloves, pads, cabinet) still hides them where it is in
 * front. */
static void pop_draw_layers(void) {
    if (!s_pop_depth || !s_pop_n) return;
    const float sw = k_screen[s_screen_mode].w, sh = k_screen[s_screen_mode].h,
                sy = k_screen[s_screen_mode].y, sz = -k_screen[s_screen_mode].depth;
    const float pic_h = (float)(s_disp_lines ? s_disp_lines : 240u);
    if (s_layers_dirty) pop_layers_compute();
    const int nk = s_layer_count;
    float step = k_pop_step[s_pop_depth];
    if (nk > POP_LAYERS_MAX) step *= (float)POP_LAYERS_MAX / (float)nk;
    static float v[POP_MAX * 6 * FM_VTX];
    int nvtx = 0;
    s_layer_nrun = 0;
    const float iu = 1.0f / (float)POP_ATLAS;
    for (int i = 0; i < s_pop_n; i++) {
        const PSXModSprite *sp = &s_pop[i];
        if (!pop_general(sp)) continue;
        const int tex = (sp->flags & PSX_MOD_SPRITE_TEXTURED) != 0;
        if (tex && s_atlas_xy[i][0] < 0) continue;
        const int li = s_pop_layer[i];
        const float z = sz + 0.003f + (float)li * step;
        /* Corners on the deck; a line becomes a 1-pixel-wide quad. */
        float px[4], py[4], su[4], tv[4], col[4][3];
        int nv = sp->nv;
        for (int k = 0; k < 4; k++) {
            int j = k < nv ? k : nv - 1;
            px[k] = sp->x[j]; py[k] = sp->y[j];
            su[k] = tex ? ((float)s_atlas_xy[i][0] + sp->s[j] * (float)sp->w) * iu : -1.0f;
            tv[k] = tex ? ((float)s_atlas_xy[i][1] + sp->t[j] * (float)sp->h) * iu : -1.0f;
            uint32_t c = sp->color[j];
            float sc = tex ? ((sp->flags & PSX_MOD_SPRITE_RAW) ? 0.0f : 1.0f / 128.0f) : 1.0f / 255.0f;
            for (int ch = 0; ch < 3; ch++) col[k][ch] = sc > 0.0f ? (float)((c >> (8 * ch)) & 0xFF) * sc : 1.0f;
        }
        if (sp->flags & PSX_MOD_SPRITE_LINE) {
            float dx = px[1] - px[0], dy = py[1] - py[0], l = sqrtf(dx * dx + dy * dy);
            float nx = l > 0 ? -dy / l * 0.5f : 0.5f, ny = l > 0 ? dx / l * 0.5f : 0.0f;
            float ax = px[0], ay = py[0], bx = px[1], by = py[1];
            px[0] = ax - nx; py[0] = ay - ny; px[1] = bx - nx; py[1] = by - ny;
            px[2] = ax + nx; py[2] = ay + ny; px[3] = bx + nx; py[3] = by + ny;
            for (int ch = 0; ch < 3; ch++) { col[3][ch] = col[1][ch]; col[2][ch] = col[0][ch]; col[1][ch] = col[3][ch]; }
            nv = 4;
        }
        static const int tri[2][3] = { { 0, 1, 2 }, { 1, 2, 3 } };
        int ntri = nv == 4 ? 2 : 1;
        int blend = pop_blend(sp);
        if (s_layer_nrun == 0 || s_layer_run[s_layer_nrun - 1].blend != blend) {
            if (s_layer_nrun >= POP_LAYER_RUNS) break;
            s_layer_run[s_layer_nrun].first = nvtx; s_layer_run[s_layer_nrun].count = 0; s_layer_run[s_layer_nrun].blend = blend;
            s_layer_nrun++;
        }
        for (int t = 0; t < ntri; t++)
            for (int c3 = 0; c3 < 3; c3++) {
                int k = tri[t][c3];
                float *o = &v[(size_t)nvtx * FM_VTX];
                o[0] = (px[k] / 320.0f - 0.5f) * sw; o[1] = sy + (0.5f - py[k] / pic_h) * sh; o[2] = z;
                o[3] = 0; o[4] = 0; o[5] = 1;
                o[6] = su[k]; o[7] = tv[k];
                o[8] = col[k][0]; o[9] = col[k][1]; o[10] = col[k][2];
                nvtx++;
            }
        s_layer_run[s_layer_nrun - 1].count += ntri * 3;
    }
    if (!nvtx) return;
    if (!s_layer_mesh.vao) mesh_upload(&s_layer_mesh, NULL, 0);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_layer_mesh.vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nvtx * FM_VTX * sizeof(float)), v, GL_STREAM_DRAW);
    mat4 mvp = m_mul(s_vp, s_deck);
    p_glBindVertexArray(s_layer_mesh.vao);
    p_glUniformMatrix4fv(u_mvp, 1, GL_FALSE, mvp.m);
    p_glUniformMatrix4fv(u_model, 1, GL_FALSE, s_deck.m);
    p_glUniform1i(u_mode, 14);
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_atlas);
    glDepthMask(GL_FALSE);
    for (int r = 0; r < s_layer_nrun; r++) {
        int bl = s_layer_run[r].blend;
        float a = 1.0f;
        if (bl == 0) glDisable(GL_BLEND);
        else {
            glEnable(GL_BLEND);
            if (bl == 1) { glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); a = 0.5f; }
            else if (bl == 4) { glBlendFunc(GL_SRC_ALPHA, GL_ONE); a = 0.25f; }
            else glBlendFunc(GL_ONE, GL_ONE);
            if (bl == 3 && p_glBlendEquation) p_glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
        }
        p_glUniform4f(u_color, 1, 1, 1, a);
        glDrawArrays(GL_TRIANGLES, s_layer_run[r].first, s_layer_run[r].count);
        if (s_perf_count) s_perf_draws++;
        if (bl == 3 && p_glBlendEquation) p_glBlendEquation(GL_FUNC_ADD);
    }
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    if (s_pad_see > 0.001f) {   /* their depth too, so see-through pads drawn next stay behind a layer in front of them */
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        p_glUniform4f(u_color, 1, 1, 1, 1);
        glDrawArrays(GL_TRIANGLES, 0, nvtx);
        if (s_perf_count) s_perf_draws++;
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    if (s_perf_count) s_perf_tris += (uint32_t)nvtx / 3u;
}

/* The POP plate, far left (beyond the autoplay plate): GOOD and COMBO
 * buttons, each stepping 0 off -> 1 copy -> 2 move, and DEPTH stepping the
 * layer spacing (0 off). Dots show the setting. */
#define POP_BUTTONS 3
static int s_pop_held[2] = { -1, -1 };
static const float k_pop_y[POP_BUTTONS] = { POPPANEL_ROW0_Y, POPPANEL_ROW1_Y, POPPANEL_ROW2_Y };

static void pop_panel_update(const mat4 glove[2], const int glove_ok[2]) {
    const float bz = -(SLIDER_DEPTH - 0.012f);
    for (int hnd = 0; hnd < 2; hnd++) {
        if (!glove_ok[hnd] || s_fit || !plate_open(7)) { s_pop_held[hnd] = -1; continue; }
        float d[POP_BUTTONS];
        int k = 0;
        for (int i = 0; i < POP_BUTTONS; i++) {
            d[i] = hand_reach(hnd, &glove[hnd], &s_plate[7], POPPANEL_X, k_pop_y[i], bz, -1e9f);
            if (d[i] < d[k]) k = i;
        }
        if (s_pop_held[hnd] >= 0) {
            if (d[s_pop_held[hnd]] > GLOVE_BALL_R + 0.035f) s_pop_held[hnd] = -1;
            continue;
        }
        if (d[k] < GLOVE_BALL_R + 0.008f && s_pop_held[1 - hnd] != k) {
            s_pop_held[hnd] = k;
            if (k == 2) {
                s_pop_depth = (s_pop_depth + 1) % POP_DEPTH_LEVELS;
                log_line("POP DEPTH %d (%.0f mm between layers; 0 off), %d layers on screen", s_pop_depth,
                         (double)(k_pop_step[s_pop_depth] * 1000.0f), s_layer_count);
                printf("[fm_vr] depth layers %d\n", s_pop_depth);
            } else {
                int *v = k == 0 ? &s_pop_good : &s_pop_combo;
                *v = (*v + 1) % 3;
                log_line("POP %s %d (0 off, 1 copy, 2 move)", k == 0 ? "GOOD" : "COMBO", *v);
                printf("[fm_vr] pop-out %s %d\n", k == 0 ? "GOOD" : "COMBO", *v);
            }
            buzz((uint32_t)hnd, 0.8f, 45u);
            fm_sfx_play(FM_SFX_CLICK, 0.8f, -0.8f);
            pop_rules_apply();
            s_layers_dirty = 1;
            settings_save();
        }
    }
}

static void pop_panel_draw(void) {
    const float x = POPPANEL_X, zf = -SLIDER_DEPTH;
    static const float col[POP_BUTTONS][3] = { { 0.30f, 0.55f, 1.00f }, { 1.00f, 0.30f, 0.30f }, { 0.35f, 0.90f, 0.45f } };
    static const int dots[POP_BUTTONS] = { 3, 3, POP_DEPTH_LEVELS };
    for (int i = 0; i < POP_BUTTONS; i++) {
        int v = i == 0 ? s_pop_good : i == 1 ? s_pop_combo : s_pop_depth;
        int held = s_pop_held[0] == i || s_pop_held[1] == i;
        float g = held ? 1.0f : 0.40f;
        draw_mesh(&s_cyl, m_mul(s_plate[7], m_mul(m_translate(x, k_pop_y[i], zf), m_scale(0.030f, 0.030f, held ? 0.006f : 0.014f))),
                  col[i][0] * g, col[i][1] * g, col[i][2] * g, 2);
        const float gap = dots[i] > 3 ? 0.013f : 0.018f;
        for (int d = 0; d < dots[i]; d++) {
            float kk = d == v ? 1.0f : 0.15f;
            draw_box_in(s_plate[7], x + gap * ((float)d - 0.5f * (float)(dots[i] - 1)), k_pop_y[i] - 0.048f, zf + 0.001f,
                        0.009f, 0.009f, 0.002f, col[i][0] * kk, col[i][1] * kk, col[i][2] * kk, 2);
        }
        label_draw(i == 0 ? LABEL_GOOD : i == 1 ? LABEL_COMBO : LABEL_DEPTH, x, k_pop_y[i] + 0.050f);
    }
}

/* -------------------------------------------------------------- pause menu */
/* The left Menu button opens (and closes) a menu in front of the player and
 * pauses the game (fm_vr_poll holds the emulation thread with psx_mod_hold;
 * the headset keeps drawing). Either thumbstick up/down chooses a line and
 * left/right changes its value; A (or X) opens a page or does a line's action;
 * B goes back, or closes the menu from the first page. Every option of the 3D
 * plates is here, plus the settings that were only environment variables;
 * all are saved in vr_settings.txt as they change (an env variable still
 * overrides the saved value for one run). */
enum { MP_MAIN, MP_PICTURE, MP_POP, MP_ROOM, MP_HANDS, MP_PADS, MP_SOUND, MP_PLACE, MP_GAME, MP_TEST, MP_GRAPHICS, MP_LIGHTS, MP_N };
enum {
    MI_END = -1,
    MI_RESUME, MI_GO_PICTURE, MI_GO_POP, MI_GO_ROOM, MI_GO_HANDS, MI_GO_PADS, MI_GO_SOUND, MI_GO_PLACE, MI_GO_GAME, MI_GO_TEST, MI_GO_GRAPHICS, MI_GO_LIGHTS,   /* the GO ids in the pages' order */
    MI_PRESET, MI_RSCALE, MI_SCALE_FLOOR, MI_PAD_DETAIL, MI_LIGHTING, MI_SPEED_FIX, MI_WINDOW, MI_GAME_RES,
    MI_XL_ALL, MI_XL_MARQUEE, MI_XL_TOPPER, MI_XL_BUTTONS, MI_XL_HAND, MI_XL_TV,   /* the last five in the XL_ bits' order */
    MI_SCREEN, MI_CRT, MI_GLOW, MI_CABINET,
    MI_POP_GOOD, MI_POP_COMBO, MI_POP_DEPTH,
    MI_ROOM, MI_LIGHT, MI_BLACKLIGHT, MI_TOPPER, MI_CARD, MI_MQ_LIGHT, MI_DOT,
    MI_HAND, MI_GLOVE_FIT, MI_CORDS, MI_CORD_LEN,
    MI_LAMP, MI_PAD_SEE, MI_PAD_FLEX, MI_PAD_SNAP, MI_PAD_SPEED,
    MI_HAPTICS, MI_SFX, MI_SUCCESS,
    MI_RECENTRE, MI_STAND, MI_EYE, MI_FLOOR, MI_HEADSET_FLOOR, MI_PLATE_R, MI_PLATE_A, MI_UNFOLD,
    MI_PERF, MI_AUTOPLAY, MI_AUTO_LO, MI_AUTO_HI, MI_SKIP, MI_VSYNC, MI_MARK,
    MI_FREE_PLAY, MI_COIN, MI_SERVICE, MI_REFRESH, MI_SWITCH_GAME
#if defined(__ANDROID__)
    , MI_MAME_FOLDER   /* the Quest: choose the folder with the MAME files (MameFolderActivity) */
#endif
};
#define MENU_ROWS 12
static const char *const k_mp_title[MP_N] = {
    "PAUSED", "PICTURE", "POP-OUT AND DEPTH", "ROOM AND LIGHTS", "HANDS AND GLOVES", "PADS",
    "SOUND AND HAPTICS", "PLACE AND COMFORT", "GAME", "TESTING", "GRAPHICS", "EXTRA LIGHTS"
};
static const signed char k_mp_items[MP_N][MENU_ROWS] = {
    { MI_RESUME, MI_GO_PICTURE, MI_GO_GRAPHICS, MI_GO_POP, MI_GO_ROOM, MI_GO_HANDS, MI_GO_PADS, MI_GO_SOUND, MI_GO_PLACE, MI_GO_GAME, MI_GO_TEST, MI_END },
    { MI_SCREEN, MI_CRT, MI_GLOW, MI_CABINET, MI_REFRESH, MI_END },
    { MI_POP_GOOD, MI_POP_COMBO, MI_POP_DEPTH, MI_END },
    { MI_ROOM, MI_LIGHT, MI_BLACKLIGHT, MI_TOPPER, MI_CARD, MI_MQ_LIGHT, MI_END },   /* the marquee fix (FM573_VR_DOT) stays an env switch */
    { MI_HAND, MI_GLOVE_FIT, MI_CORDS, MI_CORD_LEN, MI_END },
    { MI_LAMP, MI_PAD_SEE, MI_PAD_FLEX, MI_PAD_SNAP, MI_PAD_SPEED, MI_END },
    { MI_HAPTICS, MI_SFX, MI_SUCCESS, MI_END },
    { MI_RECENTRE, MI_STAND, MI_EYE, MI_FLOOR, MI_HEADSET_FLOOR, MI_PLATE_R, MI_PLATE_A, MI_UNFOLD, MI_END },
    { MI_FREE_PLAY, MI_COIN, MI_SERVICE, MI_RECENTRE, MI_SKIP, MI_SWITCH_GAME,
#if defined(__ANDROID__)
      MI_MAME_FOLDER,
#endif
      MI_END },   /* coin, Test and recentre here too: bare hands have no buttons */
    { MI_PERF, MI_AUTOPLAY, MI_AUTO_LO, MI_AUTO_HI, MI_MARK, MI_END },   /* the A/B mirror-vsync line went for the release (2026-11-22); PSX_OPENXR_MIRROR_VSYNC stays */
    { MI_PRESET, MI_RSCALE, MI_SCALE_FLOOR, MI_PAD_DETAIL, MI_LIGHTING, MI_SPEED_FIX, MI_GO_LIGHTS,
#if FM_GFX_QUEST
      MI_WINDOW, MI_GAME_RES,
#endif
      MI_END },
    { MI_XL_ALL, MI_XL_MARQUEE, MI_XL_TOPPER, MI_XL_BUTTONS, MI_XL_HAND, MI_XL_TV, MI_END },
};
#define MENU_TW 512
#define MENU_TH 512
#define MENU_W  0.56f           /* the panel, metres */
#define MENU_DIST 0.60f         /* in front of the head when opened */
/* Opened where it would cut into something (the cabinet, a plate, a wall,
 * the furniture; user, 2026-11-24: "make it pop out in front of something if
 * it was going to clip"), the panel comes nearer and shrinks with the
 * distance, so it looks the same size but sits in front (menu_clear_dist).
 * Never nearer than MENU_NEAR: there it is drawn over everything instead. */
#define MENU_NEAR 0.30f
#define MENU_GAP  0.045f        /* kept clear behind the panel (its backing is 2.2 cm deep) */
static float s_menu_w = MENU_W; /* the panel's width now */
static int s_menu_ontop;        /* nothing clear even at MENU_NEAR: drawn without the depth test */
static int s_menu_page, s_menu_sel[MP_N], s_menu_dirty = 1, s_mark_n;
/* Where B (or the title bar) goes from a page that is not the first. */
static int menu_parent(int page) { return page == MP_LIGHTS ? MP_GRAPHICS : MP_MAIN; }
/* A page's lines. LOWEST SCALE is shown only where dynamic resolution is on. */
static const signed char *menu_items(int page) {
    static signed char shown[MENU_ROWS];
    int n = 0;
    for (int i = 0; i < MENU_ROWS && k_mp_items[page][i] != MI_END; i++) {
        if (k_mp_items[page][i] == MI_SCALE_FLOOR && !s_dyn_on) continue;
        shown[n++] = k_mp_items[page][i];
    }
    if (n < MENU_ROWS) shown[n] = MI_END;
    return shown;
}

/* The game switch (t1001): Fighting Mania and Punch Mania 2 are two programs
 * (the recompiled code is static and both load at 0x80010000). GAME > PLAY
 * <the other game>, pressed twice, saves which game to start next and quits;
 * whatever started us starts the other one. The start script (PC:
 * play_vr_games.bat; Quest: the activity) names the file in
 * $FM573_SWITCH_FILE: we write "fm" or "pm2" into it and create
 * "<file>.go" as the sign that this exit is a switch, not the player
 * leaving. Without the variable the line says so and does nothing. */
#if defined(FM_GAME_PM2)
#define FM_OTHER_GAME_ID   "fm"
#define FM_THIS_GAME_ID    "pm2"
#define FM_OTHER_GAME_LINE "PLAY FIGHTING MANIA"
#else
#define FM_OTHER_GAME_ID   "pm2"
#define FM_THIS_GAME_ID    "fm"
#define FM_OTHER_GAME_LINE "PLAY PUNCH MANIA 2"
#endif
static int s_switch_arm;   /* 1 after the first press: the next one restarts */
#if defined(__ANDROID__)
static int s_folder_arm;   /* the same for CHOOSE MAME FOLDER */
#endif
static volatile int s_paused;                 /* the emulation thread holds in fm_vr_poll */
static volatile uint32_t s_scene_ms;          /* when the headset last drew (the hold lets go if it stops) */
static mat4 s_menu_at;
static GLuint s_menu_tex;
static uint8_t s_menu_px[MENU_TW * MENU_TH * 4];

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float stepf(float v, float step, int dir, float a, float b) {   /* to the next step, on the grid */
    float q = floorf(v / step + 0.5f) + (float)dir;
    return clampf(q * step, a, b);
}

/* The four sliders, by their knob's travel (as the sliders on the plates). */
static void slider_set(int i, float t) {
    t = clampf(t, 0.0f, 1.0f);
    if (i == 0) s_light = LIGHT_MAX * t * t;
    else if (i == 1) s_lamp = LAMP_MAX * t;
    else if (i == 2) s_blacklight = BLACKLIGHT_MAX * t * t;
    else if (i == 3) s_pad_see = t;
    (void)0;   /* slider 4 (FLOOR ADJUST) is a handle; the menu's FLOOR ADJUST line steps it */
}

static const char *menu_name(int id) {
    switch (id) {
    case MI_RESUME: return "RESUME";
    case MI_GO_PICTURE: return "PICTURE";
    case MI_GO_GRAPHICS: return "GRAPHICS";
    case MI_GO_LIGHTS: return "EXTRA LIGHTS";
    case MI_XL_ALL: return "ALL";
    case MI_XL_MARQUEE: return "MARQUEE LIGHT";
    case MI_XL_TOPPER: return "TOPPER LIGHT";
    case MI_XL_BUTTONS: return "BUTTON LIGHTS";
    case MI_XL_HAND: return "HAND PANEL LIGHT";
    case MI_XL_TV: return "TV LIGHT";
    case MI_PRESET: return "PRESET";
    case MI_RSCALE: return "RENDER SCALE";
    case MI_SCALE_FLOOR: return "LOWEST SCALE";
    case MI_PAD_DETAIL: return "PAD DETAIL";
    case MI_LIGHTING: return "LIGHTING";
    case MI_SPEED_FIX: return "SPEED FIXES";
    case MI_WINDOW: return "GAME WINDOW (RESTART)";
    case MI_GAME_RES: return "GAME RESOLUTION (RESTART)";
    case MI_GO_POP: return "POP-OUT AND DEPTH";
    case MI_GO_ROOM: return "ROOM AND LIGHTS";
    case MI_GO_HANDS: return "HANDS AND GLOVES";
    case MI_GO_PADS: return "PADS";
    case MI_GO_SOUND: return "SOUND AND HAPTICS";
    case MI_GO_PLACE: return "PLACE AND COMFORT";
    case MI_GO_GAME: return "GAME";
    case MI_GO_TEST: return "TESTING";
    case MI_SCREEN: return "SCREEN";
    case MI_REFRESH: return "REFRESH RATE";
    case MI_CRT: return "CRT LOOK";
    case MI_GLOW: return "SCREEN GLOW";
    case MI_CABINET: return "CABINET";
    case MI_POP_GOOD: return "GOOD! BAD! OK! MISS";
    case MI_POP_COMBO: return "COMBO";
    case MI_POP_DEPTH: return "DEPTH LAYERS";
    case MI_ROOM: return "ROOM";
    case MI_LIGHT: return "ROOM LIGHTS";
    case MI_BLACKLIGHT: return "BLACKLIGHT";
    case MI_TOPPER: return "TOPPER SIGN";
    case MI_CARD: return "INSTRUCTION CARD";
    case MI_MQ_LIGHT: return "MARQUEE BRIGHTNESS";
    case MI_DOT: return "MARQUEE FIX (0 AS IS)";
    case MI_HAND: return "HANDS";
    case MI_GLOVE_FIT: return "FIT THE GLOVES";
    case MI_CORDS: return "GLOVE CORDS";
    case MI_CORD_LEN: return "CORD LENGTH";
    case MI_LAMP: return "PAD LAMPS";
    case MI_PAD_SEE: return "PADS SEE-THROUGH";
    case MI_PAD_FLEX: return "PAD WEIGHT";
    case MI_PAD_SNAP: return "PUNCH RULE";
    case MI_PAD_SPEED: return "PAD MOTOR SPEED";
    case MI_HAPTICS: return "VIBRATION";
    case MI_SFX: return "CABINET SOUNDS";
    case MI_SUCCESS: return "HIT SOUND";
    case MI_RECENTRE: return "RECENTRE";
    case MI_STAND: return "STAND FROM CABINET";
    case MI_EYE: return "EYE HEIGHT";
    case MI_FLOOR: return "FLOOR ADJUST";
    case MI_HEADSET_FLOOR: return "HEADSET FLOOR";
    case MI_PLATE_R: return "PLATES DISTANCE";
    case MI_PLATE_A: return "PLATES AROUND YOU";
    case MI_UNFOLD: return "UNFOLD ALL PLATES";
    case MI_PERF: return "PERFORMANCE MONITOR";
    case MI_AUTOPLAY: return "AUTOPLAY";
    case MI_AUTO_LO: return "AUTOPLAY FASTEST";
    case MI_AUTO_HI: return "AUTOPLAY SLOWEST";
    case MI_SKIP: return "START SKIPS WARNINGS";
    case MI_FREE_PLAY: return "FREE PLAY";
    case MI_COIN: return "INSERT COIN";
    case MI_SERVICE: return "TEST BUTTON";
    case MI_SWITCH_GAME: return s_switch_arm ? "SURE? PRESS AGAIN" : FM_OTHER_GAME_LINE;
#if defined(__ANDROID__)
    case MI_MAME_FOLDER: return s_folder_arm ? "SURE? PRESS AGAIN" : "CHOOSE MAME FOLDER";
#endif
    case MI_VSYNC: return "DESKTOP MIRROR VSYNC";
    case MI_MARK: return "DROP A LOG MARK";
    default: return "";
    }
}

static const char *onoff(int v) { return v ? "ON" : "OFF"; }

static void menu_value(int id, char *v, size_t n) {
    static const char *const screen[SCREEN_MODES] = { "MONITOR", "BIG", "CLOSE", "FLOATING", "WALL", "PROJECTOR" };
    static const char *const crt[3] = { "OFF", "SUBTLE", "STRONG" }, *const glow[3] = { "OFF", "SOFT", "FULL" },
                             *const pop[3] = { "OFF", "COPY", "MOVE" };
    v[0] = 0;
    switch (id) {
    case MI_GO_PICTURE: case MI_GO_POP: case MI_GO_ROOM: case MI_GO_HANDS: case MI_GO_PADS:
    case MI_GO_SOUND: case MI_GO_PLACE: case MI_GO_GAME: case MI_GO_TEST: case MI_GO_GRAPHICS: case MI_GO_LIGHTS: snprintf(v, n, ">"); break;
    case MI_XL_ALL: snprintf(v, n, "%s", s_xlights == XL_ALL ? "ON" : s_xlights ? "MIXED" : "OFF"); break;
    case MI_XL_MARQUEE: case MI_XL_TOPPER: case MI_XL_BUTTONS: case MI_XL_HAND: case MI_XL_TV: {
        /* A line with nothing to switch just now says why, as TOPPER SIGN's "(NO ART)". */
        const char *why = "";
        if (id == MI_XL_MARQUEE && !s_cab_on) why = " (NO CABINET)";
        if (id == MI_XL_TOPPER) why = !s_cab_on ? " (NO CABINET)" : s_topper_gain <= 0.0f ? " (SIGN OFF)" : !s_art_topper ? " (NO ART)" : "";
        if (id == MI_XL_HAND && !plate_open(1)) why = " (PLATE SHUT)";
        if (id == MI_XL_TV && s_room_style != ROOM_DEN) why = " (NO TV)";
        snprintf(v, n, "%s%s", onoff((s_xlights >> (id - MI_XL_MARQUEE)) & 1u), why);
        break;
    }
    case MI_PRESET: snprintf(v, n, "%s", k_preset_name[gfx_preset()]); break;
    case MI_RSCALE: snprintf(v, n, "%d%%", s_gfx_scale); break;
    case MI_SCALE_FLOOR: if (s_gfx_floor) snprintf(v, n, "%d%%", s_gfx_floor); else snprintf(v, n, "AUTO"); break;
    case MI_PAD_DETAIL: snprintf(v, n, "%s", s_gfx_pads_low ? "LOW" : "FULL"); break;
    case MI_LIGHTING: snprintf(v, n, "%s", s_gfx_simple ? "SIMPLE" : "FULL"); break;
    case MI_SPEED_FIX: snprintf(v, n, "%s", onoff(s_gfx_speed)); break;
    case MI_WINDOW: snprintf(v, n, "%s", s_window_px == 960 ? "SMALL" : "FULL"); break;
    case MI_GAME_RES: snprintf(v, n, "%s", s_game_res ? "LOW" : "NORMAL"); break;
    case MI_SCREEN: snprintf(v, n, "%s", screen[s_screen_mode]); break;
    case MI_REFRESH: {
        float now = psx_mod_openxr_refresh_rate(), show = s_hz_want > 0.0f ? s_hz_want : now;
        if (psx_mod_openxr_refresh_rates(NULL, 8) <= 0 || show <= 0.0f) snprintf(v, n, "HEADSET");
        else snprintf(v, n, "%.0f HZ", (double)show);
        break;
    }
    case MI_CRT: snprintf(v, n, "%s", crt[s_crt]); break;
    case MI_GLOW: snprintf(v, n, "%s", glow[s_glow]); break;
    case MI_CABINET: snprintf(v, n, "%s", onoff(s_cab_on)); break;
    case MI_POP_GOOD: snprintf(v, n, "%s", pop[s_pop_good]); break;
    case MI_POP_COMBO: snprintf(v, n, "%s", pop[s_pop_combo]); break;
    case MI_POP_DEPTH:
        if (s_pop_depth) snprintf(v, n, "%d MM", (int)(k_pop_step[s_pop_depth] * 1000.0f + 0.5f));
        else snprintf(v, n, "OFF");
        break;
    case MI_ROOM: snprintf(v, n, "%s", k_room_menu[s_room_style]); break;
    case MI_LIGHT: snprintf(v, n, "%d%%", (int)(slider_pos(0) * 100.0f + 0.5f)); break;
    case MI_BLACKLIGHT: snprintf(v, n, "%d%%", (int)(slider_pos(2) * 100.0f + 0.5f)); break;
    case MI_TOPPER:
        if (s_topper_gain > 0.0f) snprintf(v, n, "%d%%%s", (int)(s_topper_gain * 100.0f + 0.5f), s_art_topper ? "" : " (NO ART)");
        else snprintf(v, n, "OFF");
        break;
    case MI_CARD: snprintf(v, n, "%s%s", onoff(s_card_on > 0.5f), s_card_on > 0.5f && !s_art_card ? " (NO ART)" : ""); break;
    case MI_MQ_LIGHT: snprintf(v, n, "%d%%", (int)(s_mq_gain * 100.0f + 0.5f)); break;
    case MI_DOT: snprintf(v, n, "%d", s_dot_flags); break;
    case MI_HAND: snprintf(v, n, "%s", s_hand_title[s_hand]); break;
    case MI_GLOVE_FIT: case MI_RECENTRE: case MI_COIN: case MI_SERVICE: snprintf(v, n, "PRESS A"); break;
    case MI_SWITCH_GAME: { const char *sw = getenv("FM573_SWITCH_FILE"); snprintf(v, n, "%s", sw && *sw ? "PRESS A" : ""); } break;
#if defined(__ANDROID__)
    case MI_MAME_FOLDER: snprintf(v, n, "PRESS A"); break;
#endif
    case MI_CORDS: snprintf(v, n, "%s", onoff(s_cord_on > 0.5f)); break;
    case MI_CORD_LEN: snprintf(v, n, "%.1f M", (double)s_cord_len); break;
    case MI_LAMP: snprintf(v, n, "%d%%", (int)(slider_pos(1) * 100.0f + 0.5f)); break;
    case MI_PAD_SEE: snprintf(v, n, "%d%%", (int)(slider_pos(3) * 100.0f + 0.5f)); break;
    case MI_PAD_FLEX: snprintf(v, n, "%d%%", (int)(s_flex * 100.0f + 0.5f)); break;
    case MI_PAD_SNAP: snprintf(v, n, "%s", s_pad_snap ? "TOUCH = PUNCH" : "PUSH THE PAD"); break;
    case MI_PAD_SPEED: snprintf(v, n, "%d%s", (int)(s_pad_speed > 0.0f ? s_pad_speed : 120.0f), s_pad_speed > 0.0f && s_pad_speed != 120.0f ? "" : " (REAL)"); break;
    case MI_HAPTICS: snprintf(v, n, "%d%%", (int)(s_haptic_gain * 100.0f + 0.5f)); break;
    case MI_SFX: snprintf(v, n, "%d%%", (int)(s_sfx_vol * 100.0f + 0.5f)); break;
    case MI_SUCCESS: snprintf(v, n, "%s", onoff(s_success_sound)); break;
    case MI_STAND: snprintf(v, n, "%.2f M", (double)s_stand); break;
    case MI_EYE: snprintf(v, n, "%.2f M", (double)s_eye_height); break;
    case MI_FLOOR: snprintf(v, n, "%+.2f M", (double)s_floor_adjust); break;
    case MI_HEADSET_FLOOR: snprintf(v, n, "%s", onoff(s_headset_floor)); break;
    case MI_PLATE_R: snprintf(v, n, "%.2f M", (double)s_plate_r); break;
    case MI_PLATE_A: snprintf(v, n, "%d DEG", (int)(s_plate_a0 * 57.29578f + 0.5f)); break;
    case MI_UNFOLD: {
        int k = 0;
        for (int i = 0; i < PLATES; i++) k += !plate_open(i);
        snprintf(v, n, "%d FOLDED", k);
        break;
    }
    case MI_PERF: snprintf(v, n, "%s", onoff(s_perf_on)); break;
    case MI_AUTOPLAY: snprintf(v, n, "%s", onoff(s_autoplay)); break;
    case MI_AUTO_LO: snprintf(v, n, "%d MS", s_auto_lo); break;
    case MI_AUTO_HI: snprintf(v, n, "%d MS", s_auto_hi); break;
    case MI_SKIP: snprintf(v, n, "%s", onoff(fm_board_skip_warnings(-1))); break;
    case MI_FREE_PLAY: snprintf(v, n, "%s", onoff(fm_board_free_play(-1))); break;
    case MI_VSYNC: snprintf(v, n, "%s", onoff(psx_mod_openxr_mirror_vsync(-1))); break;
    case MI_MARK: snprintf(v, n, "%d SO FAR", s_mark_n); break;
    default: break;
    }
}

/* Change a line's value one step (dir -1 / +1). Returns 1 if it changed. */
static int menu_adjust(int id, int dir) {
    switch (id) {
    case MI_PRESET: {   /* STANDARD, LOW, LOWEST; from CUSTOM to an end of the list */
        int at = gfx_preset();
        at = at == GFX_PRESETS ? (dir < 0 ? GFX_PRESETS - 1 : 0) : (at + dir + GFX_PRESETS) % GFX_PRESETS;
        const fm_gfx *p = &k_preset[at];
        s_gfx_scale = p->scale; s_gfx_floor = p->floor; s_gfx_pads_low = p->pads_low; s_gfx_simple = p->simple;
        s_gfx_speed = p->speed; s_crt = p->crt; s_glow = p->glow; s_xlights = p->lights;
        if (FM_GFX_QUEST) { s_window_px = p->window_px; s_game_res = p->game_res; }
        speed_apply(); speed_log(); pads_log();
        break;
    }
    case MI_RSCALE: s_gfx_scale = (int)stepf((float)s_gfx_scale, 10.0f, dir, 50.0f, 100.0f); break;
    case MI_SCALE_FLOOR: {
        static const int k_floor[4] = { 0, 70, 60, 50 };
        int at = 0;
        while (at < 3 && k_floor[at] != s_gfx_floor) at++;
        s_gfx_floor = k_floor[(at + (dir < 0 ? 3 : 1)) % 4];
        break;
    }
    case MI_PAD_DETAIL: s_gfx_pads_low = !s_gfx_pads_low; pads_log(); break;
    case MI_LIGHTING: s_gfx_simple = !s_gfx_simple; break;
    case MI_SPEED_FIX: s_gfx_speed = !s_gfx_speed; speed_apply(); speed_log(); break;
    case MI_WINDOW: s_window_px = s_window_px == 960 ? 0 : 960; break;
    case MI_GAME_RES: s_game_res = s_game_res ? 0 : 240; break;
    case MI_XL_ALL:   /* from MIXED: left = all off, right or A = all on */
        s_xlights = s_xlights == XL_ALL ? 0u : !s_xlights || dir > 0 ? XL_ALL : 0u;
        break;
    case MI_XL_MARQUEE: case MI_XL_TOPPER: case MI_XL_BUTTONS: case MI_XL_HAND: case MI_XL_TV:
        s_xlights ^= 1u << (id - MI_XL_MARQUEE);
        break;
    case MI_SCREEN:
        s_screen_mode = (s_screen_mode + dir + SCREEN_MODES) % SCREEN_MODES;
        s_cab_on = s_screen_mode < SCREEN_BARE;   /* as the SCREEN button: the place's usual cabinet */
        break;
    case MI_CRT: s_crt = (s_crt + dir + 3) % 3; break;
    case MI_REFRESH: {   /* step through the rates the headset offers (Quest 3: 72, 80, 90, 120) */
        float r[8];
        int nr = psx_mod_openxr_refresh_rates(r, 8);
        if (nr <= 0) return 0;
        for (int i = 1; i < nr; i++) { float x = r[i]; int j = i - 1; while (j >= 0 && r[j] > x) { r[j + 1] = r[j]; j--; } r[j + 1] = x; }
        float cur = s_hz_want > 0.0f ? s_hz_want : psx_mod_openxr_refresh_rate();
        int at = 0;
        for (int i = 0; i < nr; i++) if (fabsf(r[i] - cur) < fabsf(r[at] - cur)) at = i;
        at = (at + dir + nr) % nr;
        s_hz_want = r[at];
        psx_mod_openxr_request_refresh_rate(s_hz_want);
        log_line("REFRESH RATE %.0f Hz asked", (double)s_hz_want);
        break;
    }
    case MI_GLOW: s_glow = (s_glow + dir + 3) % 3; break;
    case MI_CABINET: s_cab_on = !s_cab_on; break;
    case MI_POP_GOOD: s_pop_good = (s_pop_good + dir + 3) % 3; printf("[fm_vr] pop-out GOOD %d (menu)\n", s_pop_good); pop_rules_apply(); s_layers_dirty = 1; break;
    case MI_POP_COMBO: s_pop_combo = (s_pop_combo + dir + 3) % 3; printf("[fm_vr] pop-out COMBO %d (menu)\n", s_pop_combo); pop_rules_apply(); s_layers_dirty = 1; break;
    case MI_POP_DEPTH: s_pop_depth = (s_pop_depth + dir + POP_DEPTH_LEVELS) % POP_DEPTH_LEVELS; printf("[fm_vr] depth layers %d (menu)\n", s_pop_depth); pop_rules_apply(); s_layers_dirty = 1; break;
    case MI_ROOM: {   /* DEN, ARCADE, PLAIN, VOID, round again */
        static const int order[ROOM_STYLES] = { ROOM_DEN, ROOM_ARCADE, ROOM_PLAIN, ROOM_VOID };
        int at = 0;
        while (at < ROOM_STYLES - 1 && order[at] != s_room_style) at++;
        s_room_style = order[(at + (dir < 0 ? ROOM_STYLES - 1 : 1)) % ROOM_STYLES];
        room_build();
        break;
    }
    case MI_LIGHT: slider_set(0, stepf(slider_pos(0), 0.05f, dir, 0.0f, 1.0f)); break;
    case MI_BLACKLIGHT: slider_set(2, stepf(slider_pos(2), 0.05f, dir, 0.0f, 1.0f)); break;
    case MI_TOPPER: s_topper_gain = stepf(s_topper_gain, 0.25f, dir, 0.0f, 2.0f); art_ensure(); break;
    case MI_CARD: s_card_on = s_card_on > 0.5f ? 0.0f : 1.0f; art_ensure(); break;
    case MI_MQ_LIGHT: s_mq_gain = stepf(s_mq_gain, 0.25f, dir, 0.25f, 2.0f); break;
    case MI_DOT: s_dot_flags = (s_dot_flags + dir + 8) % 8; break;
    case MI_HAND: s_hand = (s_hand + dir + s_hand_n) % s_hand_n; break;
    case MI_CORDS: s_cord_on = s_cord_on > 0.5f ? 0.0f : 1.0f; break;
    case MI_CORD_LEN: s_cord_len = stepf(s_cord_len, 0.1f, dir, 0.8f, 3.0f); break;
    case MI_LAMP: slider_set(1, stepf(slider_pos(1), 0.05f, dir, 0.0f, 1.0f)); break;
    case MI_PAD_SEE: slider_set(3, stepf(slider_pos(3), 0.05f, dir, 0.0f, 1.0f)); break;
    case MI_PAD_FLEX: s_flex = stepf(s_flex, 0.25f, dir, 0.0f, 4.0f); break;
    case MI_PAD_SNAP: s_pad_snap = !s_pad_snap; break;
    case MI_PAD_SPEED:
        s_pad_speed = stepf(s_pad_speed > 0.0f ? s_pad_speed : 120.0f, 10.0f, dir, 60.0f, 300.0f);
        s_pad_speed_apply = 1;
        break;
    case MI_HAPTICS:
        s_haptic_gain = stepf(s_haptic_gain, 0.1f, dir, 0.0f, 1.0f);
        for (uint32_t h = 0; h < 2; h++) buzz(h, 0.6f, 40u);   /* feel the new strength */
        break;
    case MI_SFX: s_sfx_vol = stepf(s_sfx_vol, 0.1f, dir, 0.0f, 2.0f); fm_sfx_set_volume(s_sfx_vol); break;
    case MI_SUCCESS: s_success_sound = !s_success_sound; break;
    case MI_STAND: s_stand = stepf(s_stand, 0.05f, dir, 0.0f, 1.5f); break;
    case MI_EYE: s_eye_height = stepf(s_eye_height, 0.01f, dir, 1.0f, 2.2f); break;
    case MI_FLOOR: s_floor_adjust = stepf(s_floor_adjust, 0.01f, dir, -1.5f, 1.5f); break;
    case MI_HEADSET_FLOOR: s_headset_floor = !s_headset_floor; break;
    case MI_PLATE_R: s_plate_r = stepf(s_plate_r, 0.05f, dir, 0.5f, 1.5f); break;
    case MI_PLATE_A: s_plate_a0 = stepf(s_plate_a0 * 57.29578f, 5.0f, dir, PLATE_A_MIN, PLATE_A_MAX) / 57.29578f; break;
    case MI_PERF: s_perf_on = !s_perf_on; break;
    case MI_AUTOPLAY:
        s_autoplay = !s_autoplay;
        log_line("AUTOPLAY %s (pause menu)", s_autoplay ? "on" : "off");
        break;
    case MI_AUTO_LO: s_auto_lo = (int)stepf((float)s_auto_lo, 10.0f, dir, 0.0f, (float)s_auto_hi); break;
    case MI_AUTO_HI: s_auto_hi = (int)stepf((float)s_auto_hi, 10.0f, dir, (float)s_auto_lo, 1000.0f); break;
    case MI_SKIP: s_skip_saved = !fm_board_skip_warnings(-1); fm_board_skip_warnings(s_skip_saved); break;
    case MI_FREE_PLAY:
        s_free_saved = !fm_board_free_play(-1); fm_board_free_play(s_free_saved);
        log_line("FREE PLAY %s (pause menu)", s_free_saved ? "on" : "off");
        break;
    case MI_VSYNC: s_vsync_saved = !psx_mod_openxr_mirror_vsync(-1); psx_mod_openxr_mirror_vsync(s_vsync_saved); break;
    default: return 0;
    }
    char val[64];
    menu_value(id, val, sizeof val);
    log_line("MENU %s: %s", menu_name(id), val);
    settings_save();
    return 1;
}

static void menu_close(void) {
    if (!s_menu_open) return;
    s_menu_open = 0;
    s_paused = 0;
    log_line("MENU closed, game resumed");
    fm_sfx_play(FM_SFX_CLICK, 0.6f, 0.0f);
}

static void menu_close(void);
#if defined(__ANDROID__)
/* The Quest's CHOOSE MAME FOLDER (2026-12-21): the activity starts RestartActivity with the target "folder"; once this
 * process has ended (the game quits right after) it opens MameFolderActivity (its own process, a 2D window). */
static void mame_folder_open(void) {
    if (!s_folder_arm) { s_folder_arm = 1; s_menu_dirty = 1; return; }
    s_folder_arm = 0;
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env ? (jobject)SDL_GetAndroidActivity() : NULL;
    jmethodID mid = NULL;
    if (act) {
        jclass cls = (*env)->GetObjectClass(env, act);
        mid = cls ? (*env)->GetMethodID(env, cls, "chooseMameFolder", "()V") : NULL;
        if (mid) (*env)->CallVoidMethod(env, act, mid);
        if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); mid = NULL; }
        if (cls) (*env)->DeleteLocalRef(env, cls);
        (*env)->DeleteLocalRef(env, act);
    }
    if (!mid) { log_line("MAME FOLDER: the activity has no chooseMameFolder (old APK?)"); s_menu_dirty = 1; return; }
    log_line("MAME FOLDER: closing to choose the folder");
    printf("[fm_vr] choose MAME folder: closing\n");
    fflush(stdout);
    menu_close();
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_QUIT;
    SDL_PushEvent(&ev);
}
#endif
static void game_switch(void) {
    const char *sw = getenv("FM573_SWITCH_FILE");
    if (!sw || !*sw) { log_line("GAME SWITCH: not available (FM573_SWITCH_FILE is not set: start with play_vr_games.bat)"); return; }
    if (!s_switch_arm) { s_switch_arm = 1; s_menu_dirty = 1; return; }
    s_switch_arm = 0;
    char go[1100];
    snprintf(go, sizeof go, "%s.go", sw);
    FILE *f = fopen(sw, "w");
    if (!f) { log_line("GAME SWITCH: cannot write %s", sw); s_menu_dirty = 1; return; }
    fputs(FM_OTHER_GAME_ID "\n", f);
    fclose(f);
    f = fopen(go, "w");
    if (f) { fputs("switch\n", f); fclose(f); }
    settings_save();
#if defined(__ANDROID__)
    /* The Quest: the activity starts RestartActivity (its own process), which
     * starts the game again once this process has ended. */
    {
        JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
        jobject act = env ? (jobject)SDL_GetAndroidActivity() : NULL;
        jmethodID mid = NULL;
        if (act) {
            jclass cls = (*env)->GetObjectClass(env, act);
            mid = cls ? (*env)->GetMethodID(env, cls, "switchGame", "()V") : NULL;
            if (mid) (*env)->CallVoidMethod(env, act, mid);
            if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); mid = NULL; }
            if (cls) (*env)->DeleteLocalRef(env, cls);
            (*env)->DeleteLocalRef(env, act);
        }
        if (!mid) {
            log_line("GAME SWITCH: the activity has no switchGame (old APK?); not switching");
            remove(go);
            f = fopen(sw, "w");   /* the choice back to this game */
            if (f) { fputs(FM_THIS_GAME_ID "\n", f); fclose(f); }
            s_menu_dirty = 1;
            return;
        }
    }
#endif
    log_line("GAME SWITCH: next game %s; closing", FM_OTHER_GAME_ID);
    printf("[fm_vr] game switch: next game %s (%s); closing\n", FM_OTHER_GAME_ID, sw);
    fflush(stdout);
    menu_close();
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_QUIT;   /* the runtime's own way out: as closing the window */
    SDL_PushEvent(&ev);
}

/* A (or X) on a line: open its page, do its action, or step a two-way switch. */
static void menu_press(int id) {
    if (id != MI_SWITCH_GAME && s_switch_arm) { s_switch_arm = 0; s_menu_dirty = 1; }
#if defined(__ANDROID__)
    if (id != MI_MAME_FOLDER && s_folder_arm) { s_folder_arm = 0; s_menu_dirty = 1; }
#endif
    if (id >= MI_GO_PICTURE && id <= MI_GO_LIGHTS) {
        s_menu_page = MP_PICTURE + (id - MI_GO_PICTURE);
        s_menu_sel[s_menu_page] = 0;
        return;
    }
    switch (id) {
    case MI_RESUME: menu_close(); return;
    case MI_GLOVE_FIT:
        menu_close();
        s_fit = 1; s_fit_hold = -1e9f;   /* as holding X: wait for the button to come up before X can end it */
        log_line("FIT started (pause menu)");
        return;
    case MI_RECENTRE: s_recentre_request++; log_line("RECENTRE (pause menu)"); return;
    case MI_SWITCH_GAME: game_switch(); return;
#if defined(__ANDROID__)
    case MI_MAME_FOLDER: mame_folder_open(); return;
#endif
    case MI_COIN: menu_close(); s_coin_request++; log_line("COIN (pause menu)"); return;
    case MI_SERVICE: menu_close(); s_test_request++; log_line("TEST (pause menu)"); return;
    case MI_UNFOLD: s_plates_folded = 0; settings_save(); log_line("PLATES all unfolded (pause menu)"); return;
    case MI_MARK:
        s_mark_n++;
        log_line("MARK %d (pause menu)", s_mark_n);
        for (uint32_t h = 0; h < 2; h++) buzz(h, 0.5f, 40u);
        return;
    default: menu_adjust(id, +1); return;
    }
}

/* The menu's picture: title bar, one line per option (name left, value
 * right, arrows round the value of the chosen line), and the controls. */
static void menu_render(void) {
    s_txt_px = s_menu_px; s_txt_w = MENU_TW; s_txt_h = MENU_TH;
    perf_rect(0, 0, MENU_TW, MENU_TH, 12, 12, 18);
    perf_rect(0, 0, MENU_TW, 46, 28, 26, 58);
    perf_text(18, 12, k_mp_title[s_menu_page], 3, 240, 238, 250);
    const signed char *items = menu_items(s_menu_page);
    for (int i = 0; i < MENU_ROWS && items[i] != MI_END; i++) {
        const int id = items[i], sel = i == s_menu_sel[s_menu_page], y = 64 + i * 36;
        if (sel) perf_rect(8, y - 8, MENU_TW - 8, y + 22, 52, 62, 120);
        uint8_t c = sel ? 255 : 196;
        perf_text(20, y, menu_name(id), 2, c, c, (uint8_t)(c > 250 ? 255 : c + 20));
        char val[64], shown[72];
        menu_value(id, val, sizeof val);
        if (s_menu_bare && !strcmp(val, "PRESS A")) snprintf(val, sizeof val, "TOUCH");
        int arrows = (sel || s_menu_bare) && val[0] && strcmp(val, ">") && strcmp(val, "PRESS A") && strcmp(val, "TOUCH") &&
                     !strstr(val, "SO FAR") && !strstr(val, "FOLDED");
        snprintf(shown, sizeof shown, arrows ? "< %s >" : "%s", val);
        int len = (int)strlen(shown);
        perf_text(MENU_TW - 20 - len * 12, y, shown, 2, sel ? 255 : 150, sel ? 220 : 190, sel ? 120 : 230);
    }
    perf_rect(0, MENU_TH - 40, MENU_TW, MENU_TH, 22, 22, 32);
    if (s_menu_bare)
        perf_text(18, MENU_TH - 28, s_menu_page == MP_MAIN ? "TOUCH A LINE  TOUCH HERE: RESUME" : "TOUCH < > TO CHANGE  TOP BAR: BACK", 2, 170, 175, 200);
    else
        perf_text(18, MENU_TH - 28, s_menu_page == MP_MAIN ? "A SELECT  B OR MENU RESUME" : "A SELECT  B BACK  MENU RESUME", 2, 170, 175, 200);
    s_txt_px = s_perf_px; s_txt_w = PERF_W; s_txt_h = PERF_H;
    if (!s_menu_tex) {
        glGenTextures(1, &s_menu_tex);
        glBindTexture(GL_TEXTURE_2D, s_menu_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    }
    glBindTexture(GL_TEXTURE_2D, s_menu_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, MENU_TW, MENU_TH, 0, GL_RGBA, GL_UNSIGNED_BYTE, s_menu_px);
}

/* Nearest distance ahead of the eye (along the level forward fx, fz) at which
 * the scene has something inside the panel's outline as seen from the eye:
 * the pyramid from the eye through the panel's edges (backing included) at
 * MENU_DIST, 8 cm below eye level as menu_open places it. Each triangle is
 * clipped to that pyramid and the nearest point left counts. Hands, gloves
 * and pads in motion are left out (the game is paused; the pads' sweep is a
 * box). 1e9 when nothing is in the way. */
typedef struct { float a[12]; } aff3;   /* x' = a[0..2].p + a[3], y' = a[4..6].p + a[7], f = a[8..10].p + a[11] */
static aff3 s_cl;   /* XR -> menu-look frame (x right, y up, f ahead) */
static float s_cl_k, s_cl_c, s_cl_best;
static int clip_poly(float (*in)[3], int n, float (*out)[3], int plane) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const float *a = in[i], *b = in[(i + 1) % n];
        float ga, gb;
#define PLANE_G(p) (plane == 0 ? (p)[0] - s_cl_k * (p)[2] : plane == 1 ? -(p)[0] - s_cl_k * (p)[2] : \
                    plane == 2 ? ((p)[1] + s_cl_c * (p)[2]) - s_cl_k * (p)[2] : plane == 3 ? -((p)[1] + s_cl_c * (p)[2]) - s_cl_k * (p)[2] : 0.02f - (p)[2])
        ga = PLANE_G(a); gb = PLANE_G(b);
#undef PLANE_G
        if (ga <= 0.0f) { memcpy(out[m++], a, sizeof(float) * 3); }
        if ((ga <= 0.0f) != (gb <= 0.0f)) {
            const float t = ga / (ga - gb);
            for (int k = 0; k < 3; k++) out[m][k] = a[k] + t * (b[k] - a[k]);
            m++;
        }
    }
    return (float)m;
}
static void clear_tri(const float p0[3], const float p1[3], const float p2[3]) {
    float poly[2][9][3];
    const float *src[3] = { p0, p1, p2 };
    int n = 3;
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++)
            poly[0][i][k] = s_cl.a[k * 4] * src[i][0] + s_cl.a[k * 4 + 1] * src[i][1] + s_cl.a[k * 4 + 2] * src[i][2] + s_cl.a[k * 4 + 3];
    /* quick outs: all behind, all beyond the best so far, all to one side */
    const float (*q)[3] = (const float (*)[3])poly[0];
    if (q[0][2] < 0.02f && q[1][2] < 0.02f && q[2][2] < 0.02f) return;
    if (q[0][2] >= s_cl_best && q[1][2] >= s_cl_best && q[2][2] >= s_cl_best) return;
    if (q[0][0] > s_cl_k * q[0][2] && q[1][0] > s_cl_k * q[1][2] && q[2][0] > s_cl_k * q[2][2]) return;
    if (-q[0][0] > s_cl_k * q[0][2] && -q[1][0] > s_cl_k * q[1][2] && -q[2][0] > s_cl_k * q[2][2]) return;
    int cur = 0;
    for (int plane = 0; plane < 5 && n > 0; plane++) {
        n = clip_poly(poly[cur], n, poly[1 - cur], plane);
        cur = 1 - cur;
    }
    for (int i = 0; i < n; i++) if (poly[cur][i][2] < s_cl_best) s_cl_best = poly[cur][i][2];
}
static void clear_coll(const fm_coll *c, const mat4 *m) {
    float w[3][3];
    for (size_t i = 0; i + 2 < c->n; i += 3) {
        for (int j = 0; j < 3; j++) { const float *v = &c->p[(i + j) * 3]; m_point(m, v[0], v[1], v[2], w[j]); }
        clear_tri(w[0], w[1], w[2]);
    }
}
static void clear_box(mat4 f, float x, float y, float z, float sx, float sy, float sz) {
    mat4 m = m_mul(f, m_mul(m_translate(x, y, z), m_scale(sx * 0.5f, sy * 0.5f, sz * 0.5f)));
    static const signed char face[6][4][3] = {
        { {1,-1,-1},{1,1,-1},{1,1,1},{1,-1,1} }, { {-1,-1,-1},{-1,-1,1},{-1,1,1},{-1,1,-1} },
        { {-1,1,-1},{-1,1,1},{1,1,1},{1,1,-1} }, { {-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1} },
        { {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1} }, { {-1,-1,-1},{-1,1,-1},{1,1,-1},{1,-1,-1} } };
    for (int i = 0; i < 6; i++) {
        float c[4][3];
        for (int j = 0; j < 4; j++) m_point(&m, face[i][j][0], face[i][j][1], face[i][j][2], c[j]);
        clear_tri(c[0], c[1], c[2]);
        clear_tri(c[0], c[2], c[3]);
    }
}
static float menu_clear_dist(float ex, float ey, float ez, float fx, float fz) {
    /* right = (-fz, 0, fx), up = y, ahead = (fx, 0, fz) */
    const float r[3] = { -fz, 0.0f, fx }, u[3] = { 0.0f, 1.0f, 0.0f }, a[3] = { fx, 0.0f, fz };
    const float *ax[3] = { r, u, a };
    const float e3[3] = { ex, ey, ez };
    for (int k = 0; k < 3; k++) {
        s_cl.a[k * 4] = ax[k][0]; s_cl.a[k * 4 + 1] = ax[k][1]; s_cl.a[k * 4 + 2] = ax[k][2];
        s_cl.a[k * 4 + 3] = -(ax[k][0] * e3[0] + ax[k][1] * e3[1] + ax[k][2] * e3[2]);
    }
    s_cl_k = ((MENU_W + 0.03f) * 0.5f + 0.01f) / MENU_DIST;   /* the backing's edge and 1 cm more */
    s_cl_c = 0.08f / MENU_DIST;
    s_cl_best = 1e9f;
    if (s_cab_on) {
        clear_coll(&s_coll_cab, &s_cab);
        if (s_art_topper) clear_coll(&s_coll_topper, &s_cab);
    }
    clear_coll(&s_coll_room, &s_cab);
    if (s_room_style != ROOM_VOID) clear_coll(&s_coll_walls, &s_cab);
    for (int k = 0; k < PLATES; k++) if (plate_open(k)) clear_coll(&s_coll_plate[k], &s_plate[k]);
    {   /* the picture (and the floating tube's casing), and the pads' sweep in front of their plane */
        const float sw = k_screen[s_screen_mode].w, sh = k_screen[s_screen_mode].h, sy = k_screen[s_screen_mode].y,
                    sz = -k_screen[s_screen_mode].depth;
        clear_box(s_deck, 0, sy, sz, sw, sh, 0.01f);
        if (s_screen_mode == SCREEN_BARE) clear_box(s_deck, 0, sy, sz - 0.03f, sw + 0.06f, sh + 0.06f, 0.05f);
        clear_box(s_deck, 0, 0.5f * (SHELF_H + RECESS_TOP_H), 0.125f, 2.0f * RECESS_HALF, RECESS_TOP_H - SHELF_H, 0.25f);
    }
    return s_cl_best;
}

/* Open in front of the head (level, turned to face it), and pause. */
static void menu_open(const PSXModOpenXRSceneEye *e) {
    const float *V = e->view;
    const float t0 = V[12], t1 = V[13], t2 = V[14];
    const float cx = -(V[0] * t0 + V[1] * t1 + V[2] * t2), cy = -(V[4] * t0 + V[5] * t1 + V[6] * t2),
                cz = -(V[8] * t0 + V[9] * t1 + V[10] * t2);
    float fx = -V[2], fz = -V[10], l = sqrtf(fx * fx + fz * fz);
    if (l < 1e-3f) { fx = 0; fz = -1; } else { fx /= l; fz /= l; }
    float d = MENU_DIST;
    {
        const uint32_t t0ms = SDL_GetTicks();
        const float hit = menu_clear_dist(cx, cy, cz, fx, fz);
        if (hit - MENU_GAP < d) d = hit - MENU_GAP;
        s_menu_ontop = d < MENU_NEAR;
        if (s_menu_ontop) d = MENU_NEAR;
        if (d < MENU_DIST)
            log_line("MENU placed %.2f m ahead (something at %.2f m)%s, %u ms", (double)d, (double)hit,
                     s_menu_ontop ? ", drawn over everything" : "", (unsigned)(SDL_GetTicks() - t0ms));
    }
    const float sc = d / MENU_DIST;
    s_menu_w = MENU_W * sc;
    s_menu_at = m_mul(m_translate(cx + fx * d, cy - 0.08f * sc, cz + fz * d), m_rot_y(atan2f(-fx, -fz)));
    s_menu_open = 1;
    s_menu_page = MP_MAIN;
    s_menu_sel[MP_MAIN] = 0;
    s_menu_dirty = 1;
    s_switch_arm = 0;
#if defined(__ANDROID__)
    s_folder_arm = 0;
#endif
    s_paused = 1;
    log_line("MENU opened, game paused");
    fm_sfx_play(FM_SFX_CLICK, 0.6f, 0.0f);
}

/* Stick repeat: a step when pushed, then after 0.4 s every 0.12 s. */
static int menu_repeat(int axis, int dir, float dt) {
    static int held[2];
    static float wait[2];
    if (!dir) { held[axis] = 0; return 0; }
    if (held[axis] != dir) { held[axis] = dir; wait[axis] = 0.40f; return dir; }
    wait[axis] -= dt;
    if (wait[axis] <= 0.0f) { wait[axis] = 0.12f; return dir; }
    return 0;
}

/* Bare hands: the menu is a touch panel. An index fingertip pressed onto the
 * panel (within 1.2 cm of its face) acts once, then must lift 2.5 cm clear:
 * the title bar goes back (on the main page: resume), the bottom bar
 * resumes, a line's name selects and presses it, and on a line with a value
 * the left half of the value steps it down and the right half up. */
static void menu_touch_update(void) {
    static int s_down[2], s_hover_row = -1;
    /* Hold to repeat (user, 2026-11-24): a finger kept on a value's left or
     * right half steps it again after 0.4 s, then every 0.15 s, every 0.07 s
     * after 1.5 s held. */
    static int s_rep_id[2] = { -1, -1 }, s_rep_dir[2];
    static uint32_t s_rep_t0[2], s_rep_next[2];
    s_menu_bare = s_hj.supported && (s_hj.active[0] || s_hj.active[1]);
    /* Hover (2026-11-24, user: "interacting with the menu is difficult"): the
     * nearest fingertip within 8 cm in front of the panel shows a cursor on it
     * (shrinking and turning green as it gets close), the line under it lights
     * up, and moving onto a new line ticks quietly. Bare hands cannot vibrate,
     * so a press clicks and a lift ticks. */
    s_cursor_on = 0;
    int hover_row = -1;
    float best = 1e9f;
    for (int hnd = 0; hnd < 2 && s_menu_open; hnd++) {
        if (!s_hj.supported || !s_hj.active[hnd] || !s_hj.valid[hnd][10]) continue;
        float c[3];
        m_point_into(&s_menu_at, s_hj.position_m[hnd][10], c);
        const float half = s_menu_w * 0.5f;
        if (fabsf(c[0]) > half || fabsf(c[1]) > half || c[2] > 0.08f || c[2] < -0.06f || c[2] >= best) continue;
        best = c[2];
        s_cursor_on = 1; s_cursor_x = c[0]; s_cursor_y = c[1]; s_cursor_z = c[2]; s_cursor_down = s_down[hnd];
        const int py = (int)((0.5f - c[1] / s_menu_w) * MENU_TH);
        const signed char *items = menu_items(s_menu_page);
        int n = 0;
        while (n < MENU_ROWS && items[n] != MI_END) n++;
        const int row = (py - 56) / 36;
        hover_row = (py >= 56 && row < n) ? row : -1;
    }
    if (hover_row != s_hover_row) {
        if (hover_row >= 0 && hover_row != s_menu_sel[s_menu_page]) {
            s_menu_sel[s_menu_page] = hover_row;
            s_menu_dirty = 1;
            fm_sfx_play(FM_SFX_TICK, 0.22f, 0.0f);
        }
        s_hover_row = hover_row;
    }
    for (int hnd = 0; hnd < 2; hnd++) {
        if (!s_menu_open || !s_hj.supported || !s_hj.active[hnd] || !s_hj.valid[hnd][10]) { s_down[hnd] = 0; continue; }
        float c[3];
        m_point_into(&s_menu_at, s_hj.position_m[hnd][10], c);
        const float half = s_menu_w * 0.5f;
        int inside = fabsf(c[0]) < half + 0.01f && fabsf(c[1]) < half + 0.01f;
        if (s_down[hnd]) {
            if (!inside || c[2] > 0.025f || c[2] < -0.10f) { s_down[hnd] = 0; s_rep_id[hnd] = -1; fm_sfx_play(FM_SFX_TICK, 0.30f, 0.0f); continue; }
            const uint32_t now = SDL_GetTicks();
            if (s_rep_id[hnd] >= 0 && s_menu_open && (int32_t)(now - s_rep_next[hnd]) >= 0) {
                if (menu_adjust(s_rep_id[hnd], s_rep_dir[hnd])) {
                    s_menu_dirty = 1;
                    fm_sfx_play(FM_SFX_TICK, 0.45f, s_rep_dir[hnd] > 0 ? 0.4f : -0.4f);
                }
                s_rep_next[hnd] = now + ((now - s_rep_t0[hnd]) > 1500u ? 70u : 150u);
            }
            continue;
        }
        if (!inside || c[2] > 0.012f || c[2] < -0.06f) continue;
        s_down[hnd] = 1; s_rep_id[hnd] = -1;
        fm_sfx_play(FM_SFX_CLICK, 0.85f, 0.0f);   /* contact, before whatever the press does */
        if (s_down[1 - hnd]) continue;   /* one finger at a time */
        const int px = (int)((c[0] / s_menu_w + 0.5f) * MENU_TW), py = (int)((0.5f - c[1] / s_menu_w) * MENU_TH);
        buzz((uint32_t)hnd, 0.6f, 30u);
        s_menu_dirty = 1;
        if (py < 50) {                                   /* title bar: back */
            if (s_menu_page == MP_MAIN) menu_close();
            else { s_menu_page = menu_parent(s_menu_page); fm_sfx_play(FM_SFX_CLICK, 0.5f, 0.0f); }
            continue;
        }
        if (py > MENU_TH - 44) { menu_close(); continue; }   /* bottom bar: resume */
        const signed char *items = menu_items(s_menu_page);
        int n = 0;
        while (n < MENU_ROWS && items[n] != MI_END) n++;
        const int row = (py - 56) / 36;
        if (py < 56 || row >= n) continue;
        s_menu_sel[s_menu_page] = row;
        const int id = items[row];
        char val[64];
        menu_value(id, val, sizeof val);
        const int steps = val[0] && strcmp(val, ">") && strcmp(val, "PRESS A") && !strstr(val, "SO FAR") && !strstr(val, "FOLDED");
        if (steps && px > MENU_TW / 2) {
            int dir = px < MENU_TW * 3 / 4 ? -1 : 1;
            if (menu_adjust(id, dir)) fm_sfx_play(FM_SFX_TICK, 0.5f, dir > 0 ? 0.4f : -0.4f);
            s_rep_id[hnd] = id; s_rep_dir[hnd] = dir;
            s_rep_t0[hnd] = SDL_GetTicks(); s_rep_next[hnd] = s_rep_t0[hnd] + 400u;
            log_line("MENU touch: %s %s", menu_name(id), dir > 0 ? "up" : "down");
        } else {
            log_line("MENU touch: %s", menu_name(id));
            menu_press(id);
        }
    }
}

/* Once per frame (eye 0). */
static void menu_update(const PSXModOpenXRSceneEye *e, float dt) {
    static int s_menu_btn_was = 1, s_a_was = 1, s_b_was = 1, s_env_done;
    static uint32_t s_frame_count_menu;
    const PSXModOpenXRInput *in = &e->input;
    s_scene_ms = SDL_GetTicks();
    if (!s_env_done) {   /* test hook: FM573_VR_MENU_OPEN=page opens the menu at start (vr_preview) */
        s_env_done = 1;
        const char *m = getenv("FM573_VR_MENU_OPEN");
        if (m && *m) { menu_open(e); s_menu_page = atoi(m) % MP_N; s_menu_sel[s_menu_page] = 1 % MENU_ROWS; }
    }
    const int menu_btn = in->focused && (in->buttons[0] & PSX_MOD_XR_MENU);
    if (menu_btn && !s_menu_btn_was) { if (s_menu_open) menu_close(); else menu_open(e); }
    s_menu_btn_was = menu_btn;
    const int a = in->focused && ((in->buttons[1] & PSX_MOD_XR_PRIMARY) || (in->buttons[0] & PSX_MOD_XR_PRIMARY));
    const int b = in->focused && (in->buttons[1] & PSX_MOD_XR_SECONDARY);
    if (!s_menu_open) { s_a_was = a; s_b_was = b; menu_repeat(0, 0, dt); menu_repeat(1, 0, dt); menu_touch_update(); return; }
    menu_touch_update();
    if (!s_menu_open) { s_a_was = a; s_b_was = b; return; }
    float sx = 0.0f, sy = 0.0f;
    for (int h = 0; h < 2; h++) {
        if (!in->focused || !in->active[h]) continue;
        if (fabsf(in->stick[h][0]) > fabsf(sx)) sx = in->stick[h][0];
        if (fabsf(in->stick[h][1]) > fabsf(sy)) sy = in->stick[h][1];
    }
    const signed char *items = menu_items(s_menu_page);
    int n = 0;
    while (n < MENU_ROWS && items[n] != MI_END) n++;
    int *sel = &s_menu_sel[s_menu_page];
    const int dv = menu_repeat(0, sy > 0.6f ? -1 : sy < -0.6f ? 1 : 0, dt);   /* stick up = the line above */
    const int dh = menu_repeat(1, fabsf(sx) > fabsf(sy) ? (sx > 0.6f ? 1 : sx < -0.6f ? -1 : 0) : 0, dt);
    if (dv && n) {
        *sel = (*sel + dv + n) % n;
        s_menu_dirty = 1;
        fm_sfx_play(FM_SFX_TICK, 0.35f, 0.0f);
    }
    if (dh && n && menu_adjust(items[*sel], dh)) {
        s_menu_dirty = 1;
        fm_sfx_play(FM_SFX_TICK, 0.5f, dh > 0 ? 0.4f : -0.4f);
    }
    if (a && !s_a_was && n) {
        menu_press(items[*sel]);
        s_menu_dirty = 1;
        fm_sfx_play(FM_SFX_CLICK, 0.6f, 0.0f);
    }
    if (b && !s_b_was) {
        if (s_menu_page == MP_MAIN) menu_close();
        else { s_menu_page = menu_parent(s_menu_page); s_menu_dirty = 1; fm_sfx_play(FM_SFX_CLICK, 0.5f, 0.0f); }
    }
    s_a_was = a; s_b_was = b;
    if (s_menu_open && (s_frame_count_menu++ & 15u) == 0) s_menu_dirty = 1;   /* values that move by themselves (log marks, sliders on the plates) */
}

static void menu_draw(void) {
    if (!s_menu_open) return;
    if (s_menu_dirty) { menu_render(); s_menu_dirty = 0; }
    if (s_menu_ontop) glDisable(GL_DEPTH_TEST);   /* nothing clear even close up: over everything */
    draw_box_in(s_menu_at, 0, 0, -0.012f, s_menu_w + 0.03f * s_menu_w / MENU_W, s_menu_w + 0.03f * s_menu_w / MENU_W, 0.020f, 0.03f, 0.03f, 0.04f, 0);   /* a dark backing */
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_menu_tex);
    draw_box_in(s_menu_at, 0, 0, 0, s_menu_w, s_menu_w, 0.001f, 1.0f, 1.0f, 1.0f, 1);
    if (s_cursor_on) {   /* fingertip cursor: 3.2 cm wide at 8 cm away, 1 cm on contact; white to green */
        float z = s_cursor_z < 0.0f ? 0.0f : s_cursor_z > 0.08f ? 0.08f : s_cursor_z;
        float k = z / 0.08f, sz = 0.010f + 0.022f * k;
        float r = s_cursor_down ? 0.2f : 0.35f + 0.65f * k, g = 1.0f, b = s_cursor_down ? 0.3f : 0.35f + 0.65f * k;
        draw_box_in(s_menu_at, s_cursor_x, s_cursor_y, 0.0015f, sz, sz, 0.0008f, r * 0.15f, g * 0.15f, b * 0.15f, 2);  /* dark rim */
        draw_box_in(s_menu_at, s_cursor_x, s_cursor_y, 0.0020f, sz * 0.7f, sz * 0.7f, 0.0008f, r, g, b, 2);
    }
    if (s_menu_ontop) glEnable(GL_DEPTH_TEST);
}

/* The emulation thread's side of the pause: hold while the menu is open
 * and the headset is still drawing. */
static int pause_keep(void *user) {
    (void)user;
    if (!s_paused) return 0;
    if ((uint32_t)(SDL_GetTicks() - s_scene_ms) > 2000u) { s_paused = 0; return 0; }   /* the headset stopped: let the game go */
    return 1;
}

/* ------------------------------------------------- A/B: desktop mirror vsync */
static void ab_set(int mode, const char *why) {
    s_ab_mode = psx_mod_openxr_mirror_vsync(mode) ? 1 : 0;
    s_ab_since = SDL_GetPerformanceCounter();
    s_ab_block++;
    log_line("AB %s (%s), block %d: desktop mirror %s", s_ab_mode ? "old" : "fix", why, s_ab_block,
             s_ab_mode ? "waits for the monitor's vsync (old behaviour)" : "swaps without vsync (the fix)");
    printf("[fm_vr] A/B: %s (%s)\n", s_ab_mode ? "old behaviour, mirror with vsync" : "the fix, mirror without vsync", why);
}

static void ab_update(const mat4 glove[2], const int glove_ok[2]) {
    if (s_ab_mode < 0) ab_set(psx_mod_openxr_mirror_vsync(-1), s_ab_period > 0.0f ? "start, auto" : "start");
    if (s_ab_period > 0.0f &&
        (double)(SDL_GetPerformanceCounter() - s_ab_since) / (double)SDL_GetPerformanceFrequency() >= (double)s_ab_period)
        ab_set(!s_ab_mode, "auto");
    /* A glove on the monitor's screen (0.24 x 0.12 m) switches. */
    for (int hnd = 0; hnd < 2; hnd++) {
        if (!glove_ok[hnd] || !s_perf_on || !s_perf_at_ok || s_fit) { s_ab_touch[hnd] = 0; continue; }
        float ball[3], c[3];
        m_point(&glove[hnd], 0, 0, GLOVE_BALL_Z, ball);
        m_point_into(&s_perf_at, ball, c);
        const int over = fabsf(c[0]) < 0.12f + 0.02f && fabsf(c[1]) < 0.06f + 0.02f;
        if (s_ab_touch[hnd]) {
            if (!over || c[2] > GLOVE_BALL_R + 0.035f) s_ab_touch[hnd] = 0;   /* lift clear to touch again */
            continue;
        }
        if (over && c[2] < GLOVE_BALL_R + 0.008f && c[2] > -0.06f && !s_ab_touch[1 - hnd]) {
            s_ab_touch[hnd] = 1;
            ab_set(!s_ab_mode, "touched the monitor");
            buzz((uint32_t)hnd, 0.8f, 45u);
            fm_sfx_play(FM_SFX_CLICK, 0.8f, 0.8f);
        }
    }
}

/* ----------------------------------------------------------------- cords */
/* The real gloves are tethered to the cabinet. Each cord is a rope of
 * CORD_N points (Verlet: each point keeps its velocity, gravity pulls it,
 * then neighbours are pulled back to their spacing a few times over), worked
 * in the cabinet frame. Its first point is fixed at the glove holder, its
 * last at the glove's cuff; it lies on the panel top, drapes over the roll,
 * hangs in front of the lower body and can lie on the floor. Nothing else
 * stops it (the bars, the other cord, the player). Off by default (an
 * option for the menu to come): FM573_VR_CORDS=1 shows them;
 * FM573_VR_CORD_LEN sets the length. */
static float s_cord[2][CORD_N][3], s_cord_prev[2][CORD_N][3];
static int s_cord_init[2];

static mat4 m_inv_rigid(mat4 a) {   /* inverse of a rotation + translation */
    mat4 r = m_identity();
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) r.m[j * 4 + i] = a.m[i * 4 + j];
    for (int i = 0; i < 3; i++) r.m[12 + i] = -(r.m[i] * a.m[12] + r.m[4 + i] * a.m[13] + r.m[8 + i] * a.m[14]);
    return r;
}

static void cord_anchor(int hnd, float p[3]) {
    p[0] = (hnd ? 1.0f : -1.0f) * 0.215f; p[1] = BUTTON_Y + 0.012f; p[2] = -0.120f;   /* front of the glove holder */
}

/* Keep a point out of the cabinet: the panel top, the roll, the lower front,
 * the floor. Cabinet frame. */
static void cord_collide(float *q) {
    const float r = CORD_R;
    if (q[1] < r) q[1] = r;
    float ax = fabsf(q[0]);
    if (ax < 0.300f && q[2] < -(ROLL_DEPTH + 0.010f) && q[2] > -COLUMN_DEPTH && q[1] < BUTTON_Y + r && q[1] > BUTTON_Y - 0.06f)
        q[1] = BUTTON_Y + r;                                         /* panel top */
    if (ax < ROLL_HALF + 0.016f) {                                    /* the roll */
        float dy = q[1] - ROLL_Y, dz = q[2] + ROLL_DEPTH, d = sqrtf(dy * dy + dz * dz), rr = ROLL_R + 0.003f + r;
        if (d < rr && d > 1e-5f) { q[1] = ROLL_Y + dy * rr / d; q[2] = -ROLL_DEPTH + dz * rr / d; }
    }
    if (ax < CAB_W * 0.5f && q[1] < ROLLZONE_Y0 && q[2] < -(LOWER_DEPTH - r) && q[2] > -(LOWER_DEPTH + 0.10f))
        q[2] = -(LOWER_DEPTH - r);                                   /* lower front */
}

static void cord_step(int hnd, const float end[3], float dt, int iters) {
    float (*p)[3] = s_cord[hnd], (*o)[3] = s_cord_prev[hnd];
    float a[3];
    cord_anchor(hnd, a);
    const float seg = s_cord_len / (float)(CORD_N - 1), damp = 0.985f, g = -9.81f * dt * dt;
    for (int i = 1; i < CORD_N - 1; i++)
        for (int k = 0; k < 3; k++) {
            float v = (p[i][k] - o[i][k]) * damp;
            o[i][k] = p[i][k];
            p[i][k] += v + (k == 1 ? g : 0.0f);
        }
    for (int it = 0; it < iters; it++) {
        memcpy(p[0], a, sizeof a);
        memcpy(p[CORD_N - 1], end, 3 * sizeof(float));
        for (int i = 0; i < CORD_N - 1; i++) {
            float d[3] = { p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1], p[i + 1][2] - p[i][2] };
            float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (len < 1e-6f) continue;
            float f = (len - seg) / len;
            /* The two ends are pinned: the point next to one takes the whole correction. */
            float wa = i == 0 ? 0.0f : 0.5f, wb = i + 1 == CORD_N - 1 ? 0.0f : 0.5f;
            if (i == 0) wb = 1.0f;
            if (i + 1 == CORD_N - 1) wa = 1.0f;
            for (int k = 0; k < 3; k++) { p[i][k] += d[k] * f * wa; p[i + 1][k] -= d[k] * f * wb; }
        }
        for (int i = 1; i < CORD_N - 1; i++) cord_collide(p[i]);
    }
    memcpy(p[0], a, sizeof a);
    memcpy(p[CORD_N - 1], end, 3 * sizeof(float));
}

/* Once a frame (eye 0): move each cord's glove end to the glove's cuff and
 * step the rope. A glove that is not tracked leaves its cord where it was. */
static void cords_update(const mat4 glove[2], const int glove_ok[2], float dt) {
    if (s_cord_on <= 0.0f) return;
    mat4 inv = m_inv_rigid(s_cab);
    for (int h = 0; h < 2; h++) {
        if (!glove_ok[h]) continue;
        float w[3], end[3];
        m_point(&glove[h], 0, 0, CORD_CUFF, w);
        m_point(&inv, w[0], w[1], w[2], end);
        if (!s_cord_init[h]) {
            /* Start straight from the holder to the glove, then let it settle. */
            float a[3];
            cord_anchor(h, a);
            for (int i = 0; i < CORD_N; i++)
                for (int k = 0; k < 3; k++) s_cord[h][i][k] = s_cord_prev[h][i][k] = a[k] + (end[k] - a[k]) * (float)i / (float)(CORD_N - 1);
            for (int n = 0; n < 240; n++) cord_step(h, end, 1.0f / 90.0f, 12);
            s_cord_init[h] = 1;
        }
        /* Two substeps a frame keep fast punches from stretching it. */
        cord_step(h, end, dt * 0.5f, 12);
        cord_step(h, end, dt * 0.5f, 12);
    }
}

static void cords_draw(const int glove_ok[2]) {
    (void)glove_ok;
    if (s_cord_on <= 0.0f) return;
    for (int h = 0; h < 2; h++) {
        if (!s_cord_init[h]) continue;
        for (int i = 0; i < CORD_N - 1; i++) {
            const float *a = s_cord[h][i], *b = s_cord[h][i + 1];
            float z[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
            float len = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
            if (len < 1e-5f) continue;
            for (int k = 0; k < 3; k++) z[k] /= len;
            float t[3] = { fabsf(z[1]) < 0.9f ? 0.0f : 1.0f, fabsf(z[1]) < 0.9f ? 1.0f : 0.0f, 0.0f };
            float x[3] = { t[1] * z[2] - t[2] * z[1], t[2] * z[0] - t[0] * z[2], t[0] * z[1] - t[1] * z[0] };
            float xl = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
            for (int k = 0; k < 3; k++) x[k] /= xl;
            float y[3] = { z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
            float ext = CORD_R;   /* overlap the joints so a bend shows no gap */
            mat4 m = m_identity();
            for (int k = 0; k < 3; k++) {
                m.m[k] = x[k] * CORD_R; m.m[4 + k] = y[k] * CORD_R; m.m[8 + k] = z[k] * (len + 2.0f * ext);
                m.m[12 + k] = a[k] - z[k] * ext;
            }
            draw_mesh(&s_cyl, m_mul(s_cab, m), 0.035f, 0.035f, 0.038f, 0);
        }
    }
}

/* The cabinet's lit and moving parts; the rest is the s_cabinet mesh. */
static void draw_cabinet_live(const PSXModOpenXRSceneEye *e, uint8_t lamps) {
    const int bare = !s_cab_on;   /* no cabinet (CABINET button): only what the player uses is drawn */
    /* The picture. */
    {
        const float sw = k_screen[s_screen_mode].w, sh = k_screen[s_screen_mode].h, sy = k_screen[s_screen_mode].y,
                    sz = -k_screen[s_screen_mode].depth;
        if (s_screen_mode != 0 && !bare)   /* the cabinet's own tube stays, dark, behind a bigger picture */
            draw_box_in(s_deck, 0, MONITOR_Y, -MONITOR_BACK, MONITOR_W, MONITOR_H, 0.002f, 0.01f, 0.01f, 0.012f, 2);
        if (s_screen_mode == SCREEN_BARE)  /* the floating tube's dark casing, a little larger, just behind the picture */
            draw_box_in(s_deck, 0, sy, sz - 0.03f, sw + 0.06f, sh + 0.06f, 0.05f, 0.012f, 0.012f, 0.015f, 0);
        if (e->game_texture) {
            p_glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, e->game_texture);
            if (s_screen_mode >= SCREEN_WALL) {         /* projected light on a wall: flat, a touch dimmer */
                draw_box_in(s_deck, 0, sy, sz, sw, sh, 0.002f, 0.92f, 0.92f, 0.92f, 1);
            } else if (s_crt > 0) {
                uint32_t lines = s_disp_lines ? s_disp_lines : 240u;
                p_glUniform4f(u_crt, s_crt > 1 ? 1.7f : 1.0f, (float)lines, 330.0f, s_crt > 1 ? 0.16f : 0.10f);
                draw_box_in(s_deck, 0, sy, sz, sw, sh, 0.002f, 1, 1, 1, 11);
            } else {
                draw_box_in(s_deck, 0, sy, sz, sw, sh, 0.002f, 1, 1, 1, 1);
            }
        } else {
            draw_box_in(s_deck, 0, sy, sz, sw, sh, 0.002f, 0.01f, 0.01f, 0.012f, 2);
        }
    }
    /* Marquee: the dot-matrix display, as the game last loaded it into the
     * board (runtime573 decodes the port). One texel per dot; the texture's
     * bottom row is the display's bottom row. */
    if (s_board && e->eye == 0) {
        static uint32_t s_dot_frames = 0xFFFFFFFFu;
        const sys573_outputs *o = sys573_get_outputs(s_board);
        if (o->dot_frames != s_dot_frames) {
            static uint8_t px[SYS573_DOT_ROWS * SYS573_DOT_COLS * 4];
            s_dot_frames = o->dot_frames;
            for (int row = 0; row < SYS573_DOT_ROWS; row++) {
                uint64_t r = (s_dot_flags & 4) ? o->dot_green[row] : o->dot_red[row];
                uint64_t g = (s_dot_flags & 4) ? o->dot_red[row] : o->dot_green[row];
                int ty = (s_dot_flags & 2) ? row : SYS573_DOT_ROWS - 1 - row;
                for (int col = 0; col < SYS573_DOT_COLS; col++) {
                    int bit = SYS573_DOT_COLS - 1 - col;
                    int tx = (s_dot_flags & 1) ? SYS573_DOT_COLS - 1 - col : col;
                    uint8_t *t = &px[(ty * SYS573_DOT_COLS + tx) * 4];
                    t[0] = ((r >> bit) & 1) ? 255 : 0;
                    t[1] = ((g >> bit) & 1) ? 255 : 0;
                    t[2] = 0; t[3] = 255;
                }
            }
            glBindTexture(GL_TEXTURE_2D, s_dot_tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SYS573_DOT_COLS, SYS573_DOT_ROWS, GL_RGBA, GL_UNSIGNED_BYTE, px);
        }
    }
    mat4 mq;
    fm_model_marquee_frame(mq.m);
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_dot_tex);
    p_glUniform2f(u_dots, (float)SYS573_DOT_COLS, (float)SYS573_DOT_ROWS);
    p_glUniform1f(u_mq, s_mq_gain);   /* marquee brightness: the dots and (marquee_lights_update) the light they throw */
    if (!bare) draw_box_in(m_mul(s_cab, mq), 0, 0, MARQUEE_LED_Z, MARQUEE_LED_W, MARQUEE_LED_H, 0.002f, 0.13f, 0.035f, 0.012f, 3);
    /* Start (round, green lamp) between the two Select arrows (one lamp).
     * A button that is held, by a glove or from the controller, sinks and
     * lights. */
    uint32_t down = s_vr_touch | s_vr_buttons;
    int start_lit = (lamps & SYS573_LAMP_START) != 0 || (down & SYS573_BTN_START);
    mat4 up = m_rot_x(-1.5708f);    /* prism axis +z -> +y */
    float h = BUTTON_H - ((down & SYS573_BTN_START) ? BUTTON_TRAVEL : 0.0f);
    draw_mesh(&s_cyl, m_mul(s_cab, m_mul(m_translate(0, BUTTON_Y, -BUTTON_DEPTH), m_mul(up, m_scale(0.030f, 0.030f, h)))),
              start_lit ? 0.2f : 0.06f, start_lit ? 1.0f : 0.50f, start_lit ? 0.3f : 0.12f, start_lit ? 2 : 0);
    for (int i = -1; i <= 1; i += 2) {
        uint32_t bit = i < 0 ? SYS573_BTN_SELECT_L : SYS573_BTN_SELECT_R;
        int lit = (lamps & SYS573_LAMP_SELECT) != 0 || (down & bit);
        h = BUTTON_H - ((down & bit) ? BUTTON_TRAVEL : 0.0f);
        /* A 3-sided prism has a corner on +x: turn it to point outward. */
        mat4 turn = m_rot_z(i > 0 ? 0.0f : 3.14159265f);
        draw_mesh(&s_prism, m_mul(s_cab, m_mul(m_translate((float)i * BUTTON_DX, BUTTON_Y, -BUTTON_DEPTH),
                                               m_mul(up, m_mul(turn, m_scale(0.032f, 0.032f, h))))),
                  lit ? 1.0f : 0.55f, lit ? 0.75f : 0.36f, lit ? 0.1f : 0.05f, lit ? 2 : 0);
    }
    /* With the cabinet gone, a small shelf under the Start and Select buttons. */
    if (bare)
        draw_box_in(s_cab, 0, BUTTON_Y - 0.012f, -BUTTON_DEPTH, 2.0f * BUTTON_DX + 0.12f, 0.020f, 0.11f, 0.045f, 0.045f, 0.050f, 0);
    /* The option plates on their arc round the player (folded ones: just their icon). */
    for (int k = 0; k < PLATES; k++)
        if (plate_open(k)) draw_mesh(&s_plate_mesh[k], s_plate[k], 1, 1, 1, 0);
    plates_fold_draw();
    /* Sliders: each knob, and a bright and a dim marker at the ends of its
     * track (white for the room lights on the right, red for the pad lamps
     * on the left, violet for the blacklight beside it). They glow a little
     * so they can be found in a dark room. */
    for (int i = 0; i < SLIDERS; i++) {
        static const float knob[SLIDERS][3] = { { 0.95f, 0.85f, 0.55f }, { 0.95f, 0.22f, 0.14f }, { 0.62f, 0.30f, 1.00f }, { 0.35f, 0.85f, 0.95f }, { 0.40f, 0.95f, 0.45f } };
        static const float mark[SLIDERS][3] = { { 0.85f, 0.85f, 0.75f }, { 0.85f, 0.09f, 0.05f }, { 0.55f, 0.25f, 0.95f }, { 0.30f, 0.80f, 0.90f }, { 0.35f, 0.85f, 0.40f } };
        float x = slider_x(i), t = slider_pos(i), z = -(SLIDER_DEPTH - 0.013f);
        if (!plate_open(plate_at(x))) continue;
        const mat4 P = s_plate[plate_at(x)];
        float k = s_slider_hand[i] >= 0 ? 1.0f : 0.55f;
        draw_box_in(P, x, SLIDER_Y0 + (SLIDER_Y1 - SLIDER_Y0) * t, z, 0.058f, 0.026f, 0.026f,
                    knob[i][0] * k, knob[i][1] * k, knob[i][2] * k, 2);
        if (i == 3) label_draw(LABEL_PADS, x, SLIDER_Y1 + 0.045f);   /* these sliders are labelled instead */
        else if (i == 4) label_draw(LABEL_HEIGHT, x, SLIDER_Y1 + 0.045f);
        else if (i == 1) label_draw(LABEL_LAMPS, x, SLIDER_Y1 + 0.045f);
        else if (i == 2) label_draw(LABEL_BLACK, x, SLIDER_Y1 + 0.045f);
        else draw_box_in(P, x, SLIDER_Y1 + 0.045f, -(SLIDER_DEPTH - 0.001f), 0.030f, 0.030f, 0.002f, mark[i][0], mark[i][1], mark[i][2], 2);
        draw_box_in(P, x, SLIDER_Y0 - 0.045f, -(SLIDER_DEPTH - 0.001f), 0.014f, 0.014f, 0.002f,
                    mark[i][0] * 0.26f, mark[i][1] * 0.26f, mark[i][2] * 0.26f, 2);
    }
    if (plate_open(1)) hand_panel_draw();
    if (plate_open(6)) autoplay_panel_draw();
    if (plate_open(2)) picture_panel_draw();
    if (plate_open(7)) pop_panel_draw();
    if (bare) return;
    /* The coin button (hits_update), where the little coin lamp was: red, lit
     * a little, brighter and sunk while pressed; a dark ring round it. */
    {
        const int pressed = s_coin_btn_down[0] || s_coin_btn_down[1];
        const float h = COIN_BTN_H - (pressed ? BUTTON_TRAVEL : 0.0f);
        draw_mesh(&s_cyl, m_mul(s_cab, m_mul(m_translate(COIN_BTN_X, COIN_BTN_Y, COIN_BTN_FACE - 0.001f), m_scale(COIN_BTN_D + 0.010f, COIN_BTN_D + 0.010f, 0.003f))),
                  0.05f, 0.05f, 0.055f, 0);
        draw_mesh(&s_cyl, m_mul(s_cab, m_mul(m_translate(COIN_BTN_X, COIN_BTN_Y, COIN_BTN_FACE), m_scale(COIN_BTN_D, COIN_BTN_D, h))),
                  pressed ? 1.0f : 0.60f, pressed ? 0.12f : 0.05f, pressed ? 0.08f : 0.03f, 2);
    }
    /* Artwork from the user's photos, if there: the POP topper (a light box,
     * so drawn unlit at its own brightness) and the instruction card on the
     * yellow panel under the monitor (printed, so lit by the lamps, with a
     * little light of its own so it can be read in the dark recess). */
    if (s_marquee_loaded != s_marquee_gen) art_ensure();   /* a marquee image picked in the launcher */
    if (s_art_topper) {
        float g = 0.90f * s_topper_gain;
        draw_mesh(&s_topper, s_cab, 1, 1, 1, 0);
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s_art_topper);
        draw_box_in(s_cab, 0, TOPPER_ART_Y, -(TOPPER_ART_DEPTH + 0.001f), TOPPER_ART_W, TOPPER_ART_H, 0.002f, g, g, g, 1);
    }
    if (s_art_card) {
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s_art_card);
        p_glUniform1f(u_glow, 0.10f);
        draw_box_in(s_cab, 0, fm_model_card_y(), -(fm_model_card_depth() - 0.0006f), CARD_W, CARD_H, 0.0006f, 1, 1, 1, 6);
    }
}

/* One pad's body (shell and lamp), with alpha a (1 = solid). */
static void draw_pad_body(int pad, uint8_t lamps, float a) {
    mat4 f = pad_frame(pad, pad_shown(pad));
    int lit = (lamps >> pad) & 1;
    if (s_pad_shell.count) {
        /* The pad itself never changes colour. Its lamp is the LED board
         * down in the pocket on the hinge side: that glows red when lit
         * and lights the pocket's walls (lights_update). */
        draw_mesh_a(pad_shell(), f, PAD_RED, a, 0);
        /* The replica shell is open behind the lamp (the real pad's LED
         * board closes it). A black plate the shape of the board's holder,
         * a little larger and just behind it, shuts the hole so the lamp
         * cannot be seen from the back of the pad. */
        draw_mesh_a(pad_led(), m_mul(f, m_mul(m_translate(PAD_LAMP_X, 0, -0.007f),
                                               m_mul(m_scale(1.14f, 1.10f, 1.0f), m_translate(-PAD_LAMP_X, 0, 0)))),
                    0.02f, 0.02f, 0.022f, a, 0);
        if (lit) {   /* s_lamp: 0 dark .. 1 full red .. 2 white-hot */
            float k = s_lamp < 1.0f ? s_lamp : 1.0f, over = s_lamp > 1.0f ? s_lamp - 1.0f : 0.0f;
            /* It glows toward the front of the pad only. */
            p_glUniform4f(u_front, f.m[8], f.m[9], f.m[10], 1.0f);
            draw_mesh_a(pad_led(), f, k, k * 0.07f + over * 0.45f, k * 0.04f + over * 0.30f, a < 1.0f ? 0.5f + 0.5f * a : 1.0f, 2);
            p_glUniform4f(u_front, 0, 0, 0, 0);
        } else {
            draw_mesh_a(pad_led(), f, 0.20f, 0.02f, 0.02f, a, 0);
        }
    } else {
        draw_mesh_a(&s_cube, m_mul(f, m_mul(m_translate(PAD_LEN * 0.5f, 0, PAD_THICK * 0.5f),
                                            m_scale(PAD_LEN, PAD_WIDE, PAD_THICK))),
                    lit ? 1.0f : 0.80f, lit ? 0.25f : 0.10f, lit ? 0.15f : 0.08f, a, lit ? 2 : 0);
    }
}

/* The pads: the hinge brackets, and the bodies here while they are solid
 * (see-through pads are drawn at the end, draw_pads_see_through). */
static void draw_pads(uint8_t lamps) {
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) {
        /* Hinge bracket on the recess wall. */
        mat4 hinge = pad_frame(pad, 0);
        draw_mesh(&s_cube, m_mul(hinge, m_mul(m_translate(-PAD_GAP, 0, 0.0f), m_scale(0.03f, 0.10f, 0.03f))),
                  0.06f, 0.06f, 0.065f, 0);
        if (s_pad_see <= 0.001f) draw_pad_body(pad, lamps, 1.0f);
    }
}

/* See-through pads (PADS slider), after everything solid and the game's
 * layers: first their depth alone, so only each pad's nearest surface is
 * blended (no inner walls showing through), then their colour over what is
 * behind them. */
static void draw_pads_see_through(uint8_t lamps) {
    if (s_pad_see <= 0.001f) return;
    const float a = 1.0f - (1.0f - PAD_SEE_MIN_ALPHA) * s_pad_see;
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) draw_pad_body(pad, lamps, 1.0f);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (int pad = 0; pad < SYS573_PAD_COUNT; pad++) draw_pad_body(pad, lamps, a);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

static int scene_draw_inner(const PSXModOpenXRSceneEye *e);
/* A controller in the hand wins over hand tracking (user, Quest v0.31: "the
 * left quest menu button should open the options menu. The options menu
 * should be navigable with the controllers"): with hands and controllers at
 * once the Quest kept reporting the hand holding a controller as tracked,
 * flickering on and off several times a second, and a tracked hand's buttons
 * and sticks are thrown away (below). Now a controller that was used in the
 * last CTL_HOLD_MS (a button, the trigger, the grip or the stick; not the
 * presses the Quest makes up from a bare hand's pinches) holds its hand: the
 * hand's joints are ignored until it has been left alone that long. */
#define CTL_HOLD_MS 3000u
static uint32_t s_ctl_live_ms[2];
static int s_ctl_held[2];
static void controllers_vs_hands(const PSXModOpenXRInput *raw, PSXModOpenXRHandJoints *hj, int eye) {
    const uint32_t now = SDL_GetTicks();
    for (int h = 0; h < 2; h++) {
        const int used = raw->focused && raw->active[h] &&
            (raw->buttons[h] || raw->trigger[h] > 0.10f || raw->squeeze[h] > 0.10f ||
             fabsf(raw->stick[h][0]) > 0.25f || fabsf(raw->stick[h][1]) > 0.25f);
        const int made_up = hj && hj->supported && hj->active[h] &&
            (hj->aim_status[h] & (PSX_MOD_XR_AIM_INDEX_PINCHING | 0x008u | 0x010u | 0x020u |
                                  PSX_MOD_XR_AIM_SYSTEM_GESTURE | PSX_MOD_XR_AIM_MENU_PRESSED)) != 0;
        if (used && !made_up) s_ctl_live_ms[h] = now ? now : 1u;
        const int held = raw->active[h] && s_ctl_live_ms[h] && (uint32_t)(now - s_ctl_live_ms[h]) < CTL_HOLD_MS;
        if (eye == 0 && held != s_ctl_held[h])
            log_line("%s controller %s", h ? "right" : "left", held ? "in hand: hand tracking ignored for this hand" : "left alone: hand tracking may take over");
        if (eye == 0) s_ctl_held[h] = held;
        if (held && hj) hj->active[h] = 0;
    }
}
/* The scene, timed for the performance monitor: CPU time for both eyes,
 * and GPU time from a timer query (while the monitor is shown). */
static int scene_draw(const PSXModOpenXRSceneEye *e_in, void *user) {
    (void)user;
    /* Hand tracking: the Quest turns hand gestures (pinches, the palm menu)
     * into controller buttons; they opened the pause menu and the glove-fit
     * mode (golden gloves) by themselves. While a hand is tracked, no
     * buttons, triggers or sticks. */
    PSXModOpenXRSceneEye ev = *e_in;
    const PSXModOpenXRSceneEye *e = &ev;
    {
        PSXModOpenXRHandJoints hj; memset(&hj, 0, sizeof hj); hj.struct_size = sizeof hj;
        if (psx_mod_openxr_hand_joints(&hj) && hj.supported) {
            controllers_vs_hands(&e_in->input, &hj, e_in->eye);
            /* Per hand: with hands and controllers at once, the other hand
             * may hold a controller whose buttons stay live. */
            for (int h = 0; h < 2; h++) {
                if (!hj.active[h]) continue;
                ev.input.buttons[h] = 0;
                ev.input.trigger[h] = ev.input.squeeze[h] = 0.0f;
                ev.input.stick[h][0] = ev.input.stick[h][1] = 0.0f;
            }
            if (hj.active[0] && hj.active[1] && s_fit) { s_fit = 0; s_fit_hold = 0; }
            /* Meta's menu gesture (left palm toward you, pinch): the menu button. */
            static int s_pinch_menu_was;
            const int pm = hj.active[0] && (hj.aim_status[0] & PSX_MOD_XR_AIM_MENU_PRESSED) != 0;
            if (pm) ev.input.buttons[0] |= PSX_MOD_XR_MENU;
            if (pm && !s_pinch_menu_was && e_in->eye == 0) log_line("MENU gesture (left palm pinch)");
            if (e_in->eye == 0) s_pinch_menu_was = pm;
        }
    }
    uint64_t t0 = SDL_GetPerformanceCounter();
    int q = ((s_perf_on || s_log || s_lt.on) && s_ready == 1) ? perf_gpu_begin() : -1;
    s_perf_count = e->eye == 0;
    int r = scene_draw_inner(e);
    s_perf_count = 0;
    perf_gpu_end(q);
    s_perf_cpu_ticks += SDL_GetPerformanceCounter() - t0;
    return r;
}

static int scene_draw_inner(const PSXModOpenXRSceneEye *e) {
    if (s_ready < 0) s_ready = gl_setup();
    if (!s_ready) return 0;
    mat4 view, proj;
    memcpy(view.m, e->view, sizeof view.m);
    memcpy(proj.m, e->projection, sizeof proj.m);
    s_vp = m_mul(proj, view);
    frustum_from_vp(s_vp.m);   /* this eye's own; kept up with culling off too, so turning it on meets no stale planes */

    /* Gloves first: what they press shows on the buttons drawn below. If the
     * grip pose is not tracked but the aim pose is, the glove is drawn blue
     * at the aim pose and still punches. */
    const PSXModOpenXRHands hands = e->hands;   /* located with this frame's views */
    mat4 glove[2];
    int glove_ok[2] = { 0, 0 }, pose_kind[2] = { -1, -1 }, pose_active[2] = { 0, 0 };
    if (hands.struct_size == sizeof hands && hands.focused)
        for (int hnd = 0; hnd < 2; hnd++)
            glove_ok[hnd] = glove_frame(&hands, hnd, &glove[hnd], &pose_kind[hnd], &pose_active[hnd]);
    /* Hand tracking: a hand with no tracked controller but tracked joints
     * (the controllers are put down) is placed from its palm instead. */
    s_hj.struct_size = sizeof s_hj;
    if (!psx_mod_openxr_hand_joints(&s_hj)) s_hj.supported = 0;
    for (int h = 0; h < 2; h++) if (s_ctl_held[h]) s_hj.active[h] = 0;   /* a controller in that hand (controllers_vs_hands) */
    for (int hnd = 0; hnd < 2; hnd++) {
        static int s_palm_was[2];
        /* The tracked hand wins over the controller pose: with the controllers
         * put down the Quest still reports grip and aim poses, made up from the
         * hand, so "no tracked controller" never happens (seen 2026-11-24). */
        mat4 pf;
        int palm = palm_frame(hnd, &pf);
        /* Fast punches (bare hands): the punch ball leads the tracked palm by
         * s_hand_lead seconds along its velocity (the hand is seen a little
         * late), and if tracking drops out mid-punch the ball coasts on along
         * the last velocity for up to s_hand_coast seconds. Only the ball:
         * the hand is still drawn where the headset sees it. */
        static mat4 s_palm_last[2];
        static uint64_t s_palm_last_t[2];
        static float s_palm_v[2][3];
        s_hand_coasting[hnd] = 0;
        if (palm) {
            float v[3] = { 0, 0, 0 };
            const int vv = s_hj.velocity_valid[hnd];
            if (vv) memcpy(v, s_hj.palm_velocity_mps[hnd], sizeof v);
            if (e->eye == 0) { s_palm_last[hnd] = pf; s_palm_last_t[hnd] = e->predicted_time; memcpy(s_palm_v[hnd], v, sizeof v); }
            const float sp = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (vv && sp > 1.2f && s_hand_lead > 0.0f) {
                const float k = s_hand_lead * (sp > 6.0f ? 6.0f / sp : 1.0f);
                pf.m[12] += v[0] * k; pf.m[13] += v[1] * k; pf.m[14] += v[2] * k;
            }
        } else if (s_palm_last_t[hnd] && e->predicted_time > s_palm_last_t[hnd] && s_hand_coast > 0.0f) {
            const float age = (float)((double)(e->predicted_time - s_palm_last_t[hnd]) * 1e-9);
            const float *v = s_palm_v[hnd];
            const float sp = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (age < s_hand_coast && sp > 1.2f) {
                const float k = (age + s_hand_lead) * (sp > 6.0f ? 6.0f / sp : 1.0f);
                pf = s_palm_last[hnd];
                pf.m[12] += v[0] * k; pf.m[13] += v[1] * k; pf.m[14] += v[2] * k;
                palm = 2;
                s_hand_coasting[hnd] = 1;
            } else {
                s_palm_last_t[hnd] = 0;
            }
        }
        {   static int s_coast_was[2];
            if (e->eye == 0 && s_hand_coasting[hnd] && !s_coast_was[hnd])
                log_line("%s hand: tracking lost mid-punch, coasting", hnd ? "right" : "left");
            if (e->eye == 0) s_coast_was[hnd] = s_hand_coasting[hnd];
        }
        if (palm) { glove[hnd] = pf; glove_ok[hnd] = 1; pose_kind[hnd] = FM_POSE_PALM; pose_active[hnd] = 1; }
        if (e->eye == 0 && (palm == 1) != s_palm_was[hnd]) {
            log_line("%s hand: hand tracking %s", hnd ? "right" : "left", palm == 1 ? "ON" : "off");
            s_palm_was[hnd] = palm == 1;
        }
    }
    /* Holding the world (both grips) moves the floor, so that comes before the
     * cabinet frame; while it is held the gloves do not punch or press. */
    static int s_holding;
    if (e->eye == 0) s_holding = grab_update(&e->input, glove, glove_ok);
    s_cab = cabinet_frame(e);
    plates_layout();
    s_deck = m_mul(s_cab, m_translate(0, 0, -PAD_PLANE_DEPTH));
    uint8_t lamps = s_board ? sys573_get_outputs(s_board)->lamps : 0;
    if (e->eye == 0) {
        const int none[2] = { 0, 0 };
        s_report_eye_w = (int)e->width; s_report_eye_h = (int)e->height;
        s_focused_now = e->input.focused != 0;
        /* Time since the last frame, from the headset's display times. */
        static uint64_t s_last_time;
        float dt = 1.0f / 72.0f;
        scale_apply();
        if (s_last_time && e->predicted_time > s_last_time) {
            double ivl = (double)(e->predicted_time - s_last_time) * 1e-9;
            perf_frame(ivl * 1000.0);
            dt = (float)ivl;
            dynres_update((float)ivl);
            dt = dt < 0.004f ? 0.004f : dt > 0.050f ? 0.050f : dt;
        }
        s_last_time = e->predicted_time;
        s_time = (float)fmod((double)e->predicted_time * 1e-9, 3600.0);
        glove_fit_update(&e->input, dt);
        plates_fold_update(glove, s_holding ? none : glove_ok);
        sliders_update(glove, s_holding ? none : glove_ok);
        hand_panel_update(glove, s_holding ? none : glove_ok);
        autoplay_panel_update(glove, s_holding ? none : glove_ok);
        picture_panel_update(glove, s_holding ? none : glove_ok);
        pop_panel_update(glove, s_holding ? none : glove_ok);
        ab_update(glove, s_holding ? none : glove_ok);
        /* B held for a second: the performance monitor on or off. */
        if (e->input.focused && !s_menu_open && (e->input.buttons[1] & PSX_MOD_XR_SECONDARY)) {
            float before = s_perf_b_held;
            s_perf_b_held += dt;
            if (before < 1.0f && s_perf_b_held >= 1.0f) {
                s_perf_on = !s_perf_on;
                buzz(1u, 0.6f, 50u);
                settings_save();
            }
        } else {
            s_perf_b_held = 0.0f;
        }
        pads_seen_update(dt);
        for (int pad = 0; pad < SYS573_PAD_COUNT; pad++)   /* where each pad stood while lit: GOOD! goes there */
            if ((lamps >> pad) & 1) { float o = pad_shown(pad); if (o > 0.3f) s_pad_lit_out[pad] = o; }
        pop_update();
        s_mq_dt = dt;
        marquee_lights_update();
        pads_touch_update(glove, s_holding ? none : glove_ok, dt, lamps);
        cords_update(glove, glove_ok, dt);
        hits_update(glove, s_holding ? none : glove_ok);
        buttons_update(&e->input, e->frame);
        log_lamps(lamps);
        /* Play log: a marker from the left menu button; focus and tracking. */
        {
            static int s_focus_was = -1, s_ok_was[2] = { -1, -1 }, s_logged_size;
            menu_update(e, dt);   /* left Menu button: the pause menu (the log MARK is one of its lines) */
            if (hands.focused != s_focus_was) { log_line("XR %s", hands.focused ? "focused" : "NOT focused (headset off, menu open or app in the background)"); s_focus_was = hands.focused; }
            for (int h = 0; h < 2; h++)
                if (glove_ok[h] != s_ok_was[h]) {
                    if (s_ok_was[h] >= 0 || !glove_ok[h]) log_line("%s controller %s", h ? "right" : "left", glove_ok[h] ? "tracked" : "NOT tracked");
                    s_ok_was[h] = glove_ok[h];
                }
            if (!s_logged_size) { s_logged_size = 1; log_line("XR eye image %u x %u", (unsigned)e->width, (unsigned)e->height); }
        }
        /* Recentre: the left stick held in for a second (asked of the
         * emulation thread, which owns that call). */
        static float s_recentre_held;
        static int s_recentre_done;
        if (e->input.focused && !s_fit && (e->input.buttons[0] & PSX_MOD_XR_STICK)) {
            s_recentre_held += dt;
            if (s_recentre_held >= RECENTRE_HOLD && !s_recentre_done) {
                s_recentre_done = 1;
                s_recentre_request++;
                log_line("RECENTRE (left stick held)");
                for (uint32_t h = 0; h < 2; h++) buzz(h, 0.7f, 60u);
            }
        } else {
            s_recentre_held = 0; s_recentre_done = 0;
        }
    }

    if (e->eye == 0) (void)sweep_stage();
    /* The screen's light first: it draws into its own small target and reads
     * it back, and doing that after the eye image's clear made a tiled GPU
     * (the Quest) write the eye image out and load it again mid-frame. */
    if (e->eye == 0) lit_select();
    p_glUseProgram(s_prog);
    if (s_room_style == ROOM_PLAIN || s_room_style == ROOM_VOID) {
        p_glUniform1f(u_glow, 0.0f);   /* no blacklight here; a value left by another room would light the art */
        if (s_carpet_state == 1) { glDeleteTextures(1, &s_carpet_tex); s_carpet_tex = 0; s_carpet_state = 0; }   /* baked again if asked for */
    } else if (e->eye == 0) carpet_bake(e);   /* once, before the eye's clear (it uses its own target) */
    if (e->eye == 0) {
        const uint64_t l0 = SDL_GetPerformanceCounter();
        screen_light_update(e, s_mq_dt);
        s_perf_light_ticks += SDL_GetPerformanceCounter() - l0;
    }
    if (s_room_style == ROOM_VOID) glClearColor(0, 0, 0, 1);
    else glClearColor(0.004f, 0.004f, 0.006f, 1);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (s_sweep_stage == 4 || s_sweep_stage == 19) return 1;
    if (s_sweep_stage == 16) p_glUniform1f(u_bake_k, 0.0f);
    if (s_sweep_stage == 3 || s_sweep_stage == 18) glViewport(0, 0, (GLsizei)(e->width * 7 / 10), (GLsizei)(e->height * 7 / 10));
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    p_glUseProgram(s_prog);
    s_linear_now = e->linear_target ? 1 : 0;
    for (int k = 0; k < 3; k++) s_eye_now[k] = (float)e->eye_position_m[k];
    p_glUniform1i(u_linear, e->linear_target ? 1 : 0);
    p_glUniform1i(u_tex, 0);
    p_glUniform3f(u_eye, (float)e->eye_position_m[0], (float)e->eye_position_m[1], (float)e->eye_position_m[2]);
    p_glUniform4f(u_front, 0, 0, 0, 0);
    bake_bind();
    carpet_bind();
    if (lamps_lite()) p_glUniform2f(u_fade, 9.0f, 20.25f); else p_glUniform2f(u_fade, 1e8f, 1e9f);

    lights_update(lamps);
    /* Near things first, the room last (below, after the gloves): the
     * cabinet fills much of the view from where the player stands, and the
     * room's pixels behind it are then rejected by the depth test instead of
     * being lit and painted over. */
    p_glUniform2f(u_spec, SPEC_PAINT);
    if (s_cab_on && s_sweep_stage != 13) {
        if (room_prog_begin(0)) { p_glUniform2f(u_spec, SPEC_PAINT); draw_mesh(&s_cabinet, s_cab, 1, 1, 1, 0); room_prog_end(); }
        else draw_mesh(&s_cabinet, s_cab, 1, 1, 1, 0);
    }
    if (s_sweep_stage != 14) draw_cabinet_live(e, lamps);
    p_glUniform2f(u_spec, SPEC_PAD);
    if (s_sweep_stage != 12) draw_pads(lamps);
    if (s_sweep_stage != 17) pop_draw();
    p_glUniform2f(u_spec, SPEC_CORD);
    cords_draw(glove_ok);
    p_glUniform2f(u_spec, SPEC_GLOVE);

    for (int hnd = 0; hnd < 2; hnd++) {
        if (!glove_ok[hnd] || s_sweep_stage == 11) continue;
        int hi = s_bench_hand >= 0 ? s_bench_hand : s_hand;
        if (hi >= s_hand_n) continue;                      /* benchmark: no hands */
        if (hi == s_hand_real) {                           /* "Your hands": the tracked hand, or red gloves on a controller */
            if (pose_kind[hnd] == FM_POSE_PALM && !s_fit) { if (!s_hand_coasting[hnd]) draw_real_hand(hnd); continue; }
            hi = 1;
        }
        const fm_mesh *hm = hi >= 2 ? &s_hand_mesh[hi][hnd] : &s_glove[hnd];
        if (s_fit) {
            if (hi >= 2) draw_mesh(hm, glove[hnd], 1.0f, 0.70f, 0.30f, 0);   /* its own colours, tinted amber */
            else draw_mesh(hm, glove[hnd], 0.85f, 0.55f, 0.10f, 0);
            const PSXModTrackedPose *g = &hands.pose[hnd][PSX_MOD_XR_GRIP_POSE];
            if (g->active && (g->flags & 3u) == 3u) {   /* where the controller really is */
                mat4 at = m_mul(m_translate(g->position_m[0], g->position_m[1], g->position_m[2]), m_quat(g->orientation_xyzw));
                draw_box_in(at, 0, 0, 0, 0.014f, 0.014f, 0.014f, 1.0f, 1.0f, 1.0f, 2);
                draw_box_in(at, 0, 0, -0.04f, 0.004f, 0.004f, 0.08f, 1.0f, 1.0f, 1.0f, 2);
            }
            continue;
        }
        if (pose_kind[hnd] != PSX_MOD_XR_AIM_POSE) {
            /* The hand chosen on the hand panel: black gloves as the
             * machine's own, red gloves, or one carrying its own colours. */
            if (hi == 1) draw_mesh(hm, glove[hnd], 0.80f, 0.07f, 0.06f, 0);
            else if (hi == 0) draw_mesh(hm, glove[hnd], 0.13f, 0.13f, 0.14f, 0);
            else draw_mesh(hm, glove[hnd], 1.0f, 1.0f, 1.0f, 0);
        }
        else draw_mesh(hm, glove[hnd], 0.15f, 0.35f, 0.90f, 0);
    }
    p_glUniform2f(u_spec, 0.0f, 1.0f);
    if (s_sweep_stage != 15) { room_prog_begin(1); draw_room(); room_prog_end(); }
    p_glUniform2f(u_spec, SPEC_GLOVE);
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
        if (pose_kind[hnd] == PSX_MOD_XR_GRIP_POSE) { r = 0.05f; g = 0.45f; b = 0.1f; }
        if (pose_kind[hnd] == PSX_MOD_XR_AIM_POSE) { r = 0.15f; g = 0.35f; b = 0.9f; }
        float x = hnd ? 0.33f : -0.33f, z = -(LOWER_DEPTH + 0.004f);
        if (!s_cab_on) continue;      /* on the cabinet's front: gone with it */
        draw_box_in(s_cab, x, 0.640f, z, 0.018f, 0.018f, 0.006f, r, g, b, 2);
        if (e->input.buttons[hnd] || e->input.trigger[hnd] > 0.5f)
            draw_box_in(s_cab, x, 0.668f, z, 0.014f, 0.014f, 0.006f, 0.2f, 0.4f, 1.0f, 2);
    }
    if (s_sweep_stage != 17) pop_draw_layers();   /* the game's layers in front of the picture: after the gloves, before the glass */
    if (s_sweep_stage != 12) draw_pads_see_through(lamps);
    menu_draw();   /* the pause menu, in front of the player */
    /* The monitor glass, last: a faint veil over what is behind it. */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    if (s_cab_on)
    draw_mesh_a(&s_cube, m_mul(s_deck, m_mul(m_translate(0, (SHELF_H + RECESS_TOP_H) * 0.5f, -GLASS_BACK),
                                             m_scale(2 * RECESS_HALF, RECESS_TOP_H - SHELF_H, 0.001f))),
                0.50f, 0.60f, 0.80f, 0.035f, 2);
    /* The tube's glass catches the room's lamps: small bright reflections
     * that move as the head moves (highlights only, added over the picture). */
    if (s_crt > 0 && s_screen_mode < SCREEN_WALL) {
        glBlendFunc(GL_ONE, GL_ONE);
        p_glUniform2f(u_spec, s_crt > 1 ? 0.55f : 0.35f, 220.0f);
        draw_box_in(s_deck, 0, k_screen[s_screen_mode].y, -k_screen[s_screen_mode].depth + 0.003f,
                    k_screen[s_screen_mode].w * 0.985f, k_screen[s_screen_mode].h * 0.985f, 0.001f, 0, 0, 0, 0);
        p_glUniform2f(u_spec, SPEC_PAINT);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    /* The performance monitor: a small screen on a post above the room
     * light slider (right side), turned toward where the player stands and
     * tipped up to eye height. */
    if ((s_perf_on || s_lt.on) && s_perf_tex) {   /* shown for the light test too */
        const float px = PERF_PANEL_X, py = PERF_PANEL_Y, pz = -(SLIDER_DEPTH - 0.010f);
        s_perf_at = m_mul(s_plate[0], m_mul(m_translate(px, py, pz), m_rot_x(-0.21f)));   /* the plate already faces the player */
        s_perf_at_ok = 1;
        draw_box_in(s_plate[0], px, (SLIDER_Y1 + 0.075f + py - 0.065f) * 0.5f, pz - 0.005f, 0.020f,
                    py - 0.065f - (SLIDER_Y1 + 0.075f) + 0.01f, 0.020f, 0.05f, 0.05f, 0.055f, 0);   /* post */
        draw_box_in(s_perf_at, 0, 0, -0.007f, 0.256f, 0.136f, 0.012f, 0.04f, 0.04f, 0.045f, 0);     /* back */
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s_perf_tex);
        draw_box_in(s_perf_at, 0, 0, 0, 0.240f, 0.120f, 0.001f, 1, 1, 1, 1);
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

static int s_stick_held[2], s_coin_was_down;
static uint64_t s_coin_until;

static void buttons_update(const PSXModOpenXRInput *in, uint64_t frame) {
    uint32_t b = 0;
    if (s_menu_open) {   /* the sticks and buttons drive the pause menu */
        s_stick_held[0] = s_stick_held[1] = 0;
        s_coin_was_down = 1;   /* a Y still down when the menu closes is not a coin */
        s_vr_buttons = 0;
        return;
    }
    if (in->focused && s_fit) {
        s_stick_held[0] = s_stick_held[1] = 0;    /* the sticks are fitting the gloves */
        if (in->buttons[1] & PSX_MOD_XR_PRIMARY) b |= SYS573_BTN_START;
    } else if (in->focused) {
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
    {   /* coin and Test from the pause menu (bare hands) */
        static uint32_t s_coin_seen, s_test_seen;
        static uint64_t s_test_until;
        if (s_coin_seen != s_coin_request) { s_coin_seen = s_coin_request; s_coin_until = frame + COIN_PULSE_FRAMES; }
        if (s_test_seen != s_test_request) { s_test_seen = s_test_request; s_test_until = frame + 12u; }
        if (frame < s_test_until) b |= SYS573_BTN_TEST;
    }
    if (frame < s_coin_until) b |= SYS573_BTN_COIN;
    s_vr_buttons = b;
}

/* ------------------------------------------------------------------ hooks */
static int s_vr_state = -1;   /* -1 unchecked, 0 off, 1 registered */

/* Stall probe (play log on): a thread that only sleeps 2 ms at a time and
 * draws nothing. If it wakes late at the same moment the headset and the
 * emulation stall, the whole program (or Windows) stopped; if it does not,
 * the stall is in the graphics driver. Logged as "PROBE late N ms". */
static int SDLCALL stall_probe(void *unused) {
    (void)unused;
    const double f = (double)SDL_GetPerformanceFrequency();
    Uint64 prev = SDL_GetPerformanceCounter();
    for (;;) {
        SDL_Delay(2);
        Uint64 now = SDL_GetPerformanceCounter();
        double ms = (double)(now - prev) * 1000.0 / f;
        if (ms > 20.0) log_line("PROBE late %.1f ms (a thread that only sleeps; SDL_GetTicks %u)", ms, (unsigned)SDL_GetTicks());
        prev = now;
    }
    return 0;
}

/* The autoplayer, on the emulation thread (it runs with the headset off
 * too): hits each lit pad once, after a random delay, for 60 ms (the board
 * holds a pad key at least 100 ms, like a keyboard tap). */
static void autoplay_update(void) {
    static double s_due[SYS573_PAD_COUNT], s_hold_until[SYS573_PAD_COUNT], s_lit_at[SYS573_PAD_COUNT];
    static int s_done[SYS573_PAD_COUNT];
    static uint8_t s_prev;
    static double s_start_on_at, s_start_hold_until, s_start_last;
    static uint32_t s_rng = 0x2545F491u;
    const int s_lo = s_auto_lo, s_hi = s_auto_hi > s_auto_lo ? s_auto_hi : s_auto_lo;   /* pause menu / FM573_AUTOPLAY_MS */
    if (!s_autoplay || !s_board) {
        s_auto_pads = 0; s_auto_buttons = 0;
        for (int i = 0; i < SYS573_PAD_COUNT; i++) { s_due[i] = 0; s_done[i] = 0; s_hold_until[i] = 0; }
        s_prev = 0; s_start_on_at = 0; s_start_hold_until = 0;
        return;
    }
    const double now = (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
    const uint8_t lamps = sys573_get_outputs(s_board)->lamps;
    uint32_t pads = 0;
    for (int i = 0; i < SYS573_PAD_COUNT; i++) {
        int lit = (lamps >> i) & 1, was = (s_prev >> i) & 1;
        if (lit && !was) {
            s_rng = s_rng * 1664525u + 1013904223u;
            double ms = (double)s_lo + (double)((s_rng >> 8) % (uint32_t)(s_hi - s_lo + 1));
            s_due[i] = now + ms * 0.001; s_lit_at[i] = now; s_done[i] = 0;
        }
        if (!lit) { s_due[i] = 0; s_done[i] = 0; }
        if (lit && !s_done[i] && s_due[i] > 0 && now >= s_due[i]) {
            s_done[i] = 1;
            s_hold_until[i] = now + 0.060;
            s_lit_touched[i] = 1;                    /* so the log says OUT, not MISS */
            s_auto_thud |= 1u << i;
            log_line("AUTO hit %s, %.0f ms after it lit", k_pad_name[i], (now - s_lit_at[i]) * 1000.0);
        }
        if (now < s_hold_until[i]) pads |= 1u << i;
    }
    s_prev = lamps;
    s_auto_pads = pads;
    /* Start: once its lamp has been on 0.6 s (it blinks), a 0.15 s press, at
     * most every 2.5 s. */
    uint32_t buttons = 0;
    if (lamps & SYS573_LAMP_START) { if (s_start_on_at <= 0) s_start_on_at = now; }
    else if (now - s_start_on_at > 0.6) s_start_on_at = 0;   /* bridges the blink's off half */
    if (s_start_on_at > 0 && now - s_start_on_at >= 0.6 && now - s_start_last >= 2.5) {
        s_start_last = now; s_start_hold_until = now + 0.15; s_start_on_at = 0;
        log_line("AUTO start");
    }
    if (now < s_start_hold_until) buttons |= SYS573_BTN_START;
    s_auto_buttons = buttons;
}

void fm_vr_poll(sys573 *board, uint64_t frame) {
    (void)frame;
    s_board = board;
    if (s_paused) {   /* the pause menu: hold the game here until it closes */
        log_line("PAUSE: game held");
        psx_mod_hold(pause_keep, NULL);
        log_line("PAUSE: game running again");
    }
    {   /* the headset view lost while the game runs (2026-11-22: once, back to Virtual Desktop): log it */
        static int s_xr_lost;
        uint32_t seen = s_scene_ms;
        if (seen) {
            uint32_t age = (uint32_t)(SDL_GetTicks() - seen);
            if (!s_xr_lost && age > 1500u) {
                s_xr_lost = 1;
                log_line("XR LOST: the headset has not drawn for %.1f s while the game runs (session ended, headset asleep, or the streamer dropped it); keep console_last.txt", (double)age / 1000.0);
            } else if (s_xr_lost && age < 200u) {
                s_xr_lost = 0;
                log_line("XR BACK: the headset is drawing again");
            }
        }
    }
    if (s_pad_speed_apply && board) {   /* the pause menu's pad motor speed (or the saved one) */
        s_pad_speed_apply = 0;
        sys573_set_pad_speed(board, (double)s_pad_speed);
        log_line("PAD SPEED %.0f units/s", (double)s_pad_speed);
    }
    s_game_frames = (uint32_t)frame;   /* emulated time in 60ths: the log's "f" column, the game speed */
    {   /* the emulation thread's own frame time, for the play log */
        static uint64_t s_prev;
        uint64_t now = SDL_GetPerformanceCounter();
        if (s_prev) {
            float ms = (float)((double)(now - s_prev) * 1000.0 / (double)SDL_GetPerformanceFrequency());
            if (ms > s_emu_worst_ms) s_emu_worst_ms = ms;
            if (ms > 50.0f) s_emu_stalls++;
            if (ms > 30.0f) log_line("EMU gap %.1f ms (the game's input reads; normally 16.4)", (double)ms);
        }
        s_prev = now;
    }
    autoplay_update();
    { static uint32_t s_n; if ((s_n++ & 63u) == 0) s_disp_lines = psx_mod_display_height(); }
    static uint32_t s_recentre_seen;
    if (s_vr_state == 1 && s_recentre_seen != s_recentre_request) {
        s_recentre_seen = s_recentre_request;
        psx_mod_openxr_recenter();
    }
    if (s_vr_state < 0) {
        const char *e = getenv("FM573_VR");
        s_vr_state = 0;
        if (!e || !*e || *e == '0') return;
        if (!psx_mod_openxr_enable(1)) return;
        if (!psx_mod_openxr_scene(scene_draw, NULL, 0.05, 50.0)) { psx_mod_openxr_enable(0); return; }
        s_vr_state = 1;
        { const char *pr = getenv("FM573_STALL_PROBE");
          if (!(pr && *pr == '0')) { SDL_Thread *t = SDL_CreateThread(stall_probe, "fm_stall_probe", NULL); if (t) SDL_DetachThread(t); } }
    }
}

uint32_t fm_vr_pads(void) { return s_vr_state == 1 ? (s_vr_pads | s_auto_pads) : 0; }

int fm_vr_pad_pushes(float limit[SYS573_PAD_COUNT], float velocity[SYS573_PAD_COUNT]) {
    /* If the scene has stopped drawing (headset off, session lost) what it
     * last said is stale: let the pads go after half a second of polls. */
    static uint32_t s_seq_seen, s_same;
    uint32_t seq = s_push_seq;
    if (seq != s_seq_seen) { s_seq_seen = seq; s_same = 0; }
    else if (s_same < 1000u) s_same++;
    int live = s_vr_state == 1 && s_same < 30u;
    for (int i = 0; i < SYS573_PAD_COUNT; i++) {
        limit[i] = live ? s_push_limit[i] : PUSH_NONE;
        velocity[i] = live ? s_push_vel[i] : 0.0f;
    }
    s_push_taken++;
    return live;
}
uint32_t fm_vr_buttons(void) { return s_vr_state == 1 ? (s_vr_buttons | s_vr_touch | s_auto_buttons) : 0; }
