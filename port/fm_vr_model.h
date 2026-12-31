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

/* POP topper: a lit sign on top of the cabinet with the logo artwork (the
 * user's own picture, data573/vr_art_topper.fmt, never committed). Real
 * cabinets come in two versions: one with the dot-matrix marquee and
 * speakers in the head, one with this sign there instead, the full width of
 * the cabinet with a red trim each side (user's photo, work\cabinet art\
 * cabinetfront.png). Ours has both (user, 2026-11-21): the dot-matrix head as
 * before, and the sign at the cabinet's width standing on top of it. The
 * manual's "about 2,525 mm with the POP attached" is a different, much larger
 * POP and is not used. Depth and brackets are guesses. */
#define TOPPER_W       CAB_W
#define TOPPER_TRIM    0.030f   /* red trim at each side */
#define TOPPER_FRAME_T 0.022f   /* dark frame above the art */
#define TOPPER_FRAME_B 0.028f   /* and below it */
#define TOPPER_ART_ASPECT 2.786f /* width : height of the user's picture (833 x 299) */
#define TOPPER_ART_W   (TOPPER_W - 2.0f * TOPPER_TRIM)
#define TOPPER_ART_H   (TOPPER_ART_W / TOPPER_ART_ASPECT)
#define TOPPER_BOT     (CAB_H + 0.020f)   /* bottom of the box; brackets below */
#define TOPPER_TOP     (TOPPER_BOT + TOPPER_FRAME_B + TOPPER_ART_H + TOPPER_FRAME_T)
#define TOPPER_DEPTH   0.170f   /* front of the box's frame */
#define TOPPER_BOX_D   0.100f
#define TOPPER_ART_Y   (TOPPER_BOT + TOPPER_FRAME_B + 0.5f * TOPPER_ART_H)   /* centre of the art */
#define TOPPER_ART_DEPTH (TOPPER_DEPTH + 0.006f)   /* the art sits a little back in its frame */

/* Instruction card ("how to play"): on the yellow panel under the monitor,
 * behind the glass (user, 2026-11-21). Its real size is not known; this fills
 * the panel's height at the card's 1.6 : 1. Art: data573/vr_art_card.fmt. */
#define CARD_H         0.172f
#define CARD_W         (CARD_H * 1.6f)

/* Two sliders (not on the real machine): a small plate on the outside of
 * each side panel, facing the player, with an upright track. Right: room
 * lights. Left: pad lamp brightness. */
#define SLIDER_X       0.495f   /* track, from the centre line (right +, left -) */
#define SLIDER_Y0      1.000f   /* bottom of the knob's travel (off / dimmest) */
#define SLIDER_Y1      1.300f   /* top (brightest) */
#define SLIDER_DEPTH   0.339f   /* the plate's face */
#define SLIDER_PLATE_W 0.120f
#define SLIDER_X3      (SLIDER_X + SLIDER_PLATE_W)   /* the third slider (blacklight), beside the left one, x = -SLIDER_X3 */
#define SLIDER_X4      (SLIDER_X + 3.0f * SLIDER_PLATE_W)   /* the fourth (pads see-through), the right's fourth plate, x = +SLIDER_X4 */
/* Hand panel, beside the room light plate on the right: cycles through the
 * hand and glove options. x = HANDPANEL_X; a window for the turning model of
 * the current hand at the top, a row of dots, next (up) and previous (down)
 * buttons below. */
#define HANDPANEL_X     (SLIDER_X + SLIDER_PLATE_W)
#define HANDPANEL_WIN_Y 1.265f
#define HANDPANEL_DOT_Y 1.150f
#define HANDPANEL_NEXT_Y 1.075f
#define HANDPANEL_PREV_Y 0.965f
/* Autoplay panel (testing aid), a fourth plate on the far left, beside the
 * blacklight plate: one big button that turns autoplay on and off, and a
 * "play" triangle above it that lights green while it is on. */
#define AUTOPANEL_X     (-(SLIDER_X + 2.0f * SLIDER_PLATE_W))
#define AUTOPANEL_BTN_Y 1.060f
#define AUTOPANEL_ICON_Y 1.230f
/* Picture panel, a third plate on the far right, beside the hand panel:
 * three buttons (screen place, CRT look, screen glow), each with a label
 * above and three dots below. */
#define PICPANEL_X      (SLIDER_X + 2.0f * SLIDER_PLATE_W)
#define PICPANEL_ROW0_Y 1.320f
#define PICPANEL_ROW1_Y 1.200f
#define PICPANEL_ROW2_Y 1.080f
#define PICPANEL_ROW3_Y 0.960f   /* CABINET */
/* Pop-out plate, a fourth plate on the far left, beyond the autoplay
 * plate: two buttons (GOOD, COMBO) with a label above and three dots below. */
#define POPPANEL_X      (-(SLIDER_X + 3.0f * SLIDER_PLATE_W))
#define POPPANEL_ROW0_Y 1.300f
#define POPPANEL_ROW1_Y 1.150f
#define POPPANEL_ROW2_Y 1.000f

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
/* The POP topper's box, frame and brackets, without the art (fm_vr.c draws
 * that). Drawn only when the topper art is there. */
#define PLATES 9   /* option plates: 0-3 right side from the cabinet out, 4-7 left, 8 the fifth on the right (room height) */
/* A plate's side (+1 right, -1 left) and its place counted out from the cabinet (0 nearest). */
static inline float plate_side(int k) { return (k < 4 || k == 8) ? 1.0f : -1.0f; }
static inline int plate_slot(int k) { return k == 8 ? 4 : (k & 3); }
#define SLIDER_X5      (SLIDER_X + 4.0f * SLIDER_PLATE_W)   /* the fifth (room height), plate 8 */
void fm_model_plate(fm_vbuf *b, int k);
void fm_model_topper(fm_vbuf *b);
/* Where the yellow panel under the monitor is: centre height, and the depth
 * of its face (the card goes just in front of it). */
float fm_model_card_y(void);
float fm_model_card_depth(void);
/* Floor, walls and ceiling, in the cabinet frame. */
void fm_model_room(fm_vbuf *b);
void fm_model_room_floor(fm_vbuf *b);   /* carpet, uv = x, z metres */
void fm_model_room_walls(fm_vbuf *b);   /* uv = metres round the room, height */
void fm_model_room_plain(fm_vbuf *b);   /* the plain room: bare floor, walls and ceiling in flat colours */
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

/* The den (FM573_VR_ROOM, the default room): a cosy games room at home. A
 * retro corner on the right (a CRT TV on a low wooden stand with a console,
 * a beanbag), a bookshelf of game boxes on the left wall, a floor lamp and a
 * plant in the back corners, recessed pot lights, framed posters, and the
 * arcade carpet wall to wall. All original shapes, no real products or artwork.
 * Cabinet frame, metres. */
#define DEN_TV_FRONT_X 2.060f   /* the CRT's screen faces -x from here */
#define DEN_TV_Z       1.350f   /* centre of the screen along the wall */
#define DEN_TV_Y       0.770f
#define DEN_TV_SW      0.500f   /* visible picture */
#define DEN_TV_SH      0.375f
#define DEN_LAMP_X    -2.050f   /* floor lamp in the back left corner */
#define DEN_LAMP_Z    -1.450f
#define DEN_LAMP_Y     1.540f   /* the bulb, inside the shade */
#define DEN_POTS       7        /* recessed pot lights in the ceiling */
#define DEN_POT_R      0.060f   /* their lens */
extern const float k_den_pots[DEN_POTS][2];   /* x, z */

void fm_model_room_den(fm_vbuf *b);          /* flat ceiling, wooden skirting */
void fm_model_den(fm_vbuf *b);               /* furniture (lit, vertex colours) */
void fm_model_den_posters(fm_vbuf *b);       /* the posters (they glow under the blacklight) */
void fm_model_den_glow(fm_vbuf *b);          /* things that glow: pot light lenses, the lamp's shade, an LED (unlit) */
void fm_model_den_screen(fm_vbuf *b);        /* the CRT's picture, uv 0..1 */

/* Room size, cabinet frame. */
#define ROOM_HALF_W  2.50f
#define ROOM_BACK    1.90f     /* wall behind the cabinet: depth */
#define ROOM_FRONT   3.00f     /* wall behind the player: +z */
#define ROOM_H       2.60f

#endif
