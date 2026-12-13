// Stage slots: tile or variation. See stage_classify.hpp.
#include "stage_classify.hpp"

#include <cctype>
#include <cstring>
#include <set>
#include <string_view>

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

}  // namespace

StageKind classify_stage_variant(const std::string& ess_in, const std::vector<std::string>& paths, size_t new_files) {
    const std::string ess = lower(ess_in);
    const std::string env = "environment/stage/scene/ess/" + ess + "/" + ess + "_env.scn.";
    const std::string arena = "environment/stage/resource/ess/" + ess + "/" + ess + ".mesh.";
    const std::string arena00 = "environment/stage/resource/ess/" + ess + "/" + ess + "_00.mesh.";
    bool has_env = false, has_arena = false, has_mcol = false, sound_only = !paths.empty();
    for (auto& p0 : paths) {
        const std::string p = lower(p0);
        has_env = has_env || contains(p, env);
        has_arena = has_arena || contains(p, arena) || contains(p, arena00);
        has_mcol = has_mcol || contains(p, ".mcol.");
        sound_only = sound_only && contains(p, "/product/sound/");
    }
    StageKind k;
    auto add = [&](const std::string& why) { k.reason += (k.reason.empty() ? "" : ", ") + why; };
    if (has_env) add("replaces the root prop scene");
    if (has_arena) add("replaces the arena mesh");
    if (has_mcol) add("ships collision");
    if (new_files >= 20) add(std::to_string(new_files) + " files new to the game");
    k.tile = !k.reason.empty();
    if (!k.tile) k.reason = sound_only ? "music or sound files only" : "lighting, material, texture or effect files only";
    return k;
}

bool stage_group_builds(const std::string& ess_in, const std::vector<std::string>& paths) {
    const std::string ess = lower(ess_in);
    const std::string arena = "environment/stage/resource/ess/" + ess + "/" + ess + ".mesh.";
    const std::string arena00 = "environment/stage/resource/ess/" + ess + "/" + ess + "_00.mesh.";
    for (auto& p0 : paths) {
        const std::string p = lower(p0);
        if (contains(p, ".scn.") || contains(p, arena) || contains(p, arena00)) return true;
    }
    return false;
}

std::string resource_folder(const std::string& path) {
    std::string p = lower(path);
    for (const char* root : { "natives/stm/streaming/", "natives/stm/" }) {
        const std::string r = root;
        if (p.compare(0, r.size(), r) == 0) { p.erase(0, r.size()); break; }
    }
    const size_t slash = p.rfind('/');
    return slash == std::string::npos ? std::string() : p.substr(0, slash + 1);
}

bool may_name_files(const std::string& path) {
    const std::string p = lower(path);
    for (const char* ext : { ".scn.", ".pfb.", ".mdf2.", ".user.", ".efx." })
        if (contains(p, ext)) return true;
    return false;
}

bool data_names(const std::vector<uint8_t>& lowered, const std::string& needle) {
    if (needle.empty() || lowered.empty()) return false;
    const std::string_view hay(reinterpret_cast<const char*>(lowered.data()), lowered.size());
    if (hay.find(needle) != std::string_view::npos) return true;
    std::string wide;
    wide.reserve(needle.size() * 2);
    for (char c : needle) { wide += c; wide += '\0'; }
    return hay.find(wide) != std::string_view::npos;
}

std::vector<StageOverride> parse_stage_overrides(const std::string& text_in, std::vector<std::string>* bad) {
    std::vector<StageOverride> out;
    std::string text = text_in;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = trim(text.substr(pos, e - pos));
        pos = e + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            size_t close = line.rfind(']');
            if (close == std::string::npos || close < 2) { if (bad) bad->push_back(line); continue; }
            StageOverride o;
            o.section = trim(line.substr(1, close - 1));
            if (o.section.empty()) { if (bad) bad->push_back(line); continue; }
            out.push_back(o);
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos || out.empty()) { if (bad) bad->push_back(line); continue; }
        const std::string key = lower(trim(line.substr(0, eq)));
        const std::string value = trim(line.substr(eq + 1));
        if (key == "kind") {
            const std::string v = lower(value);
            if (v == "tile" || v == "variation") out.back().kind = v;
            else if (bad) bad->push_back(line);
        } else if (key == "name") {
            out.back().name = value;
        } else if (bad) {
            bad->push_back(line);
        }
    }
    return out;
}

const StageOverride* find_stage_override(const std::vector<StageOverride>& list, const std::string& key,
                                         const std::string& name, const std::string& source, const std::string& alias) {
    const std::string src = lower(source);
    std::string top = src.substr(0, src.find('/'));
    std::string top_stem = top;
    if (size_t d = top_stem.find_last_of('.'); d != std::string::npos && d > 0) top_stem = top_stem.substr(0, d);
    const std::string k = lower(key), n = lower(name), a = lower(trim(alias));
    const StageOverride* hit = nullptr;
    for (auto& o : list) {
        const std::string s = lower(o.section);
        if (s == k || s == n || s == src || s == top || s == top_stem || (!a.empty() && s == a)) hit = &o;
    }
    return hit;
}

namespace {

// A word that is a version: "1.1", "2.0.3", "v2", "V1.1", in parentheses or not; a plain number is none
bool version_word(std::string w) {
    if (w.size() >= 2 && w.front() == '(' && w.back() == ')') w = w.substr(1, w.size() - 2);
    const bool v = !w.empty() && (w[0] == 'v' || w[0] == 'V');
    if (v) w.erase(0, 1);
    if (w.empty() || !std::isdigit(static_cast<unsigned char>(w.front())) || !std::isdigit(static_cast<unsigned char>(w.back())) ||
        w.find("..") != std::string::npos)
        return false;
    int dots = 0;
    for (char c : w) {
        if (c == '.') ++dots;
        else if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return v || dots > 0;
}

bool separator(char c) { return c == ' ' || c == '-' || c == '_'; }

}  // namespace

std::string tidy_tile_name(const std::string& name, const std::string& bundle) {
    std::string s = trim(name);
    const size_t last = s.find_last_of(' ');
    if (!trim(bundle).empty() && last != std::string::npos && version_word(s.substr(last + 1))) s = trim(bundle);
    // " Over Training Room", a phrase of its own (a space, '(', '-' or '_' before it or the start; a space, ')', '-' or '_'
    // after it or the end), with its parentheses and the separators touching it
    const std::string phrase = "over training room";
    for (bool cut = true; cut;) {
        cut = false;
        const std::string l = lower(s);
        for (size_t at = l.find(phrase); at != std::string::npos && !cut; at = l.find(phrase, at + 1)) {
            size_t a = at, b = at + phrase.size();
            const bool before = a == 0 || l[a - 1] == '(' || separator(l[a - 1]);
            const bool after = b == l.size() || l[b] == ')' || separator(l[b]);
            if (!before || !after) continue;
            if (a > 0 && l[a - 1] == '(' && b < l.size() && l[b] == ')') { --a; ++b; }
            while (a > 0 && separator(s[a - 1])) --a;
            while (b < s.size() && separator(s[b])) ++b;
            s = s.substr(0, a) + (a > 0 && b < s.size() ? " " : "") + s.substr(b);
            cut = true;
        }
    }
    s = trim(s);
    return s.empty() ? trim(name) : s;
}

std::vector<std::string> tidy_without_clash(const std::vector<TileName>& tiles) {
    std::vector<std::string> out;
    for (size_t i = 0; i < tiles.size(); ++i) {
        const TileName& t = tiles[i];
        bool clash = false;
        for (size_t j = 0; j < tiles.size() && !clash && t.tidied != t.before; ++j) {
            const TileName& o = tiles[j];
            if (j == i || o.stage != t.stage || lower(o.before) == lower(t.before)) continue;
            clash = lower(o.tidied) == lower(t.tidied) || lower(o.before) == lower(t.tidied);
        }
        out.push_back(clash ? t.before : t.tidied);
    }
    return out;
}

std::vector<int> stage_addon_parents(const std::vector<AddonNode>& nodes, std::vector<std::string>* why) {
    const int n = static_cast<int>(nodes.size());
    auto note = [&](int i) { const std::string a = trim(nodes[i].addon_for); return a.empty() ? trim(nodes[i].requires_) : a; };
    auto said = [&](const std::string& line) { if (why) why->push_back(line); };
    // the node a name names (its name or NameAsBundle, any case): in the add-on's source first, then the first in any; -1 none
    auto named = [&](const std::string& want_in, int from) {
        const std::string want = lower(trim(want_in)), src = lower(nodes[from].source);
        int any = -1;
        for (int j = 0; j < n; ++j) {
            if (j == from) continue;
            const std::string b = lower(trim(nodes[j].bundle));
            if (lower(trim(nodes[j].name)) != want && (b.empty() || b != want)) continue;
            if (lower(nodes[j].source) == src) return j;
            if (any < 0) any = j;
        }
        return any;
    };
    constexpr int kOwn = -1, kMissing = -2;
    // direct[i]: the option its note names (DummyMod titles passed through), kOwn, or kMissing (an AddonFor naming nothing)
    std::vector<int> direct(static_cast<size_t>(n), kOwn);
    for (int i = 0; i < n; ++i) {
        if (nodes[i].dummy || note(i).empty()) continue;
        const bool addon_for = !trim(nodes[i].addon_for).empty();
        std::set<int> seen = { i };
        int j = named(note(i), i);
        bool title_root = false, loop = false;
        while (j >= 0 && nodes[j].dummy) {
            if (!seen.insert(j).second) { loop = true; break; }
            if (note(j).empty()) { title_root = true; break; }      // a bundle's root title: its options are options of their own
            j = named(note(j), i);
        }
        if (loop) { said(nodes[i].name + ": a loop of AddonFor: an option of its own"); continue; }
        if (title_root) continue;
        if (j >= 0) { direct[static_cast<size_t>(i)] = j; continue; }
        if (addon_for) {
            direct[static_cast<size_t>(i)] = kMissing;
            said(nodes[i].name + ": an add-on of \"" + note(i) + "\", which is not installed: not offered");
        } else {
            said(nodes[i].name + ": Requires \"" + note(i) + "\", which is not installed: an option of its own");
        }
    }
    // without a note: an option of sound files only, beside one other option of its source (not sound only) on a stage of it
    std::vector<bool> by_sound(static_cast<size_t>(n), false);
    for (int i = 0; i < n; ++i) {
        if (nodes[i].dummy || !note(i).empty() || !nodes[i].sound_only) continue;
        int main = -1, mains = 0;
        for (int j = 0; j < n; ++j) {
            if (j == i || nodes[j].dummy || !note(j).empty() || nodes[j].sound_only || lower(nodes[j].source) != lower(nodes[i].source)) continue;
            bool shared = false;
            for (auto& a : nodes[i].stages) for (auto& b : nodes[j].stages) shared = shared || lower(a) == lower(b);
            if (shared) { main = j; ++mains; }
        }
        if (mains == 1) { direct[static_cast<size_t>(i)] = main; by_sound[static_cast<size_t>(i)] = true; }
    }
    // each add-on's mod: up its chain to an option of its own (an add-on of an add-on: the mod)
    std::vector<int> out(static_cast<size_t>(n), kOwn);
    for (int i = 0; i < n; ++i) {
        int x = i;
        std::set<int> seen = { i };
        bool loop = false;
        while (direct[static_cast<size_t>(x)] >= 0) {
            x = direct[static_cast<size_t>(x)];
            if (!seen.insert(x).second) { loop = true; break; }
        }
        if (loop) { said(nodes[i].name + ": a loop of AddonFor: an option of its own"); continue; }
        if (direct[static_cast<size_t>(x)] == kMissing) {
            out[static_cast<size_t>(i)] = kMissing;
            if (x != i) said(nodes[i].name + ": its mod \"" + nodes[x].name + "\" is an add-on of a mod not installed: not offered");
            continue;
        }
        if (x == i) continue;
        out[static_cast<size_t>(i)] = x;
        said(nodes[i].name + ": a look of \"" + nodes[x].name + "\" (" +
             (by_sound[static_cast<size_t>(i)] ? "sound files only, beside it in its archive" : "AddonFor / Requires") + ")");
    }
    return out;
}

bool stage_music_file(const std::string& path) {
    const std::string p = lower(path), root = "/product/sound/";
    const size_t at = p.find(root);
    if (at == std::string::npos) return false;
    static const char* kNames[] = { "bgm_", "snd_bgm_", "snd_cnt_bgm_", "snd_pac_bgm_", "cnt_bgm", "el_bgm", "pac_bgm", "snd_prefab_bgm" };
    for (size_t b = at + root.size(); b < p.size();) {          // each folder and the name past product/sound/
        const size_t e = p.find('/', b);
        const std::string part = p.substr(b, e == std::string::npos ? std::string::npos : e - b);
        for (const char* n : kNames) if (part.compare(0, strlen(n), n) == 0) return true;
        if (e == std::string::npos) break;
        b = e + 1;
    }
    return false;
}

bool stage_music_only(const std::vector<std::string>& paths) {
    if (paths.empty()) return false;
    for (auto& p : paths) if (!stage_music_file(p)) return false;
    return true;
}

const char* kStageOverridesTemplate =
    "; SF6 Stage Slots: what each stage mod is, when the automatic guess is wrong.\n"
    ";\n"
    "; A mod that is really another stage (a full stage over the Training Room) becomes a TILE: its own entry in\n"
    "; Battle Settings > Other > Stage Settings and in Training's Change Stage. A mod that only tweaks its stage\n"
    "; (lighting, colours) is a VARIATION, cycled on that stage's entry. The guess is in\n"
    "; reframework\\data\\SF6_StageSlots_Data\\registry.json (\"kind\" and \"kind_reason\" of each variant).\n"
    ";\n"
    "; One section per mod: its name (as shown in the game), or its archive / folder name in stage_mods.\n"
    ";   kind=tile or kind=variation\n"
    ";   name=the name shown in the menus\n"
    "; Example:\n"
    ";   [SIRN Training Room]\n"
    ";   kind=variation\n"
    ";\n"
    ";   [Suzaku Castle Over Training Room]\n"
    ";   name=Suzaku Castle\n";
