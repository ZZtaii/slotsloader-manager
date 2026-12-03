// SF6 Slots — the 3D fighter preview: Battle Settings' fighter capture room, borrowed (capture_preview.cpp).
//
// The room is one (app.worldtour.CaptureRoomObserver's type 5) and its render target is one, so the room has ONE owner at a
// time: Replays > Settings' character page (replay_tab.cpp) or Training's pause menu popup "P1 / P2 Character Select"
// (popup_preview.cpp). An owner claims it (want() claims too), drives it each frame while its screen is up (frame()), and
// gives it back when its screen goes (stop()). Another owner's claim is refused while the room is held, unless its owner
// stopped following it (no want / frame for kStale frames: its screen went without a word): the room is then given back
// and handed over (logged). Each owner keeps its own failures (kTries: no model for that owner for the rest of the session).
// Game thread only (LateUpdateBehavior).
#pragma once

#include "slots.hpp"

#include <string>

namespace slots::capture {

enum Owner { kNobody = 0, kReplays = 1, kPopup = 2 };

// `who` holds the room now (it was free, or already who's, or its owner stopped following it): true
bool claim(Owner who);
Owner owner();
// The fighter `who` wants shown (fid 0: none): claims the room first (nothing when refused)
void want(Owner who, int fid, int cos, int col, const std::string& cm);
// Each frame while `who`'s screen is up: the room follows the wanted fighter (nothing when `who` is not the owner)
void frame(Owner who);
// The room's model shows exactly what `who` wants (its fighter, outfit, colour, Color Mod entry; ready)
bool showing(Owner who);
// The room's fighter (app.worldtour.CaptureRoomFighter) while `who` holds the room and it has one, else nullptr (checked alive)
Obj* fighter(Owner who);
// `who`'s screen went: the room given back, the Color Mod's preview request cleared, the room free. Nothing when another owner
// holds it.
void stop(Owner who, const char* why);
// The room's render target (RTT_MatchingFighterSetting.rtex) as a RenderTargetTextureResourceHolder, held for the session;
// nullptr when it cannot be made
Obj* rtt();

}  // namespace slots::capture
