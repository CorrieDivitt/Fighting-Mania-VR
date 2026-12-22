/* Fighting Mania VR, test F3: which OpenGL bindings give a working headset session
 * to a program that takes its window and GL context from SDL3 (as the game does)?
 *
 * Native Linux arm64 probe for the Steam Frame. One child process per attempt (fork,
 * time limit, results in shared memory) so a crash or hang cannot stop the others.
 * Each attempt that gets a session shows red in the left eye and blue in the right
 * eye for about 6 s, then leaves through xrRequestExitSession.
 *
 *   frame_probe [--log FILE] [--only N] [--list]
 *
 * Every log line is written with write() at once (stdout and the log file): no buffering.
 * No game code or data in here. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <dlfcn.h>
#include <link.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_egl.h>

#include <X11/Xlib.h>
#include <GL/glx.h>
#include <EGL/egl.h>
#define XR_USE_PLATFORM_XLIB 1
#define XR_USE_PLATFORM_EGL 1
#define XR_USE_GRAPHICS_API_OPENGL 1
#define XR_USE_GRAPHICS_API_OPENGL_ES 1
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

/* ------------------------------------------------------------------ attempts */

#define EYE_SECONDS      6.0    /* colours are shown this long after the first rendered frame */
#define NO_FRAME_LIMIT   30.0   /* give up if no frame with shouldRender true by then (s) */
#define EXIT_WAIT        10.0   /* wait this long for the session to stop after the exit request */
#define ATTEMPT_LIMIT    75     /* the parent kills a child after this many seconds */

enum { API_GL = 0, API_ES = 1 };

typedef struct {
    const char *name;       /* short id */
    const char *driver;     /* SDL video driver: x11 or wayland */
    int force_egl;          /* SDL_HINT_VIDEO_FORCE_EGL */
    int api;                /* API_GL (core profile) or API_ES */
    int major, minor;
    const char *expect;     /* "GLX" or "EGL": what the binding is expected to be */
} Attempt;

static const Attempt ATTEMPTS[] = {
    { "x11-glx-gl46",  "x11",     0, API_GL, 4, 6, "GLX" },
    { "x11-glx-gl33",  "x11",     0, API_GL, 3, 3, "GLX" },
    { "x11-egl-gl46",  "x11",     1, API_GL, 4, 6, "EGL" },
    { "x11-egl-gl33",  "x11",     1, API_GL, 3, 3, "EGL" },
    { "wayland-egl-gl46", "wayland", 1, API_GL, 4, 6, "EGL" },
    { "x11-egl-gles32", "x11",    1, API_ES, 3, 2, "EGL" },
};
#define N_ATTEMPTS ((int)(sizeof(ATTEMPTS) / sizeof(ATTEMPTS[0])))

typedef struct {
    int  started;           /* child was forked */
    int  done;              /* child wrote its verdict */
    int  verdict;           /* 0 = OK, 1 = FAIL, 2 = SKIPPED */
    int  frames_rendered;   /* frames submitted with shouldRender true */
    int  frames_total;
    char stage[64];         /* last stage reached */
    char detail[240];       /* reason for FAIL / SKIPPED, or a note for OK */
    char binding[16];       /* GLX / EGL actually used */
    char video[24];         /* SDL video driver reported */
} Shared;

static Shared *g_shared;    /* array of N_ATTEMPTS, anonymous shared memory */
static int g_logfd = -1;
static double g_t0;
static int g_cur = -1;      /* index of the attempt in this process, -1 in the parent */

/* ------------------------------------------------------------------ logging */

static double now_s(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void logf_(const char *fmt, ...) {
    char body[1400], line[1600];
    va_list ap; va_start(ap, fmt); vsnprintf(body, sizeof body, fmt, ap); va_end(ap);
    int n = snprintf(line, sizeof line, "[%8.3f %s] %s\n", now_s() - g_t0,
                     g_cur >= 0 ? ATTEMPTS[g_cur].name : "main", body);
    if (n < 0) return;
    if (n > (int)sizeof line - 1) n = (int)sizeof line - 1;
    ssize_t r = write(1, line, (size_t)n); (void)r;
    if (g_logfd >= 0) { r = write(g_logfd, line, (size_t)n); (void)r; }
}
#define LOG(...) logf_(__VA_ARGS__)

static void set_stage(const char *s) {
    if (g_cur >= 0) { snprintf(g_shared[g_cur].stage, sizeof g_shared[g_cur].stage, "%s", s); }
    LOG("stage: %s", s);
}

static void SDLCALL sdl_log_cb(void *ud, int cat, SDL_LogPriority pri, const char *msg) {
    (void)ud; LOG("SDL[cat %d prio %d] %s", cat, (int)pri, msg);
}

/* ------------------------------------------------------------------ diagnosis of the display and the libraries */

/* Every library SDL loads at run time (dlopen by name), tested the same way. */
static void diag_libs(void) {
    static const char *const libs[] = {
        "libX11.so.6", "libXext.so.6", "libXcursor.so.1", "libXi.so.6", "libXfixes.so.3", "libXrandr.so.2",
        "libXrender.so.1", "libxcb.so.1", "libXau.so.6", "libXdmcp.so.6",
        "libwayland-client.so.0", "libwayland-egl.so.1", "libwayland-cursor.so.0",
        "libxkbcommon.so.0", "libxkbcommon-x11.so.0", "libdecor-0.so.0",
        "libEGL.so.1", "libGL.so.1", "libGLX.so.0", "libOpenGL.so.0", "libGLESv2.so.2", "libGLESv1_CM.so.1",
    };
    for (size_t i = 0; i < sizeof libs / sizeof libs[0]; i++) {
        void *h = dlopen(libs[i], RTLD_NOW | RTLD_LOCAL);
        if (h) {
            struct link_map *lm = NULL; const char *path = "?";
            if (dlinfo(h, RTLD_DI_LINKMAP, &lm) == 0 && lm && lm->l_name && lm->l_name[0]) path = lm->l_name;
            LOG("dlopen %-24s OK   %s", libs[i], path);
        } else {
            const char *e = dlerror();
            LOG("dlopen %-24s FAIL %s", libs[i], e ? e : "?");
        }
    }
}

static void diag_display(void) {
    const char *xa = getenv("XAUTHORITY");
    LOG("XAUTHORITY: %s%s", xa ? "set" : "unset", xa ? (access(xa, R_OK) == 0 ? ", file readable" : ", file NOT readable") : "");
    void *x = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (!x) { LOG("XOpenDisplay test: libX11.so.6 did not load: %s", dlerror()); }
    else {
        void *(*xod)(const char *) = (void *(*)(const char *))dlsym(x, "XOpenDisplay");
        int (*xcd)(void *) = (int (*)(void *))dlsym(x, "XCloseDisplay");
        if (!xod || !xcd) LOG("XOpenDisplay test: symbols missing");
        else {
            const char *d = getenv("DISPLAY");
            void *dpy = xod(NULL);
            LOG("XOpenDisplay(NULL) with DISPLAY=%s -> %s", d ? d : "(unset)", dpy ? "OPENED" : "REFUSED (NULL)");
            if (dpy) xcd(dpy);
            DIR *dir = opendir("/tmp/.X11-unix");
            struct dirent *de; int tried = 0;
            while (dir && (de = readdir(dir)) && tried < 6) {
                if (de->d_name[0] != 'X') continue;
                char nm[40]; snprintf(nm, sizeof nm, ":%s", de->d_name + 1);
                void *p2 = xod(nm); tried++;
                LOG("XOpenDisplay(\"%s\") -> %s", nm, p2 ? "OPENED" : "REFUSED (NULL)");
                if (p2) xcd(p2);
            }
            if (dir) closedir(dir);
        }
    }
    void *w = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!w) { LOG("wl_display_connect test: libwayland-client.so.0 did not load: %s", dlerror()); return; }
    void *(*wc)(const char *) = (void *(*)(const char *))dlsym(w, "wl_display_connect");
    void (*wd)(void *) = (void (*)(void *))dlsym(w, "wl_display_disconnect");
    if (!wc || !wd) { LOG("wl_display_connect test: symbols missing"); return; }
    const char *wdsp = getenv("WAYLAND_DISPLAY");
    errno = 0;
    void *c = wc(NULL);
    LOG("wl_display_connect(NULL) with WAYLAND_DISPLAY=%s -> %s%s%s", wdsp ? wdsp : "(unset)",
        c ? "CONNECTED" : "FAILED", c ? "" : ": ", c ? "" : strerror(errno));
    if (c) wd(c);
}

/* Run in its own process (alarm 20 s) so a hang or crash in a driver cannot stop the probe. */
static void run_diag(void) {
    pid_t p = fork();
    if (p < 0) { LOG("diag: fork failed"); return; }
    if (p == 0) {
        dup2(g_logfd, 2); alarm(20);
        LOG("---- run-time libraries SDL looks for");
        diag_libs();
        LOG("---- display tests");
        diag_display();
        LOG("---- end of diagnosis");
        _exit(0);
    }
    int st = 0; waitpid(p, &st, 0);
    if (!WIFEXITED(st)) LOG("diag: ended abnormally (status 0x%x)", st);
}

/* ------------------------------------------------------------------ OpenXR helpers */

static XrInstance g_inst = XR_NULL_HANDLE;

static const char *xr_name(XrResult r, char *buf, size_t n) {
    if (g_inst != XR_NULL_HANDLE) {
        char s[XR_MAX_RESULT_STRING_SIZE];
        if (XR_SUCCEEDED(xrResultToString(g_inst, r, s))) { snprintf(buf, n, "%s", s); return buf; }
    }
    snprintf(buf, n, "XrResult(%d)", (int)r);
    return buf;
}

static int xr_ok(const char *what, XrResult r) {
    if (XR_FAILED(r)) {
        char b[96]; LOG("OpenXR FAIL %s -> %s (%d)", what, xr_name(r, b, sizeof b), (int)r);
        return 0;
    }
    return 1;
}
#define XRC(call) xr_ok(#call, (call))

static const char *state_name(XrSessionState s) {
    switch (s) {
    case XR_SESSION_STATE_IDLE: return "IDLE";
    case XR_SESSION_STATE_READY: return "READY";
    case XR_SESSION_STATE_SYNCHRONIZED: return "SYNCHRONIZED";
    case XR_SESSION_STATE_VISIBLE: return "VISIBLE";
    case XR_SESSION_STATE_FOCUSED: return "FOCUSED";
    case XR_SESSION_STATE_STOPPING: return "STOPPING";
    case XR_SESSION_STATE_LOSS_PENDING: return "LOSS_PENDING";
    case XR_SESSION_STATE_EXITING: return "EXITING";
    default: return "UNKNOWN";
    }
}

/* ------------------------------------------------------------------ GL functions */

typedef unsigned int GLuint_; typedef unsigned int GLenum_; typedef int GLint_;
typedef int GLsizei_; typedef float GLfloat_; typedef unsigned int GLbitfield_;
#define GL_COLOR_BUFFER_BIT_ 0x4000
#define GL_FRAMEBUFFER_ 0x8D40
#define GL_COLOR_ATTACHMENT0_ 0x8CE0
#define GL_TEXTURE_2D_ 0x0DE1
#define GL_FRAMEBUFFER_COMPLETE_ 0x8CD5
#define GL_VENDOR_ 0x1F00
#define GL_RENDERER_ 0x1F01
#define GL_VERSION_ 0x1F02
#define GL_SRGB8_ALPHA8_ 0x8C43
#define GL_RGBA8_ 0x8058
#define GL_RGB10_A2_ 0x8059
#define GL_RGBA16F_ 0x881A
#define GL_NO_ERROR_ 0

static const unsigned char *(*p_glGetString)(GLenum_);
static void (*p_glGenFramebuffers)(GLsizei_, GLuint_ *);
static void (*p_glDeleteFramebuffers)(GLsizei_, const GLuint_ *);
static void (*p_glBindFramebuffer)(GLenum_, GLuint_);
static void (*p_glFramebufferTexture2D)(GLenum_, GLenum_, GLenum_, GLuint_, GLint_);
static GLenum_ (*p_glCheckFramebufferStatus)(GLenum_);
static void (*p_glViewport)(GLint_, GLint_, GLsizei_, GLsizei_);
static void (*p_glClearColor)(GLfloat_, GLfloat_, GLfloat_, GLfloat_);
static void (*p_glClear)(GLbitfield_);
static void (*p_glFlush)(void);
static GLenum_ (*p_glGetError)(void);

static int load_gl(void) {
#define L(n) do { *(void **)&p_##n = (void *)SDL_GL_GetProcAddress(#n); if (!p_##n) { LOG("GL function missing: " #n); miss++; } } while (0)
    int miss = 0;
    L(glGetString); L(glGenFramebuffers); L(glDeleteFramebuffers); L(glBindFramebuffer);
    L(glFramebufferTexture2D); L(glCheckFramebufferStatus); L(glViewport); L(glClearColor);
    L(glClear); L(glFlush); L(glGetError);
#undef L
    return miss == 0;
}

/* ------------------------------------------------------------------ the attempt */

typedef struct {
    XrSwapchain sc;
    uint32_t w, h, count;
    void *images;           /* XrSwapchainImageOpenGLKHR[] or ...ESKHR[] */
    GLuint_ fbo;
} Eye;

static void fail(const Attempt *a, const char *why, ...) {
    Shared *s = &g_shared[g_cur]; (void)a;
    va_list ap; va_start(ap, why); vsnprintf(s->detail, sizeof s->detail, why, ap); va_end(ap);
    s->verdict = 1;
    LOG("RESULT FAIL at %s: %s", s->stage, s->detail);
}

static void skip(const char *why, ...) {
    Shared *s = &g_shared[g_cur];
    va_list ap; va_start(ap, why); vsnprintf(s->detail, sizeof s->detail, why, ap); va_end(ap);
    s->verdict = 2;
    LOG("RESULT SKIPPED at %s: %s", s->stage, s->detail);
}

static int has_ext(const XrExtensionProperties *e, uint32_t n, const char *name) {
    for (uint32_t i = 0; i < n; i++) if (!strcmp(e[i].extensionName, name)) return 1;
    return 0;
}

static void run_attempt(const Attempt *a) {
    Shared *S = &g_shared[g_cur];
    SDL_Window *win = NULL; SDL_GLContext ctx = NULL;
    XrSession session = XR_NULL_HANDLE; XrSpace space = XR_NULL_HANDLE;
    Eye eye[2]; memset(eye, 0, sizeof eye);
    int es = (a->api == API_ES);
    char b[96];

    setenv("XR_LOADER_DEBUG", "error", 1);
    LOG("attempt: driver=%s force_egl=%d api=%s %d.%d expect=%s", a->driver, a->force_egl,
        es ? "GLES" : "GL core", a->major, a->minor, a->expect);

    /* ---- OpenXR extensions first (cheap, and decides GLES skip) */
    set_stage("xr extensions");
    uint32_t next = 0;
    if (!XRC(xrEnumerateInstanceExtensionProperties(NULL, 0, &next, NULL))) { fail(a, "cannot list instance extensions"); return; }
    XrExtensionProperties *ext = calloc(next ? next : 1, sizeof *ext);
    for (uint32_t i = 0; i < next; i++) ext[i].type = XR_TYPE_EXTENSION_PROPERTIES;
    if (!XRC(xrEnumerateInstanceExtensionProperties(NULL, next, &next, ext))) { fail(a, "cannot list instance extensions"); return; }
    LOG("runtime offers %u instance extensions:", next);
    for (uint32_t i = 0; i < next; i++) LOG("  ext %s v%u", ext[i].extensionName, ext[i].extensionVersion);
    int want_egl = !strcmp(a->expect, "EGL");
    const char *gl_ext = es ? XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME : XR_KHR_OPENGL_ENABLE_EXTENSION_NAME;
    if (!has_ext(ext, next, gl_ext)) { skip("runtime does not offer %s", gl_ext); return; }
    int have_mndx = has_ext(ext, next, XR_MNDX_EGL_ENABLE_EXTENSION_NAME);
    if (want_egl && !have_mndx) { skip("runtime does not offer XR_MNDX_egl_enable"); return; }

    /* ---- SDL window and context, attributes as the game sets them */
    set_stage("SDL init");
    /* override priority: an SDL_VIDEO_DRIVER / SDL_VIDEO_FORCE_EGL in the environment must not win over the attempt */
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, a->driver, SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_FORCE_EGL, a->force_egl ? "1" : "0", SDL_HINT_OVERRIDE);
    /* every SDL message, including the video driver's reasons, goes into the log */
    SDL_SetLogOutputFunction(sdl_log_cb, NULL);
    SDL_SetLogPriorities(SDL_LOG_PRIORITY_DEBUG);
    if (!SDL_Init(SDL_INIT_VIDEO)) { skip("SDL_Init(video) with driver %s: %s", a->driver, SDL_GetError()); return; }
    const char *drv = SDL_GetCurrentVideoDriver();
    snprintf(S->video, sizeof S->video, "%s", drv ? drv : "?");
    LOG("SDL %d.%d.%d, video driver in use: %s", SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION, S->video);
    if (drv && strcmp(drv, a->driver)) { skip("SDL gave video driver %s, wanted %s", drv, a->driver); return; }

    set_stage("GL context");
    if (es) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    } else {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, a->major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, a->minor);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    win = SDL_CreateWindow("frame probe", 960, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!win) { fail(a, "SDL_CreateWindow: %s", SDL_GetError()); goto cleanup; }
    ctx = SDL_GL_CreateContext(win);
    if (!ctx) { fail(a, "SDL_GL_CreateContext (%s %d.%d): %s", es ? "ES" : "core", a->major, a->minor, SDL_GetError()); goto cleanup; }
    if (!SDL_GL_MakeCurrent(win, ctx)) { fail(a, "SDL_GL_MakeCurrent: %s", SDL_GetError()); goto cleanup; }
    if (!load_gl()) { fail(a, "GL functions missing"); goto cleanup; }
    LOG("GL vendor:   %s", (const char *)p_glGetString(GL_VENDOR_));
    LOG("GL renderer: %s", (const char *)p_glGetString(GL_RENDERER_));
    LOG("GL version:  %s", (const char *)p_glGetString(GL_VERSION_));

    /* ---- which display, config and context are really current */
    set_stage("binding data");
    XrGraphicsBindingOpenGLXlibKHR glx_b; memset(&glx_b, 0, sizeof glx_b);
    XrGraphicsBindingEGLMNDX egl_b; memset(&egl_b, 0, sizeof egl_b);
    int use_glx = 0, use_egl = 0;
    {
        /* GLX side: only if libGL is loaded already (SDL loaded it for GLX) */
        void *libgl = dlopen("libGL.so.1", RTLD_LAZY | RTLD_NOLOAD);
        void *(*glxGetCurrentContext)(void) = libgl ? (void *(*)(void))dlsym(libgl, "glXGetCurrentContext") : NULL;
        void *glxctx = glxGetCurrentContext ? glxGetCurrentContext() : NULL;
        /* EGL side */
        EGLDisplay edpy = SDL_EGL_GetCurrentDisplay();
        EGLConfig ecfg = SDL_EGL_GetCurrentConfig();
        EGLContext (*eglGetCurrentContext_)(void) = (EGLContext (*)(void))SDL_EGL_GetProcAddress("eglGetCurrentContext");
        EGLContext ectx = eglGetCurrentContext_ ? eglGetCurrentContext_() : EGL_NO_CONTEXT;
        LOG("current GLX context: %p (libGL loaded: %s)", glxctx, libgl ? "yes" : "no");
        LOG("current EGL display %p config %p context %p", (void *)edpy, (void *)ecfg, (void *)ectx);
        if (glxctx) use_glx = 1;
        else if (ectx != EGL_NO_CONTEXT && edpy != EGL_NO_DISPLAY) use_egl = 1;
        if (use_glx && !strcmp(a->expect, "EGL")) LOG("NOTE: expected EGL but the context is GLX");
        if (use_egl && !strcmp(a->expect, "GLX")) LOG("NOTE: expected GLX but the context is EGL");
        if (!use_glx && !use_egl) { fail(a, "no GLX or EGL context is current after MakeCurrent"); goto cleanup; }
        snprintf(S->binding, sizeof S->binding, "%s", use_glx ? "GLX" : "EGL");
        if (use_glx) {
            typedef void *(*fn_dpy)(void); typedef unsigned long (*fn_draw)(void);
            typedef int (*fn_q)(void *, void *, int, int *);
            typedef void **(*fn_choose)(void *, int, const int *, int *);
            typedef struct { void *visual; unsigned long visualid; } VisHead; /* XVisualInfo starts so */
            typedef VisHead *(*fn_vis)(void *, void *);
            void *dpy = ((fn_dpy)dlsym(libgl, "glXGetCurrentDisplay"))();
            unsigned long draw = ((fn_draw)dlsym(libgl, "glXGetCurrentDrawable"))();
            fn_q q = (fn_q)dlsym(libgl, "glXQueryContext");
            fn_choose choose = (fn_choose)dlsym(libgl, "glXChooseFBConfig");
            fn_vis vis = (fn_vis)dlsym(libgl, "glXGetVisualFromFBConfig");
            if (!dpy || !q || !choose || !vis) { fail(a, "GLX query functions missing"); goto cleanup; }
            int fbid = 0, screen = 0;
            q(dpy, glxctx, 0x8013 /* GLX_FBCONFIG_ID */, &fbid);
            q(dpy, glxctx, 0x800C /* GLX_SCREEN */, &screen);
            int attr[] = { 0x8013, fbid, 0 };
            int ncfg = 0; void **cfgs = choose(dpy, screen, attr, &ncfg);
            if (!cfgs || ncfg < 1) { fail(a, "glXChooseFBConfig found no config for id %d", fbid); goto cleanup; }
            VisHead *vi = vis(dpy, cfgs[0]);
            glx_b.type = XR_TYPE_GRAPHICS_BINDING_OPENGL_XLIB_KHR;
            glx_b.xDisplay = (Display *)dpy;
            glx_b.visualid = vi ? (uint32_t)vi->visualid : 0;
            glx_b.glxFBConfig = (GLXFBConfig)cfgs[0];
            glx_b.glxDrawable = (GLXDrawable)draw;
            glx_b.glxContext = (GLXContext)glxctx;
            LOG("GLX binding: display %p screen %d fbconfig id %d (%p) visualid 0x%x drawable 0x%lx context %p",
                dpy, screen, fbid, cfgs[0], glx_b.visualid, draw, glxctx);
        } else {
            egl_b.type = XR_TYPE_GRAPHICS_BINDING_EGL_MNDX;
            PFN_xrEglGetProcAddressMNDX gpa = (PFN_xrEglGetProcAddressMNDX)SDL_EGL_GetProcAddress("eglGetProcAddress");
            if (!gpa) gpa = (PFN_xrEglGetProcAddressMNDX)SDL_EGL_GetProcAddress;
            egl_b.getProcAddress = gpa;
            egl_b.display = edpy; egl_b.config = ecfg; egl_b.context = ectx;
            LOG("EGL binding: display %p config %p context %p getProcAddress %p", (void *)edpy, (void *)ecfg, (void *)ectx, (void *)gpa);
            if (!have_mndx) { skip("context is EGL but runtime does not offer XR_MNDX_egl_enable"); goto cleanup; }
        }
    }

    /* ---- instance */
    set_stage("xrCreateInstance");
    {
        const char *names[3]; uint32_t nn = 0;
        names[nn++] = gl_ext;
        if (use_egl) names[nn++] = XR_MNDX_EGL_ENABLE_EXTENSION_NAME;
        XrInstanceCreateInfo ici = { XR_TYPE_INSTANCE_CREATE_INFO };
        snprintf(ici.applicationInfo.applicationName, XR_MAX_APPLICATION_NAME_SIZE, "frame_probe");
        snprintf(ici.applicationInfo.engineName, XR_MAX_ENGINE_NAME_SIZE, "none");
        ici.applicationInfo.applicationVersion = 1;
        ici.applicationInfo.apiVersion = XR_API_VERSION_1_0;
        ici.enabledExtensionCount = nn; ici.enabledExtensionNames = names;
        LOG("creating instance with %u extension(s): %s%s%s", nn, names[0], nn > 1 ? ", " : "", nn > 1 ? names[1] : "");
        if (!XRC(xrCreateInstance(&ici, &g_inst))) { fail(a, "xrCreateInstance failed"); goto cleanup; }
    }
    {
        XrInstanceProperties ip = { XR_TYPE_INSTANCE_PROPERTIES };
        if (XRC(xrGetInstanceProperties(g_inst, &ip)))
            LOG("runtime: %s version %u.%u.%u", ip.runtimeName, XR_VERSION_MAJOR(ip.runtimeVersion),
                XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion));
    }

    set_stage("xrGetSystem");
    XrSystemId sys = XR_NULL_SYSTEM_ID;
    {
        XrSystemGetInfo sgi = { XR_TYPE_SYSTEM_GET_INFO }; sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        if (!XRC(xrGetSystem(g_inst, &sgi, &sys))) { fail(a, "xrGetSystem failed (no headset?)"); goto cleanup; }
        XrSystemProperties sp = { XR_TYPE_SYSTEM_PROPERTIES };
        if (XRC(xrGetSystemProperties(g_inst, sys, &sp)))
            LOG("system: %s, max swapchain %ux%u, layers %u", sp.systemName,
                sp.graphicsProperties.maxSwapchainImageWidth, sp.graphicsProperties.maxSwapchainImageHeight,
                sp.graphicsProperties.maxLayerCount);
    }

    set_stage("graphics requirements");
    if (es) {
        PFN_xrGetOpenGLESGraphicsRequirementsKHR f = NULL;
        xr_ok("xrGetInstanceProcAddr(xrGetOpenGLESGraphicsRequirementsKHR)",
              xrGetInstanceProcAddr(g_inst, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction *)&f));
        XrGraphicsRequirementsOpenGLESKHR gr = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR };
        if (!f || !XRC(f(g_inst, sys, &gr))) { fail(a, "OpenGL ES graphics requirements call failed"); goto cleanup; }
        LOG("GLES requirements: min %u.%u.%u max %u.%u.%u", XR_VERSION_MAJOR(gr.minApiVersionSupported),
            XR_VERSION_MINOR(gr.minApiVersionSupported), XR_VERSION_PATCH(gr.minApiVersionSupported),
            XR_VERSION_MAJOR(gr.maxApiVersionSupported), XR_VERSION_MINOR(gr.maxApiVersionSupported),
            XR_VERSION_PATCH(gr.maxApiVersionSupported));
    } else {
        PFN_xrGetOpenGLGraphicsRequirementsKHR f = NULL;
        xr_ok("xrGetInstanceProcAddr(xrGetOpenGLGraphicsRequirementsKHR)",
              xrGetInstanceProcAddr(g_inst, "xrGetOpenGLGraphicsRequirementsKHR", (PFN_xrVoidFunction *)&f));
        XrGraphicsRequirementsOpenGLKHR gr = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR };
        if (!f || !XRC(f(g_inst, sys, &gr))) { fail(a, "OpenGL graphics requirements call failed"); goto cleanup; }
        LOG("GL requirements: min %u.%u.%u max %u.%u.%u", XR_VERSION_MAJOR(gr.minApiVersionSupported),
            XR_VERSION_MINOR(gr.minApiVersionSupported), XR_VERSION_PATCH(gr.minApiVersionSupported),
            XR_VERSION_MAJOR(gr.maxApiVersionSupported), XR_VERSION_MINOR(gr.maxApiVersionSupported),
            XR_VERSION_PATCH(gr.maxApiVersionSupported));
    }

    /* ---- views */
    set_stage("view configuration");
    XrViewConfigurationView vcv[2];
    {
        uint32_t nv = 0;
        if (!XRC(xrEnumerateViewConfigurationViews(g_inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &nv, NULL)) || nv != 2) {
            fail(a, "primary stereo view count is %u", nv); goto cleanup; }
        for (int i = 0; i < 2; i++) { vcv[i].type = XR_TYPE_VIEW_CONFIGURATION_VIEW; vcv[i].next = NULL; }
        if (!XRC(xrEnumerateViewConfigurationViews(g_inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &nv, vcv))) {
            fail(a, "cannot read view sizes"); goto cleanup; }
        for (int i = 0; i < 2; i++)
            LOG("view %d: recommended %ux%u x%u samples, max %ux%u x%u samples", i,
                vcv[i].recommendedImageRectWidth, vcv[i].recommendedImageRectHeight, vcv[i].recommendedSwapchainSampleCount,
                vcv[i].maxImageRectWidth, vcv[i].maxImageRectHeight, vcv[i].maxSwapchainSampleCount);
    }

    /* ---- session */
    set_stage("xrCreateSession");
    {
        XrSessionCreateInfo sci = { XR_TYPE_SESSION_CREATE_INFO };
        sci.next = use_glx ? (const void *)&glx_b : (const void *)&egl_b;
        sci.systemId = sys;
        LOG("creating session with the %s binding", use_glx ? "XrGraphicsBindingOpenGLXlibKHR" : "XrGraphicsBindingEGLMNDX");
        if (!XRC(xrCreateSession(g_inst, &sci, &session))) { fail(a, "xrCreateSession failed with the %s binding", use_glx ? "GLX" : "EGL"); goto cleanup; }
    }
    double t_session = now_s();
    {
        XrReferenceSpaceCreateInfo rci = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
        rci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; rci.poseInReferenceSpace.orientation.w = 1.0f;
        if (!XRC(xrCreateReferenceSpace(session, &rci, &space))) { fail(a, "xrCreateReferenceSpace(LOCAL) failed"); goto cleanup; }
    }

    set_stage("swapchains");
    {
        uint32_t nf = 0; int64_t fmts[64];
        if (!XRC(xrEnumerateSwapchainFormats(session, 0, &nf, NULL))) { fail(a, "cannot list swapchain formats"); goto cleanup; }
        if (nf > 64) nf = 64;
        uint32_t nf2 = 0;
        if (!XRC(xrEnumerateSwapchainFormats(session, nf, &nf2, fmts))) { fail(a, "cannot list swapchain formats"); goto cleanup; }
        char fl[800]; int p = 0; fl[0] = 0;
        for (uint32_t i = 0; i < nf2 && p < (int)sizeof fl - 24; i++) p += snprintf(fl + p, sizeof fl - (size_t)p, "0x%llx ", (unsigned long long)fmts[i]);
        LOG("swapchain formats (%u): %s", nf2, fl);
        int64_t pref[] = { GL_SRGB8_ALPHA8_, GL_RGBA8_, GL_RGB10_A2_, GL_RGBA16F_ };
        int64_t fmt = nf2 ? fmts[0] : 0;
        for (size_t k = 0; k < sizeof pref / sizeof pref[0]; k++) {
            int f = 0; for (uint32_t i = 0; i < nf2; i++) if (fmts[i] == pref[k]) f = 1;
            if (f) { fmt = pref[k]; break; }
        }
        if (!nf2) { fail(a, "runtime offers no swapchain format"); goto cleanup; }
        LOG("using swapchain format 0x%llx", (unsigned long long)fmt);
        for (int e = 0; e < 2; e++) {
            XrSwapchainCreateInfo sc = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
            sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
            sc.format = fmt; sc.sampleCount = 1;
            sc.width = eye[e].w = vcv[e].recommendedImageRectWidth;
            sc.height = eye[e].h = vcv[e].recommendedImageRectHeight;
            sc.faceCount = 1; sc.arraySize = 1; sc.mipCount = 1;
            if (!XRC(xrCreateSwapchain(session, &sc, &eye[e].sc))) { fail(a, "xrCreateSwapchain eye %d failed", e); goto cleanup; }
            if (!XRC(xrEnumerateSwapchainImages(eye[e].sc, 0, &eye[e].count, NULL)) || eye[e].count == 0) { fail(a, "no swapchain images, eye %d", e); goto cleanup; }
            if (es) {
                XrSwapchainImageOpenGLESKHR *im = calloc(eye[e].count, sizeof *im);
                for (uint32_t i = 0; i < eye[e].count; i++) im[i].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;
                eye[e].images = im;
            } else {
                XrSwapchainImageOpenGLKHR *im = calloc(eye[e].count, sizeof *im);
                for (uint32_t i = 0; i < eye[e].count; i++) im[i].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
                eye[e].images = im;
            }
            if (!XRC(xrEnumerateSwapchainImages(eye[e].sc, eye[e].count, &eye[e].count, (XrSwapchainImageBaseHeader *)eye[e].images))) {
                fail(a, "cannot read swapchain images, eye %d", e); goto cleanup; }
            LOG("eye %d: swapchain %ux%u, %u images", e, eye[e].w, eye[e].h, eye[e].count);
            p_glGenFramebuffers(1, &eye[e].fbo);
        }
    }

    /* ---- event and frame loop */
    set_stage("waiting for session ready");
    {
        XrSessionState state = XR_SESSION_STATE_UNKNOWN;
        int running = 0, exit_requested = 0, done = 0, ever_rendered = 0;
        double t_first = 0, t_exit_req = 0;
        int frames = 0, rendered = 0;
        int last_total_log = 0;
        while (!done) {
            XrEventDataBuffer ev;
            for (;;) {
                ev.type = XR_TYPE_EVENT_DATA_BUFFER; ev.next = NULL;
                XrResult r = xrPollEvent(g_inst, &ev);
                if (r == XR_EVENT_UNAVAILABLE) break;
                if (!xr_ok("xrPollEvent", r)) { done = 1; break; }
                if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                    const XrEventDataSessionStateChanged *sc = (const XrEventDataSessionStateChanged *)&ev;
                    state = sc->state;
                    LOG("session state -> %s", state_name(state));
                    if (state == XR_SESSION_STATE_READY && !running) {
                        XrSessionBeginInfo sbi = { XR_TYPE_SESSION_BEGIN_INFO };
                        sbi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                        if (!XRC(xrBeginSession(session, &sbi))) { fail(a, "xrBeginSession failed"); done = 2; break; }
                        running = 1; set_stage("frame loop");
                    } else if (state == XR_SESSION_STATE_STOPPING) {
                        if (running) { XRC(xrEndSession(session)); running = 0; }
                    } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
                        done = 1; break;
                    }
                } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
                    LOG("instance loss pending"); done = 1; break;
                } else {
                    LOG("event type %d", (int)ev.type);
                }
            }
            if (done) break;

            double tn = now_s();
            if (!ever_rendered && tn - t_session > NO_FRAME_LIMIT) {
                fail(a, "no frame with shouldRender true within %.0f s (last state %s)", NO_FRAME_LIMIT, state_name(state));
                set_stage("no rendered frame");
                S->verdict = 1;
                break;
            }
            if (exit_requested && tn - t_exit_req > EXIT_WAIT) {
                LOG("session did not reach EXITING within %.0f s after the exit request; leaving anyway", EXIT_WAIT);
                S->detail[0] = 0; snprintf(S->detail, sizeof S->detail, "colours shown, but the session did not stop within %.0f s", EXIT_WAIT);
                break;
            }
            if (!running) { SDL_Delay(20); continue; }

            XrFrameState fs = { XR_TYPE_FRAME_STATE };
            XrFrameWaitInfo fwi = { XR_TYPE_FRAME_WAIT_INFO };
            if (!XRC(xrWaitFrame(session, &fwi, &fs))) { fail(a, "xrWaitFrame failed"); break; }
            XrFrameBeginInfo fbi = { XR_TYPE_FRAME_BEGIN_INFO };
            if (!XRC(xrBeginFrame(session, &fbi))) { fail(a, "xrBeginFrame failed"); break; }
            frames++; S->frames_total = frames;

            XrCompositionLayerProjectionView pv[2];
            XrCompositionLayerProjection layer = { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
            const XrCompositionLayerBaseHeader *layers[1];
            uint32_t nlayers = 0;

            if (fs.shouldRender) {
                XrView views[2] = { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
                XrViewState vs = { XR_TYPE_VIEW_STATE };
                XrViewLocateInfo vli = { XR_TYPE_VIEW_LOCATE_INFO };
                vli.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                vli.displayTime = fs.predictedDisplayTime; vli.space = space;
                uint32_t nv2 = 0;
                int located = XRC(xrLocateViews(session, &vli, &vs, 2, &nv2, views)) && nv2 == 2;
                int render_ok = 1;
                for (int e = 0; e < 2 && render_ok; e++) {
                    uint32_t idx = 0;
                    XrSwapchainImageAcquireInfo aci = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
                    if (!XRC(xrAcquireSwapchainImage(eye[e].sc, &aci, &idx))) { render_ok = 0; break; }
                    XrSwapchainImageWaitInfo wi = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO }; wi.timeout = XR_INFINITE_DURATION;
                    if (!XRC(xrWaitSwapchainImage(eye[e].sc, &wi))) { render_ok = 0; break; }
                    unsigned tex = es ? ((XrSwapchainImageOpenGLESKHR *)eye[e].images)[idx].image
                                      : ((XrSwapchainImageOpenGLKHR *)eye[e].images)[idx].image;
                    p_glBindFramebuffer(GL_FRAMEBUFFER_, eye[e].fbo);
                    p_glFramebufferTexture2D(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_TEXTURE_2D_, tex, 0);
                    GLenum_ st = p_glCheckFramebufferStatus(GL_FRAMEBUFFER_);
                    if (st != GL_FRAMEBUFFER_COMPLETE_) { LOG("framebuffer incomplete 0x%x (texture %u)", st, tex); render_ok = 0; }
                    else {
                        p_glViewport(0, 0, (GLsizei_)eye[e].w, (GLsizei_)eye[e].h);
                        if (e == 0) p_glClearColor(1.0f, 0.0f, 0.0f, 1.0f);   /* left: red */
                        else        p_glClearColor(0.0f, 0.0f, 1.0f, 1.0f);   /* right: blue */
                        p_glClear(GL_COLOR_BUFFER_BIT_);
                        p_glFlush();
                        GLenum_ ge = p_glGetError();
                        if (ge != GL_NO_ERROR_) LOG("glGetError 0x%x after clear, eye %d", ge, e);
                    }
                    p_glBindFramebuffer(GL_FRAMEBUFFER_, 0);
                    XrSwapchainImageReleaseInfo ri = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
                    if (!XRC(xrReleaseSwapchainImage(eye[e].sc, &ri))) { render_ok = 0; break; }
                    pv[e].type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW; pv[e].next = NULL;
                    pv[e].pose = views[e].pose; pv[e].fov = views[e].fov;
                    pv[e].subImage.swapchain = eye[e].sc;
                    pv[e].subImage.imageRect.offset.x = 0; pv[e].subImage.imageRect.offset.y = 0;
                    pv[e].subImage.imageRect.extent.width = (int32_t)eye[e].w;
                    pv[e].subImage.imageRect.extent.height = (int32_t)eye[e].h;
                    pv[e].subImage.imageArrayIndex = 0;
                }
                if (render_ok && located) {
                    layer.space = space; layer.viewCount = 2; layer.views = pv;
                    layer.layerFlags = 0;
                    layers[0] = (const XrCompositionLayerBaseHeader *)&layer; nlayers = 1;
                } else if (!located) {
                    static int once; if (!once) { once = 1; LOG("xrLocateViews failed or gave %u views: no layer submitted", nv2); }
                }
                if (nlayers) {
                    rendered++; S->frames_rendered = rendered;
                    if (!ever_rendered) {
                        ever_rendered = 1; t_first = now_s();
                        LOG("first frame submitted with shouldRender true (state %s)", state_name(state));
                        set_stage("showing colours");
                    }
                }
            }
            XrFrameEndInfo fei = { XR_TYPE_FRAME_END_INFO };
            fei.displayTime = fs.predictedDisplayTime; fei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
            fei.layerCount = nlayers; fei.layers = nlayers ? layers : NULL;
            if (!XRC(xrEndFrame(session, &fei))) { fail(a, "xrEndFrame failed"); break; }

            if (frames - last_total_log >= 120) {
                last_total_log = frames;
                LOG("frames %d, submitted with shouldRender true %d, state %s", frames, rendered, state_name(state));
            }
            if (ever_rendered && !exit_requested && now_s() - t_first >= EYE_SECONDS) {
                LOG("%.1f s of colours shown (%d frames with shouldRender true): xrRequestExitSession", EYE_SECONDS, rendered);
                set_stage("exit requested");
                XRC(xrRequestExitSession(session));
                exit_requested = 1; t_exit_req = now_s();
            }
        }
        LOG("loop ended: %d frames, %d submitted with shouldRender true, exit requested %d, last state %s",
            frames, rendered, exit_requested, state_name(state));
        S->frames_total = frames; S->frames_rendered = rendered;
        if (S->verdict == 0 && !S->detail[0]) {
            if (rendered > 0 && exit_requested && state == XR_SESSION_STATE_EXITING)
                snprintf(S->detail, sizeof S->detail, "%d frames with shouldRender true, clean exit (state EXITING)", rendered);
            else if (rendered > 0 && exit_requested)
                snprintf(S->detail, sizeof S->detail, "%d frames shown, exit request made, ended in state %s", rendered, state_name(state));
            else if (rendered == 0) { S->verdict = 1; snprintf(S->detail, sizeof S->detail, "session ran but no frame was rendered (last state %s)", state_name(state)); }
            else snprintf(S->detail, sizeof S->detail, "%d frames shown, session ended by itself in state %s", rendered, state_name(state));
        }
        if (S->verdict == 1 && !S->detail[0]) snprintf(S->detail, sizeof S->detail, "ended in state %s", state_name(state));
    }

cleanup:
    set_stage("cleanup");
    for (int e = 0; e < 2; e++) {
        if (eye[e].fbo && p_glDeleteFramebuffers) p_glDeleteFramebuffers(1, &eye[e].fbo);
        if (eye[e].sc) xrDestroySwapchain(eye[e].sc);
        free(eye[e].images);
    }
    if (space) xrDestroySpace(space);
    if (session) xrDestroySession(session);
    if (g_inst != XR_NULL_HANDLE) { xrDestroyInstance(g_inst); g_inst = XR_NULL_HANDLE; }
    if (ctx) SDL_GL_DestroyContext(ctx);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
    free(ext);
    if (S->verdict == 0) LOG("RESULT OK: %s", S->detail);
    (void)b;
}

/* ------------------------------------------------------------------ parent */

static const char *verdict_name(const Shared *s) {
    return s->verdict == 0 ? "OK" : s->verdict == 2 ? "SKIPPED" : "FAIL";
}

int main(int argc, char **argv) {
    const char *logpath = "frame_probe.log";
    int only = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--log") && i + 1 < argc) logpath = argv[++i];
        else if (!strcmp(argv[i], "--only") && i + 1 < argc) only = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--list")) {
            for (int k = 0; k < N_ATTEMPTS; k++) printf("%d %s\n", k, ATTEMPTS[k].name);
            return 0;
        }
    }
    g_t0 = now_s();
    g_logfd = open(logpath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    g_shared = mmap(NULL, sizeof(Shared) * N_ATTEMPTS, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (g_shared == MAP_FAILED) { LOG("mmap failed"); return 1; }
    memset(g_shared, 0, sizeof(Shared) * N_ATTEMPTS);
    LOG("frame_probe: %d attempts, log %s", N_ATTEMPTS, logpath);
    LOG("env: DISPLAY=%s WAYLAND_DISPLAY=%s XDG_RUNTIME_DIR=%s XDG_SESSION_TYPE=%s",
        getenv("DISPLAY") ? getenv("DISPLAY") : "(unset)", getenv("WAYLAND_DISPLAY") ? getenv("WAYLAND_DISPLAY") : "(unset)",
        getenv("XDG_RUNTIME_DIR") ? "set" : "(unset)", getenv("XDG_SESSION_TYPE") ? getenv("XDG_SESSION_TYPE") : "(unset)");
    LOG("XR_RUNTIME_JSON=%s", getenv("XR_RUNTIME_JSON") ? getenv("XR_RUNTIME_JSON") : "(unset)");
    run_diag();

    for (int k = 0; k < N_ATTEMPTS; k++) {
        if (only >= 0 && k != only) continue;
        LOG("===== attempt %d/%d: %s =====", k + 1, N_ATTEMPTS, ATTEMPTS[k].name);
        g_shared[k].started = 1;
        snprintf(g_shared[k].stage, sizeof g_shared[k].stage, "forked");
        pid_t pid = fork();
        if (pid < 0) { LOG("fork failed: %s", strerror(errno)); snprintf(g_shared[k].detail, sizeof g_shared[k].detail, "fork failed"); g_shared[k].verdict = 1; g_shared[k].done = 1; continue; }
        if (pid == 0) {
            g_cur = k;
            dup2(g_logfd, 2);              /* driver and loader messages go to the log */
            signal(SIGPIPE, SIG_IGN);
            run_attempt(&ATTEMPTS[k]);
            g_shared[k].done = 1;
            _exit(g_shared[k].verdict == 0 ? 0 : g_shared[k].verdict == 2 ? 3 : 2);
        }
        int status = 0; double ts = now_s(); int killed = 0; int termed = 0;
        for (;;) {
            pid_t w = waitpid(pid, &status, WNOHANG);
            if (w == pid) break;
            if (w < 0 && errno != EINTR) { status = -1; break; }
            double el = now_s() - ts;
            if (!termed && el > ATTEMPT_LIMIT) { LOG("time limit %d s reached: SIGTERM", ATTEMPT_LIMIT); kill(pid, SIGTERM); termed = 1; }
            if (termed && el > ATTEMPT_LIMIT + 4 && !killed) { LOG("still alive: SIGKILL"); kill(pid, SIGKILL); killed = 1; }
            usleep(100000);
        }
        Shared *s = &g_shared[k];
        if (!s->done) {
            s->verdict = 1;
            if (termed) snprintf(s->detail, sizeof s->detail, "HUNG: time limit %d s at stage '%s'", ATTEMPT_LIMIT, s->stage);
            else if (WIFSIGNALED(status)) snprintf(s->detail, sizeof s->detail, "CRASHED with signal %d at stage '%s'", WTERMSIG(status), s->stage);
            else snprintf(s->detail, sizeof s->detail, "child ended unexpectedly (status 0x%x) at stage '%s'", status, s->stage);
        }
        LOG("attempt %s: %s (exit status 0x%x) %s", ATTEMPTS[k].name, verdict_name(s), status, s->detail);
        sleep(2);   /* let the compositor settle before the next session */
    }

    LOG("===== SUMMARY =====");
    LOG("%-18s %-8s %-5s %-8s %-7s %s", "attempt", "result", "bind", "video", "frames", "detail");
    int nok = 0;
    for (int k = 0; k < N_ATTEMPTS; k++) {
        const Shared *s = &g_shared[k];
        if (!s->started) continue;
        if (s->verdict == 0) nok++;
        LOG("%-18s %-8s %-5s %-8s %-7d %s", ATTEMPTS[k].name, verdict_name(s), s->binding[0] ? s->binding : "-",
            s->video[0] ? s->video : "-", s->frames_rendered, s->detail);
    }
    LOG("one line per attempt:");
    for (int k = 0; k < N_ATTEMPTS; k++) {
        const Shared *s = &g_shared[k];
        if (!s->started) continue;
        LOG("RESULT %s: %s - %s", ATTEMPTS[k].name, verdict_name(s), s->detail);
    }
    LOG("%d of %d attempts got a session and showed frames", nok, only >= 0 ? 1 : N_ATTEMPTS);
    return nok > 0 ? 0 : 1;
}
