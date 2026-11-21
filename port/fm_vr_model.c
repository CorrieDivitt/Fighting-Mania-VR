/*
 * fm_vr_model.c - geometry for the VR scene: the Fighting Mania cabinet, the
 * room it stands in, and a stand-in boxing glove. See fm_vr_model.h.
 *
 * The cabinet follows Konami's operator's manual (GQ918-JA): the front and
 * side elevations on p.8 give the outline, the padded roll, the leaning safety
 * bars, the coin door and the marquee; the parts drawings on p.10 give the
 * glove holders, the Start/Select panel, the monitor glass and the marquee's
 * dot-matrix window and speakers. Plain materials only: no artwork.
 */
#include "fm_vr_model.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979f
#define HW (CAB_W * 0.5f)                 /* half width, outside */
#define HC (CAB_W * 0.5f - CAB_SIDE_T)    /* half width between the side panels */

/* ------------------------------------------------------------ the buffer */
void fm_vbuf_init(fm_vbuf *b) {
    memset(b, 0, sizeof *b);
    b->m[0] = b->m[5] = b->m[10] = b->m[15] = 1;
    b->col[0] = b->col[1] = b->col[2] = 1;
}

void fm_vbuf_free(fm_vbuf *b) {
    free(b->v);
    b->v = NULL;
    b->count = b->cap = 0;
}

static void set_identity(fm_vbuf *b) {
    memset(b->m, 0, sizeof b->m);
    b->m[0] = b->m[5] = b->m[10] = b->m[15] = 1;
}

static void colour(fm_vbuf *b, float r, float g, float bl) {
    b->col[0] = r; b->col[1] = g; b->col[2] = bl;
}

/* One vertex, through the buffer's transform (normals: its 3x3 part). */
static void put(fm_vbuf *b, const float p[3], const float n[3], float u, float v) {
    if (b->count == b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        float *nv = (float *)realloc(b->v, cap * FM_VTX * sizeof(float));
        if (!nv) return;
        b->v = nv; b->cap = cap;
    }
    float *o = b->v + b->count * FM_VTX;
    const float *m = b->m;
    for (int i = 0; i < 3; i++) {
        o[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
        o[3 + i] = m[i] * n[0] + m[4 + i] * n[1] + m[8 + i] * n[2];
    }
    float l = sqrtf(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]);
    if (l > 0) { o[3] /= l; o[4] /= l; o[5] /= l; }
    o[6] = u; o[7] = v;
    o[8] = b->col[0]; o[9] = b->col[1]; o[10] = b->col[2];
    b->count++;
}

static void cross3(const float a[3], const float c[3], float o[3]) {
    o[0] = a[1] * c[2] - a[2] * c[1];
    o[1] = a[2] * c[0] - a[0] * c[2];
    o[2] = a[0] * c[1] - a[1] * c[0];
}

static void norm3(float v[3]) {
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; }
}

/* Flat quad with a given normal; uv runs 0..1 from a (0,0) to c (1,1). */
static void quad_n(fm_vbuf *b, const float a[3], const float c1[3], const float c2[3], const float d[3],
                   const float n[3]) {
    put(b, a, n, 0, 0); put(b, c1, n, 1, 0); put(b, c2, n, 1, 1);
    put(b, a, n, 0, 0); put(b, c2, n, 1, 1); put(b, d, n, 0, 1);
}

/* Flat quad, corners anticlockwise seen from outside. */
static void quad(fm_vbuf *b, const float a[3], const float c1[3], const float c2[3], const float d[3]) {
    float e1[3] = { c1[0] - a[0], c1[1] - a[1], c1[2] - a[2] };
    float e2[3] = { d[0] - a[0], d[1] - a[1], d[2] - a[2] };
    float n[3];
    cross3(e1, e2, n);
    norm3(n);
    quad_n(b, a, c1, c2, d, n);
}

static void box(fm_vbuf *b, float x0, float x1, float y0, float y1, float z0, float z1) {
    float t;
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    if (z0 > z1) { t = z0; z0 = z1; z1 = t; }
#define P(x, y, z) (float[3]){ (x), (y), (z) }
    quad(b, P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1));   /* +z */
    quad(b, P(x1, y0, z0), P(x0, y0, z0), P(x0, y1, z0), P(x1, y1, z0));   /* -z */
    quad(b, P(x1, y0, z1), P(x1, y0, z0), P(x1, y1, z0), P(x1, y1, z1));   /* +x */
    quad(b, P(x0, y0, z0), P(x0, y0, z1), P(x0, y1, z1), P(x0, y1, z0));   /* -x */
    quad(b, P(x0, y1, z1), P(x1, y1, z1), P(x1, y1, z0), P(x0, y1, z0));   /* +y */
    quad(b, P(x0, y0, z0), P(x1, y0, z0), P(x1, y0, z1), P(x0, y0, z1));   /* -y */
}

/* A box given in depth (distance behind the cabinet's front) instead of z. */
static void dbox(fm_vbuf *b, float x0, float x1, float y0, float y1, float d0, float d1) {
    box(b, x0, x1, y0, y1, -d1, -d0);
}

/* A convex outline in (depth, height), extruded from x0 to x1. */
static void prism_x(fm_vbuf *b, float x0, float x1, const float (*dh)[2], int n) {
    float area = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        area += (-dh[i][0]) * dh[j][1] - (-dh[j][0]) * dh[i][1];   /* in (z, y) */
    }
    float s = area >= 0 ? 1.0f : -1.0f;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float zi = -dh[i][0], yi = dh[i][1], zj = -dh[j][0], yj = dh[j][1];
        float nrm[3] = { 0, -s * (zj - zi), s * (yj - yi) };
        norm3(nrm);
        quad_n(b, P(x0, yi, zi), P(x1, yi, zi), P(x1, yj, zj), P(x0, yj, zj), nrm);
    }
    for (int side = 0; side < 2; side++) {
        float x = side ? x1 : x0;
        float nrm[3] = { side ? 1.0f : -1.0f, 0, 0 };
        for (int i = 1; i + 1 < n; i++) {
            put(b, P(x, dh[0][1], -dh[0][0]), nrm, 0, 0);
            put(b, P(x, dh[i][1], -dh[i][0]), nrm, 0, 0);
            put(b, P(x, dh[i + 1][1], -dh[i + 1][0]), nrm, 0, 0);
        }
    }
}

/* Two unit vectors square to `t` and to each other. */
static void perp_frame(const float t[3], float u[3], float v[3]) {
    float a[3] = { 0, 1, 0 };
    if (fabsf(t[1]) > 0.9f) { a[0] = 1; a[1] = 0; }
    cross3(a, t, u); norm3(u);
    cross3(t, u, v); norm3(v);
}

/* Cylinder or cone from a to c, smooth sides, optional end caps. */
static void cyl(fm_vbuf *b, const float a[3], const float c[3], float ra, float rc, int seg, int cap_a, int cap_c) {
    float t[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    float len = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    if (len <= 0) return;
    t[0] /= len; t[1] /= len; t[2] /= len;
    float u[3], v[3];
    perp_frame(t, u, v);
    for (int i = 0; i < seg; i++) {
        float a0 = 2 * PI * (float)i / (float)seg, a1 = 2 * PI * (float)(i + 1) / (float)seg;
        float r0[3], r1[3], n0[3], n1[3], pa0[3], pa1[3], pc0[3], pc1[3];
        for (int k = 0; k < 3; k++) {
            r0[k] = cosf(a0) * u[k] + sinf(a0) * v[k];
            r1[k] = cosf(a1) * u[k] + sinf(a1) * v[k];
            n0[k] = r0[k] * len + t[k] * (ra - rc);
            n1[k] = r1[k] * len + t[k] * (ra - rc);
            pa0[k] = a[k] + r0[k] * ra; pa1[k] = a[k] + r1[k] * ra;
            pc0[k] = c[k] + r0[k] * rc; pc1[k] = c[k] + r1[k] * rc;
        }
        norm3(n0); norm3(n1);
        put(b, pa0, n0, 0, 0); put(b, pa1, n1, 0, 0); put(b, pc1, n1, 0, 0);
        put(b, pa0, n0, 0, 0); put(b, pc1, n1, 0, 0); put(b, pc0, n0, 0, 0);
        float back[3] = { -t[0], -t[1], -t[2] };
        if (cap_a && ra > 0) { put(b, a, back, 0, 0); put(b, pa1, back, 0, 0); put(b, pa0, back, 0, 0); }
        if (cap_c && rc > 0) { put(b, c, t, 0, 0); put(b, pc0, t, 0, 0); put(b, pc1, t, 0, 0); }
    }
}

/* Round tube along a path, smooth all the way. */
static void tube(fm_vbuf *b, const float (*p)[3], int n, float r, int seg) {
    if (n < 2 || seg > 32) return;
    float ring[2][33][3], rn[2][33][3], u[3] = { 0, 0, 0 }, v[3];
    for (int i = 0; i < n; i++) {
        const float *q0 = p[i > 0 ? i - 1 : i], *q1 = p[i + 1 < n ? i + 1 : i];
        float t[3] = { q1[0] - q0[0], q1[1] - q0[1], q1[2] - q0[2] };
        norm3(t);
        if (i == 0) perp_frame(t, u, v);
        else {   /* carry the frame along the path so the tube does not twist */
            float d = u[0] * t[0] + u[1] * t[1] + u[2] * t[2];
            for (int k = 0; k < 3; k++) u[k] -= t[k] * d;
            norm3(u);
            cross3(t, u, v); norm3(v);
        }
        int cur = i & 1;
        for (int s = 0; s <= seg; s++) {
            float a = 2 * PI * (float)s / (float)seg;
            for (int k = 0; k < 3; k++) {
                rn[cur][s][k] = cosf(a) * u[k] + sinf(a) * v[k];
                ring[cur][s][k] = p[i][k] + rn[cur][s][k] * r;
            }
        }
        if (i == 0) continue;
        int prev = cur ^ 1;
        for (int s = 0; s < seg; s++) {
            put(b, ring[prev][s], rn[prev][s], 0, 0); put(b, ring[prev][s + 1], rn[prev][s + 1], 0, 0);
            put(b, ring[cur][s + 1], rn[cur][s + 1], 0, 0);
            put(b, ring[prev][s], rn[prev][s], 0, 0); put(b, ring[cur][s + 1], rn[cur][s + 1], 0, 0);
            put(b, ring[cur][s], rn[cur][s], 0, 0);
        }
    }
}

static void ellipsoid(fm_vbuf *b, float cx, float cy, float cz, float rx, float ry, float rz, int seg, int rings) {
    for (int j = 0; j < rings; j++) {
        float t0 = PI * (float)j / (float)rings, t1 = PI * (float)(j + 1) / (float)rings;
        for (int i = 0; i < seg; i++) {
            float a0 = 2 * PI * (float)i / (float)seg, a1 = 2 * PI * (float)(i + 1) / (float)seg;
            float d[4][3] = {
                { sinf(t0) * cosf(a0), cosf(t0), sinf(t0) * sinf(a0) },
                { sinf(t0) * cosf(a1), cosf(t0), sinf(t0) * sinf(a1) },
                { sinf(t1) * cosf(a1), cosf(t1), sinf(t1) * sinf(a1) },
                { sinf(t1) * cosf(a0), cosf(t1), sinf(t1) * sinf(a0) },
            };
            float p[4][3], nn[4][3];
            for (int k = 0; k < 4; k++) {
                p[k][0] = cx + d[k][0] * rx; p[k][1] = cy + d[k][1] * ry; p[k][2] = cz + d[k][2] * rz;
                nn[k][0] = d[k][0] / rx; nn[k][1] = d[k][1] / ry; nn[k][2] = d[k][2] / rz;
                norm3(nn[k]);
            }
            put(b, p[0], nn[0], 0, 0); put(b, p[1], nn[1], 0, 0); put(b, p[2], nn[2], 0, 0);
            put(b, p[0], nn[0], 0, 0); put(b, p[2], nn[2], 0, 0); put(b, p[3], nn[3], 0, 0);
        }
    }
}

/* Flat ring (r0 = 0: a disc) in the local xy plane at height z, facing +z. */
static void ring_z(fm_vbuf *b, float cx, float cy, float z, float r0, float r1, int seg) {
    float n[3] = { 0, 0, 1 };
    for (int i = 0; i < seg; i++) {
        float a0 = 2 * PI * (float)i / (float)seg, a1 = 2 * PI * (float)(i + 1) / (float)seg;
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        quad_n(b, P(cx + c0 * r0, cy + s0 * r0, z), P(cx + c0 * r1, cy + s0 * r1, z),
               P(cx + c1 * r1, cy + s1 * r1, z), P(cx + c1 * r0, cy + s1 * r0, z), n);
    }
}

/* Part of a cylinder's skin, axis along x at (cy, cz): angle 0 faces +z,
 * positive angles go up. */
static void arc_x(fm_vbuf *b, float x0, float x1, float cy, float cz, float r, float a0, float a1, int seg) {
    for (int i = 0; i < seg; i++) {
        float t0 = a0 + (a1 - a0) * (float)i / (float)seg, t1 = a0 + (a1 - a0) * (float)(i + 1) / (float)seg;
        float n0[3] = { 0, sinf(t0), cosf(t0) }, n1[3] = { 0, sinf(t1), cosf(t1) };
        float p00[3] = { x0, cy + n0[1] * r, cz + n0[2] * r }, p10[3] = { x1, cy + n0[1] * r, cz + n0[2] * r };
        float p01[3] = { x0, cy + n1[1] * r, cz + n1[2] * r }, p11[3] = { x1, cy + n1[1] * r, cz + n1[2] * r };
        put(b, p00, n0, 0, 0); put(b, p10, n0, 0, 0); put(b, p11, n1, 0, 0);
        put(b, p00, n0, 0, 0); put(b, p11, n1, 0, 0); put(b, p01, n1, 0, 0);
    }
}

/* ---------------------------------------------------------------- colours */
/* Plain finishes in the machine's colours: change them here. The purple
 * body and recess walls, the orange bar sleeves, the blue monitor surround
 * and the yellow panel under it are taken from video of a real cabinet
 * (2026-11-21). The clip does not show the lower half or the marquee, so the
 * roll, control panel, coin door and marquee trim are still guesses. */
#define C_BODY    0.300f, 0.240f, 0.560f   /* cabinet front and recess walls: purple */
#define C_SIDE    0.190f, 0.150f, 0.370f   /* the two big side panels: darker purple */
#define C_DARK    0.045f, 0.045f, 0.050f   /* bezel, recess, trim */
#define C_PANEL   0.330f, 0.335f, 0.350f   /* control panel top, marquee side panels */
#define C_METAL   0.560f, 0.570f, 0.590f   /* brackets, end caps, coin door */
#define C_STEEL   0.380f, 0.390f, 0.410f   /* kick plate, door frame */
#define C_FOAM    0.070f, 0.070f, 0.075f   /* the roll's padding */
#define C_SLEEVE  0.950f, 0.500f, 0.120f   /* safety bar sleeves: orange */
#define C_BLUE    0.100f, 0.200f, 0.430f   /* monitor surround */
#define C_YELLOW  0.850f, 0.680f, 0.120f   /* instruction panel under the monitor (no text) */
#define C_BLACK   0.020f, 0.020f, 0.022f

/* The yellow panel under the monitor (see the monitor section below). */
float fm_model_card_y(void) {
    float oh = MONITOR_H * 0.5f + 0.030f;
    return 0.5f * ((SHELF_H + 0.050f) + (MONITOR_Y - oh - 0.078f));
}
float fm_model_card_depth(void) { return PAD_PLANE_DEPTH + GLASS_BACK + 0.0015f; }

void fm_model_marquee_frame(float out[16]) {
    float uy = CAB_H - 0.006f - MARQUEE_BOT_H, uz = MARQUEE_BOT_DEPTH - MARQUEE_TOP_DEPTH;   /* up the face */
    float len = sqrtf(uy * uy + uz * uz);
    uy /= len; uz /= len;
    memset(out, 0, 16 * sizeof(float));
    out[0] = 1;                       /* x */
    out[5] = uy; out[6] = uz;         /* y: up the face (it leans toward the player) */
    out[9] = -uz; out[10] = uy;       /* z: out of the face, tipped down */
    out[13] = (MARQUEE_BOT_H + CAB_H - 0.006f) * 0.5f;
    out[14] = -(MARQUEE_BOT_DEPTH + MARQUEE_TOP_DEPTH + 0.012f) * 0.5f;
    out[15] = 1;
}

/* One safety bar: from the marquee underside down the lean to the roll's
 * height, then turning in to the end of the roll. side = +1 right, -1 left. */
static void safety_bar(fm_vbuf *b, float side) {
    float x = side * BAR_X;
#define BAR_D(h) (BAR_TOP_DEPTH - (BAR_TOP_H - (h)) * BAR_SLOPE)
    float path[12][3];
    int n = 0;
    float hs[3] = { BAR_TOP_H + 0.02f, 1.2f, 0.83f };
    for (int i = 0; i < 3; i++) { path[n][0] = x; path[n][1] = hs[i]; path[n][2] = -BAR_D(hs[i]); n++; }
    /* The elbow into the roll's end cap. */
    float p0[3] = { x, 0.83f, -BAR_D(0.83f) }, p1[3] = { x, ROLL_Y, -ROLL_DEPTH - 0.004f };
    float p2[3] = { side * (ROLL_HALF + 0.004f), ROLL_Y, -ROLL_DEPTH };
    for (int i = 1; i <= 8; i++) {
        float t = (float)i / 8.0f, w0 = (1 - t) * (1 - t), w1 = 2 * t * (1 - t), w2 = t * t;
        for (int k = 0; k < 3; k++) path[n][k] = w0 * p0[k] + w1 * p1[k] + w2 * p2[k];
        n++;
    }
    colour(b, C_METAL);
    tube(b, (const float (*)[3])path, n, 0.021f, 14);
    /* Mounting block under the marquee. */
    dbox(b, x - 0.04f, x + 0.04f, BAR_TOP_H - 0.012f, BAR_TOP_H + 0.03f, BAR_TOP_DEPTH - 0.045f, BAR_TOP_DEPTH + 0.045f);
    /* The padded sleeve. */
    colour(b, C_SLEEVE);
    cyl(b, P(x, 1.608f, -BAR_D(1.608f)), P(x, 0.972f, -BAR_D(0.972f)), 0.031f, 0.031f, 18, 1, 1);
#undef BAR_D
}

void fm_model_cabinet(fm_vbuf *b) {
    const float glass = PAD_PLANE_DEPTH + GLASS_BACK;         /* depth of the monitor glass */
    const float picture = PAD_PLANE_DEPTH + MONITOR_BACK;
    set_identity(b);

    /* --- Body between the side panels (its fronts sit 6 mm behind theirs). */
    colour(b, C_BODY);
    dbox(b, -HC, HC, CAB_FOOT_H, ROLLZONE_Y0, LOWER_DEPTH + 0.006f, CAB_D);
    dbox(b, -HC, HC, ROLLZONE_Y0, SHELF_H, ROLLZONE_DEPTH + 0.006f, CAB_D);
    dbox(b, -HC, HC, SHELF_H, RECESS_TOP_H, picture + 0.004f, CAB_D);
    {
        const float top[5][2] = {
            { COLUMN_DEPTH + 0.006f, RECESS_TOP_H }, { MARQUEE_BOT_DEPTH + 0.006f, MARQUEE_BOT_H },
            { MARQUEE_TOP_DEPTH + 0.006f, CAB_H - 0.006f }, { TOP_FLAT_DEPTH, CAB_H - 0.006f },
            { CAB_D, BACK_TOP_H - 0.006f },
        };
        prism_x(b, -HC, HC, top, 5);
    }
    /* --- Side panels: the outline of the p.8 side elevation. */
    colour(b, C_SIDE);
    for (int i = -1; i <= 1; i += 2) {
        float x0 = (float)i * HC, x1 = (float)i * HW;
        dbox(b, x0, x1, CAB_FOOT_H, ROLLZONE_Y0, LOWER_DEPTH, CAB_D);
        dbox(b, x0, x1, ROLLZONE_Y0, SHELF_H, ROLLZONE_DEPTH, CAB_D);
        dbox(b, x0, x1, SHELF_H, RECESS_TOP_H, COLUMN_DEPTH - 0.006f, CAB_D);
        const float top[5][2] = {
            { COLUMN_DEPTH - 0.006f, RECESS_TOP_H }, { MARQUEE_BOT_DEPTH, MARQUEE_BOT_H },
            { MARQUEE_TOP_DEPTH, CAB_H }, { TOP_FLAT_DEPTH, CAB_H }, { CAB_D, BACK_TOP_H },
        };
        prism_x(b, x0 < x1 ? x0 : x1, x0 < x1 ? x1 : x0, top, 5);
    }
    /* --- Recess: side walls the pads hinge on, with the dividing lines the
     * drawings show between the pad bays. */
    for (int i = -1; i <= 1; i += 2) {
        float x0 = (float)i * RECESS_HALF, x1 = (float)i * HC;
        colour(b, C_BODY);
        dbox(b, x0, x1, SHELF_H, RECESS_TOP_H, COLUMN_DEPTH, picture + 0.004f);
        colour(b, C_BLACK);
        const float lines[4] = { 0.893f, 1.141f, 1.389f, 1.637f };
        for (int k = 0; k < 4; k++) {
            dbox(b, x0, x1, lines[k] - 0.004f, lines[k] + 0.004f, COLUMN_DEPTH - 0.0015f, COLUMN_DEPTH);
            dbox(b, x0 - (float)i * 0.0015f, x0, lines[k] - 0.004f, lines[k] + 0.004f, COLUMN_DEPTH, glass);
        }
    }
    /* --- Monitor: a dark mask at the glass with a shroud back to the picture. */
    {
        float ow = MONITOR_W * 0.5f + 0.030f, oh = MONITOR_H * 0.5f + 0.030f;   /* opening */
        float pw = MONITOR_W * 0.5f, ph = MONITOR_H * 0.5f, my = MONITOR_Y;
        colour(b, C_DARK);
        dbox(b, -RECESS_HALF, RECESS_HALF, my + oh, RECESS_TOP_H, glass + 0.002f, picture + 0.004f);
        dbox(b, -RECESS_HALF, RECESS_HALF, SHELF_H, my - oh, glass + 0.002f, picture + 0.004f);
        dbox(b, -RECESS_HALF, -ow, my - oh, my + oh, glass + 0.002f, picture + 0.004f);
        dbox(b, ow, RECESS_HALF, my - oh, my + oh, glass + 0.002f, picture + 0.004f);
        colour(b, C_BLACK);
        float zg = -(glass + 0.002f), zp = -picture;
        quad(b, P(-ow, my + oh, zg), P(ow, my + oh, zg), P(pw, my + ph, zp), P(-pw, my + ph, zp));     /* top */
        quad(b, P(ow, my - oh, zg), P(-ow, my - oh, zg), P(-pw, my - ph, zp), P(pw, my - ph, zp));     /* bottom */
        quad(b, P(-ow, my - oh, zg), P(-ow, my + oh, zg), P(-pw, my + ph, zp), P(-pw, my - ph, zp));   /* left */
        quad(b, P(ow, my + oh, zg), P(ow, my - oh, zg), P(pw, my - ph, zp), P(pw, my + ph, zp));       /* right */
        /* Behind the glass, on the mask: a blue surround to the picture, deeper
         * under it (where the maker's name is on the real machine), and the
         * yellow instruction panel below that. Plain colour, no lettering. */
        {
            float d0 = glass + 0.0005f, d1 = glass + 0.002f, bw = ow + 0.028f;
            colour(b, C_BLUE);
            dbox(b, -bw, bw, my + oh, my + oh + 0.024f, d0, d1);
            dbox(b, -bw, bw, my - oh - 0.064f, my - oh, d0, d1);
            dbox(b, -bw, -ow, my - oh, my + oh, d0, d1);
            dbox(b, ow, bw, my - oh, my + oh, d0, d1);
            colour(b, C_YELLOW);   /* 1 mm further back: the instruction card goes in front of it */
            dbox(b, -bw + 0.012f, bw - 0.012f, SHELF_H + 0.050f, my - oh - 0.078f, fm_model_card_depth(), d1 + 0.001f);
        }
        /* A thin frame round the glass. */
        colour(b, C_STEEL);
        dbox(b, -RECESS_HALF, RECESS_HALF, RECESS_TOP_H - 0.012f, RECESS_TOP_H, glass - 0.006f, glass + 0.002f);
        dbox(b, -RECESS_HALF, RECESS_HALF, SHELF_H, SHELF_H + 0.012f, glass - 0.006f, glass + 0.002f);
    }
    /* --- Control panel: the padded roll across the front with its plate of
     * five studs, the panel top behind it, and the two glove holders. */
    colour(b, C_FOAM);
    cyl(b, P(-ROLL_HALF, ROLL_Y, -ROLL_DEPTH), P(ROLL_HALF, ROLL_Y, -ROLL_DEPTH), ROLL_R, ROLL_R, 32, 0, 0);
    colour(b, C_METAL);
    for (int i = -1; i <= 1; i += 2)
        cyl(b, P((float)i * ROLL_HALF, ROLL_Y, -ROLL_DEPTH), P((float)i * (ROLL_HALF + 0.016f), ROLL_Y, -ROLL_DEPTH),
            ROLL_R + 0.005f, ROLL_R + 0.005f, 32, 1, 1);
    colour(b, C_PANEL);
    arc_x(b, -0.175f, 0.175f, ROLL_Y, -ROLL_DEPTH, ROLL_R + 0.003f, -0.50f, 0.50f, 10);
    colour(b, C_BLACK);
    for (int i = -2; i <= 2; i++)
        ellipsoid(b, (float)i * 0.068f, ROLL_Y, -ROLL_DEPTH + ROLL_R + 0.003f, 0.010f, 0.010f, 0.004f, 12, 6);
    colour(b, C_PANEL);
    dbox(b, -0.300f, 0.300f, SHELF_H - 0.004f, BUTTON_Y, ROLL_DEPTH + 0.010f, COLUMN_DEPTH);
    colour(b, C_DARK);   /* bezels under the three buttons */
    {
        float up[16] = { 1, 0, 0, 0,  0, 0, -1, 0,  0, 1, 0, 0,  0, 0, 0, 1 };   /* local +z -> +y */
        memcpy(b->m, up, sizeof up);
        for (int i = -1; i <= 1; i++) ring_z(b, (float)i * BUTTON_DX, BUTTON_DEPTH, BUTTON_Y + 0.001f, 0, 0.040f, 24);
        set_identity(b);
    }
    for (int i = -1; i <= 1; i += 2) {   /* glove holders: a tray with raised sides */
        float cx = (float)i * 0.215f;
        colour(b, C_DARK);
        dbox(b, cx - 0.062f, cx + 0.062f, BUTTON_Y, BUTTON_Y + 0.010f, 0.115f, 0.305f);
        dbox(b, cx - 0.062f, cx - 0.050f, BUTTON_Y, BUTTON_Y + 0.045f, 0.115f, 0.305f);
        dbox(b, cx + 0.050f, cx + 0.062f, BUTTON_Y, BUTTON_Y + 0.045f, 0.115f, 0.305f);
        dbox(b, cx - 0.062f, cx + 0.062f, BUTTON_Y, BUTTON_Y + 0.060f, 0.293f, 0.305f);
    }
    /* --- Safety bars. */
    safety_bar(b, -1.0f);
    safety_bar(b, 1.0f);
    /* --- Lower front: coin door, cash door, kick plate, feet. */
    {
        float f = LOWER_DEPTH + 0.006f;   /* the face they sit on */
        colour(b, C_STEEL);
        dbox(b, -0.108f, 0.108f, 0.100f, 0.648f, f - 0.004f, f);
        colour(b, C_METAL);
        dbox(b, -0.096f, 0.096f, 0.388f, 0.636f, f - 0.009f, f);     /* coin mechanism plate */
        dbox(b, -0.096f, 0.096f, 0.112f, 0.372f, f - 0.008f, f);     /* cash door */
        colour(b, C_BLACK);
        dbox(b, -0.030f, 0.026f, 0.556f, 0.606f, f - 0.016f, f);     /* coin entry */
        dbox(b, -0.030f, 0.026f, 0.412f, 0.458f, f - 0.013f, f);     /* coin return */
        cyl(b, P(0.056f, 0.505f, -f + 0.009f), P(0.056f, 0.505f, -f + 0.016f), 0.011f, 0.011f, 16, 0, 1);   /* return lever */
        cyl(b, P(0.060f, 0.245f, -f + 0.008f), P(0.060f, 0.245f, -f + 0.013f), 0.012f, 0.012f, 16, 0, 1);   /* lock */
        colour(b, C_STEEL);
        const float kick[4][2] = { { f, 0.150f }, { f - 0.010f, 0.150f }, { f - 0.034f, 0.0f }, { f, 0.0f } };
        prism_x(b, -HC, HC, kick, 4);
        colour(b, C_BLACK);
        for (int i = -1; i <= 1; i += 2)
            for (int k = 0; k < 2; k++) {
                float d = k ? CAB_D - 0.09f : 0.20f;
                cyl(b, P((float)i * 0.36f, 0, -d), P((float)i * 0.36f, CAB_FOOT_H, -d), 0.032f, 0.022f, 16, 0, 0);
            }
    }
    /* --- Sliders (not on the real machine): a plate on the outside of each
     * side panel with an upright track and a tick every tenth. Right: room
     * lights; left: pad lamps. The knobs and markers are drawn by fm_vr.c. */
    for (int i = -1; i <= 1; i += 2) {
        float sx = (float)i;
        colour(b, C_DARK);
        dbox(b, sx * HW, sx * (HW + SLIDER_PLATE_W), SLIDER_Y0 - 0.075f, SLIDER_Y1 + 0.075f, SLIDER_DEPTH, SLIDER_DEPTH + 0.020f);
        colour(b, C_STEEL);
        dbox(b, sx * SLIDER_X - 0.005f, sx * SLIDER_X + 0.005f, SLIDER_Y0 - 0.012f, SLIDER_Y1 + 0.012f,
             SLIDER_DEPTH - 0.002f, SLIDER_DEPTH);
        for (int k = 0; k <= 10; k++) {
            float y = SLIDER_Y0 + (SLIDER_Y1 - SLIDER_Y0) * (float)k / 10.0f, w = (k % 5) ? 0.012f : 0.020f;
            dbox(b, sx * (SLIDER_X + 0.030f), sx * (SLIDER_X + 0.030f + w), y - 0.0015f, y + 0.0015f,
                 SLIDER_DEPTH - 0.001f, SLIDER_DEPTH);
        }
    }
    /* --- Marquee face: the raised dot-matrix housing in the middle and a
     * speaker panel each side. */
    fm_model_marquee_frame(b->m);
    {
        float fh = 0.5f * sqrtf((CAB_H - 0.006f - MARQUEE_BOT_H) * (CAB_H - 0.006f - MARQUEE_BOT_H) +
                                (MARQUEE_BOT_DEPTH - MARQUEE_TOP_DEPTH) * (MARQUEE_BOT_DEPTH - MARQUEE_TOP_DEPTH));
        colour(b, C_DARK);
        box(b, -0.222f, 0.222f, -fh + 0.004f, fh + 0.004f, 0.0f, 0.022f);
        colour(b, C_METAL);   /* rim round the window */
        float w = MARQUEE_LED_W * 0.5f, h = MARQUEE_LED_H * 0.5f;
        box(b, -w - 0.012f, w + 0.012f, h, h + 0.012f, 0.022f, 0.027f);
        box(b, -w - 0.012f, w + 0.012f, -h - 0.012f, -h, 0.022f, 0.027f);
        box(b, -w - 0.012f, -w, -h, h, 0.022f, 0.027f);
        box(b, w, w + 0.012f, -h, h, 0.022f, 0.027f);
        for (int i = -1; i <= 1; i += 2) {
            float cx = (float)i * 0.322f;
            colour(b, C_PANEL);
            box(b, cx - 0.090f, cx + 0.090f, -fh + 0.010f, fh - 0.006f, 0.0f, 0.010f);
            colour(b, C_BLACK);
            ring_z(b, cx, 0, 0.0105f, 0, 0.060f, 28);          /* grille */
            colour(b, C_DARK);
            ring_z(b, cx, 0, 0.0110f, 0.020f, 0.024f, 28);
            ring_z(b, cx, 0, 0.0110f, 0.038f, 0.042f, 28);
            colour(b, C_METAL);
            ring_z(b, cx, 0, 0.0115f, 0.060f, 0.068f, 28);     /* trim ring */
        }
    }
    set_identity(b);
}

/* POP topper: a light box at the cabinet's width on two brackets on the
 * cabinet's flat top, a red trim up each side as on the user's photo. The art
 * window is left open at the front; fm_vr.c draws the lit art in it. */
#define C_TRIM    0.700f, 0.080f, 0.060f   /* topper side trims: red */
void fm_model_topper(fm_vbuf *b) {
    const float hw = TOPPER_W * 0.5f, d0 = TOPPER_DEPTH, d1 = TOPPER_DEPTH + TOPPER_BOX_D;
    const float art_bot = TOPPER_ART_Y - 0.5f * TOPPER_ART_H, art_top = art_bot + TOPPER_ART_H, ax = TOPPER_ART_W * 0.5f;
    set_identity(b);
    colour(b, C_DARK);
    dbox(b, -hw, hw, TOPPER_BOT, TOPPER_TOP, d0 + 0.012f, d1);                 /* the box, behind the art */
    dbox(b, -ax, ax, art_top, TOPPER_TOP, d0, d0 + 0.012f);                    /* frame: top */
    dbox(b, -ax, ax, TOPPER_BOT, art_bot, d0, d0 + 0.012f);                    /*   bottom */
    colour(b, C_TRIM);                                                          /* red trims, a little proud */
    dbox(b, -hw, -ax, TOPPER_BOT, TOPPER_TOP, d0 - 0.006f, d0 + 0.012f);
    dbox(b, ax, hw, TOPPER_BOT, TOPPER_TOP, d0 - 0.006f, d0 + 0.012f);
    colour(b, C_STEEL);                                                         /* brackets down to the top */
    for (int i = -1; i <= 1; i += 2) {
        float x = (float)i * 0.300f;
        dbox(b, x - 0.030f, x + 0.030f, CAB_H, TOPPER_BOT, d0 + 0.015f, d1 - 0.005f);
        dbox(b, x - 0.050f, x + 0.050f, CAB_H, CAB_H + 0.006f, d0 + 0.005f, d1 + 0.040f);   /* foot plate */
    }
}

void fm_model_room(fm_vbuf *b) {
    float x0 = -ROOM_HALF_W, x1 = ROOM_HALF_W, z0 = -ROOM_BACK, z1 = ROOM_FRONT, h = ROOM_H;
    set_identity(b);
    colour(b, 0.070f, 0.070f, 0.080f);   /* ceiling (the floor and walls: fm_model_room_floor, _walls) */
    quad_n(b, P(x0, h, z0), P(x1, h, z0), P(x1, h, z1), P(x0, h, z1), (float[3]){ 0, -1, 0 });
    colour(b, 0.050f, 0.050f, 0.055f);   /* skirting */
    box(b, x0, x1, 0, 0.09f, z0, z0 + 0.012f);
    box(b, x0, x1, 0, 0.09f, z1 - 0.012f, z1);
    box(b, x0, x0 + 0.012f, 0, 0.09f, z0, z1);
    box(b, x1 - 0.012f, x1, 0, 0.09f, z0, z1);
}

/* Quad with uv given per corner (a, c1, c2, d). */
static void quad_uv(fm_vbuf *b, const float a[3], const float c1[3], const float c2[3], const float d[3],
                    const float n[3], const float uv[8]) {
    put(b, a, n, uv[0], uv[1]); put(b, c1, n, uv[2], uv[3]); put(b, c2, n, uv[4], uv[5]);
    put(b, a, n, uv[0], uv[1]); put(b, c2, n, uv[4], uv[5]); put(b, d, n, uv[6], uv[7]);
}

/* The carpet: uv = (x, z) in metres, for the pattern drawn by the shader. */
void fm_model_room_floor(fm_vbuf *b) {
    float x0 = -ROOM_HALF_W, x1 = ROOM_HALF_W, z0 = -ROOM_BACK, z1 = ROOM_FRONT;
    set_identity(b);
    colour(b, 1, 1, 1);
    quad_uv(b, P(x0, 0, z1), P(x1, 0, z1), P(x1, 0, z0), P(x0, 0, z0), (float[3]){ 0, 1, 0 },
            (float[8]){ x0, z1, x1, z1, x1, z0, x0, z0 });
}

/* The four walls: uv = (metres along the walls, running on round the room
 * from the back left corner, height in metres). */
void fm_model_room_walls(fm_vbuf *b) {
    float x0 = -ROOM_HALF_W, x1 = ROOM_HALF_W, z0 = -ROOM_BACK, z1 = ROOM_FRONT, h = ROOM_H;
    float w = x1 - x0, d = z1 - z0;
    set_identity(b);
    colour(b, 1, 1, 1);
    quad_uv(b, P(x0, 0, z0), P(x1, 0, z0), P(x1, h, z0), P(x0, h, z0), (float[3]){ 0, 0, 1 },
            (float[8]){ 0, 0, w, 0, w, h, 0, h });                                         /* back */
    quad_uv(b, P(x1, 0, z0), P(x1, 0, z1), P(x1, h, z1), P(x1, h, z0), (float[3]){ -1, 0, 0 },
            (float[8]){ w, 0, w + d, 0, w + d, h, w, h });                                 /* right */
    quad_uv(b, P(x1, 0, z1), P(x0, 0, z1), P(x0, h, z1), P(x1, h, z1), (float[3]){ 0, 0, -1 },
            (float[8]){ w + d, 0, 2 * w + d, 0, 2 * w + d, h, w + d, h });                 /* front */
    quad_uv(b, P(x0, 0, z1), P(x0, 0, z0), P(x0, h, z0), P(x0, h, z1), (float[3]){ 1, 0, 0 },
            (float[8]){ 2 * w + d, 0, 2 * w + 2 * d, 0, 2 * w + 2 * d, h, 2 * w + d, h }); /* left */
}

void fm_model_glove(fm_vbuf *b) {
    set_identity(b);
    colour(b, 1.0f, 1.0f, 1.0f);
    ellipsoid(b, 0.0f, -0.006f, -0.018f, 0.062f, 0.074f, 0.068f, 20, 12);    /* the mitt */
    ellipsoid(b, 0.004f, -0.004f, -0.036f, 0.058f, 0.068f, 0.050f, 20, 12);  /* knuckle padding */
    ellipsoid(b, 0.036f, 0.060f, -0.018f, 0.025f, 0.026f, 0.046f, 14, 8);    /* thumb */
    colour(b, 0.55f, 0.55f, 0.55f);
    cyl(b, P(0, 0, 0.030f), P(0, 0, 0.125f), 0.046f, 0.051f, 20, 0, 0);      /* cuff */
    colour(b, 0.12f, 0.12f, 0.12f);
    ring_z(b, 0, 0, 0.123f, 0, 0.049f, 20);                                  /* the dark of the opening */
}
