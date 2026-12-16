// SF6 Slots -- native plugin: the Test Room's input handshake (handshake.cpp; the rules: handshake_logic.hpp). A live Test Room
// match applies the room's values only once both players' mods said so through the match's own inputs, on round 1's READY.
#pragma once

#include <cstdint>

namespace slots::hs {

// What throw_kd.cpp's step read this frame (game thread)
struct Frame {
    bool battle = false;               // an online Custom Room battle (game mode 17), or the offline test's battle (test)
    bool test = false;                 // settings.json "hs_offline_test": an offline Versus, the handshake run and told, never applied
    uintptr_t pl0 = 0, pl1 = 0;        // its fighters
    bool room = false;                 // the room read as a Test Room this frame (room_battle >= 0), with its values
    int n = -1, p = -1, x = -1, r = -1;
};
// What the step may use
struct Out {
    bool held = false;                 // a Test Room match under the handshake: the room's values only through apply
    bool apply = false;                // decided, both patterns seen: n / p / x / r (the room's, frozen at the decision) apply
    int n = -1, p = -1, x = -1, r = -1;
    int result = -1;                   // for the match's replay: -1 not decided, 0 nothing applied, 1 applied
    const char* why = "";              // held and not applied: why (for the log lines of what is given back)
};
// Every frame of the battle side (throw_kd.cpp's step), game thread
Out update(const Frame& f);
// Once, with throw_kd.cpp's hooks: the record hook (app.sCommand.UpdateCommandKey) and the send hook (via.network.BattleInput.
// updateInput); a missing one: the handshake off (nothing ever applies in a live Test Room), said once
void install_hooks();

}  // namespace slots::hs
