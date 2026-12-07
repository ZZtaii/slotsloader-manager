// SF6 Slots — Replays > Settings: the Faster Replay row (replay_faster.cpp). On: every replay skips its parts that are not the fight.
#pragma once

namespace slots::replayfaster {

// The page's bit mask (replay_logic.hpp kFasterIntros...), at start and at each change (game thread). The hooks are installed the
// first time a bit is On; each acts only while its own bit is set and a replay is running.
void set(int mask);

}  // namespace slots::replayfaster
