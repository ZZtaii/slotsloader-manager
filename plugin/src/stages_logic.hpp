// SF6 Slots — stage menus: pure logic, no game access (plugin/tests/stages_logic_test.cpp). The game side is stages.cpp.
//
// - state.json: what the loader serves ("selected", read by stages/loader/stage_redirect.cpp, must stay first and flat) and
//   the choice of each menu ("menus": classic stage select, Battle Settings, Training, replays).
// - The stage grids (app.UIPartsStageSelectSimple): where the tiles go in the game's list and which entry each grid index is.
// - The cycle of variations on a vanilla entry, its one-line label, the variation key and its guide bar hint, the chosen mark.
#pragma once

#include "json.hpp"
#include "words.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace slots::stagelogic {

// ---- menus ---------------------------------------------------------------------------------------------------------------
enum Menu : int { kClassic = 0, kBattle = 1, kTraining = 2, kReplay = 3, kMenus = 4 };
inline const char* menu_key(int m) {
    static const char* k[kMenus] = { "classic", "battle", "training", "replay" };
    return m >= 0 && m < kMenus ? k[m] : "?";
}

using Choice = std::map<uint32_t, std::string>;   // vanilla stage id -> variant key (the vanilla look is not stored)

// Random Stage Settings, per menu: the entries left out of the random pool ("" a stage's own entry, else a tile's key), per
// vanilla stage with tiles (each tile's tick is its own: Wael 05/11), and whether the menu's stage is Random (the game's
// random then lands on a vanilla id; the plugin picks one of that stage's ticked entries for this PC).
using Off = std::map<uint32_t, std::set<std::string>>;

struct State {
    Choice active;                  // what the loader serves now ("selected")
    Choice menu[kMenus];            // each menu's own choice
    Off off[kMenus];                // unticked entries in each menu's Random Stage Settings
    bool random[kMenus] = {};       // the menu's stage is Random (999999)
    std::map<std::string, std::string> tile_pick;   // classic Stage Select: a tile's key -> the look of its group it shows
    std::map<std::string, std::string> battle_kept; // Battle Settings: the look the variation key kept on an entry not chosen (battle_keep)
};

// "selected" first and flat (the loader's tolerant scan reads the first object after the word), then "menus".
inline std::string state_json(const State& s) {
    auto obj = [](const Choice& c, const char* indent) {
        std::string o = "{";
        bool first = true;
        for (auto& [id, key] : c) {
            if (key.empty()) continue;
            o += first ? "\n" : ",\n";
            o += std::string(indent) + "    \"" + std::to_string(id) + "\": \"" + json_escape(key) + "\"";
            first = false;
        }
        o += first ? "}" : "\n" + std::string(indent) + "}";
        return o;
    };
    std::string o = "{\n    \"selected\": " + obj(s.active, "    ") + ",\n    \"menus\": {";
    for (int m = 0; m < kMenus; ++m) o += std::string(m ? ",\n" : "\n") + "        \"" + menu_key(m) + "\": " + obj(s.menu[m], "        ");
    o += "\n    },\n    \"random\": {";
    for (int m = 0; m < kMenus; ++m) {
        o += std::string(m ? ",\n" : "\n") + "        \"" + menu_key(m) + "\": {\"on\": " + (s.random[m] ? "true" : "false") + ", \"off\": {";
        bool first = true;
        for (auto& [id, keys] : s.off[m]) {
            if (keys.empty()) continue;
            o += std::string(first ? "" : ", ") + "\"" + std::to_string(id) + "\": [";
            bool k1 = true;
            for (auto& k : keys) { o += std::string(k1 ? "" : ", ") + "\"" + json_escape(k) + "\""; k1 = false; }
            o += "]";
            first = false;
        }
        o += "}}";
    }
    auto flat = [](const std::map<std::string, std::string>& m) {
        std::string f = "{";
        bool first = true;
        for (auto& [k, v] : m) {
            f += std::string(first ? "" : ", ") + "\"" + json_escape(k) + "\": \"" + json_escape(v) + "\"";
            first = false;
        }
        return f + "}";
    };
    o += "\n    },\n    \"tile_pick\": " + flat(s.tile_pick) + ",\n    \"battle_kept\": " + flat(s.battle_kept) + "\n}\n";
    return o;
}

// False when the text is not a JSON object. A file of an older plugin (only "selected", served everywhere): every menu
// starts from it, so nothing changes until a menu's choice does.
inline bool parse_state(const std::string& text, State& out) {
    out = State{};
    Json j;
    if (!json_parse(text, j) || j.kind != Json::Object) return false;
    auto read = [](const Json* o, Choice& c) {
        if (!o || o->kind != Json::Object) return false;
        for (auto& [k, v] : o->obj) {
            if (v.kind != Json::String || v.s.empty() || k.empty() || k.find_first_not_of("0123456789") != std::string::npos) continue;
            c[static_cast<uint32_t>(std::stoul(k))] = v.s;
        }
        return true;
    };
    read(j.get("selected"), out.active);
    const Json* menus = j.get("menus");
    if (menus && menus->kind == Json::Object) {
        for (int m = 0; m < kMenus; ++m) read(menus->get(menu_key(m)), out.menu[m]);
    } else {
        for (int m = 0; m < kMenus; ++m) out.menu[m] = out.active;   // every menu starts from the look it had
    }
    if (const Json* r = j.get("random"); r && r->kind == Json::Object)
        for (int m = 0; m < kMenus; ++m) {
            const Json* mm = r->get(menu_key(m));
            if (!mm || mm->kind != Json::Object) continue;
            if (const Json* on = mm->get("on"); on && on->kind == Json::Bool) out.random[m] = on->b;
            const Json* off = mm->get("off");
            if (!off || off->kind != Json::Object) continue;
            for (auto& [k, v] : off->obj) {
                if (k.empty() || k.find_first_not_of("0123456789") != std::string::npos || v.kind != Json::Array) continue;
                auto& set = out.off[m][static_cast<uint32_t>(std::stoul(k))];
                for (auto& e : v.arr) if (e.kind == Json::String) set.insert(e.s);
            }
        }
    if (const Json* t = j.get("tile_pick"); t && t->kind == Json::Object)
        for (auto& [k, v] : t->obj) if (v.kind == Json::String && !v.s.empty() && !k.empty()) out.tile_pick[k] = v.s;
    if (const Json* t = j.get("battle_kept"); t && t->kind == Json::Object)   // a look may be "" (a stage's own): kept
        for (auto& [k, v] : t->obj) if (v.kind == Json::String && !k.empty()) out.battle_kept[k] = v.s;
    return true;
}

// A key the loader moved (registry.json "moved", stageslots-10: a stage mod's music option became an added track, its former look's
// key goes to its mod's variant): every saved choice of it takes the new key (the served one, each menu's, a tile's picked look,
// a look kept on an entry). True when something changed.
inline bool follow_moved(State& s, const std::map<std::string, std::string>& moved) {
    if (moved.empty()) return false;
    bool changed = false;
    auto fix = [&](std::string& key) {
        auto it = moved.find(key);
        if (it == moved.end()) return;
        key = it->second;
        changed = true;
    };
    for (auto& [id, key] : s.active) fix(key);
    for (int m = 0; m < kMenus; ++m) for (auto& [id, key] : s.menu[m]) fix(key);
    for (auto& [tile, look] : s.tile_pick) fix(look);
    for (auto& [entry, look] : s.battle_kept) fix(look);
    return changed;
}

// ---- the grid: tiles after the game's stages ------------------------------------------------------------------------------
constexpr uint32_t kBattleHubStage = 500000, kRandomStage = 999999;

struct TileRef { uint32_t base = 0; std::string key; };
struct Slot {
    uint32_t base = 0;             // the vanilla stage id the game holds at this index
    std::string key;               // "" = the game's own entry (its variations cycle on it), else the tile's variant key
    bool tile = false;
};

// Where the tiles go: before the Battle Hub / Random entries the game puts last, else at the end.
inline size_t tile_insert_pos(const std::vector<uint32_t>& list) {
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i] == kBattleHubStage || list[i] == kRandomStage) return i;
    return list.size();
}

// The grid's entries once the tiles are in: the game's list with the tiles (those whose stage the list holds, in their
// order) inserted at tile_insert_pos. inserted: the ids to insert there, in order.
inline std::vector<Slot> plan_slots(const std::vector<uint32_t>& list, const std::vector<TileRef>& tiles, size_t& pos,
                                    std::vector<uint32_t>& inserted) {
    pos = tile_insert_pos(list);
    inserted.clear();
    std::vector<Slot> out;
    for (size_t i = 0; i < pos; ++i) out.push_back({ list[i], "", false });
    for (auto& t : tiles) {
        bool held = false;
        for (uint32_t id : list) held = held || (id == t.base && id != kBattleHubStage && id != kRandomStage);
        if (!held || t.key.empty()) continue;
        out.push_back({ t.base, t.key, true });
        inserted.push_back(t.base);
    }
    for (size_t i = pos; i < list.size(); ++i) out.push_back({ list[i], "", false });
    return out;
}

// The grid index of the entry for (stage, chosen key): the tile's when the key is a tile of this grid, else the game's
// own entry of the stage (a variation or the vanilla look); -1 when the grid does not hold the stage.
inline int entry_index(const std::vector<Slot>& slots, uint32_t base, const std::string& key) {
    int own = -1;
    for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i].base != base) continue;
        if (slots[i].tile && !key.empty() && slots[i].key == key) return static_cast<int>(i);
        if (!slots[i].tile && own < 0) own = static_cast<int>(i);
    }
    return own;
}

// ---- the classic Stage Select's list ---------------------------------------------------------------------------------------
// Its tiles come after the game's stages, past the 21 cells on screen: UP / DOWN only changes the look of the focused entry,
// RIGHT at the last cell scrolls the list (stages.cpp, section "Classic list"). Tiles over one stage whose names start with
// the same word are one entry with several looks, the first one's (names as registry.json gives them).
struct NamedTile { uint32_t base = 0; std::string key, name; };
struct TileGroup { uint32_t base = 0; std::vector<std::string> keys; };
inline std::string first_word(const std::string& name) {
    std::string w;
    for (unsigned char c : name) {
        if (!std::isalnum(c) && c < 0x80) { if (w.empty()) continue; break; }
        w += static_cast<char>(std::tolower(c));
    }
    return w;
}
inline std::vector<TileGroup> tile_groups(const std::vector<NamedTile>& tiles) {
    std::vector<TileGroup> out;
    std::vector<std::string> words;
    for (auto& t : tiles) {
        const std::string w = first_word(t.name);
        bool joined = false;
        for (size_t i = 0; i < out.size() && !joined; ++i)
            if (out[i].base == t.base && w.size() >= 4 && words[i] == w) { out[i].keys.push_back(t.key); joined = true; }
        if (!joined) { out.push_back({ t.base, { t.key } }); words.push_back(w); }
    }
    return out;
}
// ---- a tile's looks (11/12) ----------------------------------------------------------------------------------------------
// A stage mod's music options (Moonlit Wilderness, SOTN Bloodlines, SiRN Training Room: AddonFor its stage) are no variations
// of the plain stage (they played that music on the Training Room) nor entries of their own: the loader makes each a LOOK of
// the mod's tile (registry.json "look_of": the tile's key; its kind the tile's), the tile with that track. A look is cycled on
// its tile's entry as a variation is on its stage's own entry: the variation key in the grids, UP / DOWN in the classic list.
// An entry's looks: a tile's, the tile alone first (the mod's own music), then its looks in registry order; a stage's own
// entry's, "" (its own look) then its variations. V: any type with key, look_of and tile (registry order).
template <class V>
inline std::vector<std::string> looks_of_entry(const std::vector<V>& vars, const std::string& entry) {
    std::vector<std::string> out = { entry };
    for (auto& v : vars)
        if (entry.empty() ? !v.tile : (v.tile && v.look_of == entry)) out.push_back(v.key);
    return out;
}
// The entry a chosen key is on: a tile's key for the tile and each of its looks, "" (the stage's own entry) for a variation,
// the own look or a key the stage does not have
template <class V>
inline std::string entry_of_key(const std::vector<V>& vars, const std::string& key) {
    for (auto& v : vars)
        if (!key.empty() && v.key == key) return !v.tile ? std::string() : v.look_of.empty() ? v.key : v.look_of;
    return std::string();
}
// A key's place among an entry's looks (0, the first, for a key that is not one of them)
inline int look_index(const std::vector<std::string>& looks, const std::string& key) {
    for (size_t i = 0; i < looks.size(); ++i) if (looks[i] == key) return static_cast<int>(i);
    return 0;
}
// Random on an entry: each of its looks as likely (Wael 29/11 for a stage's own entry; 11/12 a tile and its tracks). The entry
// keeps its one chance in the draw: looks are no draw entries. r: a random number. "" without looks.
inline std::string random_entry_look(const std::vector<std::string>& looks, uint32_t r) {
    return looks.empty() ? std::string() : looks[r % looks.size()];
}
// The classic list's tile groups with each tile's looks right after it. looks_of(base, tile key): looks_of_entry's answer.
template <class LooksOf>
inline std::vector<TileGroup> groups_with_looks(std::vector<TileGroup> groups, LooksOf looks_of) {
    for (auto& g : groups) {
        std::vector<std::string> keys;
        for (auto& t : g.keys) for (auto& k : looks_of(g.base, t)) keys.push_back(k);
        g.keys = std::move(keys);
    }
    return groups;
}

// The arrows beside the list: entries past its left end, past its right end. first: the entry in the first cell; view: the
// cells on screen. A list that wrapped round (first + view > count) has entries on both sides.
struct MoreArrows { bool left = false, right = false; };
inline MoreArrows more_arrows(int first, int view, int count) {
    if (view <= 0 || count <= view) return {};
    return { first > 0, first + view != count };
}
// The list opened on entry `sel`: the cursor's place among the `view` cells (UIPartsScrollList.InitList's third argument, read
// 07/11: the cursor's place, not the scroll; the scroll follows from it). Past the cells on screen: the last cell, the list
// scrolled so that the entry is on it.
inline int view_cursor(int sel, int view) { return view > 0 && sel >= view ? view - 1 : sel; }
// Random on the classic screen: every entry as likely (a game's stage, a tile), then every look of that entry (its own, its
// variations; a tile group's). looks: how many looks each entry has. {-1, -1} for an empty list.
inline std::pair<int, int> random_pick(const std::vector<int>& looks, uint32_t r_entry, uint32_t r_look) {
    if (looks.empty()) return { -1, -1 };
    const int e = static_cast<int>(r_entry % looks.size());
    const int n = looks[static_cast<size_t>(e)];
    return { e, n > 0 ? static_cast<int>(r_look % static_cast<uint32_t>(n)) : 0 };
}
// What the loader serves while an entry has the focus: the classic screen's choices, with the look of this entry for its stage
// ("" its own look). A tile key left among the choices by an older version is no stage's look any more: is_tile tells.
template <class IsTile>
inline Choice classic_served(const Choice& own, uint32_t base, const std::string& key, IsTile is_tile) {
    Choice c;
    for (auto& [id, k] : own) if (!k.empty() && !is_tile(id, k)) c[id] = k;
    if (key.empty()) c.erase(base); else c[base] = key;
    return c;
}

// ---- variations ----------------------------------------------------------------------------------------------------------
// 0 = the vanilla look, i = variations[i - 1]; step -1 / +1, wrapping over count + 1 options.
inline int cycle(int current, int count, int step) {
    const int n = count + 1;
    if (n <= 1) return 0;
    return ((current + step) % n + n) % n;
}

inline std::string norm_name(std::string s) {
    for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const char* blank = " \x09";
    const size_t a = s.find_first_not_of(blank), b = s.find_last_not_of(blank);
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
// The one name line of the banner for a variation (Wael 05/11: never two names side by side): the variation's own name
// ("Dhalsimer Temple Banner", "Training Room Red"); a variation named like its stage (a lighting pack: "Dhalsimer
// Temple") shows its bundle ("Stage Lighting Overhaul"), as the classic Stage Select and the VS screen do; no variation:
// the stage's name.
inline std::string variation_label(const std::string& stage, const std::string& variation, const std::string& bundle) {
    if (variation.empty()) return stage;
    if (!bundle.empty() && norm_name(variation) == norm_name(stage)) return bundle;
    return variation;
}

// ---- the banner's name: never squeezed (Wael 05/11) ------------------------------------------------------------------------
// A name that fits stays where the game puts it (centred, 180 from the banner's right edge, its region 361 wide). A longer one
// is right-aligned 10 from that edge and runs left over the picture at full size; one wider than the banner scrolls inside it
// (name_scroll.cpp). Decided from the text alone, before it is written, so the first frame is already right (a drawn width is only known
// a frame later). Its width: the advances of the game's name font (slot 6, 30), within 2 % on the names measured: "The Macho
// Ring" 187 (read, DisplaySize), "Training Room" 169, "SIRN Training Room" 233, "Suzaku Castle Over Training Room" 412
// (screenshots). The fit limit stays under 361 by that error: such a name right-aligned moves by a few units only.
constexpr float kNameFitW = 355, kNameMaxW = 756;  // the banner's 776 less 10 on each side
constexpr float kNameRightFromCentre = 170;        // the right-aligned edge (1526) from the centred place (1356)
inline float name_advance(unsigned char c) {
    if (c == ' ') return 7.5f;
    if (c == 'M' || c == 'W' || c == 'm' || c == 'w') return 20;
    if (c == 'i' || c == 'j' || c == 'l' || c == 'I' || c == '.' || c == ',' || c == '\'' || c == ':' || c == ';' || c == '!' || c == '|') return 7;
    if (c == '(' || c == ')' || c == '-' || c == '/' || c == '[' || c == ']') return 9;
    if (c == 'f' || c == 't' || c == 'r') return 10;
    if (c >= '0' && c <= '9') return 14;
    if (c >= 'A' && c <= 'Z') return 15.5f;
    if (c < 0x80) return 14.5f;
    return 0;
}
inline float name_width(const std::string& s) {
    float w = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) w += name_advance(c);
        else if ((c & 0xC0) != 0x80) w += c >= 0xE0 ? 30.0f : 15.5f;   // a character's first byte: CJK and the like are square
    }
    return w;
}
struct BannerName { std::string text; bool right = false; };
inline BannerName banner_name(const std::string& name) {
    const float w = name_width(name);
    if (w <= kNameFitW) return { name, false };
    return { name, true };
}

// ---- the VS screen ---------------------------------------------------------------------------------------------------------
// Which stage's entry it must show: the stage the game's own name on it stands for, among those the loader serves a variant of
// (whoever chose the stage: the opponent's is served this PC's choice for it too); else the stage last set up, if it is
// served (a name read differently); -1: nothing served for it, the game's own name and picture are right.
inline int vs_stage(const Choice& served, const std::map<uint32_t, std::string>& names, const std::string& shown, int played) {
    for (auto& [id, key] : served) {
        auto n = names.find(id);
        if (!key.empty() && n != names.end() && !n->second.empty() && n->second == shown) return static_cast<int>(id);
    }
    if (played >= 0) {
        auto it = served.find(static_cast<uint32_t>(played));
        if (it != served.end() && !it->second.empty()) return played;
    }
    return -1;
}

// ---- the variation key ---------------------------------------------------------------------------------------------------
// One press of the pad's X button shows the focused stage's next variation (Wael 05/11; LT / RT are gone). The game's
// input id of that button in Battle Settings: app.InputAssign.Digital.Id UIOpponentCosSettingToggleEXDXColors (341,
// Opponent Outfit Settings' "EX/DX Colors On/Off"): its symbol is the bar's icon, its keyboard binding the key read.
constexpr int kVariationKeyId = 341;
// Battle Settings' key of its "Character Music" entry: app.InputAssign.Digital.Id UIOpenCharaBgmSelectSetting (295, read 06/11:
// T, the pad's Y), for the Replay Music row of Replays > Settings
constexpr int kCharaMusicKeyId = 295;
// The guide bar's "<key> Stage Variation": only while the stage grid has the focus, on an entry with more than one look (a
// stage's own entry with variations, a tile with looks since 11/12: looks_of_entry), and with a key symbol to show. looks:
// the focused entry's looks after its first.
inline bool variation_hint(bool grid_focused, int looks, bool have_symbol) {
    return grid_focused && looks > 0 && have_symbol;
}
inline std::string variation_hint_text(const std::string& symbol) { return symbol + " " + words::tr(words::W::StageVariation); }
inline std::string guide_hint_text(const std::string& symbol, const std::string& label) { return symbol + " " + label; }

// The keyboard key of a game symbol: the game names keys by their QWERTY place ("<ICON KeyR>"; menus read scan codes:
// "W" moves up on an AZERTY keyboard too), so the letter's QWERTY scan code; 0 when the symbol names no letter or digit.
inline unsigned qwerty_scan(const std::string& symbol) {
    const std::string tag = "<ICON Key";
    const size_t at = symbol.find(tag);
    if (at == std::string::npos || at + tag.size() + 1 >= symbol.size() || symbol[at + tag.size() + 1] != '>') return 0;
    const char c = static_cast<char>(toupper(static_cast<unsigned char>(symbol[at + tag.size()])));
    static const char* rows[] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
    static const unsigned base[] = { 0x10, 0x1E, 0x2C };
    for (int r = 0; r < 3; ++r)
        for (const char* k = rows[r]; *k; ++k)
            if (*k == c) return base[r] + static_cast<unsigned>(k - rows[r]);
    if (c >= '1' && c <= '9') return 0x02 + static_cast<unsigned>(c - '1');
    if (c == '0') return 0x0B;
    return 0;
}

// ---- the chosen mark -----------------------------------------------------------------------------------------------------
// The game marks one cell: SetSelectIndex(i) puts the corner mark on the cell whose ListIndex is i, i =
// ConvertStageIdToGridIndex(the decided id), which stages.cpp answers with the chosen entry (entry_index). Decide first
// compares that index with the focused one and does nothing when they match ("already chosen"): during Decide the index
// must be the one of the choice from BEFORE it, else confirming a tile over its own stage (or the stage after one of its
// tiles) was taken for "already chosen" and the mark moved only with the next refresh (Wael 05/11: "only after the
// cursor moves"). True when the game goes on with the Decide (marks the focused entry at once).
inline bool decide_marks_now(const std::vector<Slot>& slots, uint32_t base, const std::string& before, int focused) {
    return entry_index(slots, base, before) != focused;
}

// ---- the variation key previews, Confirm chooses (Wael 05/11) ---------------------------------------------------------------
// One source per frame for what a stage's own entry shows: the focused entry the variation the key moved it to (the
// preview), the chosen entry its chosen variation, any other its own look. The preview lives while the focus stays on its
// entry: moving off puts the entry back as it was (picture, banner, mark); Confirm makes it the choice.
struct Preview {
    int entry = -1;                // the entry the key moved off its resting look (-1: none)
    int var = 0;                   // the variation it shows (0 its own look, i: the i-th variation)
    bool operator==(const Preview& o) const { return entry == o.entry && var == o.var; }
};
inline int shown_variation(int entry, int chosen_entry, int chosen_var, const Preview& p) {
    if (p.entry >= 0 && entry == p.entry) return p.var;
    return entry == chosen_entry ? chosen_var : 0;
}
// The key on the focused entry: the variation after the one it shows now (wrapping over its own look)
inline Preview preview_next(int focused, int chosen_entry, int chosen_var, const Preview& p, int count) {
    return { focused, cycle(shown_variation(focused, chosen_entry, chosen_var, p), count, 1) };
}
// The entry the banner shows: the focused one while the grid has the focus, else the chosen one (the game's own banner stands
// on the decided stage then, and a tile shares its id)
inline int banner_entry(bool grid_focused, int focused, int chosen) { return grid_focused || chosen < 0 ? focused : chosen; }
// The focus is now on `focused`: a preview of another entry goes
inline Preview preview_follow(const Preview& p, int focused) { return p.entry == focused ? p : Preview{}; }

// ---- Battle Settings: the variation key keeps a look on the entry it is pressed on (11/12) ---------------------------------
// Battle Settings keeps a look at once, without Confirm (Wael 09/11). Its choice is one look per vanilla stage (what an
// online battle on that stage serves), and every tile of a stage shares it: the key pressed while browsing one tile replaced
// the tile chosen for that stage (11/12: Moonlit's track over the chosen SiRN Training Room). The look is now kept on the
// entry: the stage's choice when the entry is the one chosen for it, else the entry's own (battle_kept, "<stage>|<entry>",
// entry "" a stage's own), which Confirm on that entry then chooses. chosen_entry: the entry the stage's choice is on
// (entry_of_key; "" its own entry).
using Kept = std::map<std::string, std::string>;
inline std::string kept_id(uint32_t base, const std::string& entry) { return std::to_string(base) + "|" + entry; }
// The look an entry shows in Battle Settings' grid ("" a stage's own look)
inline std::string battle_look(const Choice& c, const Kept& kept, uint32_t base, const std::string& entry, const std::string& chosen_entry) {
    if (entry == chosen_entry) { auto it = c.find(base); return it != c.end() ? it->second : std::string(); }
    auto k = kept.find(kept_id(base, entry));
    return k != kept.end() ? k->second : entry;
}
// The key moved the entry to `look`: kept at once, on that entry only
inline void battle_keep(Choice& c, Kept& kept, uint32_t base, const std::string& entry, const std::string& chosen_entry, const std::string& look) {
    if (entry == chosen_entry) { if (look.empty()) c.erase(base); else c[base] = look; return; }
    if (look == entry) kept.erase(kept_id(base, entry)); else kept[kept_id(base, entry)] = look;
}
// Confirm on an entry showing `look`: the stage's choice; the entry chosen before keeps the look it had
inline void battle_confirm(Choice& c, Kept& kept, uint32_t base, const std::string& entry, const std::string& chosen_entry, const std::string& look) {
    if (entry != chosen_entry) {
        auto it = c.find(base);
        const std::string was = it != c.end() ? it->second : std::string();
        if (was != chosen_entry) kept[kept_id(base, chosen_entry)] = was; else kept.erase(kept_id(base, chosen_entry));
        kept.erase(kept_id(base, entry));
    }
    if (look.empty()) c.erase(base); else c[base] = look;
}

// ---- Random Stage Settings: each entry its own tick -----------------------------------------------------------------------
// The game ticks vanilla ids: a stage and its tiles share one tick. The plugin keeps the entries' ticks (`off`: the unticked
// keys of a stage, "" its own entry); the game's id is in its pool (not in its disable list) while one of them is ticked.
// The game's state wins when they disagree: its id out of the pool = none ticked; in the pool with every entry unticked
// (changed elsewhere) = all ticked.
inline bool is_ticked(const std::vector<std::string>& keys, const std::set<std::string>& off, bool game_in_pool, const std::string& key) {
    if (!game_in_pool) return false;
    bool any = false;
    for (auto& k : keys) any = any || !off.count(k);
    return !any || !off.count(key);
}
inline std::set<std::string> effective_off(const std::vector<std::string>& keys, const std::set<std::string>& off, bool game_in_pool) {
    std::set<std::string> out;
    for (auto& k : keys) if (!is_ticked(keys, off, game_in_pool, k)) out.insert(k);
    return out;
}
// Confirm on an entry in Random Stage Settings: its tick flips. game_toggles: the stage's id enters or leaves the game's
// pool, so the game's own Decide runs (with its own checks); otherwise the game's Decide is skipped (it would flip the
// shared id, so every entry of the stage).
struct TickStep { std::set<std::string> off; bool game_toggles = false; bool in_pool_after = false; };
inline TickStep toggle_tick(const std::vector<std::string>& keys, const std::set<std::string>& off, bool game_in_pool, const std::string& key) {
    TickStep t;
    t.off = effective_off(keys, off, game_in_pool);
    const bool any_before = t.off.size() < keys.size();
    if (t.off.count(key)) t.off.erase(key); else t.off.insert(key);
    t.in_pool_after = t.off.size() < keys.size();
    t.game_toggles = any_before != t.in_pool_after;
    return t;
}
// The game's random landed on this stage: the entry served, one of the ticked ones (r: a random draw); "" (its own entry)
// when none is
inline std::string pick_ticked(const std::vector<std::string>& keys, const std::set<std::string>& off, unsigned r) {
    std::vector<std::string> on;
    for (auto& k : keys) if (is_ticked(keys, off, true, k)) on.push_back(k);
    return on.empty() ? std::string() : on[r % on.size()];
}

// ---- the stage load: which menu's choice a battle loads with (Wael 28/11: "faut tout bien fixer") ----------------------
// The loader serves one selection; before 28/11 it was the one the last menu event left (Training's was served at
// TrainingManager.SetStage, which the game calls when Training ENDS and when a match is found from it, read 28/11 on PC1),
// so a Training stage loaded after an online match came with Battle Settings' choice. Now every battle's own load serves the
// menu its description belongs to. replay: its flow map is a replay's; mode: app.EGameMode of its description (2 Training);
// net: BattleDesc.IsNetwork. -1: none of the menus (Arcade, Versus...: the classic screen served its choice already).
constexpr int kModeTraining = 2;
inline int load_menu(bool replay, int mode, bool net) {
    if (replay) return kReplay;
    if (mode == kModeTraining) return kTraining;
    if (net) return kBattle;
    return -1;
}
// Training entered through the classic Stage Select (11/12): its stage's files were asked for during the VS screen, with
// what that screen served, before Training's own load hooks run; serving Training's remembered look there came too late (no
// reload: the screen's look stayed on screen, the mod and the grid named the other). The look loaded (served: what the
// loader serves) becomes Training's choice for that stage; its other stages keep Training's own.
inline Choice adopt_loaded(Choice training, uint32_t stage, const Choice& served) {
    auto s = served.find(stage);
    if (s == served.end() || s->second.empty()) training.erase(stage); else training[stage] = s->second;
    return training;
}

// ---- Random over every ticked entry (Wael 28/11) ------------------------------------------------------------------------
// The game draws among its pool of vanilla ids (hGUI.GetRandomSelectableStageId: the selectable list, the disable list
// removed, System.Random.Next; on this PC, before matchmaking, read 28/11 on PC1). A stage and its tiles share one id, so a
// tile came up (1 / ids) x (1 / its stage's ticked entries) of the time. The plugin draws instead among the entries: each id
// of the pool with no tiles is one entry, a stage with tiles gives its ticked entries (its own look when ticked, each ticked
// tile). Only the drawn entry's vanilla id is handed back to the game (the matching setting, the network).
struct DrawEntry { uint32_t base = 0; std::string key; };   // key "" a stage's own entry
inline std::vector<DrawEntry> draw_entries(const std::vector<uint32_t>& pool, const std::map<uint32_t, std::vector<std::string>>& keys_of,
                                           const Off& off, uint32_t random_id, uint32_t hub_id) {
    std::vector<DrawEntry> out;
    static const std::set<std::string> none;
    std::set<uint32_t> seen;
    for (uint32_t id : pool) {
        if (id == random_id || id == hub_id || !seen.insert(id).second) continue;
        auto k = keys_of.find(id);
        if (k == keys_of.end() || k->second.size() < 2) { out.push_back({ id, std::string() }); continue; }
        auto o = off.find(id);
        for (auto& key : k->second)
            if (is_ticked(k->second, o == off.end() ? none : o->second, true, key)) out.push_back({ id, key });
    }
    return out;
}

// Online: the entry served for the match's stage. draw: the plugin's last Random draw for Battle Settings (valid, its base,
// its entry); stage: the match's id (the server keeps one of the two players' ids). Our draw when the match is on its base;
// another id (the opponent's stage won): one of that stage's ticked entries (`pick`, drawn by the caller) when Battle Settings
// is on Random, else Battle Settings' own choice for it.
struct Draw { bool valid = false; uint32_t base = 0; std::string key; };
enum class NetWhy { OurDraw, OtherStage, Choice };
struct NetServe { bool set = false; std::string key; NetWhy why = NetWhy::Choice; };   // set: key replaces the menu's choice
inline NetServe net_serve(const Draw& d, uint32_t stage, bool random_on, const std::string& pick) {
    if (d.valid && d.base == stage) return { true, d.key, NetWhy::OurDraw };
    if (random_on) return { true, pick, NetWhy::OtherStage };
    return { false, std::string(), NetWhy::Choice };
}
// A key that replaces a menu's choice for this load: a tile, or "" (the stage's own entry: its chosen variation stays)
inline Choice with_entry(Choice c, uint32_t base, const std::string& key, bool chosen_is_tile) {
    if (!key.empty()) c[base] = key;
    else if (chosen_is_tile || c[base].empty()) c.erase(base);
    return c;
}

// Random's look for a stage's own entry (Wael 29/11): its own look or one of its variations, each as likely (the stage keeps
// its single weight in the draw: variations are no draw entries). variations: the stage's variation keys in cycle order;
// r: a random number. "" its own look.
inline std::string random_look(const std::vector<std::string>& variations, uint32_t r) {
    const size_t i = r % (variations.size() + 1);
    return i == 0 ? std::string() : variations[i - 1];
}
// A look served exactly for this load (Random's): a key, or "" the plain stage (Battle Settings' kept variation is NOT kept:
// on Random the look is drawn; the kept variation is the look of the stage chosen directly)
inline Choice with_look(Choice c, uint32_t base, const std::string& key) {
    if (key.empty()) c.erase(base);
    else c[base] = key;
    return c;
}

// Random Stage Settings' Y key (Wael 09/11, as the title screen's Random list): every entry ticked when one is not, else
// every entry unticked but the one under the cursor (the game keeps one stage in its pool). entries: the grid's (stage id,
// "" its own entry or a tile's key), Random and Battle Hub left out; keys_of: entry_keys of each stage; disabled: the
// game's list of ids out of its pool (mListRandomDisable: ids the grid does not show stay as they are, in their order);
// off: the plugin's unticked entries of stages with tiles; keep: the entry under the cursor (-1: the first).
using TickEntry = std::pair<uint32_t, std::string>;
inline bool entry_ticked(const TickEntry& e, const std::map<uint32_t, std::vector<std::string>>& keys_of,
                         const std::vector<int32_t>& disabled, const Off& off) {
    const bool in_pool = std::find(disabled.begin(), disabled.end(), static_cast<int32_t>(e.first)) == disabled.end();
    auto k = keys_of.find(e.first);
    if (k == keys_of.end() || k->second.size() < 2) return in_pool;
    auto o = off.find(e.first);
    static const std::set<std::string> none;
    return is_ticked(k->second, o == off.end() ? none : o->second, in_pool, e.second);
}
inline bool all_ticked(const std::vector<TickEntry>& entries, const std::map<uint32_t, std::vector<std::string>>& keys_of,
                       const std::vector<int32_t>& disabled, const Off& off) {
    for (auto& e : entries) if (!entry_ticked(e, keys_of, disabled, off)) return false;
    return true;
}
struct TickAll { bool tick = false; std::vector<int32_t> disabled; Off off; };
inline TickAll tick_all(const std::vector<TickEntry>& entries, const std::map<uint32_t, std::vector<std::string>>& keys_of,
                        const std::vector<int32_t>& disabled, const Off& off, int keep) {
    TickAll t;
    t.tick = !all_ticked(entries, keys_of, disabled, off);
    t.off = off;
    std::set<uint32_t> ids;
    for (auto& e : entries) { ids.insert(e.first); t.off.erase(e.first); }
    for (int32_t d : disabled) if (!ids.count(static_cast<uint32_t>(d))) t.disabled.push_back(d);
    if (t.tick || entries.empty()) return t;
    const TickEntry& k = entries[keep >= 0 && keep < static_cast<int>(entries.size()) ? static_cast<size_t>(keep) : 0];
    for (auto& e : entries)
        if (e.first != k.first && std::find(t.disabled.begin(), t.disabled.end(), static_cast<int32_t>(e.first)) == t.disabled.end())
            t.disabled.push_back(static_cast<int32_t>(e.first));
    auto kk = keys_of.find(k.first);
    if (kk != keys_of.end() && kk->second.size() > 1)
        for (auto& key : kk->second) if (key != k.second) t.off[k.first].insert(key);
    return t;
}

}  // namespace slots::stagelogic
