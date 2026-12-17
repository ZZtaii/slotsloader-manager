// SF6 Slots — the voice mods of reframework\sound_mods as choices of the game's own Character-Specific Settings (voice_choice.cpp)
#pragma once

#include <cstdint>

namespace slots::voicechoice {

void frame();               // every LateUpdateBehavior: its own gate (nothing without a voice mod; a look every 15 frames otherwise)
void tick(uint32_t events); // the plugin's events: the title left (the game's settings read again, the choices served)

}  // namespace slots::voicechoice
