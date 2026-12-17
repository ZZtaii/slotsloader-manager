// SF6 Slots -- the Test Room's input handshake (handshake.cpp; Wael's GO 15/12): pure logic, no game type here (unit test:
// plugin/tests/handshake_test.cpp).
//
// Why: a Test Room's values (Throw Knockdown, Protection, Distance, Parry Drive Rush Specials) may only change a match when BOTH
// players run the mod; a player without it simulates the game's own rules, and the two copies of the match would part (a desync).
// No field of the room or of the players tells it (the 2-PC probe of 15/12), so each mod says it through the match's own inputs.
//
// Where (read in the game, 15/12): the network input round starts at READY (bBattleFlow's start-round phases call
// uBattleCore::startRound and BattleFlow::InitBattleInput, which sets sGame.stage_timer to 0, then BattleFlow::ToReady: fight_st 3,
// pl_sys_timer 190). The intro (APPEAR, fight_st 2) runs before it on each PC alone: the first 2-PC match ran it 68 frames on PC3
// and about 47 on the laptop. READY runs 190 frames in every round, intro skipped or not; under it (pl_move_limit 2) the input is
// read and buffered, no command is approved, the fighters do not move. So: round 1's READY (RoundNo 0, fight_st 3), its frames by
// stage_timer.
//
// The pattern: on READY frames kSendFrom .. kSendFrom + kSteps * kHold - 1, each mod REPLACES its own player's 4 direction bits (the
// word handed to the network) with kPattern, each step held kHold frames; buttons untouched (no button is ever added). Absolute
// directions (1 up, 2 down, 4 left, 8 right): U D R L DL DR UL UR D R, every step a change, two reversals (U-D, R-L) inside it,
// never a neutral step. Over the network the input lands a few frames later (the input delay), and a frame may repeat or drop when
// the delay changes: so the history is searched for the 10 steps in order, each 1..kRunMax frames, the first starting between
// kFirstMin and kFirstMax. A human cannot hit ten such changes, each within 4 frames, by chance.
//
// The decision: once per match, at READY frame kDecideAt (40 frames before FIGHT at 190), from the histories the game simulated:
// both players' words recorded on every simulated READY frame, all read inside sCommand.UpdateCommandKey (called for each fighter
// on every simulated frame; a rolled-back frame is written again when simulated again), in several layers (Wael 15/12 21:02: the
// first 2-PC match saw only zeros in the command word, both PCs, both players: the command layer is neutral under READY):
//   0 the command word (UpdateCommandKey's _Input, its low 4 bits), 1..3 the battle input of that player for that frame
//   (gBattle.Input.StorageData.Info[p]: _InputNew, InputNew32, InputNow32), read with the game's own FLAG_UP / DOWN / LEFT / RIGHT.
//   The decision takes the first layer, in that order, where both patterns are found (decide_any); the layer is in the digest and
//   the sync log. (The network's getInput words are logged, never decided on: the mod reads them once a drawn frame, not once a
//   simulated frame, so a rollback does not write them again.) The last frame read (kReadLast) is kDecideAt
//   - kReadLast frames old by then: far past any rollback, so both PCs read the same confirmed words. Both patterns found: the
//   room's values apply for the whole match; anything else: nothing for the whole match, with the reason.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace slots::hs {

// FIGHT_ST values (checked by name in the game's enum at start: handshake.cpp)
constexpr int kAppear = 2, kReady = 3, kFinish = 7;

constexpr int kSteps = 10, kHold = 2;
constexpr int kSendFrom = 20;                                  // READY frames 20..39
constexpr int kSendTo = kSendFrom + kSteps * kHold - 1;
// The pattern is also the mods' version (Wael's GO 16/12): this one says "this mod skips the replay upload of a Test Room match the
// handshake applied" (throw_kd.cpp). The 15/12 builds sent U D L R UL DR UR DL U R (1 2 4 8 5 10 9 6 1 8), which this search never
// takes (nor its mirror): a 15/12 build and this one see no pattern from each other and apply nothing, so a match the handshake
// applies is always one where both mods skip the upload. Raise it again the same way when both sides must announce something new.
constexpr uint8_t kPattern[kSteps] = { 1, 2, 8, 4, 6, 10, 5, 9, 2, 8 };
constexpr int kRunMax = 4;                                     // a step seen 1..4 frames (the delay may repeat or drop a frame)
constexpr int kFirstMin = kSendFrom - 2, kFirstMax = kSendFrom + 24;   // the input delay: up to 24 frames
constexpr int kReadLast = kFirstMax + kSteps * kRunMax;        // 84: the last frame the search may read
constexpr int kDecideAt = 150;                                 // READY frame of the decision (FIGHT at 190)
constexpr int kFrames = 192;                                   // READY frames recorded: 0..191
constexpr int kShowFrom = kSendFrom - 4, kShowTo = kReadLast;  // the history shown in the log

static_assert(kDecideAt - kReadLast >= 60, "the decision reads frames far past any rollback");
static_assert(kSendTo < kFirstMax && kReadLast < kFrames && kDecideAt < 190, "the window fits in READY");

// The direction the mod sends on READY frame f, -1 outside the pattern
inline int sent_dir(int f) { return f < kSendFrom || f > kSendTo ? -1 : kPattern[(f - kSendFrom) / kHold]; }
// The 4 direction bits replaced, everything else of the word kept
inline uint32_t with_dir(uint32_t word, int dir) { return dir < 0 ? word : (word & ~0xFu) | (static_cast<uint32_t>(dir) & 0xFu); }
// The game's direction flags of a pad word (app.FBattleInput.FLAG_UP / DOWN / LEFT / RIGHT, read in the game; 1 2 4 8 until then)
struct DirFlags {
    uint32_t u = 1, d = 2, l = 4, r = 8;
    uint32_t all() const { return u | d | l | r; }
    bool usable() const { return u && d && l && r && (u & (u - 1)) == 0 && (d & (d - 1)) == 0 && (l & (l - 1)) == 0 && (r & (r - 1)) == 0 &&
                                 (u | d | l | r) == (u ^ d ^ l ^ r); }
};
// A word's direction as the pattern writes it (1 up, 2 down, 4 left, 8 right)
inline uint8_t dir_of(uint32_t w, const DirFlags& f) {
    return static_cast<uint8_t>(((w & f.u) ? 1 : 0) | ((w & f.d) ? 2 : 0) | ((w & f.l) ? 4 : 0) | ((w & f.r) ? 8 : 0));
}
// The pattern's direction written with the game's flags, every other bit kept
inline uint32_t with_dir_f(uint32_t w, int dir, const DirFlags& f) {
    if (dir < 0) return w;
    w &= ~f.all();
    return w | ((dir & 1) ? f.u : 0u) | ((dir & 2) ? f.d : 0u) | ((dir & 4) ? f.l : 0u) | ((dir & 8) ? f.r : 0u);
}
// Left and right swapped (the history read mirrored, in case the game hands the words by side)
inline uint8_t mirrored(uint8_t d) { return static_cast<uint8_t>((d & 3u) | ((d & 4u) << 1) | ((d & 8u) >> 1)); }

// One player's READY history: the direction bits of each frame simulated (seen = recorded at least once)
struct History {
    uint8_t dir[kFrames] = {};
    uint8_t seen[kFrames] = {};
};

// The search's result: start >= 0 found (start .. end, mirrored or not); else the furthest step reached, for the log
struct Found {
    int start = -1, end = -1;
    bool mirror = false;
    int step = -1, at = -1, got = -1, want = -1;   // not found: step reached, its frame, the direction there (-1 not seen), wanted
};

inline Found find_one(const History& h, bool mirror) {
    Found best;
    auto want_of = [&](int i) { return mirror ? mirrored(kPattern[i]) : kPattern[i]; };
    for (int k = kFirstMin; k <= kFirstMax; ++k) {
        int j = k, i = 0, fail_at = k;
        for (; i < kSteps; ++i) {
            const uint8_t w = want_of(i);
            int run = 0;
            while (j + run < kFrames && run <= kRunMax && h.seen[j + run] && h.dir[j + run] == w) ++run;
            if (run == 0) { fail_at = j; break; }
            if (run > kRunMax) {
                if (i < kSteps - 1) { fail_at = j + kRunMax; ++i; break; }    // held too long: the next step never came in time
                run = kRunMax;                                              // the last step: the player's own input may go on with it
            }
            j += run;
        }
        if (i == kSteps && j > k) {
            Found f;
            f.start = k;
            f.end = j - 1;
            f.mirror = mirror;
            return f;
        }
        if (i > best.step) {
            best.step = i;
            best.at = fail_at;
            best.got = fail_at < kFrames && h.seen[fail_at] ? h.dir[fail_at] : -1;
            best.want = i < kSteps ? want_of(i) : -1;
            best.mirror = mirror;
        }
    }
    return best;
}
inline Found find(const History& h) {
    const Found a = find_one(h, false);
    if (a.start >= 0) return a;
    const Found b = find_one(h, true);
    if (b.start >= 0) return b;
    return b.step > a.step ? b : a;
}

// The histories' digest (frames kShowFrom..kShowTo, both players): the same on both PCs = the same confirmed inputs
inline uint32_t digest(const History h[2]) {
    uint32_t x = 2166136261u;
    for (int p = 0; p < 2; ++p)
        for (int f = kShowFrom; f <= kShowTo; ++f) {
            x = (x ^ (h[p].seen[f] ? h[p].dir[f] : 0xFFu)) * 16777619u;
        }
    return x;
}
// One hex digit per frame kShowFrom..kShowTo ('.' never simulated)
inline std::string history_text(const History& h) {
    std::string s;
    for (int f = kShowFrom; f <= kShowTo; ++f) s += h.seen[f] ? "0123456789ABCDEF"[h.dir[f] & 0xF] : '.';
    return s;
}
inline int seen_count(const History& h) {
    int n = 0;
    for (int f = 0; f < kFrames; ++f) n += h.seen[f] ? 1 : 0;
    return n;
}
inline std::string found_text(const Found& f) {
    char b[160];
    if (f.start >= 0) std::snprintf(b, sizeof b, "seen on frames %d..%d%s", f.start, f.end, f.mirror ? " (left / right mirrored)" : "");
    else if (f.step < 0) std::snprintf(b, sizeof b, "NOT seen (nothing recorded)");
    else if (f.got < 0) std::snprintf(b, sizeof b, "NOT seen (best: step %d of %d, frame %d never simulated)", f.step + 1, kSteps, f.at);
    else std::snprintf(b, sizeof b, "NOT seen (best: step %d of %d at frame %d: direction %d, wanted %d)", f.step + 1, kSteps, f.at, f.got, f.want);
    return b;
}

// The decision, the same on both PCs from the same histories. vanilla: this PC plays as a player without the mod (settings.json
// "two_pc_vanilla", the 2-PC test). ready: the handshake's hooks and fields were all found.
struct Verdict {
    bool apply = false;
    const char* code = "";             // short, for the sync log
    std::string why;
    Found f[2];
    uint32_t digest = 0;
    int layer = -1;                    // decide_any: the layer both patterns were found in (-1 none)
};
inline Verdict decide(const History h[2], bool vanilla, bool ready) {
    Verdict v;
    v.f[0] = find(h[0]);
    v.f[1] = find(h[1]);
    v.digest = digest(h);
    if (!ready) { v.code = "off"; v.why = "the handshake is off (a hook or field missing: see the log's start)"; return v; }
    if (vanilla) { v.code = "vanilla"; v.why = "two_pc_vanilla: this PC plays as a player without the mod"; return v; }
    const bool a = v.f[0].start >= 0, b = v.f[1].start >= 0;
    if (a && b) { v.apply = true; v.code = "both"; v.why = "both players' patterns seen"; return v; }
    v.code = !a && !b ? "none" : !a ? "p1_missing" : "p2_missing";
    v.why = !a && !b ? "neither player's pattern seen" : !a ? "P1's pattern not seen (P1 without the mod?)" : "P2's pattern not seen (P2 without the mod?)";
    return v;
}

// The layers recorded (handshake.cpp), in the order the decision tries them
constexpr int kLayers = 4;
inline const char* layer_name(int i) {
    static const char* const n[kLayers] = { "the command word (UpdateCommandKey _Input)", "Info._InputNew", "Info.InputNew32", "Info.InputNow32" };
    return i >= 0 && i < kLayers ? n[i] : "?";
}
// The decision over the layers: the first layer (in order) where both players' patterns are found applies; none: nothing, with
// the reason (both patterns seen but never in one layer: "split", nothing). The digest covers every layer, and the layer found.
inline Verdict decide_any(const History h[kLayers][2], bool vanilla, bool ready) {
    Verdict first;
    bool any_a = false, any_b = false;
    uint32_t x = 2166136261u;
    for (int i = 0; i < kLayers; ++i) x = (x ^ digest(h[i])) * 16777619u;
    for (int i = 0; i < kLayers; ++i) {
        Verdict v = decide(h[i], vanilla, ready);
        if (i == 0) first = v;
        any_a = any_a || v.f[0].start >= 0;
        any_b = any_b || v.f[1].start >= 0;
        if (v.apply) {
            v.layer = i;
            v.digest = (x ^ static_cast<uint32_t>(i + 1)) * 16777619u;
            v.why += std::string(" in ") + layer_name(i);
            return v;
        }
    }
    first.digest = x * 16777619u;
    if (!ready || vanilla) return first;
    first.code = !any_a && !any_b ? "none" : any_a && any_b ? "split" : !any_a ? "p1_missing" : "p2_missing";
    first.why = !any_a && !any_b ? "neither player's pattern seen, in any layer"
              : any_a && any_b   ? "both patterns seen, but never in the same layer"
              : !any_a           ? "P1's pattern not seen in any layer (P1 without the mod?)"
                                 : "P2's pattern not seen in any layer (P2 without the mod?)";
    return first;
}
// Raw words of frames from..to as runs ("f16-19 00000000, f20-21 00000001, ..."; '-' never recorded)
inline std::string runs_text(const uint32_t* w, const uint8_t* seen, int from, int to) {
    std::string s;
    int f = from;
    while (f <= to) {
        int g = f;
        while (g + 1 <= to && seen[g + 1] == seen[f] && (!seen[f] || w[g + 1] == w[f])) ++g;
        char b[48];
        int n = g > f ? std::snprintf(b, sizeof b, "f%d-%d", f, g) : std::snprintf(b, sizeof b, "f%d", f);
        if (n < 0) n = 0;
        if (seen[f]) std::snprintf(b + n, sizeof b - static_cast<size_t>(n), " %08X", w[f]);
        else std::snprintf(b + n, sizeof b - static_cast<size_t>(n), " -");
        if (!s.empty()) s += ", ";
        s += b;
        f = g + 1;
    }
    return s;
}

// The match's state, from what the frame reads (game thread, once per frame)
struct Obs {
    bool battle = false;               // an online Custom Room battle (gBattle.Setting.IsOnline, game mode 17), or the offline test
    uintptr_t pl0 = 0, pl1 = 0;        // its fighters (cPlayer)
    bool room = false;                 // its room read as a Test Room this frame, with these values
    int n = -1, p = -1, x = -1, r = -1;
    int round = -1, fight = -1, stage = -1;   // RoundNo, fight_st, stage_timer; -1 not read
};
struct Event {
    bool arm = false;                  // a match starts: histories cleared, recording on
    bool decide = false, late = false; // decide now (late: after round 1's READY, the fight already on)
    bool end = false;                  // the match's handshake is over (log its check line)
    const char* end_why = "";
    bool ended_decided = false, ended_ready_seen = false;
};
struct Gate {
    enum St { Idle, Wait, Done };
    int st = Idle;
    uintptr_t pl0 = 0, pl1 = 0;
    bool from_start = false;           // armed before round 1's READY: its pattern may be sent
    bool ready_seen = false;           // round 1's READY seen
    bool have_room = false;
    int n = -1, p = -1, x = -1, r = -1;   // the room's values, last read (frozen at the decision)
    bool apply = false, late = false, fin = false;

    void reset() { *this = Gate{}; }
    Event step(const Obs& o) {
        Event e;
        auto end = [&](const char* why) {
            e.end = true;
            e.end_why = why;
            e.ended_decided = st == Done;
            e.ended_ready_seen = ready_seen;
        };
        if (!o.battle) {
            if (st != Idle) end("the battle is over");
            reset();
            return e;
        }
        if (st != Idle && (o.pl0 != pl0 || o.pl1 != pl1)) { end("other fighters"); reset(); }
        if (st == Done && fin && o.round == 0 && o.fight >= 0 && o.fight <= kAppear) { end("the match is over (a new match starts)"); reset(); }
        if (st == Idle) {
            st = Wait;
            pl0 = o.pl0;
            pl1 = o.pl1;
            from_start = o.round == 0 && o.fight >= 0 && o.fight < kReady;
            e.arm = true;
        }
        if (o.room && st == Wait) { have_room = true; n = o.n; p = o.p; x = o.x; r = o.r; }   // (frozen once decided)
        if (o.round == 0 && o.fight == kReady) ready_seen = true;
        if (st == Wait && o.round >= 0 && o.fight >= 0) {
            const bool in_ready = o.round == 0 && o.fight == kReady;
            if ((in_ready && o.stage >= kDecideAt) || o.round > 0 || (o.round == 0 && o.fight > kReady)) {
                e.decide = true;
                e.late = !in_ready;
            }
        }
        if (st == Done && o.fight == kFinish) fin = true;
        return e;
    }
    // After a decide event: the verdict (the caller adds what only it knows: a Test Room read, the handshake ready)
    void settle(bool yes, bool was_late) {
        st = Done;
        apply = yes && have_room;
        late = was_late;
    }
    // The room's values may apply now (decided, both patterns seen)
    bool applies() const { return st == Done && apply; }
    // The pattern may be sent this frame (the caller adds: a Test Room, not vanilla, the hooks in)
    bool may_send() const { return st == Wait && from_start; }
};

}  // namespace slots::hs
