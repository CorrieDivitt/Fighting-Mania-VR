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

/* ---- Punch Mania 2: Hokuto no Ken (GQA09 JAA), MAME's pnchmn2, 2026-11-24 ----
 * Cartridge: gqa09ja.u1 as MAME 0.260 and later have it. Sets from 0.259 and
 * earlier carry the same EEPROM with other configuration-register bytes
 * (offset 28: 00 00 ac 00 instead of ff ff 20 09); setup accepts that file
 * too and writes the current form. The .u6, BIOS and H8 files are the same
 * as Fighting Mania's. */
#define PM2_ID_CART_U1_SIZE       548u
#define PM2_ID_CART_U1_CRC        0x5923bba3u
#define PM2_ID_CART_U1_SHA256     "d50ce22b5e585a8c7a130589b5f469deed2acd841fe06c2a34646da50bd7a498"
#define PM2_ID_CART_U1_OLD_SHA256 "ff6c733d3a493bedd0355e2215a0f07f3fa044d8a60ddb5db8b449f156ccb949"
/* files on the install disc (a09jaa02.chd): MAIN.DAT = onboard flash,
 * CARD1.DAT = the 32 MB card in slot 1, CARD2.DAT = the two 32 MB cards on
 * the dual adapter in slot 2 */
#define PM2_ID_MAIN_SIZE      (16u << 20)
#define PM2_ID_MAIN_SHA256    "43eaadc180245295214b78e72363dd2b8883bb0201626fa3c7a6b5d18980ac14"
#define PM2_ID_CARD1_SIZE     (32u << 20)
#define PM2_ID_CARD1_SHA256   "80e8c28bb2d7372f90a5b34352ff56852555b2e8277f589b2b5f755247ddd531"
#define PM2_ID_CARD2_SIZE     (64u << 20)
#define PM2_ID_CARD2_SHA256   "2f2e473779fe0099eb664840b8acad9406b80176a0dfc0a9e9635111df35cf60"
#define PM2_ID_CHD_SHA1       "b085fbe76d5ef87578744b45b874b5f79147e586"
/* the game program, from the flash at 0x24 */
#define PM2_ID_EXE_SIZE       1249280u
#define PM2_ID_EXE_SHA256     "be9bb52397abf441b8abbe76183d50c4baf2a9d7ba2940b82da81acef52a362e"

#endif
