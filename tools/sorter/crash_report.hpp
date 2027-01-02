// SF6_ModSorter -- the crash report of tools/crash_report/SF6_CrashReport.bat, made by the tool (the Options tab's Crash report
// row): the same files, cleaned the same way, in one zip of the same name on the Desktop. In the zip:
//   report.txt               when, Windows / CPU / GPU / memory, the mods found (dinput8.dll and reframework\plugins\*.dll: size,
//                            date, version, the start of their SHA-256), the Lua scripts of reframework\autorun and the folders
//                            of reframework\data by name, the Slots Loader's state (whose amd_ags_x64.dll, the paks, its last
//                            start), the crash lines of REFramework's log
//   re2_framework_log.txt    REFramework's log of the last session (it holds the crash)
//   sf6core.log              the last 4000 lines of our mods' log (reframework\data\sf6core\sf6core.log)
//   reframework_crash.dmp    the dump REFramework wrote at the crash, when the player says so (part of the game's memory)
// In every text file the Windows user name (also in C:\Users\<name> paths), the PC's name and any SteamID are replaced, as the
// .bat does; the dump is copied as it is. Unlike the .bat, nothing is ever sent: the zip is given to the player.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "texts.hpp"

struct CrashLook {
    bool has_log = false, has_dump = false, log_has_crash = false;
    bool steam_exit = false;           // the dump is Steam's own crash while the game was closing (crash_at_steam_exit)
    double dump_age_h = 0;             // hours since the dump was written
    uint64_t dump_size = 0;
    std::string dump_time;             // when it was written, local time (yyyy-MM-dd HH:mm)
};
CrashLook crash_look(const std::wstring& game_dir);

// Steam's own crash while the game was closing: the exception is in steamclient64.dll, no plugin of reframework\plugins is on the
// crashed thread's stack, and another thread is inside SteamAPI_Shutdown (the player had already quit). Nothing for us to fix,
// so the Manager does not ask for such a report. dump: the .dmp's bytes; steam_api: those of the game's steam_api64.dll.
// Anything missing, damaged or of another build of steam_api64.dll: false (the crash is then reported as any other).
bool crash_at_steam_exit(const std::string& dump, const std::string& steam_api);

struct CrashReport {
    bool ok = false;
    std::wstring zip;                  // the zip made
    std::vector<std::string> files;    // its entries
    uint64_t zip_size = 0;
    bool log_has_crash = false;
    Msg error;                         // not made: why
    // what a send of this report carries (the .bat's body), gathered when the zip is made
    std::vector<std::string> crash_lines, mods;
    std::vector<std::pair<std::string, std::string>> versions;   // a mod's file name, the start of its SHA-256
    std::string log_text, core_tail, stage_tail, costume_tail, loader_state, windows, cpu, gpu;
    double memory_gb = 0;
    bool has_dump = false, with_dump = false, steam_exit = false;
    std::wstring dump_path;
    uint64_t ref_time = 0, ref_size = 0;   // the crash's identity: the dump's (else the log's) write time (FILETIME) and size
};
// out_dir "": the Desktop (as the .bat). Never writes in the game folder.
std::vector<std::string> crash_loader_state(const std::wstring& game_dir);   // the report's Slots Loader lines
std::string crash_costume_tail(const std::wstring& game_dir);               // the end of the costume module's own log (the outfits shown, their live options)
CrashReport crash_make(const std::wstring& game_dir, bool with_dump, const std::wstring& out_dir);

// ---- sending (the .bat's "Send?"): POST <address>/api/report/crash to the mods' server, under the sign-in the in-game Report
// a bug saved on this PC (reframework\data\SF6_Community_data\identity.json: the address and a token, never shown), or the
// tests' SF6CR_API / SF6CR_TOKEN. Only when the player asks; the zip is never removed.
struct CrashSignin { bool ok = false; std::string api, token; };
CrashSignin crash_signin(const std::wstring& game_dir);
// The request's body, as the .bat writes it; dump_left_out: the dump was in the report, its zip over 450 KB, so not in the body
std::string crash_payload(const CrashReport& r, bool& dump_left_out);
struct CrashSent {
    bool ok = false, replaced = false, dump_left_out = false;
    size_t bytes = 0;                  // the body's size
    Msg why;                           // not sent: why (one of the texts of the .bat's reasons)
};
CrashSent crash_send(const CrashReport& r, const CrashSignin& s);

// The .bat's cleaning of a text (tests): the user name and the PC's name out, SteamIDs out
std::string crash_clean(const std::string& s);
