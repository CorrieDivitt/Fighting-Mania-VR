/* fm_setup.cpp - first-launch setup for Fighting Mania VR (t704).
 *
 * The release ships no game data. The player points this tool at their own
 * MAME files for the English set:
 *   fghtmn.zip     security cartridge (gq918eaa.u1 / .u6)
 *   sys573.zip     the 700B01 BIOS and its H8 answer table
 *   918xxb02.chd   the install disc (anywhere under the folder, e.g. fghtmn\)
 * It checks every input by hash (MAME's CRC32 for the zip members, SHA-256
 * pinned here), and writes the board data the game loads:
 *   main_flash.bin   onboard flash  = MAIN_EA.DAT from the disc (16 MiB)
 *   card1.bin        PC card        = SOUND_EA.DAT from the disc (32 MiB)
 *   m48t58.bin       RTC/NVRAM, all zeros (the game sets itself up; tested
 *                    2026-11-22); an existing one is kept
 *   cart_eeprom.bin, cart_id.bin, h8_response.bin, 700b01.22g
 *   GQ918_EAA_main.exe  the game program, from the flash (PS-X EXE at 0x24)
 * This is the same result as MAME's install, byte for byte (t103), without
 * running MAME.
 *
 * Punch Mania 2 (--game pm2 anywhere on the command line): pnchmn2.zip
 * (gqa09ja.u1 / .u6), sys573.zip and a09jaa02.chd; the disc's MAIN.DAT,
 * CARD1.DAT and CARD2.DAT become main_flash.bin, card1.bin and card2.bin
 * (64 MiB: the two cards on the dual adapter in slot 2), and the program is
 * GQA09_JAA_main.exe. A pnchmn2.zip from MAME 0.259 or earlier is accepted:
 * its gqa09ja.u1 differs only in four configuration-register bytes, which are
 * written in the current form.
 *
 * Usage: fm-setup  (no arguments: a folder picker; output in $FM573_DATA, else user\\data)
 *        fm-setup <folder, or a file in it, with the MAME files> <output folder>
 *        fm-setup --verify <output folder>   (check an existing setup)
 * Exit code 0 = ready, 1 = a file is missing or wrong, 2 = usage.
 */
#include "iso_reader.h"
#include "psx_sha256.h"
#include "miniz.h"
#include "fm_dump_ids.h"
#include "tinyfiledialogs.h"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

/* ---- pinned identities (fm_dump_ids.h, checked against MAME's ksys573.cpp) ---- */
struct Want { const char *name; size_t size; uint32_t crc; const char *sha256; };
static const Want k_bios = { "700b01.22g", FM_ID_BIOS_SIZE, FM_ID_BIOS_CRC, FM_ID_BIOS_SHA256 };
static const Want k_h8 = { "h8b01.bin", FM_ID_H8_SIZE, FM_ID_H8_CRC, FM_ID_H8_SHA256 };

/* One supported game: its MAME set, its disc, and what is on the disc.
 * card2.size 0 = no second card. u1_old_sha256: an earlier MAME form of the
 * cartridge EEPROM file that differs only in the configuration registers. */
struct Game {
    const char *title, *zip, *zip_what, *chd, *chd_where, *chd_sha1;
    Want u1, u6, main, card1, card2, exe;
    const char *u1_old_sha256;
};
/* MAME: DISK_IMAGE_READONLY( "918xxb02", 0, BAD_DUMP SHA1(8ced8952...) ) */
static const Game k_fm = {
    "Fighting Mania VR", "fghtmn.zip", "MAME's Fighting Mania set", "918xxb02.chd", "fghtmn", FM_ID_CHD_SHA1,
    { "gq918eaa.u1", FM_ID_CART_U1_SIZE, FM_ID_CART_U1_CRC, FM_ID_CART_U1_SHA256 },
    { "gq918eaa.u6", FM_ID_CART_U6_SIZE, FM_ID_CART_U6_CRC, FM_ID_CART_U6_SHA256 },
    { "MAIN_EA.DAT", FM_ID_MAIN_SIZE, 0, FM_ID_MAIN_SHA256 },
    { "SOUND_EA.DAT", FM_ID_SOUND_SIZE, 0, FM_ID_SOUND_SHA256 },
    { "", 0, 0, "" },
    { "GQ918_EAA_main.exe", FM_ID_EXE_SIZE, 0, FM_ID_EXE_SHA256 },
    NULL,
};
/* MAME: DISK_IMAGE_READONLY( "a09jaa02", 0, BAD_DUMP SHA1(b085fbe7...) ) */
static const Game k_pm2 = {
    "Punch Mania 2 VR", "pnchmn2.zip", "MAME's Punch Mania 2 set", "a09jaa02.chd", "pnchmn2", PM2_ID_CHD_SHA1,
    { "gqa09ja.u1", PM2_ID_CART_U1_SIZE, PM2_ID_CART_U1_CRC, PM2_ID_CART_U1_SHA256 },
    { "gqa09ja.u6", FM_ID_CART_U6_SIZE, FM_ID_CART_U6_CRC, FM_ID_CART_U6_SHA256 },
    { "MAIN.DAT", PM2_ID_MAIN_SIZE, 0, PM2_ID_MAIN_SHA256 },
    { "CARD1.DAT", PM2_ID_CARD1_SIZE, 0, PM2_ID_CARD1_SHA256 },
    { "CARD2.DAT", PM2_ID_CARD2_SIZE, 0, PM2_ID_CARD2_SHA256 },
    { "GQA09_JAA_main.exe", PM2_ID_EXE_SIZE, 0, PM2_ID_EXE_SHA256 },
    PM2_ID_CART_U1_OLD_SHA256,
};
static const Game *g_game = &k_fm;

/* The files written, and their SHA-256 (m48t58.bin is not checked: the game writes it). */
struct OutFile { const char *name; const Want *want; };
static std::vector<OutFile> out_files() {
    std::vector<OutFile> v = {
        { "main_flash.bin", &g_game->main }, { "card1.bin", &g_game->card1 },
        { "cart_eeprom.bin", &g_game->u1 }, { "cart_id.bin", &g_game->u6 },
        { "h8_response.bin", &k_h8 }, { "700b01.22g", &k_bios },
        { g_game->exe.name, &g_game->exe },
    };
    if (g_game->card2.size) v.insert(v.begin() + 2, OutFile{ "card2.bin", &g_game->card2 });
    return v;
}

typedef std::vector<uint8_t> Bytes;

static std::string hexs(const uint8_t *p, size_t n) {
    static const char *d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) { s += d[p[i] >> 4]; s += d[p[i] & 15]; }
    return s;
}
static std::string sha256(const Bytes &b) {
    uint8_t h[32];
    psx_sha256_compute(b.data(), b.size(), h);
    return hexs(h, 32);
}
static std::string lower(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
static bool read_all(const fs::path &p, Bytes &out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}
static bool write_all(const fs::path &p, const Bytes &b) {
    fs::path tmp = p; tmp += ".part";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write((const char *)b.data(), (std::streamsize)b.size());
        if (!f) return false;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec);   /* replaces an existing file on Windows and POSIX */
    return !ec;
}

static int s_problems = 0;
static std::string s_report;   /* the problems, for the message box when started without arguments */
static void fail(const std::string &what) { printf("  PROBLEM: %s\n", what.c_str()); s_problems++; s_report += "- " + what + "\n"; }

static bool check(const Want &w, const Bytes &b, const char *from) {
    if (b.size() != w.size) {
        fail(std::string(w.name) + " in " + from + " is " + std::to_string(b.size()) +
             " bytes, expected " + std::to_string(w.size));
        return false;
    }
    if (w.crc && mz_crc32(MZ_CRC32_INIT, b.data(), b.size()) != w.crc) {
        fail(std::string(w.name) + " in " + from + ": CRC32 does not match MAME's");
        return false;
    }
    if (sha256(b) != w.sha256) {
        fail(std::string(w.name) + " in " + from + ": SHA-256 does not match the supported dump");
        return false;
    }
    printf("  ok  %-18s (%s)\n", w.name, from);
    return true;
}

/* ---- a small ZIP reader: central directory, stored or deflated entries ---- */
static uint32_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static bool zip_get(const Bytes &z, const std::string &want, Bytes &out) {
    if (z.size() < 22) return false;
    size_t eocd = std::string::npos;
    size_t lo = z.size() > 65557 ? z.size() - 65557 : 0;
    for (size_t i = z.size() - 22 + 1; i-- > lo;)
        if (rd32(&z[i]) == 0x06054b50u) { eocd = i; break; }
    if (eocd == std::string::npos) return false;
    uint32_t count = rd16(&z[eocd + 10]), cd = rd32(&z[eocd + 16]);
    for (uint32_t n = 0; n < count; n++) {
        if (cd + 46 > z.size() || rd32(&z[cd]) != 0x02014b50u) return false;
        uint32_t method = rd16(&z[cd + 10]), csize = rd32(&z[cd + 20]), usize = rd32(&z[cd + 24]);
        uint32_t nlen = rd16(&z[cd + 28]), xlen = rd16(&z[cd + 30]), clen = rd16(&z[cd + 32]);
        uint32_t loc = rd32(&z[cd + 42]);
        if (cd + 46 + nlen > z.size()) return false;
        std::string name((const char *)&z[cd + 46], nlen);
        cd += 46 + nlen + xlen + clen;
        if (lower(name) != lower(want)) continue;   /* top-level entry only, not fghtmna/... */
        if (loc + 30 > z.size() || rd32(&z[loc]) != 0x04034b50u) return false;
        size_t data = loc + 30 + rd16(&z[loc + 26]) + rd16(&z[loc + 28]);
        if (data + csize > z.size()) return false;
        out.assign(usize, 0);
        if (method == 0) {
            if (csize != usize) return false;
            memcpy(out.data(), &z[data], usize);
            return true;
        }
        if (method == 8) {
            size_t got = tinfl_decompress_mem_to_mem(out.data(), usize, &z[data], csize, 0);
            return got == usize;
        }
        return false;
    }
    return false;
}

/* ---- finding the player's files ---- */
static fs::path find_file(const fs::path &root, const char *name) {
    std::error_code ec;
    if (fs::is_regular_file(root / name, ec)) return root / name;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (it.depth() > 3) { it.disable_recursion_pending(); continue; }
        if (it->is_regular_file(ec) && lower(it->path().filename().string()) == lower(name))
            return it->path();
    }
    return fs::path();
}

static std::string chd_header_sha1(const fs::path &p) {
    uint8_t h[124] = {0};
    std::ifstream f(p, std::ios::binary);
    f.read((char *)h, sizeof h);
    if (memcmp(h, "MComprHD", 8)) return "";
    uint32_t ver = (h[12] << 24) | (h[13] << 16) | (h[14] << 8) | h[15];
    if (ver == 3 || ver == 4) return hexs(h + (ver == 3 ? 80 : 48), 20);
    if (ver == 5) return hexs(h + 84, 20);
    return "";
}

/* The PS-X EXE at flash 0x24: 0x800 header + text, with the 573 CRC at 0x20. */
static uint32_t crc573(const uint8_t *exe, uint32_t length) {
    uint32_t crc = 0xFFFFFFFFu, off = 0;
    while (off < length) {
        crc ^= exe[off];
        for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320u : 0);
        off = off ? off << 1 : 1;
    }
    return ~crc;
}

static int verify(const fs::path &out) {
    printf("Checking %s\n", out.string().c_str());
    for (const OutFile &o : out_files()) {
        Bytes b;
        if (!read_all(out / o.name, b)) { fail(std::string(o.name) + " is missing"); continue; }
        check(*o.want, b, o.name);
    }
    Bytes rtc;
    if (!read_all(out / "m48t58.bin", rtc) || rtc.size() != 8192) fail("m48t58.bin is missing or not 8192 bytes");
    return s_problems ? 1 : 0;
}

static int run_setup(fs::path src, fs::path out) {
    std::error_code ec0;
    if (fs::is_regular_file(src, ec0)) src = src.parent_path();   /* a file in the folder: search that folder */
    printf("Looking for your MAME files in %s\n", src.string().c_str());
    const Game &G = *g_game;
    fs::path zgame = find_file(src, G.zip), zbios = find_file(src, "sys573.zip"),
             chd = find_file(src, G.chd);
    if (zgame.empty()) fail(std::string(G.zip) + " not found (" + G.zip_what + ")");
    if (zbios.empty()) fail("sys573.zip not found (MAME's System 573 BIOS set)");
    if (chd.empty()) fail(std::string(G.chd) + " not found (the install disc, usually in a " + G.chd_where + " folder)");
    if (s_problems) { printf("\nNothing was written.\n"); return 1; }

    Bytes zg, zb, u1, u6, bios, h8;
    if (!read_all(zgame, zg)) fail("cannot read " + zgame.string());
    if (!read_all(zbios, zb)) fail("cannot read " + zbios.string());
    if (!zip_get(zg, G.u1.name, u1)) fail(std::string(G.u1.name) + " is not in " + G.zip + " (an older or different set?)");
    else {
        if (G.u1_old_sha256 && u1.size() == G.u1.size && sha256(u1) == G.u1_old_sha256) {
            /* the X76F041's configuration registers (ACR1, ACR2, CR, RR), as MAME has had them since 0.260 */
            static const uint8_t reg[4] = { 0xFF, 0xFF, 0x20, 0x09 };
            memcpy(&u1[28], reg, sizeof reg);
            printf("  note: %s is the older MAME form of this file; its 4 configuration bytes are written in the current form\n", G.u1.name);
        }
        check(G.u1, u1, G.zip);
    }
    if (!zip_get(zg, G.u6.name, u6)) fail(std::string(G.u6.name) + " is not in " + G.zip);
    else check(G.u6, u6, G.zip);
    if (!zip_get(zb, k_bios.name, bios)) fail("700b01.22g is not in sys573.zip");
    else check(k_bios, bios, "sys573.zip");
    if (!zip_get(zb, k_h8.name, h8)) fail("h8b01.bin is not in sys573.zip");
    else check(k_h8, h8, "sys573.zip");

    std::string hs = chd_header_sha1(chd);
    if (hs.empty()) fail(chd.filename().string() + " is not a CHD file");
    else if (hs != G.chd_sha1) printf("  note: the CHD's own SHA-1 (%s) differs from MAME's; checking its files instead\n", hs.c_str());
    Bytes main_ea, sound_ea, card2;
    {
        PS1::ISOReader disc;
        if (!disc.Open(chd.string())) fail("cannot open the disc image " + chd.string());
        else {
            for (int k = 0; k < (G.card2.size ? 3 : 2); k++) {
                const Want &w = k == 2 ? G.card2 : k ? G.card1 : G.main;
                Bytes &b = k == 2 ? card2 : k ? sound_ea : main_ea;
                b.assign(w.size, 0);
                size_t got = disc.ReadFile(w.name, b.data(), b.size());
                if (got != w.size) { fail(std::string(w.name) + " not found on the disc, or short"); b.clear(); }
                else check(w, b, chd.filename().string().c_str());
            }
        }
    }
    if (s_problems) { printf("\n%d problem(s); nothing was written.\n", s_problems); return 1; }

    /* the game program, from the flash, checked by the 573's own CRC */
    uint32_t t_size = rd32(&main_ea[0x24 + 0x1C]);
    if (memcmp(&main_ea[0x24], "PS-X EXE", 8) || 0x24 + 0x800 + (size_t)t_size > main_ea.size() ||
        crc573(&main_ea[0x24], t_size) != rd32(&main_ea[0x20])) {
        fail("the flash image has no valid game program");
        return 1;
    }
    Bytes exe(main_ea.begin() + 0x24, main_ea.begin() + 0x24 + 0x800 + t_size);
    if (!check(G.exe, exe, G.main.name)) return 1;

    std::error_code ec;
    fs::create_directories(out, ec);
    printf("Writing %s\n", out.string().c_str());
    struct { const char *n; const Bytes *b; } w[] = {
        { "main_flash.bin", &main_ea }, { "card1.bin", &sound_ea }, { "cart_eeprom.bin", &u1 },
        { "cart_id.bin", &u6 }, { "h8_response.bin", &h8 }, { "700b01.22g", &bios },
        { G.exe.name, &exe }, { "card2.bin", &card2 },
    };
    for (auto &f : w)
        if (!f.b->empty() && !write_all(out / f.n, *f.b)) fail(std::string("cannot write ") + (out / f.n).string());
    if (!fs::exists(out / "m48t58.bin", ec) && !write_all(out / "m48t58.bin", Bytes(8192, 0)))
        fail("cannot write m48t58.bin");
    if (s_problems) return 1;
    int r = verify(out);
    printf(r ? "\nSetup failed.\n" : "\nSetup complete. You can play.\n");
    return r;
}

/* Started with no arguments (double-click, or the launcher script): ask for
 * the folder with a picker, write into $FM573_DATA (else user\data beside the
 * program), and show the result in a box. One argument = the output folder. */
int main(int argc, char **argv) {
    /* --game pm2 | fm, anywhere: which game's files to look for (default fm) */
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--game")) {
            if (!strcmp(argv[i + 1], "pm2")) g_game = &k_pm2;
            else if (strcmp(argv[i + 1], "fm")) { printf("--game takes fm or pm2\n"); return 2; }
            for (int k = i; k + 2 < argc; k++) argv[k] = argv[k + 2];
            argc -= 2;
            break;
        }
    const Game &G = *g_game;
    const std::string title = std::string(G.title) + " setup";
    printf("%s\n", title.c_str());
    if (argc == 3 && !strcmp(argv[1], "--verify")) {
        int r = verify(fs::u8path(argv[2]));
        printf(r ? "\nSetup is not complete (%d problem(s)).\n" : "\nAll files present and correct.\n", s_problems);
        return r;
    }
    if (argc == 3) return run_setup(fs::u8path(argv[1]), fs::u8path(argv[2]));
    if (argc > 3 || (argc == 2 && argv[1][0] == '-')) {
        printf("Usage: fm-setup                     (pick the folder in a window)\n"
               "       fm-setup <output folder>     (the same, writing there)\n"
               "       fm-setup <folder or file with %s, sys573.zip and %s> <output folder>\n"
               "       fm-setup --verify <output folder>\n"
               "       add --game pm2 for Punch Mania 2 (pnchmn2.zip, a09jaa02.chd)\n", G.zip, G.chd);
        return 2;
    }
    fs::path out;
    if (argc == 2) out = fs::u8path(argv[1]);
    else if (const char *d = getenv("FM573_DATA"); d && *d) out = fs::u8path(d);
    else {
        std::error_code ec;
        out = fs::absolute(fs::u8path(argv[0]), ec).parent_path() / "user" / "data";
    }
    const std::string ask = std::string(G.title) + ": choose the folder with your MAME files (" + G.zip +
        ", sys573.zip, " + G.chd_where + "\\" + G.chd + ")";
    const char *picked = tinyfd_selectFolderDialog(ask.c_str(), NULL);
    if (!picked || !*picked) { printf("No folder chosen.\n"); return 2; }
    int r = run_setup(fs::u8path(picked), out);
    if (r == 0)
        tinyfd_messageBox(title.c_str(),
            "Your game files were found and checked. Setup is complete: you can play.", "ok", "info", 1);
    else {
        std::string msg = "Setup could not finish. Nothing usable was written.\n\n" + s_report +
            "\nPick the folder that holds " + G.zip + " and sys573.zip (MAME's roms folder); " +
            G.chd + " can be in a " + G.chd_where + " folder inside it.";
        for (char &c : msg) if (c == '"' || c == '\'') c = ' ';   /* tinyfd rejects quotes on some systems */
        tinyfd_messageBox(title.c_str(), msg.c_str(), "ok", "error", 1);
    }
    return r;
}
