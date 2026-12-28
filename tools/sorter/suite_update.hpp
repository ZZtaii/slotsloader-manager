// SF6 OVERDRIVE MANAGER -- the SF6 OVERDRIVE EDITION suite installed and updated from the Manager (the game closed). The updater's
// code is the game's (updater/src): the same manifest of GitHub's latest release, the same checks (size, sha256, zip entries, Smart
// App Control), the same all-or-nothing swap, the same state.json and update.log in reframework\data\SF6_Update_data. What differs:
// the installed versions are read from the DLLs' files (update_pe.hpp: nothing is loaded), nothing is installed while the game runs
// (the game's own offer, at its main menu, does that), and the Manager also installs what the game folder does not have yet:
//   - the packages the player chose on the Home page (all of them by default), with the packages they need;
//   - REFramework, from the manifest's "base" entry (a key of its own: no updater reads it, the game never installs REFramework),
//     where the game folder has no dinput8.dll; a REFramework already there (a nightly, a fork) is compared with the release's
//     first (suite_reframework_compare) and replaced only on the player's word (Wael 16/12), the player's kept aside as
//     dinput8.dll.before_overdrive (uninstall.hpp kRefBackup: the uninstall's REFramework Remove puts it back).
// A Slots Loader the Slotsloader Manager installed is left to that Manager (its updates are its own), and no package is added to
// such an install (the updater's own rule, update_logic.hpp make_plan).
//
// The Manager's own update rides on the same look-up: the manifest's "tools" entry "mod_sorter" (the id of the Mod Sorter it was
// before 2.0.0: the Mod Sorters 1.1.0 to 1.2.0 update themselves into the Manager through it) against version.hpp. Its install
// replaces the running exe: the zip downloaded and checked like a package's (size, sha256), the exe taken out of it, checked by
// Smart App Control, then swapped in by two renames (the running exe becomes <exe>.old, deleted at the next start); the window
// then starts the new exe and closes.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sf6up { struct Progress; }                // updater/src/update_install.hpp: where a download is

inline constexpr const char* kBaseId = "reframework";   // REFramework's id: the manifest's "base", a choice of the Home's list

struct SuiteLine { std::string name, from, to; };   // "SF6 Color Mod", "0.26.1", "0.26.2"; from "" for a package new here
struct SuitePlan;                                    // the manifest the check read, kept for the install

// A package of the latest release, as the Home's list shows it
struct SuitePackage {
    std::string id, name, version;   // the release's
    int64_t size = 0;                // its zip
    bool present = false;            // its main DLL is in the game folder
    std::string installed;           // the version that DLL reports ("" when absent, or a DLL older than 1.32.0)
    bool managed = false;            // left to the Slotsloader Manager: never updated nor added from here
    std::vector<std::string> needs;  // the package ids it requires
};

// The release's REFramework ("base"), when the manifest has one
struct SuiteBase {
    std::string name, version, asset;
    int64_t size = 0;
};

struct SuiteCheck {
    enum State {
        NoGame,          // no game folder
        Off,             // check_for_updates is false in state.json and nobody asked: nothing fetched
        NotInstalled,    // none of the suite's packages is in the game folder (packages: what the release has, nothing written)
        Failed,          // the latest release could not be read (no connection, a manifest refused): why
        Current,         // nothing newer than what is installed
        Available        // lines: what an update would change
    } state = NoGame;
    std::string latest;              // the latest release (NotInstalled, Current, Available)
    std::vector<SuiteLine> lines;
    int installed = 0;               // packages in the game folder
    int unversioned = 0;             // of them, those whose DLL reports no version (older than 1.32.0): never offered
    bool ignored = false;            // Available, and Ignore was answered in game for that release
    std::string why;                 // Failed: the reason, in English (the log's)
    std::vector<SuitePackage> packages;   // the release's packages (NotInstalled, Current, Available), in the manifest's order
    bool has_base = false;           // the release ships REFramework ("base")
    SuiteBase base;
    bool base_present = false;       // the game folder has a dinput8.dll (any REFramework, any build): never touched
    bool manager = false;            // the Slotsloader Manager installed the Slots Loader (Manager mode)
    bool auto_on = true;             // the automatic look-up's switch: state.json check_for_updates (true when nothing is installed)
    std::shared_ptr<SuitePlan> plan;      // the manifest read (NotInstalled, Current, Available)
};

// A dinput8.dll already in the game folder against the release's REFramework (the Home's install asks before replacing it)
struct RefCompare {
    enum State {
        NoBase,          // the release ships no REFramework, or no manifest was read: nothing to compare
        Absent,          // the game folder has no dinput8.dll: the install adds the release's
        Same,            // the very same bytes: nothing to say, nothing to replace
        Differs,         // another build: the player is asked
        Failed           // the release's could not be fetched or checked (why): the player's is left as it is
    } state = NoBase;
    enum Order { Unknown, TheirsNewer, TheirsOlder } order = Unknown;   // Differs: by the version resources when both have one,
                                     // else by the PE headers' build times (when both are plausible)
    std::string theirs, ours;        // what was compared: "1.5.9.1" or a build date "2025-03-05" ("" none)
    std::string why;
};

struct SuiteInstall {
    bool ok = false;
    bool nothing = false;            // ok, and nothing was left to install (the game did it in between)
    std::string version;             // ok: the release now installed
    int count = 0;                   // ok: the zips installed (REFramework's included)
    std::vector<std::string> left_out;    // ok: what could not be installed with it, and why (English, the log's)
    std::string message;             // not ok: what to tell the player, in `lang` (the game's own sentences)
    int fail = 0;                    // not ok: the updater's Fail kind and `what` of that sentence, to say it again in another language
    std::string what;
    std::string why;                 // not ok: the log's reason, in English
    bool ref_replaced = false;       // ok: the player's dinput8.dll was replaced (kept as dinput8.dll.before_overdrive)
};

// The Manager itself against the latest release
struct SelfCheck {
    enum State {
        Unknown,         // not looked up yet
        Off,             // its switch is off (self_auto) and nobody asked
        Failed,          // the latest release could not be read: why
        Current,         // the release ships this version, an older one, or no Manager at all
        Available        // latest: the version an install would bring
    } state = Unknown;
    bool auto_on = true;             // its automatic look-up's switch (self_auto)
    std::string current;             // this exe's version (version.hpp)
    std::string latest;              // Current, Available: the release's version ("" when it ships none)
    std::string why;
    std::shared_ptr<SuitePlan> plan;
};

struct SelfInstall {
    bool ok = false;
    std::string version;             // ok: the version now on disk (the exe to start again)
    std::string message;             // not ok: what to tell the player, in `lang`
    int fail = 0;                    // not ok: the updater's Fail kind and `what` of that sentence (suite_fail_text)
    std::string what;
    std::string why;                 // not ok: the reason, in English
};

// asked: the player pressed the key (looked up even when state.json turns the automatic check off).
// Every manifest is read with its signature (updater/src/update_sign.hpp: manifest.json.sig of the same release) checked first: no
// valid signature by a key this exe trusts = no manifest (Failed, why in the log). Then a manifest of a lower suite than the highest
// this Manager read (settings.ini highest_verified_suite) or the game folder's state.json has seen (run_check) is refused too.
// manifest_file (tests): a manifest read from that file instead of GitHub's latest release, with its signature beside it
// (<file>.sig), checked the same way: the released exe trusts the release keys only (a file is no way around the check), the test
// build build\update_tests\SF6_OVERDRIVE_Manager_testkeys.exe (tools\sorter\build.bat) the test keys only. What it offers is
// installed only from an assets folder (suite_install). self: the Manager's own version looked up in the same manifest (one request for both). It is
// looked up without a game folder too. Where no package of the suite is installed, nothing is written in the game folder.
// tag (the server push, update_push.hpp): "1.69.0" reads that release's own manifest (releases/download/v1.69.0/manifest.json), never
// "latest" (GitHub's latest lags a little after a publish); "" the latest release's. A manifest file (tests) wins over both.
SuiteCheck suite_check(const std::wstring& game_dir, bool asked, const std::wstring& manifest_file = L"", SelfCheck* self = nullptr,
                       const std::string& tag = "");

// The two update rows of the Options page are choices, < On / Off > (Wael 17/12: a player had them Off with no way to turn them on
// but a file). Each row has its own switch, so that changing one never changes the other:
// - the suite's: "check_for_updates" of the game folder's state.json, the very switch the game's own offer reads. Only where the
//   suite is installed (its state.json is the game's); set_suite_auto writes it, the file's other keys kept.
// - the Manager's own: "self_updates" of settings.ini, "1" / "0". Absent (every Manager before this one): it follows the game
//   folder's switch, as it always did, so an update changes nobody's choice. set_suite_auto writes it down first as it was
//   (absent), then the two go their own ways.
// suite_check fills SuiteCheck::auto_on and SelfCheck::auto_on with what the switches say.
constexpr const char* kSelfAutoSetting = "self_updates";
bool set_suite_auto(const std::wstring& game_dir, bool on);   // false: no game folder, or state.json could not be written (unchanged)
void set_self_auto(bool on);
// Installs, looked at again first (the game may have updated itself since the check). Refused while the game runs (game_running:
// the caller's look at it), and without a manifest whose signature was checked (c.plan). progress: written while it downloads.
// chosen null: the update `c` offers (state Available), as the game's box installs it: the packages installed and older, the new
// ones the release offers. chosen given (the Home's install): every package installed and older, plus the chosen ids the game
// folder does not have ("reframework": REFramework, only where there is no dinput8.dll), plus the packages they need; one that
// cannot be installed is left out and said in left_out.
// assets (tests): the zips copied from that folder instead of GitHub (the only way a manifest read from a file is installed).
// replace_ref (the Home's install, the player said Replace): REFramework installed over the dinput8.dll there, which is kept as
// dinput8.dll.before_overdrive once the install is in (an older copy of it replaced).
SuiteInstall suite_install(const std::wstring& game_dir, const SuiteCheck& c, const std::string& lang, bool game_running,
                           sf6up::Progress* progress = nullptr, const std::vector<std::string>* chosen = nullptr,
                           const std::wstring& assets = L"", bool replace_ref = false);
// The dinput8.dll in the game folder against the release's (c.base): the release's zip fetched (assets: from that folder, tests)
// and checked like an install's (size, sha256 of the signed manifest), its dinput8.dll compared byte for byte, then by version
// or build time. The checked zip is kept in the temporary folder: the install that follows takes it from there (checked again).
RefCompare suite_reframework_compare(const std::wstring& game_dir, const SuiteCheck& c, const std::wstring& assets = L"",
                                     sf6up::Progress* progress = nullptr);
std::string ref_compare_json(const RefCompare& r);
// The ids a Home choice installs once its needs are added (the list's "required" rows): `on` plus what they need, REFramework
// and the Native Core always. Only ids of c.packages (and kBaseId).
std::vector<std::string> suite_choice_closure(const SuiteCheck& c, const std::vector<std::string>& on);
// The packages of the release the game folder lacks although some of the suite is there, those the player left out on the list
// apart (settings.ini left_out): an install cut short, a DLL an antivirus took away. "Up to date" alone would hide them. In a
// Slotsloader Manager's install too (c.manager), where nothing can be added from here. Empty unless Current or Available.
std::vector<std::string> suite_missing(const SuiteCheck& c);
// The player's "Leave out" on the list, kept for the next starts; an install of the list's choice writes it whole (suite_install)
bool suite_left_out(const std::string& id);
void suite_set_left_out(const std::string& id, bool out);
// Replaces `exe` (default: the running one) by the release's; refused without a manifest whose signature was checked. The zip is
// read once: its size and sha256 checked on those bytes, the exe taken out of those bytes. Tests: `assets`, a folder holding the
// release's zip, read instead of GitHub (the only way a manifest read from a file is installed; the checks are the same).
SelfInstall self_install(const SelfCheck& c, const std::string& lang, sf6up::Progress* progress = nullptr,
                         const std::wstring& exe = L"", const std::wstring& assets = L"");
// The running exe's path; <exe>.old, left by a self-install, deleted (at start: the old process is gone by then, or next time)
std::wstring self_exe_path();
void self_cleanup();
// One line in the game folder's update.log ("overdrive manager: " first): what the window does that no install says (a wait)
void suite_log(const std::wstring& game_dir, const std::string& line);
// A line of an offer as the game's box writes it: "SF6 Color Mod 0.26.1 -> 0.26.2"
std::string suite_line_text(const SuiteLine& l, const std::string& lang);
// A failed install's sentence (SuiteInstall / SelfInstall fail + what) in a language: drawn in the language of the moment
std::string suite_fail_text(int fail, const std::string& what, const std::string& lang);
// One JSON line (--check-updates, --install-update)
std::string suite_check_json(const SuiteCheck& c);
std::string self_check_json(const SelfCheck& c);
std::string suite_install_json(const SuiteInstall& r);
