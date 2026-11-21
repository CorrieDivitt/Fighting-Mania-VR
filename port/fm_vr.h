/* fm_vr.h - Fighting Mania cabinet in VR (port/fm_vr.c). */
#ifndef FM_VR_H
#define FM_VR_H

#include <stdint.h>
#include "sys573.h"

/* Called from the board's input poll (emulation/GL thread). On the first call
 * with FM573_VR=1 it enables OpenXR and registers the cabinet scene. */
void fm_vr_poll(sys573 *board, uint64_t frame);
/* Pads a VR controller is punching right now: bit n = pad n. */
uint32_t fm_vr_pads(void);
/* Cabinet buttons held on the Touch controllers (SYS573_BTN_* bits). */
uint32_t fm_vr_buttons(void);

/* Test hook (tools/vr_preview.c): draw one eye of the cabinet scene into the
 * bound framebuffer with no headset. */
struct PSXModOpenXRSceneEye;
int fm_vr_debug_draw(const struct PSXModOpenXRSceneEye *eye);

#endif
