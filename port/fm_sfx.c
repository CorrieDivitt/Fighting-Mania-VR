/* fm_sfx.c - see fm_sfx.h. All sounds are made here from sine waves and
 * filtered noise; nothing is recorded or copied.
 *
 *   THUD   a glove landing on a padded pad: a short burst of dull, low-passed
 *          noise (the foam taking the blow) over a heavily damped 75 Hz bump,
 *          with a faint slap on top that is brighter for a harder punch.
 *          Nothing rings: about 0.1 s. (The first version had a falling
 *          pitched tone and a 0.3 s tail; on the headset it sounded like a
 *          drum with reverb.)
 *   CLACK  a pad knocked back against its rest stop: a subtle, muffled
 *          "tok" (170 and 380 Hz dying away in about 10 ms, with a soft
 *          low-passed tap), about 0.045 s. Between the punch thud (75 Hz,
 *          dull noise) and the buttons. (Before 2026-11-21 18:15 it was a
 *          hard 430/1150 Hz knock with a sharp click; the user wanted it
 *          lower, shorter and more of a subtle thud.)
 *   SMACK  the game took a hit on a lit pad: a bright crack and a quick
 *          rising two-tone ring with a little shimmer, about 0.25 s, on top
 *          of the thud.
 *   CLICK  a microswitch button: a high tick over a small mid thump.
 *   TICK   a light, very short tick.
 *
 * Playback: SDL3 (the Windows build) opens a second stream on the default
 * output, beside the game's; SDL2 opens a second device. Voices are added
 * under the stream's lock and mixed in its callback, 48 kHz float stereo. */
#include "fm_sfx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SFX_RATE   48000
#define SFX_VOICES 16

typedef struct {
    int kind, live;
    float gain, pan_l, pan_r;
    unsigned rng;
    int t, len;                 /* samples played, total */
    float lp, bp1, bp2, phase[3];
} sfx_voice;

static float frand(unsigned *s) {          /* -1 .. 1 */
    *s = *s * 1664525u + 1013904223u;
    return (float)(*s >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

static int sfx_len(int kind, int rate) {
    switch (kind) {
    case FM_SFX_THUD:  return (int)(0.13f * (float)rate);
    case FM_SFX_CLACK: return (int)(0.045f * (float)rate);
    case FM_SFX_SMACK: return (int)(0.30f * (float)rate);
    case FM_SFX_CLICK: return (int)(0.05f * (float)rate);
    default:           return (int)(0.02f * (float)rate);
    }
}

static void voice_start(sfx_voice *v, int kind, float gain, unsigned seed, int rate) {
    memset(v, 0, sizeof *v);
    v->kind = kind; v->gain = gain; v->rng = seed * 2654435761u + 12345u;
    v->len = sfx_len(kind, rate); v->live = 1;
    v->pan_l = v->pan_r = 0.70710678f;
}

/* One mono sample; advances the voice. */
static float voice_next(sfx_voice *v, int rate) {
    const float dt = 1.0f / (float)rate, two_pi = 6.2831853f;
    float t = (float)v->t * dt, g = v->gain, s = 0.0f;
    float attack = t < 0.0015f ? t / 0.0015f : 1.0f;
    switch (v->kind) {
    case FM_SFX_THUD: {
        /* Mostly dull noise, gone in a few tens of milliseconds: foam takes
         * the blow and nothing rings. A low, heavily damped bump under it
         * gives the weight; a faint short slap on top, brighter for a harder
         * punch. No pitched tone that lingers (that read as a drum). */
        float hard = g > 1.0f ? 1.0f : g;
        float n = frand(&v->rng);
        float a1 = 1.0f - expf(-two_pi * 320.0f * dt);         /* two one-pole low-passes: a dull thump */
        v->lp += a1 * (n - v->lp);
        v->bp1 += a1 * (v->lp - v->bp1);
        float dull = v->bp1 * 4.0f * expf(-t / 0.028f);
        v->phase[0] += two_pi * 75.0f * dt;
        float bump = sinf(v->phase[0]) * expf(-t / 0.018f);
        float a2 = 1.0f - expf(-two_pi * (600.0f + 900.0f * hard) * dt);
        v->bp2 += a2 * (n - v->bp2);
        v->phase[2] += a2 * (v->bp2 - v->phase[2]);             /* second pole: no hiss */
        float slap = v->phase[2] * 2.0f * expf(-t / 0.006f);
        s = (1.30f * dull + 0.90f * bump + 0.18f * slap) * attack;
        break;
    }
    case FM_SFX_CLACK: {
        /* The pad's frame bumping the cabinet through its rubber stop: a
         * subtle, muffled "tok". Two low wooden modes (170 and 380 Hz) that
         * die away within about ten milliseconds, and a soft tap of noise
         * low-passed near 900 Hz instead of a click. Nothing rings. */
        v->phase[0] += two_pi * 170.0f * dt;
        v->phase[1] += two_pi * 380.0f * dt;
        float n = frand(&v->rng);
        float a1 = 1.0f - expf(-two_pi * 900.0f * dt);
        v->lp += a1 * (n - v->lp);
        v->bp1 += a1 * (v->lp - v->bp1);                       /* two poles: no hiss */
        s = (0.55f * sinf(v->phase[0]) * expf(-t / 0.011f)
           + 0.25f * sinf(v->phase[1]) * expf(-t / 0.006f)
           + 0.90f * v->bp1 * expf(-t / 0.0025f)) * attack * 0.75f;
        break;
    }
    case FM_SFX_SMACK: {
        /* A clean hit: a crack of bright noise and a quick upward sweep
         * (500 to 1500 Hz in 70 ms) with a fifth above it, that rings out
         * over a quarter second with a little shimmer. Played on top of the
         * thud, so the low end is left to that. */
        float sweep = 500.0f + 1000.0f * (1.0f - expf(-t / 0.025f));
        v->phase[0] += two_pi * sweep * dt;
        v->phase[1] += two_pi * sweep * 1.5f * dt;
        v->phase[2] += two_pi * 7.0f * dt;                        /* shimmer */
        float n = frand(&v->rng);
        float hp = n - v->lp; v->lp += 0.25f * (n - v->lp);
        float ring = (0.55f * sinf(v->phase[0]) + 0.30f * sinf(v->phase[1]))
                   * expf(-t / 0.085f) * (0.85f + 0.15f * sinf(v->phase[2]));
        s = (ring + 0.55f * hp * expf(-t / 0.006f)) * attack;
        break;
    }
    case FM_SFX_CLICK:
        v->phase[0] += two_pi * 2600.0f * dt;
        v->phase[1] += two_pi * 900.0f * dt;
        s = 0.45f * sinf(v->phase[0]) * expf(-t / 0.004f) + 0.40f * sinf(v->phase[1]) * expf(-t / 0.010f)
          + 0.25f * frand(&v->rng) * expf(-t / 0.0015f);
        break;
    default:
        v->phase[0] += two_pi * 3400.0f * dt;
        s = 0.30f * sinf(v->phase[0]) * expf(-t / 0.0025f) * attack;
        break;
    }
    if (++v->t >= v->len) v->live = 0;
    return s * g;
}

void fm_sfx_render(int kind, float gain, unsigned seed, float *out, int n, int rate) {
    sfx_voice v;
    voice_start(&v, kind, gain, seed, rate);
    for (int i = 0; i < n; i++) out[i] = v.live ? voice_next(&v, rate) : 0.0f;
}

#ifndef FM_SFX_NO_SDL
#include "psx_sdl.h"
#include <stdarg.h>

/* A small log, <data folder>/vr_sfx_log.txt, rewritten at each start: how
 * the stream came up, and the first plays with how often the audio callback
 * has run, so a silent cabinet can be diagnosed from the file alone. Also
 * echoed to stderr. */
#ifndef FM573_DATA_DIR
#define FM573_DATA_DIR "data573"
#endif
static FILE *s_log;
static int s_log_lines;
static volatile unsigned s_feeds, s_feed_frames;

static void sfx_log(const char *fmt, ...) {
    if (s_log_lines > 200) return;
    if (!s_log) {
        const char *dir = getenv("FM573_USER");   /* the player's folder in a release */
        if (!dir || !*dir) dir = getenv("FM573_DATA");
        char path[1024];
        snprintf(path, sizeof path, "%s/vr_sfx_log.txt", dir && *dir ? dir : FM573_DATA_DIR);
        s_log = fopen(path, "w");
    }
    va_list ap;
    va_start(ap, fmt);
    char line[512];
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    fprintf(stderr, "[fm_sfx] %s\n", line);
    if (s_log) { fprintf(s_log, "%s\n", line); fflush(s_log); }
    s_log_lines++;
}

static sfx_voice s_voice[SFX_VOICES];
static float s_volume = 1.0f;
static int s_state;             /* 0 not tried, 1 playing, -1 unavailable */
static unsigned s_seed = 1;

static void mix(float *out, int frames) {
    s_feeds++; s_feed_frames += (unsigned)frames;
    memset(out, 0, (size_t)frames * 2 * sizeof(float));
    for (int i = 0; i < SFX_VOICES; i++) {
        sfx_voice *v = &s_voice[i];
        for (int f = 0; f < frames && v->live; f++) {
            float s = voice_next(v, SFX_RATE);
            out[2 * f] += s * v->pan_l;
            out[2 * f + 1] += s * v->pan_r;
        }
    }
    for (int i = 0; i < frames * 2; i++) {
        float x = out[i] * s_volume;
        out[i] = x / (1.0f + fabsf(x) * 0.6f);   /* soft limit: loud hits squash, never clip */
    }
}

#if defined(PSX_SDL3)
static SDL_AudioStream *s_stream;

static void SDLCALL feed(void *user, SDL_AudioStream *stream, int additional, int total) {
    (void)user; (void)total;
    float buf[512 * 2];
    while (additional > 0) {
        int frames = additional / (int)(2 * sizeof(float));
        if (frames <= 0) frames = 1;
        if (frames > 512) frames = 512;
        mix(buf, frames);
        if (!SDL_PutAudioStreamData(stream, buf, frames * 2 * (int)sizeof(float))) break;
        additional -= frames * 2 * (int)sizeof(float);
    }
}
static void lock(void) { SDL_LockAudioStream(s_stream); }
static void unlock(void) { SDL_UnlockAudioStream(s_stream); }
#else
static SDL_AudioDeviceID s_dev;

static void SDLCALL feed(void *user, Uint8 *stream, int len) {
    (void)user;
    mix((float *)stream, len / (int)(2 * sizeof(float)));
}
static void lock(void) { SDL_LockAudioDevice(s_dev); }
static void unlock(void) { SDL_UnlockAudioDevice(s_dev); }
#endif

void fm_sfx_init(float volume) {
    if (s_state) return;
    s_volume = volume;
    s_state = -1;
    sfx_log("starting (volume %.2f)", (double)volume);
    if (volume <= 0.0f) sfx_log("cabinet sounds silent (volume 0); the stream opens anyway so the menu can turn them up");
    /* The game normally has audio up already; if not, start it. NB: psx_sdl.h
     * maps SDL_InitSubSystem to the SDL2 convention in both builds (0 = ok);
     * reading SDL3's true-on-success there made this give up every time
     * (found 2026-11-21 with SDL3's disk audio driver). */
    if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        sfx_log("no cabinet sounds: SDL audio would not start (%s)", SDL_GetError());
        return;
    }
#if defined(PSX_SDL3)
    SDL_AudioSpec spec;
    SDL_zero(spec);
    spec.freq = SFX_RATE; spec.format = SDL_AUDIO_F32; spec.channels = 2;
    s_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL);
    if (!s_stream) {
        sfx_log("no cabinet sounds: could not open an audio stream (%s)", SDL_GetError());
        return;
    }
    if (!SDL_ResumeAudioStreamDevice(s_stream))
        sfx_log("audio stream would not start (%s)", SDL_GetError());
#else
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = SFX_RATE; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 256;
    want.callback = feed;
    s_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!s_dev) {
        sfx_log("no cabinet sounds: could not open an audio device (%s)", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(s_dev, 0);
#endif
    s_state = 1;
#if defined(PSX_SDL3)
    {
        SDL_AudioSpec dev;
        int frames = 0;
        SDL_AudioDeviceID id = SDL_GetAudioStreamDevice(s_stream);
        const char *name = SDL_GetAudioDeviceName(id);
        if (SDL_GetAudioDeviceFormat(id, &dev, &frames))
            sfx_log("cabinet sounds on (thud v2, volume %.2f): device %u '%s', %d Hz, %d ch, %d frames, paused %d",
                    (double)volume, (unsigned)id, name ? name : "?", dev.freq, dev.channels, frames,
                    (int)SDL_AudioStreamDevicePaused(s_stream));
        else
            sfx_log("cabinet sounds on (thud v2, volume %.2f); device format unknown (%s)", (double)volume, SDL_GetError());
    }
#else
    sfx_log("cabinet sounds on (thud v2, volume %.2f, SDL2 device %u)", (double)volume, (unsigned)s_dev);
#endif
    fm_sfx_play(FM_SFX_CLICK, 0.5f, 0.0f);     /* one soft click at start: the stream works */
}

void fm_sfx_play(int kind, float gain, float pan) {
    if (s_state != 1 || gain <= 0.01f || kind < 0 || kind >= FM_SFX_KINDS) return;
    {
        static int s_plays;
        if (s_plays++ < 40)
            sfx_log("play %d: kind %d gain %.2f pan %.2f; callback has run %u times, %u frames", s_plays, kind,
                    (double)gain, (double)pan, s_feeds, s_feed_frames);
    }
    pan = pan < -1.0f ? -1.0f : pan > 1.0f ? 1.0f : pan;
    float a = (pan + 1.0f) * 0.78539816f;        /* equal-power pan */
    lock();
    int pick = 0;
    for (int i = 0; i < SFX_VOICES; i++) {        /* a free voice, else the oldest */
        if (!s_voice[i].live) { pick = i; break; }
        if (s_voice[i].t > s_voice[pick].t) pick = i;
    }
    voice_start(&s_voice[pick], kind, gain, s_seed++, SFX_RATE);
    s_voice[pick].pan_l = cosf(a); s_voice[pick].pan_r = sinf(a);
    unlock();
}
#endif

/* The cabinet sounds' volume, any time (0 silent .. 2). */
void fm_sfx_set_volume(float volume) {
    s_volume = volume < 0.0f ? 0.0f : volume > 2.0f ? 2.0f : volume;
}
float fm_sfx_volume(void) { return s_volume; }
