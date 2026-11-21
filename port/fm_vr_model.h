/* fm_vr_model.h - geometry for the VR scene (port/fm_vr_model.c): the
 * cabinet built from the operator's manual drawings, the room, and a
 * stand-in boxing glove. Pure C, no GL: fm_vr.c uploads and draws it. */
#ifndef FM_VR_MODEL_H
#define FM_VR_MODEL_H

#include <stddef.h>

/* ---------------------------------------------------------------- layout */
/* Cabinet frame: origin on the floor under the middle of the cabinet's
 * front-most point (the front of the padded roll), +x right, +y up, -z into
 * the cabinet. Metres. Taken from Konami's operator's manual (GQ918-JA): p.8
 * front and side elevations (870 x 1,240 x 1,905 mm), p.10 parts drawings.
 * "Depth" below means distance behind the front, so z = -depth. */
#define CAB_W          0.870f
#define CAB_H          1.905f
#define CAB_D          1.240f
#define CAB_SIDE_T     0.018f   /* side panel thickness */
#define CAB_FOOT_H     0.062f   /* the body stands this far off the floor */
#define LOWER_DEPTH    0.080f   /* front of the lower body */
#define ROLL_Y         0.763f   /* padded roll across the front: axis height */
#define ROLL_DEPTH     0.071f   /*   axis depth */
#define ROLL_R         0.075f
#define ROLL_HALF      0.283f   /*   half length */
#define ROLLZONE_Y0    0.683f   /* the body steps back behind the roll from here up */
#define ROLLZONE_DEPTH 0.146f
#define SHELF_H        0.843f   /* top of the control panel and floor of the recess */
#define PAD_PLANE_DEPTH 0.335f  /* vertical plane the pad hinges stand on */
#define COLUMN_DEPTH   0.345f   /* front of the recess side walls */
#define RECESS_HALF    0.325f   /* recess inner half width */
#define GLASS_BACK     0.250f   /* monitor glass, behind the pad plane */
#define MONITOR_BACK   0.280f   /* picture, behind the pad plane (estimate) */
#define RECESS_TOP_H   1.672f   /* underside of the marquee at the recess */
#define MARQUEE_BOT_DEPTH 0.222f /* marquee face: bottom edge ... */
#define MARQUEE_BOT_H  1.704f
#define MARQUEE_TOP_DEPTH 0.151f /* ... and top edge (it overhangs the player) */
#define TOP_FLAT_DEPTH 0.763f   /* the top is flat to here, then slopes down to the back */
#define BACK_TOP_H     1.672f
#define MONITOR_W      0.406f   /* 20-inch 4:3 picture */
#define MONITOR_H      0.305f
#define MONITOR_Y      1.340f   /* picture centre: between the top and middle pad rows (video of a real cabinet) */
#define BAR_X          0.364f   /* safety bars: distance from the centre line */
#define BAR_TOP_H      1.686f   /*   where a bar meets the marquee underside */
#define BAR_TOP_DEPTH  0.300f
#define BAR_SLOPE      0.242f   /*   depth gained per metre of height (13.6 degrees) */
#define BUTTON_Y       (SHELF_H + 0.005f)  /* panel surface the buttons stand on */
#define BUTTON_DEPTH   0.190f
#define BUTTON_DX      0.090f   /* Select buttons either side of Start */
#define BUTTON_H       0.016f   /* how far a button stands proud */

/* Two sliders (not on the real machine): a small plate on the outside of
 * each side panel, facing the player, with an upright track. Right: room
 * lights. Left: pad lamp brightness. */
#define SLIDER_X       0.495f   /* track, from the centre line (right +, left -) */
#define SLIDER_Y0      1.000f   /* bottom of the knob's travel (off / dimmest) */
#define SLIDER_Y1      1.300f   /* top (brightest) */
#define SLIDER_DEPTH   0.339f   /* the plate's face */
#define SLIDER_PLATE_W 0.120f

/* ------------------------------------------------------------------ mesh */
/* Vertex: position, normal, uv, colour. */
#define FM_VTX 11
typedef struct fm_vbuf {
    float *v;          /* count * FM_VTX floats */
    size_t count, cap; /* vertices */
    float m[16];       /* transform applied to what is added next (column-major) */
    float col[3];      /* colour given to what is added next */
} fm_vbuf;

void fm_vbuf_init(fm_vbuf *b);
void fm_vbuf_free(fm_vbuf *b);

/* The cabinet without its moving and lit parts (pads, buttons, picture,
 * dot-matrix window, glass), in the cabinet frame. */
void fm_model_cabinet(fm_vbuf *b);
/* Floor, walls and ceiling, in the cabinet frame. */
void fm_model_room(fm_vbuf *b);
void fm_model_room_floor(fm_vbuf *b);   /* carpet, uv = x, z metres */
void fm_model_room_walls(fm_vbuf *b);   /* uv = metres round the room, height */
/* A plain boxing glove for the left hand, used when data573/vr_glove.fmm is
 * missing. Glove frame: origin in the palm (the controller's grip point),
 * -z out through the knuckles, +y the thumb side, +x toward the palm side. */
void fm_model_glove(fm_vbuf *b);

/* Marquee face frame in the cabinet frame (column-major 4x4): origin at the
 * middle of the face, x right, y up the face, z out of it. */
void fm_model_marquee_frame(float out[16]);
#define MARQUEE_LED_W 0.380f   /* dot-matrix window on the marquee face */
#define MARQUEE_LED_H 0.110f
#define MARQUEE_LED_Z 0.024f   /* its height off the face */

/* Room size, cabinet frame. */
#define ROOM_HALF_W  2.50f
#define ROOM_BACK    1.90f     /* wall behind the cabinet: depth */
#define ROOM_FRONT   3.00f     /* wall behind the player: +z */
#define ROOM_H       2.60f

#endif
