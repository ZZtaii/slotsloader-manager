// SF6 Slots -- long names scroll inside their place instead of being squeezed or cut (name_scroll.cpp, scroll_logic.hpp).
#pragma once

#include <cstdint>
#include <string>

namespace slots::namescroll {

// Every LateUpdateBehavior: the Costume rows and the Opponent Outfit summary, on their screens. A look every 15 frames while none is up:
// registry reads only.
void frame();

// After LateUpdateBehavior: a Costume row's sliding name back where it was slid, if the game's focus animation moved it this frame, before it is
// drawn. Looks at nothing while no row's name slides.
void post_frame();

// One text, found this frame (R35): measured, and slid when it is wider than its place; left as the game has it when it fits. `width`: its
// place's width, 0 its region's. `poll`: frames between looks while it isn't moving (1 for a text the game writes itself).
// `allowed` false, or the text hidden: put back as it was found. From LateUpdateBehavior only, as all of this.
void drive(void* text, float width = 0, uint32_t poll = 1, bool allowed = true);
// The same for the value of a spin row (an Options row: the arrows p_MouseDecideOperable_L / _R under `row`): its place runs between
// its arrows, as on a Costume row
void drive_row(void* text, void* row, bool allowed = true);
// Back as it was found, and measured again next time (before moving it or changing its text by other means)
void release(void* text);
// The same, unless it already holds this text
void release_unless(void* text, const std::string& message);
// The scroller holds it: its region, alignment and place are not to be written meanwhile.
bool busy(void* text);
// The same, for a text placed by its left point, whose place may change: `x`, `y` is where it should be now.
bool busy(void* text, float x, float y);
// What this control measured for this text; -1 not yet. 0: it could not be measured.
float known_width(void* text, const std::string& message);
// While it slides: where the game has it (its Position and control point as found) and its place's left edge, in its parent's units
// (a copy laid out on it, rto_select.cpp's arrows, keeps to these). false: it isn't sliding (its own are the game's)
bool home(void* text, float pos[3], int* control_point, float* place_left);

// A row of a game list (music_titles.cpp): as drive, but a text wider than its place slides only while `move` (the focused row);
// otherwise it stays at its start, clipped at its place's edge, at full size. `poll` > 1: a text at rest (fits, or held at its
// start) is looked at once every `poll` frames.
// `check_visible` false: the caller decided the row is in service by the game's own test (its ListIndex): ActualVisible not asked.
void drive_list(void* text, bool move, uint32_t poll, bool check_visible = true);
// What the scroller holds on this text now: 0 nothing (as the game has it), 1 measuring, 2 full size (fit off, inside its place),
// 3 clipped at its start (not moving), 4 sliding
int state_of(void* text);
// Its state dropped without touching it: the control is gone (its screen closed and freed)
void forget(void* text);
// For a module that drives texts without frame() having run this LateUpdateBehavior (its own gate off): the frame count moves on
void tick();
// What the scroller holds on this text, for a diagnostic log line: found (its control point, alignment, fit, region as found),
// measured width of its title, settled / measuring / sliding. Its own state only: the text is not read.
std::string describe(void* text);

}  // namespace slots::namescroll
