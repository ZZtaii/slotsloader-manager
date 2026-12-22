// SF6 Mod Suite updater: the in-game host. Compiled into the Native Core (sf6core_native.dll) and the Slots Loader's plugin
// (SF6_CostumeSlotsNative.dll); exactly one of them runs it per launch.
//
// Why those two: every package but the Slots Loader needs the Native Core, and the Slots Loader's plugin works without it. So whatever
// the player installed, one of them is there, and no package needs a new one. Which one: each exports sf6suite_updater_rank(); at its
// first frame each copy compares its rank with the other's (the newest updater code first, then the core) and only the highest runs.
// An older DLL without the export never runs it.
//
// Once per launch, off the game thread: a swap left half done is undone, the manifest of the latest release is read from GitHub
// (updater 11: its signature, manifest.json.sig, checked first: no valid signature = no manifest), the installed packages are compared
// with it (updater 10: and the packages new to the player the release offers, update_logic.hpp make_plan). Something newer: at the
// main menu (a screen held 5 s, no battle loaded, no message box of
// the game's up), the game's own Yes / No box offers it. Yes: download, checks, Smart App Control, swap, all off the game thread; then
// a box offers the restart (the game closed as by its close button, started again through Steam by cmd.exe). No: that release is never
// offered again. Once the game reaches the main menu, the old copies of the last update are deleted.
//
// Off: "check_for_updates": false in reframework/data/SF6_Update_data/state.json (nothing is fetched; a half-done swap is still undone
// and old copies still removed).
#pragma once

#include <cstdint>

namespace sf6up::host {

constexpr uint32_t kUpdaterVersion = 13;       // raise when the updater's behaviour changes: the newest copy runs
                                               // 13: another program's amd_ags_x64.dll kept as amd_ags_x64_chain.dll (swap_in)
                                               // 11: the manifest's signature checked (update_sign.hpp), older manifests refused
constexpr uint32_t kRoleCore = 2, kRolePlugin = 1;

struct HostInfo {
    uint32_t role = 0;                           // kRoleCore or kRolePlugin
    void (*log)(const char* line) = nullptr;     // the host's log (game thread)
    // The update box's Details key (T / pad Y), when the host has a changelog page (the Native Core's News tab); all or none.
    // notes: any thread, the latest release's manifest text (its "notes"), once its signature is checked and the manifest read
    // (updater 11: never a manifest the check refused); the others on the game thread.
    void (*notes)(const char* manifest) = nullptr;
    bool (*details_open)(const char* version) = nullptr;   // the page for that release; false: not opened
    bool (*details_busy)() = nullptr;                      // asked or up
    bool (*details_shown)() = nullptr;                     // up
    void (*details_give_up)() = nullptr;                   // it never came up
    bool (*details_key)() = nullptr;                       // T or the pad's top button held
    bool (*text_guid)(const char* utf8, unsigned char out16[16]) = nullptr;   // a GUID text of the game's message tables
};
// From reframework_plugin_initialize, once REFramework's API is initialised
void init(const HostInfo& info);
// From the host's frame callback (LateUpdateBehavior, game thread), while the game is not closing
void frame();

}  // namespace sf6up::host

// The rank of this copy: (kUpdaterVersion << 8) | role, 0 before init
extern "C" __declspec(dllexport) uint32_t sf6suite_updater_rank(void);
