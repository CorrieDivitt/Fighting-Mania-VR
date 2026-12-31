/* fm_vr.h - Fighting Mania cabinet in VR (port/fm_vr.c). */
#ifndef FM_VR_H
#define FM_VR_H

#include <stdint.h>
#include "sys573.h"

/* Called from the board's input poll (emulation/GL thread). On the first call
 * with FM573_VR=1 it enables OpenXR and registers the cabinet scene. */
void fm_vr_poll(sys573 *board, uint64_t frame);
/* Pads a VR glove counts as punching outright: bit n = pad n. Only with the
 * old rule (FM573_VR_PAD_SNAP=1); otherwise 0, and fm_vr_pad_pushes is used. */
uint32_t fm_vr_pads(void);
/* Gloves against pads, for sys573_set_pad_push: per pad, the furthest out
 * the pad can be (game units; 150 or more = nothing in the way) and how fast
 * the glove is moving it (units per second, negative = in). Call once per
 * input poll. Returns 0 when VR is off or its scene has stopped (all pads
 * free). */
int fm_vr_pad_pushes(float limit[SYS573_PAD_COUNT], float velocity[SYS573_PAD_COUNT]);
/* Cabinet buttons held on the Touch controllers (SYS573_BTN_* bits). */
uint32_t fm_vr_buttons(void);
/* fm_board.c: Start skips the warning screens (set >= 0 to change, < 0 to ask). */
int fm_board_skip_warnings(int set);
/* The marquee (POP topper) image: a PNG, JPEG or WebP path, or "" for none
 * (the photo art vr_art_topper.fmt, if there, is shown instead). Any thread. */
void fm_vr_marquee_image(const char *path);
/* fm_board.c: free play, on by default (set >= 0 to change, < 0 to ask). */
int fm_board_free_play(int set);
/* SPEED FIXES' idle skip (fm_board.c): set >= 0 records the menu's choice,
 * negative only asks. FM573_IDLE_SKIP=0/1 wins. */
int fm_board_idle_skip(int set);
int fm_board_fast_booting(void);   /* 1 while the start is fast forwarded */

/* Test hook (tools/vr_preview.c): draw one eye of the cabinet scene into the
 * bound framebuffer with no headset. */
struct PSXModOpenXRSceneEye;
int fm_vr_debug_draw(const struct PSXModOpenXRSceneEye *eye);

#endif
