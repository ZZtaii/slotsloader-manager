// SF6 OVERDRIVE MANAGER on this PC: its installed copy, its shortcuts, its start with Windows, one instance at a time.
//
// After INSTALL EVERYTHING the running exe copies itself to %LOCALAPPDATA%\Programs\SF6 OVERDRIVE Manager (per user, no admin,
// kept when the game is reinstalled) and puts a shortcut on the Desktop and in the Start menu; "Start with Windows" is a shortcut
// in the user's Startup folder that starts it with --tray (hidden near the clock). Nothing is written in the registry.
// Another copy started later (the download in Downloads) hands over to the installed one: it replaces it first when it is newer.
// Remove from this PC deletes the shortcuts, the Startup entry and the installed copy (the running copy itself once it has
// exited); the mods in the game folder are never touched.
//
// Tests: SF6_OVERDRIVE_PROFILE=<folder> puts the install folder, the Desktop, the Start menu and the Startup folder under that
// folder (LocalAppData\Programs\..., Desktop, StartMenu\Programs, Startup), and gives the instance its own mutex and window class:
// nothing is written into the user's profile, and a Manager the user runs is never found.
#pragma once

#include <string>

struct PcPaths {
    std::wstring install_dir, install_exe;      // ...\Programs\SF6 OVERDRIVE Manager\SF6_OVERDRIVE_Manager.exe
    std::wstring desktop_lnk, menu_lnk;         // the shortcuts that start it
    std::wstring startup_lnk;                   // Start with Windows (--tray)
};
PcPaths pc_paths();
bool pc_test_profile();                         // SF6_OVERDRIVE_PROFILE is set
bool pc_installed();                            // the installed copy is there
bool pc_running_installed();                    // the running exe is the installed copy
bool pc_startup_on();
bool pc_any();                                  // something to remove: the copy, a shortcut, the Startup entry

// The running exe copied over the installed one (unless it is that one; a running installed copy is renamed to .old first,
// deleted at its next start), then the Desktop and Start menu shortcuts made again
bool pc_install(std::string* why);
bool pc_set_startup(bool on, std::string* why);
// The shell reads the installed exe's and the shortcuts' icons again (it caches them by path, which a replaced exe keeps)
void refresh_shell_icons();

struct PcRemove {
    bool ok = false;
    bool deferred = false;                      // the running exe is the installed copy: deleted by a helper once this one exits
    unsigned long helper_pid = 0;               // that helper (tests wait for it)
    std::string why;
};
PcRemove pc_remove();
// A file or a folder deleted once this process has exited (a hidden helper waits for it): the running exe, which cannot delete
// itself. helper_pid: that helper (tests wait for it)
bool pc_delete_after_exit(const std::wstring& path, unsigned long* helper_pid, std::string* why);

// A version as `<exe> --version` answers it ("" when it does not start, or answers nothing in 10 s)
std::string exe_version(const std::wstring& exe);

// At start: another copy than the installed one hands over to it. Replaced first when this exe is newer. `args`: the command
// line given to the installed copy. Returns "none" (no installed copy, or this is it), "started" / "replaced" (it runs now: exit),
// or "failed: <why>" (go on with this copy). start_test: tests start it with --version instead and wait for its answer
// (*answer).
std::string pc_handoff(const std::wstring& args, bool start_test = false, std::string* answer = nullptr);

// One instance: true when this process is the first (it holds the mutex until pc_instance_release or its exit). The window class
// the first one's window registers (found by the next ones).
bool pc_instance_claim();
void pc_instance_release();
const wchar_t* pc_window_class();
// The next one: the first's window brought forward (out of the tray), the files given handed to it. False: no window found.
bool pc_instance_forward(const std::wstring& payload);
// WM_COPYDATA's dwData of that message
inline constexpr unsigned long kPcForward = 0x4F444D31;   // "ODM1"
