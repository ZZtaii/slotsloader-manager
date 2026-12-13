// SF6 OVERDRIVE MANAGER -- the Slots Loader's paks built by the Manager (Wael 06/12: "install the files for real so the game always
// starts fast, even after new mods"), right after an install or an update of the suite and after mods are put in place, so that
// the game's next start finds them up to date ("Up to date" in SF6_CostumeLoader.log, "up to date" in SF6_StageSlots.log)
// instead of building them while it boots, its window seemingly frozen.
//
// The build is the installed loader's own code, never a copy compiled in here: this exe starts itself again with
// --pak-build-child, that process loads <game>\amd_ags_x64.dll and calls its export SF6SlotsLoader_Build, which runs the passes
// DllMain runs at the game's start (stage pak, then costume pak) under the same lock (Local\SF6_SlotsLoader_paks). This exe
// exports SF6SlotsLoader_BuildHost: the DLL's DllMain does nothing in it. A game started during a build waits at that lock, then
// finds the paks up to date. The child prints "progress <per mille> <phase>" lines and "result <code>" (pak_build.cpp).
//
// Nothing is built: without a game folder; for the Slotsloader Manager's install (Manager mode: its own); without a Slots Loader
// that has the export (none, an older one, another program's amd_ags_x64.dll: the game builds at its start as before); with too
// little free space on the game's drive. The game running: the build waits for it to close. A build that fails leaves what is
// there: the game builds at its start as before; update.log says why ("overdrive manager: paks: ...").
#pragma once

#include <cstdint>
#include <string>

// What the window shows of it (the Home's line and the footer's)
struct PakBuildView {
    enum State {
        Idle,       // nothing asked, or nothing to do (no loader that builds here, Manager mode): nothing said
        Waiting,    // asked while the game runs: it starts once the game is closed
        Building,   // permille: the whole build, as the loader counts it
        Done,       // the paks are what the game's next start would build: it starts without building
        Failed,     // the game builds at its start as before (update.log: why)
        NoSpace     // need_gb: what the game's drive should have free
    } state = Idle;
    int permille = 0;
    int need_gb = 0;
    // Building: what the loader says it is doing (its progress file, read while the build child runs); step 0 = nothing said
    // (an older loader, no file, a stale one): the percentage alone, as before
    enum Step { None, Stages, ReadGame, Scan, Assign, Assemble, Check, Swatches, WritePak };
    int step = None;
    uint64_t step_done = 0, step_total = 0;   // Scan: the archives done of the total
};

// Why no build runs for that game folder (the log's words, English), "" when one can run. need / have: the bytes a build needs
// free on the game's drive and the bytes free there (when looked at)
std::string pak_build_gate(const std::wstring& game_dir, uint64_t* need = nullptr, uint64_t* have = nullptr);

// The window: a build asked (why: for update.log). It runs on a thread of its own, after the game is closed when it runs; asked
// again while one runs, one more follows it. hwnd is redrawn as it goes.
void pak_build_request(void* hwnd, const std::wstring& game_dir, const char* why);
PakBuildView pak_build_view();
// The window closes: a wait for the game ends (a build already running finishes in its own process)
void pak_build_stop();

// --pak-build --game <folder> (no window): the same, one line per step ("progress <per mille> <phase>", "waiting"), then one JSON
// line. running: -1 the game's process looked at, 0 / 1 as if it were not / were running (tests). Returns the exit code.
int pak_build_cli(const std::wstring& game_dir, int running, void (*out)(const std::string&));
// --pak-build-child --game <folder>: the process that loads the game's amd_ags_x64.dll and builds; its lines on `out` (a handle)
int pak_build_child(const std::wstring& game_dir, void* out);
// The loader's progress file of a build whose child has this pid -> the step it says (PakBuildView::Step, 0 = none valid)
int pak_build_read_step(const std::wstring& game_dir, unsigned long child_pid, uint64_t* done, uint64_t* total);
