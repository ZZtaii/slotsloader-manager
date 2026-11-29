#pragma once
// Added music: only the game's own track numbers leave the PC (music_guard.cpp; OFF until checked in game)
#include <cstdint>

namespace slots::musicguard {
void frame();                         // each frame: the hooks' code check, then the hooks (nothing while OFF)
bool is_added_track(int64_t id);      // a number of the added music's range (series 900 and up)
}  // namespace slots::musicguard
