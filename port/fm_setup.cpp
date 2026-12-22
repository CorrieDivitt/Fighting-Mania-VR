/* fm_setup.cpp - the setup exe (t704): command line and folder picker around fm_setup_core.cpp,
 * which holds the checks and the extraction (see its header comment for what is read and written).
 *
 * Usage: fm-setup  (no arguments: a folder picker; output in $FM573_DATA, else user\\data)
 *        fm-setup <folder, or a file in it, with the MAME files> <output folder>
 *        fm-setup --verify <output folder>   (check an existing setup)
 *        add --game pm2 for Punch Mania 2
 * Exit code 0 = ready, 1 = a file is missing or wrong, 2 = usage.
 */
#include "fm_setup_core.h"
#include "tinyfiledialogs.h"
#include "fm_pick_folder.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;
static int g_which = 0;
static int s_problems_last = 0;
static std::string s_report;

static int run_setup(fs::path src, fs::path out) {
    fmsetup::Result r = fmsetup::run(g_which, src, out);
    s_report = r.problems;
    return r.rc;
}
static int verify(fs::path out) {
    fmsetup::Result r = fmsetup::check(g_which, out);
    s_report = r.problems;
    s_problems_last = 0;
    for (char c : r.problems) if (c == '\n') s_problems_last++;
    return r.rc;
}

/* Started with no arguments (double-click, or the launcher script): ask for
 * the folder with a picker, write into $FM573_DATA (else user\data beside the
 * program), and show the result in a box. One argument = the output folder. */
int main(int argc, char **argv) {
    /* --game pm2 | fm, anywhere: which game's files to look for (default fm) */
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--game")) {
            if (!strcmp(argv[i + 1], "pm2")) g_which = 1;
            else if (strcmp(argv[i + 1], "fm")) { printf("--game takes fm or pm2\n"); return 2; }
            for (int k = i; k + 2 < argc; k++) argv[k] = argv[k + 2];
            argc -= 2;
            break;
        }
    const fmsetup::Info &G = fmsetup::info(g_which);
    const std::string title = std::string(G.title) + " setup";
    printf("%s\n", title.c_str());
    if (argc == 3 && !strcmp(argv[1], "--verify")) {
        int r = verify(fs::u8path(argv[2]));
        printf(r ? "\nSetup is not complete (%d problem(s)).\n" : "\nAll files present and correct.\n", s_problems_last);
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
    std::error_code ec_start;
    const std::string start_dir = fs::absolute(fs::u8path(argv[0]), ec_start).parent_path().u8string(); // start in the setup exe's folder
    const std::string picked = fm_pick_folder(ask, start_dir, NULL);
    if (picked.empty()) { printf("No folder chosen.\n"); return 2; }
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
