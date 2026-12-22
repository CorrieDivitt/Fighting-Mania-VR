/* fm_launcher.cpp - the player's launcher for the PC build (launcher step 2: settings page + anime-style window).
 *
 * One window, a portable layout in the launcher's own folder (<root>), the same as the proven release test:
 *   <root>\FightingManiaVR.exe  PunchMania2VR.exe  FightingManiaVR-Launcher.exe  (+ libc++/libunwind if needed)
 *   <root>\assets\   <root>\data\ (FM)   <root>\data_pm2\ (PM2)   <root>\user\   <root>\logs\
 *   <root>\launcher_assets\  (the UI fonts + their licence)
 * It: picks the player's MAME folder, runs the setup checks/extraction (fm_setup_core.cpp, in this process) for
 * Fighting Mania and, if the files are there, Punch Mania 2; writes the two <exe>.game.toml; keeps the memory
 * cards off (settings.toml [memcard]) with save states in <root>\user\saves; starts the game exe with the
 * environment of play_release_test.bat (flat or VR) plus the player's chosen settings (launcher.ini, set in the
 * window; "Game default" = the variable is not set), captures its console to <root>\logs, and runs the
 * VR pause-menu "switch game" loop (FM573_SWITCH_FILE + ".go").
 *
 * Window: SDL3 + Dear ImGui (OpenGL 3.2 core). Everything on screen is drawn here with ImDrawList (shapes, patterns,
 * text); nothing from any game or show is shipped.
 * Fonts: Lato (SIL OFL 1.1), launcher_assets\.
 *
 * Command line (developer):
 *   --selftest <mame folder>      headless: setup + tomls + one non-default setting + Fighting Mania flat for 20 s;
 *                                 log in <root>\logs\launcher_selftest.txt
 *   --screenshot <png> [W H] [--flat] [--scroll N] [--demo-ready]
 *                                 render one frame of the window with demo data to a PNG (no files touched)
 */
#include "fm_setup_core.h"
#include "tinyfiledialogs.h"

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_opengl3.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <windows.h>
#include <shellapi.h>
#include "fm_pick_folder.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

/* ============================================================ state ============================================================ */
static fs::path g_root;
static fs::path g_mame;
static bool g_vr = true;
static std::atomic<bool> g_ready[2];
static std::string g_short[2] = { "not checked", "not checked" };
static std::string g_details;
static std::string g_msg;
static std::mutex g_mu;                       /* guards g_short, g_details, g_msg */
static std::atomic<bool> g_busy(false);       /* setup or a game is running */
static std::atomic<bool> g_busy_game(false);  /* a game is running (the window is minimised) */
static std::atomic<bool> g_game_done(false);  /* a game thread ended: restore the window */
static bool g_selftest = false;
static bool g_writable = true;
static std::string g_not_writable;
static std::wstring g_last_console;

/* ---- helpers ---- */
static std::wstring W(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
static std::string U(const std::wstring &w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}
static std::string P(const fs::path &p) { return U(p.wstring()); }

static void logf(const char *fmt, ...) {
    char buf[2048];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    std::error_code ec;
    fs::create_directories(g_root / "logs", ec);
    std::ofstream f(g_root / "logs" / (g_selftest ? "launcher_selftest.txt" : "launcher.txt"), std::ios::app | std::ios::binary);
    SYSTEMTIME t; GetLocalTime(&t);
    char ts[32]; snprintf(ts, sizeof ts, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    f << ts << buf << "\r\n";
}
static std::string read_file_bin(const std::wstring &p) {
    std::ifstream f(fs::path(p), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static void set_msg(const std::string &s) { std::lock_guard<std::mutex> l(g_mu); g_msg = s; }

static fs::path data_dir(int g) { return g_root / (g ? "data_pm2" : "data"); }
static const char *exe_name(int g) { return g ? "PunchMania2VR.exe" : "FightingManiaVR.exe"; }
static const char *tag(int g) { return g ? "pm2" : "fm"; }

static bool write_text(const fs::path &p, const std::string &s) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << s;
    return (bool)f;
}

/* Can we write beside the exes? (Program Files would say no.) */
static bool root_writable(std::string &why) {
    std::error_code ec;
    fs::create_directories(g_root / "logs", ec);
    fs::create_directories(g_root / "user", ec);
    fs::path t = g_root / "logs" / "write_test.tmp";
    if (!write_text(t, "x")) {
        why = "This folder is not writable: " + P(g_root) + "\nMove the game folder somewhere you can write (for example your Documents or a drive root), not Program Files.";
        return false;
    }
    fs::remove(t, ec);
    return true;
}

/* game.toml per exe, beside the exe: the same text stage_release_test.bat writes */
static bool write_game_toml(int g) {
    std::string s;
    if (!g) s =
        "[game]\nname = \"Fighting Mania\"\nid = \"GQ918-EAA\"\nexe = \"data/GQ918_EAA_main.exe\"\n"
        "load_address = \"0x80010000\"\nentry_pc = \"0x8002CCFC\"\ntext_size = \"0x0016B000\"\nboot = \"board\"\n"
        "[recompiler]\nseeds = \"seeds.txt\"\nout_stem = \"fghtmn\"\nout_dir = \"generated\"\n"
        "[runtime]\ndebug_port = 4370\nwindow_title = \"Fighting Mania VR\"\n"
        "[controller]\nmultitap_analog = true\n";
    else s =
        "[game]\nname = \"Punch Mania 2\"\nid = \"GQA09-JAA\"\nexe = \"data_pm2/GQA09_JAA_main.exe\"\n"
        "load_address = \"0x80010000\"\nentry_pc = \"0x80010008\"\ntext_size = \"0x00130800\"\nboot = \"board\"\n"
        "[recompiler]\nseeds = \"seeds.txt\"\nout_stem = \"pnchmn2\"\nout_dir = \"generated\"\n"
        "[runtime]\ndebug_port = 4371\nwindow_title = \"Punch Mania 2 VR\"\n";
    return write_text(g_root / (g ? "PunchMania2VR.game.toml" : "FightingManiaVR.game.toml"), s);
}

/* Memory cards off. The game reads <exe folder>\settings.toml even under --no-launcher (main.cpp:19994, applied
 * 20182-20183 as enable1/enable2). Keep every other section of an existing file; replace only [memcard]. */
static bool write_settings_toml() {
    fs::path p = g_root / "settings.toml";
    std::string old;
    { std::ifstream f(p, std::ios::binary); if (f) old.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); }
    std::string out;
    if (old.empty()) out = "settings_format = 2\n";
    else {
        std::istringstream in(old);
        std::string line; bool skip = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t a = line.find_first_not_of(" \t");
            if (a != std::string::npos && line[a] == '[') skip = line.compare(a, 9, "[memcard]") == 0;
            if (!skip) out += line + "\n";
        }
    }
    out += "\n[memcard]\nenable1 = false\nenable2 = false\n";
    return write_text(p, out);
}

/* ============================================================ settings (step 2) ============================================================
 * Each setting maps to one environment variable of the game exe (names and values checked in port\fm_*.c and the
 * fork's main.cpp / gpu_gl_renderer.c). Option 0 is always "Game default": the variable is NOT set (and removed from
 * the environment the launcher inherited), so nothing changes unless the player picks a value. */
struct Opt { const char *text, *val; };
struct Setting {
    const char *id, *label, *hint, *env;
    int group;          /* 0 display, 1 game, 2 player */
    bool vrOnly;
    bool file;          /* marquee image: a path, not a list */
    std::vector<Opt> opts;
    int sel;
    std::string path;   /* file settings */
};
static std::vector<Setting> g_set;
static const char *k_group[3] = { "DISPLAY", "GAME", "PLAYER" };

/* "VR runtime": the OpenXR runtimes Windows lists (HKLM\SOFTWARE\Khronos\OpenXR\1\AvailableRuntimes: value name = manifest
 * path, DWORD 0 = enabled). The value stored is the manifest path, which the game gets as XR_RUNTIME_JSON. "System default"
 * (option 0) never sets it. */
static std::string manifest_runtime_name(const fs::path &mf) {
    std::ifstream f(mf, std::ios::binary);
    std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    size_t r = t.find("\"runtime\"");
    if (r == std::string::npos) return "";
    size_t n = t.find("\"name\"", r);
    if (n == std::string::npos) return "";
    size_t c = t.find(':', n + 6), q1 = c == std::string::npos ? c : t.find('"', c + 1);
    size_t q2 = q1 == std::string::npos ? q1 : t.find('"', q1 + 1);
    return q2 == std::string::npos ? "" : t.substr(q1 + 1, q2 - q1 - 1);
}
static std::string registry_string(HKEY k, const wchar_t *name) {
    wchar_t buf[2048]; DWORD sz = sizeof buf - 2, type = 0;
    if (RegQueryValueExW(k, name, NULL, &type, (LPBYTE)buf, &sz) != ERROR_SUCCESS || type != REG_SZ) return "";
    buf[sz / 2] = 0;
    return U(buf);
}
static std::vector<Opt> vr_runtime_opts(const Opt &D) {
    static std::deque<std::string> store;     /* stable storage for the option texts */
    store.clear();
    std::vector<Opt> o = { { "System default", "" } };
    (void)D;
    HKEY k = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", 0, KEY_READ | KEY_WOW64_64KEY, &k) != ERROR_SUCCESS) { logf("VR runtime: no OpenXR key in the registry"); return o; }
    std::string active = registry_string(k, L"ActiveRuntime");
    HKEY a = NULL;
    if (RegOpenKeyExW(k, L"AvailableRuntimes", 0, KEY_READ | KEY_WOW64_64KEY, &a) == ERROR_SUCCESS) {
        for (DWORD i = 0;; i++) {
            wchar_t nm[2048]; DWORD nl = 2048, type = 0, data = 0, ds = sizeof data;
            LONG rc = RegEnumValueW(a, i, nm, &nl, NULL, &type, (LPBYTE)&data, &ds);
            if (rc == ERROR_NO_MORE_ITEMS) break;
            if (rc != ERROR_SUCCESS && rc != ERROR_MORE_DATA) continue;
            if (type == REG_DWORD && data != 0) continue;           /* disabled */
            std::error_code ec;
            fs::path mf(nm);
            if (!fs::exists(mf, ec)) continue;
            std::string path = U(mf.wstring()), label = manifest_runtime_name(mf);
            if (label.empty()) label = U(mf.filename().wstring());
            if (!active.empty() && _stricmp(active.c_str(), path.c_str()) == 0) label += " (system default)";
            store.push_back(label); store.push_back(path);
            o.push_back({ store[store.size() - 2].c_str(), store.back().c_str() });
        }
        RegCloseKey(a);
    }
    RegCloseKey(k);
    return o;
}

static void build_settings() {
    const Opt D = { "Game default", "" }, On = { "On", "1" }, Off = { "Off", "0" };
    std::vector<Opt> heights = { D };
    static std::vector<std::string> htxt;       /* storage for the generated labels */
    htxt.clear(); htxt.reserve(40);
    for (int cm = 140; cm <= 210; cm += 5) {
        char a[16], b[16];
        snprintf(a, sizeof a, "%d.%02d m", cm / 100, cm % 100);
        snprintf(b, sizeof b, "%d.%02d", cm / 100, cm % 100);
        htxt.push_back(a); htxt.push_back(b);
    }
    for (size_t i = 0; i < htxt.size(); i += 2) heights.push_back({ htxt[i].c_str(), htxt[i + 1].c_str() });
    std::vector<Opt> xrOpts = vr_runtime_opts(D);
    g_set = {
        { "hz", "Refresh rate", "Headset refresh rate to ask for at start. The headset must offer it (Quest 3: 72, 80, 90, 120). Replaces the in-game menu choice.",
          "FM573_VR_HZ", 0, true, false, { D, { "72 Hz", "72" }, { "80 Hz", "80" }, { "90 Hz", "90" }, { "120 Hz", "120" } }, 0, "" },
        { "res", "Resolution", "Height of the game's picture before it is drawn to the screen or headset. VR starts at 480 lines when this is left on default.",
          "PSX_INTERNAL_RESOLUTION", 0, false, false, { D, { "Native", "native" }, { "480 lines", "480" }, { "720p", "720p" }, { "1080p", "1080p" }, { "1440p", "1440p" }, { "4K", "4k" } }, 0, "" },
        { "ss", "Supersampling", "Draws the picture larger and shrinks it for smoother edges. Costs graphics power. VR starts at 2x when left on default.",
          "PSX_SUPERSAMPLE", 0, false, false, { D, { "1x", "1" }, { "1.5x", "1.5" }, { "2x", "2" }, { "3x", "3" }, { "4x", "4" } }, 0, "" },
        { "dyn", "Dynamic resolution", "Lowers the picture size for a moment when your graphics card falls behind, to hold the frame rate. VR only.",
          "FM573_VR_DYNRES", 0, true, false, { D, On, Off }, 0, "" },
        { "vsync", "Mirror window vsync", "The desktop mirror of the headset picture waits for your monitor. Game default: on. VR only.",
          "PSX_OPENXR_MIRROR_VSYNC", 0, true, false, { D, On, Off }, 0, "" },
        { "xr", "VR runtime", "Which OpenXR runtime the game uses. System default: whatever Windows has chosen (the game is not told). Pick SteamVR here if Windows points at another one, such as Virtual Desktop, and the game starts flat. VR only.",
          "XR_RUNTIME_JSON", 0, true, false, xrOpts, 0, "" },
        { "free", "Free play", "No coins needed. Game default: on. Works in Fighting Mania and Punch Mania 2.",
          "FM573_FREE_PLAY", 1, false, false, { D, On, Off }, 0, "" },
        { "skip", "Skip warning screens", "Start skips the copyright and safety pages. Game default: on. Fighting Mania only (no effect in Punch Mania 2).",
          "FM573_SKIP_WARNINGS", 1, false, false, { D, On, Off }, 0, "" },
        { "fast", "Fast boot", "Runs the machine's start-up checks at high speed. Game default: on. Works in both games (Punch Mania 2 checks more memory, so it runs longer).",
          "FM573_FAST_BOOT", 1, false, false, { D, On, Off }, 0, "" },
        { "mq", "Marquee image", "A picture for the sign above the cabinet: PNG, JPEG or WebP, cropped to fit. VR only.",
          "FM573_VR_TOPPER_IMAGE", 1, true, true, { D }, 0, "" },
        { "height", "Eye height", "Your eye height when standing, in metres. Game default: 1.65 m. Replaces the in-game menu choice. VR only.",
          "FM573_VR_HEIGHT", 2, true, false, heights, 0, "" },
        { "floor", "Floor from headset", "Stand the cabinet on the floor level your headset reports instead of the eye-height estimate. Game default: off. VR only.",
          "FM573_VR_HEADSET_FLOOR", 2, true, false, { D, On, Off }, 0, "" },
        { "gloves", "Gloves", "Red gloves instead of the machine's black ones. VR only.",
          "FM573_VR_GLOVES", 2, true, false, { D, { "Red", "red" } }, 0, "" },
    };
}
static Setting *find_set(const char *id) { for (auto &s : g_set) if (!strcmp(s.id, id)) return &s; return nullptr; }
static void select_by_value(Setting &s, const std::string &v) {
    s.sel = 0;
    if (s.file) { s.path = v; s.sel = v.empty() ? 0 : 1; return; }
    for (size_t i = 1; i < s.opts.size(); i++) if (v == s.opts[i].val) { s.sel = (int)i; break; }
}
static std::string value_of(const Setting &s) {
    if (s.file) return s.path;
    return s.sel > 0 ? s.opts[s.sel].val : "";
}

/* ---- remembered choices: <root>\launcher.ini ---- */
static void load_ini() {
    std::ifstream f(g_root / "launcher.ini", std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("mame=", 0) == 0) g_mame = fs::path(W(line.substr(5)));
        else if (line.rfind("vr=", 0) == 0) g_vr = line.substr(3) != "0";
        else if (line.rfind("set.", 0) == 0) {
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            if (Setting *s = find_set(line.substr(4, eq - 4).c_str())) {
                select_by_value(*s, line.substr(eq + 1));
                if (!strcmp(s->id, "xr") && s->sel == 0 && eq + 1 < line.size())
                    logf("VR runtime: saved choice is not available any more (%s); using System default", line.substr(eq + 1).c_str());
            }
        }
    }
}
static void save_ini() {
    if (g_selftest) return;
    std::string o = "mame=" + P(g_mame) + "\nvr=" + (g_vr ? "1" : "0") + "\n";
    for (auto &s : g_set) { std::string v = value_of(s); if (!v.empty()) o += std::string("set.") + s.id + "=" + v + "\n"; }
    write_text(g_root / "launcher.ini", o);
}

/* ============================================================ setup (worker thread) ============================================================ */
static void apply_result(int g, const fmsetup::Result &r, bool wasPresent) {
    bool ready = r.rc == 0;
    std::string sh;
    if (r.rc == 0) sh = "Ready";
    else if (!wasPresent) sh = std::string("not found in this folder (") + fmsetup::info(g).zip + ")";
    else sh = "missing or wrong files, see below";
    if (r.rc == 0 && !write_game_toml(g)) { ready = false; sh = "cannot write the game.toml"; }
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_short[g] = sh;
        if (r.rc != 0 && !r.problems.empty()) {
            std::string p = r.problems;
            p.erase(std::remove(p.begin(), p.end(), '\r'), p.end());
            g_details += std::string(fmsetup::info(g).title) + ":\n" + p + "\n";
        }
    }
    g_ready[g] = ready;
    logf("%s: rc=%d %s", tag(g), r.rc, sh.c_str());
    if (r.rc) logf("%s", r.problems.c_str());
}

static void do_setup(bool extract) {
    { std::lock_guard<std::mutex> l(g_mu); g_details.clear(); }
    for (int g = 0; g < 2; g++) {
        if (!extract) {
            fmsetup::Result r = fmsetup::check(g, data_dir(g));
            g_ready[g] = r.rc == 0;
            { std::lock_guard<std::mutex> l(g_mu); g_short[g] = r.rc == 0 ? "Ready" : "not set up yet"; }
            if (r.rc == 0) write_game_toml(g);
            continue;
        }
        bool pres = fmsetup::present(g, g_mame);
        if (!pres) {
            fmsetup::Result r = fmsetup::check(g, data_dir(g));   /* an earlier setup may still be good */
            if (r.rc == 0) { g_ready[g] = true; { std::lock_guard<std::mutex> l(g_mu); g_short[g] = "Ready (set up earlier)"; } write_game_toml(g); continue; }
            fmsetup::Result n; n.rc = 1;
            apply_result(g, n, false);
            continue;
        }
        fmsetup::Result r = fmsetup::run(g, g_mame, data_dir(g));
        apply_result(g, r, true);
    }
}
static DWORD WINAPI setup_thread(LPVOID extract) {
    do_setup(extract != NULL);
    g_busy = false;
    set_msg((g_ready[0] || g_ready[1]) ? "Done. Pick VR or flat, adjust the settings if you like, and press PLAY." : "Setup did not finish; see the list on the left.");
    return 0;
}

/* ============================================================ running a game ============================================================ */
static std::map<std::wstring, std::wstring> current_env() {
    std::map<std::wstring, std::wstring> m;   /* names compared as given: Windows names are case-insensitive, keep upper */
    LPWCH e = GetEnvironmentStringsW();
    for (LPWCH p = e; *p; p += wcslen(p) + 1) {
        std::wstring s = p;
        size_t eq = s.find(L'=', 1);
        if (eq == std::wstring::npos) continue;
        std::wstring k = s.substr(0, eq);
        for (auto &c : k) c = (wchar_t)towupper(c);
        m[k] = s.substr(eq + 1);
    }
    FreeEnvironmentStringsW(e);
    return m;
}

/* Start one game exe like play_release_test.bat and wait for it. Returns the exit code, -1 = could not start. */
static int run_game_once(int g, bool vr, DWORD killAfterMs) {
    fs::path user = g_root / "user", logs = g_root / "logs", saves = user / "saves";
    std::error_code ec;
    fs::create_directories(saves, ec);
    fs::create_directories(logs, ec);
    write_game_toml(g);
    if (!write_settings_toml()) logf("WARNING: cannot write settings.toml");

    auto env = current_env();
    env.erase(L"FM573_VR_BENCH");
    /* settings the launcher owns: start from "not set", whatever the launcher itself inherited */
    for (auto &s : g_set) if (strcmp(s.id, "xr")) env.erase(W(s.env));   /* "VR runtime" (XR_RUNTIME_JSON) stays as inherited unless a runtime is chosen */
    env[L"FM573_SWITCH_FILE"] = (user / "game_choice.txt").wstring();
    env[L"FM573_ASSETS"] = (g_root / "assets").wstring();
    env[L"FM573_USER"] = user.wstring();
    env[L"FM573_LOG_DIR"] = logs.wstring();
    env[L"FM573_DATA"] = data_dir(g).wstring();
    if (vr) {   /* the proven VR start values of play_release_test.bat; a chosen setting below replaces them */
        env[L"PSX_OPENXR_ENABLE"] = L"1"; env[L"FM573_VR"] = L"1";
        env[L"PSX_INTERNAL_RESOLUTION"] = L"480"; env[L"PSX_SUPERSAMPLE"] = L"2"; env[L"PSX_HOST_SAMPLER"] = L"0";
    } else env.erase(L"FM573_VR");
    for (auto &s : g_set) {
        std::string v = value_of(s);
        if (v.empty() || (s.vrOnly && !vr)) continue;
        if (s.file) {
            std::error_code e2;
            if (!fs::exists(fs::path(W(v)), e2)) { logf("setting %s: file not found, ignored: %s", s.id, v.c_str()); continue; }
        }
        if (!strcmp(s.id, "xr")) {
            std::error_code e2;
            if (!fs::exists(fs::path(W(v)), e2)) { logf("VR runtime: %s no longer exists; using System default", v.c_str()); continue; }
        }
        env[W(s.env)] = W(v);
        logf("setting %s=%s", s.env, v.c_str());
    }
    if (vr) {
        auto it = env.find(L"XR_RUNTIME_JSON");
        Setting *xs = find_set("xr");
        bool chosen = xs && it != env.end() && !value_of(*xs).empty() && it->second == W(value_of(*xs));
        if (!chosen) logf("VR runtime: System default (XR_RUNTIME_JSON %s)", it == env.end() ? "not set" : ("inherited: " + U(it->second)).c_str());
        else logf("VR runtime: chosen %s", U(it->second).c_str());
    }
    std::wstring block;
    for (auto &kv : env) { block += kv.first + L"=" + kv.second; block.push_back(0); }
    block.push_back(0);

    SYSTEMTIME t; GetLocalTime(&t);
    char stamp[16]; snprintf(stamp, sizeof stamp, "%02d%02d%02d", t.wHour, t.wMinute, t.wSecond);
    fs::path con = logs / (std::string("console_") + tag(g) + "_" + stamp + ".txt");
    g_last_console = con.wstring();

    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE hout = CreateFileW(con.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    HANDLE hin = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    if (hout == INVALID_HANDLE_VALUE) { logf("cannot create %s", P(con).c_str()); return -1; }

    fs::path exe = g_root / exe_name(g);
    std::wstring cmd = L"\"" + exe.wstring() + L"\" --bios \"" + (data_dir(g) / "700b01.22g").wstring() +
        L"\" --game \"" + (g_root / (g ? "PunchMania2VR.game.toml" : "FightingManiaVR.game.toml")).wstring() +
        L"\" --renderer opengl --no-launcher --memcard-dir \"" + saves.wstring() + L"\"";
    STARTUPINFOW si = {}; si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hout; si.hStdError = hout; si.hStdInput = hin;
    PROCESS_INFORMATION pi = {};
    logf("start %s (%s) console=%s", tag(g), vr ? "VR" : "flat", P(con).c_str());
    BOOL ok = CreateProcessW(exe.c_str(), &cmd[0], NULL, NULL, TRUE, CREATE_UNICODE_ENVIRONMENT,
                             (LPVOID)block.data(), g_root.c_str(), &si, &pi);
    DWORD err = GetLastError();
    CloseHandle(hout); if (hin != INVALID_HANDLE_VALUE) CloseHandle(hin);
    if (!ok) { logf("CreateProcess failed (%lu) for %s", err, P(exe).c_str()); return -1; }
    DWORD w = WaitForSingleObject(pi.hProcess, killAfterMs ? killAfterMs : INFINITE);
    if (w == WAIT_TIMEOUT) { logf("selftest: stopping %s after %lu ms", tag(g), killAfterMs); TerminateProcess(pi.hProcess, 0); WaitForSingleObject(pi.hProcess, 5000); }
    DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    logf("%s exited, code %lu", tag(g), code);
    return (int)code;
}

/* the .go switch loop of play_release_test.bat */
static DWORD WINAPI game_thread(LPVOID start) {
    int g = (int)(INT_PTR)start;
    fs::path sw = g_root / "user" / "game_choice.txt";
    fs::path go = g_root / "user" / "game_choice.txt.go";
    std::error_code ec;
    for (;;) {
        { std::ofstream f(sw, std::ios::binary | std::ios::trunc); f << (g ? "pm2" : "fm") << "\r\n"; }
        fs::remove(go, ec);
        int code = run_game_once(g, g_vr, 0);
        if (code < 0) break;
        if (!fs::exists(go, ec)) break;
        logf("switching games");
        Sleep(2000);
        std::ifstream f(sw); std::string s; f >> s;
        int ng = (s == "pm2") ? 1 : 0;
        if (!g_ready[ng]) { logf("switch target not ready"); break; }
        g = ng;
    }
    g_busy = false; g_busy_game = false;
    set_msg("The game closed. Console logs are in " + P(g_root / "logs"));
    g_game_done = true;
    return 0;
}

/* "Reset VR options": user\vr_settings.txt -> vr_settings.bak.txt (an older .bak is replaced) */
static std::string reset_vr_options() {
    fs::path a = g_root / "user" / "vr_settings.txt", b = g_root / "user" / "vr_settings.bak.txt";
    std::error_code ec;
    if (!fs::exists(a, ec)) return "No saved VR options found: nothing to reset.";
    fs::remove(b, ec);
    fs::rename(a, b, ec);
    if (ec) { logf("reset VR options failed: %s", ec.message().c_str()); return "Could not rename vr_settings.txt: " + ec.message(); }
    logf("reset VR options: vr_settings.txt -> vr_settings.bak.txt");
    return "VR options reset. The old file is kept as user\\vr_settings.bak.txt.";
}

/* ============================================================ drawing: palette, shapes ============================================================ */
static ImU32 C(unsigned rgb, int a = 255) { return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, a); }
static const unsigned INK = 0x120c0a, CRIM = 0xd42a1e, CRIM2 = 0xb3161b, DEEP = 0x8a1e12, SUNSET = 0xc0391b, SUNC = 0xf2a33a,
                      GOLD = 0xffd24a, BONE = 0xfff1d6, BONE2 = 0xe8dcc6, GREEN = 0x9fcf7a, PANEL = 0x1b110e, PANEL2 = 0x261612;

static ImFont *F_reg, *F_bold, *F_disp;
static float g_dpi = 1.0f;

static float hash01(int n) {
    unsigned x = (unsigned)n * 747796405u + 2891336453u;
    x = ((x >> ((x >> 28) + 4)) ^ x) * 277803737u;
    x = (x >> 22) ^ x;
    return (x & 0xffffff) / 16777215.0f;
}
static ImVec2 operator+(ImVec2 a, ImVec2 b) { return ImVec2(a.x + b.x, a.y + b.y); }
static ImVec2 operator-(ImVec2 a, ImVec2 b) { return ImVec2(a.x - b.x, a.y - b.y); }

static ImFont *pick_font(bool bold, float px) { return px > 36.0f * g_dpi ? F_disp : (bold ? F_bold : F_reg); }
static ImVec2 tsize(bool bold, float px, const char *s, float wrap = 0.f) { return pick_font(bold, px)->CalcTextSizeA(px, FLT_MAX, wrap, s); }
static void txt(ImDrawList *dl, bool bold, float px, ImVec2 p, ImU32 col, const char *s, float wrap = 0.f) {
    dl->AddText(pick_font(bold, px), px, p, col, s, nullptr, wrap);
}
static void txt_sp(ImDrawList *dl, bool bold, float px, ImVec2 p, ImU32 col, const char *s, float spacing) {   /* spaced letters */
    for (const char *c = s; *c; c++) {
        char one[2] = { *c, 0 };
        txt(dl, bold, px, p, col, one);
        p.x += tsize(bold, px, one).x + spacing;
    }
}
static float width_sp(bool bold, float px, const char *s, float spacing) {
    float w = 0; for (const char *c = s; *c; c++) { char one[2] = { *c, 0 }; w += tsize(bold, px, one).x + spacing; } return w;
}
/* slanted text: shear the vertices of the glyphs just added about the baseline */
static void txt_slant(ImDrawList *dl, bool bold, float px, ImVec2 p, ImU32 col, const char *s, float slant) {
    int v0 = dl->VtxBuffer.Size;
    txt(dl, bold, px, p, col, s);
    float base = p.y + px * 0.85f;
    for (int i = v0; i < dl->VtxBuffer.Size; i++) dl->VtxBuffer[i].pos.x += (base - dl->VtxBuffer[i].pos.y) * slant;
}
/* heavy comic lettering: shadow, thick ink outline, fill (faux bold by two nudged copies) */
static void txt_title(ImDrawList *dl, float px, ImVec2 p, ImU32 fill, ImU32 shadow, const char *s, float slant) {
    float o = px * 0.055f;
    txt_slant(dl, true, px, ImVec2(p.x + px * 0.07f, p.y + px * 0.07f), shadow, s, slant);
    for (int i = 0; i < 12; i++) {
        float a = i * 6.2831853f / 12.0f;
        txt_slant(dl, true, px, ImVec2(p.x + cosf(a) * o, p.y + sinf(a) * o), C(INK), s, slant);
    }
    txt_slant(dl, true, px, ImVec2(p.x - px * 0.012f, p.y), fill, s, slant);
    txt_slant(dl, true, px, ImVec2(p.x + px * 0.012f, p.y), fill, s, slant);
}
static void fit_tail(bool bold, float px, std::string &s, float maxw) {   /* keep the end of a long path: "...tail" */
    if (tsize(bold, px, s.c_str()).x <= maxw) return;
    while (s.size() > 4 && tsize(bold, px, ("..." + s).c_str()).x > maxw) s.erase(0, 1);
    s = "..." + s;
}
static void para(ImDrawList *dl, ImVec2 p, float sk, float w, float h, ImU32 fill, ImU32 line, float lw) {   /* parallelogram */
    ImVec2 pts[4] = { ImVec2(p.x + sk, p.y), ImVec2(p.x + w, p.y), ImVec2(p.x + w - sk, p.y + h), ImVec2(p.x, p.y + h) };
    if (fill >> 24) dl->AddConvexPolyFilled(pts, 4, fill);
    if (lw > 0) dl->AddPolyline(pts, 4, line, ImDrawFlags_Closed, lw);
}
static void chamfer(ImDrawList *dl, ImVec2 a, ImVec2 b, float c, ImU32 fill, ImU32 line, float lw) {   /* box with cut corners */
    ImVec2 pts[8] = { ImVec2(a.x + c, a.y), ImVec2(b.x - c, a.y), ImVec2(b.x, a.y + c), ImVec2(b.x, b.y - c),
                      ImVec2(b.x - c, b.y), ImVec2(a.x + c, b.y), ImVec2(a.x, b.y - c), ImVec2(a.x, a.y + c) };
    if (fill >> 24) dl->AddConvexPolyFilled(pts, 8, fill);
    if (lw > 0) dl->AddPolyline(pts, 8, line, ImDrawFlags_Closed, lw);
}
static void star_pts(std::vector<ImVec2> &v, ImVec2 c, float R, int spikes, float inner, float rot, int seed) {
    v.clear();
    for (int i = 0; i < spikes * 2; i++) {
        float a = rot + i * 3.14159265f / spikes;
        float r = (i & 1) ? R * inner * (0.92f + 0.16f * hash01(seed + i * 7)) : R * (0.86f + 0.14f * hash01(seed + i * 13 + 3));
        v.push_back(ImVec2(c.x + cosf(a) * r, c.y + sinf(a) * r));
    }
}
static void star_fill(ImDrawList *dl, const std::vector<ImVec2> &v, ImVec2 c, ImU32 col) {   /* concave: fan from the centre */
    for (size_t i = 0; i < v.size(); i++) dl->AddTriangleFilled(c, v[i], v[(i + 1) % v.size()], col);
}
static void halftone(ImDrawList *dl, ImVec2 a, ImVec2 b, float step, float rmax, ImU32 col, ImVec2 focus, float reach) {
    int row = 0;
    for (float y = a.y; y < b.y; y += step * 0.866f, row++) {
        for (float x = a.x + ((row & 1) ? step * 0.5f : 0.f); x < b.x; x += step) {
            float d = sqrtf((x - focus.x) * (x - focus.x) + (y - focus.y) * (y - focus.y)) / reach;
            if (d > 1.f) d = 1.f;
            float r = rmax * d * d;
            if (r > 0.6f) dl->AddCircleFilled(ImVec2(x, y), r, col, 8);
        }
    }
}

/* ============================================================ the UI ============================================================ */
struct Ui {
    bool shot = false;            /* screenshot mode: demo data, no clicks */
    float shot_scroll = 0;
    bool modal = false;           /* confirm "reset VR options" */
    bool open_modal = false;
    float t = 0;                  /* seconds, for the busy spinner */
} ui;

static float g_u = 1.f;           /* layout scale (1 = the 1100 / 760 design width at 100% DPI) */

static bool hover_hand() { if (ImGui::IsItemHovered()) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); return true; } return false; }

/* a skewed push button; returns true on click */
static bool button(const char *id, ImDrawList *dl, ImVec2 p, float w, float h, const char *label, int kind, bool enabled, float px) {
    ImGui::SetCursorScreenPos(p);
    ImGui::InvisibleButton(id, ImVec2(w, h));
    bool hov = enabled && !ui.modal && hover_hand();
    bool clicked = enabled && !ui.modal && !ui.shot && ImGui::IsItemClicked(0);
    unsigned fill = kind == 1 ? GOLD : (kind == 2 ? DEEP : CRIM);
    if (!enabled) fill = 0x3a2b26;
    if (hov) fill = kind == 1 ? 0xffe27a : (kind == 2 ? CRIM2 : 0xe8382b);
    float sk = h * 0.22f;
    para(dl, ImVec2(p.x + g_u * 2.5f, p.y + g_u * 2.5f), sk, w, h, C(INK), 0, 0);
    para(dl, p, sk, w, h, C(fill), C(INK), g_u * 2.5f);
    para(dl, ImVec2(p.x + g_u * 1.5f, p.y + g_u * 1.5f), sk, w - g_u * 3, h - g_u * 3, 0, C(0xffffff, enabled ? 40 : 10), g_u * 1.0f);
    ImVec2 ts = tsize(true, px, label);
    txt(dl, true, px, ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), C(!enabled ? 0x7a665c : (kind == 1 ? INK : BONE)), label);
    return clicked;
}

/* the impact-burst PLAY button */
static bool burst_button(const char *id, ImDrawList *dl, ImVec2 c, float R, bool enabled, bool busy, int seed) {
    ImGui::SetCursorScreenPos(ImVec2(c.x - R, c.y - R));
    ImGui::InvisibleButton(id, ImVec2(R * 2, R * 2));
    ImVec2 m = ImGui::GetIO().MousePos;
    bool inside = (m.x - c.x) * (m.x - c.x) + (m.y - c.y) * (m.y - c.y) <= R * R * 0.85f;
    bool hov = enabled && !ui.modal && ImGui::IsItemHovered() && inside;
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    bool clicked = enabled && !ui.modal && !ui.shot && ImGui::IsItemClicked(0) && inside;
    float grow = hov ? 1.06f : 1.0f;
    float r = R * grow;
    static std::vector<ImVec2> v;
    star_pts(v, ImVec2(c.x + g_u * 3.f, c.y + g_u * 3.5f), r, 13, 0.62f, -0.12f, seed);   /* shadow */
    star_fill(dl, v, ImVec2(c.x + g_u * 3.f, c.y + g_u * 3.5f), C(INK, 200));
    star_pts(v, c, r, 13, 0.62f, -0.12f, seed);
    unsigned f1 = enabled ? CRIM2 : 0x3a2b26, f2 = enabled ? (hov ? 0xee4030 : CRIM) : 0x4a3a33;
    star_fill(dl, v, c, C(f1));
    dl->AddPolyline(v.data(), (int)v.size(), C(INK), ImDrawFlags_Closed, g_u * 3.5f);
    star_pts(v, c, r * 0.80f, 13, 0.62f, -0.12f, seed);
    star_fill(dl, v, c, C(f2));
    if (enabled) dl->AddCircle(c, r * 0.5f, C(GOLD, 70), 24, g_u * 1.2f);
    const char *label = "PLAY";
    float px = r * 0.50f;
    ImVec2 ts = tsize(true, px, label);
    ImVec2 tp(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f);
    if (enabled) txt_title(dl, px, tp, C(BONE), C(DEEP), label, 0.18f);
    else txt_slant(dl, true, px, tp, C(0x7a665c), label, 0.18f);
    (void)busy;
    return clicked;
}

/* the choice pill: < value >, returns -1 / +1 / 0 */
static int pill(const char *id, ImDrawList *dl, ImVec2 p, float w, float h, const char *text, bool nondefault, bool enabled, float px) {
    ImGui::SetCursorScreenPos(p);
    ImGui::InvisibleButton(id, ImVec2(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hov = enabled && !ui.modal && hover_hand();
    int r = 0;
    if (enabled && !ui.modal && !ui.shot) {
        if (ImGui::IsItemClicked(0)) r = (ImGui::GetIO().MousePos.x < p.x + w * 0.3f) ? -1 : 1;
        else if (ImGui::IsItemClicked(1)) r = -1;
    }
    chamfer(dl, p, ImVec2(p.x + w, p.y + h), h * 0.28f, C(hov ? 0x2d1a15 : INK), C(enabled ? (nondefault ? GOLD : CRIM2) : 0x4a3a33), g_u * 1.6f);
    ImU32 ac = C(enabled ? SUNC : 0x5a4a42);
    float cy = p.y + h * 0.5f, a = h * 0.2f;
    dl->AddTriangleFilled(ImVec2(p.x + h * 0.62f, cy - a), ImVec2(p.x + h * 0.62f, cy + a), ImVec2(p.x + h * 0.62f - a * 1.1f, cy), ac);
    dl->AddTriangleFilled(ImVec2(p.x + w - h * 0.62f, cy - a), ImVec2(p.x + w - h * 0.62f, cy + a), ImVec2(p.x + w - h * 0.62f + a * 1.1f, cy), ac);
    std::string s = text;
    float maxw = w - h * 1.7f;
    ImVec2 ts = tsize(true, px, s.c_str());
    while (ts.x > maxw && s.size() > 4) { s.erase(s.size() - 1); ts = tsize(true, px, (s + "..").c_str()); }
    if (s != text) s += "..";
    ts = tsize(true, px, s.c_str());
    txt(dl, true, px, ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), C(enabled ? (nondefault ? GOLD : BONE2) : 0x7a665c), s.c_str());
    return r;
}

struct Col {                      /* a vertical flow inside a child window */
    ImDrawList *dl;
    ImVec2 o;                     /* screen position of the content's top-left (scroll included) */
    float w;
    float y = 0;
};

struct PanelScope {
    ImDrawListSplitter sp; float y0; Col *c; float x, w;
    void begin(Col &col, const char *title, float pad) {
        c = &col; x = 0; w = col.w; y0 = col.y;
        sp.Split(col.dl, 2);
        sp.SetCurrentChannel(col.dl, 1);
        float u = g_u;
        if (title && *title) {
            txt_sp(col.dl, true, 12.5f * u, ImVec2(col.o.x + pad, col.o.y + col.y + 12.f * u), C(SUNC), title, 3.2f * u);
            col.y += 36.f * u;
        } else col.y += 10.f * u;
    }
    void end(float pad) {
        float u = g_u;
        c->y += pad;
        sp.SetCurrentChannel(c->dl, 0);
        ImVec2 a(c->o.x, c->o.y + y0), b(c->o.x + w, c->o.y + c->y);
        c->dl->AddRectFilled(a, b, C(PANEL));
        c->dl->AddRect(a, b, C(DEEP, 160), 0, 0, u * 1.2f);
        c->dl->AddRectFilled(a, ImVec2(b.x, a.y + 3.f * u), C(CRIM));
        sp.Merge(c->dl);
        c->y += 14.f * u;
    }
};

/* ---- header ---- */
static void draw_header(ImDrawList *dl, ImVec2 o, float W, float hh, bool wide, float togLeft, float togBottom) {
    float u = g_u;
    ImVec2 br(o.x + W, o.y + hh);
    dl->PushClipRect(o, br, true);
    float y1 = hh * 0.5f, y2 = hh * 0.86f;
    dl->AddRectFilledMultiColor(o, ImVec2(br.x, o.y + y1), C(0x6e140d), C(0x6e140d), C(SUNSET), C(SUNSET));
    dl->AddRectFilledMultiColor(ImVec2(o.x, o.y + y1), ImVec2(br.x, br.y), C(SUNSET), C(SUNSET), C(SUNC), C(SUNC));
    ImVec2 sun(o.x + W * (wide ? 0.74f : 0.76f), o.y + hh * 0.80f);
    float R = hh * 0.50f;
    /* keep the sun clear of the VR / Flat switch at every width: narrow = switch at the bottom right, the sun slides
     * left of it; wide = switch at the top right, the sun shrinks so its top stays under the switch */
    if (wide) R = std::max(hh * 0.30f, std::min(R, sun.y - togBottom - 6.f * u));
    else sun.x = std::max(o.x + R * 1.3f, std::min(sun.x, togLeft - R * 1.3f - 10.f * u));
    /* speed lines from the sun */
    for (int i = 0; i < 52; i++) {
        float a = i * 6.2831853f / 52.0f + hash01(i) * 0.05f;
        float hw = 0.006f + 0.018f * hash01(i * 3 + 1);
        float L = W * 1.4f;
        ImU32 col = (i & 1) ? C(GOLD, 38) : C(BONE, 20);
        dl->AddTriangleFilled(sun, ImVec2(sun.x + cosf(a - hw) * L, sun.y + sinf(a - hw) * L), ImVec2(sun.x + cosf(a + hw) * L, sun.y + sinf(a + hw) * L), col);
    }
    /* halftone sky */
    halftone(dl, ImVec2(o.x, o.y), ImVec2(br.x, o.y + y2), 9.f * u, 3.4f * u, C(DEEP, 110), ImVec2(sun.x, sun.y), W * 0.75f);
    /* the sun */
    dl->AddCircleFilled(sun, R * 1.28f, C(GOLD, 26), 48);
    dl->AddCircleFilled(sun, R * 1.12f, C(GOLD, 40), 48);
    dl->AddCircleFilled(sun, R, C(SUNC), 56);
    dl->AddCircleFilled(sun, R * 0.80f, C(GOLD), 56);
    for (int i = 0; i < 4; i++) {   /* retro slits cut across the lower half */
        float yy = sun.y - R * 0.38f + i * R * 0.22f, th = u * (2.0f + i * 1.6f);
        dl->AddRectFilled(ImVec2(sun.x - R * 1.2f, yy), ImVec2(sun.x + R * 1.2f, yy + th), C(SUNC, 200));
    }
    dl->AddCircle(sun, R, C(INK, 180), 56, u * 2.f);
    /* the jagged horizon: a far ridge, a near one, and a few broken towers */
    float base = o.y + y2;
    for (int layer = 0; layer < 2; layer++) {
        float step = (layer ? 15.f : 30.f) * u, maxh = hh * (layer ? 0.07f : 0.13f);
        unsigned col = layer ? INK : 0x3a130e;
        float px0 = o.x - step, py0 = base - maxh * hash01(layer * 100);
        for (int i = 1; px0 < br.x + step; i++) {
            float px1 = px0 + step * (0.7f + 0.6f * hash01(i * 5 + layer));
            float hgt = maxh * (0.15f + 0.85f * hash01(i * 11 + layer * 7));
            if (!layer && hash01(i * 17) > 0.8f) hgt = maxh * 1.35f;              /* a tall broken tower */
            float py1 = base - hgt;
            ImVec2 q[4] = { ImVec2(px0, py0), ImVec2(px1, py1), ImVec2(px1, br.y), ImVec2(px0, br.y) };
            dl->AddConvexPolyFilled(q, 4, C(col));
            px0 = px1; py0 = py1;
        }
    }
    dl->AddRectFilled(ImVec2(o.x, base + u * 4.f), br, C(INK));
    dl->AddRectFilled(ImVec2(o.x, br.y - 3.5f * u), br, C(CRIM));
    dl->PopClipRect();
}

/* ============================================================ the layout ============================================================ */
struct CardInfo { const char *title, *sub; };
static const CardInfo k_card[2] = { { "FIGHTING MANIA", "Arcade punching game" }, { "PUNCH MANIA 2", "Arcade punching game, sequel" } };

static void play_game(SDL_Window *win, int g) {
    g_busy = true; g_busy_game = true;
    set_msg(std::string(fmsetup::info(g).title) + " is running (the launcher comes back when it closes)");
    SDL_MinimizeWindow(win);
    CreateThread(NULL, 0, game_thread, (LPVOID)(INT_PTR)g, 0, NULL);
}

static void draw_card(Col &c, SDL_Window *win, int g, bool demoReady) {
    float u = g_u;
    ImDrawList *dl = c.dl;
    float h = 126.f * u;
    ImVec2 a(c.o.x, c.o.y + c.y), b(c.o.x + c.w, c.o.y + c.y + h);
    bool ready = ui.shot ? (g == 0 || demoReady) : (bool)g_ready[g];
    bool busy = g_busy;
    std::string sh;
    { std::lock_guard<std::mutex> l(g_mu); sh = g_short[g]; }
    if (ui.shot) sh = ready ? "Ready" : "not found in this folder (pnchmn2.zip)";
    /* comic panel: dark body, faint halftone, bone border with an ink line inside, a slanted title strip */
    dl->PushClipRect(a, b, true);
    dl->AddRectFilled(a, b, C(PANEL2));
    halftone(dl, ImVec2(a.x, a.y + 30.f * u), b, 8.f * u, 2.8f * u, C(BONE, 16), ImVec2(a.x, a.y + 30.f * u), c.w * 0.9f);
    float sh_h = 38.f * u;
    ImVec2 strip[4] = { ImVec2(a.x, a.y), ImVec2(b.x, a.y), ImVec2(b.x - sh_h * 0.5f, a.y + sh_h), ImVec2(a.x, a.y + sh_h) };
    dl->AddConvexPolyFilled(strip, 4, C(INK));
    dl->AddLine(ImVec2(a.x, a.y + sh_h), ImVec2(b.x - sh_h * 0.5f, a.y + sh_h), C(CRIM), 2.5f * u);
    dl->PopClipRect();
    dl->AddRect(a, b, C(BONE), 0, 0, 3.2f * u);
    dl->AddRect(ImVec2(a.x + 5.f * u, a.y + 5.f * u), ImVec2(b.x - 5.f * u, b.y - 5.f * u), C(INK), 0, 0, 1.5f * u);
    txt_slant(dl, true, 20.f * u, ImVec2(a.x + 16.f * u, a.y + 8.f * u), C(BONE), k_card[g].title, 0.16f);
    float ox = 0;
    txt(dl, false, 12.5f * u, ImVec2(a.x + 18.f * u, a.y + sh_h + 12.f * u), C(BONE2, 190), k_card[g].sub);
    /* status */
    const char *lab; unsigned lc;
    if (ready) { lab = "READY"; lc = GREEN; }
    else if (busy && sh == "not checked") { lab = "CHECKING..."; lc = SUNC; }
    else if (sh == "not set up yet") { lab = "NOT SET UP"; lc = SUNC; }
    else { lab = "MISSING FILES"; lc = SUNC; }
    float sy = a.y + sh_h + 36.f * u;
    dl->AddCircleFilled(ImVec2(a.x + ox + 24.f * u, sy + 9.f * u), 6.f * u, C(lc), 16);
    dl->AddCircle(ImVec2(a.x + ox + 24.f * u, sy + 9.f * u), 6.f * u, C(INK), 16, 1.5f * u);
    txt_sp(dl, true, 14.f * u, ImVec2(a.x + ox + 38.f * u, sy), C(lc), lab, 1.5f * u);
    float R = 47.f * u;
    if (!ready || sh != "Ready") {
        float tw = c.w - R * 2.f - 52.f * u - ox;
        if (tw > 60.f * u) txt(dl, false, 12.f * u, ImVec2(a.x + ox + 38.f * u, sy + 22.f * u), C(BONE2, 215), sh.c_str(), tw);
    }
    ImVec2 ctr(b.x - R - 14.f * u, a.y + sh_h + (h - sh_h) * 0.5f + 2.f * u);
    ImGui::PushID(g);
    if (burst_button("play", dl, ctr, R, ready && !busy, busy, g * 31 + 5) && !ui.shot) play_game(win, g);
    ImGui::PopID();
    c.y += h + 16.f * u;
}

static void draw_files_panel(Col &c, bool demo) {
    float u = g_u, pad = 16.f * u;
    ImDrawList *dl = c.dl;
    PanelScope ps; ps.begin(c, "1   YOUR MAME FILES", pad);
    /* path box + CHOOSE */
    float bh = 36.f * u, bw = 118.f * u;
    ImVec2 p0(c.o.x + pad, c.o.y + c.y);
    float boxw = c.w - pad * 2 - bw - 10.f * u;
    chamfer(dl, p0, ImVec2(p0.x + boxw, p0.y + bh), 6.f * u, C(INK), C(DEEP), 1.5f * u);
    std::string path = demo ? "D:\\MAME\\roms" : (g_mame.empty() ? "(not chosen yet)" : P(g_mame));
    fit_tail(false, 14.f * u, path, boxw - 22.f * u);
    txt(dl, false, 14.f * u, ImVec2(p0.x + 11.f * u, p0.y + (bh - 14.f * u * 1.15f) * 0.5f), C(g_mame.empty() && !demo ? 0x9a8a7c : BONE), path.c_str());
    bool busy = g_busy;
    if (button("choose", dl, ImVec2(p0.x + boxw + 10.f * u, p0.y), bw, bh, "CHOOSE...", 0, !busy && g_writable, 14.f * u) && !ui.shot) {
        const std::string start_dir = P(g_mame.empty() ? g_root : g_mame); // browse window opens in the chosen MAME folder, else the launcher's folder
        const std::string d = fm_pick_folder("Choose the folder with your MAME files (fghtmn.zip, sys573.zip, the game disc CHDs; pnchmn2.zip for Punch Mania 2)", start_dir, GetActiveWindow());
        if (!d.empty()) {
            g_mame = fs::u8path(d); save_ini();
            g_busy = true; set_msg("Checking and extracting your files, this takes a little while...");
            { std::lock_guard<std::mutex> l(g_mu); g_short[0] = g_short[1] = "not checked"; }
            g_ready[0] = g_ready[1] = false;
            CreateThread(NULL, 0, setup_thread, (LPVOID)1, 0, NULL);
        }
    }
    c.y += bh + 12.f * u;
    const char *hint = "Needs fghtmn.zip, sys573.zip and the game disc (918xxb02.chd). Punch Mania 2 also needs pnchmn2.zip and a09jaa02.chd. Your files are only read; the games are set up inside this folder.";
    float hw = c.w - pad * 2;
    ImVec2 hs = tsize(false, 12.5f * u, hint, hw);
    txt(dl, false, 12.5f * u, ImVec2(c.o.x + pad, c.o.y + c.y), C(BONE2, 200), hint, hw);
    c.y += hs.y + 6.f * u;
    std::string det;
    { std::lock_guard<std::mutex> l(g_mu); det = g_details; }
    if (!det.empty()) {
        c.y += 6.f * u;
        ImVec2 ds = tsize(false, 12.5f * u, det.c_str(), hw - 16.f * u);
        ImVec2 q0(c.o.x + pad, c.o.y + c.y), q1(c.o.x + c.w - pad, c.o.y + c.y + ds.y + 16.f * u);
        dl->AddRectFilled(q0, q1, C(INK));
        dl->AddRectFilled(q0, ImVec2(q0.x + 3.f * u, q1.y), C(SUNC));
        txt(dl, false, 12.5f * u, ImVec2(q0.x + 12.f * u, q0.y + 8.f * u), C(0xffd9a0), det.c_str(), hw - 16.f * u);
        c.y += ds.y + 16.f * u;
    }
    if (busy && !g_busy_game) {   /* working: a spinning burst */
        c.y += 10.f * u;
        ImVec2 sc(c.o.x + pad + 14.f * u, c.o.y + c.y + 14.f * u);
        static std::vector<ImVec2> v;
        star_pts(v, sc, 12.f * u, 8, 0.55f, ui.t * 3.f, 2);
        star_fill(dl, v, sc, C(SUNC));
        std::string m; { std::lock_guard<std::mutex> l(g_mu); m = g_msg; }
        txt(dl, true, 13.f * u, ImVec2(sc.x + 24.f * u, sc.y - 8.f * u), C(SUNC), m.c_str(), hw - 40.f * u);
        c.y += 34.f * u;
    }
    ps.end(12.f * u);
}

/* one settings row; returns its height */
static void draw_setting(Col &c, Setting &s, bool vr, int idx) {
    float u = g_u, pad = 16.f * u;
    ImDrawList *dl = c.dl;
    bool en = !(s.vrOnly && !vr) && !g_busy;
    bool greyed = s.vrOnly && !vr;
    float rowh = 34.f * u;
    float pw = std::min(c.w * 0.46f, 230.f * u);
    if (c.w < 380.f * u) pw = c.w * 0.5f;
    float a = greyed ? 0.38f : 1.f;
    ImVec2 p(c.o.x + pad, c.o.y + c.y);
    ImGui::PushID(idx);
    txt(dl, true, 15.f * u, ImVec2(p.x, p.y + (rowh - 15.f * u * 1.15f) * 0.5f), C(BONE, (int)(255 * a)), s.label);
    ImVec2 pp(c.o.x + c.w - pad - pw, p.y);
    if (s.file) {
        std::string nm = s.path.empty() ? "Game default" : P(fs::path(W(s.path)).filename());
        int r = pill("mq", dl, ImVec2(pp.x, pp.y), pw - rowh * 2.9f, rowh, nm.c_str(), !s.path.empty(), en, 14.f * u);
        if (r != 0) {
            if (!ui.shot) {
                const char *pat[4] = { "*.png", "*.jpg", "*.jpeg", "*.webp" };
                const std::string root_dir = P(g_root) + "\\"; // trailing backslash: tinyfd splits at the last slash, so this opens IN the launcher folder
                const char *f = tinyfd_openFileDialog("Choose the marquee image", s.path.empty() ? root_dir.c_str() : s.path.c_str(), 4, pat, "Images (png, jpg, webp)", 0);
                if (f && *f) { s.path = f; s.sel = 1; save_ini(); }
            }
        }
        float bx = pp.x + pw - rowh * 2.9f + 6.f * u;
        if (button("mqclear", dl, ImVec2(bx, p.y), rowh * 2.9f - 6.f * u, rowh, "CLEAR", 2, en && !s.path.empty(), 12.f * u)) { s.path.clear(); s.sel = 0; save_ini(); }
    } else {
        std::string txtv = s.opts[s.sel].text;
        int r = pill("p", dl, pp, pw, rowh, txtv.c_str(), s.sel > 0, en, 14.f * u);
        if (r != 0) {
            int n = (int)s.opts.size();
            s.sel = (s.sel + r + n) % n;
            save_ini();
        }
    }
    float hw = c.w - pad * 2;
    ImVec2 hs = tsize(false, 12.f * u, s.hint, hw);
    txt(dl, false, 12.f * u, ImVec2(p.x, p.y + rowh + 3.f * u), C(BONE2, (int)(175 * a)), s.hint, hw);
    c.y += rowh + hs.y + 16.f * u;
    ImGui::PopID();
    /* a thin divider */
    dl->AddLine(ImVec2(c.o.x + pad, c.o.y + c.y - 7.f * u), ImVec2(c.o.x + c.w - pad, c.o.y + c.y - 7.f * u), C(DEEP, 90), 1.f * u);
}

static void draw_settings(Col &c, bool vr) {
    float u = g_u, pad = 16.f * u;
    ImDrawList *dl = c.dl;
    txt_sp(dl, true, 13.f * u, ImVec2(c.o.x + 2.f * u, c.o.y + c.y), C(SUNC), "SETTINGS", 4.f * u);
    c.y += 22.f * u;
    const char *intro = "Every setting starts on Game default: nothing changes until you pick a value. Click a box (or its arrows) to step through the values; right-click steps back.";
    ImVec2 isz = tsize(false, 12.5f * u, intro, c.w - 4.f * u);
    txt(dl, false, 12.5f * u, ImVec2(c.o.x + 2.f * u, c.o.y + c.y), C(BONE2, 200), intro, c.w - 4.f * u);
    c.y += isz.y + 12.f * u;
    if (!vr) {
        txt(dl, true, 12.5f * u, ImVec2(c.o.x + 2.f * u, c.o.y + c.y), C(SUNC), "Flat screen is selected: the VR-only rows are greyed out.", c.w - 4.f * u);
        c.y += 22.f * u;
    }
    for (int gI = 0; gI < 3; gI++) {
        PanelScope ps; ps.begin(c, k_group[gI], pad);
        for (size_t i = 0; i < g_set.size(); i++) if (g_set[i].group == gI) draw_setting(c, g_set[i], vr, (int)i);
        c.y -= 6.f * u;
        ps.end(8.f * u);
    }
    PanelScope ps; ps.begin(c, "TOOLS", pad);
    float bh = 36.f * u;
    float bw = std::min(c.w - pad * 2, 240.f * u);
    if (button("rst", dl, ImVec2(c.o.x + pad, c.o.y + c.y), bw, bh, "RESET VR OPTIONS", 2, !g_busy && !ui.shot, 14.f * u)) ui.open_modal = true;
    ImVec2 hs = tsize(false, 12.f * u, "Puts the options you saved inside the headset (the pause menu) back to the defaults. Your old file is kept as vr_settings.bak.txt.", c.w - pad * 2);
    txt(dl, false, 12.f * u, ImVec2(c.o.x + pad, c.o.y + c.y + bh + 6.f * u), C(BONE2, 175),
        "Puts the options you saved inside the headset (the pause menu) back to the defaults. Your old file is kept as vr_settings.bak.txt.", c.w - pad * 2);
    c.y += bh + hs.y + 20.f * u;
    if (button("logs", dl, ImVec2(c.o.x + pad, c.o.y + c.y), bw, bh, "OPEN LOGS FOLDER", 2, !ui.shot, 14.f * u)) {
        std::error_code ec; fs::create_directories(g_root / "logs", ec);
        ShellExecuteW(NULL, L"open", (g_root / "logs").c_str(), NULL, NULL, SW_SHOWNORMAL);
    }
    c.y += bh + 14.f * u;
    ps.end(6.f * u);
}

static void begin_child(const char *id, ImVec2 pos, ImVec2 size, Col &col) {
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, std::max(8.f, 10.f * g_u));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, C(INK, 0));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, C(DEEP));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, C(CRIM2));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, C(CRIM));
    ImGui::BeginChild(id, size, 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
    col.dl = ImGui::GetWindowDrawList();
    col.o = ImGui::GetCursorScreenPos();
    col.w = ImGui::GetContentRegionAvail().x;
    col.y = 0;
}
static void end_child(Col &col) {
    ImGui::SetCursorScreenPos(ImVec2(col.o.x, col.o.y + col.y));
    ImGui::Dummy(ImVec2(1, 1));
    ImGui::EndChild();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
}

static void draw_confirm(float W, float H) {
    float u = g_u;
    ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("confirm", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), C(INK, 190));
    float bw = std::min(W - 40.f * u, 460.f * u), bh = 190.f * u;
    ImVec2 a((W - bw) * 0.5f, (H - bh) * 0.5f), b(a.x + bw, a.y + bh);
    dl->AddRectFilled(ImVec2(a.x + 5.f * u, a.y + 5.f * u), ImVec2(b.x + 5.f * u, b.y + 5.f * u), C(INK));
    dl->AddRectFilled(a, b, C(PANEL));
    dl->AddRect(a, b, C(BONE), 0, 0, 3.f * u);
    dl->AddRectFilled(a, ImVec2(b.x, a.y + 4.f * u), C(CRIM));
    txt_sp(dl, true, 13.f * u, ImVec2(a.x + 20.f * u, a.y + 18.f * u), C(SUNC), "RESET VR OPTIONS?", 3.5f * u);
    const char *m = "The options you saved inside the headset will go back to their defaults. Your old file is kept as vr_settings.bak.txt.";
    txt(dl, false, 14.f * u, ImVec2(a.x + 20.f * u, a.y + 50.f * u), C(BONE), m, bw - 40.f * u);
    float by = b.y - 56.f * u, w2 = (bw - 60.f * u) * 0.5f;
    ui.modal = false;   /* the buttons of this window must work */
    bool yes = button("yes", dl, ImVec2(a.x + 20.f * u, by), w2, 38.f * u, "YES, RESET", 0, true, 14.f * u);
    bool no = button("no", dl, ImVec2(a.x + 40.f * u + w2, by), w2, 38.f * u, "CANCEL", 2, true, 14.f * u);
    ui.modal = true;
    if (yes) { set_msg(reset_vr_options()); ui.modal = false; }
    if (no || ImGui::IsKeyPressed(ImGuiKey_Escape)) ui.modal = false;
    ImGui::End();
    ImGui::PopStyleVar(2);
}

static void draw_ui(SDL_Window *win, ImGuiIO &io) {
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    float dpi = g_dpi;
    float wdp = W / dpi;
    bool wide = wdp >= 800.f;
    float k = wdp / (wide ? 1100.f : 760.f);
    k = std::max(0.78f, std::min(k, 1.7f));
    float hk = H / dpi / 720.f;             /* a short window shrinks things a little too */
    if (hk < 0.85f && k > hk + 0.1f) k = std::max(0.78f, hk + 0.1f);
    g_u = k * dpi;
    float u = g_u;
    if (ui.open_modal) { ui.modal = true; ui.open_modal = false; }

    ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), C(INK));

    /* footer text first: its height decides the body */
    std::string msg;
    { std::lock_guard<std::mutex> l(g_mu); msg = g_msg; }
    if (!g_writable) msg = g_not_writable;
    if (ui.shot && msg.empty()) msg = "Done. Pick VR or flat, adjust the settings if you like, and press PLAY.";
    float fpad = 14.f * u;
    ImVec2 fts = tsize(false, 13.5f * u, msg.c_str(), W - fpad * 2);
    float fh = std::max(40.f * u, fts.y + 20.f * u);

    /* header */
    float hh = (wide ? 150.f : 132.f) * u;
    if (hh > H * 0.34f) hh = H * 0.34f;
    float tbh = 34.f * u, tbw = (wide ? 132.f : 96.f) * u;
    float tx1 = W - 16.f * u - tbw * 2 + 4.f * u, ty1 = wide ? 14.f * u : hh - tbh - 14.f * u;
    draw_header(dl, ImVec2(0, 0), W, hh, wide, tx1, ty1 + tbh);
    {   /* title */
        const char *t1 = "FIGHTING MANIA", *t2 = "VR";
        float wu = tsize(true, 100.f * dpi, t1).x / (100.f * dpi) + 0.30f + tsize(true, 100.f * dpi, t2).x / (100.f * dpi);
        float availw = wide ? W * 0.62f : W - 34.f * u;
        float ts = std::min(hh * 0.40f, availw / (wu * 1.04f));
        ts = std::max(ts, 16.f * u);
        float x = 22.f * u, y = hh * 0.13f;
        txt_title(dl, ts, ImVec2(x, y), C(BONE), C(DEEP), t1, 0.20f);
        float w1 = tsize(true, ts, t1).x;
        txt_title(dl, ts, ImVec2(x + w1 + ts * 0.30f, y), C(GOLD), C(DEEP), t2, 0.20f);
        float sy = y + ts * 1.18f;
        txt_sp(dl, true, std::max(11.f * u, ts * 0.20f), ImVec2(x + 4.f * u, sy), C(0xffe9b0), "PC VR LAUNCHER", ts * 0.09f);
        dl->AddQuadFilled(ImVec2(x - 6.f * u + 8.f * u, sy - 1.f * u), ImVec2(x - 2.f * u + 8.f * u, sy - 1.f * u), ImVec2(x - 10.f * u + 8.f * u, sy + 14.f * u), ImVec2(x - 14.f * u + 8.f * u, sy + 14.f * u), C(GOLD));
    }
    {   /* VR / flat switch */
        float bh = tbh, bw = tbw, x1 = tx1, y1 = ty1;
        ImGui::PushID("mode");
        bool busy = g_busy;
        ImGui::SetCursorScreenPos(ImVec2(x1, y1)); ImGui::InvisibleButton("vr", ImVec2(bw, bh));
        bool hv1 = !busy && !ui.modal && hover_hand();
        if (!busy && !ui.modal && !ui.shot && ImGui::IsItemClicked(0) && !g_vr) { g_vr = true; save_ini(); }
        ImGui::SetCursorScreenPos(ImVec2(x1 + bw - 4.f * u, y1)); ImGui::InvisibleButton("flat", ImVec2(bw, bh));
        bool hv2 = !busy && !ui.modal && hover_hand();
        if (!busy && !ui.modal && !ui.shot && ImGui::IsItemClicked(0) && g_vr) { g_vr = false; save_ini(); }
        ImGui::PopID();
        for (int i = 0; i < 2; i++) {
            bool sel = (i == 0) == g_vr;
            bool hv = i == 0 ? hv1 : hv2;
            ImVec2 p(x1 + i * (bw - 4.f * u), y1);
            float sk = bh * 0.25f;
            para(dl, ImVec2(p.x + 2.5f * u, p.y + 2.5f * u), sk, bw, bh, C(INK, 160), 0, 0);
            para(dl, p, sk, bw, bh, sel ? C(GOLD) : C(hv ? 0x3a1812 : INK, 235), C(INK), 2.5f * u);
            const char *lb = i == 0 ? (wide ? "VR HEADSET" : "VR") : (wide ? "FLAT SCREEN" : "FLAT");
            float px = 13.f * u;
            ImVec2 tsz = tsize(true, px, lb);
            txt(dl, true, px, ImVec2(p.x + (bw - tsz.x) * 0.5f, p.y + (bh - tsz.y) * 0.5f), sel ? C(INK) : C(BONE), lb);
        }
    }

    /* body */
    float by0 = hh, by1 = H - fh;
    float gap = 18.f * u;
    Col col;
    if (wide) {
        float inner = W - gap * 3;
        float lw = std::max(inner * 0.46f, 340.f * u);
        float rw = inner - lw;
        begin_child("left", ImVec2(gap, by0 + gap * 0.8f), ImVec2(lw, by1 - by0 - gap * 0.8f), col);
        draw_files_panel(col, ui.shot);
        txt_sp(col.dl, true, 13.f * u, ImVec2(col.o.x + 2.f * u, col.o.y + col.y), C(SUNC), "2   GAMES", 4.f * u);
        col.y += 26.f * u;
        draw_card(col, win, 0, true);
        draw_card(col, win, 1, false);
        end_child(col);
        begin_child("right", ImVec2(gap * 2 + lw, by0 + gap * 0.8f), ImVec2(rw, by1 - by0 - gap * 0.8f), col);
        if (ui.shot && ui.shot_scroll > 0) ImGui::SetScrollY(ui.shot_scroll);
        draw_settings(col, g_vr);
        end_child(col);
    } else {
        begin_child("page", ImVec2(gap * 0.7f, by0 + gap * 0.6f), ImVec2(W - gap * 1.4f, by1 - by0 - gap * 0.6f), col);
        if (ui.shot && ui.shot_scroll > 0) ImGui::SetScrollY(ui.shot_scroll);
        draw_files_panel(col, ui.shot);
        txt_sp(col.dl, true, 13.f * u, ImVec2(col.o.x + 2.f * u, col.o.y + col.y), C(SUNC), "2   GAMES", 4.f * u);
        col.y += 26.f * u;
        draw_card(col, win, 0, true);
        draw_card(col, win, 1, false);
        draw_settings(col, g_vr);
        end_child(col);
    }

    /* footer */
    ImGui::SetCursorScreenPos(ImVec2(0, 0));
    dl->AddRectFilled(ImVec2(0, by1), ImVec2(W, H), C(0x0b0706));
    dl->AddRectFilled(ImVec2(0, by1), ImVec2(W, by1 + 2.5f * u), C(CRIM2));
    txt(dl, false, 13.5f * u, ImVec2(fpad, by1 + (fh - fts.y) * 0.5f + 1.f * u), C(BONE2), msg.c_str(), W - fpad * 2);
    ImGui::End();
    ImGui::PopStyleVar(2);
    if (ui.modal) draw_confirm(W, H);
}

/* ============================================================ GL helpers for the screenshot ============================================================ */
typedef unsigned GLuint_; typedef int GLint_; typedef unsigned GLenum_;
#define GL_RGBA_ 0x1908
#define GL_UNSIGNED_BYTE_ 0x1401
#define GL_TEXTURE_2D_ 0x0DE1
#define GL_TEXTURE_MIN_FILTER_ 0x2801
#define GL_LINEAR_ 0x2601
#define GL_FRAMEBUFFER_ 0x8D40
#define GL_COLOR_ATTACHMENT0_ 0x8CE0
#define GL_COLOR_BUFFER_BIT_ 0x4000
#define GL_FRAMEBUFFER_COMPLETE_ 0x8CD5
struct GLf {
    void (*GenTextures)(int, GLuint_ *); void (*BindTexture)(GLenum_, GLuint_); void (*TexImage2D)(GLenum_, GLint_, GLint_, int, int, GLint_, GLenum_, GLenum_, const void *);
    void (*TexParameteri)(GLenum_, GLenum_, GLint_); void (*GenFramebuffers)(int, GLuint_ *); void (*BindFramebuffer)(GLenum_, GLuint_);
    void (*FramebufferTexture2D)(GLenum_, GLenum_, GLenum_, GLuint_, GLint_); GLenum_ (*CheckFramebufferStatus)(GLenum_);
    void (*Viewport)(int, int, int, int); void (*ClearColor)(float, float, float, float); void (*Clear)(unsigned);
    void (*ReadPixels)(int, int, int, int, GLenum_, GLenum_, void *);
};
#define LOADGL(n) gl.n = (decltype(gl.n))SDL_GL_GetProcAddress("gl" #n)

/* ============================================================ selftest ============================================================ */
static std::string read_file(const std::wstring &p) {
    std::ifstream f(fs::path(p), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static int run_selftest(const fs::path &mame) {
    g_selftest = true;
    build_settings();
    std::string why;
    if (!root_writable(why)) { logf("%s", why.c_str()); return 3; }
    g_mame = mame;
    logf("selftest: root=%s mame=%s", P(g_root).c_str(), P(g_mame).c_str());
    do_setup(true);
    logf("selftest: FM ready=%d PM2 ready=%d", (int)g_ready[0], (int)g_ready[1]);
    if (!g_ready[0]) return 1;
    /* one non-default setting, applied the way the window applies it, and proof from the child's own console */
    select_by_value(*find_set("ss"), "1.5");
    logf("selftest: setting chosen: Supersampling = %s (PSX_SUPERSAMPLE=1.5)", find_set("ss")->opts[find_set("ss")->sel].text);
    int code = run_game_once(0, false, 20000);
    std::string con = read_file(g_last_console);
    size_t pos = con.find("supersample 1.5");
    if (pos == std::string::npos) {
        logf("selftest: SETTING NOT SEEN in the child's console (%s)", U(g_last_console).c_str());
        code = 4;
    } else {
        size_t b = con.rfind('\n', pos); b = b == std::string::npos ? 0 : b + 1;
        size_t e = con.find('\n', pos); if (e == std::string::npos) e = con.size();
        std::string line = con.substr(b, e - b);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        logf("selftest: PROOF the setting took effect, child console says: %s", line.c_str());
    }
    for (const char *needle : { "FM573_DATA", "board data" }) {
        size_t q = con.find(needle);
        if (q != std::string::npos) {
            size_t b = con.rfind('\n', q); b = b == std::string::npos ? 0 : b + 1;
            size_t e = con.find('\n', q); if (e == std::string::npos) e = con.size();
            std::string line = con.substr(b, e - b); if (!line.empty() && line.back() == '\r') line.pop_back();
            logf("selftest: console: %s", line.c_str());
        }
    }
    logf("selftest: done, code %d", code);
    return code < 0 ? 2 : (code == 4 ? 4 : 0);
}

/* ============================================================ main ============================================================ */
static void load_fonts(ImGuiIO &io, float dpi) {
    fs::path d = g_root / "launcher_assets";
    std::string reg = P(d / "LatoLatin-Regular.ttf"), bold = P(d / "LatoLatin-Bold.ttf");
    io.Fonts->Clear();
    ImFontConfig cfg; cfg.OversampleH = 2; cfg.OversampleV = 2;
    ImFontConfig cfg2; cfg2.OversampleH = 1; cfg2.OversampleV = 1;
    F_reg = fs::exists(reg) ? io.Fonts->AddFontFromFileTTF(reg.c_str(), 26.f * dpi, &cfg) : nullptr;
    F_bold = fs::exists(bold) ? io.Fonts->AddFontFromFileTTF(bold.c_str(), 30.f * dpi, &cfg) : nullptr;
    F_disp = fs::exists(bold) ? io.Fonts->AddFontFromFileTTF(bold.c_str(), 96.f * dpi, &cfg2) : nullptr;
    if (!F_reg || !F_bold || !F_disp) {   /* no font files beside the exe: ImGui's built-in font keeps the window usable */
        ImFont *def = io.Fonts->AddFontDefault();
        if (!F_reg) F_reg = def;
        if (!F_bold) F_bold = def;
        if (!F_disp) F_disp = def;
    }
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    wchar_t mod[MAX_PATH * 2];
    GetModuleFileNameW(NULL, mod, (DWORD)(sizeof mod / sizeof *mod));
    g_root = fs::path(mod).parent_path();
    g_ready[0] = g_ready[1] = false;

    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::string shotPng; int shotW = 1280, shotH = 800; bool shotFlat = false; float shotScroll = 0;
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"--selftest") && i + 1 < argc) return run_selftest(fs::path(argv[i + 1]));
        if (!wcscmp(argv[i], L"--screenshot") && i + 1 < argc) {
            shotPng = U(argv[i + 1]); i++;
            if (i + 2 < argc && _wtoi(argv[i + 1]) > 0 && _wtoi(argv[i + 2]) > 0) { shotW = _wtoi(argv[i + 1]); shotH = _wtoi(argv[i + 2]); i += 2; }
        } else if (!wcscmp(argv[i], L"--flat")) shotFlat = true;
        else if (!wcscmp(argv[i], L"--scroll") && i + 1 < argc) { shotScroll = (float)_wtof(argv[i + 1]); i++; }
    }
    ui.shot = !shotPng.empty();
    build_settings();
    if (ui.shot) {   /* demo data: some settings changed, one game ready, one missing */
        g_vr = !shotFlat;
        select_by_value(*find_set("hz"), "90");
        select_by_value(*find_set("ss"), "1.5");
        if (find_set("xr")->opts.size() > 2) select_by_value(*find_set("xr"), find_set("xr")->opts[2].val);
        select_by_value(*find_set("free"), "1");
        select_by_value(*find_set("height"), "1.75");
        select_by_value(*find_set("mq"), "C:\\Users\\player\\Pictures\\marquee.png");
        g_ready[0] = true;
    } else {
        std::string why;
        g_writable = root_writable(why);
        g_not_writable = why;
        if (g_writable) load_ini();
    }

    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO)) { MessageBoxA(NULL, SDL_GetError(), "Fighting Mania VR", MB_ICONERROR); return 5; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    float dpi = 1.0f;
    if (!ui.shot) { float s = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()); if (s > 0.5f) dpi = s; }
    int ww = ui.shot ? shotW : (int)(1100 * dpi), wh = ui.shot ? shotH : (int)(780 * dpi);
    SDL_WindowFlags fl = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (ui.shot) fl |= SDL_WINDOW_HIDDEN;
    SDL_Window *win = SDL_CreateWindow("Fighting Mania VR", ww, wh, fl);
    if (!win) { MessageBoxA(NULL, SDL_GetError(), "Fighting Mania VR - window", MB_ICONERROR); return 5; }
    if (!ui.shot) SDL_SetWindowMinimumSize(win, (int)(540 * dpi), (int)(560 * dpi));
    SDL_GLContext gc = SDL_GL_CreateContext(win);
    if (!gc) { MessageBoxA(NULL, SDL_GetError(), "Fighting Mania VR - OpenGL 3.2 is needed", MB_ICONERROR); return 5; }
    SDL_GL_MakeCurrent(win, gc);
    SDL_GL_SetSwapInterval(1);
    g_dpi = dpi;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; io.LogFilename = nullptr;
    ImGui_ImplSDL3_InitForOpenGL(win, gc);
    ImGui_ImplOpenGL3_Init("#version 150");
    load_fonts(io, dpi);
    ImGui::GetStyle().ScrollbarRounding = 0;

    GLf gl = {}; GLuint_ fbo = 0, tex = 0;
    std::vector<unsigned char> pix;
    if (ui.shot) {
        LOADGL(GenTextures); LOADGL(BindTexture); LOADGL(TexImage2D); LOADGL(TexParameteri); LOADGL(GenFramebuffers); LOADGL(BindFramebuffer);
        LOADGL(FramebufferTexture2D); LOADGL(CheckFramebufferStatus); LOADGL(Viewport); LOADGL(ClearColor); LOADGL(Clear); LOADGL(ReadPixels);
        gl.GenTextures(1, &tex); gl.BindTexture(GL_TEXTURE_2D_, tex);
        gl.TexImage2D(GL_TEXTURE_2D_, 0, GL_RGBA_, shotW, shotH, 0, GL_RGBA_, GL_UNSIGNED_BYTE_, nullptr);
        gl.TexParameteri(GL_TEXTURE_2D_, GL_TEXTURE_MIN_FILTER_, GL_LINEAR_);
        gl.GenFramebuffers(1, &fbo); gl.BindFramebuffer(GL_FRAMEBUFFER_, fbo);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_TEXTURE_2D_, tex, 0);
        if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER_) != GL_FRAMEBUFFER_COMPLETE_) { fprintf(stderr, "screenshot: framebuffer incomplete\n"); return 6; }
        ui.shot_scroll = shotScroll;
    } else {
        if (g_writable) {
            std::lock_guard<std::mutex> l(g_mu);
            g_msg = g_mame.empty() ? "Choose the folder with your MAME files to set up the games." : "Checking your game files...";
        }
        g_busy = g_writable;
        if (g_writable) CreateThread(NULL, 0, setup_thread, (LPVOID)0, 0, NULL);
        else for (int g = 0; g < 2; g++) g_short[g] = "unavailable";
    }

    bool running = true;
    int frames = 0;
    Uint64 t0 = SDL_GetTicks();
    while (running) {
        SDL_Event ev;
        bool minimised = (SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) != 0;
        if (!ui.shot && minimised) { if (SDL_WaitEventTimeout(&ev, 150)) { ImGui_ImplSDL3_ProcessEvent(&ev); if (ev.type == SDL_EVENT_QUIT) running = false; } }
        else while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT || (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && ev.window.windowID == SDL_GetWindowID(win))) running = false;
        }
        if (g_game_done.exchange(false)) { SDL_RestoreWindow(win); SDL_RaiseWindow(win); }
        if (minimised) continue;

        ui.t = (SDL_GetTicks() - t0) / 1000.0f;
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        if (ui.shot) { io.DisplaySize = ImVec2((float)shotW, (float)shotH); io.DisplayFramebufferScale = ImVec2(1, 1); io.MousePos = ImVec2(-1000, -1000); }
        ImGui::NewFrame();
        draw_ui(win, io);
        ImGui::Render();
        int fw, fh;
        if (ui.shot) { fw = shotW; fh = shotH; gl.BindFramebuffer(GL_FRAMEBUFFER_, fbo); }
        else SDL_GetWindowSizeInPixels(win, &fw, &fh);
        if (ui.shot) gl.Viewport(0, 0, fw, fh);
        else { auto vp = (void (*)(int, int, int, int))SDL_GL_GetProcAddress("glViewport"); auto cc = (void (*)(float, float, float, float))SDL_GL_GetProcAddress("glClearColor"); auto cl = (void (*)(unsigned))SDL_GL_GetProcAddress("glClear"); vp(0, 0, fw, fh); cc(0.07f, 0.05f, 0.04f, 1); cl(GL_COLOR_BUFFER_BIT_); }
        if (ui.shot) { gl.ClearColor(0.07f, 0.05f, 0.04f, 1); gl.Clear(GL_COLOR_BUFFER_BIT_); }
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        frames++;
        if (ui.shot) {
            if (frames >= 5) {   /* the layout settles after a frame or two */
                pix.resize((size_t)shotW * shotH * 4);
                gl.ReadPixels(0, 0, shotW, shotH, GL_RGBA_, GL_UNSIGNED_BYTE_, pix.data());
                std::vector<unsigned char> flip(pix.size());
                for (int y = 0; y < shotH; y++) memcpy(&flip[(size_t)y * shotW * 4], &pix[(size_t)(shotH - 1 - y) * shotW * 4], (size_t)shotW * 4);
                for (size_t i = 3; i < flip.size(); i += 4) flip[i] = 255;
                int ok = stbi_write_png(shotPng.c_str(), shotW, shotH, 4, flip.data(), shotW * 4);
                fprintf(stderr, "screenshot %s: %s (%dx%d)\n", shotPng.c_str(), ok ? "written" : "FAILED", shotW, shotH);
                running = false;
            }
        } else SDL_GL_SwapWindow(win);
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gc);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
