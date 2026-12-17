// SF6_SlotsClean.exe: removes what the Slots Loader made at runtime in the game folder, and nothing else.
//
//   SF6_SlotsClean.exe [game folder] [--dry-run]
//
// The loader writes its patch paks (re_chunk_000.pak.patch_NNN.pak holding its costume or stage marker; the stage pak also
// holds the title screen packs and the UI packs) and a few state files when the game starts. They stay when the loader's package is turned off in
// Fluffy Mod Manager (nothing runs to remove them), and Fluffy's re-read of the game archives after a
// game update records them as game files. Run this BEFORE that re-read: it takes the loader's paks and
// state out of the way and touches nothing of the user's (costume_mods, other mods' data, Fluffy's files).
//
// The game reads the patch paks as an unbroken row from patch_001 (a gap gives a black screen, see the
// launch mutex in proxy/slots_proxy.cpp). So a pak of ours is deleted only when no pak that is not ours
// has a higher number; otherwise it is replaced in place by a pak holding only the marker (same name):
// the row stays unbroken, nothing of ours is loaded, and the loader finds it again as its own.
//
// Archives the SF6 OVERDRIVE Manager installed are emptied on the disk once the costume pak holds their files (the pak is then the
// only copy: SF6_Costumes_Data\hollow_archives.txt, overdrive_installed.json). Deleting the costume pak or its list would lose
// them: this tool lists them and asks first (type YES, or give --delete-hollow-archives); dry runs only list them.
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "pak.hpp"
#include "slots_clean_core.hpp"   // the steps, shared with SF6 OVERDRIVE MANAGER's Uninstall (tools/sorter/uninstall.cpp)

using slots_clean::PatchPak;
using slots_clean::file_exists;
using slots_clean::dir_exists;

static const char* GAME_EXE = "StreetFighter6.exe";

static bool eq_nocase(const char* a, const char* b) { return _stricmp(a, b) == 0; }

// True while a Street Fighter 6 process exists. SF6_SLOTSCLEAN_FAKE_RUNNING=1 simulates one (tests).
static bool game_running() {
    char env[8];
    if (GetEnvironmentVariableA("SF6_SLOTSCLEAN_FAKE_RUNNING", env, sizeof(env)) && env[0] == '1') return true;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32 pe; pe.dwSize = sizeof(pe);
    bool found = false;
    for (BOOL ok = Process32First(snap, &pe); ok && !found; ok = Process32Next(snap, &pe))
        found = eq_nocase(pe.szExeFile, GAME_EXE);
    CloseHandle(snap);
    return found;
}

// Started by a double-click: the console belongs to this process alone and closes when it exits.
static bool own_console() {
    DWORD pids[4];
    return GetConsoleProcessList(pids, 4) <= 1;
}

static int finish(int code, bool wait) {
    if (wait) { printf("\nPress Enter to close..."); fflush(stdout); getchar(); }
    return code;
}

static std::string exe_folder() {
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string s(buf, n);
    size_t sl = s.find_last_of("\\/");
    return sl == std::string::npos ? "." : s.substr(0, sl);
}

int main(int argc, char** argv) {
    const bool wait = own_console();
    bool dry = false, confirmed = false;
    std::string game;
    for (int i = 1; i < argc; i++) {
        if (eq_nocase(argv[i], "--dry-run")) dry = true;
        else if (eq_nocase(argv[i], "--delete-hollow-archives")) confirmed = true;
        else if (argv[i][0] == '-') {
            printf("Unknown option %s\nUsage: SF6_SlotsClean.exe [game folder] [--dry-run] [--delete-hollow-archives]\n", argv[i]);
            return finish(2, wait);
        } else game = argv[i];
    }
    if (game.empty()) game = exe_folder();
    while (game.size() > 3 && (game.back() == '\\' || game.back() == '/')) game.pop_back();

    printf("SF6 Slots Clean%s\nGame folder: %s\n\n", dry ? " (dry run: nothing is changed)" : "", game.c_str());
    if (!dir_exists(game) || !file_exists(game + "\\re_chunk_000.pak")) {
        printf("ERROR: this is not the Street Fighter 6 folder (no re_chunk_000.pak). Put SF6_SlotsClean.exe there,\n"
               "or give the folder as the first argument.\n");
        return finish(1, wait);
    }
    if (game_running()) {
        printf("ERROR: %s is running. Close the game (check the Task Manager), then run this again.\n", GAME_EXE);
        return finish(1, wait);
    }

    int errors = 0, deleted = 0, replaced = 0, kept = 0, state_removed = 0;

    // ---- 0. Installed archives that exist only in the costume pak ----
    const std::vector<std::string> hollow_archives = slots_clean::hollow_installed_archives(game, game + "\\reframework\\data\\SF6_Costumes_Data");
    if (!hollow_archives.empty()) {
        printf("WARNING: %zu archive(s) installed by the SF6 OVERDRIVE Manager are emptied on the disk: their files now exist only in\n"
               "the loader's costume pak (SF6_Costumes_Data\\hollow_archives.txt). Deleting that pak loses them for good; the loader\n"
               "cannot rebuild them from reframework\\costume_mods, you would install each one again with the Manager:\n", hollow_archives.size());
        for (auto& a : hollow_archives) printf("  %s\n", a.c_str());
        if (dry) printf("(dry run: nothing is deleted)\n");
        else if (!confirmed) {
            printf("\nType YES (capitals) and press Enter to delete the pak anyway, anything else stops here and changes nothing: ");
            fflush(stdout);
            char ans[64] = {};
            if (!fgets(ans, sizeof(ans), stdin) || strncmp(ans, "YES", 3) != 0 || (ans[3] != '\n' && ans[3] != '\r' && ans[3] != 0)) {
                printf("\nStopped: nothing was changed.\n");
                return finish(3, wait);
            }
        }
        printf("\n");
    }

    // ---- 1. Patch paks of the loader, found by their marker, never by number ----
    auto paks = slots_clean::list_patch_paks(game);
    const int top_foreign = slots_clean::top_foreign(paks);   // highest number of a pak that is not ours
    std::vector<std::string> our_names;
    printf("Patch paks:\n");
    for (auto& p : paks) {
        if (!slots_clean::is_ours(p)) {
            printf("  %s: not ours, left as it is\n", p.name.c_str());
            continue;
        }
        const char* what = p.kind == PatchPakKind::Costume ? "costume slots" : "stage slots (stages, title and UI packs)";
        our_names.push_back(p.name);
        const slots_clean::PakAction act = slots_clean::pak_action(p, top_foreign);
        DWORD err = 0;
        if (act == slots_clean::PakAction::Delete) {
            printf("  %s: %s pak, no pak of another mod above it -> %s\n", p.name.c_str(), what, dry ? "would delete" : "delete");
            if (dry) deleted++;
            else if (slots_clean::apply_pak_action(p, act, &err)) deleted++;
            else { printf("    ERROR: cannot delete it (error %lu)\n", err); errors++; }
        } else if (act == slots_clean::PakAction::KeepMarker) {
            printf("  %s: %s pak below a pak of another mod, already marker-only -> kept\n", p.name.c_str(), what);
            kept++;
        } else {
            printf("  %s: %s pak below a pak of another mod (patch_%03d) -> %s by a marker-only pak (keeps the row unbroken)\n",
                   p.name.c_str(), what, top_foreign, dry ? "would replace" : "replace");
            if (dry) { replaced++; continue; }
            if (slots_clean::apply_pak_action(p, act, &err)) replaced++;
            else { printf("    ERROR: cannot replace it (error %lu)\n", err); errors++; }
        }
    }
    if (our_names.empty()) printf("  no pak of the loader found\n");

    // ---- 2. Runtime state of the loaders (slots_clean::runtime_state_files). Shipped files (loader\), the mods' folders, the
    //      player's choices, logs and other data stay. Each registry is written again at the next start. ----
    printf("\nRuntime state:\n");
    for (auto& f : slots_clean::runtime_state_files(game)) {
        if (!file_exists(f)) continue;
        printf("  %s -> %s\n", f.c_str() + game.size() + 1, dry ? "would delete" : "delete");
        if (dry || DeleteFileA(f.c_str())) state_removed++;
        else { printf("    ERROR: cannot delete it (error %lu)\n", GetLastError()); errors++; }
    }
    if (!state_removed) printf("  none present\n");

    // ---- 3. Fluffy's ArchiveList.bin (read only) ----
    const std::string fluffy = slots_clean::fluffy_folder(game);
    printf("\nFluffy Mod Manager:\n");
    if (fluffy.empty()) {
        printf("  its folder is not known (no fluffy_location.txt): if you use Fluffy, let it re-read the game\n"
               "  archives after this clean-up.\n");
    } else {
        auto hits = archive_list_hits(fluffy + "\\Games\\SF6\\ArchiveList.bin", our_names);
        if (hits.empty()) {
            printf("  %s\\Games\\SF6\\ArchiveList.bin does not list the loader's paks.\n", fluffy.c_str());
        } else {
            printf("  NOTE: Fluffy recorded the slots' paks as game files (ArchiveList.bin lists:");
            for (auto& h : hits) printf(" %s", h.c_str());
            printf(").\n  After this clean-up Fluffy must re-read the game archives (Fluffy's files are not modified).\n");
        }
    }

    printf("\n%s: %d pak(s) %s, %d replaced by a marker-only pak, %d already marker-only, %d state file(s) %s, %d error(s).\n",
           dry ? "Dry run" : "Done", deleted, dry ? "to delete" : "deleted", replaced, kept, state_removed,
           dry ? "to delete" : "deleted", errors);
    if (!dry && !errors) {
        printf("Next: let Fluffy re-read the game archives if it asks, then launch the game: the loader rebuilds the\n"
               "slots from reframework\\costume_mods.\n");
        if (!hollow_archives.empty())
            printf("The %zu emptied archive(s) listed above cannot be rebuilt: install them again with the Manager.\n", hollow_archives.size());
    }
    return finish(errors ? 1 : 0, wait);
}
