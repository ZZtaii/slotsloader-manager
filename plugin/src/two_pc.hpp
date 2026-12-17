// SF6 Slots -- native plugin: the first 2-PC Test Room match's diagnostics (two_pc.cpp), settings.json "two_pc_diag" (off when
// missing). Read only: no hook, no write into the game, no input.
#pragma once

#include <cstdint>
#include <string>

namespace slots::twopc {

// settings.json "two_pc_diag" (true / 1) or "two_pc_vanilla", read again every 600 frames. Game thread.
bool on();

// The battle as throw_kd.cpp's step read it this frame (game thread)
struct Battle {
    bool present = false, online = false;
    bool custom_room = false;          // the game mode is CUSTOM_ROOM (17)
    bool live_room = false;            // a live Test Room battle (online, the room's values read: room_n >= 0)
    int mode = -1;
    uintptr_t pl[2] = {};
    int n = -1, p = -1, x = -1, r = -1;   // the room's values in force (Throw Knockdown, Protection, Distance, Parry Drive Rush Specials)
    uint32_t bits = 0;                 // the room's OtherSettingsBit
    bool bits_ok = false;
};
// Each frame from throw_kd.cpp's step: the sync log (a live Test Room battle) and the probe at a Custom Room battle's start
void battle(const Battle& b);
// Each frame from throw_kd.cpp's frame (before its own gate): the setting, and the probe when seated in a room
void frame();
// A line of another part (the input handshake's decision: handshake.cpp) into the live sync log, with the time (game thread)
void event(const std::string& line);

}  // namespace slots::twopc
