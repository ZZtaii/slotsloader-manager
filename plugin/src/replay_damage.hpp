// SF6 Slots — Replays > Settings: the Character Damage row (replay_outfits.json) and the rule that applies it. Pure, no game
// access (plugin/tests). Shared by the tab (replay_tab.cpp, replay_logic.hpp), the file (replay_outfits.hpp) and the game side
// (replay_damage.cpp).
//
// What the game does, read in its code (StreetFighter6.exe on disk, the method map of 18/11, 30/11):
//   - The battle damage on the fighters (bruises, dirt, injuries) is a component of each fighter, app.esports.PBDamageExpression,
//     made by app.PlayerBehavior.SetupAppearance only when FBattleConfig.IsDamageExp() (gBattle.Config._GameMode in the modes
//     0xF8011A of app.EGameMode: ARCADE 1, VERSUS_2P 3, VERSUS_CPU 4, DEATHMATCH 8, TEAMBATTLE 19, EXAM_CPU_MATCH 20,
//     CABINET_CPU_MATCH 21, LEARNING_AI_MATCH 22, LEARNING_AI_SPECTATE 23; the names in the exe's order, numbered from TRAINING 2,
//     RANKED_MATCH 14 and SPECTATE 25 known in game) and gBattle.Setting.IsOnline is false. The game does it in three steps:
//     new PBDamageExpression() (its .ctor: IsEnable on, its two material lists made), stored in the PlayerBehavior's field,
//     Initialize(PlayerBehavior, the fighter's player index). The component then runs from the PlayerBehavior's update (its Update,
//     whose first call finds the materials); every other mode sets that field to null, so it never runs there.
//   - app.battle.ReplayFlowMap.setupDesc writes REPLAY (24) in the replay's BattleRule.GameMode, whatever the match was: no
//     replay ever shows battle damage, the player's options whatever they are. A replay of an online match also keeps
//     gBattle.Setting.IsOnline true (seen in game 30/11, build 2).
//   - The online half of that gate is the game's choice, not a need of the component: PBDamageExpression's .ctor, Initialize,
//     Setup, Update, SetMaterial and SetMaterialParam read no gBattle.Setting, nothing of the network and no random stream; they
//     read the fighter's meshes and materials, gBattle.Mediator (Wounds, the battle's storage, GetPlayerInfo) and the option's
//     byte, and write material parameters only (read 30/11). The game's text says the effect is "not available in online
//     matchmaking battles" (GuideDescriptionMessage541); why (rollback, cost) is not written anywhere: a guess.
//   - The damage grows only while the option Character Damage (Options; app.Option.ValueType.DamageExpression 170, value 0 =
//     On; OptionManager.ValueProperty.IsDamageExpressionOn, or Event Mode's own value) is On: PBDamageExpression.Update reads it
//     at every frame. Off, the fighters stay clean even with the component.
// So the row adds REPLAY to the game's modes for a replay started with it On, and nothing else: the component is made as the game
// makes it, for the replay's fighters only, whatever the online flag the replay keeps (a replay runs here, nothing is sent). In that replay the row decides alone (Wael 30/11): the option's byte reads On for the
// length of our components' Update calls only, its own value back after each (damage_override); everywhere else the option keeps
// its meaning. Off (the default, no entry in the file): the game's own behaviour, nothing runs.
#pragma once

#include "json.hpp"

#include <cstdint>
#include <string>

namespace slots::replay {

constexpr int kModeReplay = 24;                              // app.EGameMode.REPLAY
constexpr uint64_t kGameDamageModes = 0xF8011Aull;           // FBattleConfig.IsDamageExp's modes (read 30/11)
constexpr int kDamageMakesMax = 16;                          // components made in one replay at most (two fighters, rebuilt a few times)

// FBattleConfig.IsDamageExp(): the game's own test (for the log and the tests)
inline bool game_damage_mode(int mode) { return mode >= 0 && mode < 64 && ((1ull << mode) & kGameDamageModes) != 0; }

// PBDamageExpression.Update about to run: does Options' Character Damage read On for this call? Only for one of our components
// (`ours`), in a replay armed by the row, its battle in mode REPLAY. Any other call: the game's own value, untouched.
inline bool damage_override(bool armed, int mode, bool ours) { return armed && ours && mode == kModeReplay; }

// The game side's decision for a fighter just built. `armed`: a replay set up with the row On and not ended; `has`: the fighter
// already has a component (the game made one); `ids_ok`: the fields read in the game's code are where its code reads them.
// `online` (gBattle.Setting.IsOnline) is only told: in REPLAY it decides nothing (see above).
enum class DamageWhy { Make, Off, NotArmed, Has, NotReplay, GameDoes, BadPlayer, Fields, Cap, NotOnline, IsReplay, Broken, Count };
inline DamageWhy damage_decide(bool row_on, bool armed, bool has, int mode, bool /*online*/, int player, bool ids_ok, int made) {
    if (!row_on) return DamageWhy::Off;
    if (!armed) return DamageWhy::NotArmed;
    if (has) return DamageWhy::Has;
    if (!ids_ok) return DamageWhy::Fields;
    if (game_damage_mode(mode)) return DamageWhy::GameDoes;  // (the game would have made it: never two)
    if (mode != kModeReplay) return DamageWhy::NotReplay;
    if (player < 0 || player > 1) return DamageWhy::BadPlayer;
    if (made >= kDamageMakesMax) return DamageWhy::Cap;
    return DamageWhy::Make;
}
inline const char* damage_why_text(DamageWhy w) {
    switch (w) {
    case DamageWhy::Make:      return "made";
    case DamageWhy::Off:       return "the row is Off";
    case DamageWhy::NotArmed:  return "no replay of ours is set up";
    case DamageWhy::Has:       return "the fighter has one already";
    case DamageWhy::NotReplay: return "the battle's game mode is not REPLAY";
    case DamageWhy::GameDoes:  return "the battle's game mode has the game's own battle damage";
    case DamageWhy::BadPlayer: return "the fighter's player index is not 0 or 1";
    case DamageWhy::Fields:    return "the game's fields are not where its code read them (a game update?)";
    case DamageWhy::Cap:       return "too many made in this battle";
    case DamageWhy::NotOnline: return "the battle is not an online one";
    case DamageWhy::IsReplay:  return "a replay (Replays > Settings' row decides there)";
    case DamageWhy::Broken:    return "the game's damage code threw earlier: off until the game restarts";
    case DamageWhy::Count:     break;
    }
    return "?";
}

// ---- Options' "Character Damage Online" row (Wael 02/12): the same component in every live online battle ----
// The game leaves it out of every online battle (the IsOnline half of IsDamageExp, and no online mode in its list); the
// component reads nothing of the network (above), so made here for the fighters of a battle whose gBattle.Setting.IsOnline is
// true and whose mode is not REPLAY (a replay of an online match keeps the flag; its own row decides there): Ranked, Casual,
// the Battle Hub, Custom Room, spectating. Only this PC's view: nothing is sent, the opponent's game shows what its own options
// say. A component made here is touched by nothing else of the battle (it writes material parameters only).
inline DamageWhy online_decide(bool row_on, bool broken, bool has, int mode, bool online, int player, bool ids_ok, int used) {
    if (!row_on) return DamageWhy::Off;
    if (!online) return DamageWhy::NotOnline;
    if (mode == kModeReplay) return DamageWhy::IsReplay;
    if (broken) return DamageWhy::Broken;
    if (has) return DamageWhy::Has;
    if (!ids_ok) return DamageWhy::Fields;
    if (game_damage_mode(mode)) return DamageWhy::GameDoes;  // (never two)
    if (player < 0 || player > 1) return DamageWhy::BadPlayer;
    if (used >= kDamageMakesMax) return DamageWhy::Cap;
    return DamageWhy::Make;
}

// Options' Character Damage byte for the length of one PBDamageExpression.Update: 1 (On), 0 (Off), or -1 = left as it is.
// Only for one of our components (`ours`). A replay's: On while the replay is armed (damage_override). An online battle's: the
// online row's value, so the row decides alone there too (Off: the fighters stay clean, whatever Options' row says).
inline int damage_byte(bool ours, int mode, bool replay_armed, bool online_on) {
    if (!ours) return -1;
    if (mode == kModeReplay) return damage_override(replay_armed, mode, true) ? 1 : -1;
    return online_on ? 1 : 0;
}

// The online row's values: the game's own Show (1) / Hide (2), in the order of Options > Character Damage; Hide by default
// (what every online battle does by itself). settings.json "online_damage": true for Show.
inline bool online_damage_from_choice(int64_t choice) { return choice == 1; }
inline int online_damage_choice(bool on) { return on ? 1 : 2; }

// The row's values as Options > Character Damage writes them, in its order: Show (its value 0), Hide (1); ours starts on Hide
// (no damage: what every replay does by itself). The words are the game's own (words.hpp G::DamageShow / G::DamageHide, the
// option's value list read in its .user file); English here for the log. The file keeps "battle_damage": "on" for Show.
inline const char* damage_value_english(bool show) { return show ? "Show" : "Hide"; }
// Left / Right on the row: two values, either key turns it
inline bool damage_cycle(bool on, int /*dir*/) { return !on; }

// ---- the file: "battle_damage": "on"; absent (or anything else): Off, the game's own ----
inline bool parse_damage(const Json& root) {
    const Json* d = root.get("battle_damage");
    return d && d->kind == Json::String && d->s == "on";
}
// The file's entry; "" for Off, so a file never touched stays as it was
inline std::string damage_json(bool on) { return on ? std::string("\"battle_damage\": \"on\"") : std::string(); }

}  // namespace slots::replay
