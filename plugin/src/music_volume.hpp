// SF6 Slots -- music volume per track (music_volume.cpp): Y in the Music Player sets the focused track's volume; every music start
// plays at its track's volume, wherever it plays.
#pragma once

namespace slots::musicvol {

// Every LateUpdateBehavior: the hooks' code check then the hooks (first frames), then the music starts and stops the hooks saw,
// and the Music Player's keys while its Wait state runs. Nothing else read while no music starts and the Music Player is not up.
void frame();

}  // namespace slots::musicvol
