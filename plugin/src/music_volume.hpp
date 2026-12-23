// SF6 Slots -- music volume per track (music_volume.cpp): Y in the Music Player sets the focused track's volume; every music start
// plays at its track's volume, wherever it plays.
#pragma once

#include <cstdint>

namespace slots::musicvol {

// Every LateUpdateBehavior: the hooks' code check then the hooks (first frames), then the music starts and stops the hooks saw,
// and the Music Player's keys while its Wait state runs. Nothing else read while no music starts and the Music Player is not up.
void frame();

// The menus' Y (pad Y, or the key the game gives it, T by default) is held now, read the way the Music Player reads it (one copy of the
// technique: fg_training.cpp uses it). Game thread; reads the key bindings once.
bool menus_y_held();
// The core's on_value for the plugin's option rows (nsfw_option.cpp hands it on, game thread): true when `entry` is the Training
// Music Volume row's (Options > Audio, a slider 0..10: music_volumes.json's "training", every music in offline Training at value / 10)
bool on_value(int64_t entry, int64_t value);
// +1 each time the Training Music Volume row is made (again): a row placed after it in the same section is made again after it, to
// stay right under it (di_sonar.cpp). Game thread.
int row_serial();

}  // namespace slots::musicvol
