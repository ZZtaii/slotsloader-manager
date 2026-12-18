// Unit test of plugin/src/throw_kd_logic.hpp (Options' Throw Knockdown and the Test Room: the values, the gate, the throws' walk,
// the shortening, the room's marker).
// build_throw_kd_test.bat
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include "../src/throw_kd_logic.hpp"

using namespace slots::throwkd;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-90s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}
static bool is(Kd k, int mt, int dn) { return k.mt == mt && k.dn == dn; }

int main() {
    std::printf("Throw Knockdown: the shortening\n");
    // Ryu's forward throw (19 / 5) and back throw (10 / 23), measured 14/12
    check(is(shorten({ 19, 5 }, 5), 16, 3), "forward 19/5, -5: ground 5 -> 3 (2 frames), flight 19 -> 16 (3)");
    check(is(shorten({ 19, 5 }, 10), 11, 3), "forward 19/5, -10: ground -> 3, flight -> 11");
    check(is(shorten({ 19, 5 }, 20), 1, 3), "forward 19/5, -20: ground -> 3, flight -> 1 (18 + 2 = 20)");
    check(is(shorten({ 10, 23 }, 5), 10, 18), "back 10/23, -5: the ground alone");
    check(is(shorten({ 10, 23 }, 20), 10, 3), "back 10/23, -20: the ground alone, to 3");
    check(is(shorten({ 10, 23 }, 15), 10, 8), "back 10/23, -15: ground 8");
    check(is(shorten({ 10, 5 }, 20), 1, 3), "flight never under 1 (asked more than there is)");
    check(is(shorten({ 19, 2 }, 10), 9, 2), "a ground under the game's floor stays, the flight takes it all");
    check(is(shorten({ 19, 3 }, 10), 9, 3), "a ground at the floor stays");
    check(is(shorten({ 1, 2 }, 20), 1, 2) && is(shorten({ 0, 0 }, 20), 0, 0), "rows at the floors stay as they are (never longer)");
    check(is(shorten({ 19, 5 }, 0), 19, 5) && is(shorten({ 19, 5 }, -5), 19, 5), "Off (or below): the game's values");
    check(is(shorten({ 255, 255 }, 20), 255, 235), "bytes at their top");
    // one frame a step (Wael 15/12): any N from 1 to 30
    check(is(shorten({ 19, 5 }, 1), 19, 4) && is(shorten({ 10, 23 }, 1), 10, 22), "-1 F: one frame off the ground");
    check(is(shorten({ 19, 5 }, 7), 14, 3) && is(shorten({ 10, 23 }, 7), 10, 16), "-7 F: forward 2 off the ground then 5 off the flight; back 7 off the ground");
    check(is(shorten({ 19, 5 }, 23), 1, 3) && is(shorten({ 10, 23 }, 23), 7, 3), "-23 F: forward all its room (20); back 20 off the ground, 3 off the flight");
    check(is(shorten({ 19, 5 }, 30), 1, 3) && is(shorten({ 10, 23 }, 30), 1, 3) && is(shorten({ 40, 40 }, 30), 40, 10),
          "-30 F: as much as the floors allow; a long ground: 30 off the ground alone");

    std::printf("Throw Knockdown: the frames taken off, as the game counts them\n");
    {
        bool ok = true;
        for (int mt = 0; mt <= 40; ++mt)
            for (int dn = 0; dn <= 40; ++dn)
                for (int n = 0; n <= kMaxFrames; ++n) {
                    const Kd o{ static_cast<uint8_t>(mt), static_cast<uint8_t>(dn) }, s = shorten(o, n);
                    const int taken = knockdown_frames(o) - knockdown_frames(s);
                    const int room = (mt > kFlightMin ? mt - kFlightMin : 0) + (dn > kDownFloor ? dn - kDownFloor : 0);
                    ok = ok && taken >= 0 && taken == std::min(n, room) && s.mt <= o.mt && s.dn <= o.dn;
                }
        check(ok, "every row 0..40 x 0..40, every N 0..30: exactly N frames less, or all the room there is; never longer");
    }
    check(knockdown_frames({ 19, 5 }) - knockdown_frames({ 9, 1 }) == 12, "the game's proof (19/5 -> 9/1): 12 frames (+17F -> +5F)");
    check(knockdown_frames({ 19, 5 }) == 20 + 5 + 30, "flight + 1, ground, wake-up 30");

    std::printf("Throw Knockdown: the rows' values\n");
    check(kChoices == 31, "Off and -1 F ... -30 F: 31 values");
    check(sanitize(0) == 0 && sanitize(7) == 7 && sanitize(23) == 23 && sanitize(30) == 30, "settings.json: the exact frames kept (no rounding to 5)");
    check(sanitize(31) == 30 && sanitize(100) == 30 && sanitize(-5) == 0, "settings.json: clamped to 0..30");
    check(frames_of_choice(1) == 0 && frames_of_choice(2) == 1 && frames_of_choice(11) == 10 && frames_of_choice(31) == 30, "choice 1 = Off, 2 = -1 F ... 31 = -30 F");
    check(frames_of_choice(0) == 0 && frames_of_choice(32) == 0 && frames_of_choice(-1) == 0, "a choice out of range: Off");
    {
        bool ok = true;
        for (int v = 0; v <= kMaxFrames; ++v) ok = ok && frames_of_choice(choice_of_frames(v)) == v;
        check(ok && choice_of_frames(45) == 31 && choice_of_frames(kOnlineDefault) == 11, "choice <-> frames both ways; the online row's default -10 F is choice 11");
    }

    std::printf("Throw Knockdown: the gate\n");
    check(frames_wanted(5, true, 2, false, 0) == 5 && frames_wanted(20, true, 3, false, 0) == 20 && frames_wanted(10, true, 4, false, 0) == 10,
          "Training, Versus 2P, Versus CPU, offline: the row's value");
    check(frames_wanted(0, true, 2, false, 0) == 0, "the row Off: nothing offline");
    check(frames_wanted(5, false, 2, false, 0) == 0 && frames_wanted(5, false, 17, true, 10) == 0, "no battle: never");
    check(frames_wanted(5, true, 2, true, 0) == 0 && frames_wanted(5, true, 14, true, 0) == 0, "online without a Test Room: never");
    check(frames_wanted(5, true, 1, false, 0) == 0 && frames_wanted(5, true, 24, false, 0) == 0 && frames_wanted(5, true, 8, false, 0) == 0 &&
              frames_wanted(5, true, -1, false, 0) == 0 && frames_wanted(5, true, 17, false, 0) == 0,
          "Arcade, Replay, other modes, no mode, a Custom Room flag without online: never");
    check(frames_wanted(0, true, 17, true, 15) == 15 && frames_wanted(20, true, 17, true, 5) == 5, "a Test Room battle: the room's N, whatever the row");
    check(frames_wanted(5, true, 2, false, 15) == 5, "offline: the room's N is never used");

    std::printf("Throw Knockdown: the neutral throw's actions\n");
    check(throw_attempt(1) == 715 && throw_attempt(2) == 715 && throw_attempt(6) == 716 && throw_attempt(18) == 700,
          "the attempt from tlr::kMoves' THROW row: Ryu 715, Luke 715, Zangief 716, Guile 700");
    check(throw_attempt(0) == -1 && throw_attempt(99) == -1, "a fighter without a THROW row: none");
    {
        bool all = true;
        int n = 0;
        for (const tlr::Move& m : tlr::kMoves)
            if (m.kind == tlr::kThrow && m.name && std::string(m.name) == "THROW") { ++n; all = all && throw_attempt(m.fighter) == m.action; }
        check(n >= 30 && all, "every fighter's THROW row found again by throw_attempt");
    }
    {
        // 1.73.8: a fighter's other throws have their own rows (Zangief 1/2/3/6THROW, Dhalsim and Alex 2THROW): the neutral one stays the answer
        int extra = 0;
        bool all = true;
        for (const tlr::Move& m : tlr::kMoves)
            if (m.kind == tlr::kThrow && m.name && std::string(m.name) != "THROW") {
                ++extra;
                int neutral = -1;
                for (const tlr::Move& t : tlr::kMoves)
                    if (t.fighter == m.fighter && t.kind == tlr::kThrow && t.name && std::string(t.name) == "THROW") neutral = t.action;
                all = all && neutral >= 0 && throw_attempt(m.fighter) == neutral;
            }
        check(extra >= 6 && all, "a fighter's other throw rows (2THROW, 6THROW...) never take the neutral throw's place");
    }
    {
        struct A { uint32_t id; std::vector<std::pair<int64_t, int64_t>> br; std::vector<int32_t> rel; };
        auto look_in = [](const std::vector<A>& bank) {
            return [&bank](uint32_t id, ThrowAction& out) {
                for (const A& a : bank) if (a.id == id) { out.branches = a.br; out.releases = a.rel; return true; }
                return false;
            };
        };
        // Zangief, the edges read in game 15/12 (Type 36 to the catches, 63 to the directional variants, 20 onward); which action
        // holds which release is made up here
        const std::vector<A> zangief = {
            { 715, { { 739, 36 }, { 741, 36 } }, {} },
            { 716, { { 743, 36 }, { 745, 36 }, { 710, 63 }, { 711, 63 }, { 712, 63 }, { 715, 63 }, { 717, 63 } }, {} },
            { 717, { { 735, 36 }, { 737, 36 } }, {} },
            { 743, { { 746, 20 } }, { 83 } }, { 745, { { 747, 20 }, { 716, 20 } }, { 84 } }, { 746, {}, {} }, { 747, {}, { 84 } },
            { 710, { { 720, 36 }, { 722, 36 } }, {} }, { 711, { { 724, 36 }, { 726, 36 } }, {} },
            { 720, {}, { 92 } }, { 722, {}, { 93 } }, { 724, {}, { 126 } }, { 726, {}, { 127 } }, { 739, {}, { 198 } },
            { 786, {}, { 200 } }, { 900, {}, { 300 } },
        };
        ThrowWalk w = walk_throw(716, look_in(zangief));
        check(w.attempt_found && w.catches == std::vector<uint32_t>{ 743, 745 }, "Zangief 716: catches 743, 745 (its Type 36 branches only)");
        check(w.reached == std::vector<uint32_t>{ 743, 745, 746, 747 }, "then onward from them: 746, 747; never 710-712 / 715 / 717 (Type 63)");
        check(w.hits == std::vector<int32_t>{ 83, 84 }, "releases 83, 84 (each once); the variants' and 786's left");
        // Ryu-like: 715 -36-> 720 / 722, -63-> 711 (the back throw)
        const std::vector<A> ryu = {
            { 715, { { 720, 36 }, { 722, 36 }, { 711, 63 }, { 1100, 36 } }, {} },
            { 720, {}, { 116 } }, { 722, {}, { 117 } }, { 711, { { 724, 36 } }, {} }, { 724, {}, { 118 } }, { 1100, {}, { 400 } },
        };
        w = walk_throw(715, look_in(ryu));
        check(w.catches == std::vector<uint32_t>{ 720, 722 } && w.hits == std::vector<int32_t>{ 116, 117 },
              "Ryu-like 715: 720 / 722, hits 116 / 117; the back throw (118) and a target past 799 left");
        const std::vector<A> no_catch = { { 715, { { 711, 63 } }, {} }, { 711, {}, { 5 } } };
        w = walk_throw(715, look_in(no_catch));
        check(w.attempt_found && w.catches.empty() && w.hits.empty(), "an attempt without a Type 36 branch: nothing");
        w = walk_throw(715, look_in(std::vector<A>{}));
        check(!w.attempt_found && w.reached.empty(), "a style without the attempt: not found");
        const std::vector<A> missing = { { 700, { { 720, 36 }, { 721, 36 } }, {} }, { 721, {}, { 9, -1 } } };
        w = walk_throw(700, look_in(missing));
        check(w.catches == std::vector<uint32_t>{ 721 } && w.hits == std::vector<int32_t>{ 9 }, "Guile-like 700: a catch the style lacks is skipped, a negative hit dropped");
    }

    std::printf("Throw Knockdown: the Test Room\n");
    check(room_marker(0x1, 10) == 0x010A0000u, "slot A, -10 F: 0x010A0000 (slots in 24..27, the exact N in 16..23)");
    check(room_marker(0x2, 0) == 0x02000000u && room_marker(0x2, 30) == 0x021E0000u && room_marker(0xF, 1) == 0x0F010000u && room_marker(0x1, 99) == 0x011E0000u,
          "the creator's online row Off: N 0 (the slot still marked); -30 F; every slot at -1 F; clamped to 30");
    check(room_marker(0, 20) == 0 && room_marker(0x10, 20) == 0, "no Test Room slot: no marker");
    check(with_marker(0xFFABCDEFu, 0x010A0000u) == 0x010A00EFu && with_marker(0xF000CDEFu, 0) == 0x0000CDEFu,
          "a marker: the game's bits 0..7 kept, ours (8..31) set; no marker on a room without slots: 16..31 cleared, 8..15 left");
    check(marked_slots(0x0A000000u) == 0xA && marker_frames(0x010A0000u) == 10 && marker_frames(0x01FF0000u) == 30, "the slots and N read back (N clamped)");
    check(marked_slots(0x21000000u) == 0x1 && marker_frames(0x21000000u) == 0 && marker_protection(0x21000000u) == 2,
          "a room of the first build (0x21000000): slot A marked, N 0, P 2 (a test build)");

    std::printf("Throw Knockdown: the marker's layout with Throw Protection\n");
    check(room_marker(0x1, 10, 9) == 0x910A0000u, "slot A, -10 F, protection 9: 0x910A0000 (P 28..31, slots 24..27, N 16..23)");
    check(room_marker(0x8, 0, 15) == 0xF8000000u && room_marker(0x3, 30, 0) == 0x031E0000u && room_marker(0x1, 5, 99) == 0xF1050000u &&
              room_marker(0x1, 5, -3) == 0x01050000u,
          "Off with protection 15; -30 F with Game; P clamped to 0..15");
    check(room_marker(0, 10, 9) == 0, "no slot: no marker, whatever the values");
    {
        const uint32_t m = room_marker(0xA, 23, 11);
        check(marked_slots(m) == 0xA && marker_frames(m) == 23 && marker_protection(m) == 11, "every field read back exactly (slots B and D, 23 F, 11 F)");
        check(with_marker(0x000000FFu, m) == (m | 0xFFu) && (with_marker(0x1234ABCDu, m) & 0xFFu) == 0xCDu, "the game's low 8 bits never touched");
    }
    check(marker_protection(0x0F000000u) == 0 && marker_frames(0xF0000000u) == 0, "P and N never read from each other's bits");
    check(room_marked(0x010A0000u, 1) && !room_marked(0x010A0000u, 2) && !room_marked(0x0F0A0000u, 0) && !room_marked(0x0F0A0000u, 5),
          "booth 1 of slot A's marker; booth 2 not; booths outside 1..4 never");
    check(room_battle_frames(17, true, 1, 1, 0x010A0000u) == 10 && room_battle_frames(17, true, 1, 4, 0x081E0000u) == 30,
          "a Custom Room One on One in a marked booth: the room's N");
    check(room_battle_frames(17, true, 1, 1, 0x01000000u) == 0, "a marked booth whose room has N 0: 0 (a Test Room, nothing to change)");
    check(room_battle_frames(14, true, 1, 1, 0x010A0000u) == -1 && room_battle_frames(17, false, 1, 1, 0x010A0000u) == -1 &&
              room_battle_frames(17, true, 2, 1, 0x010A0000u) == -1 && room_battle_frames(17, true, 4, 1, 0x010A0000u) == -1 &&
              room_battle_frames(17, true, 1, 2, 0x010A0000u) == -1,
          "another mode, offline, an Extreme or Training cabinet, an unmarked booth: not a Test Room battle");
    {
        std::vector<int> v = { 0 }, t = { 1, 3 }, e = { 2 };
        mark_lists(v, t, e, 0x2 | 0x8);
        check(v == std::vector<int>{ 0, 1, 3 } && t.empty() && e == std::vector<int>{ 2 }, "slots B, D made One on One: versus 0,1,3; training none");
        std::vector<int> v2 = { 2, 0 }, t2 = { 1 }, e2 = { 3, 3 };
        mark_lists(v2, t2, e2, 0x8 | 0x4);
        check(v2 == std::vector<int>{ 0, 2, 3 } && t2 == std::vector<int>{ 1 } && e2.empty(), "a slot already in versus not doubled, every copy taken out, sorted");
        std::vector<int> v3 = { 1 }, t3 = { 0 }, e3 = {};
        mark_lists(v3, t3, e3, 0);
        check(v3 == std::vector<int>{ 1 } && t3 == std::vector<int>{ 0 }, "no slot: the lists as the game made them");
    }
    check(sanitize_slots(5) == 5 && sanitize_slots(0x1F) == 0x1F && sanitize_slots(0x1FF) == 0xFF && sanitize_slots(-1) == 0,
          "settings.json's slots: 8 bits (Test Room 0..3, Training Test Room 4..7)");

    std::printf("Throw Knockdown: the Training Test Room and replays\n");
    {
        std::vector<int> v = { 0, 3 }, t = { 2 }, e = { 1 };
        mark_lists(v, t, e, 0x1, 0x8 | 0x2);
        check(v == std::vector<int>{ 0 } && t == std::vector<int>{ 1, 2, 3 } && e.empty(),
              "slot A Test Room, B and D Training Test Room: versus 0; training 1,2,3; extreme none");
        std::vector<int> v2 = { 1 }, t2 = {}, e2 = {};
        mark_lists(v2, t2, e2, 0x2, 0x2);
        check(v2 == std::vector<int>{ 1 } && t2.empty(), "a slot in both masks: Test Room wins (never two lists)");
    }
    check(training_room_frames(0x020A0000u, -1, 0) == 10 && training_room_frames(0x020A0000u, 2, 9) == 10,
          "the seat not read (or out of range): the room has a marked cabinet: 10 F");
    check(training_room_frames(0x020A0000u, kCabinetTraining, 2) == 10 && training_room_frames(0x020A0000u, kCabinetVersus, 2) == 10,
          "seated at the marked booth: a Training Test Room, or a Test Room's solo training: the room's N");
    check(training_room_frames(0x020A0000u, kCabinetTraining, 3) == -1 && training_room_frames(0x020A0000u, kCabinetVersus, 1) == -1,
          "seated at an unmarked booth of a room with another marked: not one (the row decides)");
    check(training_room_frames(0x020A0000u, 2, 2) == -1, "seated at a marked booth that is neither One on One nor Training (Extreme): not one");
    check(training_room_frames(0x00000000u, -1, 0) == -1 && training_room_frames(0x02000000u, -1, 0) == 0 &&
              training_room_frames(0x081E0000u, kCabinetVersus, 4) == 30,
          "no marker: not one; a marked room with N 0: 0 (nothing to change); -30 F");
    check(cabinet_mask({ 0, 2, 7, -1 }) == 0x5, "a cabinet list as a mask (out-of-range entries left)");
    check(frames_wanted(0, true, 2, false, 0, 15) == 15 && frames_wanted(5, true, 2, false, 0, 10) == 10 && frames_wanted(5, true, 2, false, 0, -1) == 5,
          "a room's training area: the room's N over the row; outside a room (-1): the row");
    {   // Wael 15/12: inside a Custom Room the player's offline rows never apply
        const uint32_t room = room_marker(0x2u, 10, 4, 50);                 // booth 2 marked: -10 F, P 4, +50 cm
        const RoomValues tr = room_training_values(true, room, kCabinetTraining, 2), solo = room_training_values(true, room, kCabinetVersus, 2);
        check(tr.n == 10 && tr.p == 4 && tr.x == 50 && solo.n == 10 && solo.p == 4 && solo.x == 50,
              "a marked cabinet (Training Test Room, a Test Room's solo training): the room's N, P and X");
        const RoomValues classic = room_training_values(true, room, kCabinetVersus, 1), plain = room_training_values(true, room, kCabinetTraining, 3);
        const RoomValues extreme = room_training_values(true, room, 2, 2), none = room_training_values(true, 0u, kCabinetTraining, 1);
        const RoomValues unread = room_training_values(true, 0u, -1, 0);
        auto zero = [](RoomValues v) { return v.n == 0 && v.p == 0 && v.x == 0; };
        check(zero(classic) && zero(plain) && zero(extreme) && zero(none) && zero(unread),
              "inside a room, anything else (a classic cabinet's solo training, a plain Training cabinet, Extreme, a room without a marker): 0 / 0 / 0");
        const RoomValues out = room_training_values(false, room, kCabinetTraining, 2);
        check(out.n == -1 && out.p == -1 && out.x == -1, "outside a room: -1 each, the player's rows decide");
        check(frames_wanted(15, true, 2, false, 0, classic.n) == 0 && protection_wanted(9, true, 2, false, -1, classic.p) == 0 &&
                  protection_wanted(40, true, 2, false, -1, classic.x) == 0,
              "the player's rows (-15 F, P 9, +40 cm) at an unmarked cabinet of a room: nothing");
        check(frames_wanted(15, true, 2, false, 0, out.n) == 15 && protection_wanted(9, true, 2, false, -1, out.p) == 9 &&
                  protection_wanted(40, true, 2, false, -1, out.x) == 40 && frames_wanted(15, true, 3, false, 0, -1) == 15,
              "outside a room: Training and Versus keep the player's rows");
        check(room_training_values(true, room_marker(0x2u, 0, 0, 0), kCabinetTraining, 2).n == 0, "a marked cabinet of a room whose values are all Off: 0");
    }
    check(frames_wanted(5, true, 2, false, 0, 0) == 0, "a marked cabinet of a room with N 0: nothing (never the row)");
    check(frames_wanted(20, true, 3, false, 0, 10) == 20 && frames_wanted(0, true, 3, false, 0, 10) == 0, "Versus: the training room's N never used");
    check(frames_wanted(0, true, 24, true, 0, -1, 10) == 10 && frames_wanted(20, true, 24, false, 0, -1, 0) == 0 &&
              frames_wanted(20, true, 24, true, 15, -1, 0) == 0,
          "a replay: only its match's N (online flag or not), never the row nor a room");
    check(frames_wanted(20, true, 17, true, 0) == 0 && frames_wanted(20, true, 17, true, -1) == 0, "a Test Room with N 0, or not a Test Room: nothing online");
    check(keep_marked(0x3, 0x1, 0x2, 0x1, 0x2, true) == 0x3, "unchanged kinds: both kept");
    check(keep_marked(0x3, 0x1, 0x2, 0x2, 0x1, true) == 0, "a Test Room turned Training and a Training Test Room turned One on One: both dropped");
    check(keep_marked(0x3, 0x1, 0x2, 0x0, 0x2, true) == 0x2 && keep_marked(0x1, 0, 0, 0x1, 0, false) == 0x1 && keep_marked(0x1, 0, 0, 0, 0, false) == 0,
          "a slot turned Extreme: dropped; the room's lists not read: in either list kept");
    std::printf("View Room Settings: the rows as the game fills them, the marks saved\n");
    check(view_index(0, true, true) == 3 && view_index(2, true, true) == 4, "a marked One on One shows Test Room, a marked Training Training Test Room");
    check(view_index(1, true, true) == 1 && view_index(0, false, true) == 0 && view_index(2, false, true) == 2, "Extreme, and unmarked slots: the game's own");
    check(view_index(3, false, true) == 0 && view_index(4, false, true) == 2 && view_index(3, false, false) == 0 && view_index(4, false, false) == 2,
          "our index on an unmarked slot (a setting kept from earlier): back to the game's own");
    check(view_index(3, true, true) == 3 && view_index(4, true, false) == 4, "our index on a marked slot: kept");
    check(view_index(0, true, false) == 0 && view_index(2, true, false) == 2, "Restore Default Settings: the room's marks not shown");
    check(view_index(-1, true, true) == -1 && view_index(7, true, true) == 7, "an index not read or unknown: left");
    check(saved_marks(true, 0x0, 0x1, 0x8, 0x7, 0x8, 0x9) == 0x9, "saved untouched from the screen showing the marks: A Test Room, D Training Test Room");
    check(saved_marks(true, 0x3, 0x2, 0x0, 0x7, 0x8, 0x1) == 0x2, "A moved off Test Room: unmarked; B moved onto it: marked");
    check(saved_marks(true, 0x1, 0x1, 0x0, 0x6, 0x9, 0x1) == 0, "a row shown as Test Room but the request's lists not holding it as One on One: not marked");
    check(saved_marks(false, 0xF, 0x0, 0x0, 0x7, 0x8, 0x9) == 0x9, "the rows not read: the room's marks kept (keep_marked's)");
    check(saved_marks(true, 0x0, 0, 0, 0x5, 0xA, 0x3) == 0x3,
          "the screen did not show the marks (rows on the game's One on One / Training), saved untouched: the room's marks kept");
    check(saved_marks(true, 0x9, 0, 0, 0x5, 0xA, 0x3) == 0x2, "the same, A moved by the player (to Extreme and back counts): A unmarked, B kept");
    // 15/12 20:57 (PC3): the room marked A, B; the opening left A 0, B 2, C 0, D 2; the save read A 0, B 2, C 3, D 4 (the
    // game's own request: versus [0] training [1], C and D in no list; after our fix versus [0,2] training [1,3])
    {
        const uint32_t open = 0x02000200u, now = 0x04030200u;
        const unsigned ch = rows_changed(open, now);
        check(ch == 0xC, "rows_changed: C and D only");
        const unsigned kept = keep_marked(0x3, 0x5, 0xA, 0x5, 0xA, true);
        check(saved_marks(true, ch, 0x4, 0x8, 0x5, 0xA, kept) == 0xF, "15/12 20:57: A, B kept (untouched), C, D marked (on our values)");
    }
    check(rows_changed(0x04030200u, 0x04030200u) == 0 && rows_changed(0xFFFFFFFFu, 0x04030200u) == 0xF && rows_changed(0x040302FFu, 0x04030200u) == 0x1,
          "rows_changed: same rows none; a row not read at the opening counts as changed");
    {
        std::vector<std::pair<std::string, MatchValues>> m;
        remember_match(m, "a", { 10, 0 });
        remember_match(m, "b", { 20, 0 });
        remember_match(m, "a", { 15, 4 });
        remember_match(m, "", { 10, 0 });
        remember_match(m, "c", { 0, 0 });
        remember_match(m, "d", { 0, 9 });
        check(m.size() == 3 && m[0].first == "b" && m[1].first == "a" && m[1].second.kd == 15 && m[1].second.tp == 4 && m[2].first == "d",
              "a match again: moved last with its new values; no id / nothing to change: not kept; protection alone: kept");
        for (int i = 0; i < 250; ++i) remember_match(m, "m" + std::to_string(i), { 5, 0 });
        check(m.size() == kMatchesKept && m.front().first == "m50" && m.back().first == "m249", "the last 200 matches kept");
        std::vector<std::pair<std::string, MatchValues>> h = { { "x", { 10, 0 } }, { "y", { 12, 7 } }, { "w", { 40, 99 } }, { "v", { -2, -1 } } };
        const MatchValues x = match_values(h, "x"), y = match_values(h, "y"), w = match_values(h, "w"), v = match_values(h, "v"), q = match_values(h, "q");
        check(x.kd == 10 && x.tp == 0 && y.kd == 12 && y.tp == 7 && w.kd == 30 && w.tp == 15 && !v.any() && !q.any(),
              "a match's values read back exactly, clamped (N 0..30, P 0..15); unknown: none");
    }

    std::printf("Throw Distance: the values, the marker, the wall\n");
    check(kDistChoices == 31 && dist_of_choice(1) == 0 && dist_of_choice(2) == 5 && dist_of_choice(21) == 100 && dist_of_choice(22) == 110 &&
              dist_of_choice(31) == 200 && dist_of_choice(32) == 0,
          "choice 1 = Game, 2 = +5 cm ... 21 = +100 cm, 22 = +110 cm ... 31 = +200 cm (31 choices); out of range: Game");
    {
        bool ok = true;
        for (int c = 1; c <= kDistChoices; ++c) ok = ok && choice_of_dist(dist_of_choice(c)) == c;
        ok = ok && sanitize_dist(105) == 100 && sanitize_dist(119) == 110 && sanitize_dist(195) == 190;
        check(ok && sanitize_dist(37) == 35 && sanitize_dist(-5) == 0 && sanitize_dist(250) == 200 && sanitize_dist(4) == 0,
              "both ways; settings.json clamped to 0..200, rounded down to 5");
    }
    check(room_marker(0x1, 10, 9, 35) == 0x910A0700u, "slot A, -10 F, protection 9, +35 cm: 0x910A0700 (X / 5 in bits 8..15)");
    check(room_marker(0x2, 0, 0, 100) == 0x02001400u && marker_distance(0x02001400u) == 100 && marker_distance(0x0200FF00u) == 200 &&
              room_marker(0x2, 0, 0, 200) == 0x02002800u && marker_distance(0x02002800u) == 200 &&
              marker_distance(0x02000000u) == 0,
          "+100 cm: 20 in bits 8..15, +200 cm: 40; read back clamped to 200; none: Game");
    {
        const uint32_t m = room_marker(0x5, 23, 11, 60);
        check(marked_slots(m) == 0x5 && marker_frames(m) == 23 && marker_protection(m) == 11 && marker_distance(m) == 60,
              "every field read back exactly (slots A and C, 23 F, 11 F, 60 cm)");
        check(with_marker(0x0A0B0C0Du, 0) == 0x0000000Du, "a room losing our slots: our bits 8..31 cleared (we wrote them), the game's 0..7 kept");
        check(with_marker(0x00000C0Du, 0) == 0x00000C0Du, "a room that never held our slots: bits 8..15 left as the game has them");
    }

    std::printf("Parry Drive Rush Specials Online: the marker's bit 15, the room's values, the replay\n");
    {
        const uint32_t before = room_marker(0x5, 23, 11, 200);
        const uint32_t m = room_marker(0x5, 23, 11, 200, 1);
        check(m == (before | 0x8000u) && kRawDrBit == 0x8000u, "Blocked: bit 15 alone added (0x8000), every other bit as before");
        check(marked_slots(m) == 0x5 && marker_frames(m) == 23 && marker_protection(m) == 11 && marker_distance(m) == 200 && marker_raw_dr(m) == 1,
              "the existing fields read back unchanged beside it (slots, N, P, X at its top +200 cm = 40 in bits 8..13)");
        check(marker_raw_dr(before) == 0 && room_marker(0x5, 23, 11, 200, 0) == before && room_marker(0x5, 23, 11, 200, 7) == before,
              "Game (0), or anything not 1: no bit");
        check(room_marker(0, 10, 9, 35, 1) == 0, "no slot: no marker, the bit neither");
        check((m & 0x4000u) == 0 && (room_marker(0xF, 30, 15, 200, 1) & 0x00FFu) == 0, "bit 14 stays free, the game's 0..7 untouched");
        check(marker_distance(0x0200BF00u) == 200 && marker_distance(0x02008000u) == 0 && marker_distance(0x02009400u) == 100,
              "X read from bits 8..13 only: bit 15 never reads as distance");
        check(with_marker(0x000000ABu, m) == (m | 0xABu) && with_marker(m | 0xABu, 0) == 0xABu, "written and cleared with the marker (bits 8..15)");
        check(room_battle_frames(17, true, kCabinetVersus, 1, m) == 23 && room_battle_frames(17, true, kCabinetVersus, 2, m) == -1,
              "a Test Room battle in a marked booth reads it; an unmarked booth is not one");
        const RoomValues tr = room_training_values(true, m, kCabinetTraining, 1), un = room_training_values(true, m, kCabinetTraining, 2);
        const RoomValues out = room_training_values(false, m, kCabinetTraining, 1);
        check(tr.r == 1 && un.r == 0 && out.r == -1, "training area: a marked cabinet 1, an unmarked one 0 (never the row), outside a room -1");
        check(protection_wanted(1, true, 17, true, 1) == 1 && protection_wanted(1, true, 17, true, 0) == 0 && protection_wanted(0, true, 17, true, 1) == 1 &&
                  protection_wanted(1, true, 17, true, -1) == 0 && protection_wanted(1, true, 1, true, -1) == 0,
              "online: the room's bit only (the player's row never); Ranked / Casual / an unmarked cabinet: nothing");
        check(protection_wanted(1, true, 2, false, -1, un.r) == 0 && protection_wanted(0, true, 2, false, -1, tr.r) == 1 &&
                  protection_wanted(1, true, 2, false, -1, out.r) == 1 && protection_wanted(1, true, 3, false, -1, -1) == 1,
              "offline: a marked cabinet the room's bit, an unmarked one nothing, outside a room the row (Training, Versus)");
        check(protection_wanted(1, true, 24, true, -1, -1, 0) == 0 && protection_wanted(0, true, 24, true, -1, -1, 1) == 1,
              "a replay: only its match's bit, never the row");
        std::vector<std::pair<std::string, MatchValues>> mm;
        remember_match(mm, "r", { 0, 0, 0, 1 });
        remember_match(mm, "s", { 10, 0, 0, 0 });
        const MatchValues r = match_values(mm, "r"), s2 = match_values(mm, "s");
        const std::vector<std::pair<std::string, MatchValues>> odd = { { "t", { 0, 0, 0, 5 } } };
        check(mm.size() == 2 && r.rdr == 1 && r.any() && s2.rdr == 0 && !match_values(odd, "t").any(),
              "a match with the bit alone: kept, read back; a value not 1 in the file: read as 0");
        std::vector<std::pair<std::string, MatchValues>> hh;
        remember_match(hh, "none", { 10, 5, 100, 1, 0 });
        remember_match(hh, "both", { 10, 5, 100, 1, 1 });
        const std::vector<std::pair<std::string, MatchValues>> old_file = { { "old", { 12, 0, 0, 0 } } };
        const MatchValues h0 = match_values(hh, "none"), h1 = match_values(hh, "both");
        check(hh.size() == 2 && h0.any() && h0.hs == 0 && !h0.applied() && h1.hs == 1 && h1.applied() && match_values(old_file, "old").applied(),
              "the handshake's result kept: nothing applied (kept, its replay the game's own), applied; a match from before it: applied");
    }

    check(wall_split(100, 0).victim == 100 && wall_split(100, 0).thrower == 0, "no wall: the victim moves the whole push");
    check(wall_split(100, -30).victim == 70 && wall_split(100, -30).thrower == -30, "the wall refuses 30: the victim 70, the thrower 30 back the other way");
    check(wall_split(-100, 40).victim == -60 && wall_split(-100, 40).thrower == 40, "the same to the left");
    check(wall_split(100, -150).victim == -50 && wall_split(100, -150).thrower == -100,
          "a victim already past the wall: the thrower never takes more than the push");
    check(wall_split(100, 20).thrower == 0, "a correction the same way as the push (not the wall refusing it): the thrower stays");
    check(flight_dest(30, 35) == 65 && flight_dest(32760, 100) == 32767, "a flight's destination + X (a short)");
    {
        const int64_t cm = 65536, body = 35 * cm;
        check(stage_wall(800, 1, body) == 765 * cm && stage_wall(-800, -1, body) == -765 * cm, "the stage wall: scr_limit -+ 35 (765 on a 1600 stage)");
        const int64_t wr = stage_wall(800, 1, body), wl = stage_wall(-800, -1, body);
        // the x a flight covers: dest / t a frame (whole sfix steps) on t + 1 frames
        check(flight_travel(15, 9) == 109226 * 10, "Ken's forward throw at -10 F: 15 cm over 9 frames moves 16.66 cm (10 steps of 1.666, measured 732.68 -> 749.34)");
        check(flight_travel(30, 19) == 30 * 65536 / 19 * 20 && flight_travel(0, 9) == 0 && flight_travel(-5, 9) == 0 && flight_travel(15, 0) == 0,
              "Ryu's 30 cm over 19 frames; no dest, a negative dest or no time: nothing");
        // Ryu's forward throw (game 30 cm) at +100, the victim against the right wall at the release: all of X to the thrower
        FlightSplit s = flight_split(765 * cm, 1, 30, 100, wr, 19);
        check(s.take == 0 && s.give == 100, "the corner: the flight carries nothing more, the thrower takes the whole X (Ryu glued -> 100 cm)");
        s = flight_split(-765 * cm, -1, 15, 100, wl, 17);
        check(s.take == 0 && s.give == 100, "the left corner the same (Ken, game 15 cm)");
        s = flight_split(0, 1, 30, 100, wr, 19);
        check(s.take == 95 && s.give == 0 && flight_extra(30, s.take, 19) == 100 * cm,
              "mid-screen: dest.x carries 95 so the flight travels exactly 100 cm more (100 carried moved 105.3), the thrower stays");
        s = flight_split(700 * cm, 1, 30, 100, wr, 19);
        check(s.take == 0 && s.give == 100, "35 cm of room past the game's own end: the flight stays the game's, the thrower takes the whole X (never a part)");
        s = flight_split(-700 * cm, -1, 30, 100, wl, 19);
        check(s.take == 0 && s.give == 100, "the same to the left");
        // the coordinator's corner test of e152e31: Ken's forward throw on Ryu at -10 F (15 cm over 9 frames), Ryu let go at 732.68
        const int64_t ken_x0 = 732 * cm + 68 * cm / 100;
        s = flight_split(ken_x0, 1, 15, 100, wr, 9);
        check(s.take == 0 && s.give == 100, "Ken at +100: 15.66 cm of room after the game's 16.66: the whole 100 to Ken (was 17 + 83: Ryu's back rise lost 16)");
        s = flight_split(ken_x0, 1, 15, 15, wr, 9);
        check(s.take == flight_carry(15, 15, 9) && s.give == 0 && ken_x0 + flight_travel(15 + s.take, 9) <= wr,
              "Ken at +15: its carry moves 14.44 cm more, inside the 15.66 of room: the flight carries it");
        s = flight_split(ken_x0, 1, 15, 17, wr, 9);
        check(s.take == 0 && s.give == 17, "Ken at +17: its carry moves 16.67 > 15.66 of room: the thrower");
        s = flight_split(ken_x0, 1, 15, 10, wr, 9);
        check(s.take == 9 && s.give == 0 && flight_extra(15, 9, 9) == 10 * cm, "Ken at +10: dest.x +9 moves exactly 10 cm more, inside the room");
        // the edge: a flight with X ending exactly on the wall still carries it, one sfix past it does not
        const int64_t edge = wr - flight_travel(30 + flight_carry(30, 100, 19), 19);
        check(flight_split(edge, 1, 30, 100, wr, 19).take == 95 && flight_split(edge + 1, 1, 30, 100, wr, 19).give == 100,
              "ending on the wall: the flight; one sfix past it: the thrower");
        check(flight_split(-edge, -1, 30, 100, wl, 19).take == 95 && flight_split(-edge - 1, -1, 30, 100, wl, 19).give == 100, "the same to the left");
        s = flight_split(780 * cm, 1, 30, 100, wr, 19);
        check(s.take == 0 && s.give == 100, "a victim already past the wall: the thrower takes X, never more");
        s = flight_split(765 * cm, 0, 30, 100, wr, 19);
        check(s.take == 95 && s.give == 0 && flight_split(765 * cm, 1, 30, 0, wr, 19).give == 0, "no side known: the flight carries X; X 0: nothing");
        for (int64_t x0 = -800; x0 <= 800; x0 += 37) {
            const FlightSplit a = flight_split(x0 * cm, 1, 30, 100, wr, 19), b = flight_split(x0 * cm, -1, 30, 100, wl, 19);
            const bool ok = [](FlightSplit f) { return (f.take == 95 && f.give == 0) || (f.take == 0 && f.give == 100); }(a) &&
                            [](FlightSplit f) { return (f.take == 95 && f.give == 0) || (f.take == 0 && f.give == 100); }(b);
            if (!ok) { check(false, "everywhere: the carry or the whole X to the thrower, never a part"); break; }
        }
        // mid-screen exact: the flight travels X more, to half a step of dest.x's whole cm ((t + 1) / 2t cm), for Ken's 15 and Ryu's 30
        for (int game : { 15, 30 })
            for (int t : { 9, 11, 17, 19 }) {
                const int64_t half = (static_cast<int64_t>(t) + 1) * (65536 / t + 1) / 2;   // half the largest step one cm of dest.x moves
                std::string line;
                bool in = true;
                for (int x : { 5, 50, 100, 200 }) {
                    const int c = flight_carry(game, x, t);
                    const int64_t err = flight_extra(game, c, t) - static_cast<int64_t>(x) * cm;
                    if (err > half || -err > half) in = false;
                    for (int d : { -1, 1 }) {                                                    // and no whole cm nearer
                        const int64_t e2 = flight_extra(game, c + d, t) - static_cast<int64_t>(x) * cm;
                        if ((e2 < 0 ? -e2 : e2) < (err < 0 ? -err : err)) in = false;
                    }
                    char buf[64];
                    std::snprintf(buf, sizeof buf, "%s+%d: dest +%d %+.2f", line.empty() ? "" : ", ", x, c, static_cast<double>(err) / cm);
                    line += buf;
                }
                char head[96];
                std::snprintf(head, sizeof head, "game %d cm over %d F (at most %.2f off): ", game, t, static_cast<double>(half) / cm);
                check(in, (head + line).c_str());
            }
        check(flight_carry(15, 100, 9) == 90 && flight_extra(15, 90, 9) == 100 * cm && flight_travel(15 + 100, 9) - flight_travel(15, 9) > 111 * cm,
              "Ken's 15 over 9 F at +100: dest +90 moves exactly 100 cm more (dest +100 moved 111.1)");
        check(flight_carry(30, 100, 17) == 94 && flight_carry(30, 0, 17) == 0 && flight_carry(30, 100, 0) == 100,
              "Ryu's 30 over 17 F (Game) at +100: dest +94 (+100 moved 105.9); X 0: nothing; no time: X as it is");
        // the side, as the game sets the hit's RL_DIR (q35)
        check(release_dir(0, 0, 50 * cm, 0, true) == 1 && release_dir(0, 0, -50 * cm, 0, true) == 1, "Attr1 0: the thrower's facing (right: +x), wherever the victim is");
        check(release_dir(kDirByPosition, 0, -50 * cm, 0, true) == -1 && release_dir(kDirByPosition, 0, 50 * cm, 0, false) == 1,
              "Attr1 0x800: the victim's side of the thrower");
        check(release_dir(kDirBySpeed, 0, 0, -cm, true) == -1 && release_dir(kDirBySpeed | kDirByPosition, 0, 50 * cm, -cm, false) == 1,
              "Attr1 0x1000: the thrower's speed (0x800 first)");
        check(release_dir(kDirByPosition, 0, 0, 0, false) == -1 && release_dir(-1, 10, 5, 0, true) == -1, "a tie: the facing; Attr1 unknown: the position");
    }
    {   // the thrower's slide over the flight
        check(flight_slides(30, 80, 19) && !flight_slides(30, 0, 19) && !flight_slides(30, -300, 15) && !flight_slides(-10, 80, 19) && !flight_slides(30, 80, 1),
              "a flight slides: MoveDest.x >= 0, an arc (MoveDest.y > 0), MoveTime 2+; else the release moves the thrower at once");
        check(flight_give(30, 30, 200) == 200 && flight_give(30 + flight_carry(30, 200, 19), 30, 200) == 0 && flight_give(65, 30, 100) == 0,
              "the give from the flight's state: the corner (dest.x untouched) all of X, mid-screen (its carry, or any carry) nothing");
        check(flight_give(20, 30, 100) == -1 && flight_give(140, 30, 100) == -1 && flight_give(30, 30, 0) == -1,
              "not a flight we split (below the game's own, above X, X off): nothing");
        bool exact = true, quiet = true;
        for (int t : { 2, 3, 7, 15, 19, 40, 255 })
            for (int64_t give : { 1LL, 5LL * 65536, 100LL * 65536, 200LL * 65536, 200LL * 65536 + 12345 }) {
                int64_t sum = 0;
                for (int left = t - 1; left >= 1; --left) sum += slide_share(give, t, left);   // the frames of the flight, in order
                if (sum != give) exact = false;
                if (slide_share(give, t, t) || slide_share(give, t, 0) || slide_share(give, t, t + 3) || slide_share(give, t, -1)) quiet = false;
            }
        check(exact, "the shares of a flight sum to give exactly (give / (MoveTime - 1) a frame, the remainder on the last), every MoveTime");
        check(quiet, "no share on the release frame (countdown MoveTime), nor once the countdown is 0, nor out of range");
        const int64_t g = 200LL * 65536;
        check(slide_share(g, 19, 18) == g / 18 && slide_share(g, 19, 1) == g - (g / 18) * 17 && slide_share(g, 2, 1) == g,
              "Ryu (19 F) at +200 in the corner: 18 frames of 1/18, the remainder last; MoveTime 2: all on its one frame");
        // a rollback: frames 5..9 run again from the same states; each state gives the same share, the timeline's total stays give
        int64_t first[19] = {}, total = 0;
        for (int left = 18; left >= 1; --left) first[left] = slide_share(g, 19, left);
        bool same = true;
        for (int left = 14; left >= 10; --left) if (slide_share(g, 19, left) != first[left]) same = false;   // the re-run frames
        for (int left = 18; left >= 1; --left) total += first[left];
        check(same && total == g, "a rollback runs frames again: the same state gives the same share (nothing kept between frames)");
        check(slide_share(0, 19, 5) == 0 && slide_share(-g, 19, 5) == 0, "no give: no slide");
        // slide_done: the running sum of the shares, the frame's share its step
        bool sums = true, steps = true;
        for (int t : { 2, 3, 7, 19, 40, 255 })
            for (int64_t give : { 1LL, 100LL * 65536, 200LL * 65536 + 12345 }) {
                int64_t run = 0;
                if (slide_done(give, t, t) != 0 || slide_done(give, t, t + 1) != 0) sums = false;   // the release frame: nothing yet
                for (int left = t - 1; left >= 1; --left) {
                    run += slide_share(give, t, left);
                    if (slide_done(give, t, left) != run) sums = false;
                    if (slide_done(give, t, left) - slide_done(give, t, left + 1) != slide_share(give, t, left)) steps = false;
                }
                if (slide_done(give, t, 0) != give || slide_done(give, t, -1) != give) sums = false;   // the countdown at 0: all of it
            }
        check(sums, "slide_done = the shares moved so far: 0 at the release, give from the last flight frame on");
        check(steps, "slide_done(left) - slide_done(left + 1) = the frame's share (the push box's frame move is the game's own)");
        // push_shift: what the body push sees of our move, Ryu's flight at +100 in the corner (MoveTime 19)
        const int64_t c = 100LL * 65536;
        const PushShift rel = push_shift(c, 0, 19, 19, false, true), rel1 = push_shift(c, 0, 19, 19, false, false);
        check(rel.now == 0 && rel.prev == 0 && rel1.now == 0 && rel1.prev == 0,
              "the release frame and its hit stop (countdown untouched, not flying): no shift, sliding or not");
        const PushShift f1 = push_shift(c, 0, 19, 18, true, true), f18 = push_shift(c, 0, 19, 1, true, true);
        check(f1.now == c / 18 && f1.prev == 0 && f18.now == c && f18.prev == c - (c - (c / 18) * 17),
              "flying: the slide's sum this frame and the frame before (first frame 1/18 from 0, last frame the whole give)");
        const PushShift land = push_shift(c, 0, 19, 0, false, true);
        check(land.now == c && land.prev == c,
              "deep in the corner (take 0), landed: the whole give, the frame before too (Ryu's walk into the corner is the game's)");
        const int64_t tk = 35LL * 65536, gv = 65LL * 65536;
        const PushShift part = push_shift(gv, tk, 19, 0, false, true), part_f = push_shift(gv, tk, 19, 9, true, true);
        check(part.now == tk + gv && part.prev == part.now && part_f.now == slide_done(gv, 19, 9),
              "a split take + give (35 + 65, which flight_split no longer makes: all or nothing since e152e31), landed: the whole 100; flying: our move only");
        const PushShift early = push_shift(c, 0, 19, 6, false, true);
        check(early.now == slide_done(c, 19, 7) && early.prev == early.now,
              "a flight landed early at countdown 6: only the shares moved (the landing frame took none)");
        const PushShift one = push_shift(c, 0, 19, 18, true, false), one_after = push_shift(c, tk, 19, 0, false, false);
        check(one.now == c && one.prev == c && one_after.now == c + tk && one_after.prev == one_after.now,
              "a flight that does not slide (moved at the release): the give once its flight has started, the take too once landed");
        check(push_shift(0, tk, 19, 5, true, true).now == 0 && push_shift(c, 0, 1, 0, false, true).now == 0,
              "no give (mid-screen: unchanged), or not a flight: no shift");
        // every frame of a sliding flight: the shift's frame move (now - prev) is exactly the share our slide moved that frame
        bool same_move = true;
        for (int left = 18; left >= 0; --left) {
            const PushShift s = push_shift(c, 0, 19, left, left >= 1, true);
            if (s.now - s.prev != slide_share(c, 19, left)) same_move = false;
        }
        check(same_move, "the shift moves each frame by the share our slide moved: the push box covers the game's own frame move");
    }
    {
        std::vector<std::pair<std::string, MatchValues>> mm;
        remember_match(mm, "z", { 0, 0, 45 });
        const MatchValues z = match_values(mm, "z");
        check(mm.size() == 1 && z.dist == 45 && z.kd == 0 && z.any(), "a match with the distance alone: kept, read back");
    }

    std::printf("Throw Protection: the values, the gate, the writes\n");
    check(kProtChoices == 16 && prot_of_choice(1) == 0 && prot_of_choice(2) == 1 && prot_of_choice(16) == 15 && prot_of_choice(17) == 0 && prot_of_choice(0) == 0,
          "choice 1 = Game, 2 = 1 F ... 16 = 15 F; out of range: Game");
    {
        bool ok = true;
        for (int v = 0; v <= kMaxProtect; ++v) ok = ok && prot_of_choice(choice_of_prot(v)) == v;
        check(ok && sanitize_prot(-1) == 0 && sanitize_prot(30) == 15 && sanitize_prot(9) == 9, "both ways; settings.json clamped to 0..15");
    }
    check(protection_wanted(9, true, 2, false, -1) == 9 && protection_wanted(9, true, 3, false, -1) == 9 && protection_wanted(9, true, 4, false, -1) == 9,
          "offline Training / Versus: the player's row");
    check(protection_wanted(0, true, 2, false, -1) == 0 && protection_wanted(9, true, 1, false, -1) == 0 && protection_wanted(9, false, 2, false, -1) == 0,
          "Game, Arcade, no battle: nothing");
    check(protection_wanted(9, true, 14, true, -1) == 0 && protection_wanted(9, true, 17, true, 11) == 11 && protection_wanted(0, true, 17, true, 0) == 0,
          "online: only a Test Room, with the room's P (never the row)");
    check(protection_wanted(9, true, 2, false, -1, 4) == 4 && protection_wanted(9, true, 2, false, -1, 0) == 0 && protection_wanted(9, true, 2, false, -1, -1) == 9,
          "a room's training area: a marked cabinet's P over the row (its Game too); outside a room (-1): the row");
    check(protection_wanted(9, true, 24, true, -1, -1, 6) == 6 && protection_wanted(9, true, 24, false, -1, -1, -1) == 0,
          "a replay: only its match's P");
    check(free_transition(35, 0) && !free_transition(0, 1) && !free_transition(35, 35) && free_transition(20, 0),
          "act_st_set's rule: from GETUP (35) or another non-free state into a free one; never free to free");
    check(protection_write(0, 2, false, 9) == 10 && protection_write(3, 2, false, 9) == 10 && protection_write(1, 2, false, 15) == 16,
          "a wake-up's end where the call set the game's 2: P + 1 (the game's 2 reads 1 on the first free frame)");
    check(protection_write(2, 2, true, 9) == 10 && protection_write(2, 2, false, 9) == -1,
          "2 before and after: only when the free transition is known to have set it");
    check(protection_write(0, 3, true, 9) == -1 && protection_write(0, 0, true, 9) == -1 && protection_write(0, 2, true, 0) == -1,
          "anything but the game's 2, or P Game: left");
    check(protection_write(0, 2, true, 1) == 2, "P 1 = the game's own 2 (1 protected frame)");
    {
        bool ok = true;                             // the countdown: the value read on the first free frame is the write minus 1
        for (int p = 1; p <= kMaxProtect; ++p) ok = ok && protection_write(0, 2, true, p) - 1 == p;
        check(ok, "every P 1..15: exactly P protected frames counted from the first free frame");
    }

    std::printf("The replay upload at an online match's end: skipped only for a Test Room the handshake applied\n");
    check(upload_decision(kModeCustomRoom, 10, 0, 0, 0, 1, 0).skip && upload_decision(kModeCustomRoom, 0, 5, 0, 0, 1, 30).skip &&
              upload_decision(kModeCustomRoom, 0, 0, 100, 0, 1, kLiveRoomAge).skip && upload_decision(kModeCustomRoom, 0, 0, 0, 1, 1, 1).skip,
          "a Test Room the handshake applied (any one value in force, read within 10 s): skipped");
    check(!upload_decision(kModeCustomRoom, 10, 5, 100, 1, 0, 0).skip && !upload_decision(kModeCustomRoom, 10, 5, 100, 1, -1, 0).skip,
          "the handshake failed (0) or never decided (-1): the upload kept");
    check(!upload_decision(kModeCustomRoom, 0, 0, 0, 0, 1, 0).skip && !upload_decision(kModeCustomRoom, -1, -1, -1, -1, 1, 0).skip,
          "no value in force (a room read with nothing, or never read): the upload kept");
    check(!upload_decision(kModeReplay, 10, 0, 0, 0, 1, 0).skip && !upload_decision(2, 10, 0, 0, 0, 1, 0).skip &&
              !upload_decision(-1, 10, 0, 0, 0, 1, 0).skip,
          "not mode 17 (a replay, Training, the mode not read): the upload kept");
    check(!upload_decision(kModeCustomRoom, 10, 0, 0, 0, 1, kLiveRoomAge + 1).skip &&
              !upload_decision(kModeCustomRoom, 10, 0, 0, 0, 1, 0u - 5u).skip,
          "the room last read live more than 10 s ago (or a frame count gone backwards): the upload kept");
    check(std::string(upload_decision(kModeCustomRoom, 10, 0, 0, 0, 0, 0).why) == "the input handshake applied nothing" &&
              std::string(upload_decision(kModeCustomRoom, 10, 0, 0, 0, 1, 0).why) == "a Test Room match the input handshake applied",
          "each decision tells why (the log line)");



    std::printf("%s\n", g_fails ? "FAILED" : "all ok");
    return g_fails ? 1 : 0;
}
