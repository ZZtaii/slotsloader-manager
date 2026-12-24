// reframework\costume_mods\costume_slots.ini: which of the loader's outfits the game lists (Wael 11/12: "un fichier .ini genre
// comme pour les stages avec une option visible / hidden, pour tous les costumes").
//
// One section per outfit entry the game lists (after the loader's merges: Heihachi's C1 / C2 / C3 = one section), grouped by
// fighter. The loader writes the file at each start (costume_loader_run, loader_core.cpp): fighter= and outfit= are what the game
// shows, written again each time; show= is the player's (also the OVERDRIVE Manager's switch), kept. show=no: the plugin
// (costumes.cpp) leaves the outfit out of every list and every draw; its files and its slot stay, so no other outfit's number
// changes and no build is needed (the file is not part of the loader's fingerprint). A section whose outfit is not installed any
// more is dropped; a key the loader no longer gives (a new loader naming the outfit otherwise) hands its show= to the installed
// outfit of the same fighter and name that has no section of its own.
//
// The key is the identity the loader's registry keeps a slot's number by (registry.json "slots": fighter_dir, mod_id,
// original_costume_no): "esf022/03160257a1735aed/0". The same across restarts, other mods added or removed, and the outfit's
// name changing; another when the mod's own files or options change its id (a new slot then too).
//
// Pure logic (no file access): the loader writes, the plugin reads, plugin/tests/costume_slots_ini_test.cpp checks both.
#pragma once

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace costume_slots_ini {

constexpr const char* kFile = "costume_slots.ini";   // in reframework\costume_mods

// The section's name of an outfit (see the top)
inline std::string slot_key(const std::string& fighter_dir, const std::string& mod_id, int original_costume_no) {
    std::string fd;
    for (char c : fighter_dir) fd += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return fd + "/" + mod_id + "/" + std::to_string(original_costume_no);
}

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}
inline std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// show= values: yes / no as written; also visible / hidden, shown / hide, true / false, on / off, 1 / 0, any case. False: none of them.
inline bool parse_show(const std::string& value, bool& show) {
    const std::string v = lower(trim(value));
    for (const char* y : { "yes", "visible", "shown", "show", "true", "on", "1" }) if (v == y) { show = true; return true; }
    for (const char* n : { "no", "hidden", "hide", "false", "off", "0" }) if (v == n) { show = false; return true; }
    return false;
}

struct Section {
    std::string key;              // as written, trimmed
    std::string fighter, outfit;  // its fighter= and outfit= lines ("" none)
    bool show = true;
    bool has_show = false;        // a show= line the reader understood
};
struct Parsed {
    std::vector<Section> sections;   // in the file's order (a key written twice: both, the last one wins in by_key)
    std::vector<std::string> bad;    // lines not understood, as written: ignored (the reader logs them)
    const Section* by_key(const std::string& key) const {
        const Section* out = nullptr;
        for (auto& s : sections) if (lower(s.key) == lower(key)) out = &s;
        return out;
    }
};

// [key] then key=value lines; ';' and '#' start comment lines; keys case-insensitive; a UTF-8 BOM and CR LF accepted. A line
// outside a section, a line with no '=', an unknown key, a show= value parse_show does not know, an empty section name: in bad.
inline Parsed parse(const std::string& text_in) {
    Parsed out;
    std::string text = text_in;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        const std::string line = trim(text.substr(pos, e - pos));
        pos = e + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            const size_t close = line.rfind(']');
            const std::string key = close == std::string::npos ? std::string() : trim(line.substr(1, close - 1));
            if (key.empty()) { out.bad.push_back(line); continue; }
            Section s;
            s.key = key;
            out.sections.push_back(s);
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos || out.sections.empty()) { out.bad.push_back(line); continue; }
        const std::string k = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
        Section& s = out.sections.back();
        if (k == "fighter") s.fighter = v;
        else if (k == "outfit") s.outfit = v;
        else if (k == "show") {
            bool b = true;
            if (parse_show(v, b)) { s.show = b; s.has_show = true; }
            else out.bad.push_back(line);
        } else out.bad.push_back(line);
    }
    return out;
}

// The keys the file hides (show=no: the last section of a key decides)
inline std::set<std::string> hidden_keys(const Parsed& p) {
    std::map<std::string, bool> show;
    for (auto& s : p.sections) if (s.has_show) show[lower(s.key)] = s.show;
    std::set<std::string> out;
    for (auto& [k, v] : show) if (!v) out.insert(k);
    return out;
}

// A slot of the loader's registry.json ("slots": fighter, new_costume_no, fighter_dir, mod_id, original_costume_no)
struct RegistrySlot {
    int fighter = 0, costume_no = 0, original_costume_no = -1;
    std::string fighter_dir, mod_id;
};
// The outfits the file hides: (fighter, costume number) of each slot whose key a show=no names (the plugin's reading)
inline std::set<std::pair<int, int>> hidden_outfits(const std::vector<RegistrySlot>& slots, const Parsed& p) {
    const std::set<std::string> keys = hidden_keys(p);
    std::set<std::pair<int, int>> out;
    if (keys.empty()) return out;
    for (auto& s : slots)
        if (!s.mod_id.empty() && keys.count(lower(slot_key(s.fighter_dir, s.mod_id, s.original_costume_no))))
            out.insert({ s.fighter, s.costume_no });
    return out;
}

// ---- Fluffy Mod Manager's mods: replace only (24/12, two players on Nexus: "replace outfits without them getting duplicated") ----
// A mod Fluffy installed already replaces the game's outfit (the game reads Fluffy's copy); the loader gives it an outfit of its
// own besides. FluffyReplaceOnly=yes in costume_mods\settings.ini (the Manager's Installed > Fluffy Mod Manager writes it) hides
// all of these, the ones installed later included, whatever their own show= says; that line is kept for when it is off again.
constexpr const char* kSettingsFile = "settings.ini";   // in reframework\costume_mods (the loader makes it and never writes this line)

// outfits.json's "source" of what Fluffy put in the game: a mod read from its archive, a mod pak of the game's folder, loose files
inline bool fluffy_source(const std::string& source) {
    const std::string s = lower(source);
    return s.rfind("fluffy mod manager/", 0) == 0 || s.rfind("re_chunk_000.pak.patch_", 0) == 0 || s == "natives (fluffy mod manager)";
}

// The setting's line in the file: where its value stands. False: no such line (the first one counts, as the loader reads settings).
inline bool find_replace_only(const std::string& text, size_t& vb, size_t& ve) {
    for (size_t pos = 0; pos < text.size();) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        const size_t eq = text.find('=', pos);
        if (eq < e && lower(trim(text.substr(pos, eq - pos))) == "fluffyreplaceonly") {
            vb = eq + 1;
            ve = e > vb && text[e - 1] == '\r' ? e - 1 : e;
            return true;
        }
        pos = e + 1;
    }
    return false;
}
inline bool replace_only(const std::string& settings) {
    size_t vb = 0, ve = 0;
    bool on = false;
    return find_replace_only(settings, vb, ve) && parse_show(settings.substr(vb, ve - vb), on) && on;
}
// The file with the setting on or off: only its value changes; no line yet: added at the end (nothing added to say "off")
inline std::string with_replace_only(std::string settings, bool on) {
    size_t vb = 0, ve = 0;
    if (find_replace_only(settings, vb, ve)) return settings.replace(vb, ve - vb, on ? "yes" : "no");
    if (!on) return settings;
    if (!settings.empty() && settings.back() != '\n') settings += "\r\n";
    return settings + ";\r\n; FluffyReplaceOnly: yes = the costume mods installed with Fluffy Mod Manager only replace the game's outfits:\r\n"
                      "; the outfit of their own each one also gets is hidden in the game. From the game's next start.\r\nFluffyReplaceOnly=yes\r\n";
}

// One outfit entry the game lists, as the loader knows it
struct Outfit {
    std::string key;          // slot_key
    std::string fighter;      // the fighter's name ("Akuma")
    std::string outfit;       // its name as the game shows it ("Akuma Heihachi TK8")
    std::string source;       // where it comes from, for the comment line ("Akuma Heihachi Bundle 3382 1 ....zip")
    bool nsfw = false;        // from costume_mods_nsfw (said on the comment line)
    int costume_no = 0;       // its number (the order within its fighter)
};

constexpr const char* kHeader =
    "; SF6 Costume Slots: which mod outfits the game shows.\r\n"
    ";\r\n"
    "; One section per mod outfit, grouped by fighter. show=no hides the outfit everywhere in the game: the costume lists\r\n"
    "; (Battle Settings, the character select screens, Training's character menu, the replay outfits, Opponent Outfit\r\n"
    "; Settings) and Random's draws. Its files stay installed and no other outfit changes its place, so it comes back as it\r\n"
    "; was with show=yes. A Battle Settings choice of a hidden outfit wears the outfit others see online (Outfit 1 or\r\n"
    "; DriveTech) until it is shown again.\r\n"
    "; Changes take effect at the next start of the game.\r\n"
    ";\r\n"
    "; The loader writes this file at each start of the game: fighter= and outfit= are what the game shows (written again\r\n"
    "; each time, editing them changes nothing), show= is yours and is kept (yes or no; visible / hidden, true / false and\r\n"
    "; 1 / 0 are read too). Outfits no longer installed are dropped from the file; the [key] names the outfit for the\r\n"
    "; loader, do not change it.\r\n";

// The file's text for the outfits installed now (`now`, any order), each with its show= from `old` (by key; else, for an
// outfit no section names, the show= of a section whose key nobody has any more and that names the same fighter and outfit).
// notes (when given): one line per show= carried over by name, per hidden outfit dropped because it is not installed any more.
inline std::string render(std::vector<Outfit> now, const Parsed& old, std::vector<std::string>* notes = nullptr) {
    std::stable_sort(now.begin(), now.end(), [](const Outfit& a, const Outfit& b) {
        const std::string fa = lower(a.fighter), fb = lower(b.fighter);
        return fa != fb ? fa < fb : a.costume_no < b.costume_no;
    });
    std::set<std::string> keys_now;
    for (auto& o : now) keys_now.insert(lower(o.key));
    // the sections of keys no outfit has: their show= goes to an outfit of the same fighter and name without a section
    std::vector<const Section*> orphans;
    std::set<std::string> seen;
    for (auto it = old.sections.rbegin(); it != old.sections.rend(); ++it)   // the last section of a key wins
        if (!keys_now.count(lower(it->key)) && seen.insert(lower(it->key)).second) orphans.push_back(&*it);
    std::set<const Section*> used;
    std::string out = kHeader;
    for (auto& o : now) {
        bool show = true;
        if (const Section* mine = old.by_key(o.key)) { if (mine->has_show) show = mine->show; }
        else
            for (const Section* s : orphans)
                if (!used.count(s) && s->has_show && lower(trim(s->fighter)) == lower(o.fighter) && lower(trim(s->outfit)) == lower(o.outfit)) {
                    used.insert(s);
                    show = s->show;
                    if (notes) notes->push_back("[" + s->key + "] " + o.fighter + " / " + o.outfit + ": its show=" + (show ? "yes" : "no")
                                                + " goes to [" + o.key + "], the same outfit under its key now");
                    break;
                }
        out += "\r\n; " + o.fighter + " / " + o.source + (o.nsfw ? " (costume_mods_nsfw)" : "") + "\r\n";
        out += "[" + o.key + "]\r\n";
        out += "fighter=" + o.fighter + "\r\n";
        out += "outfit=" + o.outfit + "\r\n";
        out += std::string("show=") + (show ? "yes" : "no") + "\r\n";
    }
    if (notes)
        for (const Section* s : orphans)
            if (!used.count(s) && s->has_show && !s->show)
                notes->push_back("[" + s->key + "] " + (s->fighter.empty() ? std::string("?") : s->fighter) + " / "
                                 + (s->outfit.empty() ? std::string("?") : s->outfit) + ": hidden, not installed any more: dropped");
    return out;
}

}  // namespace costume_slots_ini
