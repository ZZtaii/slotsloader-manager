// SF6 Slots — native plugin: Options' "Parry Drive Rush Specials" row (raw_dr.cpp; the rules and what the game does:
// raw_dr_logic.hpp).
#pragma once

#include <cstdint>

namespace slots::rawdr {

// "Parry Drive Rush Specials": 0 Game (the game's own), 1 Blocked (offline Training and Versus). At start and at each change
// (nsfw_option.cpp), game thread.
void set_row(int v);
// -1 until set_row / settings.json gave it
int row();
// Each frame from throw_kd.cpp's step (game thread), the gate decided there: `want` 1 = specials blocked during a raw Drive Rush
// now (the row offline, a room's value, a replay's), `src` where the value comes from; the battle's two fighters (cPlayer, 0: no
// battle). 0: everything ours given back, except with `keep` (an online battle): in force for these fighters, it stays until the
// battle ends or its fighters change.
void update(int want, const char* src, uintptr_t pl0, uintptr_t pl1, bool keep);
// Once at start (throw_kd.cpp's install_hooks): the input check's hook (nBattle.cPlayer.checkCommandCondition: a special whose input
// was entered during the raw Drive Rush refused; raw_dr_logic.hpp)
void install_hooks();
// Something of ours is in the game's data now (the gate has to keep running)
bool active();
// throw_kd.cpp cannot read the battle any more (off until the game restarts): everything given back, off too
void off(const char* why);

}  // namespace slots::rawdr
