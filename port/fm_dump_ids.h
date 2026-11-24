/* fm_dump_ids.h - the supported dump of Fighting Mania (English, EAA), pinned
 * by SHA-256 and checked against MAME's ksys573.cpp (fghtmn, sys573), 2026-11-22.
 * Used by the first-launch setup (fm_setup.cpp) and by the game's own check
 * of its board data (fm_board.c). Hashes only: no game data. */
#ifndef FM_DUMP_IDS_H
#define FM_DUMP_IDS_H

/* inputs inside MAME's zips: size, MAME CRC32, SHA-256 */
#define FM_ID_CART_U1_SIZE   548u
#define FM_ID_CART_U1_CRC    0x4bf384d9u
#define FM_ID_CART_U1_SHA256 "6a1273bbc2e71aab2efb9aafa23e0009ea78df397eecd39c49c1dcf8553de549"
#define FM_ID_CART_U6_SIZE   8u
#define FM_ID_CART_U6_CRC    0xce84419eu
#define FM_ID_CART_U6_SHA256 "2980fd1dcd6433ac65355886bd009221f60d43960b25863a1cd4232b9cca8f8b"
#define FM_ID_BIOS_SIZE      524288u
#define FM_ID_BIOS_CRC       0x6cf852afu
#define FM_ID_BIOS_SHA256    "cc8a6628a324ac57e4773b92614bf64eff9fef5109a4a038e3a63872955c3256"
#define FM_ID_H8_SIZE        64u
#define FM_ID_H8_CRC         0x508b057du
#define FM_ID_H8_SHA256      "efe5b8c89a3aff8f9defdb6b51da22b0a25796de26bfb57003b42234c0a5e3ce"
/* files on the install disc (918xxb02.chd; MAME's SHA-1 of the CHD below) */
#define FM_ID_MAIN_SIZE      (16u << 20)
#define FM_ID_MAIN_SHA256    "93eebd33bee69a3fda6a0ca41e9a9ff2d2268df9c64d3d3231d1fb01b01ca146"
#define FM_ID_SOUND_SIZE     (32u << 20)
#define FM_ID_SOUND_SHA256   "6c8e7278fd6cbd0b3e2bb0a3da3d0eb8f631c1000a59cb0248d280126db4f8d4"
#define FM_ID_CHD_SHA1       "8ced8952fff3e70ce0621a491f0973af5a6ccd82"
/* the game program, from the flash at 0x24 */
#define FM_ID_EXE_SIZE       1488896u
#define FM_ID_EXE_SHA256     "e1c9916e6da806108e7f75580c8fea9a88490bc04018137c0e3c997119b7210d"

#endif
