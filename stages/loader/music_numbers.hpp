#pragma once
// Added music: the numbers (series and tracks) kept from one start to the next, through the registry. Header-only, no Windows,
// so stagetest can run it on made-up libraries.
//
// A track's number is 7 SSS NNN (series SSS, 900 = the default series of the top-level files, 901-999 folders). Every game track
// follows that layout (505 of 505 in the catalogue), so an added track's number always encodes its series.
//
// Which registry entry a track takes, in this order (each entry goes to one track at most; the tracks are in file name order):
//   1. the same path (folder/file name): its entry, whatever the audio (a file replaced under the same name keeps the number)
//   2. a new path, the same audio (music_title::audio_digest: tags left out, so a title edit does not change it): the entry of
//      a file gone this start (one whose path is no longer there), the same folder first, then the lowest number
//   3. a new path, an entry gone this start written before the audio was recorded (1.52.2): the same file name, its ordering
//      prefix cut ("07 - Song.mp3" = "Song.mp3"), the same folder first, then the lowest number
//   else a new number.
// A folder's series: the series most of its tracks' entries come from when that series' folder is gone and they outnumber
// those of its own series (a renamed folder keeps its series number; the larger part first); else its own entry; else new. A track whose entry is of another series (a file moved to another
// folder) gets a new number in its series, and its old number becomes an alias: it plays the same track (a saved Character BGM
// on it still plays that music). An entry whose file is gone keeps its number, playing the game's main theme.
// Healing a 1.52.2 registry (no audio recorded, a renamed folder got new numbers): an entry at a present path whose exact file
// name is also the name of an older entry (lower number) of a folder gone this start, both without audio: the older entry takes
// the path back and the newer number becomes its alias.
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "music_title.hpp"

namespace music_numbers {

constexpr uint32_t kDefaultSeries = 900, kFirstFolderSeries = 901, kLastSeries = 999;

struct RegSeries { std::string key, name; uint32_t id = 0; };
struct RegTrack {
    std::string key, title, audio;   // audio: the digest ("" = not recorded: 1.52.2, or a music mod)
    uint32_t id = 0, series = 0;
    uint32_t alias = 0;              // not 0: this number plays that track (a duplicate or a moved track's old number)
    bool present = false;            // this start: its path is there and it is built
};
struct Registry { std::vector<RegSeries> series; std::vector<RegTrack> tracks; };

struct Folder { std::string key, name; uint32_t id = 0; };   // key "" = the default series (top-level files and mods)
struct Track {
    std::string key, folder, audio, title;   // key: lower-case path ("folder/file.ext", "file.ext", "mod:name"); folder: its key
    bool mod = false;
    uint32_t id = 0, series = 0;
};

inline std::string folder_of(const std::string& key) {
    if (key.rfind("mod:", 0) == 0) return "";
    const size_t s = key.find('/');
    return s == std::string::npos ? "" : key.substr(0, s);
}
inline std::string file_of(const std::string& key) {
    const size_t s = key.rfind('/');
    return s == std::string::npos ? key : key.substr(s + 1);
}
inline std::string loose_file(const std::string& key) {   // the file name with its ordering prefix cut
    const std::string f = file_of(key);
    const size_t dot = f.rfind('.');
    if (key.rfind("mod:", 0) == 0 || dot == std::string::npos) return f;
    return music_title::cut_order_prefix(f.substr(0, dot)) + f.substr(dot);
}
inline uint32_t series_of_id(uint32_t id) { return id / 1000 % 10000; }

// Numbers for folders and tracks (track.id 0 = none left). game_numbers: the game's own catalogue numbers; series_taken: the
// game's series. log: one line per decision that is not "the same as last time".
inline void assign(Registry& reg, std::vector<Folder>& folders, std::vector<Track>& tracks, const std::set<uint32_t>& series_taken,
                   const std::set<uint32_t>& game_numbers, std::vector<std::string>& log) {
    std::set<std::string> paths, folder_keys;
    for (auto& t : tracks) paths.insert(t.key);
    for (auto& f : folders) folder_keys.insert(f.key);
    for (auto& r : reg.tracks) r.present = false;
    auto gone = [&](const RegTrack& r) { return !r.alias && !paths.count(r.key); };
    auto key_of_series = [&](uint32_t id) -> const RegSeries* { for (auto& s : reg.series) if (s.id == id) return &s; return nullptr; };
    auto folder_gone = [&](const std::string& fk) { return !fk.empty() && !folder_keys.count(fk); };

    // 0. heal a 1.52.2 registry: a renamed folder's tracks got new numbers, the old ones were left as gone
    for (auto& b : reg.tracks) {
        if (b.alias || !b.audio.empty() || !paths.count(b.key)) continue;
        RegTrack* best = nullptr;
        for (auto& a : reg.tracks)
            if (&a != &b && !a.alias && a.audio.empty() && a.id < b.id && !paths.count(a.key) && folder_gone(folder_of(a.key)) &&
                folder_of(a.key) != folder_of(b.key) && file_of(a.key) == file_of(b.key) && (!best || a.id < best->id))
                best = &a;
        if (!best) continue;
        log.push_back(std::to_string(best->id) + " takes back \"" + b.key + "\" (its folder was renamed, from \"" + best->key + "\"); " +
                      std::to_string(b.id) + " becomes its alias");
        best->key = b.key;
        b.alias = best->id;
    }

    // 1-3. an entry per track
    std::map<size_t, size_t> claim;      // track index -> entry index (reg.tracks grows below: indices, not pointers)
    std::set<size_t> claimed;
    std::vector<std::string> how(tracks.size());
    for (size_t i = 0; i < tracks.size(); ++i)
        for (size_t k = 0; k < reg.tracks.size(); ++k) {
            const RegTrack& r = reg.tracks[k];
            if (!r.alias && r.key == tracks[i].key && !claimed.count(k)) {
                claim[i] = k; claimed.insert(k);
                if (!r.audio.empty() && !tracks[i].audio.empty() && r.audio != tracks[i].audio)
                    log.push_back(std::to_string(r.id) + " \"" + r.key + "\": another audio under the same name, number kept");
                break;
            }
        }
    auto pick = [&](size_t i, bool by_audio) {
        const Track& t = tracks[i];
        const RegTrack* best = nullptr;
        size_t bk = 0;
        for (size_t k = 0; k < reg.tracks.size(); ++k) {
            const RegTrack& r = reg.tracks[k];
            if (claimed.count(k) || !gone(r)) continue;
            if (by_audio ? (t.audio.empty() || r.audio != t.audio) : (!r.audio.empty() || t.mod || loose_file(r.key) != loose_file(t.key))) continue;
            const bool same = folder_of(r.key) == t.folder, best_same = best && folder_of(best->key) == t.folder;
            if (!best || (same && !best_same) || (same == best_same && r.id < best->id)) { best = &r; bk = k; }
        }
        if (!best) return;
        how[i] = "renamed from \"" + best->key + "\"" + (by_audio ? " (the same audio)" : " (the same name but its ordering number)");
        claim[i] = bk; claimed.insert(bk);
    };
    for (size_t i = 0; i < tracks.size(); ++i) if (!claim.count(i)) pick(i, true);
    for (size_t i = 0; i < tracks.size(); ++i) if (!claim.count(i)) pick(i, false);

    // series: inherited from a gone folder (the folder with the most of its tracks first), else its own, else new
    struct Cand { int n; size_t folder; uint32_t sid; };
    std::vector<Cand> cands;
    for (size_t fi = 0; fi < folders.size(); ++fi) {
        const Folder& f = folders[fi];
        if (f.key.empty()) continue;
        std::map<uint32_t, int> from;
        for (auto& [i, k] : claim) if (tracks[i].folder == f.key && reg.tracks[k].series != kDefaultSeries) ++from[reg.tracks[k].series];
        int own = 0;   // its tracks whose entries are of its own series (its key's)
        for (auto& [sid, n] : from) { const RegSeries* s = key_of_series(sid); if (s && s->key == f.key) own = n; }
        for (auto& [sid, n] : from) {
            const RegSeries* s = key_of_series(sid);
            if (s && s->key != f.key && folder_gone(s->key) && n > own) cands.push_back({ n, fi, sid });
        }
    }
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.n != b.n ? a.n > b.n : a.folder != b.folder ? a.folder < b.folder : a.sid < b.sid; });
    std::set<uint32_t> inherited;
    for (auto& c : cands) {
        Folder& f = folders[c.folder];
        if (f.id || inherited.count(c.sid)) continue;
        for (auto& s : reg.series)
            if (s.id == c.sid) {
                log.push_back("folder \"" + f.name + "\" keeps the series number " + std::to_string(c.sid) + " of \"" + s.name + "\" (renamed)");
                s.key = f.key; s.name = f.name;
            }
        reg.series.erase(std::remove_if(reg.series.begin(), reg.series.end(), [&](const RegSeries& s) { return s.key == f.key && s.id != c.sid; }),
                         reg.series.end());
        inherited.insert(c.sid);
        f.id = c.sid;
    }
    for (auto& f : folders) {
        if (f.key.empty()) {
            f.id = kDefaultSeries;
            bool have = false;
            for (auto& s : reg.series) if (s.key.empty()) { s.name = f.name; s.id = kDefaultSeries; have = true; }
            if (!have) reg.series.push_back({ "", f.name, kDefaultSeries });
            continue;
        }
        if (f.id) continue;
        for (auto& s : reg.series) if (s.key == f.key) { s.name = f.name; f.id = s.id; }
        if (f.id) continue;
        std::set<uint32_t> busy = series_taken;
        for (auto& s : reg.series) busy.insert(s.id);
        for (uint32_t id = kFirstFolderSeries; id <= kLastSeries && !f.id; ++id)
            if (!busy.count(id)) { reg.series.push_back({ f.key, f.name, id }); f.id = id; }
        if (!f.id) log.push_back("folder \"" + f.name + "\": no series number left (100 at most): its tracks are left out");
    }

    // numbers: the entry's when it is of the track's series; else a new one (and the old number its alias)
    std::map<std::string, uint32_t> series_by_folder;
    for (auto& f : folders) series_by_folder[f.key] = f.id;
    std::set<uint32_t> busy(game_numbers);
    for (auto& r : reg.tracks) busy.insert(r.id);
    auto fresh = [&](uint32_t series) {
        for (uint32_t n = 1; n <= 999; ++n) {
            const uint32_t id = 70000000 + series * 1000 + n;
            if (!busy.count(id)) { busy.insert(id); return id; }
        }
        return 0u;
    };
    for (size_t i = 0; i < tracks.size(); ++i) {
        Track& t = tracks[i];
        t.series = series_by_folder.count(t.folder) ? series_by_folder[t.folder] : 0;
        t.id = 0;
        if (!t.series) continue;
        auto c = claim.find(i);
        if (c != claim.end() && series_of_id(reg.tracks[c->second].id) == t.series) {
            RegTrack& r = reg.tracks[c->second];
            if (!how[i].empty()) log.push_back(std::to_string(r.id) + " \"" + t.key + "\": number kept: " + how[i]);
            r.key = t.key; r.series = t.series; r.title = t.title; r.present = true;
            if (!t.audio.empty()) r.audio = t.audio;
            t.id = r.id;
            continue;
        }
        t.id = fresh(t.series);
        if (!t.id) { log.push_back("\"" + t.key + "\": no number left in its series (999 at most): left out"); continue; }
        RegTrack n;
        n.key = t.key; n.title = t.title; n.audio = t.audio; n.id = t.id; n.series = t.series; n.present = true;
        if (c != claim.end()) {   // moved to another series: the old number plays it
            RegTrack& old = reg.tracks[c->second];
            log.push_back(std::to_string(t.id) + " \"" + t.key + "\": a new number, its folder's series " + std::to_string(t.series) + " (moved from \"" +
                          old.key + "\", series " + std::to_string(old.series) + "); " + std::to_string(old.id) + " becomes its alias");
            old.alias = t.id;
        }
        reg.tracks.push_back(n);   // after the use of old: push_back may move the entries
    }
}

// The track a number plays: itself when present, its alias target's (followed), 0 when gone (the fallback)
inline uint32_t plays(const Registry& reg, uint32_t id) {
    for (int depth = 0; depth < 16 && id; ++depth) {
        const RegTrack* r = nullptr;
        for (auto& x : reg.tracks) if (x.id == id) r = &x;
        if (!r) return 0;
        if (r->present && !r->alias) return id;
        id = r->alias;
    }
    return 0;
}

}  // namespace music_numbers
