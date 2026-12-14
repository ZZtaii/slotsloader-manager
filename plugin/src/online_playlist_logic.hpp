// SF6 Slots -- Battle Settings > Others > Online Music: the "Playlist" values added after the game's (online_playlist.cpp). Pure, no game access
// (plugin/tests/online_playlist_test.cpp).
//
// The game's row is a spin of kGameValues values (the save's MatchingSelectBgm). Ours come after them, one per non-empty custom playlist:
// "Playlist <n>" (n = the Music Player's page, 1..5: the game gives its playlists no names), or a single "Playlist" when only one is
// non-empty. The choice is in our own file, by the page number:
//   reframework/data/SF6_CostumeSlots_data/online_playlist.json   { "page": 2 }   (absent / 0 = a game value)
// While ours is selected the game's row keeps the game value kOurSaved (Self), so the save is valid without us.
// Only game track numbers ever leave the PC.
#pragma once

#include "json.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace slots::onlineplaylist {

constexpr int kGameValues = 4;                 // read 08/12: the Online Music spin's message list (Character, ...); checked at run time

constexpr int kOurSaved = 1;                   // app.SelectBgm.Self: what the save holds while one of ours is shown (1..4 = the game's)
struct Playlist { int page = 0; std::vector<uint32_t> tracks; };

// The playlists that count: the non-empty ones, in the game's order
inline std::vector<Playlist> usable(const std::vector<Playlist>& all) {
    std::vector<Playlist> r;
    for (const auto& p : all) if (!p.tracks.empty()) r.push_back(p);
    return r;
}
inline int total_values(size_t usable_count, int game_values = kGameValues) { return game_values + static_cast<int>(usable_count); }
inline bool is_ours(int index, int game_values = kGameValues) { return index >= game_values; }
// The text of value `index` >= game_values: `single` ("Playlist") when only one playlist counts, else `numbered(page)` ("Playlist 2")
template <class F>
inline std::string label(int index, const std::vector<Playlist>& use, const std::string& single, F numbered, int game_values = kGameValues) {
    const int k = index - game_values;
    if (k < 0 || k >= static_cast<int>(use.size())) return std::string();
    if (use.size() == 1) return single;
    return numbered(use[static_cast<size_t>(k)].page);
}
// A step of the spin (it loops, as the game's does)
inline int step(int index, int dir, int total) {
    if (total <= 0) return 0;
    int v = (index + dir) % total;
    return v < 0 ? v + total : v;
}
// The value to show: the game's when the file names no playlist (or one that is gone / empty now)
// `game_value`: the row's game index (0..3) from the save; ours only when the save holds kOurSaved and the file names a usable page
inline int index_for(int chosen_page, int saved_bgm, const std::vector<Playlist>& use, int game_values = kGameValues) {
    if (chosen_page > 0 && saved_bgm == kOurSaved)
        for (size_t i = 0; i < use.size(); ++i) if (use[i].page == chosen_page) return game_values + static_cast<int>(i);
    return saved_bgm - 1;
}
// The page named by a shown value (0 = a game value)
inline int page_for(int index, const std::vector<Playlist>& use, int game_values = kGameValues) {
    const int k = index - game_values;
    return k >= 0 && k < static_cast<int>(use.size()) ? use[static_cast<size_t>(k)].page : 0;
}
// What the save keeps for a shown value: its own index + 1 (SelectBgm 1..4), or kOurSaved while ours is shown
inline int saved_for(int index, int game_values = kGameValues) { return is_ours(index, game_values) ? kOurSaved : index + 1; }
// The tracks to play for the shown value (empty = the game's own choice)
inline std::vector<uint32_t> tracks_for(int index, const std::vector<Playlist>& use, int game_values = kGameValues) {
    const int k = index - game_values;
    if (k < 0 || k >= static_cast<int>(use.size())) return {};
    return use[static_cast<size_t>(k)].tracks;
}

// ---- the file ----------------------------------------------------------------------------------------------------------------
inline int parse_page(std::string text, bool& ok) {
    ok = true;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    if (text.empty()) return 0;
    Json j;
    if (!json_parse(text, j) || j.kind != Json::Object) { ok = false; return 0; }
    const Json* p = j.get("page");
    return p && p->kind == Json::Number && p->num >= 0 && p->num <= 99 ? static_cast<int>(p->num) : 0;
}
inline std::string write_page(int page) {
    return "{\n    \"_readme\": \"Online Music (Battle Settings > Others): the Music Player playlist (page 1 to 5) played in online matches; 0 = the game's own choice. Set from the row's Playlist values.\",\n    \"page\": " +
           std::to_string(page) + "\n}\n";
}

}  // namespace slots::onlineplaylist
