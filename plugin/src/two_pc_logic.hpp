// SF6 Slots -- the first 2-PC Test Room match's diagnostics (two_pc.cpp, settings.json "two_pc_diag"): the sync log's lines and
// hash. Pure, no game access (plugin/tests/two_pc_test.cpp).
//
// Each PC writes the same lines from its own copy of the battle: the round, the battle frame (sGame.stage_timer, the game's own
// counter, the same on both PCs), each fighter's position, HP, Drive gauge, action and action frame. Two PCs in sync write the
// same values at the same (round, frame); C:\t\throwkd\two_pc_diff.py says the first one where they differ. The hash covers the
// same values in a fixed order, so a line can be checked by its hash alone.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace slots::twopc {

constexpr uint32_t kEvery = 60;               // a sample every 60 battle frames

struct Pl {
    int32_t x = 0, y = 0;                     // cPlayer.pos.x / .y (via.sfix, raw: 16 fraction bits)
    int32_t hp = 0, drive = 0;                // vital_new, focus_new
    int32_t act = -1, af = 0;                 // mpActParam.Body.ActionID, ActionFrame (via.sfix, raw)
};
struct Sample {
    int32_t round = -1;                       // app.BattleRound.RoundNo
    uint32_t frame = 0;                       // nBattle.sGame.stage_timer
    int32_t fight = -1;                       // nBattle.sGame.fight_st
    Pl p[2];
};

// FNV-1a over the values as little-endian 32-bit words, in a fixed order (both PCs: the same bytes for the same values)
inline uint32_t fnv_word(uint32_t h, uint32_t v) {
    for (int i = 0; i < 4; ++i) { h ^= (v >> (8 * i)) & 0xFFu; h *= 16777619u; }
    return h;
}
inline uint32_t hash_of(const Sample& s) {
    uint32_t h = 2166136261u;
    h = fnv_word(h, static_cast<uint32_t>(s.round));
    h = fnv_word(h, s.frame);
    h = fnv_word(h, static_cast<uint32_t>(s.fight));
    for (const Pl& p : s.p)
        for (int32_t v : { p.x, p.y, p.hp, p.drive, p.act, p.af }) h = fnv_word(h, static_cast<uint32_t>(v));
    return h;
}

// "<tag> r=0 f=600 st=4 p1x=.. p1y=.. p1hp=.. p1dr=.. p1act=.. p1af=.. p2x=.. .. hash=1a2b3c4d" (the time is added by the writer)
inline std::string line_of(const char* tag, const Sample& s) {
    char buf[512];
    int n = std::snprintf(buf, sizeof buf, "%s r=%d f=%u st=%d", tag, static_cast<int>(s.round), static_cast<unsigned>(s.frame), static_cast<int>(s.fight));
    for (int i = 0; i < 2 && n > 0 && n < static_cast<int>(sizeof buf); ++i) {
        const Pl& p = s.p[i];
        n += std::snprintf(buf + n, sizeof buf - static_cast<size_t>(n), " p%dx=%d p%dy=%d p%dhp=%d p%ddr=%d p%dact=%d p%daf=%d", i + 1,
                           static_cast<int>(p.x), i + 1, static_cast<int>(p.y), i + 1, static_cast<int>(p.hp), i + 1, static_cast<int>(p.drive),
                           i + 1, static_cast<int>(p.act), i + 1, static_cast<int>(p.af));
    }
    if (n > 0 && n < static_cast<int>(sizeof buf))
        std::snprintf(buf + n, sizeof buf - static_cast<size_t>(n), " hash=%08x", static_cast<unsigned>(hash_of(s)));
    return buf;
}

// A sample is due when the frame reached a new multiple of kEvery since the last one (`last` = the last sample's bucket, -1 none):
// both PCs sample the same frames as long as their game step reaches each multiple (the diff matches lines by round and frame)
inline int64_t bucket_of(uint32_t frame) { return static_cast<int64_t>(frame / kEvery); }
inline bool due(int64_t last, uint32_t frame) { return frame % kEvery == 0 ? bucket_of(frame) != last : false; }

}  // namespace slots::twopc
