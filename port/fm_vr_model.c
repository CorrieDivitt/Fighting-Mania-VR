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

/* T-moulding along one straight edge of a side panel's outline, from
 * (d0, h0) to (d1, h1) in (depth, height), on the side away from the panel
 * (to the right when walking from the first point to the second, seen from
 * +x): a strip `w` thick over the panel's edge, x0 to x1. */
static void edge_strip(fm_vbuf *b, float x0, float x1, float d0, float h0, float d1, float h1, float w) {
    float dd = d1 - d0, dh = h1 - h0, len = sqrtf(dd * dd + dh * dh);
    if (len < 1e-6f) return;
    dd /= len; dh /= len;
    float od = -dh, oh = dd;                           /* outward, in (depth, height) */
    float a0 = d0 - dd * w, b0 = h0 - dh * w, a1 = d1 + dd * w, b1 = h1 + dh * w;   /* run past the corners */
    const float q[4][2] = { { a0, b0 }, { a1, b1 }, { a1 + od * w, b1 + oh * w }, { a0 + od * w, b0 + oh * w } };
    prism_x(b, x0, x1, q, 4);
}

static void tri(fm_vbuf *b, const float a[3], const float c[3], const float d[3]) {
    float u[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] }, v[3] = { d[0] - a[0], d[1] - a[1], d[2] - a[2] }, n[3];
    n[0] = u[1] * v[2] - u[2] * v[1]; n[1] = u[2] * v[0] - u[0] * v[2]; n[2] = u[0] * v[1] - u[1] * v[0];
    norm3(n);
    put(b, a, n, 0, 0); put(b, c, n, 0, 0); put(b, d, n, 0, 0);
}

/* A warning sticker facing +z at height z: a coloured label with a warning
 * triangle at its left and grey bars where its text would be. Plain shapes,
 * no lettering. kind 0: red label, white triangle (the "watch your head"
 * labels under the head); 1: white label with a yellow band and a yellow
 * triangle (the caution sticker over the monitor). */
static void sticker(fm_vbuf *b, float cx, float cy, float z, float w, float h, int kind) {
    float n[3] = { 0, 0, 1 }, x0 = cx - w * 0.5f, y0 = cy - h * 0.5f;
    if (kind == 0) colour(b, 0.80f, 0.06f, 0.05f); else colour(b, 0.90f, 0.90f, 0.86f);
    quad_n(b, P(x0, y0, z), P(x0 + w, y0, z), P(x0 + w, y0 + h, z), P(x0, y0 + h, z), n);
    if (kind == 1) {   /* yellow band across the top */
        colour(b, 0.95f, 0.78f, 0.08f);
        quad_n(b, P(x0, y0 + h * 0.72f, z + 0.0002f), P(x0 + w, y0 + h * 0.72f, z + 0.0002f),
               P(x0 + w, y0 + h, z + 0.0002f), P(x0, y0 + h, z + 0.0002f), n);
    }
    float ts = h * 0.70f, tx = x0 + h * 0.15f + ts * 0.5f, ty = cy - (kind == 1 ? h * 0.10f : 0.0f);
    if (kind == 1) ts *= 0.8f;
    if (kind == 0) colour(b, 0.97f, 0.97f, 0.95f); else colour(b, 0.95f, 0.78f, 0.08f);
    tri(b, P(tx - ts * 0.5f, ty - ts * 0.42f, z + 0.0004f), P(tx + ts * 0.5f, ty - ts * 0.42f, z + 0.0004f), P(tx, ty + ts * 0.45f, z + 0.0004f));
    colour(b, 0.04f, 0.04f, 0.04f);   /* the exclamation mark */
    quad_n(b, P(tx - ts * 0.05f, ty - ts * 0.10f, z + 0.0006f), P(tx + ts * 0.05f, ty - ts * 0.10f, z + 0.0006f),
           P(tx + ts * 0.05f, ty + ts * 0.25f, z + 0.0006f), P(tx - ts * 0.05f, ty + ts * 0.25f, z + 0.0006f), n);
    quad_n(b, P(tx - ts * 0.05f, ty - ts * 0.30f, z + 0.0006f), P(tx + ts * 0.05f, ty - ts * 0.30f, z + 0.0006f),
           P(tx + ts * 0.05f, ty - ts * 0.20f, z + 0.0006f), P(tx - ts * 0.05f, ty - ts * 0.20f, z + 0.0006f), n);
    /* "text": two or three bars */
    if (kind == 0) colour(b, 0.97f, 0.97f, 0.95f); else colour(b, 0.35f, 0.35f, 0.35f);
    float bx0 = x0 + h * 0.3f + ts, bx1 = x0 + w - h * 0.15f;
    int lines = kind == 0 ? 1 : 3;
    for (int i = 0; i < lines; i++) {
        float ly = kind == 0 ? cy : y0 + h * (0.16f + 0.17f * (float)i), lh = kind == 0 ? h * 0.30f : h * 0.07f;
        quad_n(b, P(bx0, ly - lh * 0.5f, z + 0.0004f), P(bx1, ly - lh * 0.5f, z + 0.0004f),
               P(bx1, ly + lh * 0.5f, z + 0.0004f), P(bx0, ly + lh * 0.5f, z + 0.0004f), n);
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
 * (2026-11-21); the orange roll with red end caps, yellow bar sleeves and
 * black bars from the user's photo of a cabinet front (cabinetfront.png).
 * The control panel, coin door and marquee trim are still guesses. */
#define C_BODY    0.300f, 0.240f, 0.560f   /* cabinet front and recess walls: purple */
#define C_SIDE    0.150f, 0.150f, 0.165f   /* the two big side panels: charcoal grey (user's 45-degree photo, cabinet45.png) */
#define C_EDGE    0.700f, 0.080f, 0.060f   /* red T-moulding on the front edges (all photos) */
#define C_DARK    0.045f, 0.045f, 0.050f   /* bezel, recess, trim */
#define C_PANEL   0.330f, 0.335f, 0.350f   /* control panel top, marquee side panels */
#define C_METAL   0.560f, 0.570f, 0.590f   /* brackets, end caps, coin door */
#define C_STEEL   0.380f, 0.390f, 0.410f   /* kick plate, door frame */
#define C_ROLL    0.950f, 0.520f, 0.100f   /* the roll's padding: orange (user's photo, cabinetfront.png) */
#define C_ROLLEND 0.720f, 0.090f, 0.060f   /*   its end caps: red */
#define C_BAR     0.060f, 0.060f, 0.065f   /* safety bar tubes: black */
#define C_SLEEVE  0.950f, 0.480f, 0.120f   /* safety bar sleeves: orange (video, JPcabinetfront.jpg, cabinet45.png; one photo has yellow) */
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
    colour(b, C_BAR);
    tube(b, (const float (*)[3])path, n, 0.021f, 14);
    /* Mounting block under the marquee. */
    dbox(b, x - 0.04f, x + 0.04f, BAR_TOP_H - 0.012f, BAR_TOP_H + 0.03f, BAR_TOP_DEPTH - 0.045f, BAR_TOP_DEPTH + 0.045f);
    /* The padded sleeve. */
    colour(b, C_SLEEVE);
    cyl(b, P(x, 1.640f, -BAR_D(1.640f)), P(x, 0.900f, -BAR_D(0.900f)), 0.031f, 0.031f, 18, 1, 1);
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
    /* --- Red T-moulding along each side panel's front edges, from the floor
     * up the lower front, over the step behind the roll, up the column and
     * along the head (every photo shows it). And two recessed carry handles
     * low on each side (cabinet45.png). */
    {
        const float o[8][2] = {
            { LOWER_DEPTH, CAB_FOOT_H }, { LOWER_DEPTH, ROLLZONE_Y0 }, { ROLLZONE_DEPTH, ROLLZONE_Y0 },
            { ROLLZONE_DEPTH, SHELF_H }, { COLUMN_DEPTH - 0.006f, SHELF_H }, { COLUMN_DEPTH - 0.006f, RECESS_TOP_H },
            { MARQUEE_BOT_DEPTH, MARQUEE_BOT_H }, { MARQUEE_TOP_DEPTH, CAB_H },
        };
        colour(b, C_EDGE);
        for (int i = -1; i <= 1; i += 2) {
            float xa = (float)i * (HC - 0.002f), xb = (float)i * (HW + 0.003f);
            float lo = xa < xb ? xa : xb, hi = xa < xb ? xb : xa;
            for (int k = 0; k + 1 < 8; k++) edge_strip(b, lo, hi, o[k][0], o[k][1], o[k + 1][0], o[k + 1][1], 0.004f);
        }
        for (int i = -1; i <= 1; i += 2)
            for (int k = 0; k < 2; k++) {
                float d = k ? 0.95f : 0.42f, y = 0.80f, x = (float)i * (HW + 0.001f);
                colour(b, C_METAL);
                box(b, x, x + (float)i * 0.004f, y - 0.035f, y + 0.035f, -(d - 0.075f), -(d + 0.075f));
                colour(b, C_BLACK);
                box(b, x + (float)i * 0.004f, x + (float)i * 0.005f, y - 0.018f, y + 0.020f, -(d - 0.055f), -(d + 0.055f));
                colour(b, C_STEEL);
                box(b, x + (float)i * 0.004f, x + (float)i * 0.010f, y + 0.010f, y + 0.018f, -(d - 0.045f), -(d + 0.045f));
            }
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
            /* Caution sticker above the picture (JPcabinetfront.jpg): plain shapes, no text. */
            {
                float up[16] = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1 };
                memcpy(b->m, up, sizeof up);
                sticker(b, 0.0f, my + oh + 0.024f + 0.032f, -(d0 - 0.0001f), 0.300f, 0.046f, 1);
                set_identity(b);
            }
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
    colour(b, C_ROLL);
    cyl(b, P(-ROLL_HALF, ROLL_Y, -ROLL_DEPTH), P(ROLL_HALF, ROLL_Y, -ROLL_DEPTH), ROLL_R, ROLL_R, 32, 0, 0);
    colour(b, C_ROLLEND);
    for (int i = -1; i <= 1; i += 2)
        cyl(b, P((float)i * ROLL_HALF, ROLL_Y, -ROLL_DEPTH), P((float)i * (ROLL_HALF + 0.016f), ROLL_Y, -ROLL_DEPTH),
            ROLL_R + 0.005f, ROLL_R + 0.005f, 32, 1, 1);
    /* The plate of five studs on the roll's front (manual p.10, and the
     * dot-matrix cabinet in JPcabinetfront.jpg; one later cabinet has a plain
     * roll): a recessed panel in the roll's colour with five round bosses. */
    colour(b, 0.820f, 0.420f, 0.080f);
    arc_x(b, -0.200f, 0.200f, ROLL_Y, -ROLL_DEPTH, ROLL_R + 0.0015f, -0.55f, 0.55f, 12);
    colour(b, C_ROLL);
    for (int i = -2; i <= 2; i++)
        ellipsoid(b, (float)i * 0.072f, ROLL_Y, -ROLL_DEPTH + ROLL_R + 0.0015f, 0.014f, 0.014f, 0.005f, 14, 6);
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
    /* The hand panel beside the right plate (the room lights): a plate with a
     * dark window at the top for the turning model of the current hand. Its
     * buttons, dots and the model are drawn by fm_vr.c. */
    {
        const float x0 = HW + SLIDER_PLATE_W, x1 = HW + 2.0f * SLIDER_PLATE_W;
        colour(b, C_DARK);
        dbox(b, x0, x1, SLIDER_Y0 - 0.075f, SLIDER_Y1 + 0.075f, SLIDER_DEPTH, SLIDER_DEPTH + 0.020f);
        colour(b, 0.015f, 0.015f, 0.025f);
        dbox(b, x0 + 0.010f, x1 - 0.010f, HANDPANEL_WIN_Y - 0.085f, HANDPANEL_WIN_Y + 0.085f, SLIDER_DEPTH - 0.0015f, SLIDER_DEPTH);
        colour(b, C_STEEL);   /* a lip under the window */
        dbox(b, x0 + 0.006f, x1 - 0.006f, HANDPANEL_WIN_Y - 0.092f, HANDPANEL_WIN_Y - 0.085f, SLIDER_DEPTH - 0.040f, SLIDER_DEPTH);
    }
    /* A third plate beside the left one: blacklight strength. */
    {
        const float x0 = -(HW + SLIDER_PLATE_W), x1 = -(HW + 2.0f * SLIDER_PLATE_W), tx = -SLIDER_X3;
        colour(b, C_DARK);
        dbox(b, x0, x1, SLIDER_Y0 - 0.075f, SLIDER_Y1 + 0.075f, SLIDER_DEPTH, SLIDER_DEPTH + 0.020f);
        colour(b, C_STEEL);
        dbox(b, tx - 0.005f, tx + 0.005f, SLIDER_Y0 - 0.012f, SLIDER_Y1 + 0.012f, SLIDER_DEPTH - 0.002f, SLIDER_DEPTH);
        for (int k = 0; k <= 10; k++) {
            float y = SLIDER_Y0 + (SLIDER_Y1 - SLIDER_Y0) * (float)k / 10.0f, w = (k % 5) ? 0.012f : 0.020f;
            dbox(b, tx - 0.030f, tx - 0.030f - w, y - 0.0015f, y + 0.0015f, SLIDER_DEPTH - 0.001f, SLIDER_DEPTH);
        }
    }
    /* The autoplay plate, far left (testing aid): its button and lamp are
     * drawn by fm_vr.c. */
    {
        const float x0 = -(HW + 2.0f * SLIDER_PLATE_W), x1 = -(HW + 3.0f * SLIDER_PLATE_W);
        colour(b, C_DARK);
        dbox(b, x0, x1, SLIDER_Y0 - 0.075f, SLIDER_Y1 + 0.075f, SLIDER_DEPTH, SLIDER_DEPTH + 0.020f);
        colour(b, C_STEEL);   /* a ring round the button */
        dbox(b, x1 + 0.012f, x0 - 0.012f, AUTOPANEL_BTN_Y - 0.054f, AUTOPANEL_BTN_Y + 0.054f, SLIDER_DEPTH - 0.002f, SLIDER_DEPTH);
        colour(b, 0.015f, 0.015f, 0.025f);   /* a dark window for the lamp */
        dbox(b, x1 + 0.014f, x0 - 0.014f, AUTOPANEL_ICON_Y - 0.060f, AUTOPANEL_ICON_Y + 0.060f, SLIDER_DEPTH - 0.0015f, SLIDER_DEPTH);
    }
    /* The pop-out plate, far left beyond the autoplay plate: its buttons,
     * dots and labels are drawn by fm_vr.c. */
    {
        const float x0 = -(HW + 3.0f * SLIDER_PLATE_W), x1 = -(HW + 4.0f * SLIDER_PLATE_W);
        colour(b, C_DARK);
        dbox(b, x0, x1, SLIDER_Y0 - 0.075f, SLIDER_Y1 + 0.075f, SLIDER_DEPTH, SLIDER_DEPTH + 0.020f);
    }
    /* The picture plate, far right: its buttons, dots and labels are drawn
     * by fm_vr.c. */
    {
        const float x0 = HW + 2.0f * SLIDER_PLATE_W, x1 = HW + 3.0f * SLIDER_PLATE_W;
        colour(b, C_DARK);
        dbox(b, x0, x1, SLIDER_Y0 - 0.075f, SLIDER_Y1 + 0.075f, SLIDER_DEPTH, SLIDER_DEPTH + 0.020f);
    }
    /* A fourth plate on the right, beyond the picture plate: the pads
     * see-through slider (track and ticks; knob and label drawn by fm_vr.c). */
    {
        const float x0 = HW + 3.0f * SLIDER_PLATE_W, x1 = HW + 4.0f * SLIDER_PLATE_W, tx = SLIDER_X4;
        colour(b, C_DARK);
        dbox(b, x0, x1, SLIDER_Y0 - 0.075f, SLIDER_Y1 + 0.075f, SLIDER_DEPTH, SLIDER_DEPTH + 0.020f);
        colour(b, C_STEEL);
        dbox(b, tx - 0.005f, tx + 0.005f, SLIDER_Y0 - 0.012f, SLIDER_Y1 + 0.012f, SLIDER_DEPTH - 0.002f, SLIDER_DEPTH);
        for (int k = 0; k <= 10; k++) {
            float y = SLIDER_Y0 + (SLIDER_Y1 - SLIDER_Y0) * (float)k / 10.0f, w = (k % 5) ? 0.012f : 0.020f;
            dbox(b, tx + 0.030f, tx + 0.030f + w, y - 0.0015f, y + 0.0015f, SLIDER_DEPTH - 0.001f, SLIDER_DEPTH);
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
        /* Speaker boxes either side (JPcabinetfront.jpg): black, with a square
         * mesh grille and the round driver dimly behind it; a red trim
         * between each box and the middle, and at the outer edges; a red
         * "watch your head" sticker on the band under each box. */
        for (int i = -1; i <= 1; i += 2) {
            float cx = (float)i * 0.322f;
            colour(b, C_BLACK);
            box(b, cx - 0.090f, cx + 0.090f, -fh + 0.004f, fh, 0.0f, 0.012f);
            colour(b, 0.085f, 0.085f, 0.090f);                  /* mesh grille */
            box(b, cx - 0.074f, cx + 0.074f, -fh + 0.040f, fh - 0.014f, 0.012f, 0.0135f);
            colour(b, 0.050f, 0.050f, 0.055f);                  /* driver seen through it */
            ring_z(b, cx, 0.013f, 0.0137f, 0.030f, 0.052f, 28);
            colour(b, 0.035f, 0.035f, 0.040f);
            ring_z(b, cx, 0.013f, 0.0137f, 0.0f, 0.018f, 20);
            colour(b, C_EDGE);
            box(b, (float)i * 0.222f, (float)i * 0.234f, -fh + 0.004f, fh, 0.0f, 0.026f);
            box(b, (float)i * 0.412f, (float)i * 0.435f, -fh + 0.004f, fh, 0.0f, 0.026f);
            sticker(b, cx, -fh + 0.022f, 0.0125f, 0.110f, 0.026f, 0);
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
    /* Ceiling (the floor and walls: fm_model_room_floor, _walls): a dropped
     * ceiling of 0.61 m tiles in a grid of thin metal T-bars hanging 8 mm
     * below them. A few tiles are a shade darker, as old tiles are. */
    colour(b, 0.070f, 0.070f, 0.080f);
    quad_n(b, P(x0, h, z0), P(x1, h, z0), P(x1, h, z1), P(x0, h, z1), (float[3]){ 0, -1, 0 });
    {
        const float t = 0.61f, bw = 0.012f;
        int k = 0;
        for (float x = -t * 4.0f; x < x1; x += t)
            for (float z = z0; z < z1; z += t, k++) {
                float shade = ((k * 7) % 11 == 3) ? 0.062f : 0.082f;
                float ax = x < x0 ? x0 : x, bx = x + t > x1 ? x1 : x + t, bz = z + t > z1 ? z1 : z + t;
                if (bx <= ax) continue;
                colour(b, shade, shade, shade * 1.08f);
                quad_n(b, P(ax, h - 0.001f, z), P(bx, h - 0.001f, z), P(bx, h - 0.001f, bz), P(ax, h - 0.001f, bz), (float[3]){ 0, -1, 0 });
            }
        colour(b, 0.150f, 0.150f, 0.160f);   /* T-bars */
        for (float x = -t * 4.0f; x <= x1; x += t)
            if (x > x0) box(b, x - bw, x + bw, h - 0.009f, h - 0.001f, z0, z1);
        for (float z = z0 + t; z < z1; z += t) box(b, x0, x1, h - 0.009f, h - 0.001f, z - bw, z + bw);
    }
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

/* ======================================================================
 * The den: a cosy games room at home (the default room; FM573_VR_ROOM=arcade
 * brings back the arcade). Everything is original and generic: no real
 * console, TV or poster is copied.
 * ==================================================================== */
#define C_WOOD    0.330f, 0.200f, 0.110f   /* walnut furniture */
#define C_WOOD_DK 0.220f, 0.130f, 0.070f
#define C_TVBODY  0.080f, 0.075f, 0.075f   /* the CRT's plastic */

static unsigned den_rand_state = 12345u;
static float den_rand(void) {   /* repeatable: the same room every start */
    den_rand_state = den_rand_state * 1664525u + 1013904223u;
    return (float)((den_rand_state >> 8) & 0xFFFFu) / 65535.0f;
}

/* A transform for something standing against a wall: local +z out of the
 * wall, local +y up, local x along it. wall 0 back (faces +z), 1 right
 * (faces -x), 2 left (faces +x). */
static void wall_frame(fm_vbuf *b, int wall, float along, float out) {
    float m[16] = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1 };
    if (wall == 0) { m[12] = along; m[14] = -ROOM_BACK + out; }
    else if (wall == 1) { m[0] = 0; m[2] = 1; m[8] = -1; m[10] = 0; m[12] = ROOM_HALF_W - out; m[14] = along; }
    else { m[0] = 0; m[2] = -1; m[8] = 1; m[10] = 0; m[12] = -ROOM_HALF_W + out; m[14] = along; }
    memcpy(b->m, m, sizeof m);
}

void fm_model_room_den(fm_vbuf *b) {
    float x0 = -ROOM_HALF_W, x1 = ROOM_HALF_W, z0 = -ROOM_BACK, z1 = ROOM_FRONT, h = ROOM_H;
    set_identity(b);
    colour(b, 0.150f, 0.140f, 0.125f);   /* a warm white ceiling, lit only by the lamps */
    quad_n(b, P(x0, h, z0), P(x1, h, z0), P(x1, h, z1), P(x0, h, z1), (float[3]){ 0, -1, 0 });
    colour(b, C_WOOD_DK);                /* skirting and a cornice */
    box(b, x0, x1, 0, 0.11f, z0, z0 + 0.016f);
    box(b, x0, x1, 0, 0.11f, z1 - 0.016f, z1);
    box(b, x0, x0 + 0.016f, 0, 0.11f, z0, z1);
    box(b, x1 - 0.016f, x1, 0, 0.11f, z0, z1);
    box(b, x0, x1, h - 0.05f, h, z0, z0 + 0.03f);
    box(b, x0, x1, h - 0.05f, h, z1 - 0.03f, z1);
    box(b, x0, x0 + 0.03f, h - 0.05f, h, z0, z1);
    box(b, x1 - 0.03f, x1, h - 0.05f, h, z0, z1);
}

/* Posters: original retro designs from plain shapes, in a black frame, in
 * a wall frame (+z out of the wall). kind 0: a sunset over a grid; 1:
 * circles and a triangle; 2: a pixel heart. */
static void poster(fm_vbuf *b, float cx, float cy, float w, float h, int kind) {
    float n[3] = { 0, 0, 1 }, x0 = cx - w * 0.5f, y0 = cy - h * 0.5f, z = 0.012f;
    colour(b, 0.03f, 0.03f, 0.03f);
    box(b, x0 - 0.025f, x0 + w + 0.025f, y0 - 0.025f, y0 + h + 0.025f, 0.0f, 0.010f);
    if (kind == 0) {
        const float band[6][3] = { { 0.10f, 0.04f, 0.20f }, { 0.25f, 0.06f, 0.35f }, { 0.55f, 0.10f, 0.45f },
                                   { 0.85f, 0.25f, 0.40f }, { 0.97f, 0.50f, 0.25f }, { 0.98f, 0.75f, 0.30f } };
        for (int i = 0; i < 6; i++) {   /* sky, dark at the top */
            float ya = y0 + h * (0.40f + 0.10f * (float)(5 - i)), yb = ya + h * 0.10f;
            colour(b, band[i][0], band[i][1], band[i][2]);
            quad_n(b, P(x0, ya, z), P(x0 + w, ya, z), P(x0 + w, yb, z), P(x0, yb, z), n);
        }
        colour(b, 0.98f, 0.80f, 0.25f);   /* the sun, cut by bands */
        ring_z(b, cx, y0 + h * 0.52f, z + 0.0005f, 0, w * 0.28f, 40);
        colour(b, 0.85f, 0.25f, 0.40f);
        for (int i = 0; i < 4; i++) {
            float ya = y0 + h * (0.42f + 0.035f * (float)i);
            quad_n(b, P(cx - w * 0.3f, ya, z + 0.001f), P(cx + w * 0.3f, ya, z + 0.001f),
                   P(cx + w * 0.3f, ya + h * 0.012f, z + 0.001f), P(cx - w * 0.3f, ya + h * 0.012f, z + 0.001f), n);
        }
        colour(b, 0.05f, 0.02f, 0.10f);   /* ground */
        quad_n(b, P(x0, y0, z + 0.0015f), P(x0 + w, y0, z + 0.0015f), P(x0 + w, y0 + h * 0.40f, z + 0.0015f), P(x0, y0 + h * 0.40f, z + 0.0015f), n);
        colour(b, 0.20f, 0.85f, 0.95f);   /* grid */
        for (int i = 0; i <= 6; i++) {
            float ya = y0 + h * 0.40f * powf((float)i / 6.0f, 1.8f);
            quad_n(b, P(x0, ya, z + 0.002f), P(x0 + w, ya, z + 0.002f), P(x0 + w, ya + 0.003f, z + 0.002f), P(x0, ya + 0.003f, z + 0.002f), n);
        }
        for (int i = -5; i <= 5; i++) {   /* lines fanning out from the horizon, cut at the poster's edges */
            float xb = cx + (float)i * w * 0.18f, xt = cx + (float)i * w * 0.04f, t = 0.0018f;
            float yb = y0, yt = y0 + h * 0.40f, lim = w * 0.5f - t;
            if (fabsf(xb - cx) > lim) {
                float f = (fabsf(xt - cx) >= lim) ? 1.0f : (lim - fabsf(xt - cx)) / (fabsf(xb - cx) - fabsf(xt - cx));
                xb = xt + (xb - xt) * f; yb = yt + (yb - yt) * f;
                if (f >= 1.0f && fabsf(xt - cx) >= lim) continue;
            }
            quad_n(b, P(xb - t, yb, z + 0.002f), P(xb + t, yb, z + 0.002f), P(xt + t, yt, z + 0.002f), P(xt - t, yt, z + 0.002f), n);
        }
    } else if (kind == 1) {
        colour(b, 0.10f, 0.12f, 0.22f);
        quad_n(b, P(x0, y0, z), P(x0 + w, y0, z), P(x0 + w, y0 + h, z), P(x0, y0 + h, z), n);
        colour(b, 0.95f, 0.55f, 0.20f); ring_z(b, cx - w * 0.15f, cy + h * 0.15f, z + 0.0005f, 0, w * 0.26f, 40);
        colour(b, 0.20f, 0.70f, 0.70f); ring_z(b, cx + w * 0.18f, cy - h * 0.05f, z + 0.0010f, w * 0.14f, w * 0.22f, 40);
        colour(b, 0.95f, 0.85f, 0.70f);
        tri(b, P(cx - w * 0.35f, y0 + h * 0.10f, z + 0.0015f), P(cx + w * 0.05f, y0 + h * 0.10f, z + 0.0015f), P(cx - w * 0.15f, y0 + h * 0.38f, z + 0.0015f));
        colour(b, 0.85f, 0.25f, 0.35f);
        for (int i = 0; i < 5; i++) {
            float px = x0 + w * 0.62f + (float)i * w * 0.055f, py = y0 + h * 0.80f;
            ring_z(b, px, py, z + 0.0015f, 0, w * 0.018f, 12);
        }
    } else {
        static const char *heart[8] = { ".XX.XX..", "XXXXXXX.", "XXXXXXX.", "XXXXXXX.", ".XXXXX..", "..XXX...", "...X....", "........" };
        colour(b, 0.12f, 0.10f, 0.14f);
        quad_n(b, P(x0, y0, z), P(x0 + w, y0, z), P(x0 + w, y0 + h, z), P(x0, y0 + h, z), n);
        float px = w * 0.10f, ox = cx - px * 3.5f, oy = cy + px * 3.0f;
        for (int r = 0; r < 8; r++)
            for (int c = 0; c < 8; c++)
                if (heart[r][c] == 'X') {
                    int hi = (r == 1 && c == 1) || (r == 1 && c == 2) || (r == 2 && c == 1);
                    if (hi) colour(b, 1.0f, 0.70f, 0.70f); else colour(b, 0.88f, 0.12f, 0.20f);
                    float xa = ox + (float)c * px, ya = oy - (float)r * px;
                    quad_n(b, P(xa, ya, z + 0.001f), P(xa + px * 0.94f, ya, z + 0.001f), P(xa + px * 0.94f, ya + px * 0.94f, z + 0.001f), P(xa, ya + px * 0.94f, z + 0.001f), n);
                }
    }
}

/* A box of game boxes on a shelf: spines facing out (+z in the wall frame). */
static void shelf_games(fm_vbuf *b, float xa, float xb, float y, float depth, float hmax) {
    float x = xa;
    while (x < xb - 0.03f) {
        if (den_rand() < 0.10f) { x += 0.05f + 0.06f * den_rand(); continue; }   /* a gap */
        float t = 0.013f + 0.012f * den_rand(), hgt = hmax * (0.72f + 0.25f * den_rand());
        if (x + t > xb) break;
        float k = den_rand();
        const float pal[7][3] = { { 0.75f, 0.10f, 0.10f }, { 0.10f, 0.25f, 0.65f }, { 0.90f, 0.75f, 0.15f },
                                  { 0.15f, 0.50f, 0.25f }, { 0.85f, 0.85f, 0.85f }, { 0.08f, 0.08f, 0.10f }, { 0.55f, 0.20f, 0.60f } };
        const float *c = pal[(int)(k * 6.99f)];
        float v = 0.7f + 0.3f * den_rand();
        colour(b, c[0] * v, c[1] * v, c[2] * v);
        box(b, x, x + t, y, y + hgt, depth * 0.15f, depth * 0.85f);
        colour(b, 0.9f, 0.9f, 0.85f);   /* a label band on the spine */
        box(b, x + 0.001f, x + t - 0.001f, y + hgt * 0.70f, y + hgt * 0.78f, depth * 0.85f, depth * 0.851f);
        x += t + 0.002f;
    }
}

/* Recessed pot lights: x, z in the ceiling. */
const float k_den_pots[DEN_POTS][2] = {
    { -1.35f, -0.95f }, { 1.35f, -0.95f }, { -1.35f, 0.85f }, { 1.35f, 0.85f },
    { -1.35f, 2.30f }, { 1.35f, 2.30f }, { 0.0f, 1.00f },
};

void fm_model_den(fm_vbuf *b) {
    den_rand_state = 12345u;
    set_identity(b);
    /* --- Retro corner, right wall: a low wooden TV stand. */
    {
        const float sx0 = 2.02f, sx1 = 2.48f, sz0 = 0.80f, sz1 = 1.90f;
        colour(b, C_WOOD);
        box(b, sx0, sx1, 0.47f, 0.50f, sz0, sz1);                 /* top */
        box(b, sx0, sx1, 0.06f, 0.09f, sz0, sz1);                 /* bottom */
        box(b, sx0, sx1, 0.06f, 0.50f, sz0, sz0 + 0.025f);        /* ends */
        box(b, sx0, sx1, 0.06f, 0.50f, sz1 - 0.025f, sz1);
        box(b, sx0, sx0 + 0.02f, 0.27f, 0.29f, sz0, sz1);         /* shelf lip */
        box(b, sx0 + 0.02f, sx1, 0.27f, 0.29f, sz0, sz1);         /* middle shelf */
        box(b, sx1 - 0.015f, sx1, 0.06f, 0.50f, sz0, sz1);        /* back */
        box(b, (sx0 + sx1) * 0.5f - 0.01f, (sx0 + sx1) * 0.5f + 0.01f, 0.09f, 0.27f, (sz0 + sz1) * 0.5f - 0.0125f, (sz0 + sz1) * 0.5f + 0.0125f);
        colour(b, C_WOOD_DK);
        for (int i = 0; i < 4; i++) {
            float fx = i & 1 ? sx1 - 0.05f : sx0 + 0.05f, fz = i & 2 ? sz1 - 0.05f : sz0 + 0.05f;
            cyl(b, P(fx, 0, fz), P(fx, 0.06f, fz), 0.018f, 0.022f, 12, 0, 1);
        }
        /* A home console on the lower shelf (a plain grey box with a slot),
         * game boxes on the upper one. */
        colour(b, 0.60f, 0.60f, 0.58f);
        box(b, 2.08f, 2.40f, 0.09f, 0.165f, 0.95f, 1.30f);
        colour(b, 0.40f, 0.40f, 0.40f);
        box(b, 2.12f, 2.30f, 0.165f, 0.172f, 1.02f, 1.23f);     /* lid */
        colour(b, 0.20f, 0.20f, 0.22f);
        box(b, 2.079f, 2.081f, 0.11f, 0.125f, 1.02f, 1.12f);    /* controller ports */
        box(b, 2.079f, 2.081f, 0.11f, 0.125f, 1.15f, 1.25f);
        {
            float m0[16]; memcpy(m0, b->m, sizeof m0);
            float m[16] = { 0, 0, 1, 0,  0, 1, 0, 0,  -1, 0, 0, 0,  2.465f, 0.29f, 1.84f, 1 };   /* local x -> +z, z -> -x (spines face the room) */
            memcpy(b->m, m, sizeof m);
            shelf_games(b, -0.42f, 0.0f, 0.0f, 0.40f, 0.17f);
            memcpy(b->m, m0, sizeof m0);
        }
    }
    /* --- The CRT TV on the stand, screen facing -x: a deep body with a
     * bezel, two knobs, a speaker slot and a rabbit-ear aerial. */
    {
        const float fx = DEN_TV_FRONT_X, zc = DEN_TV_Z, yc = DEN_TV_Y;
        const float bw = 0.33f, bt = 0.50f + 0.005f, btop = yc + DEN_TV_SH * 0.5f + 0.055f;
        colour(b, C_TVBODY);
        box(b, fx, fx + 0.10f, bt, btop, zc - bw, zc + bw);                         /* front shell */
        box(b, fx + 0.10f, fx + 0.38f, bt + 0.02f, btop - 0.04f, zc - bw + 0.06f, zc + bw - 0.06f);   /* tube housing */
        box(b, fx + 0.38f, fx + 0.42f, bt + 0.06f, btop - 0.10f, zc - 0.14f, zc + 0.14f);
        colour(b, 0.03f, 0.03f, 0.03f);   /* a dark surround round the picture */
        box(b, fx - 0.004f, fx, yc - DEN_TV_SH * 0.5f - 0.02f, yc + DEN_TV_SH * 0.5f + 0.02f, zc - DEN_TV_SW * 0.5f - 0.02f, zc + DEN_TV_SW * 0.5f + 0.02f);
        colour(b, 0.30f, 0.30f, 0.30f);   /* knobs */
        for (int i = 0; i < 2; i++)
            cyl(b, P(fx, bt + 0.035f, zc + 0.20f + 0.06f * (float)i), P(fx - 0.018f, bt + 0.035f, zc + 0.20f + 0.06f * (float)i), 0.014f, 0.012f, 14, 0, 1);
        colour(b, 0.05f, 0.05f, 0.05f);   /* speaker slots */
        for (int i = 0; i < 5; i++) box(b, fx - 0.001f, fx, bt + 0.018f + 0.008f * (float)i, bt + 0.021f + 0.008f * (float)i, zc - 0.26f, zc - 0.10f);
        colour(b, 0.10f, 0.10f, 0.10f);   /* aerial */
        ellipsoid(b, fx + 0.22f, btop - 0.035f + 0.02f, zc, 0.04f, 0.02f, 0.04f, 12, 6);
        colour(b, 0.60f, 0.60f, 0.62f);
        for (int i = -1; i <= 1; i += 2)
            cyl(b, P(fx + 0.22f, btop, zc), P(fx + 0.30f, btop + 0.38f, zc + (float)i * 0.22f), 0.004f, 0.003f, 8, 0, 1);
    }
    /* --- The rug's border (the rug itself: fm_model_den_rug), a beanbag
     * facing the TV, and a controller with its cord to the console. */
    {
        colour(b, 0.52f, 0.12f, 0.12f);                               /* beanbag: corduroy red */
        ellipsoid(b, 1.32f, 0.17f, 1.38f, 0.44f, 0.21f, 0.42f, 28, 14);
        ellipsoid(b, 1.08f, 0.34f, 1.38f, 0.22f, 0.30f, 0.40f, 24, 12);
        colour(b, 0.45f, 0.10f, 0.10f);
        ellipsoid(b, 1.36f, 0.30f, 1.38f, 0.26f, 0.08f, 0.28f, 20, 8);   /* the seat's dip, a soft cushion */
        /* Controller on the rug: a grey body, a cross pad, two buttons. */
        colour(b, 0.55f, 0.55f, 0.56f);
        box(b, 1.78f, 1.85f, 0.004f, 0.026f, 0.92f, 1.07f);
        colour(b, 0.08f, 0.08f, 0.08f);
        box(b, 1.80f, 1.83f, 0.026f, 0.030f, 1.03f, 1.036f);
        box(b, 1.812f, 1.818f, 0.026f, 0.030f, 1.018f, 1.048f);
        colour(b, 0.75f, 0.08f, 0.10f);
        cyl(b, P(1.810f, 0.026f, 0.950f), P(1.810f, 0.031f, 0.950f), 0.007f, 0.007f, 10, 0, 1);
        cyl(b, P(1.826f, 0.026f, 0.968f), P(1.826f, 0.031f, 0.968f), 0.007f, 0.007f, 10, 0, 1);
        colour(b, 0.10f, 0.10f, 0.10f);
        const float cord[6][3] = { { 1.815f, 0.012f, 1.070f }, { 1.86f, 0.006f, 1.16f }, { 1.95f, 0.006f, 1.13f },
                                   { 2.03f, 0.006f, 1.10f }, { 2.06f, 0.06f, 1.08f }, { 2.08f, 0.118f, 1.07f } };
        tube(b, cord, 6, 0.0035f, 6);
    }
    /* --- Bookshelf on the left wall, full of game boxes. */
    {
        wall_frame(b, 2, 0.90f, 0.0f);   /* local x along the wall (toward -z), +z out of the wall */
        const float w = 1.00f, d = 0.30f, hgt = 1.80f, t = 0.022f;
        colour(b, C_WOOD);
        box(b, -w * 0.5f, -w * 0.5f + t, 0, hgt, 0, d);
        box(b, w * 0.5f - t, w * 0.5f, 0, hgt, 0, d);
        box(b, -w * 0.5f, w * 0.5f, hgt - t, hgt, 0, d);
        colour(b, C_WOOD_DK);
        box(b, -w * 0.5f, w * 0.5f, 0, hgt, 0, 0.012f);
        colour(b, C_WOOD);
        const float shelves[5] = { 0.06f, 0.42f, 0.78f, 1.14f, 1.50f };
        for (int i = 0; i < 5; i++) {
            box(b, -w * 0.5f + t, w * 0.5f - t, shelves[i] - t, shelves[i], 0, d);
            shelf_games(b, -w * 0.5f + t + 0.01f, (i == 3 ? 0.10f : w * 0.5f - t - 0.01f), shelves[i], d, i == 4 ? 0.26f : 0.32f);
        }
        /* a small handheld-shaped box and a trophy on the fourth shelf */
        colour(b, 0.75f, 0.62f, 0.20f);
        cyl(b, P(0.25f, 1.14f, d * 0.5f), P(0.25f, 1.17f, d * 0.5f), 0.04f, 0.04f, 16, 0, 1);
        cyl(b, P(0.25f, 1.17f, d * 0.5f), P(0.25f, 1.25f, d * 0.5f), 0.010f, 0.010f, 10, 0, 0);
        ellipsoid(b, 0.25f, 1.29f, d * 0.5f, 0.045f, 0.05f, 0.045f, 14, 8);
        set_identity(b);
    }
    /* --- Floor lamp, back left corner: base, pole, a fabric shade. */
    {
        const float x = DEN_LAMP_X, z = DEN_LAMP_Z;
        colour(b, 0.12f, 0.11f, 0.10f);
        cyl(b, P(x, 0, z), P(x, 0.03f, z), 0.16f, 0.15f, 24, 0, 1);
        colour(b, 0.55f, 0.42f, 0.22f);
        cyl(b, P(x, 0.03f, z), P(x, 1.45f, z), 0.012f, 0.012f, 10, 0, 0);
    }
    /* --- Plant, back right corner: a terracotta pot and long leaves. */
    {
        const float x = 2.10f, z = -1.45f;
        colour(b, 0.60f, 0.30f, 0.18f);
        cyl(b, P(x, 0, z), P(x, 0.36f, z), 0.13f, 0.17f, 20, 0, 0);
        colour(b, 0.10f, 0.07f, 0.05f);
        cyl(b, P(x, 0.33f, z), P(x, 0.335f, z), 0.16f, 0.16f, 20, 0, 1);
        for (int i = 0; i < 11; i++) {
            float a = 6.2831853f * (float)i / 11.0f + 0.4f * den_rand(), lean = 0.18f + 0.18f * den_rand();
            float len = 0.45f + 0.35f * den_rand(), g = 0.75f + 0.25f * den_rand();
            float bx = x + cosf(a) * 0.03f, bz = z + sinf(a) * 0.03f;
            float tx = x + cosf(a) * len * sinf(lean * 2.2f), tz = z + sinf(a) * len * sinf(lean * 2.2f), ty = 0.34f + len * cosf(lean * 2.2f);
            const float stem[3][3] = { { bx, 0.34f, bz }, { (bx + tx) * 0.5f, (0.34f + ty) * 0.5f + 0.06f, (bz + tz) * 0.5f }, { tx, ty, tz } };
            colour(b, 0.10f * g, 0.38f * g, 0.14f * g);
            tube(b, stem, 3, 0.012f, 5);
            ellipsoid(b, tx, ty, tz, 0.05f, 0.11f, 0.05f, 10, 6);
        }
    }
    /* --- Recessed pot lights: a white trim ring in the ceiling round each
     * (the glowing lens: fm_model_den_glow). */
    {
        float down[16] = { 1, 0, 0, 0,  0, 0, 1, 0,  0, -1, 0, 0,  0, ROOM_H, 0, 1 };   /* local (x, y, z) -> (x, h - z, y) */
        memcpy(b->m, down, sizeof down);
        for (int i = 0; i < DEN_POTS; i++) {
            colour(b, 0.70f, 0.68f, 0.64f);
            ring_z(b, k_den_pots[i][0], k_den_pots[i][1], 0.003f, DEN_POT_R, DEN_POT_R + 0.022f, 28);
            colour(b, 0.20f, 0.19f, 0.18f);   /* the can, seen past the lens's edge */
            ring_z(b, k_den_pots[i][0], k_den_pots[i][1], 0.0025f, DEN_POT_R - 0.004f, DEN_POT_R, 28);
        }
        set_identity(b);
    }
}

/* Posters: two on the back wall either side of the cabinet, one over the
 * TV. A mesh of their own: fm_vr.c draws them glowing under the blacklight. */
void fm_model_den_posters(fm_vbuf *b) {
    wall_frame(b, 0, -1.45f, 0.0f); poster(b, 0, 1.55f, 0.55f, 0.78f, 0);
    wall_frame(b, 0, 1.30f, 0.0f);  poster(b, 0, 1.60f, 0.50f, 0.70f, 1);
    wall_frame(b, 1, DEN_TV_Z, 0.0f); poster(b, 0, 1.72f, 0.48f, 0.48f, 2);
    set_identity(b);
}

void fm_model_den_glow(fm_vbuf *b) {
    set_identity(b);
    /* Lamp shade: lit from inside, so drawn glowing, warmer at the bottom. */
    colour(b, 0.95f, 0.72f, 0.45f);
    cyl(b, P(DEN_LAMP_X, 1.40f, DEN_LAMP_Z), P(DEN_LAMP_X, 1.70f, DEN_LAMP_Z), 0.22f, 0.14f, 28, 0, 0);
    colour(b, 1.0f, 0.90f, 0.70f);
    {
        float up[16] = { 1, 0, 0, 0,  0, 0, -1, 0,  0, 1, 0, 0,  DEN_LAMP_X, 0, DEN_LAMP_Z, 1 };   /* local +z -> +y */
        memcpy(b->m, up, sizeof up);
        ring_z(b, 0, 0, 1.401f, 0, 0.21f, 28);   /* the bright opening underneath */
        set_identity(b);
    }
    /* The pot lights' lenses. */
    {
        float down[16] = { 1, 0, 0, 0,  0, 0, 1, 0,  0, -1, 0, 0,  0, ROOM_H, 0, 1 };
        memcpy(b->m, down, sizeof down);
        colour(b, 1.0f, 0.93f, 0.80f);
        for (int i = 0; i < DEN_POTS; i++) ring_z(b, k_den_pots[i][0], k_den_pots[i][1], 0.004f, 0, DEN_POT_R - 0.004f, 28);
        set_identity(b);
    }
    /* The console's power light (always on). */
    colour(b, 1.0f, 0.10f, 0.08f);
    box(b, 2.078f, 2.080f, 0.140f, 0.148f, 1.27f, 1.285f);
}

void fm_model_den_screen(fm_vbuf *b) {
    float x = DEN_TV_FRONT_X - 0.005f, z0 = DEN_TV_Z + DEN_TV_SW * 0.5f, z1 = DEN_TV_Z - DEN_TV_SW * 0.5f;
    float y0 = DEN_TV_Y - DEN_TV_SH * 0.5f, y1 = DEN_TV_Y + DEN_TV_SH * 0.5f;
    set_identity(b);
    colour(b, 1, 1, 1);
    /* seen from the room (-x side): left of the picture is +z */
    quad_uv(b, P(x, y0, z0), P(x, y0, z1), P(x, y1, z1), P(x, y1, z0), (float[3]){ -1, 0, 0 },
            (float[8]){ 0, 0, 1, 0, 1, 1, 0, 1 });
}
