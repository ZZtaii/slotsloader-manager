// SF6 OVERDRIVE MANAGER -- each outfit shown or hidden in the game: reframework\costume_mods\costume_slots.ini.
//
// The Slots Loader writes the file at each game start (common/costume_slots_ini.hpp, csi::render), one section per outfit entry
// the game lists, grouped by fighter:
//     ; Akuma / Akuma Heihachi Bundle 3382 1 2026-08-05T02-01Z KgWqbptjA.zip      <- its fighter / its mod's path in that folder
//     [esf022/03160257a1735aed/0]                                                 <- fighter_dir/mod_id/original_costume_no
//     fighter=Akuma
//     outfit=Akuma Heihachi TK8
//     show=no
// ("; Manon / x.rar (costume_mods_nsfw)" for an NSFW mod). fighter= and outfit= are the loader's (written again at each start);
// show= is the player's, kept (yes when missing or not understood). Hidden: the plugin leaves the outfit out of every costume
// list and Random's draws at the next game start; its files stay installed. The file is read with the shared reader (csi::parse,
// csi::parse_show: the plugin's own reading). The Manager changes only the show= line(s) of one section (show_set): every other
// byte of the file is kept (comments, order, unknown keys, line endings, a BOM), and the file is written whole through a
// temporary file replaced in one move. The file exists only once the game has run with a loader that writes it: no file, or no
// section for a mod installed since, means "after the game's next start"; the Manager never writes a section of its own.
//
// Which mod a section belongs to (show_match): by its comment line (the key's mod_id comes from the mod's files, not its name):
// the last part of the path is the mod's file or folder name (with or without its extension; "..." in it stands for any text),
// the parts before it its folders (the fighter's, then the category's: costume_mods_nsfw\Manon beats Manon alone).
#pragma once

#include <string>
#include <vector>

// Under the game folder
inline constexpr const wchar_t* kCostumeSlotsIniRel = L"reframework\\costume_mods\\costume_slots.ini";

struct ShowEntry {
    std::string key;                   // the section's name, between [ ] (trimmed, as first written)
    std::string fighter, outfit;       // fighter= / outfit=, as the loader wrote them ("" when missing)
    std::string source;                // the comment line right above its [ ] line, without ; or # (trimmed), "" none
    bool shown = true;                 // show= as the plugin reads it (csi::parse_show); yes when missing or not understood
    int sections = 0;                  // its [key] sections in the file (2 or more: one key twice, read as one, the last show= wins)
};

// The sections of the file, one per key (any case), in the order of their first [key] line (csi::parse).
std::vector<ShowEntry> show_parse(const std::string& text);
// Sets show= of every [key] section (any case) to yes / no. A show= line whose value already says it is left as it is; a section
// without show= gets "show=no" after its last key line (the line ending of the file), and nothing when it is to be shown (the
// default). false (text untouched) when the file has no [key] section.
bool show_set(std::string& text, const std::string& key, bool shown);

// A mod of the Installed page: its category folder (costume_mods, costume_mods_nsfw), its folder there ("" the category's own,
// the mods for several characters), its file or folder name
struct ShowCard { std::wstring dir, folder, name; };
// For each entry, the card it belongs to (an index in cards), -1 none
std::vector<int> show_match(const std::vector<ShowEntry>& entries, const std::vector<ShowCard>& cards);

// What Fluffy Mod Manager put in the game (csi::fluffy_source): its fighter and the source's name ("Mai suit.zip", a pak of the game
// folder, "natives"). False: a mod of costume_mods.
bool show_from_fluffy(const ShowEntry& e, std::string* name);
inline constexpr const wchar_t* kCostumeSettingsRel = L"reframework\\costume_mods\\settings.ini";   // its FluffyReplaceOnly= line (csi::replace_only)
bool show_replace_only(const std::string& settings);
std::string show_with_replace_only(const std::string& settings, bool on);

enum class ShowFile { Read, Missing, Failed };
// The file's bytes. Missing: no such file (or folder); Failed: there but unreadable (*error: its Windows error)
ShowFile show_read_file(const std::wstring& path, std::string& text, unsigned long* error = nullptr);
// text written to <path>.manager.tmp, flushed, then moved over path (MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH).
// 0 when written; else the Windows error (the file is left as it was, the temporary file deleted).
unsigned long show_write_file(const std::wstring& path, const std::string& text);
