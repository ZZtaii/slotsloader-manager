#pragma once
// Sound mods (reframework\sound_mods, 15/12): mods that change the game's own sounds, a fighter's voice first (Nexus 1844
// "M. Bison Norio Wakamoto": esf026_v_m_jpn and esf026_v_charaselect_m_jpn, nothing else).
//
// SF6 splits a voice in two Wwise banks (read in the game's paks 15/12, 32 fighters, 130 media banks, all v135):
//   - the media bank <group>_m_<lang>.sbnk.1.x64 (BKHD + DIDX + DATA: the encoded lines by media id, one bank per language, jpn
//     and eng, never a HIRC), whose bank id is the FNV-1 of its name;
//   - the event bank <group>_es.sbnk.1.x64 (HIRC: the CAkSound objects that play each media id with a declared codec and
//     in-memory size, both languages; every voice sound in memory, StreamType 0, Vorbis).
// A mod ships the media bank alone, made with a bank tool that swaps media by id, often in another codec than the game's sounds
// declare (1844: 141 of its 145 lines Wwise PCM where the game plays Vorbis; PCM where a sound says Vorbis stayed silent on the
// title screen, title_slots.hpp 20/11). So a mod's media bank is never served as it is: it is merged into the game's own bank of
// that path, id by id (the game's ids, in the game's order; a line the mod lacks stays the game's), and each line is made one
// the game plays:
//   - the codec its sounds declare: as it is (another size: the sounds' in-memory size patched);
//   - Wwise PCM or a plain audio file (WAV, Ogg Vorbis, MP3, FLAC): converted to Wwise IMA ADPCM, the codec the title packs
//     played from a bank in game (01/12), mixed down to the game's line's channel count, and its sounds patched (codec + size);
//   - Wwise ADPCM: as it is, its sounds patched (codec + size);
//   - played streamed, or a format not known here: the game's own line stays.
// The patches go into one copy of the game's event bank per path (both languages, every mod), served beside the merged media
// banks. A mod that ships its own event bank is served as it is (its banks were made together).
#include <cstdint>
#include <string>
#include <vector>

#include "title_slots.hpp"

namespace sound_mods {

// A natives path (any case, '/' or '\\') under natives/stm/product/sound/ or natives/stm/streaming/product/sound/
bool is_sound_path(const std::string& natives_path);

// What a bank's file name says: "esf026_v_charaselect_m_jpn.sbnk.1.x64" -> fighter 26, group "esf026_v_charaselect", lang "jpn"
struct BankName {
    int fighter = -1;          // esfNNN at the start of the name, else -1
    std::string group;         // the name before _m_<lang> (a media bank) or _es (an event bank), lower case
    std::string lang;          // a media bank's language ("jpn", "eng", ...), "" for an event bank
    bool media = false, event = false;
};
// False when the file name is not a bank's (<name>.sbnk.<n>.x64) of either form
bool bank_name(const std::string& path, BankName& out);
// The event bank a media bank's sounds are in: same folder, <group>_es.sbnk.<n>.x64 ("" when path is not a media bank)
std::string event_bank_of(const std::string& media_bank_path);
// The fighter of any sound path (esfNNN in its file name), -1 when none
int fighter_of(const std::string& path);

// A mod's media bank merged into the game's
struct Merged {
    bool ok = false;
    std::string why;                                   // !ok: why the mod's bank is not used (the game's own plays)
    std::vector<uint8_t> bank;                         // ok: the bank to serve
    std::vector<title_slots::SoundPatch> patches;      // ok: for the event bank given (bank index 0)
    size_t game_media = 0, mod_media = 0;              // lines in the game's bank, in the mod's
    size_t as_is = 0;                                  // the mod's line served as it is (its sounds say its codec and size)
    size_t resized = 0;                                // ... of the codec its sounds say, another size: size patched
    size_t adpcm = 0;                                  // ... Wwise ADPCM where the sounds say another codec: codec and size patched
    size_t converted = 0;                              // Wwise PCM / plain audio converted to ADPCM: codec and size patched
    size_t kept_streamed = 0, kept_unknown = 0;        // the game's own line kept: played streamed, a format not known here
    size_t unused = 0;                                 // the mod's lines with an id the game's bank does not have (left out)
    uint64_t converted_from = 0, converted_to = 0;     // bytes of the converted lines before and after
    std::vector<std::string> info;                     // a few lines for the log (the first conversions, each line kept)
};
// game_bank: the game's own media bank of that path; event_bank: the event bank that plays its lines (the game's, a copy)
Merged merge(const std::vector<uint8_t>& game_bank, const std::vector<uint8_t>& mod_bank, const std::vector<uint8_t>& event_bank);

// ---- Voice slots (Wael 15/12): a mod's voice of a fighter is one more choice beside the game's EN / JP, in the game's own
// Options > Language > Character-Specific Settings (the plugin's voice_choice.cpp). Its banks are never at the real paths: each slot
// has its copies at private paths, served in place of the game's while the plugin says that slot is chosen (stage_redirect's
// voice_slots_apply, as the UI packs' choices). The game asks for both languages' banks at each fighter pick and battle load (trace
// 15/12), so a slot chosen before that load is heard.

// A fighter's voice bank: group esfNNN_v or esfNNN_v_<what> (the battle voice, the character select's, the cheers...)
bool is_voice_bank(const BankName& bn);
// natives/stm/_voiceslots/<key>/<the path after natives/stm/>
std::string private_voice_path(const std::string& key, const std::string& path);
// A mod's voice of one fighter: "v" and 12 hex digits of its place in sound_mods (lower case) and the fighter, the same at each launch
std::string voice_key(const std::string& rel, int fighter);
struct VoiceSlot {
    std::string key;
    int fighter = -1;
    std::string lang;                                       // its media banks' language: "jpn" (any jpn bank), else "eng"
    std::string name;                                       // as the player knows it (its modinfo's name, else its archive's or folder's)
    std::string rel;                                        // its place in sound_mods (the log)
    std::vector<std::pair<uint64_t, uint64_t>> files;       // the game's path hash -> its copy's (only copies the stage pak holds)
};
// One line per slot, "key\tfighter\tlang\tname\n" (SF6VoiceSlots_List; a tab or line break in a name becomes a space)
std::string slots_text(const std::vector<VoiceSlot>& slots);
// "k1, k2" -> its keys, lower case (empty ones left out)
std::vector<std::string> parse_keys(const char* text);
// The files served for these keys: one slot per fighter, the last one named of a fighter wins; keys that name no slot are left out.
// what: one entry per slot served ("\"<name>\" for fighter N (k files)"), for the log.
std::vector<std::pair<uint64_t, uint64_t>> serve(const std::vector<VoiceSlot>& slots, const std::vector<std::string>& keys,
                                                 std::vector<std::string>* what = nullptr);

}  // namespace sound_mods
