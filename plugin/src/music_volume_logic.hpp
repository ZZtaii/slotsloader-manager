// SF6 Slots -- music volume per track (music_volume.cpp): the file, the steps and the game parameter's value. Pure, no game
// access (plugin/tests/music_volume_test.cpp).
//
// The file (reframework/data/SF6_CostumeSlots_data/music_volumes.json), one line per track, hand-editable:
//   { "_readme": "...", "log": true,
//     "training": 10,
//     "tracks": {
//       "70001901": { "volume": 80, "title": "Not On The Sidelines - Street Fighter 6 Main Theme" },
//       ... } }
// The key is the track's number (BgmUiDataUserDataRecord.ManageId, SoundBGMManager.getKeyAll). volume: 0 to 100, a percent of
// the player's own Music Volume (Options > Audio); 100 = as the game plays it. A bare number is taken too ("70001901": 80). The
// title is only there to be read (the game's language when it was written). Anything unreadable in an entry: that entry left
// out (counted for the log); a file that is not JSON: every track at 100 and the file never written over (the player's edits).
// training: 0 to 10, the row "Training Music Volume" of Options > Audio (Wael 19/12): in offline Training every music plays at
// training / 10 of its level (its track's percent included); 10 = as everywhere else (the default, also when missing), 0 = no
// music in Training. Out of range: clamped; not a number: 10.
#pragma once

#include "json.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace slots::musicvol {

constexpr int kStep = 5;          // one Left / Right
constexpr int kMin = 0;
// No more than the player's own level: the game parameter cannot go past the slider's top (Wwise holds a game parameter in its
// range), so above 100 a track at the default slider (its top) would show a number that changes nothing.
constexpr int kMax = 100;
constexpr int kDefault = 100;
constexpr int kTrainingMax = 10;  // the Training row: 0..10, as the game's volume rows beside it
constexpr int kTrainingDefault = 10;

struct Track {
    std::string title;
    int volume = kDefault;
};
struct File {
    bool log = true;              // "log": every music start and stop in the plugin's log (false: only what goes wrong)
    bool log_set = false;         // the file says it
    int training = kTrainingDefault;   // "training": the Training row's value (0..10)
    std::map<uint32_t, Track> tracks;
};

inline int clamp_volume(double v) {
    if (!(v == v)) return kDefault;                 // NaN
    const long r = std::lround(v);
    return r < kMin ? kMin : r > kMax ? kMax : static_cast<int>(r);
}
inline int clamp_training(double v) {
    if (!(v == v)) return kTrainingDefault;         // NaN
    const long r = std::lround(v);
    return r < 0 ? 0 : r > kTrainingMax ? kTrainingMax : static_cast<int>(r);
}

// One step in `dir`'s direction, landing on the next multiple of kStep (a hand-written 83 goes to 85 or 80)
inline int step(int v, int dir) {
    v = clamp_volume(v);
    if (dir > 0) v = (v / kStep + 1) * kStep;
    else if (dir < 0) v = ((v + kStep - 1) / kStep - 1) * kStep;
    return clamp_volume(v);
}

// A held key: acts on its first frame, then after kRepeatWait frames every kRepeatEvery frames (Left / Right, L2 / R2)
constexpr uint32_t kRepeatWait = 18, kRepeatEvery = 5;
inline bool repeat_fires(uint32_t held) { return held == 1 || (held > kRepeatWait && (held - kRepeatWait) % kRepeatEvery == 0); }

// Two keys of a pair held together act as neither; one held gives its direction (-1 the lower key, +1 the higher), 0 nothing
inline int pair_dir(uint32_t held_low, uint32_t held_high, bool low_down, bool high_down) {
    if (repeat_fires(held_low) && !high_down) return -1;
    if (repeat_fires(held_high) && !low_down) return 1;
    return 0;
}

// A track number written as the file's key: decimal digits only, not 0
inline bool parse_key(const std::string& s, uint32_t& out) {
    if (s.empty() || s.size() > 10) return false;
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<uint64_t>(c - '0');
    }
    if (v == 0 || v > 0xFFFFFFFFull) return false;
    out = static_cast<uint32_t>(v);
    return true;
}

// The file's text -> its tracks. False: not a JSON object (`err` says why); `skipped`: entries left out.
inline bool parse(std::string text, File& out, std::string& err, int& skipped) {
    out = File{};
    skipped = 0;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);   // saved by an editor with a BOM
    Json j;
    if (!json_parse(text, j)) { err = "not JSON"; return false; }
    if (j.kind != Json::Object) { err = "not a JSON object"; return false; }
    if (const Json* l = j.get("log"); l && l->kind == Json::Bool) { out.log = l->b; out.log_set = true; }
    if (const Json* tv = j.get("training"); tv && tv->kind == Json::Number) out.training = clamp_training(tv->num);
    const Json* t = j.get("tracks");
    if (!t) return true;
    if (t->kind != Json::Object) { err = "\"tracks\" is not an object"; return false; }
    for (const auto& [k, v] : t->obj) {
        uint32_t id = 0;
        if (!parse_key(k, id)) { ++skipped; continue; }
        Track tr;
        if (v.kind == Json::Number) tr.volume = clamp_volume(v.num);
        else if (v.kind == Json::Object) {
            const Json* vol = v.get("volume");
            if (!vol || vol->kind != Json::Number) { ++skipped; continue; }
            tr.volume = clamp_volume(vol->num);
            if (const Json* ti = v.get("title"); ti && ti->kind == Json::String) tr.title = ti->s;
        } else { ++skipped; continue; }
        out.tracks[id] = tr;
    }
    return true;
}

constexpr const char* kReadme =
    "Music volume per track (SF6 OVERDRIVE EDITION, Slots Loader). volume: 0 to 100, a percent of your Music Volume "
    "(Options > Audio); 100 = as the game plays it. In the Music Player: Y on a track, Left / Right, Y or Back to leave. "
    "This file can be edited while the game runs: it is read again at the next music start. The title is only a reminder. "
    "training: 0 to 10, the Training Music Volume row of Options > Audio (every music in offline Training at training / 10; "
    "10 = unchanged, 0 = no music). log: true writes every music start to native_log.txt.";

// The file's text: one line per track, by number
inline std::string write(const File& f) {
    std::string s = "{\n    \"_readme\": \"" + json_escape(kReadme) + "\",\n    \"log\": " + (f.log ? "true" : "false") +
                    ",\n    \"training\": " + std::to_string(clamp_training(f.training)) + ",\n    \"tracks\": {";
    bool first = true;
    for (const auto& [id, tr] : f.tracks) {
        char head[64];
        snprintf(head, sizeof head, "\n        \"%u\": { \"volume\": %d, \"title\": \"", id, clamp_volume(tr.volume));
        s += first ? "" : ",";
        s += head + json_escape(tr.title) + "\" }";
        first = false;
    }
    s += first ? "}\n}\n" : "\n    }\n}\n";
    return s;
}

// The track's percent: the file's, else 100
inline int volume_of(const File& f, uint32_t id) {
    auto it = f.tracks.find(id);
    return it == f.tracks.end() ? kDefault : clamp_volume(it->second.volume);
}

// ---- the game parameter --------------------------------------------------------------------------------------------------
// The music's level is the global game parameter GLOBAL_RTPC_TYPE.VOL_BGM; the player's own value is SoundManager's
// VolumeBgmGameParameter = (option - 10) * 10 (PC1's read): -100 (the slider at 0) to 0 (at its top). A value above 0 is the
// other reading (0 silent, 100 the top): taken as soon as one is seen. A percent p plays as the slider at p % of its place:
// silent + (base - silent) * p / 100, never past silent nor the top.
struct Domain {
    float silent = -100.0f;
    float top = 0.0f;
};
inline Domain domain_for(bool positive_seen) { return positive_seen ? Domain{ 0.0f, 100.0f } : Domain{ -100.0f, 0.0f }; }
// The share of the player's level a music plays at: its track's percent, times training / 10 in offline Training (`training`:
// the row's value there, kTrainingDefault everywhere else)
inline float share_of(int percent, int training) {
    return static_cast<float>(clamp_volume(percent)) / 100.0f * static_cast<float>(clamp_training(training)) / kTrainingMax;
}
// The slider at `share` (0..1) of its place: silent + (base - silent) * share, never past silent nor the top
inline float value_at(float base, float share, Domain d) {
    float v = d.silent + (base - d.silent) * share;
    if (v < d.silent) v = d.silent;
    if (v > d.top) v = d.top;
    return v;
}
inline float value_for(float base, int percent, Domain d) { return value_at(base, share_of(percent, kTrainingDefault), d); }

}  // namespace slots::musicvol
