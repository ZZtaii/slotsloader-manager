// SF6 Slots -- Options' "Throw Knockdown" row and the Custom Room's Test Room (throw_kd.cpp): the values, the gate, the throws'
// walk, the shortening and the room's marker. Pure, no game access (plugin/tests/throw_kd_test.cpp).
//
// Wael 14-15/12: the neutral throw (LP+LK, every fighter) knocks down for N frames less, N chosen on the row: Off (the default),
// -1 ... -30 frames (one frame a step, Wael 15/12). Offline Training (app.EGameMode 2), Versus 2P (3) and Versus vs CPU (4), with gBattle.Setting.IsOnline
// false; online, only a Custom Room battle in a slot its creator made a "Test Room" (below), with the N of the creator's row
// (never the player's own). Every other throw, command grabs, supers and every other move are untouched.
//
// What the game does, measured in game on 14-15/12 (Ryu, Akuma, Zangief, Luke, Jamie). Wael 15/12: ONLY the neutral LP+LK
// throw, the one the Distance Viewer lists; every other throw (back throw, directional variants) is left alone.
//   - the neutral throw's attempt action is the THROW row of tlr::kMoves (traininglab/src/ranges_table.hpp, generated from the
//     game's files and regenerated after a game patch: one table for the suite): 715 for everyone but Zangief (716) and Guile
//     (700). Its BranchKeys of Type 36 lead to its catch actions (Zangief 716 -> 743 / 745); the walk goes on from those along
//     any BranchKey into the actions 700..799 (Zangief 743 -20-> 746, 745 -20-> 747), never back through the attempt (its
//     Type 63 branches are the directional variants: the back throw...). A reached action holding a CharacterAsset.LockKey of
//     Type 2 releases the opponent: its Param02 is the RELEASE hit id, a key of that same fighter's cPlayer.mpHitDataAdrs (Ryu
//     720: Type 2 at frame 54, 116). Command grabs are never reached.
//   - every row of that HIT_DT_TBL (param[] and common[]) carries the same MoveTime / DownTime (Ryu: 116 / 117 forward 19 / 5).
//   - after the release, the knockdown is (MoveTime + 1) frames of flight, DownTime frames on the ground (the game makes a
//     DownTime under 3 into 3) and a fixed 30-frame wake-up. Ryu's forward throw on Akuma, MoveTime 19 -> 9 and DownTime 5 -> 1
//     (3 on the ground, 10 of flight): +17F -> +5F on the Frame Meter; the module at -10: +17F -> +7F (Akuma on Ryu +28F ->
//     +18F, 15/12). A throw whose fall is inside its own hold action (rows at 1 / 1) cannot be shortened this way: its rows stay.
// So N frames come off the ground first (never under 3), the rest off the flight (never under 1). A row already at or under
// those floors keeps its value: the row only ever shortens.
//
// The Test Room (Wael's goal, proven by hand in Lua on 15/12): Custom Room > Create Room's 4 Battle Slot rows get a 4th value
// after the game's One on One, Extreme Battle and Training. The room is created as the game's One on One there, and its
// other_settings_bit (kept by Capcom's server, echoed in RoomInfo.OtherSettingsBit) carries the marker: bit 24 + k for each
// Test Room slot k (0..3, = booth k + 1) in bits 24..27, N in bits 16..23 (the exact frames, 0..30) and the Throw Protection P
// in bits 28..31 (0 = the game's own, 1..15; the game's own bits are the low ones: NoTicker, NoWatchKeyDisplay, BlindPick, never
// touched): the creator's own "Throw Knockdown Online" (Wael 15/12: -10 F by default) and "Throw Protection Online" rows when
// the room is created or its master saves Change Room Settings. Both at Off / Game: the slots stay marked (and labelled) but
// nothing is changed in their battles. A room made by the build of 15/12 morning (0x21000000) reads as N 0, P 2.
//
// Throw Protection (Wael 15/12: KOF gives 9-11 frames, SF6 1-2), on WAKE-UP only (Wael after his test: every other case keeps
// the game's own): the frames a fighter getting up cannot be thrown, the game's cPlayer.catch_muteki (throws refused while it is
// > 0, sGame::catch_cond_dmg; counted down once a frame by pl_mov2 before the state functions). The game writes 2 when a fighter
// leaves the GETUP state for a free one (act_st_set's free transition); on the first free frame the counter reads 1: 1 protected
// frame (measured 15/12, the game alone). So P + kWakeUpExtra (P + 1) written there instead gives P protected frames counted from
// the first free frame (P 1 = the game's own 2).
//
// Throw Distance (Wael 15/12, "B": the engine way): the neutral throw's victim ends X cm further from the thrower, every fighter.
// At the release (cPlayer.setDamageInfo with one of the thrower's neutral release rows, the hit check of the release frame):
// a real flight (MoveTime 2+, MoveDest.x >= 0) carries X more (damage_info.dest.x + flight_carry: the game's own flight, s6_damage.cpp:
// 331-362, moves (t + 1) / t cm per cm of dest.x, so dest.x takes the whole cm that travel X) when all of it ends before the stage wall; else the flight stays the game's and the whole X moves the thrower back
// (flight_split: the game does not hold a thrown victim at the wall while it flies, so the wall's refusal cannot be read frame
// by frame, and a victim the release left at the wall loses the cm its own next move, a back rise, takes there at Game); any other release
// moves the victim X away at once (pos, start_pos, act_root),
// the game's wall check (pl_range_ck_imm) correcting it, and what the wall refused moves the thrower back, as the game does when
// a throw lets go at a wall (pl_catch_out, s2_lock.cpp:767-774: the wall correction of one moves the other). The marker's
// bits 8..15: X / 5 (0..20; the game's own use of these bits is UNVERIFIED). Every player's game reads N from the room, never
// from its own rows, so both run the same throws (rollback stays in sync). A player without the mod sees a normal One on One slot.
// The Training Test Room (Wael 15/12): a 5th value, a Training cabinet whose marker bit is set the same way (the cabinet's kind
// tells which of the two it is). A room's training area is offline Training (mode 2: a Training cabinet, or "Go to Solo Training"
// while seated at any cabinet): there the room's N replaces the player's row when the cabinet sat at is marked. A Test Room
// match's replay (mode 24, its key as Replay Outfits' journal computes it) takes the N its match was played with, kept in
// throw_kd_matches.json when the match ends (the key needs the rounds played, known only then).
#pragma once

#include "../../traininglab/src/ranges_table.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace slots::throwkd {

constexpr int kModeTraining = 2, kModeVersus2P = 3, kModeVersusCpu = 4;   // app.EGameMode
constexpr int kModeCustomRoom = 17;                                     // app.EGameMode CUSTOM_ROOM
constexpr int kModeReplay = 24;                                         // app.EGameMode REPLAY
constexpr uint32_t kThrowFirst = 700, kThrowLast = 799;                 // the walk stays in these actions
constexpr int kCatchBranch = 36;              // CharacterAsset.BranchKey.Type from the attempt to its catch actions
constexpr int kLockRelease = 2;               // CharacterAsset.LockKey.Type of the release: Param02 = the release hit id
constexpr int kDownFloor = 3;                 // the game's own floor of DownTime
constexpr int kFlightMin = 1;                 // ours: the flight is never taken under 1
constexpr int kWakeUp = 30;                   // the fixed wake-up after the ground time
constexpr int kMaxFrames = 30;                // the rows' values: Off, -1 F ... -30 F (one frame a step)
constexpr int kChoices = kMaxFrames + 1;
constexpr int kOnlineDefault = 10;            // "Throw Knockdown Online"'s default (Wael 15/12); "Throw Knockdown"'s is Off
constexpr int kMaxProtect = 15;               // Throw Protection's values: Game (0, the game's own), 1 F ... 15 F
constexpr int kProtChoices = kMaxProtect + 1;
constexpr int kGameProtect = 2;               // the game's own catch_muteki when a fighter gets free
constexpr int kWakeUpExtra = 1;               // the wake-up's 2 reads 1 on the first free frame (measured 15/12): P + 1 gives P
constexpr int kMaxDistance = 200;             // Throw Distance's values: Game (0), +5 cm ... +200 cm (Wael 15/12)
constexpr int kDistStep = 5;                  // +5 ... +100 by 5,
constexpr int kDistFineMax = 100;
constexpr int kDistCoarseStep = 10;           // then +110 ... +200 by 10: 31 choices (41 choices crashed the game at start, 15/12)
constexpr int kDistChoices = 1 + kDistFineMax / kDistStep + (kMaxDistance - kDistFineMax) / kDistCoarseStep;
constexpr int kFlightMinTime = 2;             // a release row with this MoveTime or more is a real flight

// settings.json "throw_kd" / "throw_kd_online": the frames, clamped to 0..30 ("throw_kd_online" missing: kOnlineDefault)
inline int sanitize(int64_t n) { return n < 0 ? 0 : n > kMaxFrames ? kMaxFrames : static_cast<int>(n); }
// A row's value (1-based, the core's choice: 1 Off, 2 -1 F ... 31 -30 F) <-> the frames taken off
inline int frames_of_choice(int64_t choice) { return choice >= 1 && choice <= kChoices ? static_cast<int>(choice - 1) : 0; }
inline int choice_of_frames(int n) { return sanitize(n) + 1; }
// settings.json "throw_prot" / "throw_prot_online": 0 (Game) .. 15, clamped; the rows' choice: 1 Game, 2 = 1 F ... 16 = 15 F
inline int sanitize_prot(int64_t p) { return p < 0 ? 0 : p > kMaxProtect ? kMaxProtect : static_cast<int>(p); }
inline int prot_of_choice(int64_t choice) { return choice >= 1 && choice <= kProtChoices ? static_cast<int>(choice - 1) : 0; }
inline int choice_of_prot(int p) { return sanitize_prot(p) + 1; }
// settings.json "throw_dist" / "throw_dist_online": cm, 0 (Game) .. 200 (clamped), rounded down to a row value (5 up to 100,
// 10 above); the rows' choice: 1 Game, 2 = +5 cm ... 21 = +100 cm, 22 = +110 cm ... 31 = +200 cm
inline int sanitize_dist(int64_t cm) {
    if (cm <= 0) return 0;
    if (cm >= kMaxDistance) return kMaxDistance;
    if (cm <= kDistFineMax) return static_cast<int>(cm / kDistStep * kDistStep);
    return kDistFineMax + static_cast<int>((cm - kDistFineMax) / kDistCoarseStep * kDistCoarseStep);
}
inline int dist_of_choice(int64_t choice) {
    constexpr int fine = kDistFineMax / kDistStep + 1;   // 21 = +100 cm
    if (choice < 1 || choice > kDistChoices) return 0;
    if (choice <= fine) return static_cast<int>(choice - 1) * kDistStep;
    return kDistFineMax + static_cast<int>(choice - fine) * kDistCoarseStep;
}
inline int choice_of_dist(int cm) {
    const int v = sanitize_dist(cm);
    return v <= kDistFineMax ? v / kDistStep + 1 : kDistFineMax / kDistStep + 1 + (v - kDistFineMax) / kDistCoarseStep;
}

// The push at a release that is not a flight, against the wall: `push` the move asked (signed, away from the thrower), `corr`
// what the game's wall check moved the victim back (pl_range_ck_imm's result, the other sign). The victim's net move, and the
// thrower's: the part of the push the wall refused, the same way (away from the wall), never more than the push itself.
struct WallSplit { int64_t victim, thrower; };
inline WallSplit wall_split(int64_t push, int64_t corr) {
    int64_t refused = 0;
    if (push > 0 && corr < 0) refused = corr < -push ? -push : corr;
    else if (push < 0 && corr > 0) refused = corr > -push ? -push : corr;
    return { push + corr, refused };
}
// The side a release sends the victim, as the game sets the hit's RL_DIR (get_damage_dir for a fighter's hit, PC1's q35: HIT_DT
// Attr1 0x800 by the hit's position, 0x1000 by the attacker's speed, else, or on a tie, the attacker's facing): +1 = to +x. The
// flight's speed takes that sign (calc_damage_speed, s6_damage.cpp:331-362, MoveDest.x >= 0). `attr1` < 0: the field unknown:
// the position (the victim away from the thrower), the facing on a tie.
constexpr int64_t kDirByPosition = 0x800, kDirBySpeed = 0x1000;
inline int release_dir(int64_t attr1, int64_t thrower_x, int64_t victim_x, int64_t thrower_speed_x, bool thrower_right) {
    const int facing = thrower_right ? 1 : -1;
    if (attr1 < 0 || (attr1 & kDirByPosition)) return thrower_x < victim_x ? 1 : thrower_x > victim_x ? -1 : facing;
    if (attr1 & kDirBySpeed) return thrower_speed_x > 0 ? 1 : thrower_speed_x < 0 ? -1 : facing;
    return facing;
}
// The stage wall a fighter's pos.x stops at (pl_range_ck_body, s4_range.cpp:252-373, in the corner: the camera held at the
// stage's end, the window's limit is the camera's scr_limit -+ the half width): `limit` cCameraWork.scr_limit_r (dir +1) or
// scr_limit_l (dir -1), whole units; `body` Consts.PL_BODY_RANGE (sfix, 35.0). Sfix.
inline int64_t stage_wall(int limit, int dir, int64_t body) { return static_cast<int64_t>(limit) * 65536 - dir * body; }
// The x a flight covers (sfix): the game's speed dest.x / time a frame (calc_damage_speed, s6_damage.cpp:353: whole sfix steps,
// constant, no alpha.x) on each of its time + 1 frames (an arc lands on the frame after its countdown's last). Measured 15/12:
// Ken's forward throw on Ryu at -10 F, MoveDest.x 15 over 9 frames: 10 steps of 1.666 cm, 732.68 -> 749.34 (16.66, not 15).
inline int64_t flight_travel(int dest, int t) {
    if (dest <= 0 || t < 1) return 0;
    return static_cast<int64_t>(dest) * 65536 / t * (t + 1);
}
// The cm to add to dest.x so that the flight travels `cm` more than the game's own (`game` its MoveDest.x, `t` its time), as the
// game moves it (flight_travel): dest.x + cm moved cm (t + 1) / t more (+111 at +100 over 9 frames, +106 over 17). dest.x is an
// Int16 of whole cm and each one moves (t + 1) / t cm, so the nearest the field allows (the smaller on a tie): at most half a
// step, (t + 1) / 2t cm, off (0.56 over 9 frames, 0.53 over 19; flight_extra tells it).
inline int64_t flight_extra(int game, int carry, int t) { return flight_travel(game + carry, t) - flight_travel(game, t); }
inline int flight_carry(int game, int cm, int t) {
    if (cm <= 0) return 0;
    if (t < 1 || game < 0) return cm;
    const int64_t want = static_cast<int64_t>(cm) * 65536;
    const int c0 = static_cast<int>(static_cast<int64_t>(cm) * t / (t + 1));
    int best = c0;
    int64_t best_err = -1;
    for (int c = c0 > 2 ? c0 - 2 : 0; c <= c0 + 3 && game + c <= 32767; ++c) {
        const int64_t d = flight_extra(game, c, t) - want, err = d < 0 ? -d : d;
        if (best_err < 0 || err < best_err) { best = c; best_err = err; }
    }
    return best;
}
// A flight's X against the wall (Wael's corner test of f5e69a4: the screen check does not hold a thrown victim while it flies,
// the game puts it back afterwards without moving the thrower, so whatever our X carries past the wall is lost). Decided at the
// release, from where the flight would end: `x0` the victim's x (sfix), `dir` its side (release_dir), `game` the game's own
// MoveDest.x, `cm` our X (cm), `wall` the stage wall on that side (stage_wall), `t` the flight's time (damage_info.time). take:
// the cm dest.x carries more (flight_carry: the flight then travels cm more, to the field's whole cm); give: the thrower's move
// back. All or nothing: the flight with that carry, as the game moves it (flight_travel), ends on or before the wall: take = the
// carry, give 0 (mid-screen); else take 0, give = cm and the flight stays the game's.
// Never a part of X into the room before the wall (the coordinator's corner test of e152e31, Ken's forward throw on Ryu: at Game
// Ryu landed 15.7 cm short of the wall, so the old split sent 17 of the 100 into that room (the landing kept 15.7) and 83 to Ken;
// Ryu's back rise (action 342, +12 cm a frame) then took him those 15.7 cm to the wall at Game, and at +100, already there, the
// wall refused them while Ken stayed: Ken ended 277 cm away, not 294). With the victim on its game's path,
// whatever it does after the landing (a back rise, a quick rise, nothing) meets the wall where it did at Game, and the thrower's
// whole X keeps the gap the game's + X on every frame. Either take or give, never both.
struct FlightSplit { int take, give; };
inline FlightSplit flight_split(int64_t x0, int dir, int game, int cm, int64_t wall, int t) {
    if (cm <= 0) return { 0, 0 };
    const int carry = flight_carry(game, cm, t);
    if (dir == 0) return { carry, 0 };
    const int64_t end = x0 + static_cast<int64_t>(dir) * flight_travel(game + carry, t);   // where the flight with X would end, sfix
    if ((wall - end) * dir >= 0) return { carry, 0 };
    return { 0, cm };
}
// The thrower's slide (Wael 15/12 after his test of a3d0bb3: the push-back should slide like Ken's own drag, not jump at the
// release). A flight that slides: the row's own MoveDest.x >= 0 (the release's own test), MoveDest.y > 0 (an arc: y returns to
// its start only after the MoveTime frames, 4 dy k (t - k + 1) / t^2 > 0 for k <= t, so the countdown reaches 1 before the
// landing) and MoveTime 2+; any other flight's give moves the thrower at once at the release, as before.
inline bool flight_slides(int dest_x, int dest_y, int t) { return dest_x >= 0 && dest_y > 0 && t >= kFlightMinTime; }
// The give a flight in progress stands for, from its own state: `dest_now` damage_info.dest.x (the row's MoveDest.x + take,
// written at the release, read by the game only when the flight starts), `game` the row's MoveDest.x, `x` our X. flight_split
// is all or nothing: dest.x untouched = the corner (the whole X), anything carried = mid-screen (nothing; the carry is not X
// itself but its flight_carry). -1 when the flight is not one we split (take below 0 or above X).
inline int flight_give(int dest_now, int game, int x) {
    const int take = dest_now - game;
    if (x <= 0 || take < 0 || take > x) return -1;
    return take == 0 ? x : 0;
}
// The thrower's share of `give` (sfix, > 0) on the flight frame whose countdown (damage_info.time, after that frame's own
// decrement: t - 1 on the first flight frame) reads `left`: the frames left t - 1 .. 1 each carry give / (t - 1), the remainder on
// the last one (left 1), so they sum to give exactly. 0 on any other count: t (the release frame and its hit stop: the flight has
// not started) and 0 (the countdown stays 0 every frame after its end, so that frame cannot be told from the next). A function
// of the frame's state alone: a frame the rollback runs again gives the same share.
inline int64_t slide_share(int64_t give, int t, int left) {
    const int n = t - 1;
    if (give <= 0 || n < 1 || left < 1 || left > n) return 0;
    const int64_t per = give / n;
    return left > 1 ? per : give - per * (n - 1);
}
// The part of the give the slide has moved once the countdown reads `left` (the running sum of slide_share from the first flight
// frame, left t - 1, down to left): 0 before the first share, give from the last one (left 1) on
inline int64_t slide_done(int64_t give, int t, int left) {
    const int n = t - 1;
    if (give <= 0 || n < 1 || left > n) return 0;
    if (left <= 1) return give;
    return give / n * (n - left + 1);
}
// The body push of the rest of the throw (Wael's corner test of 909d4df: Ryu's forward throw walks him 68 cm towards the victim
// after the release, which the cornered victim's push box takes back at Game; with our slide he walked into empty space and kept
// only 32 of the 100 cm): while it runs, the game's push sees the thrower at its Game distance from the victim, `now` (sfix)
// nearer the victim than it stands, and its x of the frame before `prev` nearer (the push box is widened over the frame's move from
// pos_old). `give` / `take` the release's split (sfix), `left` the victim's countdown (damage_info.time), `t` the row's MoveTime,
// `flying` routine_2 1 (the countdown moved this frame), `slides` the flight slides (else the give moved the thrower at the release).
// Nothing before the flight starts (the release frame and its hit stop: nothing has moved yet for a sliding flight, and a
// one-shot's overlap is put right the next frame); flying: what our move has done, now and one frame earlier (the victim's own
// extra flight is left out while it flies); landed: the whole gap the release added, the flight's take (the victim now against
// the wall, where at Game it lay take short of it) and what the slide has moved (a landing frame takes no share: post_ma moves only
// while flying), so a walk the corner takes back at Game is taken back here at the same distance.
struct PushShift { int64_t now, prev; };
inline PushShift push_shift(int64_t give, int64_t take, int t, int left, bool flying, bool slides) {
    if (give <= 0 || t < kFlightMinTime) return { 0, 0 };
    if (!flying && left >= t) return { 0, 0 };
    if (flying) {
        if (!slides) return { give, give };
        return { slide_done(give, t, left), slide_done(give, t, left + 1) };
    }
    const int64_t d = (take > 0 ? take : 0) + (slides ? slide_done(give, t, left + 1) : give);
    return { d, d };
}
// A flight's destination with X more (damage_info.dest.x is a short)
inline int flight_dest(int dest_x, int cm) {
    const int v = dest_x + cm;
    return v > 32767 ? 32767 : v;
}

inline bool offline_mode(int mode) { return mode == kModeTraining || mode == kModeVersus2P || mode == kModeVersusCpu; }
// The gate, read each frame: the frames to take off now, 0 = the game's own values. `n`: the player's "Throw Knockdown" row;
// `room_n`: a live Test Room battle's N (room_battle_frames); `training_n`: a marked cabinet's N in a room's training area
// (training_room_frames; -1 when the cabinet sat at is not marked); `replay_n`: the N a replay's match was played with
// (throw_kd_matches.json). A room's N may be 0 (its creator's online row Off): nothing is changed then.
//   - a replay (mode 24, whatever its online flag: a replay of an online match keeps it): only its match's N;
//   - online: only a Test Room (never the local row);
//   - a room's training area (mode 2, offline): the room's N at a marked cabinet, 0 anywhere else in the room
//     (room_training_values: the player's rows never apply inside a room);
//   - offline Training / Versus outside a room: the local row.
inline int frames_wanted(int n, bool battle, int mode, bool online, int room_n, int training_n = -1, int replay_n = 0) {
    if (!battle) return 0;
    if (mode == kModeReplay) return replay_n > 0 ? replay_n : 0;
    if (online) return room_n > 0 ? room_n : 0;
    if (mode == kModeTraining && training_n >= 0) return training_n;
    return offline_mode(mode) && n > 0 ? n : 0;
}

// Throw Protection's gate: the same places as the knockdown's. `p`: the player's "Throw Protection" row; `room_p`: a live Test
// Room battle's P; `training_p`: a room's marked cabinet's P in its training area; `replay_p`: a Test Room match's replay's P;
// each -1 when the battle is not one. 0: the game's own (nothing written).
inline int protection_wanted(int p, bool battle, int mode, bool online, int room_p, int training_p = -1, int replay_p = -1) {
    if (!battle) return 0;
    if (mode == kModeReplay) return replay_p > 0 ? replay_p : 0;
    if (online) return room_p > 0 ? room_p : 0;
    if (mode == kModeTraining && training_p >= 0) return training_p;
    return offline_mode(mode) && p > 0 ? p : 0;
}
// The game's act_st_set rule (decompiled, 10/12 build, s2_action.cpp:578-593): catch_muteki = 2 when the new act_st is in the
// "free" set and the old one is not. Used only when the value read before the call was already 2 (a change cannot tell then).
constexpr uint64_t kFreeStates = 0x3a0ffefffffull;
inline bool free_transition(int old_st, int new_st) {
    auto bit = [](int a) { return 1ull << (static_cast<uint8_t>(a) & 0x3f); };
    return (bit(new_st) & kFreeStates) != 0 && (bit(old_st) & kFreeStates) == 0;
}
// What act_st_set leaves at a wake-up's end (act_st_old GETUP), with P active: `before` / `after` catch_muteki around the call,
// `set`: the game's free transition rule held (only needed when `before` was 2 already: a change cannot tell then). The value
// to write (P + kWakeUpExtra), or -1: leave it.
inline int protection_write(int before, int after, bool set, int p) {
    if (p <= 0 || after != kGameProtect || (before == kGameProtect && !set)) return -1;
    return p + kWakeUpExtra;
}

// ---- the neutral throw's actions ----
// The neutral throw's attempt action of a fighter (cPlayer.pl_type): its THROW row in tlr::kMoves; -1 when it has none
inline int throw_attempt(int fighter) {
    int found = -1;
    for (const tlr::Move& m : tlr::kMoves) {
        if (m.fighter != fighter || m.kind != tlr::kThrow) continue;
        if (m.name && std::string_view(m.name) == "THROW") return m.action;
        if (found < 0) found = m.action;
    }
    return found;
}

// One action of a style, as `look` fills it: its BranchKeys (target action, Type) and its releases (LockKey Type 2's Param02)
struct ThrowAction {
    std::vector<std::pair<int64_t, int64_t>> branches;
    std::vector<int32_t> releases;
};
struct ThrowWalk {
    bool attempt_found = false;               // the style has the attempt action
    std::vector<uint32_t> catches;            // its Type 36 targets the style has
    std::vector<uint32_t> reached;            // every action of the walk from the catches (them included), in the order reached
    std::vector<int32_t> hits;                // the release hit ids, in the order found
};
// From the attempt's BranchKeys of Type kCatchBranch only, then breadth first along every BranchKey whose target is in
// kThrowFirst..kThrowLast, never through the attempt again. `look(id, out)`: false when the style has no such action (it is then
// not reached, and nothing goes on from it).
template <class Look> ThrowWalk walk_throw(uint32_t attempt, Look&& look) {
    ThrowWalk w;
    ThrowAction first;
    if (!look(attempt, first)) return w;
    w.attempt_found = true;
    std::vector<uint32_t> queue = { attempt };    // also the seen set
    for (const auto& [t, type] : first.branches)
        if (type == kCatchBranch && t >= kThrowFirst && t <= kThrowLast && std::find(queue.begin(), queue.end(), static_cast<uint32_t>(t)) == queue.end())
            queue.push_back(static_cast<uint32_t>(t));
    const size_t catches_end = queue.size();
    for (size_t i = 1; i < queue.size(); ++i) {
        const uint32_t id = queue[i];
        ThrowAction a;
        if (!look(id, a)) continue;
        if (i < catches_end) w.catches.push_back(id);
        w.reached.push_back(id);
        for (int32_t h : a.releases)
            if (h >= 0 && std::find(w.hits.begin(), w.hits.end(), h) == w.hits.end()) w.hits.push_back(h);
        for (const auto& [t, type] : a.branches)
            if (t >= kThrowFirst && t <= kThrowLast && std::find(queue.begin(), queue.end(), static_cast<uint32_t>(t)) == queue.end())
                queue.push_back(static_cast<uint32_t>(t));
    }
    return w;
}

// ---- the knockdown ----
struct Kd {
    uint8_t mt = 0, dn = 0;                   // HIT_DT.MoveTime (flight), HIT_DT.DownTime (ground)
    bool operator==(const Kd& o) const { return mt == o.mt && dn == o.dn; }
};

// The row's values for N frames less, from the game's own values
inline Kd shorten(Kd o, int n) {
    if (n <= 0) return o;
    const int mt = o.mt, dn = o.dn;
    const int dn2 = dn > kDownFloor ? std::max(kDownFloor, dn - n) : dn;
    const int rest = n - (dn - dn2);
    const int mt2 = mt > kFlightMin ? std::max(kFlightMin, mt - rest) : mt;
    return { static_cast<uint8_t>(mt2), static_cast<uint8_t>(dn2) };
}

// The whole knockdown in frames (for the log): flight, ground (the game's floor), wake-up
inline int knockdown_frames(Kd k) { return k.mt + 1 + std::max<int>(kDownFloor, k.dn) + kWakeUp; }

// ---- the Test Room ----
constexpr int kCabinets = 4;                  // a room's Battle Slots (booths 1..4)
constexpr int kTestRoomIndex = 3;             // our values' indexes on a slot row (the game's own: 0 One on One, 1 Extreme,
constexpr int kTrainingTestIndex = 4;         // 2 Training): 3 Test Room (a One on One), 4 Training Test Room (a Training)
constexpr int kGameSlotValues = 3;            // the values a slot row has without us
constexpr int kOurSlotValues = 2;             // ours after them
constexpr int kGameIndexVersus = 0, kGameIndexTraining = 2;   // the game's own index each of ours is saved as
constexpr uint32_t kSlotModeVersus = 1;       // a slot row's value (ModeGroup.SpinData) for One on One: Test Room's too
constexpr uint32_t kSlotModeTraining = 3;     // for Training: Training Test Room's too
constexpr uint32_t kMarkerMask = 0xFFFF0000u; // other_settings_bit's bits we set: N (16..23), the slots (24..27), P (28..31)
constexpr uint32_t kOursMask = 0xFFFF0000u;   // the bits that are ours; the game's 0..15 are never touched
constexpr int kCabinetVersus = 1;             // CustomRoomCabinetMatchEstablishInfo.CabinetType of a One on One
constexpr int kCabinetTraining = 4;           // a booth's CabinetType of a Training cabinet (CustomRoomBattleBoothInfo)
constexpr size_t kMatchesKept = 200;          // throw_kd_matches.json: the last matches played in a Test Room

// The marker for the marked slots (bit k = slot k, a Test Room or a Training Test Room: the cabinet's kind tells which) and the
// creator's online rows (N: the exact frames 0..30 in bits 16..23, 0 = Off; P: 0 = Game .. 15 in bits 28..31; X / 5: 0 = Game ..
// 40 in bits 8..13; bit 15: Parry Drive Rush Specials Online Blocked, raw_dr.cpp; bit 14 free); 0 when no slot is one
constexpr uint32_t kRawDrBit = 0x00008000u;
inline uint32_t room_marker(unsigned slots, int n, int p = 0, int cm = 0, int rdr = 0) {
    slots &= 0xFu;
    if (!slots) return 0;
    return (static_cast<uint32_t>(sanitize_prot(p)) << 28) | (static_cast<uint32_t>(slots) << 24) | (static_cast<uint32_t>(sanitize(n)) << 16) |
           (static_cast<uint32_t>(sanitize_dist(cm) / kDistStep) << 8) | (rdr == 1 ? kRawDrBit : 0u);
}
// The game's own bits with ours set to the marker: bits 16..31, and 8..15 (Throw Distance, Parry Drive Rush) when there is a marker; no marker
// left: 16..31 cleared, and 8..15 too when the bits held our slots before (we wrote them), else left as the game has them
constexpr uint32_t kDistMask = 0x0000FF00u;
inline uint32_t with_marker(uint32_t bits, uint32_t marker) {
    if (marker & kMarkerMask) return (bits & ~(kOursMask | kDistMask)) | (marker & (kMarkerMask | kDistMask));
    const uint32_t clear = (bits & 0x0F000000u) ? (kOursMask | kDistMask) : kOursMask;
    return bits & ~clear;
}
inline unsigned marked_slots(uint32_t bits) { return (bits >> 24) & 0xFu; }
// The room's N (its marker's bits 16..23: 0..30; 0 = its creator's online row Off) and whether a booth (1..4) is marked
inline int marker_frames(uint32_t bits) { return sanitize((bits >> 16) & 0xFFu); }
inline int marker_protection(uint32_t bits) { return static_cast<int>((bits >> 28) & 0xFu); }
inline int marker_distance(uint32_t bits) { return sanitize_dist(static_cast<int64_t>((bits >> 8) & 0x3Fu) * kDistStep); }
inline int marker_raw_dr(uint32_t bits) { return (bits & kRawDrBit) ? 1 : 0; }
inline bool room_marked(uint32_t bits, uint32_t booth) {
    return booth >= 1 && booth <= static_cast<uint32_t>(kCabinets) && (bits & (1u << (23 + booth))) != 0;
}
// A live battle's Test Room N: a Custom Room battle (mode 17, online) in a One on One booth the room marks: the room's N (0..30);
// -1 when the battle is not one
inline int room_battle_frames(int mode, bool online, int cabinet_type, uint32_t booth, uint32_t bits) {
    if (mode != kModeCustomRoom || !online || cabinet_type != kCabinetVersus || !room_marked(bits, booth)) return -1;
    return marker_frames(bits);
}

// A room's training area (offline Training, mode 2: a Training cabinet, or a seated player's "Go to Solo Training"): the room's N
// when the cabinet the player sits at is marked, a One on One (a Test Room: its solo training) or a Training (a Training Test
// Room); `sit_type` / `sit_booth`: that cabinet (CustomRoomManager.GetSitBoothInfo / GetJoinBoothInfo; -1 / 0 when not read).
// The seat not read: the room's N when any of its cabinets is marked. -1: not one (the player's row decides); 0: one whose N is 0
// (nothing is changed).
inline int training_room_frames(uint32_t bits, int sit_type, uint32_t sit_booth) {
    const unsigned marked = marked_slots(bits);
    if (!marked) return -1;
    const bool seat_known = sit_type >= 0 && sit_booth >= 1 && sit_booth <= static_cast<uint32_t>(kCabinets);
    if (seat_known && ((sit_type != kCabinetVersus && sit_type != kCabinetTraining) || !(marked & (1u << (sit_booth - 1))))) return -1;
    return marker_frames(bits);
}
// Inside a Custom Room the player's offline rows never apply (Wael 15/12): the room's training area (offline Training, mode 2) at a
// marked cabinet takes the room's values (training_room_frames, the marker's P, X and raw Drive Rush bit); anywhere else in the
// room (a classic cabinet's "Go to Solo Training", a plain Training cabinet, a room without marked cabinets) 0 each, the game's
// own. Outside a room: -1 each, the player's rows decide (normal offline Training and Versus, unchanged).
struct RoomValues { int n, p, x, r; };
inline RoomValues room_training_values(bool in_room, uint32_t bits, int sit_type, uint32_t sit_booth) {
    if (!in_room) return { -1, -1, -1, -1 };
    const int n = training_room_frames(bits, sit_type, sit_booth);
    if (n < 0) return { 0, 0, 0, 0 };
    return { n, marker_protection(bits), marker_distance(bits), marker_raw_dr(bits) };
}
inline unsigned cabinet_mask(const std::vector<int>& list) {
    unsigned m = 0;
    for (int k : list) if (k >= 0 && k < kCabinets) m |= 1u << k;
    return m;
}

// A room's cabinet lists (the ticket's enable_*_cabinet_idx) with the marked slots made their kind: a Test Room slot (`versus`)
// in the versus list, a Training Test Room slot (`training`) in the training list, each out of the other two; all three sorted
inline void mark_lists(std::vector<int>& versus, std::vector<int>& training, std::vector<int>& extreme, unsigned versus_slots,
                       unsigned training_slots = 0) {
    auto drop = [](std::vector<int>& l, int k) { l.erase(std::remove(l.begin(), l.end(), k), l.end()); };
    auto add = [](std::vector<int>& l, int k) { if (std::find(l.begin(), l.end(), k) == l.end()) l.push_back(k); };
    for (int k = 0; k < kCabinets; ++k) {
        if (versus_slots & (1u << k)) { drop(training, k); drop(extreme, k); add(versus, k); }
        else if (training_slots & (1u << k)) { drop(versus, k); drop(extreme, k); add(training, k); }
    }
    std::sort(versus.begin(), versus.end());
    std::sort(training.begin(), training.end());
    std::sort(extreme.begin(), extreme.end());
}

// The master saved Change Room Settings: the marked slots kept are those still of their kind, a One on One still in the versus
// list (Test Room) or a Training still in the training list (Training Test Room); the others are dropped. `before_known` false
// (the room's lists not read): a slot in either list is kept.
inline unsigned keep_marked(unsigned marked, unsigned before_v, unsigned before_t, unsigned after_v, unsigned after_t, bool before_known) {
    if (!before_known) return marked & (after_v | after_t) & 0xFu;
    return marked & ((before_v & after_v) | (before_t & after_t)) & 0xFu;
}

// View Room Settings (the room settings editor inside a room, Wael 15/12): the game fills its Battle Slot rows from a setting
// (CustomRoomCreateParam.ModeGroup.SetDefaultSetting / SetSingleSetting: each row's text list rebuilt with the game's 3 values,
// then its index set). Each index as the game is about to set it: a slot the room marks shows our value of its kind (One on One 0
// -> Test Room 3, Training 2 -> Training Test Room 4; Extreme stays Extreme); one of our indexes on a slot the room does not mark
// (a setting kept from earlier) goes back to the game's own (3 -> 0, 4 -> 2), so a row never holds an index its value does not
// show. `marks` false (Restore Default Settings, or outside a room): the room's marks are not shown, only that last rule.
inline int view_index(int idx, bool marked, bool marks) {
    if (idx == kTestRoomIndex) return marked ? idx : kGameIndexVersus;
    if (idx == kTrainingTestIndex) return marked ? idx : kGameIndexTraining;
    if (marked && marks && idx == kGameIndexVersus) return kTestRoomIndex;
    if (marked && marks && idx == kGameIndexTraining) return kTrainingTestIndex;
    return idx;
}
// The master saved View Room Settings: the slots marked from then on. The screen's rows read (`shown`: every row holds our values;
// `shown_v` / `shown_t`: the rows on Test Room / Training Test Room; `changed`: the rows whose index is not the one they had when
// the screen's opening was over):
//   - a row on Test Room / Training Test Room: marked, while the request's lists hold it as its kind (`after_v` / `after_t`, read
//     after our fix);
//   - a row the player moved to another value: unmarked;
//   - a row as the opening left it, on a value of the game's: the room's mark kept while it stays its kind (`kept`: keep_marked's),
//     so a mark the screen did not show (the game set the row after us) is never lost by a save that did not touch it.
// The rows not read: the room's marks kept (keep_marked).
inline unsigned saved_marks(bool shown, unsigned changed, unsigned shown_v, unsigned shown_t, unsigned after_v, unsigned after_t,
                            unsigned kept) {
    if (!shown) return kept & 0xFu;
    const unsigned ours = (shown_v & after_v) | (shown_t & after_t);
    return (ours | (~changed & ~(shown_v | shown_t) & kept)) & 0xFu;
}
// The rows whose index differs between two reads of the 4 rows (8 bits each, 0xFF: not read; a row not read in either: changed)
inline unsigned rows_changed(uint32_t before, uint32_t now) {
    unsigned m = 0;
    for (int k = 0; k < 4; ++k) {
        const uint32_t b = (before >> (8 * k)) & 0xFFu, n = (now >> (8 * k)) & 0xFFu;
        if (b == 0xFFu || n == 0xFFu || b != n) m |= 1u << k;
    }
    return m;
}

// settings.json "test_room_slots": the slots the create screen last saved as ours (bits 0..3 Test Room, 4..7 Training Test Room;
// the game's own save holds One on One / Training there)
inline unsigned sanitize_slots(int64_t v) { return v > 0 ? static_cast<unsigned>(v) & 0xFFu : 0u; }

// throw_kd_matches.json: a match played in a Test Room (its replay key) and the room's values, the newest last, kMatchesKept at
// most: { "<key>": { "kd": N, "tp": P, "dist": X, "rdr": 0 / 1, "hs": 0 / 1 } } (a plain number, from the build before Throw
// Protection: N with P 0). hs: the input handshake's result (handshake.cpp): 1 the values applied in the match, 0 nothing applied
// (its replay stays the game's own); missing (a match from before the handshake): 1.
struct MatchValues {
    int kd = 0, tp = 0, dist = 0, rdr = 0, hs = 1;
    bool any() const { return kd > 0 || tp > 0 || dist > 0 || rdr > 0; }
    bool applied() const { return hs == 1 && any(); }
};
inline void remember_match(std::vector<std::pair<std::string, MatchValues>>& m, const std::string& id, MatchValues v, size_t cap = kMatchesKept) {
    if (id.empty() || !v.any()) return;
    m.erase(std::remove_if(m.begin(), m.end(), [&](const auto& e) { return e.first == id; }), m.end());
    m.emplace_back(id, MatchValues{ sanitize(v.kd), sanitize_prot(v.tp), sanitize_dist(v.dist), v.rdr == 1 ? 1 : 0, v.hs == 0 ? 0 : 1 });
    if (m.size() > cap) m.erase(m.begin(), m.begin() + static_cast<std::ptrdiff_t>(m.size() - cap));
}
inline MatchValues match_values(const std::vector<std::pair<std::string, MatchValues>>& m, const std::string& id) {
    for (const auto& e : m)
        if (e.first == id)   // clamped
            return MatchValues{ sanitize(e.second.kd), sanitize_prot(e.second.tp), sanitize_dist(e.second.dist), e.second.rdr == 1 ? 1 : 0, e.second.hs == 0 ? 0 : 1 };
    return {};
}

// The replay upload at an online match's end (Wael's GO 16/12, throw_kd.cpp's replay upload part): skipped only for a Test Room
// match whose values the input handshake applied: a Custom Room match (mode 17), the room's values read live within the last
// kLiveRoomAge frames, at least one of them in force, the handshake's result 1 (both mods sent their pattern: since 16/12 the
// pattern itself says "this mod skips the upload", handshake_logic.hpp). Anything else: the game's own upload, untouched.
// hs: -1 not decided, 0 nothing applied, 1 applied (throw_kd.cpp's g_live_room_hs); age: frames since the room was last read live.
constexpr uint32_t kLiveRoomAge = 600;                                  // 10 s (match_ended's rule too)
struct UploadDecision {
    bool skip = false;
    const char* why = "";
};
inline UploadDecision upload_decision(int mode, int kd, int tp, int dist, int rdr, int hs, uint32_t age) {
    if (mode != kModeCustomRoom) return { false, "not a Custom Room match" };
    if (age > kLiveRoomAge) return { false, "no Test Room read live in the last 10 s" };
    if (!(kd > 0 || tp > 0 || dist > 0 || rdr > 0)) return { false, "a room with no Test Room value in force" };
    if (hs != 1) return { false, hs == 0 ? "the input handshake applied nothing" : "the input handshake never decided" };
    return { true, "a Test Room match the input handshake applied" };
}

}  // namespace slots::throwkd
