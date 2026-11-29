// SF6 Slots -- the music lists' rows (music_titles.cpp): which row has the focus. Pure (plugin/tests/music_rows_test.cpp).
#pragma once
#include <string>
#include <vector>

namespace slots::musicrows {

struct Row { std::string msg; int list_index = -1; };   // a row in service: its title, its via.gui.SelectItem.ListIndex (-1 unread)

// The focused row among `rows` (-1: none known). `sel`: the list's SelectedIndex (-1 unread); `detail`: the screen's own title of the
// focused track (the right panel, "" when the screen has none). The list's index decides; the right panel checks it: when they
// disagree the row showing the panel's title wins (the first one) and *mismatch is set, for the log.
inline int focus(const std::vector<Row>& rows, int sel, const std::string& detail, bool* mismatch = nullptr) {
    if (mismatch) *mismatch = false;
    int by_index = -1;
    if (sel >= 0)
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].list_index == sel) { by_index = static_cast<int>(i); break; }
    if (detail.empty()) return by_index;
    if (by_index >= 0 && rows[static_cast<size_t>(by_index)].msg == detail) return by_index;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].msg == detail) {
            if (mismatch) *mismatch = by_index >= 0;
            return static_cast<int>(i);
        }
    return by_index;
}

// What a log line says of a text's scroller state (name_scroll.hpp state_of)
inline const char* state_name(int s) {
    switch (s) {
    case 1: return "measuring";
    case 2: return "full size (its fit off), inside its place";
    case 3: return "full size, clipped at its place's edge (not focused)";
    case 4: return "full size, sliding (focused)";
    default: return "as the game has it";
    }
}

}  // namespace slots::musicrows
