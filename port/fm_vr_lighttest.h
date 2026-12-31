/* The extra lights (GRAPHICS > EXTRA LIGHTS) and the light test: what each
 * set of them costs, measured in one run on the headset. Included by fm_vr.c
 * only; no GL and no SDL, so the test's logic can be run on a PC with made-up
 * frames. The including file provides log_line(fmt, ...).
 *
 * The test (a file LIGHT_TEST.txt in the import folder; the Quest activity
 * sets FM573_LIGHT_TEST=1 for that run): 8 rounds of A all extra lights on,
 * B marquee light off, C all off, 4 s each, the first second of each not
 * counted. It only says which lights to draw with (an override); the player's
 * settings are never changed, so nothing of it can be saved. Anything that
 * stops it (menu, headset, start) throws the unfinished round away. */
#ifndef FM_VR_LIGHTTEST_H
#define FM_VR_LIGHTTEST_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define XL_MARQUEE 1u
#define XL_TOPPER  2u
#define XL_BUTTONS 4u
#define XL_HAND    8u
#define XL_TV      16u
#define XL_ALL     31u

#define LT_ROUNDS  8
#define LT_STRETCH 4.0      /* seconds per state */
#define LT_SKIP    1.0      /* of which not counted */
#define LT_MAXS    8192     /* samples per state: 8 x 3 s at 120 Hz, two eyes for the GPU */

enum { LT_IVL, LT_CPU, LT_LAMPS, LT_GPU, LT_KINDS };

typedef struct {
    int on, done, running, round, state;
    double t;                                   /* seconds into this stretch */
    int n[3][LT_KINDS], at_round[3][LT_KINDS];  /* samples so far; at this round's start */
    float v[3][LT_KINDS][LT_MAXS];
    double diff[2][2][LT_ROUNDS];               /* [B-A, C-A][GPU, CPU][round] */
    int diff_gpu_ok[LT_ROUNDS];
    char summary[1600];
} fm_lt;

static const char *const k_lt_name[3] = { "A all on     ", "B marquee off", "C all off    " };
static const unsigned k_lt_mask[3] = { XL_ALL, XL_ALL & ~XL_MARQUEE, 0u };

static void lt_add(fm_lt *t, int kind, double v) {
    int *n = &t->n[t->state][kind];
    if (*n < LT_MAXS) t->v[t->state][kind][(*n)++] = (float)v;
}

static void lt_gpu(fm_lt *t, double frame_ms) {   /* one GPU timing, as a whole frame's */
    if (t->running && t->t > LT_SKIP) lt_add(t, LT_GPU, frame_ms);
}

static int lt_cmp(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

/* Mean and median of the samples from..to; -1 when there are none. */
static void lt_stat(const float *v, int from, int to, double *mean, double *median) {
    static float s[LT_MAXS];
    const int n = to - from;
    if (n <= 0) { *mean = *median = -1.0; return; }
    double sum = 0;
    for (int i = 0; i < n; i++) sum += s[i] = v[from + i];
    qsort(s, (size_t)n, sizeof s[0], lt_cmp);
    *mean = sum / n;
    *median = n & 1 ? s[n / 2] : 0.5 * (s[n / 2 - 1] + s[n / 2]);
}

static void lt_round_start(fm_lt *t) {
    memcpy(t->at_round, t->n, sizeof t->n);
    t->state = 0;
    t->t = 0;
}

static void lt_line(fm_lt *t, const char *line) {
    const size_t k = strlen(t->summary);
    snprintf(t->summary + k, sizeof t->summary - k, "%s\n", line);
    log_line("%s", line);
}

static void lt_finish(fm_lt *t, int scale_pct) {
    char line[220];
    t->summary[0] = 0;
    snprintf(line, sizeof line, "LIGHT TEST result: %d rounds, %.0f s counted of each %.0f s, eye scale fixed at %d%%; mean/median",
             LT_ROUNDS, LT_STRETCH - LT_SKIP, LT_STRETCH, scale_pct);
    lt_line(t, line);
    for (int s = 0; s < 3; s++) {
        double mean[LT_KINDS], med[LT_KINDS];
        for (int k = 0; k < LT_KINDS; k++) lt_stat(t->v[s][k], 0, t->n[s][k], &mean[k], &med[k]);
        snprintf(line, sizeof line, "LIGHT TEST %s: gpu %.2f/%.2f ms, cpu %.2f/%.2f ms, xr %.1f/%.1f fps, lamps %.1f/%.0f",
                 k_lt_name[s], mean[LT_GPU], med[LT_GPU], mean[LT_CPU], med[LT_CPU],
                 mean[LT_IVL] > 0 ? 1000.0 / mean[LT_IVL] : 0.0, med[LT_IVL] > 0 ? 1000.0 / med[LT_IVL] : 0.0,
                 mean[LT_LAMPS], med[LT_LAMPS]);
        lt_line(t, line);
    }
    for (int d = 0; d < 2; d++) {
        char part[2][96];
        for (int m = 0; m < 2; m++) {   /* GPU, CPU */
            double sum = 0, sq = 0, lo = 1e9, hi = -1e9;
            int n = 0;
            for (int r = 0; r < LT_ROUNDS; r++) {
                if (m == 0 && !t->diff_gpu_ok[r]) continue;
                const double x = t->diff[d][m][r];
                sum += x; sq += x * x; n++;
                if (x < lo) lo = x;
                if (x > hi) hi = x;
            }
            const double mean = n ? sum / n : 0.0, var = n > 1 ? (sq - n * mean * mean) / (n - 1) : 0.0;
            if (n) snprintf(part[m], sizeof part[m], "%s %+.2f ms (sd %.2f, %+.2f to %+.2f, %d rounds)", m ? "cpu" : "gpu", mean, sqrt(var > 0 ? var : 0.0), lo, hi, n);
            else snprintf(part[m], sizeof part[m], "%s - (not measured)", m ? "cpu" : "gpu");
        }
        snprintf(line, sizeof line, "LIGHT TEST %s per round: %s; %s", d ? "C-A" : "B-A", part[0], part[1]);
        lt_line(t, line);
    }
}

/* Once a frame. interval_ms, cpu_ms and lamps are the frame just finished;
 * why = what keeps the test from running now, or NULL. Returns the lights to
 * draw the coming frame with (XL_ bits), or -1 = the player's own. */
static int lt_frame(fm_lt *t, double interval_ms, const char *why, double cpu_ms, int lamps, int scale_pct) {
    if (!t->on || t->done) return -1;
    if (why) {
        if (t->running) {
            log_line("LIGHT TEST paused (%s): round %d will be done again", why, t->round + 1);
            memcpy(t->n, t->at_round, sizeof t->n);
            t->running = 0;
        }
        return -1;
    }
    if (!t->running) {
        t->running = 1;
        lt_round_start(t);
        log_line("LIGHT TEST round %d/%d: %s", t->round + 1, LT_ROUNDS, k_lt_name[0]);
        return (int)k_lt_mask[0];
    }
    t->t += interval_ms * 0.001;
    if (t->t > LT_SKIP) {
        lt_add(t, LT_IVL, interval_ms);
        lt_add(t, LT_CPU, cpu_ms);
        lt_add(t, LT_LAMPS, lamps);
    }
    if (t->t < LT_STRETCH) return (int)k_lt_mask[t->state];
    if (++t->state == 3) {
        double mean[3][LT_KINDS], med;
        for (int s = 0; s < 3; s++)
            for (int k = 0; k < LT_KINDS; k++) lt_stat(t->v[s][k], t->at_round[s][k], t->n[s][k], &mean[s][k], &med);
        const int r = t->round;
        t->diff_gpu_ok[r] = mean[0][LT_GPU] >= 0 && mean[1][LT_GPU] >= 0 && mean[2][LT_GPU] >= 0;
        for (int d = 0; d < 2; d++) {
            t->diff[d][0][r] = mean[d + 1][LT_GPU] - mean[0][LT_GPU];
            t->diff[d][1][r] = mean[d + 1][LT_CPU] - mean[0][LT_CPU];
        }
        for (int s = 0; s < 3; s++)
            log_line("LIGHT TEST round %d %s: gpu %.2f ms, cpu %.2f ms, lamps %.1f", r + 1, k_lt_name[s], mean[s][LT_GPU], mean[s][LT_CPU], mean[s][LT_LAMPS]);
        if (++t->round == LT_ROUNDS) {
            t->done = 1;
            t->running = 0;
            lt_finish(t, scale_pct);
            return -1;
        }
        lt_round_start(t);
    }
    t->t = 0;
    log_line("LIGHT TEST round %d/%d: %s", t->round + 1, LT_ROUNDS, k_lt_name[t->state]);
    return (int)k_lt_mask[t->state];
}

#endif
