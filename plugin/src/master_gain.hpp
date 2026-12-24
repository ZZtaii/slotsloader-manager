// SF6 Slots -- Master Volume above the game's top (master_gain.cpp, master_gain_logic.hpp): the row goes to 20, 11..20 = the game
// at 10 plus a gain on what the game sends to the sound card, limited at -1 dBFS.
#pragma once

#include <string>

namespace slots::mastergain {

// Every LateUpdateBehavior: installs the sound-card stage once (first frames), keeps the Master Volume row at 0..20 while the
// Audio options page is up. Nothing else read.
void frame();

// The Master Volume level (0..20) the stage follows: 10 and below = the game alone
void set_level(int level);

// For the Drive Impact Sonar (di_sonar.cpp), whose pings are added in this stage. The sound-card stage is in place:
bool installed();
// The output the pings go into: the shared client (format known, not refused) writing the most non-silent frames, picked by the render
// threads while the sonar asks for it (disonar::render_on). True when one is picked and wrote within the last 500 ms. Any thread.
bool main_alive();
// The picked output changed since the last call (game thread, for the log): its description in `desc`
bool main_changed(std::string& desc);

}  // namespace slots::mastergain
