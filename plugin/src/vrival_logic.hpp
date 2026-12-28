// SF6 Slots — the outfit of a V-Rival match (Learning AI, app.EGameMode 22). Pure logic, no game access (plugin/tests).
//
// V-Rival has its own outfit popup, after its character select. Read in the game's code (19/12/2026):
//   - the popup starts on what the SAVE holds for that fighter (UIPartsMatchingFighterSetting.GetInitCursorData_Default): outside
//     Battle Settings the save holds what the network may hold, so a mod outfit chosen in Battle Settings showed as Outfit 1;
//   - what the popup is left on goes into the battle's parameters (CabinetCpuBattleFlowMapParam SelfCostume / SelfColor), never
//     into the save. The battle description is built from them, and so is the request that tells the server the match starts
//     (bBattleFlow.startSendRivalAiFightStart, my_arange_costume / my_character_color): a mod outfit's number there ended the
//     match with an error, whatever the description held (the decision was only applied to the description).
//   - left with Back, the popup writes nothing: the menu keeps what it took from the save when its battle page opened;
//   - after a match the menu opens again on that match's parameters (CreateRivalAiUiReturnInfo).
// So the popup starts on what Battle Settings shows (shown_choice), the match wears what was CONFIRMED there, else what Battle
// Settings shows (stands_for), on this PC (worn_of), and the parameters get what the network may hold before anything is sent.
// They serve the rematch and the menu after the match: the choice they stood for is kept (Memory). Battle Settings' own choice
// never changes.
#pragma once

#include "carrier.hpp"

namespace slots::vrival {

constexpr int kGameMode = 22;          // app.EGameMode of a V-Rival match

// What Battle Settings would show for a fighter, from what the save holds outside the menu and the choice kept beside it
// (costumes.cpp on_menu_open does it for real)
struct Shown {
    carrier::Choice save;              // the save's outfit and colour
    int slot = 0, colour = -1;         // the choice kept (state.json's intent): the outfit worn over the save's (0: none), its colour
    bool random = false;               // that outfit is Random
    int held = 0;                      // what the save holds for that choice
    bool worn = false;                 // the outfit can be worn now (a hidden one is in no list)
    bool colour_kept = false;          // no outfit kept: the save's outfit is worn in `colour`, which the network may not hold
    int random_colour = -1;            // that outfit's colour is Random: the next one, as a game colour (-1: not Random)
};
inline carrier::Choice shown_choice(const Shown& s) {
    if (!s.slot) return { s.save.costume, s.colour_kept && s.colour >= 0 ? s.colour : s.save.colour };
    if (s.random) return { s.slot, 0 };                            // Random's Color row has one value
    if (!s.worn || s.save.costume != s.held) return s.save;        // hidden, or the save holds another choice since
    return { s.slot, s.random_colour >= 0 ? s.random_colour : s.colour >= 0 ? s.colour : s.save.colour };
}

// What a V-Rival match holds and wears for an outfit and its colour
struct Worn {
    carrier::Choice net;               // what the battle's description and parameters get (the server sees it)
    int slot = 0;                      // the outfit this PC wears over it (0: that outfit itself)
    int value = -1;                    // the colour this PC wears, as drawn (random_logic.hpp: a Color Mod entry too)
};
inline Worn worn_of(const carrier::Pick& p, int value) {
    return { { p.net_cos, p.net_col }, p.worn_cos != p.net_cos ? p.worn_cos : 0, value };
}

// The last match of a fighter: the choice its parameters stood for, and what they were given (what the network may hold)
struct Memory { carrier::Choice asked, given; };

// Where the outfit in the menu comes from: the save (its battle page opened, a stamp challenge), the popup once confirmed, the
// last match (its rematch, and the menu opened again after it)
enum class From { Save, Popup, Match };
struct Stands { carrier::Choice c; const char* why; };
// The choice a match's parameters stand for. now: what they hold; shown: what Battle Settings shows; last: the last match's
// memory, of the same fighter (null: none)
inline Stands stands_for(From from, const carrier::Choice& now, const carrier::Choice& shown, const Memory* last) {
    if (from == From::Popup) return { now, "confirmed in its outfit popup" };
    if (from == From::Match && last && now.costume == last->given.costume && now.colour == last->given.colour)
        return { last->asked, "the last match's" };
    return { shown, "Battle Settings" };
}

}  // namespace slots::vrival
