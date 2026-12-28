// SF6 Slots -- Drive Impact Sonar (di_sonar.cpp; the rules, the schedule and the ping's sound: di_sonar_logic.hpp). Options > Audio,
// Basic Sound Settings, right under Training Music Volume: a value 0..10 (0 = Off, the default; v = the pings at v / 5 of the first
// On / Off row's level). Above 0: 7 rising sonar pings are added to the game's own sound at the DI's frames 0, 4 ... 24, offline and
// online, both players. No game call is hooked: the fighters' action frames are read, the pings mixed in master_gain.cpp.
#pragma once

#include <cstddef>
#include <cstdint>

namespace slots::disonar {

// Once, from the plugin's first hooks (main.cpp): the file, the battle's fields and the volume options found (nothing hooked)
void setup();
// Every LateUpdateBehavior (main.cpp's frame list), game thread: the row, and while it is above 0 the battle's two fighters read (their
// action and frame), the pings sent to the render thread. Off: the row only (every 30 frames).
void frame();
// The core's on_value (nsfw_option.cpp hands it on, game thread): true when `entry` is the row's
bool on_value(int64_t entry, int64_t value);

// ---- the render thread (master_gain.cpp's ReleaseBuffer): never blocks ----
// The row is above 0 and everything is ready: the main output is picked and the pings are mixed
bool render_on();
// A ping waits or rings
bool render_busy();
// Adds the pings into `frames` interleaved float frames of the main output (before the stage's gain)
void render_mix(float* data, size_t frames, uint32_t channels, uint32_t rate);

}  // namespace slots::disonar
