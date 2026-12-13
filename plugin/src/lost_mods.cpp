// SF6 Slots -- the outfits the Slots Loader could not build again, said to the player once per game start at the main menu
// (lost_mods_logic.hpp). The box is the game's own message box with OK, opened and read exactly as the suite's update offer
// (updater/src/update_game.hpp box_open / box_poll), on the screen the update offer uses: the main menu, the first flow held 5 s
// without a battle after the title (update_host.cpp watch_screen), no box of the game's already up. Never during a fight.
// Shown again at the next start as long as the loader lists them; nothing is written.
#include "lost_mods_logic.hpp"
#include "slots.hpp"
#include "../../updater/src/update_game.hpp"

namespace slots::lostmods {

namespace {

enum class St { Start, Wait, Up, Done };
St g_st = St::Start;
std::vector<std::string> g_names;
uint64_t g_frames = 0, g_since = 0;
int32_t g_flow = -2, g_home = -1;
int g_fails = 0;
constexpr uint64_t kPollEvery = 30;     // frames between two looks at the screen
constexpr uint64_t kStableFrames = 300; // a screen held 5 s: the player is in a menu
constexpr const char* kList = "reframework/data/SF6_Costumes_Data/overdrive_needs_reinstall.json";

}  // namespace

void frame() {
    if (g_st == St::Done) return;
    ++g_frames;
    if (g_st == St::Up) {
        const int r = sf6up::game::box_poll();
        if (r == -1) return;
        logf("lost outfits: the box was closed (%d)", r);
        g_st = St::Done;
        return;
    }
    if (g_frames % kPollEvery != 0) return;
    if (g_st == St::Start) {   // the loader has built before the game's first frame: its list is final
        g_names = gone_names(read_file(kList));
        if (g_names.empty()) { g_st = St::Done; return; }
        logf("lost outfits: %d mod(s) whose files are no longer on this PC, said at the main menu", (int)g_names.size());
        g_st = St::Wait;
    }
    const int32_t id = sf6up::game::flow_id();
    if (id != g_flow) { g_flow = id; g_since = g_frames; }
    if (id < 0 || g_frames - g_since < kStableFrames) return;
    if (g_home < 0) {
        if (sf6up::game::in_battle()) return;
        g_home = id;
    }
    if (id != g_home || sf6up::game::box_is_open() || sf6up::game::game_dialog_up()) return;
    if (sf6up::game::box_open(box_text(g_names), words::tr(words::W::LostTitle), sf6up::game::Buttons::Ok)) {
        logf("lost outfits: box shown");
        g_st = St::Up;
    } else if (++g_fails >= 5) {
        logf("lost outfits: the game's message box could not be opened: nothing said this time");
        g_st = St::Done;
    }
}

}  // namespace slots::lostmods
