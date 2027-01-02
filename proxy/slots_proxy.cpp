// SF6 AMD AGS proxy: Costume Slots + Stage Slots
// ------------------------------------------------
// The game imports amd_ags_x64.dll from its own folder, so this DLL is mapped before any
// engine code runs: the right moment to rebuild the paks.
//
// DllMain: (1) stage_loader_run: stage pak, right above the mod paks (SEH-wrapped)
//          (2) costume_loader_run: costume pak, above the stage pak (SEH-wrapped)
//          (3) stage_slots_start: reserves a small block near the executable and starts the
//              watcher thread that hooks path_to_hash once a stage variant is selected
//          (4) if amd_ags_x64_chain.dll exists next to us, load it from a thread
// All AGS exports are forwarded to amd_ags_x64_real.dll via linker directives: no AGS code here.
//
// The same paks built outside the game: SF6 OVERDRIVE MANAGER (tools/sorter/pak_build.cpp) loads this DLL in a process of its
// own that exports SF6SlotsLoader_BuildHost. There DllMain does nothing at all, and SF6SlotsLoader_Build runs steps 1 and 2
// under the same lock, so that the game's next start finds the paks up to date. The game never exports that name.
//
// Built with SLOTS_NO_STAGES (build.bat costumes), the DLL is the costume loader alone: steps 1
// and 3 are left out, no hook, and its only imports are kernel32 and bcrypt (hashing for the
// "did the mods change" fingerprint). Anything else that wants this entry point goes through
// amd_ags_x64_chain.dll, which is loaded only if the file is there.
//
// Chaining another tool that also wants amd_ags_x64.dll (HARD READ, MatchScout, ...):
//   its  amd_ags_x64.dll  -> rename to  amd_ags_x64_chain.dll
//   the real AMD library  -> amd_ags_x64_real.dll   (both proxies forward to it)

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "ags_forwarders.h"
#include "build_progress.hpp"
#include "loader_core.hpp"
#ifndef SLOTS_NO_STAGES
#include "stage_loader.hpp"
#include "stage_log.hpp"
#include "stage_redirect.hpp"
#endif

// Tell loader_core that we are NOT the exe (suppress stdout output).
bool g_is_exe = false;

static const wchar_t* CHAIN_NAME = L"amd_ags_x64_chain.dll";

static wchar_t g_chain_path[MAX_PATH];
static wchar_t g_dll_dir[MAX_PATH];
#ifndef SLOTS_NO_STAGES
static std::vector<StageVariant> g_stage_variants;     // read by the watcher for the whole session

// For the native plugin (SF6_CostumeSlotsNative.dll, plugin/src/stages.cpp): the stage selection of a menu applied at once,
// when a battle, a training stage or a replay is set up (stage_redirect.hpp). Found with GetProcAddress; an older proxy
// without it leaves the plugin on state.json alone.
extern "C" __declspec(dllexport) int SF6StageSlots_Apply(const char* state_json) {
    __try { return stage_slots_apply(state_json); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

// A line of the plugin's in SF6_StageSlots.log, in order with the redirect's own lines (stage_redirect.hpp)
extern "C" __declspec(dllexport) void SF6StageSlots_Mark(const char* text) {
    __try { stage_slots_mark(text); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// The title screen's background chosen in the game, served at the next return to the title (stage_redirect.hpp)
extern "C" __declspec(dllexport) void SF6TitleSlots_Select(const char* choice) {
    __try { title_slots_select(choice); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// On "random": the next visit's background (the plugin, once the title screen has been left)
extern "C" __declspec(dllexport) int SF6TitleSlots_Next() {
    __try { return title_slots_next(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// On "random": another background for the next cycle of the visit on screen (the core's playlist)
extern "C" __declspec(dllexport) int SF6TitleSlots_Draw(const char* not_key, char* buf, int cap) {
    __try { return title_slots_draw(not_key, buf, cap); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// Random's selection, changed in the game (comma-separated keys)
extern "C" __declspec(dllexport) void SF6TitleSlots_Pool(const char* keys) {
    __try { title_slots_pool(keys); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// The background the title shows: "game" or a pack's key (the core's OVERDRIVE EDITION line follows it)
extern "C" __declspec(dllexport) int SF6TitleSlots_Shown(char* buf, int cap) {
    __try { return title_slots_shown(buf, cap); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// The UI packs' choices changed in the game (the plugin's editor, settings.json's "ui_choices" whole): served at once
extern "C" __declspec(dllexport) int SF6UISlots_Apply(const char* choices_json) {
    __try { return ui_slots_apply(choices_json); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// The battle HUD the next fight is loaded with, "" the game's own (the plugin's hud_mods.cpp, when the game asks for a fight's HUD)
extern "C" __declspec(dllexport) int SF6UISlots_Hud(const char* key) {
    __try { return ui_slots_hud(key); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// The textures served now that the engine holds otherwise, for the plugin's swap on screen (stage_redirect.hpp)
extern "C" __declspec(dllexport) int SF6UISlots_Overrides(char* buf, int cap) {
    __try { return ui_slots_overrides(buf, cap); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// The voice choices of reframework\sound_mods, "key\tfighter\tlang\tname\n" each (the plugin's voice_choice.cpp)
extern "C" __declspec(dllexport) int SF6VoiceSlots_List(char* buf, int cap) {
    __try { return voice_slots_list(buf, cap); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// The VFX slots of reframework\vfx_mods, "key\tfighter\tname\tcontainers\n" each (stages/loader/vfx_mods.hpp): same contract as SF6VoiceSlots_List
extern "C" __declspec(dllexport) int SF6VfxSlots_List(char* buf, int cap) {
    __try { return stage_loader_vfx_list(buf, cap); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// The slots made of a fighter's and a common one chosen together, "key\tfighter slot\tcommon slot\tcontainers\tshapes\n" (22/12)
extern "C" __declspec(dllexport) int SF6VfxSlots_Merged(char* buf, int cap) {
    __try { return stage_loader_vfx_list(buf, cap, true); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// The chosen voice slots' keys, comma-separated, the whole choice: served at once (stage_redirect.hpp)
extern "C" __declspec(dllexport) int SF6VoiceSlots_Apply(const char* keys) {
    __try { return voice_slots_apply(keys); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
#endif

// Appends one line to the loader log (same file as loader_core), so a chained module is visible
// in support logs. Runs on its own thread, after DllMain returned.
static void chain_log(const wchar_t* path, bool ok) {
    char log_path[MAX_PATH * 2];
    int n = WideCharToMultiByte(CP_UTF8, 0, g_dll_dir, -1, log_path, sizeof(log_path) - 32, nullptr, nullptr);
    if (n <= 0) return;
    strcat_s(log_path, sizeof(log_path), "\\SF6_CostumeLoader.log");
    FILE* f = nullptr;
    if (fopen_s(&f, log_path, "a") != 0 || !f) return;
    char mod[MAX_PATH * 2];
    if (WideCharToMultiByte(CP_UTF8, 0, path, -1, mod, sizeof(mod), nullptr, nullptr) <= 0) mod[0] = 0;
    fprintf(f, "  chain: %s %s\n", mod, ok ? "loaded" : "FAILED");
    fclose(f);
}

#ifndef SLOTS_NO_STAGES
static bool run_stage_loader() {   // false: it faulted
    __try {
        stage_loader_run(g_dll_dir, g_stage_variants);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        slog("stage loader: unexpected fault, stages left as they were");
        return false;
    }
}
#endif

// ---- The paks built outside the game (SF6 OVERDRIVE MANAGER) ----

// The process exports SF6SlotsLoader_BuildHost: it loaded this DLL only to build the paks (never the game)
static bool build_host() {
    return GetProcAddress(GetModuleHandleW(nullptr), "SF6SlotsLoader_BuildHost") != nullptr;
}

// progress(ctx, permille, phase): the whole build in per mille, never going back; phase 0 waits for a build of another process
// (a game being started), 1 the stage pass, 2 the costume pass
typedef void (*SF6SlotsBuildProgress)(void* ctx, int permille, int phase);
static SF6SlotsBuildProgress g_build_cb = nullptr;
static void* g_build_ctx = nullptr;
static int g_build_phase = 0, g_build_permille = 0;

// Where the build is, for the Manager's window (the step's name and how far in it): one small text file beside the loader's data,
// written whole under another name then renamed over the old one, so a reader never sees half of it. The Manager reads it only
// when its pid line is its own build child's. Nothing here can fail the build: no folder, no file, no report.
static void build_report_file(int phase, const char* step, unsigned long long done, unsigned long long total) {
    static std::wstring path, tmp;
    static bool tried = false, ok = false;
    static std::string last_step;
    static int last_phase = -2;
    static ULONGLONG last_at = 0;
    if (!tried) {
        tried = true;
        const std::wstring dir = std::wstring(g_dll_dir) + L"\\reframework\\data\\SF6_CostumeSlots_data";
        const DWORD a = GetFileAttributesW(dir.c_str());
        ok = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
        path = dir + L"\\build_progress.txt";
        tmp = path + L".tmp";
    }
    if (!ok) return;
    const ULONGLONG now = GetTickCount64();
    const bool changed = last_step != step || last_phase != phase;
    if (!changed && now - last_at < 120 && !(total && done + 1 >= total)) return;
    last_step = step;
    last_phase = phase;
    last_at = now;
    char text[256];
    const int n = _snprintf_s(text, sizeof text, _TRUNCATE, "v1\n%lu\n%d\n%s\n%llu\n%llu\n", GetCurrentProcessId(), phase, step, done, total);
    if (n <= 0) return;
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    const BOOL wrote = WriteFile(f, text, DWORD(n), &w, nullptr);
    CloseHandle(f);
    if (!wrote || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(tmp.c_str());
}

static void build_say(int permille, int phase) {
    if (phase != g_build_phase || permille > g_build_permille) {
        if (phase != g_build_phase) build_report_file(phase, "phase", 0, 0);
        g_build_phase = phase;
        if (permille > g_build_permille) g_build_permille = permille;
        if (g_build_cb) g_build_cb(g_build_ctx, g_build_permille, g_build_phase);
    }
}

// The steps the passes report (build_progress.hpp) placed in the whole: the stage pass 0-150, the costume pass 150-1000 (its
// steps by the share of a rebuild's time they take). A step of another name moves nothing.
static void build_step(void*, const char* step, unsigned long long done, unsigned long long total) {
    build_report_file(g_build_phase, step, done, total);
    struct Span { const char* step; int from, to; };
    static const Span stages[] = { {"stages.scan", 0, 60}, {"stages.variants", 60, 110}, {"pak.write", 110, 150} };
    static const Span outfits[] = {
        {"game files read", 150, 180}, {"outfits.scan", 180, 500}, {"mods scanned", 500, 500}, {"slots assigned", 500, 520},
        {"outfits.assemble", 520, 820}, {"files assembled", 820, 820}, {"slots checked", 820, 870},
        {"colour swatches made", 870, 900}, {"game outfits' swatches made", 900, 910}, {"pak.write", 910, 970},
        {"new pak written", 970, 970}, {"pak in place", 970, 990} };
    const Span* k = g_build_phase == 1 ? stages : g_build_phase == 2 ? outfits : nullptr;
    const size_t n = g_build_phase == 1 ? sizeof(stages) / sizeof(*stages) : sizeof(outfits) / sizeof(*outfits);
    for (size_t i = 0; k && i < n; ++i) {
        if (strcmp(step, k[i].step) != 0) continue;
        const int p = total ? k[i].from + int((k[i].to - k[i].from) * (double(done) / double(total))) : k[i].to;
        build_say(p, g_build_phase);
        return;
    }
}

// One line in SF6_CostumeLoader.log before the costume pass: a support log tells these runs from the game's
static void build_log_line() {
    char log_path[MAX_PATH * 2];
    int n = WideCharToMultiByte(CP_UTF8, 0, g_dll_dir, -1, log_path, sizeof(log_path) - 32, nullptr, nullptr);
    if (n <= 0) return;
    strcat_s(log_path, sizeof(log_path), "\\SF6_CostumeLoader.log");
    FILE* f = nullptr;
    if (fopen_s(&f, log_path, "a") != 0 || !f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "[%04d-%02d-%02d %02d:%02d:%02d] built outside the game (SF6SlotsLoader_Build, the Manager): the run below is not the game's start\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    fclose(f);
}

static int build_costumes() {
    __try {
        return costume_loader_run(g_dll_dir, nullptr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}

#ifndef SLOTS_NO_STAGES
// The title screen's "random": the stage pass draws the background at each start of the game, and builds the stage pak again
// whenever the draw differs from the last start's. A build made beforehand would only take a draw from Random's bag: the stage
// pass is left to the game.
static bool title_random_drawn() {
    const std::wstring dir(g_dll_dir);
    const DWORD a = GetFileAttributesW((dir + L"\\reframework\\title_mods").c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return false;
    HANDLE f = CreateFileW((dir + L"\\reframework\\data\\SF6_CostumeSlots_data\\settings.json").c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    std::string text;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (4 << 20)) {
        text.resize(size_t(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(f, &text[0], DWORD(text.size()), &got, nullptr)) got = 0;
        text.resize(got);
    }
    CloseHandle(f);
    const title_slots::Settings s = title_slots::parse_settings(text);
    return title_slots::detail::lower(title_slots::detail::trim(s.pack)) == "random";
}
#endif

// abi 1. Runs the passes of DllMain's steps 1 and 2 for the game folder this DLL sits in, under the lock DllMain takes (a game
// started meanwhile waits there, then finds the paks up to date; a game building now is waited for). Returns 0 when every pass
// ended well, else a sum of: 1 the stage pass wrote an ERROR line, 2 the costume pass failed, 4 a pass faulted (what was there
// is kept: the game builds at its start as before). -1: another abi, or a process that is no build host (DllMain has run).
extern "C" __declspec(dllexport) int SF6SlotsLoader_Build(int abi, SF6SlotsBuildProgress progress, void* ctx) {
    if (abi != 1 || !build_host() || !g_dll_dir[0]) return -1;
    g_build_cb = progress;
    g_build_ctx = ctx;
    g_build_phase = -1;
    g_build_permille = 0;
    build_progress::g_fn = build_step;
    HANDLE pak_lock = CreateMutexW(nullptr, FALSE, L"Local\\SF6_SlotsLoader_paks");
    if (pak_lock && WaitForSingleObject(pak_lock, 0) == WAIT_TIMEOUT) {
        build_say(0, 0);
        WaitForSingleObject(pak_lock, INFINITE);
    }
    int rc = 0;
#ifndef SLOTS_NO_STAGES
    build_say(0, 1);
    slog_open(g_dll_dir);
    slog("built outside the game (SF6SlotsLoader_Build): the game's next start reads what this pass leaves");
    if (title_random_drawn()) {
        slog("title_pack \"random\": the stage pass is left to the game's start, where the background is drawn");
    } else {
        if (!run_stage_loader()) rc |= 4;
        if (slog_errors()) rc |= 1;
    }
#endif
    build_say(150, 2);
    build_log_line();
    const int c = build_costumes();
    if (c == -2) rc |= 4;
    else if (c != 0) rc |= 2;
    if (pak_lock) { ReleaseMutex(pak_lock); CloseHandle(pak_lock); }
    build_say(1000, 2);
    {   // the report is the Manager's window's only: gone with the build
        const std::wstring f = std::wstring(g_dll_dir) + L"\\reframework\\data\\SF6_CostumeSlots_data\\build_progress.txt";
        DeleteFileW(f.c_str());
    }
    build_progress::g_fn = nullptr;
    g_build_cb = nullptr;
    return rc;
}

static DWORD WINAPI load_chain(LPVOID) {
    HMODULE h = LoadLibraryW(g_chain_path);
    chain_log(g_chain_path, h != nullptr);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);

        DWORD n = GetModuleFileNameW(module, g_dll_dir, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return TRUE;
        for (int i = (int)n - 1; i >= 0; --i) {
            if (g_dll_dir[i] == L'\\' || g_dll_dir[i] == L'/') { g_dll_dir[i] = 0; break; }
        }
        // A program that loads this DLL only to build the paks (SF6SlotsLoader_Build): nothing more here, nothing in the game
        if (build_host()) return TRUE;

        // ---- One process at a time builds the paks. A game started again while the first one was
        // still building (a minute without a window) numbered its paks above the unfinished one:
        // 003 and 004 with no 001, which the game does not read (03/10). The second waits here,
        // then finds everything up to date. A lock left by a killed process is taken over. ----
        HANDLE pak_lock = CreateMutexW(nullptr, FALSE, L"Local\\SF6_SlotsLoader_paks");
        bool lock_timed_out = false;
        if (pak_lock) lock_timed_out = WaitForSingleObject(pak_lock, 10 * 60 * 1000) == WAIT_TIMEOUT;

#ifndef SLOTS_NO_STAGES
        // ---- Stage slots: stage pak first (it sits below the costume pak) ----
        slog_open(g_dll_dir);
        run_stage_loader();
        title_slots_set(stage_loader_titles());
        ui_slots_set(stage_loader_ui());
        voice_slots_set(stage_loader_voice());
#endif

        // ---- Costume loader: synchronous, SEH-wrapped. Never crash the game. ----
        __try {
            // (emptied files in the archive caches: never a build without the lock, the other build may be emptying them)
            if (!(lock_timed_out && costume_loader_skip_unlocked(g_dll_dir))) costume_loader_run(g_dll_dir, nullptr);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            // Silently swallow: the log file (if opened) holds the diagnostics.
        }
        if (pak_lock) { if (!lock_timed_out) ReleaseMutex(pak_lock); CloseHandle(pak_lock); }

#ifndef SLOTS_NO_STAGES
        // ---- Stage slots: watcher thread only, nothing is hooked from DllMain. It must start
        // here: the block near the executable it reserves is not free any more later on. ----
        stage_slots_start(g_dll_dir, &g_stage_variants);
#endif

        // ---- Optional chained proxy, opt-in by file presence, off the loader lock ----
        wcscpy_s(g_chain_path, MAX_PATH, g_dll_dir);
        wcscat_s(g_chain_path, MAX_PATH, L"\\");
        wcscat_s(g_chain_path, MAX_PATH, CHAIN_NAME);
        if (GetFileAttributesW(g_chain_path) != INVALID_FILE_ATTRIBUTES) {
            HANDLE t = CreateThread(nullptr, 0, load_chain, nullptr, 0, nullptr);
            if (t) CloseHandle(t);
        }
    }
    return TRUE;
}
