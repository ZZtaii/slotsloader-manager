// SF6 Slots -- Fighting Ground list: Y (pad) / T (keyboard) opens the game's own "Training Mode Shortcut" box; Yes starts Training
// with the last Training setting, the way the main menu's shortcut does (fg_training.cpp).
#pragma once

namespace slots::fgtraining {

// Every LateUpdateBehavior (game thread). Nothing is read while the Fighting Ground list is not the flow on top.
void frame();

}  // namespace slots::fgtraining
