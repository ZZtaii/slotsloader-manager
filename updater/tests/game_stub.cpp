// game_stub.cpp -- update_host_test.exe only: the game's side of the updater (update_game.hpp) without the game. No screen (flow -1:
// never a menu, so no box and no clean-up), no box, no strip. ticker_prepare (called by the host as a check starts, on the game thread,
// before the check's worker) can turn Disable Online on: the player doing it while the check starts (update_host_test, case 4).
#include "../src/update_game.hpp"
#include "../../common/online_gate.hpp"

bool g_stub_disable_on_check = false;   // update_host_test sets it
int g_stub_checks = 0;                  // checks started (ticker_prepare calls)

namespace sf6up::game {
bool box_open(const std::string&, const std::string&, Buttons, const std::string&, const DetailsKey&) { return false; }
bool box_open_ex(const std::string&, const std::string&, Buttons, const std::string[3], int, int, const DetailsKey&) { return false; }
int box_poll() { return -1; }
void box_drop() {}
bool box_is_open() { return false; }
bool ticker(const std::string&, double) { return false; }
bool ticker_prepare() {
    ++g_stub_checks;
    if (g_stub_disable_on_check) sf6online::gate().set_player_disabled(true);
    return false;
}
void ticker_text(const std::string&) {}
Kept ticker_keep(const std::string&) { return Kept::Gone; }
std::string ticker_stats() { return {}; }
std::string ticker_why() { return {}; }
int32_t flow_id() { return -1; }
bool in_battle() { return false; }
bool game_dialog_up() { return false; }
std::string language() { return "en"; }
std::string package_version(const KnownPackage&, const std::wstring&) { return {}; }
}  // namespace sf6up::game
