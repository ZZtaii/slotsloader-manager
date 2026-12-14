// SF6 Slots -- Master Volume above the game's top (master_gain.cpp, master_gain_logic.hpp): the row goes to 20, 11..20 = the game
// at 10 plus a gain on what the game sends to the sound card, limited at -1 dBFS.
#pragma once

namespace slots::mastergain {

// Every LateUpdateBehavior: installs the sound-card stage once (first frames), keeps the Master Volume row at 0..20 while the
// Audio options page is up. Nothing else read.
void frame();

// The Master Volume level (0..20) the stage follows: 10 and below = the game alone
void set_level(int level);

}  // namespace slots::mastergain
