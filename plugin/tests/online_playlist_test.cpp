// Unit test of plugin/src/online_playlist_logic.hpp. build_online_playlist_test.bat
#include <cstdio>
#include "../src/online_playlist_logic.hpp"
using namespace slots::onlineplaylist;
static int g_fails = 0;
static void check(bool ok, const char* what) { std::printf("  %-90s %s\n", what, ok ? "ok" : "FAIL"); if (!ok) ++g_fails; }
int main() {
    std::vector<Playlist> all = { { 1, { 70001001, 70001002 } }, { 2, {} }, { 3, { 70002001 } } };
    auto use = usable(all);
    auto num = [](int p) { return "Playlist " + std::to_string(p); };
    check(use.size() == 2 && use[0].page == 1 && use[1].page == 3, "only non-empty playlists count, in order");
    check(total_values(use.size()) == 6 && is_ours(4) && !is_ours(3), "ours come after the game's values");
    check(label(4, use, "Playlist", num) == "Playlist 1" && label(5, use, "Playlist", num) == "Playlist 3" && label(2, use, "Playlist", num).empty() && label(6, use, "Playlist", num).empty(), "labels with the page number");
    std::vector<Playlist> one = { all[0] };
    check(label(4, usable(one), "Playlist", num) == "Playlist", "a single playlist: just \"Playlist\"");
    check(step(5, 1, 6) == 0 && step(0, -1, 6) == 5 && step(2, 1, 6) == 3 && step(0, 1, 0) == 0, "the spin loops both ways");
    check(index_for(3, 1, use) == 5 && index_for(2, 1, use) == 0 && index_for(0, 1, use) == 0 && index_for(3, 3, use) == 2 && index_for(1, 4, use) == 3,
          "shown value: ours only when the save holds Self and the file names a usable page");
    check(saved_for(5) == 1 && saved_for(0) == 1 && saved_for(2) == 3 && saved_for(3) == 4, "the save keeps 1..4 always");
    check(page_for(4, use) == 1 && page_for(5, use) == 3 && page_for(1, use) == 0 && tracks_for(4, use).size() == 2 && tracks_for(5, use)[0] == 70002001 && tracks_for(1, use).empty(), "page and tracks of a shown value; none for the game's");
    bool ok = false;
    check(parse_page(write_page(3), ok) == 3 && ok, "file written then read");
    check(parse_page("", ok) == 0 && ok && parse_page("{bad", ok) == 0 && !ok && parse_page("\xEF\xBB\xBF{\"page\":2}", ok) == 2 && parse_page("{\"page\":-1}", ok) == 0, "empty ok, broken refused, BOM, out of range = 0");
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
