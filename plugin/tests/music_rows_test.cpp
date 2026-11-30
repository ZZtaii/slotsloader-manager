// Unit test of plugin/src/music_rows_logic.hpp (which music list row has the focus). build_music_rows_test.bat
#include <cstdio>
#include "../src/music_rows_logic.hpp"

using namespace slots::musicrows;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-86s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}

int main() {
    std::printf("Music list rows: the focused one\n");
    const std::vector<Row> rows = { { "Mountain King", 0 }, { "Beethoven", 1 }, { "Mozart", 2 }, { "Grieg", 3 } };
    bool mm = true;
    check(focus(rows, 2, "Mozart", &mm) == 2 && !mm, "the list's index and the screen's title agree");
    check(focus(rows, 2, "", &mm) == 2 && !mm, "no title on the screen (a picker): the list's index");
    check(focus(rows, -1, "Grieg", &mm) == 3 && !mm, "no index read: the row showing the screen's title");
    check(focus(rows, 1, "Grieg", &mm) == 3 && mm, "they disagree: the screen's title wins, said for the log");
    check(focus(rows, 9, "", &mm) == -1, "an index no row in service shows (scrolled away): no focused row");
    check(focus(rows, -1, "Unknown", &mm) == -1, "a title no row shows, no index: none");
    const std::vector<Row> twice = { { "In the Hall", 0 }, { "Other", 1 }, { "In the Hall", 2 } };
    check(focus(twice, 2, "In the Hall", &mm) == 2 && !mm, "the same title twice: the list's index picks which");
    check(focus(twice, -1, "In the Hall", &mm) == 0, "the same title twice, no index: the first");
    check(focus({}, 0, "x", &mm) == -1, "no row in service");
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
