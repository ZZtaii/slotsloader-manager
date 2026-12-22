// SF6 OVERDRIVE MANAGER -- SF6 OVERDRIVE EDITION taken out of the game folder (More > Uninstall, its own page; Wael 16/12, after a
// player wrote that the suite could not be uninstalled, then the page with its tick rows and what it did said on screen).
//
// What goes, by exact names (never a wildcard outside the suite's own named folders), never a file of the game's own, as the
// player ticked it (UninstallChoice):
//   suite        the Slots Loader's patch paks and state (costumes/tools/slots_clean_core.hpp, SF6_SlotsClean's rules: a pak below
//                a pak of another mod becomes a marker-only pak, which keeps the row unbroken), the programs at the game's root
//                and in reframework\plugins with the updater's .old-<version> copies, the suite's old Lua scripts, SF6_Update_data,
//                the logs. amd_ags_x64.dll only when it is the loader's proxy (its exports say so, update_pe.hpp): another
//                program's proxy that rode behind it (amd_ags_x64_chain.dll) put back under its name, AMD's library kept behind it
//                (amd_ags_x64_real.dll: the chain forwards to it), or else the game's own library (amd_ags_x64_real.dll) put back,
//                or, without it, the proxy deleted (Steam's "verify the game files" puts the game's back; a chain file stays).
//                Another amd_ags_x64.dll is never touched. The mods, recordings and settings stay.
//   mods         every mod folder (costume_mods ... sound_mods) and SF6_Manager_removed: into the Recycle Bin (mod_remove.hpp:
//                never a silent permanent delete; Windows asks when the Bin cannot take one). Without suite the suite stays and
//                builds its paks again without them.
//   data         the suite's data folders and files (recordings, settings): into the Recycle Bin (the page's "Everything")
//   REFramework  (remove_ref, with suite) dinput8.dll and its licence, or the player's own dinput8.dll put back when the install
//                kept it aside (kRefBackup: the Manager's install replaced it on the player's word); with data too, REFramework's
//                own files at the root, then the folders left empty under reframework\ (never a folder that holds something)
// Refused (nothing changed): nothing chosen, while the game runs, while the loader's paks are being built (their lock), when the costume pak is
// the only copy of archives the Manager installed unless the caller said so (hollow_ok). Every step is one line of
// <settings>\uninstall.log (outside the game folder). A file in use stays and is named: a second run finishes what the first left.
// The running Manager inside the game folder is deleted once it has exited (this_pc.hpp's helper).
// Afterwards, when the player ticked it (Wael 16/12: players are reassured), Steam's "Verify integrity of game files" for
// Street Fighter 6 (uninstall_verify_steam): never when the run was refused.
//
// Tests: --uninstall (main.cpp, tools/sorter/tests/uninstall_test.py); SF6_MANAGER_FAKE_BIN stands for the Recycle Bin,
// SF6_MODSORTER_SETTINGS for the log's folder, SF6_MANAGER_FAKE_STEAM=<file> for Steam (the address appended to the file,
// Steam never asked).
#pragma once

#include <functional>
#include <string>
#include <vector>

// The player's dinput8.dll as the Manager's install kept it when it put the release's REFramework in its place (suite_update.hpp)
inline constexpr const wchar_t* kRefBackup = L"dinput8.dll.before_overdrive";

struct UninstallScan {
    bool any = false;                       // something of the suite, its data or the mods is in the folder
    bool suite = false;                     // the suite itself (programs, paks, state, update data): the page's first row
    std::vector<std::wstring> mod_folders;  // the mod folders there (reframework\costume_mods ..., SF6_Manager_removed)
    bool data = false;                      // the suite's data folders or files (recordings, settings)
    bool ref_backup = false;                // kRefBackup is there: REFramework's Remove puts it back
    bool proxy_ours = false;                // amd_ags_x64.dll is the Slots Loader's proxy
    bool ags_real = false;                  // amd_ags_x64_real.dll is there and is AMD's own library
    bool dinput8 = false;                   // REFramework's dinput8.dll is there
    int our_paks = 0;                       // the loader's patch paks
    std::vector<std::string> hollow;        // archives the Manager installed whose files are only in the costume pak (relative to reframework\)
    bool hollow_at_risk = false;            // ... and that pak is there: uninstalling loses them
    std::vector<std::wstring> other_mods;   // other REFramework mods: Lua scripts in reframework\autorun, plugins that are not the suite's
    std::wstring fluffy_mod;                // the suite's package in Fluffy Mod Manager's Mods folder (its folder name), "" none
    int fluffy_backups = 0;                 // Fluffy Mod Manager's copies of game files it replaced (*_FMMBACKUP* at the game's root)
    int foreign_paks = 0;                   // patch paks that are not the loader's (another mod's, Fluffy's)
    // Other mods are in the folder (other_mods, fluffy_mod, fluffy_backups, foreign_paks, another program's proxy in
    // amd_ags_x64.dll or as amd_ags_x64_chain.dll): Steam's check of the game files puts back what they changed, so it is not
    // ticked by default
    bool others = false;
};

// Cheap (names only, nothing read but the patch paks when nothing else is found): something of the suite is in the folder
bool uninstall_present(const std::wstring& game_dir);
UninstallScan uninstall_scan(const std::wstring& game_dir);

// What the player ticked (the Uninstall page; --uninstall's flags)
struct UninstallChoice {
    bool suite = false;                     // SF6 OVERDRIVE EDITION itself (its data and the mods stay)
    bool mods = false;                      // every mod folder and SF6_Manager_removed, into the Recycle Bin
    bool data = false;                      // the suite's data folders and files, into the Recycle Bin (Everything)
    bool remove_ref = false;                // with suite: REFramework removed (the player's own put back when kept aside)
    bool hollow_ok = false;                 // the player said yes to losing archives only the costume pak holds
};

struct UninstallResult {
    bool ok = false;                        // done, and nothing that was to go stayed
    std::string refused;                    // not started, nothing changed: "nothing chosen", "not a game folder", "game running",
                                            // "paks being built", "hollow archives"
    enum Ags { AgsNone, AgsRestored, AgsDeleted, AgsForeign, AgsFailed, AgsChained } ags = AgsNone;   // amd_ags_x64.dll: nothing
                                            // of ours, the game's own put back, the proxy deleted without the game's own (verify in
                                            // Steam), not ours (left), the swap failed (rolled back), another program's proxy
                                            // (amd_ags_x64_chain.dll) put back with the game's own kept behind it
    std::vector<std::string> removed, recycled, kept;   // relative to the game folder; kept: what stays on purpose
    std::vector<std::string> errors;        // "<relative path>: <Windows' words>"
    std::vector<std::string> in_use;        // relative paths that stayed (a program holds them, or the Bin did not take them)
    bool data_kept = false;                 // the suite's data stayed (not chosen)
    int recycled_mods = 0, recycled_data = 0;   // mod folders (with SF6_Manager_removed), data folders and files put in the Bin
    enum Ref { RefNone, RefKept, RefRemoved, RefRestored } ref = RefNone;   // dinput8.dll: not looked at (no suite, none there),
                                            // kept, removed, the player's own put back (kRefBackup)
    std::wstring fluffy_mod;                // as UninstallScan's
    int hollow = 0, other_mods = 0;
    bool manager_deferred = false;          // the running Manager is in the game folder: deleted once it has exited
    std::wstring log_path;
    enum Steam { SteamNone, SteamOpened, SteamFailed } steam = SteamNone;   // uninstall_verify_steam: not asked, Steam asked, could not
};

// Where the run is: items done of the total (a file, a folder, a pak, a folder into the Bin: one item each), counted by a first
// pass that changes nothing. Called on the run's thread
using UninstallProgress = std::function<void(int done, int total)>;
// running: -1 the game's process looked at, 0 / 1 as if it were not / were running (tests). hwnd: Windows' own question's owner
// when the Recycle Bin cannot take something (may be null). May run on any thread (COM initialised by the caller for the Bin)
UninstallResult uninstall_run(const std::wstring& game_dir, const UninstallChoice& choice, int running = -1, void* hwnd = nullptr,
                              const UninstallProgress& progress = nullptr);
// Steam's "Verify integrity of game files" for Street Fighter 6 (steam://validate/1364780) asked once the run is over (r.steam,
// one line of r's log); nothing when the run was refused. SF6_MANAGER_FAKE_STEAM=<file> (tests): the address appended to that
// file instead, Steam never asked
void uninstall_verify_steam(UninstallResult& r);
// One JSON line of a result (--uninstall), of a scan (--uninstall-scan)
std::string uninstall_json(const UninstallResult& r);
std::string uninstall_scan_json(const UninstallScan& s);
