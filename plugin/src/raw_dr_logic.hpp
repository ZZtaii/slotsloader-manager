// SF6 Slots -- Options' "Parry Drive Rush Specials" row (raw_dr.cpp, Wael 15/12): the values, the triggers' kinds, the group copy.
// Pure, no game access (plugin/tests/raw_dr_test.cpp).
//
// Wael 15/12: an option that blocks SPECIAL moves during a RAW Drive Rush only (the dash out of Drive Parry, 66 from the parry; a
// Drive Rush cancelled from a normal is not affected). Ryu, raw Drive Rush then 236+HK comes out as 6+HK: the special is refused
// and the game's own priority falls back to the next move the input matches. Normals, command normals, throws, Super Arts, Drive
// Impact, Drive Reversal and anything after the Drive Rush action has ended stay as the game has them, except a special in the kara
// window of the action started straight out of the raw Drive Rush (its frames 0-1; Wael 15/12: "the follow-up's kara window" below).
//
// What the game does (its code read on PC1 for the 10/12 build, its data read here from every fighter's files on 15/12):
//   - the raw Drive Rush and the Drive Rush cancel are two trigger rows of their own, each starting its own action: the tags
//     DRIVE_STEP_P (bit 21 of BCM.TRIGGER.category_flags, the parry's) and DRIVE_STEP_C (bit 20, the cancel's), both of
//     function 13 (DRIVE_STEP) (q30). Ryu: trigger 91 / 92 start 740 (raw), 46 / 94 start 739 (cancel).
//   - while an action runs, each of its CharacterAsset.TriggerKeys whose frames hold opens its TriggerGroup (the engine copies the
//     key's group number every frame, Engine.SetupTrigger); cPlayer.updateTriggerGroup builds the frame's allowed set from the
//     groups open (BCM.RESOURCE.pTrgGrp, a Dictionary of group number -> BCM.TRIGGER_GROUP, one per player), and the highest
//     numbered trigger of that set the input matches fires (q29, q10 4.2-4.5). A trigger outside every open group is never
//     tested: the next one the input matches fires (Ryu's 236+HK ends on 6+HK: his command normal).
//   - every fighter's raw Drive Rush action (the files of 15/12, 31 fighters) has two TriggerKeys (frames 1-17 DEFER, 17-55),
//     both on ONE group that the Drive Rush cancel's action opens too (Ryu 740 / 739: group 46, 58 triggers, 31 of them
//     specials). So the group itself cannot change: the raw Drive Rush's keys are pointed at a COPY of it without the specials,
//     added to each player's dictionary under a new number (one above the highest number either player's dictionary holds).
//     Data only, set before the fight's first frame, given back exactly at the end: nothing is written while the battle runs (the
//     follow-up's kara window is the one answer changed while it runs: a hook's return value, decided from the game's state).
//   - a special: category_flags with MOVE_SP (0x2000) or MOVE_EX (0x4000, the OD version), never MOVE_SA (0x8000, Super Arts) or
//     MOVE_DRIVE (0x10000: Drive Impact, Drive Reversal) (cWork.ATCK_CATEGORY's names, q3). Ryu: triggers 48..85, 150..161 and
//     171 (his specials and their OD versions); his Super Arts (120..133), Drive Impact / Reversal (110..112), normals, command
//     normals and throw stay in the copy.
//   - a command grab stays allowed (Wael 15/12: a special that is a throw, Zangief's SPD, Manon's grabs...), in the copy and in the
//     follow-up's kara window: a special whose category_flags also has bit 18 (0x40000, kMoveGrab). The game's own tag: in the
//     15/12 files (31 fighters) it is on 64 specials, the 60 whose action holds a throw box (attack key CollisionType 2: Zangief's
//     360+P / 63214+K / air 360+K, Manon's 63214+P (5 medal levels each), Lily's, E. Honda's and Alex's grabs, Jamie's 63214+K,
//     Kimberly's, Cammy's, Akuma's and Marisa's air or follow-up throws, A.K.I.'s) and Blanka's 236+K (4: no throw box in its first
//     action, its OD version catches on hit); on Super Art grabs too (a Super Art is never blocked). The neutral throw has bit 17
//     instead (0x20000), not a special. Ryu, Ken, Luke, Chun-Li and 16 others have none.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace slots::rawdr {

constexpr uint64_t kMoveNormal = 0x800, kMoveUnique = 0x1000;          // a normal; with 0x1000 a command normal
constexpr uint64_t kMoveSp = 0x2000, kMoveEx = 0x4000, kMoveSa = 0x8000, kMoveDrive = 0x10000;
constexpr uint64_t kMoveGrab = 0x40000;                                 // a grab (a command grab when the trigger is a special)
constexpr uint64_t kDriveStepCancel = 1ull << 20, kDriveStepParry = 1ull << 21;
constexpr int kFunctionDriveStep = 13;        // BCM.TRIGGER.function_id DRIVE_STEP
constexpr int kTriggers = 256;                // BCM.TRIGGER_FLAG: 4 words of 64 bits, bit i = trigger i
constexpr int kGroupProbe = 512;              // the group numbers looked for in a dictionary (the files' highest: 152)

inline bool is_special(uint64_t cat) { return (cat & (kMoveSp | kMoveEx)) != 0 && (cat & (kMoveSa | kMoveDrive)) == 0; }
inline bool is_grab(uint64_t cat) { return is_special(cat) && (cat & kMoveGrab) != 0; }       // a command grab: allowed
inline bool is_blocked(uint64_t cat) { return is_special(cat) && (cat & kMoveGrab) == 0; }    // a special the option blocks
inline bool is_parry_rush(uint64_t cat, int function) { return (cat & kDriveStepParry) != 0 && function == kFunctionDriveStep; }
// A trigger's kind, for the log
inline const char* kind_of(uint64_t cat, int function) {
    if (function == kFunctionDriveStep) return (cat & kDriveStepParry) ? "a raw Drive Rush" : "a Drive Rush";
    if (cat & kMoveSa) return "a Super Art";
    if (cat & kMoveDrive) return "a Drive move";
    if ((cat & kMoveEx) && (cat & kMoveGrab)) return "an OD command grab (allowed)";
    if ((cat & kMoveSp) && (cat & kMoveGrab)) return "a command grab (allowed)";
    if (cat & kMoveEx) return "an OD special";
    if (cat & kMoveSp) return "a special";
    if (cat & kMoveUnique) return "a command normal";
    if (cat & kMoveNormal) return "a normal";
    return "another move";
}

// A BCM.TRIGGER_FLAG's 256 bits
struct Flags {
    uint64_t w[4] = {};
    bool test(int i) const { return i >= 0 && i < kTriggers && ((w[i >> 6] >> (i & 63)) & 1u) != 0; }
    void set(int i) { if (i >= 0 && i < kTriggers) w[i >> 6] |= 1ull << (i & 63); }
    int count() const {
        int n = 0;
        for (uint64_t v : w) for (; v; v &= v - 1) ++n;
        return n;
    }
    Flags without(const Flags& o) const { Flags r; for (int k = 0; k < 4; ++k) r.w[k] = w[k] & ~o.w[k]; return r; }
    Flags with(const Flags& o) const { Flags r; for (int k = 0; k < 4; ++k) r.w[k] = w[k] & o.w[k]; return r; }
    bool operator==(const Flags& o) const { return w[0] == o.w[0] && w[1] == o.w[1] && w[2] == o.w[2] && w[3] == o.w[3]; }
    bool operator!=(const Flags& o) const { return !(*this == o); }
};

// settings.json "raw_dr" / "raw_dr_online": 0 the game's own, 1 specials blocked; the rows' choice: 1 Game, 2 Blocked
inline int sanitize(int64_t v) { return v == 1 ? 1 : 0; }
inline int value_of_choice(int64_t c) { return c == 2 ? 1 : 0; }
inline int choice_of_value(int v) { return sanitize(v) + 1; }

// One fighter's trigger table as read (BCM.RESOURCE.pTrigger, index = trigger number): the raw Drive Rush's actions and the specials
struct Trg { uint64_t cat = 0; int function = -1; int action = -1; };
struct Table {
    std::vector<int> rush;                    // the actions a raw Drive Rush trigger starts (sorted, unique)
    std::vector<int> rush_triggers;           // those triggers
    Flags specials;                           // the specials blocked (never the command grabs)
    Flags grabs;                              // the command grabs (specials, kept)
};
inline Table read_table(const std::vector<Trg>& t) {
    Table r;
    for (size_t i = 0; i < t.size() && i < static_cast<size_t>(kTriggers); ++i) {
        const Trg& x = t[i];
        if (x.action < 0) continue;
        if (is_parry_rush(x.cat, x.function)) {
            r.rush_triggers.push_back(static_cast<int>(i));
            if (std::find(r.rush.begin(), r.rush.end(), x.action) == r.rush.end()) r.rush.push_back(x.action);
        }
        if (is_blocked(x.cat)) r.specials.set(static_cast<int>(i));
        if (is_grab(x.cat)) r.grabs.set(static_cast<int>(i));
    }
    std::sort(r.rush.begin(), r.rush.end());
    return r;
}
// The kind of the move an action is (the triggers that start it), for the log: the first trigger found, -1 when none starts it
inline int trigger_of(const std::vector<Trg>& t, int action) {
    for (size_t i = t.size(); i-- > 0;)                       // the highest number first: the one the game tries first
        if (t[i].action == action) return static_cast<int>(i);
    return -1;
}

// The copies' numbers: one above the highest number either player's dictionary holds, one per group copied, in the order of the
// groups' own numbers. Both PCs read the same data: the same numbers. -1: not one of the groups copied.
inline int copy_id(int max_used, const std::vector<int>& origs, int orig) {
    std::vector<int> s = origs;
    std::sort(s.begin(), s.end());
    s.erase(std::unique(s.begin(), s.end()), s.end());
    const auto it = std::find(s.begin(), s.end(), orig);
    if (it == s.end() || max_used < 0) return -1;
    return max_used + 1 + static_cast<int>(it - s.begin());
}

// ---- the follow-up's kara window (Wael's test of 04c2fed and his rule, 15/12) ----
// 04c2fed: raw Drive Rush, 236+HK gave 6HK (670) as wanted, and the next frame 670 was cancelled into the donkey kick (1029). Every
// normal and command normal a raw Drive Rush can start opens on its frame 0 a TriggerKey whose group holds the fighter's specials and
// that fires on a whiff (the kara window: Ryu 670 frames 0-1, group 15, ConditionFlag 0xd407; 0-1 / 0xc007 for most; EndFrame 1 in all
// 514 such keys of the 15/12 files, every fighter), and the matcher found 236+HK again in the game's input buffer. Wael: no kara out
// of the raw Drive Rush's follow-up either, buffered or fresh. The group is shared by that normal wherever it starts (neutral, a Drive
// Rush cancel, a chain): no data change can tell them apart, so nBattle.cPlayer.checkCommandCondition (the last test of the trigger
// the game is about to fire, q29) says no for a special when the game's own state says: the action running was started straight out
// of the raw Drive Rush (AP_Action.PreActionID one of its actions, ActionID not) and its frame is inside that window. Its on-hit /
// on-block cancels (later keys, never firing on a whiff), the windows that start later in the move (designed follow-ups, the end of
// the action), everything once that action has ended, after a Drive Rush cancel or in neutral: the game's own.
//
// A TriggerKey's ConditionFlag (q10 4.1): 0 reads as 0x1d43b; bit 6 (0x40) DEFER (buffered, fires only from a later window), bit 17
// (0x20000) INHIBIT (never fires from this window), else the window fires when the hit state passes: bit 2 (4) = no hit, a whiff.
constexpr uint32_t kCondDefault = 0x1d43b, kCondDefer = 0x40, kCondInhibit = 0x20000, kCondNoHit = 0x4;
inline bool fires_on_whiff(uint32_t cond) {
    const uint32_t c = cond ? cond : kCondDefault;
    return (c & kCondDefer) == 0 && (c & kCondInhibit) == 0 && (c & kCondNoHit) != 0;
}
// One TriggerKey of an action: StartFrame, EndFrame (the game's key runs while start <= frame < end), its group's triggers, its flag
struct KeyWin { int start, end; Flags group; uint32_t cond; };
// A follow-up's kara window: its keys starting on frame 0 that fire on a whiff and open a special; `end` their latest EndFrame, -1
// when none. The trigger test reads the keys of the frame reached the frame before (q10), so a special can fire while the action's
// frame reads up to `end`: frames 0 .. end are refused. A window longer than kKaraMaxEnd is not a kara (never refused, told).
constexpr int kKaraMaxEnd = 4;
struct Window {
    int action = -1, end = -1;
    bool too_long = false;
};
inline Window kara_window(int action, const std::vector<KeyWin>& keys, const Flags& specials) {
    Window w;
    w.action = action;
    for (const KeyWin& k : keys)
        if (k.start == 0 && k.end > 0 && fires_on_whiff(k.cond) && k.group.with(specials).count()) w.end = std::max(w.end, k.end);
    if (w.end > kKaraMaxEnd) { w.too_long = true; w.end = -1; }
    return w;
}
inline const Window* window_of(const std::vector<Window>& ws, int action) {   // `ws` sorted by action
    const auto it = std::lower_bound(ws.begin(), ws.end(), action, [](const Window& w, int a) { return w.action < a; });
    return it != ws.end() && it->action == action && it->end >= 0 ? &*it : nullptr;
}
inline bool in_kara(const Window* w, int frame) { return w && frame >= 0 && frame <= w->end; }
// The input check's decision, from the game's state of that call: a special, the action running and the one before it, its frame
inline bool refuse(const std::vector<int>& rush, const std::vector<Window>& ws, bool special, int action, int pre, int frame) {
    auto in = [&](int a) { return std::find(rush.begin(), rush.end(), a) != rush.end(); };
    if (!special || action < 0 || in(action) || !in(pre)) return false;
    return in_kara(window_of(ws, action), frame);
}

// A raw Drive Rush seen leaving its action, for the check line: the action it went to and whether a special started it (a fail)
struct Exit { int to; bool special; };
// Then the action it went to (the follow-up) watched while it runs (the log only, read in LateUpdate): a special out of it while its
// frame was still in its kara window is a failure; out of it later, a cancel the game allows (on hit / block)
constexpr int kFollowFrames = 10;             // "within 10 frames" of the check line
constexpr int kFollowWatch = 60;
struct Follow {
    int action = -1, frame = -1, seen = 0;    // the follow-up, its frame as last read, the frames it was seen
    bool on() const { return action >= 0; }
};
struct Tally {
    int rushes = 0, into_special = 0;         // raw Drive Rushes seen ending; straight into a special (a failure)
    int follow_special = 0, follow_early = 0; // specials out of a follow-up; of them within kFollowFrames frames
    int follow_kara = 0;                      // of them out of its kara window (a failure)
    std::vector<std::pair<int, int>> into;    // action -> times
    void add(Exit e) {
        ++rushes;
        if (e.special) ++into_special;
        for (auto& p : into) if (p.first == e.to) { ++p.second; return; }
        into.emplace_back(e.to, 1);
    }
    void add_follow(bool kara, int seen) {
        ++follow_special;
        if (seen <= kFollowFrames) ++follow_early;
        if (kara) ++follow_kara;
    }
    int failures() const { return into_special + follow_kara; }
};

}  // namespace slots::rawdr
