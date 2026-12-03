// SF6_ModSorter -- added music (reframework\music_mods), read with the Slots Loader's own rules (stages/loader/music_slots.cpp):
//   music_mods\Song.mp3          a track (.mp3 .ogg .wav .flac) of the default series "Wael3rd"
//   music_mods\Some mod.7z       a music mod (any archive there; a folder holding a natives folder): a track of that series too
//   music_mods\My Series\*.mp3   a series named after the folder, its tracks the music files at its top; its logo cover.png /
//                                cover.jpg / cover.jpeg, else the first picture of the folder (.png .jpg .jpeg), else the default
// Names starting with a dot or an underscore, and README.txt, are left out by the loader (the crop tool keeps the original
// picture as _cover_source.<ext> for that reason). The logo is the centre square of the picture, masked to a disc.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "sorter.hpp"

inline const wchar_t* const kMusicDir = L"reframework\\music_mods";
inline const char* const kDefaultSeries = "Wael3rd";

bool music_audio_name(const std::wstring& name);   // .mp3 .ogg .wav .flac (the loader's music_wem::audio_extension)
bool music_logo_name(const std::wstring& name);    // .png .jpg .jpeg (what the loader reads as a logo)
bool music_hidden_name(const std::wstring& name);  // what the loader leaves out: . _ README.txt
bool music_archive_name(const std::wstring& name); // .7z .zip .rar

// A track's title as the game shows it (common/music_title.hpp, the loader's own rule): where it comes from
enum class TitleFrom { Name, NameCut, Tag, Modinfo };
struct TrackTitle { std::string title; TitleFrom from = TitleFrom::Name; };   // UTF-8
// An audio file's title: its title tag, else its name without the extension and its ordering prefix (kept by size and date)
TrackTitle music_audio_title(const std::wstring& path);
// A music mod's (its folder, or its archive): modinfo.ini's name= (in the mod's root or the folder holding natives), else
// its name without the extension
TrackTitle music_mod_title(const std::wstring& path);
// The same from a folder holding the mod's files (an archive unpacked by the sorter): name the mod's own name, natives_parent
// the folder holding natives relative to dir ('/' separators, "" dir itself)
TrackTitle music_mod_title_in(const std::wstring& dir, const std::wstring& natives_parent, const std::wstring& name);
// The order of tracks in a series: their file names, numbers compared as numbers
bool music_order_less(const std::wstring& a, const std::wstring& b);

struct MusicTrack {
    std::wstring file;                 // its file (or folder) name in the series' folder
    bool mod = false;                  // a music mod (an archive, or a folder with natives): not movable into a folder series
    uint64_t stamp = 0;
    TrackTitle title;                  // as the game shows it
};
struct MusicSeries {
    std::wstring folder;               // "": the default series (music_mods itself)
    std::vector<MusicTrack> tracks;    // in the loader's order (file names)
    std::wstring logo;                 // its picture as the loader picks it, a full path; "": the default logo
    uint64_t logo_stamp = 0;
};
// The default series first (even without a track), then every folder series by name (empty ones too); the tracks of a
// series in the game's order, with their titles
std::vector<MusicSeries> music_scan(const std::wstring& game_dir);
std::vector<std::wstring> music_series_folders(const std::wstring& game_dir);
// The picture the loader takes as a series' logo (a full path, "" when none); stamp: its size and date
std::wstring music_series_logo(const std::wstring& dir, uint64_t* stamp = nullptr);
// The loader's default logo (compiled in from stages/loader/music_logo_default.hpp), written once as a file to draw it
std::wstring music_default_logo_file();

// A series name: a usable folder name the loader does not hide
bool music_name_char_ok(wchar_t c);
// The series operations, by renames inside music_mods (nothing is copied, nothing written over); MoveResult.error says why not
MoveResult music_new_series(const std::wstring& game_dir, const std::wstring& name);
MoveResult music_rename_series(const std::wstring& game_dir, const std::wstring& from, const std::wstring& to);
MoveResult music_move_track(const std::wstring& game_dir, const std::wstring& from_folder, const std::wstring& file,
                            const std::wstring& to_folder);
// A series that holds no track: its folder (and what else it holds, a picture) goes to the Recycle Bin
MoveResult music_remove_series(const std::wstring& game_dir, const std::wstring& folder);

// ---- the crop tool's files ----
// What the crop tool starts from in a series folder: the original it kept (_cover_source.<ext>, with the zone of the last
// save), else the loader's logo; path "" when the folder has no picture
struct CoverSource {
    std::wstring path;
    bool have_zone = false;
    int x = 0, y = 0, side = 0;        // the last zone kept, in the picture's pixels
};
CoverSource music_cover_source(const std::wstring& series_dir);

// A picture decoded for the screen: premultiplied BGRA, its longer side at most max_side; full_w / full_h: its own size
struct DecodedImage {
    int w = 0, h = 0, full_w = 0, full_h = 0;
    std::vector<uint8_t> pbgra;
};
bool image_decode(const std::wstring& path, int max_side, DecodedImage& out);   // COM initialised on the calling thread

// The zone (x, y, side: a square of the picture's pixels) saved as <series_dir>\cover.png, a square of out_side (512 at least,
// 1024 at most, the zone's own size between). The original is kept as _cover_source.<ext> beside it, with the zone in
// _cover_crop.ini, so the next crop starts from them. error: why not (the files there are as they were).
struct CoverSaved { bool ok = false; int side = 0; std::string error; };
CoverSaved music_cover_save(const std::wstring& src, int x, int y, int side, const std::wstring& series_dir);
int music_cover_out_side(int zone_side);
