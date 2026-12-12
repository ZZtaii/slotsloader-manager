#pragma once
// Added music (reframework\music_mods): every audio file, folder of audio files and music mod there becomes an ADDED track of
// the game's Music Player, Character BGM and battle BGM: nothing of the game's own music is replaced.
//
//   music_mods\Song.mp3            a track (.mp3 .ogg .wav .flac) in the default series "Wael3rd", with its logo
//   music_mods\My Folder\*.mp3     a series named after the folder; its logo = cover.png / cover.jpg, else the first image of
//                                  the folder (centre cut to a square, masked to a disc), else the default logo
//   music_mods\Some mod.7z / dir   a replacement-style music mod (natives\...\snd_container\cnt_bgm\..., the game's sound files,
//                                  as Fluffy installs them): its banks renumbered and added as a new track; its own containers
//                                  (the redirect of the game's track) are not used, the game's track stays
//   a stage mod's music option     (reframework\stage_mods, handed over by the stage loader: StageSong below) its song carried
//                                  as it is, a track in a series named after the stage mod
// Track title = the file's title tag, else its name with the ordering prefix cut (common/music_title.hpp); order = file name order.
// Numbers stay the same from one start to the next, across renames, folder renames and tag edits (registry.json in
// reframework\data\SF6_MusicSlots_Data, music_numbers.hpp); the converted audio is cached there by its audio (tags left out).
//
// What is written for each track, at the real paths of the stage pak (the stage loader's patch pak), all built from the game's
// own files read from re_chunk_000.pak (none shipped): for each of its three uses (battle, Music Player, preview) the prefab,
// container, event list, package, bank and package files of a game track renamed, the bank derived from the game's
// (music_bank.hpp); then one row each in the catalogue (bgmuidatauserdata), the title messages, the version-update scene's prefab
// containers; per series its row, name, logo pair and logo catalogue row. See stages/README.md, "Added music".
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class PakReader;
class PakWriter;

namespace music_slots {

struct Source { std::wstring name, path; bool dir = false; uint64_t size = 0, mtime = 0; };
// A stage mod's music option (reframework\stage_mods; Wael 11/12: a stage mod's music goes into the game's music list, its stage
// keeps only its looks), handed over by the stage loader: the one song it carries (music_bank::stage_song), carried as it is (a
// Wwise Vorbis media: not converted, not levelled), a track named by the option in a series named after its stage mod, that
// series' logo cut from the mod's screenshot. Not added (said in the log) when it carries no song of its own.
struct StageSong {
    std::string series;                // its stage mod's name (the series' name; its key is "stage:" + that name, lower case)
    std::string title;                 // the option's name (its modinfo.ini's)
    std::string option;                // the option's folder in its mod, lower case: the track's key in its series, and its order
    std::string source;                // the option's place in stage_mods (the log)
    std::wstring picture;              // its mod's screenshot ("" = the default logo)
    std::vector<std::pair<std::string, std::vector<uint8_t>>> files;   // its music files: natives path (lower case), plain data
};
struct Scan {
    bool present = false;              // reframework\music_mods exists (made at the first start, with its README)
    std::wstring dir, data_dir;
    std::vector<Source> sources;       // its entries (files and folders), sorted by name, the hidden ones left out
    std::string fingerprint;           // "" when there is nothing to add or to keep (no track, no registry entry)
    std::vector<StageSong> stage;      // the stage mods' music options (filled by the stage loader; their changes are in its fingerprint)
};
Scan scan(const std::wstring& game_dir);

// An archive (.7z .zip .rar) unpacked into the stage loader's cache: its folder, false when it cannot be
using Unpack = std::function<bool(const Source& archive, std::wstring& out_dir)>;

struct Result {
    size_t files = 0, tracks = 0, series = 0, converted = 0, cached = 0, removed = 0, skipped = 0;
    size_t carried = 0;                // stage mods' songs, carried as they are
};
// Everything the added tracks need, into the writer. False when nothing could be written (said in the log): the game's files
// were not as expected (a game update), or there is nothing to add.
bool build(const Scan& s, PakWriter& writer, PakReader& game, const Unpack& unpack, Result& r);

// The game files the music edits and their own tables (tests): the prefab path of a track's use, its stem
std::string stem_of(uint32_t manage_id, int use);   // use: 0 battle, 1 Music Player, 2 preview
struct UsePaths { std::string pfb, cnt, el, pac, bank, stub, stream, prefab_ref; };   // natives paths; prefab_ref: the scene's text
UsePaths paths_of(uint32_t manage_id, int use);
const char* use_container(int use);                 // BGM_BATTLEJUKEBOX, BGM_JUKEBOX, BGM_JUKEBOXPREVIEW
constexpr uint32_t kDefaultSeries = 900;            // "Wael3rd"
constexpr uint32_t kFirstFolderSeries = 901;
constexpr uint32_t kLastSeries = 999;

}  // namespace music_slots
