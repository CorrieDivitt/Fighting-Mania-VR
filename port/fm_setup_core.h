/* fm_setup_core.h - the setup checks and extraction of fm_setup_core.cpp, used by the
 * setup exe (fm_setup.cpp) and the launcher (fm_launcher.cpp). One call at a time (static state). */
#pragma once
#include <filesystem>
#include <string>

namespace fmsetup {
struct Info { const char *title, *zip, *chd, *chd_where; };
struct Result { int rc = 1; std::string log, problems; };   /* rc 0 = ready; problems = "- ..." lines */
const Info &info(int game);                                  /* game 0 = Fighting Mania, 1 = Punch Mania 2 */
Result run(int game, const std::filesystem::path &src, const std::filesystem::path &out);   /* check + write */
Result check(int game, const std::filesystem::path &out);                                   /* check an existing setup */
bool present(int game, const std::filesystem::path &src);   /* is this game's MAME zip anywhere under src */
}
