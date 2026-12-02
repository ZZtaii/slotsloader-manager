// SF6 Slots -- music titles are never squeezed (music_titles.cpp).
#pragma once

namespace slots::musictitles {

// Every LateUpdateBehavior, after namescroll::frame. Nothing but a registry check every 15 frames while no music list is on screen.
void frame();

}  // namespace slots::musictitles
