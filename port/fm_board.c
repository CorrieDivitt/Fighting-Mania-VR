/*
 * fm_board.c - Konami System 573 board for the psxrecomp573 runtime.
 *
 * Wires runtime573 (the 573 hardware outside the PS1 chipset) into the fork's
 * hooks:
 *   - Expansion 1 (0x1F000000-0x1F7FFFFF) -> sys573_read / sys573_write
 *   - SIO1 status reports DSR + TX ready: the security cartridge is present
 *   - guest time for the pad motors and the DS2401 1-wire timing comes from
 *     the runtime's global guest-cycle counter, never the host clock
 * 4 MiB main RAM comes from the BIOS profile (bios/700B01.toml main_ram_bytes).
 *
 * The machine is built on the first Expansion 1 access, from the data files
 * tools/make_573_data.py writes. Folder: $FM573_DATA, else FM573_DATA_DIR
 * (set by port/CMakeLists.txt). A missing or wrong-sized file halts the
 * runtime with the reason; nothing is faked.
 *
 * DIP switches: $FM573_DIP (hex, bit n = switch n+1 ON), else 0x08: switch 4
 * ON = boot from flash, MAME's default ("Start Up Device").
 *
 * Keyboard (sampled whenever the game reads the input ports, about once a
 * frame; ignored while the window has no keyboard focus):
 *   5 coin, 1 start, Left/Right arrows select L/R, F2 test, 9 service
 *   pads  left  top W / middle S / bottom X   (numpad 7 / 4 / 1)
 *         right top O / middle L / bottom .   (numpad 9 / 6 / 3)
 * A pad key holds that pad at rest (a punch, MAME's model) for at least
 * FM_PAD_MIN_HOLD_MS, so a quick tap still lasts the 2-4 frames the game
 * needs to see the drop. The lit pad lamps show in the on-screen diagnostics
 * row, since a keyboard player has no cabinet to look at.
 *
 * VR (FM573_VR=1, port/fm_vr.c): a glove pushes a pad back on its hinge
 * (sys573_set_pad_push; a punch that knocks it back is a hit, a gentle push
 * only moves it). With FM573_VR_PAD_SNAP=1 a glove touching a pad counts as
 * that pad's key instead, with the same minimum hold. Touch: either stick left/right =
 * Select L/R, A = Start, Y = coin, right stick click = Test.
 *
 * Pad motor speed: $FM573_PAD_SPEED in game units per second (a full swing is
 * 100 units; default 120, measured from video of a real cabinet; MAME uses 200).
 *
 * Fast boot (default on, FM573_FAST_BOOT=0 to turn off): the runtime's
 * fast-forward is held through the first 2,850 frames (BIOS boot, pad
 * calibration, the game's flash check), or until a coin, start or test press.
 *
 * $FM573_SCRIPT drives the same inputs from a timeline, for headless tests:
 * "frame:token+token,frame:token,..." where each entry sets exactly the held
 * inputs from that 60 Hz guest frame on ("-" = nothing held). Tokens: coin,
 * start, test, service, sell, selr, lt, lm, lb, rt, rm, rb.
 *
 * Start skips the warning screens (FM573_SKIP_WARNINGS=0 to turn off): the
 * copyright WARNING that opens every attract loop and the safety warning
 * pages shown after Start before the course select (see skip_warnings).
 *
 * Debug server (PSX_DEBUG_SERVER=1, port 4370), {"cmd":"mod_cmd","name":"fm573","args":...}:
 *   "status"           held inputs, lamps, pad positions, motor directions
 *   "lamps [index]"    lamp or motor changes from change number index (default:
 *                      the last 48), as frame:lamps/motors
 *                      (motors: 2 bits per pad, pad n at bit 2n, 1 = out, 2 = in)
 *   "hold <tokens>"    hold inputs (same tokens as the script, "-" = none)
 *   "tap <tokens> <n>" hold them for n frames, then release
 */
#include "sys573.h"
#include "fm_vr.h"

#include "psx_exp1.h"
#include "sio.h"
#include "psx_cycles.h"
#include "psx_native_idle_wait.h"
#include "crash_trace.h"
#include "mod_plugins.h"
#include "psx_sha256.h"
#include "fm_dump_ids.h"
#include "host_osd.h"
#include "psx_sdl.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__ANDROID__)
#include <unistd.h>
#endif

#ifndef FM573_DATA_DIR
#define FM573_DATA_DIR "data573"
#endif

#define PSX_CPU_HZ 33868800u

/* Which game this build runs: port/CMakeLists.txt -DFM_GAME=fm (default) or
 * pm2 (Punch Mania 2, GQA09 JAA: defines FM_GAME_PM2). The board is the same;
 * Punch Mania 2 adds the dual PC card adapter in slot 2 (card2.bin, 64 MiB).
 * FM_HAS_GAME_HOOKS: the warning skip below writes to addresses found in
 * Fighting Mania's program, so it is off for any other game until its own
 * addresses are found (t1001 step 4). Free play has its own address per game. */
#if defined(FM_GAME_PM2)
#define FM_GAME_LABEL      "GQA09 JAA"
#define FM_HAS_CARD2       1
#define FM_HAS_GAME_HOOKS  0
/* the RTC in the player's folder ($FM573_USER) has its own name, so both games can share that folder */
#define FM_RTC_USER_NAME   "m48t58_pm2.bin"
#define FM_FAST_BOOT_DEFAULT 8250u   /* measured 2026-11-24: the Start lamp first blinks at frame 8300 */
/* Punch Mania 2's FREE PLAY byte (2026-11-24, found by reading the EXE): the
 * attract credit line at 0x8007054C (lui 0x8037; lb 0x7EEB) is Fighting Mania's
 * 0x80066E40 instruction for instruction, and the byte has the same four
 * readers as Fighting Mania's 0x801DAB02: the COIN OPTIONS page 0x80056C90,
 * the coin and start logic 0x80060F18, the credit line 0x80070550, 0x80070898. */
#define FM_FREE_PLAY_ADDR  0x80377EEBu
/* held only once the game proper runs: after the boot (its own top state
 * word is not known yet, so by time: the boot ends about frame 8,300) */
#define FM_GAME_FROM_FRAME 8400u
#define FM_GAME_MAIN_SHA   PM2_ID_MAIN_SHA256
#define FM_GAME_CARD1_SHA  PM2_ID_CARD1_SHA256
#define FM_GAME_U1_SHA     PM2_ID_CART_U1_SHA256
#else
#define FM_GAME_LABEL      "GQ918 EAA"
#define FM_HAS_CARD2       0
#define FM_HAS_GAME_HOOKS  1
#define FM_RTC_USER_NAME   "m48t58.bin"
#define FM_FAST_BOOT_DEFAULT 2850u
#define FM_FREE_PLAY_ADDR  0x801DAB02u
#define FM_GAME_MAIN_SHA   FM_ID_MAIN_SHA256
#define FM_GAME_CARD1_SHA  FM_ID_SOUND_SHA256
#define FM_GAME_U1_SHA     FM_ID_CART_U1_SHA256
#endif

/* Six swings of the right middle pad in a 30 fps video of a real machine
 * (work/video/speedvideo.mp4, 2026-11-21) open at 100 to 114 degrees per
 * second once moving, about 108 on average: 120 units/s. At that speed the
 * game's "85% of travel" comes 0.64 s after the motor starts (0.38 s at
 * MAME's 200), and a full retract takes 0.83 s of the calibration's 1 s. */
#define FM_PAD_SPEED 120.0

static sys573 *s_board;
static uint8_t *s_main_flash;
static uint8_t *s_card1;
static uint8_t *s_card2;   /* Punch Mania 2 only */
static uint8_t s_nvram[8192];
static uint8_t s_cart_eeprom[SYS573_CART_EEPROM_SIZE];
static uint8_t s_cart_id[8];
static uint8_t s_h8_response[64];

/* Release: the player's folder ($FM573_USER) keeps the RTC/NVRAM between runs
 * (high scores and operator settings; the game sets up a blank one by itself,
 * tested 2026-11-22). It is loaded from there when present, and written back
 * when it changes (checked every 5 s of play) and at exit. Without
 * $FM573_USER nothing is written: a dev run keeps data573's image as it is. */
static uint8_t s_nvram_saved[sizeof s_nvram];
static int s_nvram_keep;
static char s_nvram_path[1024];
static uint64_t s_nvram_next;

static void nvram_save_if_changed(void) {
    /* 0x1FF8-0x1FFF are the clock control and time registers, refreshed on every
     * read (runtime573 rtc_latch): only the game's own data counts as a change. */
    if (!s_nvram_keep || !memcmp(s_nvram, s_nvram_saved, 0x1FF8)) return;
    uint8_t copy[sizeof s_nvram];
    memcpy(copy, s_nvram, sizeof copy);
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.part", s_nvram_path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    size_t put = fwrite(copy, 1, sizeof copy, f);
    if (fclose(f) != 0 || put != sizeof copy) { remove(tmp); return; }
    remove(s_nvram_path);   /* rename() does not replace a file on Windows */
    if (rename(tmp, s_nvram_path) == 0) memcpy(s_nvram_saved, copy, sizeof copy);
}

static void board_fatal(const char *what, const char *file) {
    static char reason[1300];
    snprintf(reason, sizeof reason, "System 573 data: %s (%s)", what, file);
    psx_fatal_halt(reason);
}

static void load_exact(const char *dir, const char *name, uint8_t *dst, size_t size) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f)
        board_fatal("cannot open", path);
    size_t got = fread(dst, 1, size, f);
    int extra = fgetc(f);
    fclose(f);
    if (got != size || extra != EOF)
        board_fatal("wrong size", path);
}

static uint64_t board_now_us(void *user) {
    (void)user;
    return psx_get_cycle_count() * 1000000ull / PSX_CPU_HZ;
}

static sys573 *board_get(void) {
    if (s_board)
        return s_board;
    const char *dir = getenv("FM573_DATA");
    if (!dir || !*dir)
        dir = FM573_DATA_DIR;
    s_main_flash = (uint8_t *)malloc(16u << 20);
    s_card1 = (uint8_t *)malloc(32u << 20);
    if (!s_main_flash || !s_card1)
        board_fatal("out of memory", dir);
    load_exact(dir, "main_flash.bin", s_main_flash, 16u << 20);
    load_exact(dir, "card1.bin", s_card1, 32u << 20);
#if FM_HAS_CARD2
    s_card2 = (uint8_t *)malloc(64u << 20);
    if (!s_card2)
        board_fatal("out of memory", dir);
    load_exact(dir, "card2.bin", s_card2, 64u << 20);
#endif
    printf("[fm573] board: %s, data in %s%s\n", FM_GAME_LABEL, dir, FM_HAS_CARD2 ? " (cards 1 and 2)" : "");
    {
        const char *user = getenv("FM573_USER");
        int got = 0;
        if (user && *user) {
            snprintf(s_nvram_path, sizeof s_nvram_path, "%s/" FM_RTC_USER_NAME, user);
            s_nvram_keep = 1;
            FILE *f = fopen(s_nvram_path, "rb");
            if (f) {
                got = fread(s_nvram, 1, sizeof s_nvram, f) == sizeof s_nvram && fgetc(f) == EOF;
                fclose(f);
            }
            if (!got) memset(s_nvram, 0, sizeof s_nvram);
        }
        if (!got) load_exact(dir, "m48t58.bin", s_nvram, sizeof s_nvram);
        memcpy(s_nvram_saved, s_nvram, sizeof s_nvram);
        if (s_nvram_keep) atexit(nvram_save_if_changed);
    }
    load_exact(dir, "cart_eeprom.bin", s_cart_eeprom, sizeof s_cart_eeprom);
    load_exact(dir, "cart_id.bin", s_cart_id, sizeof s_cart_id);
    load_exact(dir, "h8_response.bin", s_h8_response, sizeof s_h8_response);

    sys573_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.main_flash = s_main_flash;
    cfg.main_flash_size = 16u << 20;
    cfg.card1 = s_card1;
    cfg.card1_size = 32u << 20;
    if (s_card2) {
        cfg.card2 = s_card2;
        cfg.card2_size = 64u << 20;
    }
    cfg.nvram = s_nvram;
    cfg.now_us = board_now_us;
    const char *dip = getenv("FM573_DIP");
    cfg.dip_on = dip ? (uint8_t)strtoul(dip, NULL, 16) : 0x08u;
    cfg.cart_eeprom = s_cart_eeprom;
    cfg.cart_eeprom_size = sizeof s_cart_eeprom;
    cfg.cart_id = s_cart_id;
    cfg.h8_response = s_h8_response;
    cfg.h8_response_size = sizeof s_h8_response;
    s_board = sys573_create(&cfg);
    if (!s_board)
        board_fatal("sys573_create refused the configuration", dir);
    /* Pad motor speed, in game units per second (the full swing, 90 degrees,
     * is 100 units). FM_PAD_SPEED is measured from video of a real cabinet in
     * play; $FM573_PAD_SPEED overrides it (200 = MAME's guess). The game runs
     * its motors at full duty (pad_init sets duty 3 of 0..3), so this is the
     * speed a pad really moves at. */
    const char *speed = getenv("FM573_PAD_SPEED");
    double units = speed && *speed ? atof(speed) : 0.0;
    sys573_set_pad_speed(s_board, units >= 20.0 && units <= 2000.0 ? units : FM_PAD_SPEED);
    return s_board;
}

/* ------------------------------------------------------------- input */

#define FM_PAD_MIN_HOLD_MS 100u
#define FM_INPUT_POLL_US   1000u

enum { FM_IN_PAD0 = 1u << 16 };   /* bits 16-21: pads, below: SYS573_BTN_* */

typedef struct { SDL_Scancode a, b; uint32_t bit; } fm_key;

static const fm_key k_keys[] = {
    { SDL_SCANCODE_5,     SDL_SCANCODE_UNKNOWN, SYS573_BTN_COIN },
    { SDL_SCANCODE_1,     SDL_SCANCODE_UNKNOWN, SYS573_BTN_START },
    { SDL_SCANCODE_LEFT,  SDL_SCANCODE_UNKNOWN, SYS573_BTN_SELECT_L },
    { SDL_SCANCODE_RIGHT, SDL_SCANCODE_UNKNOWN, SYS573_BTN_SELECT_R },
    { SDL_SCANCODE_F2,    SDL_SCANCODE_UNKNOWN, SYS573_BTN_TEST },
    { SDL_SCANCODE_9,     SDL_SCANCODE_UNKNOWN, SYS573_BTN_SERVICE },
    { SDL_SCANCODE_W,      SDL_SCANCODE_KP_7, FM_IN_PAD0 << SYS573_PAD_LEFT_TOP },
    { SDL_SCANCODE_S,      SDL_SCANCODE_KP_4, FM_IN_PAD0 << SYS573_PAD_LEFT_MIDDLE },
    { SDL_SCANCODE_X,      SDL_SCANCODE_KP_1, FM_IN_PAD0 << SYS573_PAD_LEFT_BOTTOM },
    { SDL_SCANCODE_O,      SDL_SCANCODE_KP_9, FM_IN_PAD0 << SYS573_PAD_RIGHT_TOP },
    { SDL_SCANCODE_L,      SDL_SCANCODE_KP_6, FM_IN_PAD0 << SYS573_PAD_RIGHT_MIDDLE },
    { SDL_SCANCODE_PERIOD, SDL_SCANCODE_KP_3, FM_IN_PAD0 << SYS573_PAD_RIGHT_BOTTOM },
};

static const struct { const char *name; uint32_t bit; } k_tokens[] = {
    { "coin", SYS573_BTN_COIN }, { "start", SYS573_BTN_START },
    { "test", SYS573_BTN_TEST }, { "service", SYS573_BTN_SERVICE },
    { "sell", SYS573_BTN_SELECT_L }, { "selr", SYS573_BTN_SELECT_R },
    { "lt", FM_IN_PAD0 << 0 }, { "lm", FM_IN_PAD0 << 1 }, { "lb", FM_IN_PAD0 << 2 },
    { "rt", FM_IN_PAD0 << 3 }, { "rm", FM_IN_PAD0 << 4 }, { "rb", FM_IN_PAD0 << 5 },
};

typedef struct { uint64_t frame; uint32_t held; } fm_script_step;
static fm_script_step *s_script;
static size_t s_script_n;
static int s_script_loaded;

static uint64_t s_last_poll_us = UINT64_MAX;
static uint64_t s_pad_release_us[SYS573_PAD_COUNT];
static int s_pad_down[SYS573_PAD_COUNT];
static uint8_t s_last_lamps = 0xFF;

/* Lamp history and debug-server state. The command callback runs on the
 * debug-server thread: it only reads these snapshots and posts requests that
 * input_poll (emulation thread) applies. */
#define FM_LAMP_LOG 4096
static struct { uint64_t frame; uint8_t lamps; uint16_t motors; } s_lamp_log[FM_LAMP_LOG];
static uint16_t s_last_motors;
static volatile uint32_t s_lamp_log_n;
static volatile uint32_t s_tcp_held;
static volatile uint64_t s_tcp_tap_frames;   /* request: frames to hold, 0 = latch */
static volatile uint32_t s_tcp_tap_req;      /* bumped per request */
static uint32_t s_tcp_tap_seen;
static uint64_t s_tcp_tap_until = UINT64_MAX;
static volatile uint32_t s_status_held;
static volatile uint64_t s_status_frame;
static volatile uint32_t s_status_pos[SYS573_PAD_COUNT];
static volatile int8_t s_status_motor[SYS573_PAD_COUNT];

static int parse_tokens(char *list, uint32_t *out) {
    uint32_t held = 0;
    for (char *tok = list; *tok;) {
        char *plus = strchr(tok, '+');
        if (plus) *plus = 0;
        if (strcmp(tok, "-") != 0) {
            size_t i;
            for (i = 0; i < sizeof k_tokens / sizeof k_tokens[0]; i++)
                if (strcmp(tok, k_tokens[i].name) == 0) { held |= k_tokens[i].bit; break; }
            if (i == sizeof k_tokens / sizeof k_tokens[0])
                return -1;
        }
        if (!plus) break;
        tok = plus + 1;
    }
    *out = held;
    return 0;
}

static void script_load(void) {
    s_script_loaded = 1;
    const char *env = getenv("FM573_SCRIPT");
    if (!env || !*env)
        return;
    size_t len = strlen(env);
    char *buf = (char *)malloc(len + 1);
    if (!buf)
        board_fatal("out of memory", "FM573_SCRIPT");
    memcpy(buf, env, len + 1);
    size_t cap = 16;
    s_script = (fm_script_step *)calloc(cap, sizeof *s_script);
    for (char *ent = strtok(buf, ","); ent; ent = strtok(NULL, ",")) {
        char *colon = strchr(ent, ':');
        if (!colon)
            board_fatal("FM573_SCRIPT entry needs frame:inputs", ent);
        *colon = 0;
        fm_script_step st = { strtoull(ent, NULL, 10), 0 };
        if (parse_tokens(colon + 1, &st.held) != 0)
            board_fatal("FM573_SCRIPT: unknown input", colon + 1);
        if (s_script_n == cap)
            s_script = (fm_script_step *)realloc(s_script, (cap *= 2) * sizeof *s_script);
        s_script[s_script_n++] = st;
    }
    free(buf);
}

static uint32_t input_held(uint64_t frame) {
    uint32_t req = s_tcp_tap_req;
    if (req != s_tcp_tap_seen) {
        s_tcp_tap_seen = req;
        s_tcp_tap_until = s_tcp_tap_frames ? frame + s_tcp_tap_frames : UINT64_MAX;
    }
    uint32_t held = frame < s_tcp_tap_until ? s_tcp_held : 0;
    for (size_t i = 0; i < s_script_n && s_script[i].frame <= frame; i++)
        if (i + 1 == s_script_n || s_script[i + 1].frame > frame)
            held |= s_script[i].held;
    if (SDL_WasInit(SDL_INIT_VIDEO) && SDL_GetKeyboardFocus()) {
        const Uint8 *keys = SDL_GetKeyboardState(NULL);
        if (keys)
            for (size_t i = 0; i < sizeof k_keys / sizeof k_keys[0]; i++)
                if (keys[k_keys[i].a] || (k_keys[i].b != SDL_SCANCODE_UNKNOWN && keys[k_keys[i].b]))
                    held |= k_keys[i].bit;
    }
    return held;
}

/* Motors packed two bits per pad (pad n at bits 2n): 1 = driving out,
 * 2 = driving in. */
static uint16_t motors_packed(const sys573_outputs *o) {
    uint16_t m = 0;
    for (int i = 0; i < SYS573_PAD_COUNT; i++)
        m |= (uint16_t)((o->motor[i] > 0 ? 1u : o->motor[i] < 0 ? 2u : 0u) << (2 * i));
    return m;
}

static void lamps_show(sys573 *b, uint64_t frame) {
    const sys573_outputs *o = sys573_get_outputs(b);
    uint8_t lamps = o->lamps;
    uint16_t motors = motors_packed(o);
    if (lamps == s_last_lamps && motors == s_last_motors)
        return;
    uint32_t k = s_lamp_log_n;
    s_lamp_log[k % FM_LAMP_LOG].frame = frame;
    s_lamp_log[k % FM_LAMP_LOG].lamps = lamps;
    s_lamp_log[k % FM_LAMP_LOG].motors = motors;
    s_lamp_log_n = k + 1;
    s_last_motors = motors;
    if (lamps == s_last_lamps)
        return;
    s_last_lamps = lamps;
    static const char *names[SYS573_PAD_COUNT] = { "LT", "LM", "LB", "RT", "RM", "RB" };
    char line[96];
    int n = snprintf(line, sizeof line, "Lit:");
    for (int i = 0; i < SYS573_PAD_COUNT; i++)
        if (lamps & (1u << i))
            n += snprintf(line + n, sizeof line - (size_t)n, " %s", names[i]);
    if (lamps & SYS573_LAMP_START)  n += snprintf(line + n, sizeof line - (size_t)n, " START");
    if (lamps & SYS573_LAMP_SELECT) snprintf(line + n, sizeof line - (size_t)n, " SELECT");
    host_osd_set_diagnostics(line, NULL);
}

/* Fast boot: the BIOS boot, pad calibration and the game's flash check
 * ("CHECKING... %") take about 2,800 frames (47 s). Hold the runtime's
 * fast-forward through them, like holding Tab; guest timing stays exact, so
 * nothing the game sees changes. Ends at FM_FAST_BOOT_FRAMES or on the first
 * coin, start or test input. FM573_FAST_BOOT=0 turns it off;
 * FM573_FAST_BOOT_FRAMES sets another length (Punch Mania 2 checks 112 MB of
 * flash instead of 48: its boot takes about 8,300 frames, 138 s at normal speed). */
#define FM_FAST_BOOT_FRAMES s_fast_boot_frames
static uint64_t s_fast_boot_frames = FM_FAST_BOOT_DEFAULT;
static int s_fast_boot = -1;     /* -1 unset, 1 running, 0 done/off */

static void fast_boot(uint64_t frame) {
    if (s_fast_boot < 0) {
        const char *e = getenv("FM573_FAST_BOOT");
        s_fast_boot = !(e && *e == '0');
        const char *n = getenv("FM573_FAST_BOOT_FRAMES");
        if (n && *n) s_fast_boot_frames = strtoull(n, NULL, 10);
        if (s_fast_boot) psx_mod_set_fast_forward(1);
        return;
    }
    if (s_fast_boot && frame >= FM_FAST_BOOT_FRAMES) {
        s_fast_boot = 0;
        psx_mod_set_fast_forward(0);
    }
}

/* 1 while the start is still being fast forwarded (or has not begun): the VR
 * speed report marks it, and the light test waits for it. */
int fm_board_fast_booting(void) { return s_fast_boot != 0; }

/* FM573_BENCH=1: the Quest benchmark (2026-11-23). The game runs flat-out
 * (fast-forward) for FM573_BENCH_FF_S seconds (default 60), then at normal
 * speed for as long again, and logs every 2 s how many game frames went by
 * and the rate, through SDL_Log (logcat on Android: tag SDL/APP) and stdout.
 * Fast-forward shows how much faster than real time the device can run the
 * game, as the fast boot does on the PC (330-820 fps there). */
static int s_bench = -1;
static uint64_t s_bench_t0, s_bench_t_last, s_bench_f_last, s_bench_ff_ms;
static int s_bench_phase;   /* 0 fast-forward, 1 normal speed, 2 done */

static void bench_poll(uint64_t frame) {
    if (s_bench < 0) {
        const char *e = getenv("FM573_BENCH");
        s_bench = e && *e && *e != '0';
        if (!s_bench) return;
        const char *s = getenv("FM573_BENCH_FF_S");
        s_bench_ff_ms = (uint64_t)((s && *s) ? atoi(s) : 60) * 1000u;
        s_fast_boot = 0;
        psx_mod_set_fast_forward(1);
        s_bench_t0 = s_bench_t_last = (uint64_t)SDL_GetTicks();
        s_bench_f_last = frame;
        SDL_Log("[fm573] BENCH start: fast-forward for %llu s, then normal speed", (unsigned long long)(s_bench_ff_ms / 1000u));
        return;
    }
    if (!s_bench || s_bench_phase == 2) return;
    uint64_t now = (uint64_t)SDL_GetTicks();
    if (now - s_bench_t_last < 2000u) return;
    double secs = (double)(now - s_bench_t_last) / 1000.0;
    double fps = (double)(frame - s_bench_f_last) / secs;
    SDL_Log("[fm573] BENCH %s t=%.0f s frame=%llu: %.1f game fps (%.2fx real time)",
            s_bench_phase == 0 ? "FF  " : "NORM", (double)(now - s_bench_t0) / 1000.0,
            (unsigned long long)frame, fps, fps / 59.94);
    printf("[fm573] BENCH %s t=%.0f frame=%llu fps=%.1f\n", s_bench_phase == 0 ? "ff" : "normal",
           (double)(now - s_bench_t0) / 1000.0, (unsigned long long)frame, fps);
    fflush(stdout);
    s_bench_t_last = now;
    s_bench_f_last = frame;
    if (s_bench_phase == 0 && now - s_bench_t0 >= s_bench_ff_ms) {
        s_bench_phase = 1;
        psx_mod_set_fast_forward(0);
        SDL_Log("[fm573] BENCH: normal speed from here");
    } else if (s_bench_phase == 1 && now - s_bench_t0 >= 2u * s_bench_ff_ms) {
        s_bench_phase = 2;
        SDL_Log("[fm573] BENCH done");
    }
}

static void fast_boot_cancel(void) {
    if (s_fast_boot == 1) { s_fast_boot = 0; psx_mod_set_fast_forward(0); }
}

/* Start skips the warning screens (t711, found by reading the EXE; offsets
 * from the game's nested state machines, all inside the work area the game
 * gives its top state machine at 0x80180A18, call at 0x8002CDFC):
 *   top machine (0x80031588)      word  0x80180A18: 1 = the game proper
 *   game machine (0x80032A80)     byte  0x80180A2C: 0 attract, 3 play
 *   attract (0x8005A3F8 byte 0x80180B24 = 0, then 0x8005A8F4 word 0x80180B2C):
 *     state 0 = the copyright WARNING (0x8005B3E8): a frame counter at
 *     0x80180CB8 ends it at 181 (3 s). Skip: set it to 180, the game's own
 *     code ends the screen on the next frame. Start still reaches the game
 *     (with a credit it starts as usual).
 *   play (0x800331A4 word 0x80180B24 = 0; 0x80047A24 word 0x80180B30 = 0):
 *     the safety warning (0x80047208, folder "warning", step byte 0x801825CC
 *     = 3 while shown, 0x80047324): three pages, phase half 0x80182848
 *     (0, 1, 2), each counted by half 0x8018284A to 192, 192 and 210 frames
 *     (10 s). Each Start press skips one page: the counter is set to its
 *     page's last frame (191, 191 or 209), so the game's own code turns the
 *     page (or, after the third, ends the screen). These Start presses are
 *     held back from the game until released, so the last one does not also
 *     pick something on the course select that follows.
 * Every value is checked before anything is written; FM573_SKIP_WARNINGS=0
 * turns it off. "fm573 screens" on the debug server prints them. */
#define FMW_TOP           0x80180A18u
#define FMW_GAME          0x80180A2Cu
#define FMW_SUB           0x80180B24u
#define FMW_ATTRACT       0x80180B2Cu
#define FMW_ATTRACT_TIMER 0x80180CB8u
#define FMW_WARN_STEP     0x80180B30u
#define FMW_WARN_SUB      0x801825CCu
#define FMW_WARN_PHASE    0x80182848u
#define FMW_WARN_COUNT    0x8018284Au
static int s_skip_on = -1;
/* The pause menu's switch (fm_vr.c): set >= 0 to turn the skip on or off,
 * negative only to ask. FM573_SKIP_WARNINGS=0 still sets the starting value. */
/* Free play, on by default (2026-11-22, so a new player needs no coins; both
 * games: Punch Mania 2's byte and its guard are at the top of this file). The
 * game keeps its FREE PLAY setting (operator menu, COIN OPTIONS) in RAM at
 * 0x801DAB02, in its settings at 0x801DAA70 + 0x92 (found by reading the EXE:
 * the COIN OPTIONS page copies 6 bytes from there, 0x80051D50; the attract
 * credit line shows "FREE PLAY" when it is set, 0x80066E40; the coin and start
 * logic reads it, 0x8005A5E0). While ours is on, the byte is held at 1 once the
 * game proper runs (the settings load from the RTC at boot would otherwise put
 * it back). Off: the game's own operator setting applies. FM573_FREE_PLAY=0
 * turns it off for one run; the pause menu (GAME page) saves the choice. */
#define FMW_FREE_PLAY     FM_FREE_PLAY_ADDR   /* per game, see the top */
static int s_free_play = -1;   /* -1: not read from the environment yet */

int fm_board_free_play(int set) {
    if (s_free_play < 0) { const char *e = getenv("FM573_FREE_PLAY"); s_free_play = !(e && *e == '0'); }
    if (set >= 0) s_free_play = set != 0;
    return s_free_play;
}

static void free_play_hold(uint64_t frame) {
    if (!fm_board_free_play(-1)) return;
#if defined(FM_GAME_PM2)
    if (frame < FM_GAME_FROM_FRAME) return;
#else
    (void)frame;
    if (psx_mod_read_word(FMW_TOP) != 1u) return;
#endif
    if (psx_mod_read_byte(FMW_FREE_PLAY) != 1u) psx_mod_write_byte(FMW_FREE_PLAY, 1u);
}

int fm_board_skip_warnings(int set) {
    if (s_skip_on < 0) { const char *e = getenv("FM573_SKIP_WARNINGS"); s_skip_on = !(e && *e == '0'); }
    if (set >= 0) s_skip_on = set ? 1 : 0;
    return s_skip_on;
}
static int s_start_was, s_start_eaten;

/* Idle skip (SPEED FIXES): the runtime jumps over the game's wait for the next
 * video frame. Only the audited mode with both of that loop's sites per game:
 * compared identical at every vblank (ledger S10 L10). The general detector
 * changes Fighting Mania's timing and is never turned on from here. Off by
 * default; FM573_IDLE_SKIP=0/1 wins over the menu. The pause menu only records
 * the wish (fm_vr.c); it is applied here, on the emulation thread. */
#if defined(FM_GAME_PM2)
static const uint32_t k_idle_sites[2] = { 0x800C1C30u, 0x800C1C78u };
#else
static const uint32_t k_idle_sites[2] = { 0x80135014u, 0x8013505Cu };
#endif
static volatile int s_idle_menu;   /* the pause menu's wish */
static int s_idle_env = -2;        /* -2 not read yet, -1 not set, else 0 / 1 */

int fm_board_idle_skip(int set) {   /* set >= 0: the menu's wish; negative: ask */
    if (s_idle_env == -2) {
        const char *e = getenv("FM573_IDLE_SKIP");
        s_idle_env = e && *e ? *e != '0' : -1;
    }
    if (set >= 0) s_idle_menu = set != 0;
    return s_idle_env >= 0 ? s_idle_env : s_idle_menu;
}

static void idle_skip_apply(void) {
    static int on, own_enabled, own_ext;   /* own_*: what game.toml / PSX_IDLE_SKIP had set */
    static int forced_off;
    const int want = fm_board_idle_skip(-1);
    if (!forced_off && s_idle_env == 0) {   /* FM573_IDLE_SKIP=0 is off, whoever had turned it on */
        forced_off = 1;
        if (psx_idle_skip_is_enabled()) {
            g_idle_skip_enabled = 0;
            psx_idle_skip_set_audited_only(1);   /* stops the store tracking */
            printf("[fm573] idle skip off: FM573_IDLE_SKIP=0 (game.toml or PSX_IDLE_SKIP had it on)\n");
            fflush(stdout);
        }
    }
    if (want == on) return;
    on = want;
    if (on) {
        own_enabled = psx_idle_skip_is_enabled();
        own_ext = g_idle_skip_ext;
        psx_idle_skip_set_store_counter_sites(k_idle_sites, 2);
        g_idle_skip_ext = 1;
        psx_idle_skip_set_audited_only(1);
        g_idle_skip_enabled = 1;
        printf("[fm573] idle skip on: the frame wait at 0x%08X and 0x%08X only\n",
               (unsigned)k_idle_sites[0], (unsigned)k_idle_sites[1]);
    } else {
        g_idle_skip_enabled = own_enabled;
        g_idle_skip_ext = own_ext;
        psx_idle_skip_set_audited_only(!own_enabled);   /* 1 also stops the store tracking */
        printf("[fm573] idle skip off (%llu skips so far)\n", (unsigned long long)g_idle_skip_count);
    }
    fflush(stdout);
}

static uint32_t skip_warnings(uint32_t held) {
    if (s_skip_on < 0) { const char *e = getenv("FM573_SKIP_WARNINGS"); s_skip_on = !(e && *e == '0'); }
    int start = (held & SYS573_BTN_START) != 0;
    if (s_start_eaten) {                 /* hold this Start back until it is released */
        if (!start) s_start_eaten = 0;
        s_start_was = start;
        return held & ~(uint32_t)SYS573_BTN_START;
    }
    int pressed = start && !s_start_was;
    s_start_was = start;
    if (!FM_HAS_GAME_HOOKS) return held;
    if (!pressed || !s_skip_on || psx_mod_read_word(FMW_TOP) != 1u) return held;
    int8_t game = (int8_t)psx_mod_read_byte(FMW_GAME);
    if (game == 0 && psx_mod_read_byte(FMW_SUB) == 0 && psx_mod_read_word(FMW_ATTRACT) == 0) {
        uint32_t t = psx_mod_read_word(FMW_ATTRACT_TIMER);
        if (t > 0 && t < 180u) {
            psx_mod_write_word(FMW_ATTRACT_TIMER, 180u);
            printf("[fm573] Start: skipped the copyright warning (frame %u of 181)\n", (unsigned)t);
        }
        return held;
    }
    if (game == 3 && psx_mod_read_word(FMW_SUB) == 0 && psx_mod_read_word(FMW_WARN_STEP) == 0 &&
        psx_mod_read_byte(FMW_WARN_SUB) == 3) {
        uint16_t phase = psx_mod_read_half(FMW_WARN_PHASE), count = psx_mod_read_half(FMW_WARN_COUNT);
        const uint16_t last = phase == 2 ? 0xD1u : 0xBFu;   /* a page's last frame: 209 or 191 */
        if (phase <= 2 && count < last) {
            psx_mod_write_half(FMW_WARN_COUNT, last);
            printf("[fm573] Start: skipped safety warning page %u of 3 (at frame %u)\n", (unsigned)phase + 1u, (unsigned)count);
            s_start_eaten = 1;
            return held & ~(uint32_t)SYS573_BTN_START;
        }
        if (phase <= 2) {   /* already turning: still keep this Start from the course select */
            s_start_eaten = 1;
            return held & ~(uint32_t)SYS573_BTN_START;
        }
    }
    return held;
}

static void input_poll(sys573 *b) {
    uint64_t now = board_now_us(NULL);
    if (s_last_poll_us != UINT64_MAX && now - s_last_poll_us < FM_INPUT_POLL_US)
        return;
    s_last_poll_us = now;
    if (!s_script_loaded)
        script_load();
    uint64_t frame = now * 60u / 1000000u;
    fast_boot(frame);
    bench_poll(frame);
    fm_vr_poll(b, frame);
    idle_skip_apply();
    uint32_t held = input_held(frame) | (fm_vr_pads() << 16) | fm_vr_buttons();
    if (held & (SYS573_BTN_COIN | SYS573_BTN_START | SYS573_BTN_TEST)) fast_boot_cancel();
    held = skip_warnings(held);
    free_play_hold(frame);
    sys573_set_buttons(b, held & 0xFFFFu);
    for (int i = 0; i < SYS573_PAD_COUNT; i++) {
        int key = (held & (FM_IN_PAD0 << i)) != 0;
        if (key && !s_pad_down[i]) {
            s_pad_down[i] = 1;
            s_pad_release_us[i] = now + FM_PAD_MIN_HOLD_MS * 1000u;
            sys573_set_pad_pressed(b, i, 1);
        } else if (key) {
            if (s_pad_release_us[i] < now) s_pad_release_us[i] = now;
        } else if (s_pad_down[i] && now >= s_pad_release_us[i]) {
            s_pad_down[i] = 0;
            sys573_set_pad_pressed(b, i, 0);
        }
    }
    /* VR: a glove against a pad holds it back and knocks it in (hinge physics
     * in runtime573). With VR off this frees every pad, which changes nothing. */
    {
        float limit[SYS573_PAD_COUNT], velocity[SYS573_PAD_COUNT];
        (void)fm_vr_pad_pushes(limit, velocity);
        for (int i = 0; i < SYS573_PAD_COUNT; i++) sys573_set_pad_push(b, i, limit[i], velocity[i]);
    }
    lamps_show(b, frame);
    if (s_nvram_keep && frame >= s_nvram_next) { s_nvram_next = frame + 300; nvram_save_if_changed(); }
    s_status_held = held;
    s_status_frame = frame;
    const sys573_outputs *o = sys573_get_outputs(b);
    for (int i = 0; i < SYS573_PAD_COUNT; i++) {
        s_status_pos[i] = (uint32_t)(sys573_pad_position(b, i) + 0.5);
        s_status_motor[i] = o->motor[i];
    }
}

static int fm_command(const char *args, char *reply, int cap) {
    char a[160];
    snprintf(a, sizeof a, "%s", args ? args : "");
    char *verb = strtok(a, " ");
    if (!verb || strcmp(verb, "status") == 0) {
        int n = snprintf(reply, (size_t)cap, "frame=%llu held=0x%06X lamps=0x%02X pos=",
                         (unsigned long long)s_status_frame, (unsigned)s_status_held,
                         (unsigned)s_last_lamps);
        for (int i = 0; i < SYS573_PAD_COUNT && n < cap; i++)
            n += snprintf(reply + n, (size_t)(cap - n), "%s%u", i ? "," : "", (unsigned)s_status_pos[i]);
        if (n < cap) n += snprintf(reply + n, (size_t)(cap - n), " motor=");
        for (int i = 0; i < SYS573_PAD_COUNT && n < cap; i++)
            n += snprintf(reply + n, (size_t)(cap - n), "%s%d", i ? "," : "", (int)s_status_motor[i]);
        return 0;
    }
    if (strcmp(verb, "lamps") == 0) {
        uint32_t end = s_lamp_log_n, start = end > FM_LAMP_LOG ? end - FM_LAMP_LOG : 0;
        char *from = strtok(NULL, " ");
        if (from) {
            uint32_t want = (uint32_t)strtoul(from, NULL, 10);
            if (want > start) start = want < end ? want : end;
        } else if (end - start > 48) {
            start = end - 48;
        }
        int n = snprintf(reply, (size_t)cap, "changes=%u from=%u", (unsigned)end, (unsigned)start);
        for (uint32_t i = start; i < end && n < cap; i++)
            n += snprintf(reply + n, (size_t)(cap - n), " %llu:%02X/%03X",
                          (unsigned long long)s_lamp_log[i % FM_LAMP_LOG].frame,
                          (unsigned)s_lamp_log[i % FM_LAMP_LOG].lamps,
                          (unsigned)s_lamp_log[i % FM_LAMP_LOG].motors);
        return 0;
    }
    if (strcmp(verb, "hold") == 0 || strcmp(verb, "tap") == 0) {
        char *list = strtok(NULL, " ");
        uint32_t held;
        if (!list || parse_tokens(list, &held) != 0) {
            snprintf(reply, (size_t)cap, "error: unknown input");
            return 1;
        }
        uint64_t frames = 0;
        if (verb[0] == 't') {
            char *nf = strtok(NULL, " ");
            frames = nf ? strtoull(nf, NULL, 10) : 6;
            if (!frames) frames = 1;
        }
        s_tcp_held = held;
        s_tcp_tap_frames = frames;
        s_tcp_tap_req = s_tcp_tap_req + 1;
        snprintf(reply, (size_t)cap, "ok held=0x%06X frames=%llu", (unsigned)held,
                 (unsigned long long)frames);
        return 0;
    }
    if (strcmp(verb, "screens") == 0) {   /* the state words skip_warnings checks */
        snprintf(reply, (size_t)cap,
                 "top=%u game=%d sub=0x%08X attract=%u attract_timer=%u select=%u warn_step=%u warn_sub=%u warn_phase=%u warn_count=%u",
                 (unsigned)psx_mod_read_word(FMW_TOP), (int)(int8_t)psx_mod_read_byte(FMW_GAME),
                 (unsigned)psx_mod_read_word(FMW_SUB), (unsigned)psx_mod_read_word(FMW_ATTRACT),
                 (unsigned)psx_mod_read_word(FMW_ATTRACT_TIMER), (unsigned)psx_mod_read_word(FMW_SUB),
                 (unsigned)psx_mod_read_word(FMW_WARN_STEP), (unsigned)psx_mod_read_byte(FMW_WARN_SUB),
                 (unsigned)psx_mod_read_half(FMW_WARN_PHASE), (unsigned)psx_mod_read_half(FMW_WARN_COUNT));
        return 0;
    }
    snprintf(reply, (size_t)cap, "error: status | lamps | screens | hold <inputs> | tap <inputs> [frames]");
    return 1;
}

static uint32_t board_read(void *user, uint32_t phys, int size) {
    (void)user;
    sys573 *b = board_get();
    if ((phys & 0xFFFFFFF0u) == 0x1F400000u)
        input_poll(b);
    return sys573_read(b, phys, size);
}

static void board_write(void *user, uint32_t phys, uint32_t value, int size) {
    (void)user;
    sys573_write(board_get(), phys, value, size);
}

/* The launcher's disc row (psx_mod_register_board_media): there is no disc;
 * the board data written by the first-launch setup stands for it. PLAY is lit
 * when every file is there with its pinned SHA-256 (fm_dump_ids.h), so a
 * missing or changed file sends the player back to setup. The result is kept
 * per path for the run (the launcher asks more than once). */
static int file_sha256_is(const char *dir, const char *name, uint32_t size, const char *want) {
    char path[1100];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    psx_sha256_ctx h;
    psx_sha256_init(&h);
    static uint8_t buf[1 << 16];
    size_t n, total = 0;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) { psx_sha256_update(&h, buf, n); total += n; }
    fclose(f);
    if (total != size) return 0;
    uint8_t d[32];
    psx_sha256_final(&h, d);
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    return strcmp(hex, want) == 0;
}

static char s_board_media_path[1024];

static int board_media_check(const char *path, char *label, uint32_t label_size) {
    static char s_checked[1024];
    static int s_ok = -1;
    if (s_ok >= 0 && path && !strcmp(path, s_checked)) goto done;
    snprintf(s_checked, sizeof s_checked, "%s", path ? path : "");
    {
        char dir[1024];
        snprintf(dir, sizeof dir, "%s", s_checked);
        char *slash = strrchr(dir, '/'), *bslash = strrchr(dir, '\\');
        if (bslash > slash) slash = bslash;
        if (slash) *slash = 0; else snprintf(dir, sizeof dir, ".");
        s_ok = file_sha256_is(dir, "main_flash.bin", FM_ID_MAIN_SIZE, FM_GAME_MAIN_SHA) &&
               file_sha256_is(dir, "card1.bin", FM_ID_SOUND_SIZE, FM_GAME_CARD1_SHA) &&
#if FM_HAS_CARD2
               file_sha256_is(dir, "card2.bin", PM2_ID_CARD2_SIZE, PM2_ID_CARD2_SHA256) &&
#endif
               file_sha256_is(dir, "cart_eeprom.bin", FM_ID_CART_U1_SIZE, FM_GAME_U1_SHA) &&
               file_sha256_is(dir, "cart_id.bin", FM_ID_CART_U6_SIZE, FM_ID_CART_U6_SHA256) &&
               file_sha256_is(dir, "h8_response.bin", FM_ID_H8_SIZE, FM_ID_H8_SHA256);
        printf("[fm573] board data in %s: %s\n", dir, s_ok ? "all files match" : "missing or changed (run setup)");
    }
done:
    if (label && label_size) snprintf(label, label_size, "%s", s_ok ? FM_GAME_LABEL : "RUN SETUP");
    return s_ok;
}

/* The fm.marquee mod (port/mods/preloaded/packages/fm.marquee): the launcher's
 * "Marquee image" file picker. Its path goes to the VR cabinet's POP topper.
 * FM573_VR_TOPPER_IMAGE, if set, wins. */
static void marquee_activate(void) {
    const char *env = getenv("FM573_VR_TOPPER_IMAGE");
    if (env && *env) return;
    char path[1024] = "";
    if (psx_mod_current_resource_path("image", path, sizeof path))
        fm_vr_marquee_image(path);
    else
        printf("[fm573] marquee: no image chosen in the launcher\n");
}

#if defined(__ANDROID__)
/* Android: stdout and stderr go through a pipe to a thread that writes each
 * line to logcat (tag fm573-out) and to $FM573_LOG_DIR/console_last.txt. */
#include <android/log.h>
#include <pthread.h>
static int s_con_pipe[2] = { -1, -1 };
static FILE *s_con_file;

static void *android_console_thread(void *arg) {
    (void)arg;
    char buf[2048];
    size_t len = 0;
    for (;;) {
        ssize_t n = read(s_con_pipe[0], buf + len, sizeof buf - 1 - len);
        if (n <= 0) break;
        len += (size_t)n;
        size_t start = 0;
        for (size_t i = 0; i < len; i++) {
            if (buf[i] == '\n' || i - start >= sizeof buf - 2) {
                buf[i] = 0;
                __android_log_write(ANDROID_LOG_INFO, "fm573-out", buf + start);
                if (s_con_file) { fputs(buf + start, s_con_file); fputc('\n', s_con_file); fflush(s_con_file); }
                start = i + 1;
            }
        }
        memmove(buf, buf + start, len - start);
        len -= start;
        if (len >= sizeof buf - 1) len = 0;
    }
    return NULL;
}

static void android_console_start(const char *dir) {
    if (dir && *dir) {
        char path[1024];
        snprintf(path, sizeof path, "%s/console_last.txt", dir);
        s_con_file = fopen(path, "w");
        if (!s_con_file) __android_log_print(ANDROID_LOG_WARN, "fm573-out", "cannot write %s", path);
    }
    if (pipe(s_con_pipe) != 0) return;
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    dup2(s_con_pipe[1], 1);
    dup2(s_con_pipe[1], 2);
    pthread_t th;
    if (pthread_create(&th, NULL, android_console_thread, NULL) == 0) pthread_detach(th);
    __android_log_write(ANDROID_LOG_INFO, "fm573-out", "console to logcat started");
}
#endif

PSX_MOD_CONSTRUCTOR(fm_board_register) {
#if defined(__ANDROID__)
    /* Android has no console: the runtime's output goes to
     * $FM573_LOG_DIR/console_last.txt (the APK sets it before loading us). */
    {
        android_console_start(getenv("FM573_LOG_DIR"));
        /* The working directory is / (read-only); the runtime writes small
         * files (heartbeat, memory cards, keybinds) beside it. */
        const char *u = getenv("FM573_USER");
        if (u && *u && chdir(u) != 0) printf("[fm573] cannot chdir to %s\n", u);
    }
#endif
    (void)psx_mod_register_activation_plugin("fm.marquee", marquee_activate);
    {
        const char *dir = getenv("FM573_DATA");
        if (!dir || !*dir) dir = FM573_DATA_DIR;
        snprintf(s_board_media_path, sizeof s_board_media_path, "%s/main_flash.bin", dir);
        psx_mod_register_board_media(s_board_media_path, board_media_check);
    }
    static const psx_exp1_device dev = { board_read, board_write, NULL };
    psx_exp1_register(&dev);
    psx_mod_register_command("fm573", fm_command);
    sio1_set_board_status(0x0085u);
}
