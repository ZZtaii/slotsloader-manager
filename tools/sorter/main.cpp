// SF6 OVERDRIVE MANAGER (SF6_OVERDRIVE_Manager.exe, the SF6 Mod Sorter before 2.0.0) -- installs and updates SF6 OVERDRIVE
// EDITION (REFramework and the suite's packages: the Home page), and takes any downloaded mod: it says what the mod is and copies
// it into the right folder of the game. Its file may still be named SF6_ModSorter.exe (a Mod Sorter that updated itself into it).
//
//   SF6_ModSorter.exe                        the window (its Home page; the To install page when files are dropped on its icon)
//   SF6_ModSorter.exe --classify <path>...   no window: one JSON line per path (category, character, reason, destination...)
//   SF6_ModSorter.exe --shot <out.png> [--items <path>...] [--lang <code>] [--select N] [--install]
//                     [--nsfw N] [--replace N] [--size WxH] [--page installed|options|crash|more|help|support|uninstall|hitboxes]
//                     [--lang-step N] [--hb-row N]
//                     [--category N] [--running 0|1|2]
//                     [--move] [--maximized] [--update check|checking|installing|install|downloading|self-downloading]
//                     [--manifest <file>] [--home choose] [--choose all|<id>,<id>...] [--wait-game] [--ref-question]
//                     [--uninstall-rows <rows>] [--uninstall-step N] [--uninstall-panel progress|result|steam|manager] [--uninstall-remove-ref]
//                                            renders the window offscreen at 100 % into a PNG and exits: no window, no focus
//                                            (--page installed: the Installed tab, --category N its selected category;
//                                            --page options: the Options tab, --lang-step N its Language row pressed N
//                                            times to the right (N < 0: to the left), remembered as in the window;
//                                            --running: as if the game were not running, running, or being started;
//                                            --move: N pressed on the selected picture of the Installed tab first (it moves
//                                            the mod, test folders only); --maximized: the header as in a maximised window;
//                                            --update: the Options tab's update rows after the look at the latest release,
//                                            as if looking, as if installing, after the suite's install (test folders
//                                            only), or 42 % into a download (the suite's, the sorter's own);
//                                            --select 1 selects the sorter's row, 2 the suite's; --manifest: the release's
//                                            manifest from a file; --page home (the default without --items) / sort: the
//                                            Home / To install tab; --home choose: the Home's list of mods, --choose its
//                                            choice (ids, "reframework" for REFramework), --select N its row; --update on
//                                            the Home: its states, "install" (with --assets) installing the Home's choice;
//                                            --wait-game: the install asked while the game runs, waiting for it to close;
//                                            --ref-question: the install's REFramework question (a dinput8.dll there that
//                                            is not the release's, --update check --manifest --assets);
//                                            --page uninstall: More > Uninstall, --uninstall-rows its rows ticked
//                                            (suite,manager,mods,everything,steam-on,steam-off), --select N its row,
//                                            --uninstall-step N its questions (never the run), --uninstall-panel its
//                                            panels: progress as at 37 of 120, else the run made in line on the test folder
//                                            only with SF6_MANAGER_FAKE_BIN and SF6_MANAGER_FAKE_STEAM set;
//                                            --page hitboxes: More > Hitbox Colours, --select N its box kind (the list's
//                                            row), --hb-row N the keys in its panel on row N (0 Hue, 1 Saturation,
//                                            2 Brightness, 3 Fill Opacity, 4 Outline Thickness, 5 Reset; 6: the Reset All
//                                            question))
//   SF6_ModSorter.exe --check-updates [--game <folder>] [--manifest <file>]
//                                            no window: the suite's packages in the game folder against GitHub's latest
//                                            release, one JSON line (state, latest, lines old -> new), then one for the
//                                            sorter itself (sorter, current, latest)
//   SF6_ModSorter.exe --install-update --game <folder> [--choose all|<id>,<id>...] [--manifest <file> --assets <folder>]
//                                            tests: the same, then what is offered is installed (refused while the game runs);
//                                            --choose: the Home's install instead (the chosen packages the folder lacks, with
//                                            what they need, REFramework for "reframework" where there is no dinput8.dll, and
//                                            the updates); --assets: the zips read from that folder (a manifest from a file is
//                                            installed only so). Then one JSON line of the result.
//                                            --reframework ask|replace|keep (with --choose): a dinput8.dll already there is compared
//                                            with the release's first, one JSON line (suite_reframework_compare); "ask" stops there
//                                            when they differ (the window's question), "replace" installs the release's over it (the
//                                            player's kept as dinput8.dll.before_overdrive), "keep" leaves it (without the flag: kept,
//                                            nothing compared)
//   SF6_ModSorter.exe --install-self --manifest <file> --assets <folder>
//                                            tests, on a COPY of the exe: the sorter's own update from a manifest file and
//                                            a folder holding the zip it names; the copy replaces itself (not started again)
//   SF6_ModSorter.exe --version              no window: the sorter's version, one line
//   SF6_ModSorter.exe --pak-build --game <folder> [--running 0|1]
//                                            no window: the Slots Loader's paks of that game folder built now, as the window
//                                            builds them after an install or mods put in place (pak_build.hpp): "progress
//                                            <per mille> <phase>" lines, then one JSON line. Never without --game
//   SF6_ModSorter.exe --pak-build-child --game <folder>
//                                            the process --pak-build and the window start: it loads the game's
//                                            amd_ags_x64.dll and builds (pak_build.hpp)
//   SF6_ModSorter.exe --tray                 the window starts hidden, its icon near the clock (Start with Windows' shortcut)
//   SF6_ModSorter.exe --pc-install [--startup on|off] | --pc-startup on|off | --pc-remove | --pc-handoff
//                                            tests of this_pc.hpp, refused without SF6_OVERDRIVE_PROFILE=<test folder>: the copy
//                                            on this PC and its shortcuts, Start with Windows, Remove from this PC, the start's
//                                            hand-over to the installed copy (started with --version). One JSON line
//   SF6_ModSorter.exe --instance-test hold|probe
//                                            tests: one instance (hold: the first, waits for the next one's message; probe: the
//                                            next one, hands "show" and a path over)
//   SF6_ModSorter.exe --tray-test            the icon near the clock added and removed at once ({"tray": true})
//   SF6_ModSorter.exe --manifest <file> --assets <folder>
//                                            tests, on a COPY of the exe: the window, the release read from that file; the
//                                            sorter's own update is then installed from the folder (F on its row) and the
//                                            copy starts again; the suite's packages are never installed from a file
//   --game <folder>                          the game folder for this run (tests); otherwise the remembered one, the exe's own
//                                            folder or Steam's
//   --lang <code>                            the language: en fr ja zh-Hans it de es es-419 ru pl pt ko zh-Hant ar
//                                            (default: the one chosen on the Options tab, else Windows' display
//                                            language, English when it is none of them)
//   --list <archive>                         tests: the names the archive holds, one per line
//   --unpack <archive> <folder>              tests: unpacks every entry (common/archive.cpp), nothing is run
//   --classify ... --verbose                 tests: each line also has the costume loader's own log lines
//   --place-test <archive>... --game <folder> [--nsfw 1] [--replace 1] [--keep-pak on|off]
//                                            tests: each item classified and placed by the install's own code (an archive of
//                                            costume_mods[_nsfw] is recorded in overdrive_installed.json, keep_pak.hpp); one line each
//   --keep-existing | --keep-existing-count --game <folder>
//                                            tests: the Options page's "keep the mods already in the folders only in the pak" without
//                                            the window (keep_pak_existing): records them (or only counts them); prints "keep_existing <n>"
//   --move-nsfw <mod> --game <folder>        tests: the Installed page's N without the window: <mod> (a mod of the game
//                                            folder's costume_mods or costume_mods_nsfw) moved into the other one; one line
//   --lost-list --game <folder>              tests: the mods the Home / Installed red line names (overdrive_needs_reinstall.json entries with
//                                            "gone": true), one JSON line {"lost":[{"name","archive","mod"}...]}; the name as the line says it
//                                            (the json's "name", else the file name cleaned as the Installed page does)
//   --reinstall-lost <archive> <file> --game <folder> [--yes]
//                                            tests: the red line's Reinstall without the window, <archive> as in the json ("costume_mods/Ryu/x.zip"),
//                                            <file> the one picked. One JSON line {"verdict":"same|differs|unknown","asked":b,"placed":b,
//                                            "record_updated":b,"error":"..."}: the file's sha256 against overdrive_installed.json; "differs"
//                                            without --yes = the window would ask (Yes / No): "asked" true, nothing placed. Placed = copied over
//                                            the archive and recorded again (keep_pak_lost_place). The pak rebuild the window asks after it
//                                            (pak_build_request) is not run here
//   --crash-report [--game <folder>] [--out <folder>] [--dump 0|1]
//                                            no window: the Options tab's Crash report (crash_report.hpp), the zip into
//                                            --out (else the Desktop), one JSON line; nothing is written in the game folder
//   --cover <picture> <x> <y> <side> <series folder>
//                                            tests: the crop tool's save without the window (cover.png and the original kept)
//   --crop <series>, --edit <name>, --series N <series>
//                                            tests, with --shot or the window (--page installed --category 6 for the music):
//                                            the crop tool open on a series of music_mods, a new series' name being typed,
//                                            music track N of --items put in that series; --select N on the Installed tab's
//                                            music is its row N, on the Options tab its row N (3: the crash report)
//   --help-wait S, --hint-layout <KLID>      tests, with --shot (--page help): the guide's pictures waited for up to S seconds (they come from the
//                                            site); the key hints drawn as that keyboard layout shows them (00000409 US, 0000040C AZERTY)
//   --key-selftest                           the scan code -> key label mapping on the US and the French AZERTY layouts (keylabel.hpp), offline
//   --uninstall <game folder> [--suite] [--mods] [--everything] [--manager] [--keep-reframework|--remove-reframework]
//               [--uninstall-hollow-ok] [--verify-steam] [--running 0|1]
//                                            no window: the Uninstall page (uninstall.hpp) on that folder (REQUIRED: never a folder
//                                            found otherwise), its rows: --suite SF6 OVERDRIVE EDITION (then one of the REFramework
//                                            flags is required), --mods every mod folder into the Recycle Bin, --everything both and the
//                                            suite's data, --manager SF6 OVERDRIVE MANAGER off this PC (pc_remove, last; only with
//                                            SF6_OVERDRIVE_PROFILE: a test profile). --keep-data / --delete-data: --suite / --everything.
//                                            One JSON line of what was removed, recycled, kept and what failed.
//                                            --uninstall-hollow-ok: the dialog's "Uninstall anyway" (archives only in the costume pak);
//                                            --verify-steam: then Steam's check of the game files (with --suite, not when refused);
//                                            tests: SF6_MANAGER_FAKE_BIN for the Recycle Bin, SF6_MODSORTER_SETTINGS for uninstall.log,
//                                            SF6_MANAGER_FAKE_STEAM=<file> for Steam (the address appended there, Steam never asked)
//   --uninstall-scan <game folder>           no window: what the Uninstall's dialogs are made of (uninstall_scan), one JSON line
//   --hitbox-colours --game <folder> [--hb-set <kind> <RRGGBB> <alpha>]... [--hb-line <kind> <pixels>]... [--hb-reset <kind>|all]...
//                                            tests: More > Hitbox Colours without the window (hitbox_colours.hpp), on the folder
//                                            given only: the Training Lab's "box_colours" read, each --hb-set / --hb-line /
//                                            --hb-reset applied in order and written (alpha 0-255, outline thickness 1-6 pixels;
//                                            kinds: box_colours.hpp), then one JSON line of
//                                            what the file gives now, with "save": ok | not_installed | not_settings | failed |
//                                            bad_argument ("none" when nothing was asked)
//
// See classify.cpp for what goes where, probes.hpp for the loaders' code it runs.

#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "archive.hpp"
#include "crash_report.hpp"
#include "guide_pics.hpp"
#include "hitbox_colours.hpp"
#include "keylabel.hpp"
#include "mod_remove.hpp"
#include "music.hpp"
#include "keep_pak.hpp"
#include "pak_build.hpp"
#include "pictures.hpp"
#include "sorter.hpp"
#include "suite_update.hpp"
#include "this_pc.hpp"
#include "ui.hpp"
#include "uninstall.hpp"
#include "version.hpp"

namespace {

HANDLE g_out = INVALID_HANDLE_VALUE;   // where --classify writes (the console or the pipe it was started with)

void out_line(const std::string& s) {
    if (g_out == INVALID_HANDLE_VALUE) return;
    const std::string l = s + "\n";
    DWORD w = 0;
    WriteFile(g_out, l.data(), (DWORD)l.size(), &w, nullptr);
}

void open_output() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE &&
        DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &g_out, 0, FALSE, DUPLICATE_SAME_ACCESS))
        return;
    // started from a console without a redirection: a GUI program has none of its own
    if (AttachConsole(ATTACH_PARENT_PROCESS))
        g_out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
}

// %TEMP%\SF6_ModSorter\<pid>: archives are unpacked there while they are read; removed at exit. Folders left by a sorter that
// is not running any more are removed too.
std::wstring make_work_dir() {
    wchar_t tmp[MAX_PATH + 1];
    const DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
    std::wstring base = (n > 0 ? std::wstring(tmp, n) : std::wstring(L".\\")) + L"SF6_ModSorter";
    CreateDirectoryW(base.c_str(), nullptr);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((base + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            const DWORD pid = wcstoul(fd.cFileName, nullptr, 10);
            if (!pid || pid == GetCurrentProcessId()) continue;
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            bool alive = false;
            if (p) {
                wchar_t img[MAX_PATH];
                DWORD len = MAX_PATH;
                // its exe: SF6_OVERDRIVE_Manager.exe, or SF6_ModSorter.exe (a Mod Sorter, or one that updated itself into the Manager)
                const std::wstring l = QueryFullProcessImageNameW(p, 0, img, &len) ? lower_w(std::wstring(img, len)) : std::wstring();
                alive = l.find(L"sf6_modsorter") != std::wstring::npos || l.find(L"sf6_overdrive_manager") != std::wstring::npos;
                CloseHandle(p);
            }
            if (!alive) delete_tree(base + L"\\" + fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    const std::wstring dir = base + L"\\" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring full_path(const std::wstring& p) {
    wchar_t buf[32768];
    const DWORD n = GetFullPathNameW(p.c_str(), 32768, buf, nullptr);
    return n > 0 && n < 32768 ? std::wstring(buf, n) : p;
}

// --move-nsfw: <game>\reframework\costume_mods[_nsfw]\[<folder>\]<name> moved into the other costume folder, as the
// Installed page's N does. One line, in English: "moved <where>" or "error: <why> [<where>]".
int move_nsfw(std::wstring game_dir, const std::wstring& path) {
    while (!game_dir.empty() && game_dir.back() == L'\\') game_dir.pop_back();
    const std::wstring base = lower_w(game_dir + L"\\reframework\\"), l = lower_w(path);
    const std::wstring pn = base + L"costume_mods_nsfw\\", pc = base + L"costume_mods\\";
    auto starts = [&](const std::wstring& pre) { return l.size() > pre.size() && l.compare(0, pre.size(), pre) == 0; };
    bool from_nsfw = false;
    std::wstring rest;
    if (starts(pn)) { from_nsfw = true; rest = path.substr(pn.size()); }
    else if (starts(pc)) rest = path.substr(pc.size());
    while (!rest.empty() && rest.back() == L'\\') rest.pop_back();
    const size_t s = rest.find(L'\\');
    if (game_dir.empty() || rest.empty() || (s != std::wstring::npos && rest.find(L'\\', s + 1) != std::wstring::npos)) {
        out_line("error: not <game>\\reframework\\costume_mods[_nsfw]\\[<folder>\\]<mod>");
        return 1;
    }
    const bool root = s == std::wstring::npos;
    const MoveResult r = move_costume_root(game_dir, from_nsfw, root ? std::wstring() : rest.substr(0, s), root ? rest : rest.substr(s + 1));
    out_line(r.ok ? "moved " + to_utf8(r.dest) : "error: " + tr_en(r.error) + " [" + to_utf8(r.dest) + "]");
    return r.ok ? 0 : 1;
}

// The tests of this_pc.hpp, never on the user's profile: refused without SF6_OVERDRIVE_PROFILE. One JSON line each.
int pc_test(int mode, const std::wstring& arg, const std::wstring& startup) {
    if (mode == 6) {   // the icon near the clock, added and removed at once
        const int r = run_tray_test();
        out_line(std::string("{\"tray\":") + (r == 0 ? "true" : "false") + "}");
        return r;
    }
    if (!pc_test_profile()) { out_line("error: the this-PC tests need SF6_OVERDRIVE_PROFILE=<test folder>"); return 2; }
    auto js = [](const std::wstring& w) {
        std::string o = "\"";
        for (char ch : to_utf8(w)) { if (ch == '"' || ch == '\\') o += '\\'; o += ch; }
        return o + "\"";
    };
    auto state = [&]() {
        const PcPaths p = pc_paths();
        auto there = [](const std::wstring& f) { return GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES ? "true" : "false"; };
        return std::string("\"exe\":") + js(p.install_exe) + ",\"installed\":" + there(p.install_exe) + ",\"desktop\":" + there(p.desktop_lnk) +
               ",\"menu\":" + there(p.menu_lnk) + ",\"startup\":" + there(p.startup_lnk) + ",\"startup_lnk\":" + js(p.startup_lnk) +
               ",\"desktop_lnk\":" + js(p.desktop_lnk);
    };
    std::string why;
    switch (mode) {
        case 1: {
            bool ok = pc_install(&why);
            if (ok && !startup.empty()) ok = pc_set_startup(startup == L"on", &why);
            out_line("{\"ok\":" + std::string(ok ? "true" : "false") + ",\"why\":" + js(from_utf8(why)) + "," + state() + "}");
            return ok ? 0 : 1;
        }
        case 2: {
            const bool ok = pc_set_startup(arg == L"on", &why);
            out_line("{\"ok\":" + std::string(ok ? "true" : "false") + ",\"why\":" + js(from_utf8(why)) + "," + state() + "}");
            return ok ? 0 : 1;
        }
        case 3: {
            const PcRemove r = pc_remove();
            out_line("{\"ok\":" + std::string(r.ok ? "true" : "false") + ",\"deferred\":" + (r.deferred ? "true" : "false") +
                     ",\"helper_pid\":" + std::to_string(r.helper_pid) + ",\"why\":" + js(from_utf8(r.why)) + "," + state() + "}");
            return r.ok ? 0 : 1;
        }
        case 4: {   // the start's hand-over, the installed copy started with --version (no window)
            std::string answer;
            const std::string h = pc_handoff(L"", true, &answer);
            while (!answer.empty() && (answer.back() == '\n' || answer.back() == '\r')) answer.pop_back();
            out_line("{\"handoff\":" + js(from_utf8(h)) + ",\"answer\":" + js(from_utf8(answer)) + ",\"this\":\"" + kSorterVersion + "\"," + state() + "}");
            return h.rfind("failed", 0) == 0 ? 1 : 0;
        }
        case 5: {   // one instance: "hold" is the first (its window waits for the next one's message), "probe" the next one
            if (arg == L"probe") {
                if (pc_instance_claim()) { out_line("alone"); pc_instance_release(); return 0; }
                out_line(pc_instance_forward(L"show\nC:\\probe\\a mod.zip") ? "forwarded" : "not forwarded");
                return 0;
            }
            if (!pc_instance_claim()) { out_line("busy"); return 1; }
            WNDCLASSEXW wc{sizeof wc};
            wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
                if (m == WM_COPYDATA) {
                    const COPYDATASTRUCT* cd = reinterpret_cast<const COPYDATASTRUCT*>(l);
                    if (cd && cd->dwData == kPcForward) {
                        std::wstring t(static_cast<const wchar_t*>(cd->lpData), cd->cbData / sizeof(wchar_t));
                        while (!t.empty() && t.back() == L'\0') t.pop_back();
                        for (auto& c : t) if (c == L'\n') c = L'|';
                        out_line("received: " + to_utf8(t));
                        PostQuitMessage(0);
                        return TRUE;
                    }
                }
                return DefWindowProcW(h, m, w, l);
            };
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = pc_window_class();
            RegisterClassExW(&wc);
            HWND w = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
            if (!w) { out_line("no window"); return 1; }
            out_line("ready");
            MSG msg;
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
            DestroyWindow(w);
            pc_instance_release();
            return 0;
        }
    }
    return 2;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args(argv + 1, argv + argc);
    LocalFree(argv);

    UiOptions o;
    std::wstring game, lang;
    bool classify_mode = false, game_given = false, verbose = false, move_mode = false;
    bool crash_mode = false, crash_dump = true, cover_mode = false, crash_send_too = false, list_music = false;
    std::wstring crash_out;
    std::vector<std::wstring> cover_args;
    int update_mode = 0;   // 1: --check-updates, 2: --install-update, 3: --install-self
    bool check_unasked = false;            // --unasked: --check-updates as the window's own look-up (the switches obeyed), not as F
    std::wstring suite_auto_arg, self_auto_arg;   // --suite-updates on|off, --self-updates on|off: the Options rows' switches, set first
    std::wstring ref_mode;   // --reframework ask|replace|keep
    std::vector<std::wstring> place_paths;   // --place-test <archive>...: each classified and placed (place.cpp), as the window's install does
    int keep_existing_mode = 0;   // 1: --keep-existing (record), 2: --keep-existing-count
    std::wstring keep_pak_arg;   // --keep-pak on|off: the setting (settings.ini; tests: SF6_MODSORTER_SETTINGS)
    bool lost_list = false, lost_yes = false;   // --lost-list, --yes
    std::wstring lost_archive, lost_file;       // --reinstall-lost <archive> <file>
    std::wstring rm_action;   // --remove-test <hold|hold+undo|hold+recycle|leftovers> <mod paths>... (mod_remove.hpp)
    std::vector<std::wstring> rm_paths;
    int pak_mode = 0;      // 1: --pak-build, 2: --pak-build-child (pak_build.hpp)
    bool key_test = false;     // --key-selftest: the scan code -> key label mapping on the US and AZERTY layouts (keylabel.hpp)
    bool guide_test = false;   // --guide-selftest: the Help pictures' integrity checks, offline (guide_pics.hpp)
    int pc_mode = 0;       // tests of this_pc.hpp: 1 --pc-install, 2 --pc-startup, 3 --pc-remove, 4 --pc-handoff, 5 --instance-test, 6 --tray-test
    std::wstring pc_arg, startup_arg;
    std::wstring move_path, choose;
    std::vector<std::wstring> classify_paths;
    int un_mode = 0;          // 1: --uninstall, 2: --uninstall-scan (uninstall.hpp)
    std::wstring un_dir;
    int un_ref = -1;                 // --remove-reframework 1 / --keep-reframework 0
    UninstallChoice un_choice;       // --suite, --mods, --everything
    bool un_manager = false;         // --manager
    bool un_hollow = false;          // --uninstall-hollow-ok
    bool un_steam = false;           // --verify-steam: Steam's check of the game files once the run is over
    bool hb_mode = false;            // --hitbox-colours (hitbox_colours.hpp)
    struct HbEdit { std::wstring kind, rgb, alpha; bool reset; std::wstring line; };
    std::vector<HbEdit> hb_edits;    // --hb-set <kind> <RRGGBB> <alpha>, --hb-line <kind> <pixels>, --hb-reset <kind>|all, in the order given
    for (size_t i = 0; i < args.size(); ++i) {
        const std::wstring& a = args[i];
        auto next = [&]() -> std::wstring { return i + 1 < args.size() ? args[++i] : std::wstring(); };
        auto is_flag = [&](size_t k) { return k < args.size() && args[k].size() > 2 && args[k][0] == L'-' && args[k][1] == L'-'; };
        if (a == L"--list") {   // tests: the names an archive holds (archive_list: its headers only)
            open_output();
            std::vector<std::wstring> names;
            const bool ok = archive_list(full_path(next()), names);
            for (auto& n : names) out_line(to_utf8(n));
            if (!ok) out_line("(not a readable archive)");
            return ok ? 0 : 1;
        } else if (a == L"--unpack") {   // tests: every entry of an archive into a folder, through the archive code
            open_output();
            const std::wstring arc = full_path(next()), dest = full_path(next());
            const ArchiveResult r = archive_extract(arc, dest, [](const std::wstring&) { return true; });
            out_line(r.ok ? "ok " + std::to_string(r.files_written) + " files" : "error: " + r.error);
            return r.ok ? 0 : 1;
        } else if (a == L"--classify") {
            classify_mode = true;
            while (i + 1 < args.size() && !is_flag(i + 1)) classify_paths.push_back(full_path(args[++i]));
        } else if (a == L"--move-nsfw") { move_mode = true; move_path = full_path(next()); }
        else if (a == L"--shot") o.shot = full_path(next());
        else if (a == L"--items") { while (i + 1 < args.size() && !is_flag(i + 1)) o.items.push_back(full_path(args[++i])); }
        else if (a == L"--lang") lang = next();
        else if (a == L"--select") o.select = _wtoi(next().c_str());
        else if (a == L"--install") o.install = true;
        else if (a == L"--move") o.move = true;
        else if (a == L"--maximized") o.maximized = true;
        else if (a == L"--tour") o.tour = _wtoi(next().c_str());
        else if (a == L"--verbose") verbose = true;
        else if (a == L"--nsfw") o.nsfw_yes.push_back(_wtoi(next().c_str()));
        else if (a == L"--replace") o.replace.push_back(_wtoi(next().c_str()));
        else if (a == L"--game") { const std::wstring g = next(); game = g == L"none" ? L"" : full_path(g); game_given = true; }   // none: as if there were no game folder (tests)
        else if (a == L"--page") {
            const std::wstring p = next();
            o.page = p == L"installed" ? 1 : p == L"options" ? 2 : p == L"crash" ? 3 : p == L"home" ? 4 : p == L"more" ? 5 : p == L"help" ? 6 : p == L"support" ? 7 : p == L"uninstall" ? 8 :
                     p == L"hitboxes" ? 9 : 0;
        }
        else if (a == L"--help-page") { o.help_page = next(); o.page = 6; }
        else if (a == L"--help-chapter") { o.help_chapter = next(); o.page = 6; }
        else if (a == L"--help-pad") o.help_ps = next() == L"ps" ? 1 : 0;
        else if (a == L"--help-scroll") o.help_scroll = (float)_wtof(next().c_str());
        else if (a == L"--help-focus") o.help_focus = _wtoi(next().c_str());
        else if (a == L"--help-zoom") o.help_zoom = _wtoi(next().c_str());
        else if (a == L"--help-wait") o.help_wait = (float)_wtof(next().c_str());
        else if (a == L"--hint-layout") o.hint_layout = next();
        else if (a == L"--key-selftest") key_test = true;
        else if (a == L"--home") { const std::wstring v = next(); o.home_list = v == L"choose"; o.home_news = v == L"news"; }
        else if (a == L"--drop-demo") o.drop_demo = true;
        else if (a == L"--inst-demo") o.inst_demo = next();
        else if (a == L"--more-msg") o.more_msg = next() == L"ok" ? 1 : 2;
        else if (a == L"--choose") { choose = next(); o.choose = choose; }
        else if (a == L"--wait-game") o.wait_game = true;
        else if (a == L"--tray") o.tray = true;
        else if (a == L"--pc-install") pc_mode = 1;
        else if (a == L"--startup") startup_arg = next();
        else if (a == L"--pc-startup") { pc_mode = 2; pc_arg = next(); }
        else if (a == L"--pc-remove") pc_mode = 3;
        else if (a == L"--pc-handoff") pc_mode = 4;
        else if (a == L"--instance-test") { pc_mode = 5; pc_arg = next(); }
        else if (a == L"--tray-test") pc_mode = 6;
        else if (a == L"--guide-selftest") guide_test = true;
        else if (a == L"--pak-build") pak_mode = 1;
        else if (a == L"--pak-build-child") pak_mode = 2;
        else if (a == L"--place-test") { while (i + 1 < args.size() && !is_flag(i + 1)) place_paths.push_back(full_path(args[++i])); }
        else if (a == L"--lost-list") lost_list = true;
        else if (a == L"--yes") lost_yes = true;
        else if (a == L"--reinstall-lost") { lost_archive = next(); lost_file = full_path(next()); }
        else if (a == L"--keep-pak") keep_pak_arg = next();
        else if (a == L"--keep-existing") keep_existing_mode = 1;
        else if (a == L"--keep-existing-count") keep_existing_mode = 2;
        else if (a == L"--remove-test") { rm_action = next(); while (i + 1 < args.size() && !is_flag(i + 1)) rm_paths.push_back(full_path(args[++i])); }
        else if (a == L"--uninstall" || a == L"--uninstall-scan") { un_mode = a == L"--uninstall" ? 1 : 2; if (!is_flag(i + 1)) un_dir = next(); }
        else if (a == L"--suite" || a == L"--keep-data") un_choice.suite = true;
        else if (a == L"--mods") un_choice.mods = true;
        else if (a == L"--everything" || a == L"--delete-data") un_choice.suite = un_choice.mods = un_choice.data = true;
        else if (a == L"--manager") un_manager = true;
        else if (a == L"--keep-reframework") un_ref = 0;
        else if (a == L"--remove-reframework") un_ref = 1;
        else if (a == L"--uninstall-hollow-ok") un_hollow = true;
        else if (a == L"--verify-steam") un_steam = true;
        else if (a == L"--hitbox-colours") hb_mode = true;
        else if (a == L"--hb-set") { HbEdit e{next(), L"", L"", false}; e.rgb = next(); e.alpha = next(); hb_edits.push_back(e); }
        else if (a == L"--hb-reset") hb_edits.push_back(HbEdit{next(), L"", L"", true});
        else if (a == L"--hb-line") { HbEdit e{next(), L"", L"", false}; e.line = next(); hb_edits.push_back(e); }
        else if (a == L"--hb-row") o.hb_row = _wtoi(next().c_str());
        else if (a == L"--category") o.category = _wtoi(next().c_str());
        else if (a == L"--lang-step") o.lang_step = _wtoi(next().c_str());
        else if (a == L"--check-updates") update_mode = 1;
        else if (a == L"--unasked") check_unasked = true;
        else if (a == L"--suite-updates") suite_auto_arg = next();
        else if (a == L"--self-updates") self_auto_arg = next();
        else if (a == L"--install-update") update_mode = 2;
        else if (a == L"--reframework") ref_mode = next();
        else if (a == L"--install-self") update_mode = 3;
        else if (a == L"--assets") o.assets = full_path(next());
        else if (a == L"--crop") o.crop = next();
        else if (a == L"--make-report") o.report_out = full_path(next());
        else if (a == L"--send") { o.send_after = true; crash_send_too = true; }
        else if (a == L"--marquee") o.marquee = _wtof(next().c_str());
        else if (a == L"--uninstall-step") o.un_step = _wtoi(next().c_str());
        else if (a == L"--uninstall-rows") o.un_rows = next();
        else if (a == L"--uninstall-panel") {
            const std::wstring v = next();
            o.un_panel = v == L"progress" ? 1 : v == L"result" ? 2 : v == L"steam" ? 3 : v == L"manager" ? 4 : 0;
        }
        else if (a == L"--uninstall-remove-ref") o.un_ref = true;
        else if (a == L"--ref-question") o.ref_question = true;
        else if (a == L"--edit") o.edit = next();
        else if (a == L"--series") { o.series.push_back(next()); o.series.push_back(next()); }
        else if (a == L"--crash-report") crash_mode = true;
        else if (a == L"--list-music") list_music = true;
        else if (a == L"--out") crash_out = full_path(next());
        else if (a == L"--dump") crash_dump = next() != L"0";
        else if (a == L"--cover") {   // tests: <picture> <x> <y> <side> <series folder>: the crop tool's save, without the window
            cover_mode = true;
            for (int k = 0; k < 5; ++k) cover_args.push_back(next());
        }
        else if (a == L"--version") { open_output(); out_line(kSorterVersion); return 0; }
        else if (a == L"--manifest") o.manifest = full_path(next());
        else if (a == L"--update") {
            const std::wstring u = next();
            o.update = u == L"check" ? 1 : u == L"checking" ? 2 : u == L"installing" ? 3 : u == L"install" ? 4 :
                       u == L"downloading" ? 5 : u == L"self-downloading" ? 6 : 0;
        }
        else if (a == L"--running") { const int v = _wtoi(next().c_str()); o.running = v < 0 ? 0 : v > 2 ? 2 : v; }
        else if (a == L"--size") {
            const std::wstring s = next();
            const size_t x = s.find_first_of(L"xX");
            if (x != std::wstring::npos) { o.width = (float)_wtof(s.substr(0, x).c_str()); o.height = (float)_wtof(s.substr(x + 1).c_str()); }
            if (o.width < 900) o.width = 900;
            if (o.height < 580) o.height = 580;
        } else if (!a.empty() && a[0] != L'-') o.items.push_back(full_path(a));   // dropped on the exe's icon
    }

    // --lang, else the language chosen on the Options tab, else Windows' display language
    if ((lang.empty() || !set_language(to_utf8(lang))) && !set_language(settings_language()))
        set_language_index(language_from_windows(GetUserDefaultUILanguage()));

    // The loaders' code prints its log lines with printf: they go nowhere (each probe keeps its own)
    open_output();
    FILE* nul = nullptr;
    _wfreopen_s(&nul, L"NUL", L"w", stdout);

    // The paks built (pak_build.hpp): only for the folder given, never for the game folder found otherwise
    if (pak_mode) {
        int r = 2;
        if (!game_given) out_line("error: --pak-build needs --game <folder>");
        else r = pak_mode == 2 ? pak_build_child(game, g_out) : pak_build_cli(game, o.running, out_line);
        if (g_out != INVALID_HANDLE_VALUE) CloseHandle(g_out);
        CoUninitialize();
        return r;
    }

    // More > Hitbox Colours without the window (hitbox_colours.hpp): the folder given only, never one found otherwise
    if (hb_mode) {
        int r = 2;
        if (!game_given || game.empty()) out_line("error: --hitbox-colours needs --game <folder>");
        else {
            HbFile f = hb_load(game);
            const char* save = "none";
            bool bad = false;
            for (const HbEdit& e : hb_edits) {
                const std::string kind = to_utf8(e.kind);
                int k = -1;
                for (int i = 0; i < bc::kCount; ++i) if (kind == bc::kKinds[i].name) k = i;
                if (e.reset && kind == "all") { f.table = bc::Table(); continue; }
                uint32_t rgb = 0, alpha = 0, line = 0;
                if (k < 0) { bad = true; break; }
                if (e.reset) { f.table.c[k] = bc::Colour{bc::kKinds[k].rgb, bc::kKinds[k].alpha, 0}; continue; }
                if (!e.line.empty()) {   // --hb-line: the thickness alone (the display's own thickness: none of its own kept, as the page does)
                    if (!bc::parse_line(to_utf8(e.line), line)) { bad = true; break; }
                    f.table.c[k].line = hb_line_value(f, (int)line);
                    continue;
                }
                if (!bc::parse_rgb(to_utf8(e.rgb), rgb) || !bc::parse_alpha(to_utf8(e.alpha), alpha)) { bad = true; break; }
                f.table.c[k].rgb = rgb;   // --hb-set: the colour and the alpha, the thickness kept
                f.table.c[k].alpha = alpha;
            }
            unsigned long err = 0;
            if (bad) save = "bad_argument";
            else if (!hb_edits.empty()) {
                const HbSave s = hb_save(game, f.table, &err);
                save = s == HbSave::Ok ? "ok" : s == HbSave::NotInstalled ? "not_installed" : s == HbSave::NotSettings ? "not_settings" : "failed";
            }
            std::string line = hb_json(hb_load(game));
            line.insert(1, std::string("\"save\":\"") + save + "\",\"save_error\":" + std::to_string(err) + ",");
            out_line(line);
            r = bad || (std::string(save) != "ok" && std::string(save) != "none") ? 1 : 0;
        }
        if (g_out != INVALID_HANDLE_VALUE) CloseHandle(g_out);
        CoUninitialize();
        return r;
    }

    // Uninstall OVERDRIVE EDITION (uninstall.hpp): the folder given only, never one found otherwise; both choices said
    if (un_mode) {
        int r = 2;
        if (un_dir.empty()) out_line("error: --uninstall needs the game folder");
        else if (un_mode == 2) { out_line(uninstall_scan_json(uninstall_scan(full_path(un_dir)))); r = 0; }
        else if (!un_choice.suite && !un_choice.mods && !un_manager) out_line("error: --uninstall needs --suite, --mods, --everything or --manager");
        else if (un_choice.suite && un_ref < 0) out_line("error: --suite needs --keep-reframework or --remove-reframework");
        else if (un_manager && _wgetenv(L"SF6_OVERDRIVE_PROFILE") == nullptr) out_line("error: --manager runs only with SF6_OVERDRIVE_PROFILE (a test profile)");
        else {
            un_choice.remove_ref = un_ref == 1;
            un_choice.hollow_ok = un_hollow;
            UninstallResult u;
            // the progress the page draws: how often it was told, where it ended, whether it only went forward on one total
            int calls = 0, last = -1, total = -1;
            bool steady = true;
            const UninstallProgress progress = [&](int d, int t) {
                if (d < last || (total >= 0 && t != total) || d > t) steady = false;
                ++calls;
                last = d;
                total = t;
            };
            if (un_choice.suite || un_choice.mods || un_choice.data) {
                u = uninstall_run(full_path(un_dir), un_choice, o.running, nullptr, progress);
                if (un_steam && un_choice.suite) uninstall_verify_steam(u);   // nothing when refused
            } else {
                u.ok = true;   // the Manager alone
            }
            std::string j = uninstall_json(u);
            j.insert(j.size() - 1, ",\"progress\":{\"calls\":" + std::to_string(calls) + ",\"done\":" + std::to_string(last) +
                                   ",\"total\":" + std::to_string(total) + ",\"steady\":" + (steady ? "true" : "false") + "}");
            if (un_manager && u.refused.empty()) {   // the page's last step
                const PcRemove pr = pc_remove();
                j.insert(j.size() - 1, std::string(",\"manager\":\"") + (pr.ok ? (pr.deferred ? "deferred" : "removed") : "failed") + "\"");
                if (!pr.ok) u.ok = false;
            }
            out_line(j);
            r = u.ok ? 0 : 1;
        }
        if (g_out != INVALID_HANDLE_VALUE) CloseHandle(g_out);
        CoUninitialize();
        return r;
    }

    // Mods removed (mod_remove.hpp): the folder given only; SF6_MANAGER_FAKE_BIN stands for the Recycle Bin in tests
    if (!rm_action.empty()) {
        int r = 0;
        if (!game_given) { out_line("error: --remove-test needs --game <folder>"); r = 2; }
        else {
            std::vector<HeldMod> held, kept;
            if (rm_action.rfind(L"hold", 0) == 0) {
                for (auto& p : rm_paths) {
                    HeldMod h;
                    std::string why;
                    if (mod_hold(game, p, h, why)) { held.push_back(h); out_line("held " + to_utf8(h.held)); }
                    else { out_line("refused " + to_utf8(p) + ": " + why); r = 1; }
                }
            }
            if (rm_action == L"hold+undo") {
                for (size_t k = held.size(); k-- > 0;) {
                    std::string why;
                    out_line(mod_unhold(held[k], why) ? "back " + to_utf8(held[k].orig) : "not back " + to_utf8(held[k].orig) + ": " + why);
                }
            } else if (rm_action == L"hold+recycle") {
                mods_recycle(nullptr, game, held, kept);
                for (auto& h : kept) out_line("kept " + to_utf8(h.orig));
                out_line("recycled " + std::to_string(held.size() - kept.size()));
            } else if (rm_action == L"leftovers") out_line("recycled " + std::to_string(mods_recycle_leftovers(nullptr, game)));
            else if (rm_action == L"names") for (auto& p : rm_paths) out_line(to_utf8(mod_clean_name(p.substr(p.find_last_of(L'\\') + 1))));
        }
        if (g_out != INVALID_HANDLE_VALUE) CloseHandle(g_out);
        CoUninitialize();
        return r;
    }

    if (game_given) o.game_dir = game;
    else if (update_mode == 3 || (update_mode && !o.manifest.empty())) {
        // the Manager's own install needs no game folder, and a manifest read from a file (tests) is never checked against the
        // game Steam finds: its update.log stays the game's own
    } else {
        o.game_dir = settings_game_dir();
        if (!is_game_dir(o.game_dir)) o.game_dir = detect_game_dir();
    }
    o.work_dir = make_work_dir();
    pictures_set_work_dir(o.work_dir);   // an archive placed: its pictures made at once (pictures.hpp)

    int rc = 0;
    if (key_test) return keylabel::selftest([](const std::string& s) { out_line(s); }) == 0 ? 0 : 1;
    if (guide_test) return guide::pics_selftest([](const std::string& s) { out_line(s); }) == 0 ? 0 : 1;
    if (pc_mode) {
        rc = pc_test(pc_mode, pc_arg, startup_arg);
        delete_tree(o.work_dir);
        if (g_out != INVALID_HANDLE_VALUE) CloseHandle(g_out);
        CoUninitialize();
        return rc;
    }
    if (lost_list || !lost_archive.empty()) {
        // tests: the Home / Installed red line's data and its Reinstall, without the window (keep_pak.hpp)
        auto js = [](const std::string& str) {
            std::string r = "\"";
            for (unsigned char ch : str) {
                if (ch == '"' || ch == '\\') { r += '\\'; r += (char)ch; }
                else if (ch < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", ch); r += b; }
                else r += (char)ch;
            }
            return r + "\"";
        };
        if (lost_list) {
            std::string line = "{\"lost\":[";
            bool first = true;
            for (auto& n : keep_pak_needs_reinstall(o.game_dir)) {
                if (!n.gone) continue;
                line += std::string(first ? "" : ",") + "{\"name\":" + js(keep_pak_lost_name(n)) + ",\"archive\":" + js(n.archive) + ",\"mod\":" + js(n.mod) + "}";
                first = false;
            }
            out_line(line + "]}");
        } else {
            const std::string archive = to_utf8(lost_archive);
            std::string sha, error;
            const LostVerdict v = keep_pak_lost_check(o.game_dir, archive, lost_file, &sha);
            bool asked = false, placed = false, updated = false;
            if (sha.empty()) error = "the file cannot be read";
            else if (v == LostVerdict::Differs && !lost_yes) asked = true;
            else {
                placed = keep_pak_lost_place(o.game_dir, archive, lost_file, error);
                updated = placed && lower_w(from_utf8(keep_pak_recorded_sha(o.game_dir, archive))) == lower_w(from_utf8(sha));
            }
            out_line(std::string("{\"verdict\":\"") + (v == LostVerdict::Same ? "same" : v == LostVerdict::Differs ? "differs" : "unknown") +
                     "\",\"asked\":" + (asked ? "true" : "false") + ",\"placed\":" + (placed ? "true" : "false") +
                     ",\"record_updated\":" + (updated ? "true" : "false") + ",\"error\":" + js(error) + "}");
            rc = error.empty() ? 0 : 1;
        }
        delete_tree(o.work_dir);
        if (g_out != INVALID_HANDLE_VALUE) CloseHandle(g_out);
        CoUninitialize();
        return rc;
    }
    if (list_music) {
        // the Installed tab's Music without the window, read only: one JSON line per series, its tracks in the game's order
        auto js = [](const std::string& s) {
            std::string o = "\"";
            for (unsigned char ch : s) {
                if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
                else if (ch < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", ch); o += b; }
                else o += (char)ch;
            }
            return o + "\"";
        };
        static const char* const kFrom[4] = { "name", "name_number_cut", "tag", "modinfo" };
        for (auto& s : music_scan(o.game_dir)) {
            std::string l = "{\"series\": " + js(s.folder.empty() ? std::string(kDefaultSeries) : to_utf8(s.folder)) +
                            ", \"folder\": " + js(to_utf8(s.folder)) + ", \"logo\": " +
                            js(s.logo.empty() ? std::string("(default)") : to_utf8(s.logo.substr(s.logo.find_last_of(L'\\') + 1))) + ", \"tracks\": [";
            for (size_t i = 0; i < s.tracks.size(); ++i) {
                const MusicTrack& t = s.tracks[i];
                l += std::string(i ? ", " : "") + "{\"file\": " + js(to_utf8(t.file)) + ", \"title\": " + js(t.title.title) +
                     ", \"from\": \"" + kFrom[(int)t.title.from & 3] + "\"" + (t.mod ? ", \"mod\": true" : "") + "}";
            }
            out_line(l + "]}");
        }
    } else if (crash_mode) {
        // the Options tab's Crash report without the window: the zip into --out (the Desktop without it), one JSON line
        const CrashReport r = crash_make(o.game_dir, crash_dump, crash_out);
        std::string files;
        for (auto& f : r.files) files += (files.empty() ? "\"" : ", \"") + f + "\"";
        std::string zip = to_utf8(r.zip);
        std::string esc;
        for (char ch : zip) { if (ch == '\\' || ch == '"') esc += '\\'; esc += ch; }
        out_line(std::string("{\"ok\": ") + (r.ok ? "true" : "false") + ", \"zip\": \"" + esc + "\", \"size\": " + std::to_string(r.zip_size) +
                 ", \"files\": [" + files + "], \"log_has_crash\": " + (r.log_has_crash ? "true" : "false") +
                 ", \"steam_exit\": " + (r.steam_exit ? "true" : "false") + ", \"error\": \"" + (r.ok ? std::string() : tr_en(r.error)) + "\"}");
        rc = r.ok ? 0 : 1;
        if (r.ok && crash_send_too) {   // --send: then sent, as the tab's Send the report (tests: SF6CR_API / SF6CR_TOKEN)
            const CrashSent s = crash_send(r, crash_signin(o.game_dir));
            out_line(std::string("{\"sent\": ") + (s.ok ? "true" : "false") + ", \"replaced\": " + (s.replaced ? "true" : "false") +
                     ", \"dump_left_out\": " + (s.dump_left_out ? "true" : "false") + ", \"bytes\": " + std::to_string(s.bytes) +
                     ", \"why\": \"" + (s.ok ? std::string() : tr_en(s.why)) + "\"}");
            rc = s.ok ? 0 : 2;
        }
    } else if (cover_mode) {
        const CoverSaved r = music_cover_save(full_path(cover_args[0]), _wtoi(cover_args[1].c_str()), _wtoi(cover_args[2].c_str()),
                                              _wtoi(cover_args[3].c_str()), full_path(cover_args[4]));
        out_line(r.ok ? "saved cover.png " + std::to_string(r.side) : "error: " + r.error);
        rc = r.ok ? 0 : 1;
    } else if (move_mode) {
        rc = move_nsfw(o.game_dir, move_path);
    } else if (update_mode) {
        // what the Options tab's updates row would say; --install-update: then what F does there. --suite-updates / --self-updates:
        // the rows' switches set first, as their arrows do; --unasked: looked up as the window does by itself (the switches obeyed)
        if (!suite_auto_arg.empty() && !set_suite_auto(o.game_dir, suite_auto_arg == L"on")) out_line("{\"error\":\"state.json not written\"}");
        if (!self_auto_arg.empty()) set_self_auto(self_auto_arg == L"on");
        SelfCheck me;
        const SuiteCheck c = suite_check(o.game_dir, !check_unasked, o.manifest, &me);
        out_line(suite_check_json(c));
        out_line(self_check_json(me));
        if (update_mode != 3 && (c.state == SuiteCheck::Failed || c.state == SuiteCheck::NoGame)) rc = 1;
        if (update_mode == 2 && !choose.empty()) {
            // the Home's install: --choose all, or the ids given (the closure the Home's list shows is added: REFramework, the
            // Native Core, what the chosen packages need)
            std::vector<std::string> ids;
            if (choose == L"all") {
                for (auto& p : c.packages) ids.push_back(p.id);
            } else {
                std::string l = to_utf8(choose);
                for (size_t a0 = 0; a0 <= l.size();) {
                    const size_t b = l.find(',', a0);
                    const std::string id = l.substr(a0, b == std::string::npos ? std::string::npos : b - a0);
                    if (!id.empty()) ids.push_back(id);
                    if (b == std::string::npos) break;
                    a0 = b + 1;
                }
            }
            const std::vector<std::string> chosen = suite_choice_closure(c, ids);
            // a dinput8.dll already there: compared with the release's first (the window asks when they differ)
            bool replace = false, stop = false;
            if (!ref_mode.empty() && std::find(chosen.begin(), chosen.end(), std::string(kBaseId)) != chosen.end()) {
                const RefCompare cmp = suite_reframework_compare(o.game_dir, c, o.assets);
                out_line(ref_compare_json(cmp));
                replace = cmp.state == RefCompare::Differs && ref_mode == L"replace";
                stop = cmp.state == RefCompare::Differs && ref_mode == L"ask";
            }
            if (!stop) {
                const SuiteInstall r = suite_install(o.game_dir, c, language(), o.running >= 0 ? o.running == 1 : game_process_running(),
                                                     nullptr, &chosen, o.assets, replace);
                out_line(suite_install_json(r));
                rc = r.ok ? 0 : 1;
            }
        } else if (update_mode == 2 && c.state == SuiteCheck::Available) {
            const SuiteInstall r = suite_install(o.game_dir, c, language(), o.running >= 0 ? o.running == 1 : game_process_running(),
                                                 nullptr, nullptr, o.assets);
            std::string said = r.message;
            for (char& ch : said) if (ch == '\n') ch = ' ';
            out_line(r.ok ? (r.nothing ? "nothing left to install: " : "installed: ") + r.version : "error: " + r.why + " [" + said + "]");
            out_line(suite_install_json(r));
            rc = r.ok ? 0 : 1;
        }
        if (update_mode == 3) {   // the sorter itself, from a folder: never from GitHub here, never without --assets
            SelfInstall r;
            if (o.assets.empty() || o.manifest.empty()) r.why = "--install-self needs --manifest and --assets";
            else if (me.state != SelfCheck::Available) r.why = "no newer OVERDRIVE Manager in the manifest";
            else r = self_install(me, language(), nullptr, L"", o.assets);
            std::string said = r.message;
            for (char& ch : said) if (ch == '\n') ch = ' ';
            out_line(r.ok ? "installed: OVERDRIVE Manager " + r.version : "error: " + r.why + " [" + said + "]");
            rc = r.ok ? 0 : 1;
        }
    } else if (!place_paths.empty() || !keep_pak_arg.empty() || keep_existing_mode) {
        // tests: the install's real flow without the window (classify, then place_item, which records the archive), one line each
        if (!keep_pak_arg.empty()) { keep_pak_set(keep_pak_arg == L"on"); out_line(std::string("keep_pak ") + (keep_pak_enabled() ? "on" : "off")); }
        if (keep_existing_mode) out_line("keep_existing " + std::to_string(keep_pak_existing(o.game_dir, keep_existing_mode == 1)));
        ClassifyContext ctx;
        ctx.game_dir = o.game_dir;
        ctx.work_dir = o.work_dir;
        classify_init(ctx);
        int seq = 0;
        for (auto& pth : place_paths) {
            const double t0 = step_clock();
            const Classification c = classify(pth, ctx, ++seq);
            char t[96];
            snprintf(t, sizeof t, "classify: %.0f ms, %s: ", (step_clock() - t0) * 1000.0, category_key(c.cat));
            step_log(t + to_utf8(pth));
            const PlaceResult r = place_item(o.game_dir, c, !o.nsfw_yes.empty(), !o.replace.empty());
            out_line(std::string(r.state == PlaceResult::Installed ? "installed " : r.state == PlaceResult::Skipped ? "skipped " : "failed ") +
                     to_utf8(r.dest) + (r.state == PlaceResult::Failed ? " " + tr_en(r.error) : std::string()));
            if (r.state == PlaceResult::Failed) rc = 1;
        }
    } else if (classify_mode) {
        ClassifyContext ctx;
        ctx.game_dir = o.game_dir;
        ctx.work_dir = o.work_dir;
        classify_init(ctx);
        int seq = 0;
        for (auto& p : classify_paths) out_line(classification_json(classify(p, ctx, ++seq), ctx, verbose));
    } else if (!o.shot.empty()) {
        rc = run_shot(o);
    } else if (!pc_instance_claim()) {
        // one Manager at a time: the running one comes forward (out of the tray) and takes the files given
        std::wstring payload = L"show";
        for (auto& it : o.items) payload += L"\n" + it;
        pc_instance_forward(payload);
    } else {
        // another copy than the installed one (the download): the installed one takes over, replaced first when this one is newer
        std::wstring fwd = o.tray ? L"--tray" : L"";
        for (auto& it : o.items) fwd += (fwd.empty() ? L"\"" : L" \"") + it + L"\"";
        pc_instance_release();
        const std::string h = pc_handoff(fwd);
        if (h == "started" || h == "replaced") rc = 0;
        else if (!pc_instance_claim()) pc_instance_forward(L"show");   // another copy came up in between
        else {
            // the first start on this PC: no settings kept yet. Remembered until the tutorial is over (or skipped)
            if (GetFileAttributesW((settings_dir() + L"\\settings.ini").c_str()) == INVALID_FILE_ATTRIBUTES) save_settings_value("tour", "first");
            o.first_run = settings_value("tour") == "first";
            rc = run_window(o);
        }
    }
    delete_tree(o.work_dir);
    if (g_out != INVALID_HANDLE_VALUE) CloseHandle(g_out);
    CoUninitialize();
    return rc;
}
