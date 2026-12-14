// SF6 Slots -- the outfits the Slots Loader could not build again: the mods overdrive_needs_reinstall.json marks "gone" (an archive the
// Manager emptied once its files were in the pak, whose bytes are now found nowhere: costumes/loader/loader_core.cpp
// write_reinstall_list). Their names and the text of the box said at the main menu (lost_mods.cpp). Pure (no game access;
// plugin/tests/lost_mods_test.cpp).
#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "json.hpp"
#include "words.hpp"

namespace slots::lostmods {

// An entry is gone when it says "gone": true. A file of an older loader (v1.69.0 to v1.73.3) has no "gone": it listed only the mods
// it left out, each gone unless its reason is a read that failed (its bytes are still in the pak). The loader writes such a file
// again at its next start (reinstall_list_up_to_date); read this way in between.
inline bool entry_gone(const Json& m) {
    if (const Json* g = m.get("gone")) return g->kind == Json::Bool && g->b;
    const Json* why = m.get("why");
    return !why || why->as_str() != "its files could not be read";
}

// The names of the gone mods, in the file's order, each once ("name", else the file name "mod"). Empty: nothing to say.
inline std::vector<std::string> gone_names(const std::string& text) {
    std::vector<std::string> out;
    Json j;
    if (text.empty() || !json_parse(text, j)) return out;
    const Json* mods = j.get("mods");
    if (!mods || mods->kind != Json::Array) return out;
    for (auto& m : mods->arr) {
        if (m.kind != Json::Object || !entry_gone(m)) continue;
        std::string n;
        if (const Json* v = m.get("name")) n = v->as_str();
        if (n.empty())
            if (const Json* v = m.get("mod")) n = v->as_str();
        if (!n.empty() && std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    }
    return out;
}

constexpr size_t kMaxNames = 8;   // more: the first ones, then "(+N)" (digits and signs: every language, every font of the game)

// The box's text in the current language (words::g_lang)
inline std::string box_text(const std::vector<std::string>& names) {
    using namespace words;
    std::string list;
    for (size_t i = 0; i < names.size() && i < kMaxNames; ++i) list += (i ? std::string(tr(W::LostSep)) : std::string()) + names[i];
    if (names.size() > kMaxNames) list += " (+" + std::to_string(names.size() - kMaxNames) + ")";
    return names.size() == 1 ? format(tr(W::LostOne), { list }) : format(tr(W::LostMany), { std::to_string(names.size()), list });
}

// lost_mods.cpp, game thread, every frame (main.cpp): once per game start, at the main menu, the game's own OK box naming them
void frame();

}  // namespace slots::lostmods
