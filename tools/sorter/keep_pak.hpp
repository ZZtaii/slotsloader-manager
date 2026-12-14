// SF6 OVERDRIVE MANAGER -- the archives the Manager installed into costume_mods / costume_mods_nsfw, listed for the Slots Loader.
// Once their bytes are in the loader's pak, the loader empties ("hollows") those archives and their extracted caches on the disk
// (same size, same dates). It only touches an archive this list names, with the size, last-write time and SHA-256 it was
// installed with. The list is <game>\reframework\data\SF6_Costumes_Data\overdrive_installed.json:
//   {"version":1,"archives":[{"path":"costume_mods/Ryu/x.zip","size":123,"mtime":"134000000000000000","sha256":"<64 hex>"}]}
// path: relative to <game>\reframework, '/' separators, as installed; mtime: the file's last-write FILETIME (high << 32 | low) as a decimal STRING (a double cannot hold it); size is a number.
// Only archives (never folders). The Manager setting "keep_in_pak" (settings.ini, ON when absent) switches recording on / off.
// The loader's answer, overdrive_needs_reinstall.json (mods it had to leave out), is read for the Installed page.
#pragma once

#include <string>
#include <vector>

constexpr const char* kKeepPakSetting = "keep_in_pak";                       // settings.ini: "1" / "0", absent = on
constexpr const wchar_t* kInstalledJsonRel = L"reframework\\data\\SF6_Costumes_Data\\overdrive_installed.json";
constexpr const wchar_t* kNeedsReinstallJsonRel = L"reframework\\data\\SF6_Costumes_Data\\overdrive_needs_reinstall.json";

bool keep_pak_enabled();
void keep_pak_set(bool on);

// An archive just placed at game_dir\<rel> (rel as in destination_rel: "reframework\costume_mods\Ryu\x.zip"): recorded when the
// setting is on and it is an archive of costume_mods / costume_mods_nsfw (anything else: nothing). With the setting off a
// record of that path is dropped instead (its bytes are no longer the recorded ones).
void keep_pak_installed(const std::wstring& game_dir, const std::wstring& rel);
// Records of game_dir\<rel> (an archive, or a folder: the archives under it) dropped; the file may be gone already.
void keep_pak_forget(const std::wstring& game_dir, const std::wstring& rel);
// The archives already in costume_mods / costume_mods_nsfw (directly or in sub-folders: never .cache, never a mod's own folder
// such as a natives tree or a modinfo.ini one, never a file that is already emptied) that are not recorded yet. record=false: only
// counted; record=true: each one recorded exactly as keep_pak_installed records one (same file, same fields), the setting
// ignored (the person just asked). Archives under 1 MiB are not counted (the loader leaves them whole).
int keep_pak_existing(const std::wstring& game_dir, bool record);

// A recorded archive moved (costume_mods <-> costume_mods_nsfw): its record follows, unchanged.
void keep_pak_renamed(const std::wstring& game_dir, const std::wstring& from_rel, const std::wstring& to_rel);

// The archive at `path` (full, or relative to the game folder) is one the loader emptied on the disk: its path, size and
// last-write time match a line of hollow_archives.txt ("costume_mods/Ryu/x.zip|<size>|<mtime>"). Never open such a file.
constexpr const wchar_t* kHollowListRel = L"reframework\\data\\SF6_Costumes_Data\\hollow_archives.txt";
bool keep_pak_is_hollow(const std::wstring& game_dir, const std::wstring& path);

// What the loader left out: archive paths ("costume_mods/Ryu/x.zip", lower case) -> the mod's name. Missing / garbage: empty.
// archive: the path as the loader wrote it (case kept); mod: the file name; name: the display name the loader wrote ("" in older
// files: keep_pak_lost_name falls back to mod_clean_name(mod)); gone: an archive the Manager installed and emptied whose bytes are
// found nowhere now (the loader leaves it out of the game) -- the Home / Installed red line, Reinstall and Remove. An older loader's
// file (no "gone"): every entry is gone but a read that failed ("why": "its files could not be read").
struct NeedsReinstall { std::string archive_lc; std::string mod; std::string archive, name; bool gone = false; };
std::vector<NeedsReinstall> keep_pak_needs_reinstall(const std::wstring& game_dir);
std::string keep_pak_lost_name(const NeedsReinstall& n);   // the name as the red line says it (UTF-8)

// Reinstall of a "gone" archive: the file the player picked (src) is compared with the record of overdrive_installed.json for
// that archive (the sha256 of the file the Manager installed). Unknown: no record (or none with a sha256); Same / Differs.
enum class LostVerdict { Unknown, Same, Differs };
LostVerdict keep_pak_lost_check(const std::wstring& game_dir, const std::string& archive, const std::wstring& src, std::string* sha_out = nullptr);
// The record's sha256 of an archive ("" when it has none)
std::string keep_pak_recorded_sha(const std::wstring& game_dir, const std::string& archive);
// src put where the emptied archive is (game_dir\reframework\<archive>: same folder, same name, replacing it: copied beside it
// first, then renamed over it), and its record written again (keep_pak_installed: path, size, mtime, sha256 of the new file).
// false: `why` holds Windows' words (the archive path is not a costume archive, the copy failed...); nothing changed then.
bool keep_pak_lost_place(const std::wstring& game_dir, const std::string& archive, const std::wstring& src, std::string& why);
