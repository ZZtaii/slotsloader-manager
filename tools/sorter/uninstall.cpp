// SF6 OVERDRIVE EDITION taken out of the game folder (uninstall.hpp)
#include "uninstall.hpp"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <cwctype>

#include "../../costumes/tools/slots_clean_core.hpp"
#include "mod_remove.hpp"
#include "sorter.hpp"
#include "suite_update.hpp"
#include "this_pc.hpp"

namespace {

// ---- what the suite puts in the game folder, by exact names (the sources' inventory, 16/12) ----

// reframework\plugins: the packages' DLLs, and the Recording Manager 1.x's Community bridge
const wchar_t* const kPlugins[] = {
    L"sf6core_native.dll", L"SF6_CostumeSlotsNative.dll", L"report_mod.dll", L"SF6_ColorModNative.dll", L"SF6_CRSMNative.dll",
    L"profile_mod.dll", L"SF6_CustomCombos.dll", L"SF6_TrainingLab.dll", L"SF6_CommunityBridge.dll",
};
// The game's root: the programs (with the updater's .old-<version> copies), the Manager under its two names, the logs
const wchar_t* const kRootPrograms[] = { L"SF6_SlotsClean.exe", L"SF6_CrashReport.bat" };
const wchar_t* const kRootManagers[] = { L"SF6_OVERDRIVE_Manager.exe", L"SF6_ModSorter.exe" };
const wchar_t* const kRootLeftovers[] = {   // the Manager's self-update (suite_update.cpp)
    L"SF6_OVERDRIVE_Manager.exe.old", L"SF6_OVERDRIVE_Manager.exe.new", L"SF6_ModSorter.exe.old", L"SF6_ModSorter.exe.new",
};
const wchar_t* const kRootLogs[] = { L"SF6_CostumeLoader.log", L"SF6_CostumeLoader.log.1", L"SF6_StageSlots.log" };
// Files whose .old-<version> copies (updater/src/update_logic.cpp backup_name) go with the programs
const wchar_t* const kRootBackedUp[] = { L"SF6_SlotsClean.exe", L"amd_ags_x64_real.dll" };
// The Lua scripts older releases shipped (the Slots Loader's plugin renames them to .old when it finds them)
const wchar_t* const kOldLua[] = { L"SF6_CostumeSlots.lua", L"SF6_StageSlots.lua", L"SF6_CostumeSlots.lua.old", L"SF6_StageSlots.lua.old" };
// reframework\data: the modules' folders and files (player data: choices, recordings, settings, and what the packages ship there)
const wchar_t* const kDataFolders[] = {
    L"SF6_Costumes_Data", L"SF6_CostumeSlots_data", L"sf6core", L"SF6_CRSMNative_data", L"SF6_CRSM_data", L"SF6_StageSlots_Data",
    L"SF6_TitleSlots_Data", L"SF6_UISlots_Data", L"SF6_MusicSlots_Data", L"SF6_Community_data", L"SF6_DoctorOffice_data",
    L"SF6_ColorModNative_data", L"SF6_ColorMod_data", L"SF6_ColorSpinExtra_data", L"SF6_DriveRecolor_data", L"SF6_DIRecolor_data",
    L"SF6_TrainingLab", L"SF6_TrainingLab_data", L"SF6_CustomTrials_data", L"SF6_NativeLocale_data", L"SF6_ReportMod_data",
    L"SF6_SuitePictures",
};
const wchar_t* const kDataFiles[] = {
    L"profile_mod.ini", L"profile_mod_hub.txt", L"zen_mode.json", L"zen_mode_stats.json", L"native_boxes.json",
    L"_colormod_off.txt", L"_crsm_native_off.txt", L"write_journal_on.txt", L"sf6core_draw_native.txt", L"perf_on.txt",
};
const wchar_t* const kUpdateData = L"SF6_Update_data";   // the updater's state and downloads: always goes
// The player's mods (reframework\...) and the Manager's holding folder (the game's root)
const wchar_t* const kModFolders[] = {
    L"costume_mods", L"costume_mods_nsfw", L"color_mods", L"stage_mods", L"title_mods", L"ui_mods", L"music_mods", L"sound_mods", L"vfx_mods",
};
const wchar_t* const kHolding = L"SF6_Manager_removed";
// REFramework
const wchar_t* const kRefFiles[] = { L"dinput8.dll", L"REFramework_LICENSE.txt" };
// The suffixes of a patch pak being written by the loader (loader_core.cpp drop_temp_paks) or by SF6_SlotsClean
const wchar_t* const kPakTemps[] = { L".pak.tmp", L".pak.tmp.copy", L".pak.spill", L".pak.undo.tmp", L".pak.slotsclean.tmp" };
const wchar_t* const kAgs = L"amd_ags_x64.dll";
const wchar_t* const kAgsReal = L"amd_ags_x64_real.dll";
const wchar_t* const kAgsAside = L"amd_ags_x64.dll.uninstall-old";   // the proxy put aside while the game's own is put back

bool exists(const std::wstring& p) { return GetFileAttributesW(long_path_w(p).c_str()) != INVALID_FILE_ATTRIBUTES; }

bool ieq(const std::wstring& a, const wchar_t* b) { return _wcsicmp(a.c_str(), b) == 0; }
bool istarts(const std::wstring& s, const std::wstring& pre) { return s.size() >= pre.size() && _wcsnicmp(s.c_str(), pre.c_str(), pre.size()) == 0; }
bool iends(const std::wstring& s, const std::wstring& suf) {
    return s.size() >= suf.size() && _wcsicmp(s.c_str() + s.size() - suf.size(), suf.c_str()) == 0;
}

// The loaders' narrow paths (their w2a)
std::string to_acp(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring from_acp(const std::string& s) {
    const int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring w(n - 1, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, w.data(), n);
    return w;
}

// The names of a folder's entries (files when dirs is false, folders when true), "." and ".." left out
std::vector<std::wstring> entries(const std::wstring& dir, bool dirs) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        if (((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == dirs) out.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

std::string read_bytes(const std::wstring& path, size_t cap) {
    std::string s;
    HANDLE h = CreateFileW(long_path_w(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return s;
    LARGE_INTEGER sz{};
    if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && (uint64_t)sz.QuadPart <= cap) {
        s.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        size_t at = 0;
        while (at < s.size() && ReadFile(h, s.data() + at, (DWORD)std::min<size_t>(s.size() - at, 1 << 24), &got, nullptr) && got) at += got;
        s.resize(at);
    }
    CloseHandle(h);
    return s;
}

// ---- amd_ags_x64.dll: the loader's proxy, AMD's own library, or another program's ----

// A DLL's export table, the file read as bytes (every offset checked against the size): its export names, and where its forwarded
// exports go ("amd_ags_x64_real.agsInitialize")
struct PeExports { bool ok = false; std::vector<std::string> names, forwards; };
PeExports pe_exports(const std::string& img) {
    PeExports e;
    auto u16 = [&](size_t o, uint32_t& v) { if (o + 2 > img.size()) return false; v = (uint8_t)img[o] | ((uint8_t)img[o + 1] << 8); return true; };
    auto u32 = [&](size_t o, uint32_t& v) {
        if (o + 4 > img.size()) return false;
        v = (uint32_t)(uint8_t)img[o] | ((uint32_t)(uint8_t)img[o + 1] << 8) | ((uint32_t)(uint8_t)img[o + 2] << 16) | ((uint32_t)(uint8_t)img[o + 3] << 24);
        return true;
    };
    uint32_t lfanew = 0, magic = 0, nsec = 0, optsz = 0;
    if (img.size() < 64 || img[0] != 'M' || img[1] != 'Z' || !u32(0x3C, lfanew)) return e;
    const size_t nt = lfanew;
    if (nt + 24 > img.size() || img.compare(nt, 4, std::string("PE\0\0", 4)) != 0) return e;
    if (!u16(nt + 6, nsec) || !u16(nt + 20, optsz) || !u16(nt + 24, magic)) return e;
    const size_t dd = nt + 24 + (magic == 0x20B ? 112 : magic == 0x10B ? 96 : 0);
    if (dd == nt + 24) return e;
    uint32_t exp_rva = 0, exp_size = 0;
    if (!u32(dd, exp_rva) || !u32(dd + 4, exp_size)) return e;
    const size_t sec = nt + 24 + optsz;
    auto off = [&](uint32_t rva, size_t& o) {
        for (uint32_t i = 0; i < nsec && i < 96; ++i) {
            uint32_t vsize = 0, va = 0, rsize = 0, ptr = 0;
            const size_t s = sec + i * 40;
            if (!u32(s + 8, vsize) || !u32(s + 12, va) || !u32(s + 16, rsize) || !u32(s + 20, ptr)) return false;
            if (rva >= va && rva < va + (std::max)(vsize, rsize)) {
                o = (size_t)ptr + (rva - va);
                return o < img.size();
            }
        }
        return false;
    };
    auto cstr = [&](uint32_t rva, std::string& out) {
        size_t o = 0;
        if (!off(rva, o)) return false;
        const size_t end = img.find('\0', o);
        if (end == std::string::npos || end - o > 512) return false;
        out = img.substr(o, end - o);
        return true;
    };
    e.ok = true;   // a PE image; without an export table it has no names
    size_t ed = 0;
    if (!exp_rva || !off(exp_rva, ed)) return e;
    uint32_t nfun = 0, nnames = 0, afun = 0, anames = 0, aords = 0;
    if (!u32(ed + 20, nfun) || !u32(ed + 24, nnames) || !u32(ed + 28, afun) || !u32(ed + 32, anames) || !u32(ed + 36, aords)) return e;
    size_t of = 0, on = 0, oo = 0;
    if (!off(afun, of) || !off(anames, on) || !off(aords, oo)) return e;
    for (uint32_t i = 0; i < nnames && i < 65536; ++i) {
        uint32_t nrva = 0, ord = 0, frva = 0;
        std::string name;
        if (!u32(on + 4 * (size_t)i, nrva) || !cstr(nrva, name)) continue;
        e.names.push_back(name);
        if (!u16(oo + 2 * (size_t)i, ord) || ord >= nfun || !u32(of + 4 * (size_t)ord, frva)) continue;
        std::string fwd;
        if (frva >= exp_rva && frva < exp_rva + exp_size && cstr(frva, fwd)) e.forwards.push_back(fwd);
    }
    return e;
}

enum class AgsKind { Missing, Ours, Amd, Other };
// The loader's proxy: an export of its own (SF6SlotsLoader_Build and the slots' exports, any release that has them), or, for the
// first releases, AGS's exports forwarded to amd_ags_x64_real with the loader's log name in its bytes. AMD's library: agsInitialize
// of its own, nothing forwarded. Anything else (another tool's proxy, an unreadable file) is another program's.
AgsKind ags_kind(const std::wstring& path) {
    if (!exists(path)) return AgsKind::Missing;
    const std::string img = read_bytes(path, 64u << 20);
    const PeExports e = pe_exports(img);
    if (!e.ok) return AgsKind::Other;
    for (auto& n : e.names)
        for (const char* pre : {"SF6SlotsLoader_", "SF6StageSlots_", "SF6TitleSlots_", "SF6UISlots_", "SF6VoiceSlots_"})
            if (n.rfind(pre, 0) == 0) return AgsKind::Ours;
    bool to_real = false, ags_init = false;
    for (auto& f : e.forwards) to_real = to_real || _strnicmp(f.c_str(), "amd_ags_x64_real.", 17) == 0;
    for (auto& n : e.names) ags_init = ags_init || n == "agsInitialize";
    if (to_real && img.find("SF6_CostumeLoader.log") != std::string::npos) return AgsKind::Ours;
    if (ags_init && e.forwards.empty()) return AgsKind::Amd;
    return AgsKind::Other;
}

// A README.txt / modinfo.ini at the game's root is the suite's when it names it (the All-in-One zip's): another mod's may have
// the same name
bool names_the_suite(const std::wstring& path) {
    const std::string s = read_bytes(path, 1u << 20).substr(0, 4096);
    return s.find("SF6 Mod Suite") != std::string::npos || s.find("OVERDRIVE EDITION") != std::string::npos;
}

bool same_path(const std::wstring& a, const std::wstring& b) {
    wchar_t fa[MAX_PATH * 2], fb[MAX_PATH * 2];
    if (!GetFullPathNameW(a.c_str(), MAX_PATH * 2, fa, nullptr) || !GetFullPathNameW(b.c_str(), MAX_PATH * 2, fb, nullptr)) return false;
    return CompareStringOrdinal(fa, -1, fb, -1, TRUE) == CSTR_EQUAL;
}

std::wstring trimmed(std::wstring g) {
    while (g.size() > 3 && (g.back() == L'\\' || g.back() == L'/')) g.pop_back();
    return g;
}

// ---- one run: each step logged, each failure collected; a first pass (dry) only counts the items the second one acts on ----

struct Run {
    std::wstring game;
    UninstallResult& r;
    FILE* log = nullptr;
    bool dry = false;                       // counts what exists, changes nothing
    int total = 0, done = 0;
    const UninstallProgress* progress = nullptr;

    // One item acted on (dry: one item to act on)
    void tick() {
        if (dry) { ++total; return; }
        ++done;
        if (progress && *progress) (*progress)(done < total ? done : total, total);
    }

    std::string rel(const std::wstring& abs) const {
        return to_utf8(abs.size() > game.size() + 1 && istarts(abs, game + L"\\") ? abs.substr(game.size() + 1) : abs);
    }
    void line(const std::string& s) {
        if (log) { fprintf(log, "  %s\n", s.c_str()); fflush(log); }
    }
    void failed(const std::wstring& abs, DWORD err, const char* what) {
        const std::string rp = rel(abs);
        r.errors.push_back(rp + ": " + win_error(err));
        r.in_use.push_back(rp);
        line(std::string(what) + " " + rp + ": FAILED, " + win_error(err));
    }
    // A file deleted when it is there (its read-only flag first); false when it stays
    bool del(const std::wstring& abs) {
        if (!exists(abs)) return true;
        tick();
        if (dry) return true;
        const std::wstring lp = long_path_w(abs);
        const DWORD at = GetFileAttributesW(lp.c_str());
        if (at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_READONLY)) SetFileAttributesW(lp.c_str(), at & ~FILE_ATTRIBUTE_READONLY);
        if (DeleteFileW(lp.c_str())) { r.removed.push_back(rel(abs)); line("deleted " + rel(abs)); return true; }
        failed(abs, GetLastError(), "delete");
        return false;
    }
    // A folder deleted with what it holds (a link inside is removed, never followed); false when something stays
    bool del_tree(const std::wstring& abs, bool top = true) {
        if (!exists(abs)) return true;
        if (top) tick();
        if (dry) return true;
        bool all = true;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(long_path_w(abs + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
                const std::wstring p = abs + L"\\" + fd.cFileName;
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) all = del_tree(p, false) && all;
                else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    if (!RemoveDirectoryW(long_path_w(p).c_str())) { failed(p, GetLastError(), "delete"); all = false; }
                } else {
                    const std::wstring lp = long_path_w(p);
                    if (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(lp.c_str(), fd.dwFileAttributes & ~FILE_ATTRIBUTE_READONLY);
                    if (!DeleteFileW(lp.c_str())) { failed(p, GetLastError(), "delete"); all = false; }
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        if (!RemoveDirectoryW(long_path_w(abs).c_str())) {
            if (all) failed(abs, GetLastError(), "delete");
            return false;
        }
        if (top) { r.removed.push_back(rel(abs)); line("deleted " + rel(abs) + " (folder)"); }
        return all;
    }
    // A folder's entries named <base>.old-<anything> (the updater's copies of base) deleted; only_ours: amd_ags_x64.dll's, kept
    // when the copy is not the loader's proxy
    void del_backups(const std::wstring& dir, const wchar_t* base, bool only_ours = false) {
        const std::wstring pre = std::wstring(base) + L".old-";
        for (auto& n : entries(dir, false)) {
            if (!istarts(n, pre)) continue;
            const std::wstring p = dir + L"\\" + n;
            if (only_ours && ags_kind(p) != AgsKind::Ours) { r.kept.push_back(rel(p)); line("kept " + rel(p) + " (not the loader's proxy)"); continue; }
            del(p);
        }
    }
    void keep(const std::wstring& abs, const char* why) {
        if (dry || !exists(abs)) return;
        r.kept.push_back(rel(abs));
        line("kept " + rel(abs) + " (" + why + ")");
    }
};

void log_open(Run& run, const UninstallChoice& ch) {
    std::wstring dir = settings_dir();
    if (dir.empty()) {
        wchar_t tmp[MAX_PATH + 1];
        const DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
        dir = n ? std::wstring(tmp, n) + L"SF6_ModSorter" : L".";
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    run.r.log_path = dir + L"\\uninstall.log";
    _wfopen_s(&run.log, run.r.log_path.c_str(), L"ab");
    if (!run.log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(run.log, "[%04d-%02d-%02d %02d:%02d:%02d] uninstall %s:%s%s%s%s (%d items)\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
            t.wSecond, to_utf8(run.game).c_str(), ch.suite ? " the suite" : "", ch.mods ? ", the mods to the Recycle Bin" : "",
            ch.data ? ", the player data to the Recycle Bin" : "", ch.suite ? (ch.remove_ref ? ", REFramework removed" : ", REFramework kept") : "",
            run.total);
    fflush(run.log);
}

// amd_ags_x64.dll: the game's own put back when it is the loader's proxy (never another program's)
void restore_ags_now(Run& run) {
    const std::wstring g = run.game, ags = g + L"\\" + kAgs, real = g + L"\\" + kAgsReal, aside = g + L"\\" + kAgsAside;
    UninstallResult& r = run.r;
    if (exists(aside) && ags_kind(aside) == AgsKind::Ours) run.del(aside);   // an earlier run could not delete it
    const AgsKind k = ags_kind(ags), kr = ags_kind(real);
    const bool have_real = kr == AgsKind::Amd;
    if (exists(real) && !have_real) run.line(run.rel(real) + " is not AMD's own library: not put back");
    if (k == AgsKind::Other) {
        r.ags = UninstallResult::AgsForeign;
        run.keep(ags, "another program's amd_ags_x64.dll: never touched");
        run.keep(real, "next to another program's amd_ags_x64.dll");
        return;
    }
    if (k == AgsKind::Amd) {   // the game's own is in place already (an earlier run): the package's copy of it is not needed
        if (have_real) run.del(real);
        return;
    }
    if (k == AgsKind::Missing) {
        if (!have_real) return;
        // no amd_ags_x64.dll (an earlier run stopped in between): the game's own takes its name
        if (MoveFileExW(long_path_w(real).c_str(), long_path_w(ags).c_str(), 0)) {
            r.ags = UninstallResult::AgsRestored;
            run.line("put back " + run.rel(real) + " -> " + run.rel(ags));
        } else {
            r.ags = UninstallResult::AgsFailed;
            run.failed(real, GetLastError(), "put back");
        }
        return;
    }
    if (!have_real) {   // the proxy alone: deleted, Steam's "verify the game files" puts the game's back
        r.ags = run.del(ags) ? UninstallResult::AgsDeleted : UninstallResult::AgsFailed;
        return;
    }
    // the proxy aside, the game's own under its name, the proxy deleted; the first rename undone when the second fails
    if (!MoveFileExW(long_path_w(ags).c_str(), long_path_w(aside).c_str(), MOVEFILE_REPLACE_EXISTING)) {
        r.ags = UninstallResult::AgsFailed;
        run.failed(ags, GetLastError(), "put aside");
        return;
    }
    if (!MoveFileExW(long_path_w(real).c_str(), long_path_w(ags).c_str(), 0)) {
        const DWORD e = GetLastError();
        MoveFileExW(long_path_w(aside).c_str(), long_path_w(ags).c_str(), 0);
        r.ags = UninstallResult::AgsFailed;
        run.failed(real, e, "put back (rolled back)");
        return;
    }
    r.ags = UninstallResult::AgsRestored;
    run.line("put back " + run.rel(real) + " -> " + run.rel(ags));
    if (DeleteFileW(long_path_w(aside).c_str())) run.line("deleted the loader's proxy (" + run.rel(aside) + ")");
    else run.failed(aside, GetLastError(), "delete");
    if (exists(g + L"\\amd_ags_x64_chain.dll")) run.line("amd_ags_x64_chain.dll (another program, loaded by the proxy) left as it is");
}

// The same, one item of the run when there is something of the loader's to act on
void restore_ags(Run& run) {
    const std::wstring g = run.game;
    const bool some = ags_kind(g + L"\\" + kAgs) == AgsKind::Ours || exists(g + L"\\" + kAgsReal) || exists(g + L"\\" + kAgsAside);
    if (some) run.tick();
    if (!run.dry) restore_ags_now(run);
}

// The loader's patch paks (slots_clean_core.hpp): deleted, or replaced by a marker-only pak below a pak of another mod; then what
// a build cut short left of them
void clean_paks(Run& run) {
    const std::string g = to_acp(run.game);
    const auto paks = slots_clean::list_patch_paks(g);
    const int top = slots_clean::top_foreign(paks);
    for (auto& p : paks) {
        const std::wstring abs = from_acp(p.path);
        if (!slots_clean::is_ours(p)) { run.keep(abs, "another mod's pak"); continue; }
        run.tick();
        if (run.dry) { run.del(abs + L".undo"); continue; }   // counted with it
        const slots_clean::PakAction act = slots_clean::pak_action(p, top);
        DWORD err = 0;
        if (act == slots_clean::PakAction::KeepMarker) { run.keep(abs, "marker-only pak below another mod's: keeps the row unbroken"); continue; }
        if (!slots_clean::apply_pak_action(p, act, &err)) { run.failed(abs, err, act == slots_clean::PakAction::Delete ? "delete" : "replace"); continue; }
        if (act == slots_clean::PakAction::Delete) {
            run.r.removed.push_back(run.rel(abs));
            run.line("deleted " + run.rel(abs) + " (the loader's pak)");
            run.del(abs + L".undo");
        } else {
            run.r.kept.push_back(run.rel(abs));
            run.line("replaced " + run.rel(abs) + " by a marker-only pak (another mod's pak is above it)");
        }
    }
    for (auto& n : entries(run.game, false)) {
        if (!istarts(n, L"re_chunk_000.pak.patch_")) continue;
        for (const wchar_t* t : kPakTemps)
            if (iends(n, t)) { run.del(run.game + L"\\" + n); break; }
    }
}

// The loaders' runtime state (slots_clean_core.hpp)
void clean_state(Run& run) {
    for (auto& f : slots_clean::runtime_state_files(to_acp(run.game))) run.del(from_acp(f));
}

// The folders left empty under reframework\, deepest first (a folder that holds anything stays; a link is never followed)
void prune_empty(Run& run, const std::wstring& dir) {
    if (run.dry) return;
    for (auto& n : entries(dir, true)) {
        const std::wstring p = dir + L"\\" + n;
        const DWORD a = GetFileAttributesW(long_path_w(p).c_str());
        if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_REPARSE_POINT)) prune_empty(run, p);
    }
    if (RemoveDirectoryW(long_path_w(dir).c_str())) { run.r.removed.push_back(run.rel(dir)); run.line("deleted " + run.rel(dir) + " (empty folder)"); }
}

std::string js(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}
std::string js_list(const std::vector<std::string>& v) {
    std::string o = "[";
    for (size_t i = 0; i < v.size(); ++i) o += (i ? "," : "") + js(v[i]);
    return o + "]";
}

}  // namespace

namespace {

// The suite itself is there: its programs, the loader's proxy or the game's library it ships, its state, its update data, its
// paks (read last: the patch paks' tables)
bool suite_there(const std::wstring& g) {
    const std::wstring ref = g + L"\\reframework", data = ref + L"\\data", self = self_exe_path();
    for (const wchar_t* n : kPlugins) if (exists(ref + L"\\plugins\\" + n)) return true;
    for (const wchar_t* n : kRootPrograms) if (exists(g + L"\\" + n)) return true;
    for (const wchar_t* n : kRootManagers) if (exists(g + L"\\" + n) && !same_path(self, g + L"\\" + n)) return true;
    for (const wchar_t* n : kRootLogs) if (exists(g + L"\\" + n)) return true;
    if (exists(g + L"\\" + kAgsReal) || exists(g + L"\\" + kAgsAside)) return true;
    for (const wchar_t* n : kOldLua) if (exists(ref + L"\\autorun\\" + n)) return true;
    if (exists(data + L"\\" + kUpdateData)) return true;
    for (auto& f : slots_clean::runtime_state_files(to_acp(g))) if (exists(from_acp(f))) return true;
    if (ags_kind(g + L"\\" + kAgs) == AgsKind::Ours) return true;
    for (auto& p : slots_clean::list_patch_paks(to_acp(g))) if (slots_clean::is_ours(p)) return true;
    return false;
}

bool data_there(const std::wstring& g) {
    const std::wstring data = g + L"\\reframework\\data";
    for (const wchar_t* n : kDataFolders) if (exists(data + L"\\" + n)) return true;
    for (const wchar_t* n : kDataFiles) if (exists(data + L"\\" + n)) return true;
    return false;
}

std::vector<std::wstring> mods_there(const std::wstring& g) {
    std::vector<std::wstring> out;
    for (const wchar_t* n : kModFolders) if (exists(g + L"\\reframework\\" + n)) out.push_back(std::wstring(L"reframework\\") + n);
    if (exists(g + L"\\" + kHolding)) out.push_back(kHolding);
    return out;
}

}  // namespace

bool uninstall_present(const std::wstring& game_dir) {
    const std::wstring g = trimmed(game_dir);
    if (g.empty() || !exists(g)) return false;
    return data_there(g) || !mods_there(g).empty() || suite_there(g);
}

UninstallScan uninstall_scan(const std::wstring& game_dir) {
    UninstallScan s;
    const std::wstring g = trimmed(game_dir);
    if (g.empty() || !exists(g)) return s;
    s.suite = suite_there(g);
    s.mod_folders = mods_there(g);
    s.data = data_there(g);
    s.any = s.suite || s.data || !s.mod_folders.empty();
    s.ref_backup = exists(g + L"\\" + kRefBackup);
    s.proxy_ours = ags_kind(g + L"\\" + kAgs) == AgsKind::Ours;
    s.ags_real = ags_kind(g + L"\\" + kAgsReal) == AgsKind::Amd;
    s.dinput8 = exists(g + L"\\dinput8.dll");
    const std::string ga = to_acp(g);
    bool costume_pak = false;
    for (auto& p : slots_clean::list_patch_paks(ga)) {
        if (!slots_clean::is_ours(p)) { ++s.foreign_paks; continue; }
        ++s.our_paks;
        costume_pak = costume_pak || (p.kind == PatchPakKind::Costume && p.entries > 1);
    }
    s.hollow = slots_clean::hollow_installed_archives(ga, ga + "\\reframework\\data\\SF6_Costumes_Data");
    s.hollow_at_risk = !s.hollow.empty() && costume_pak;
    // other REFramework mods: the Lua scripts REFramework runs (autorun's own files) and the plugins that are not the suite's
    const std::wstring ref = g + L"\\reframework";
    for (auto& n : entries(ref + L"\\autorun", false)) {
        if (!iends(n, L".lua")) continue;
        bool ours = false;
        for (const wchar_t* o : kOldLua) ours = ours || ieq(n, o);
        if (!ours) s.other_mods.push_back(L"autorun\\" + n);
    }
    for (auto& n : entries(ref + L"\\plugins", false)) {
        if (!iends(n, L".dll")) continue;
        bool ours = false;
        for (const wchar_t* o : kPlugins) ours = ours || ieq(n, o);
        if (!ours) s.other_mods.push_back(L"plugins\\" + n);
    }
    // the suite's package in Fluffy Mod Manager: its copy of the Slots Loader's plugin in one of Fluffy's mods
    const std::string fl = slots_clean::fluffy_folder(ga);
    if (!fl.empty()) {
        const std::wstring mods = from_acp(fl) + L"\\Games\\SF6\\Mods";
        for (auto& n : entries(mods, true))
            if (exists(mods + L"\\" + n + L"\\reframework\\plugins\\SF6_CostumeSlotsNative.dll"))
                s.fluffy_mod += (s.fluffy_mod.empty() ? L"" : L", ") + n;
    }
    // Fluffy's copies of the game files its mods replace, at the game's root (CrashReport_FMMBACKUP.exe)
    for (auto& n : entries(g, false)) {
        std::wstring up = n;
        for (auto& ch : up) ch = (wchar_t)towupper(ch);
        if (up.find(L"_FMMBACKUP") != std::wstring::npos) ++s.fluffy_backups;
    }
    s.others = !s.other_mods.empty() || !s.fluffy_mod.empty() || s.fluffy_backups > 0 || s.foreign_paks > 0;
    return s;
}

namespace {

// The run's steps, as chosen; the dry pass counts the items, the second acts on them
void run_steps(Run& run, const UninstallScan& scan, const UninstallChoice& ch, void* hwnd) {
    UninstallResult& r = run.r;
    const std::wstring& g = run.game;
    const std::wstring ref = g + L"\\reframework", plugins = ref + L"\\plugins", data = ref + L"\\data";
    if (ch.suite) {
        // 1. the loader's paks and state
        clean_paks(run);
        clean_state(run);
        // 2. the plugins, with the updater's copies; the old Lua scripts
        for (const wchar_t* n : kPlugins) { run.del(plugins + L"\\" + n); run.del_backups(plugins, n); }
        for (const wchar_t* n : kOldLua) run.del(ref + L"\\autorun\\" + n);
        // 3. amd_ags_x64.dll, and the updater's copies of it (the loader's only) and of the game's own the package shipped
        restore_ags(run);
        run.del_backups(g, kAgs, true);
        for (const wchar_t* n : kRootBackedUp) run.del_backups(g, n);
        // 4. the programs at the root, the Manager (the running one once it has exited), the logs, the All-in-One's notes
        for (const wchar_t* n : kRootPrograms) run.del(g + L"\\" + n);
        for (const wchar_t* n : kRootLeftovers) run.del(g + L"\\" + n);
        for (const wchar_t* n : kRootManagers) {
            const std::wstring p = g + L"\\" + n;
            if (!exists(p)) continue;
            if (!same_path(self_exe_path(), p)) { run.del(p); continue; }
            run.tick();
            if (run.dry) continue;
            unsigned long pid = 0;
            std::string why;
            if (pc_delete_after_exit(p, &pid, &why)) {
                r.manager_deferred = true;
                r.removed.push_back(run.rel(p));
                run.line("deleted " + run.rel(p) + " once this Manager has exited (helper " + std::to_string(pid) + ")");
            } else {
                r.errors.push_back(run.rel(p) + ": " + why);
                run.line("delete " + run.rel(p) + ": FAILED, the helper did not start: " + why);
            }
        }
        for (const wchar_t* n : kRootLogs) run.del(g + L"\\" + n);
        for (const wchar_t* n : {L"README.txt", L"modinfo.ini"}) {
            const std::wstring p = g + L"\\" + n;
            if (!exists(p)) continue;
            if (names_the_suite(p)) run.del(p);
            else run.keep(p, "does not name the suite");
        }
        // 5. the updater's state and downloads
        run.del_tree(data + L"\\" + kUpdateData);
    }
    // 6. the mods, the suite's data: into the Recycle Bin when chosen, else kept
    std::vector<std::wstring> mods, own;
    for (const wchar_t* n : kModFolders) mods.push_back(ref + L"\\" + n);
    mods.push_back(g + L"\\" + kHolding);
    for (const wchar_t* n : kDataFolders) own.push_back(data + L"\\" + n);
    for (const wchar_t* n : kDataFiles) own.push_back(data + L"\\" + n);
    std::vector<std::wstring> there;
    for (auto& p : mods) {
        if (ch.mods) { if (exists(p)) there.push_back(p); }
        else if (ch.suite || ch.data) run.keep(p, "mods kept");
    }
    for (auto& p : own) {
        if (ch.data) { if (exists(p)) there.push_back(p); }
        else if (ch.suite || ch.mods) run.keep(p, "player data kept");
    }
    for (size_t k = 0; k < there.size(); ++k) run.tick();
    if (!run.dry && !there.empty()) {
        const std::vector<std::wstring> gone = recycle_paths_now(hwnd, there);
        for (auto& p : there) {
            bool went = false, mod = false;
            for (auto& x : gone) went = went || x == p;
            for (auto& m : mods) mod = mod || m == p;
            if (went) {
                r.recycled.push_back(run.rel(p));
                ++(mod ? r.recycled_mods : r.recycled_data);
                run.line("recycled " + run.rel(p));
                continue;
            }
            r.errors.push_back(run.rel(p) + ": not moved to the Recycle Bin");
            r.in_use.push_back(run.rel(p));
            run.line("recycle " + run.rel(p) + ": FAILED, it stays");
        }
    }
    // 7. REFramework, with the suite only: on the player's word; the player's own put back when the install kept it aside
    if (!ch.suite) return;
    const std::wstring dl = g + L"\\dinput8.dll", backup = g + L"\\" + kRefBackup;
    const bool had = exists(dl) || exists(backup);
    if (!ch.remove_ref) {
        for (const wchar_t* n : kRefFiles) run.keep(g + L"\\" + n, "REFramework kept");
        if (!run.dry && had) r.ref = UninstallResult::RefKept;
        return;
    }
    if (exists(backup)) {
        run.tick();
        if (run.dry) return;
        if (MoveFileExW(long_path_w(backup).c_str(), long_path_w(dl).c_str(), MOVEFILE_REPLACE_EXISTING)) {
            r.ref = UninstallResult::RefRestored;
            run.line("put back " + run.rel(backup) + " -> dinput8.dll (the player's own REFramework; its files stay)");
        } else {
            run.failed(backup, GetLastError(), "put back");
        }
        return;   // REFramework stays (the player's): its files and folders too
    }
    for (const wchar_t* n : kRefFiles) { run.del(g + L"\\" + n); run.del_backups(g, n); }
    if (!run.dry && had) r.ref = UninstallResult::RefRemoved;
    if (ch.data) {
        for (auto& n : entries(g, false)) {
            const bool mine = ieq(n, L"re2_fw_config.txt") || ieq(n, L"reframework_crash.dmp") ||
                              (istarts(n, L"re2_framework_log") && iends(n, L".txt")) ||
                              (istarts(n, L"reframework_") && iends(n, L"files.txt"));
            if (mine) run.del(g + L"\\" + n);
        }
        if (exists(ref)) prune_empty(run, ref);
    }
}

}  // namespace

UninstallResult uninstall_run(const std::wstring& game_dir, const UninstallChoice& ch, int running, void* hwnd,
                              const UninstallProgress& progress) {
    UninstallResult r;
    r.data_kept = !ch.data;
    Run run{trimmed(game_dir), r};
    const std::wstring& g = run.game;
    if (!ch.suite && !ch.mods && !ch.data) { r.refused = "nothing chosen"; return r; }
    if (g.empty() || !is_game_dir(g)) { r.refused = "not a game folder"; return r; }
    if (running >= 0 ? running != 0 : game_process_running()) { r.refused = "game running"; return r; }
    // the loader's paks are not being built (the Manager's build, the game's start): their lock is held for the whole run
    HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\SF6_SlotsLoader_paks");
    if (lock) {
        const DWORD w = WaitForSingleObject(lock, 0);
        if (w != WAIT_OBJECT_0 && w != WAIT_ABANDONED) { CloseHandle(lock); r.refused = "paks being built"; return r; }
    }
    const UninstallScan scan = uninstall_scan(g);
    r.fluffy_mod = scan.fluffy_mod;
    r.hollow = (int)scan.hollow.size();
    r.other_mods = (int)scan.other_mods.size();
    if (scan.hollow_at_risk && (ch.suite || ch.mods) && !ch.hollow_ok) {
        if (lock) { ReleaseMutex(lock); CloseHandle(lock); }
        r.refused = "hollow archives";
        return r;
    }
    // the first pass counts, the second acts
    {
        UninstallResult scratch;
        Run dry{g, scratch};
        dry.dry = true;
        run_steps(dry, scan, ch, hwnd);
        run.total = dry.total;
    }
    run.progress = &progress;
    if (progress) progress(0, run.total);
    log_open(run, ch);
    for (auto& h : scan.hollow) run.line("archive installed by the Manager, only in the costume pak: " + h + (scan.hollow_at_risk ? " (lost)" : ""));
    for (auto& m : scan.other_mods) run.line("other REFramework mod: reframework\\" + to_utf8(m));
    if (!scan.fluffy_mod.empty()) run.line("Fluffy Mod Manager holds a copy of the suite: " + to_utf8(scan.fluffy_mod));
    run_steps(run, scan, ch, hwnd);
    if (lock) { ReleaseMutex(lock); CloseHandle(lock); }
    if (progress) progress(run.total, run.total);
    r.ok = r.errors.empty() && r.ags != UninstallResult::AgsFailed;
    run.line(std::string(r.ok ? "done" : "done with errors") + ": " + std::to_string(r.removed.size()) + " removed, " +
             std::to_string(r.recycled.size()) + " recycled, " + std::to_string(r.kept.size()) + " kept, " +
             std::to_string(r.errors.size()) + " error(s)");
    if (run.log) fclose(run.log);
    return r;
}

void uninstall_verify_steam(UninstallResult& r) {
    if (!r.refused.empty()) return;
    static const wchar_t kUrl[] = L"steam://validate/1364780";   // Street Fighter 6's Steam app id
    wchar_t fake[MAX_PATH * 2];
    const DWORD fn = GetEnvironmentVariableW(L"SF6_MANAGER_FAKE_STEAM", fake, MAX_PATH * 2);
    bool ok = false;
    std::string how;
    if (fn > 0 && fn < MAX_PATH * 2) {   // tests: written down, Steam never asked
        FILE* f = nullptr;
        _wfopen_s(&f, fake, L"ab");
        if (f) { fprintf(f, "%s\n", to_utf8(kUrl).c_str()); fclose(f); ok = true; }
        how = "(SF6_MANAGER_FAKE_STEAM)";
    } else {
        const INT_PTR h = (INT_PTR)ShellExecuteW(nullptr, L"open", kUrl, nullptr, nullptr, SW_SHOWNORMAL);
        ok = h > 32;
        if (!ok) how = "ShellExecute " + std::to_string((long long)h);
    }
    r.steam = ok ? UninstallResult::SteamOpened : UninstallResult::SteamFailed;
    FILE* log = nullptr;
    if (!r.log_path.empty()) _wfopen_s(&log, r.log_path.c_str(), L"ab");
    if (log) {
        fprintf(log, "  Steam's check of the game files %s: %s%s%s\n", ok ? "asked" : "FAILED", to_utf8(kUrl).c_str(), how.empty() ? "" : " ", how.c_str());
        fclose(log);
    }
}

std::string uninstall_scan_json(const UninstallScan& s) {
    std::vector<std::string> others, mods;
    for (auto& m : s.other_mods) others.push_back(to_utf8(m));
    for (auto& m : s.mod_folders) mods.push_back(to_utf8(m));
    return std::string("{\"any\":") + (s.any ? "true" : "false") + ",\"suite\":" + (s.suite ? "true" : "false") + ",\"mods\":" +
           js_list(mods) + ",\"data\":" + (s.data ? "true" : "false") + ",\"ref_backup\":" + (s.ref_backup ? "true" : "false") + ",\"proxy_ours\":" + (s.proxy_ours ? "true" : "false") +
           ",\"ags_real\":" + (s.ags_real ? "true" : "false") + ",\"dinput8\":" + (s.dinput8 ? "true" : "false") +
           ",\"our_paks\":" + std::to_string(s.our_paks) + ",\"hollow\":" + js_list(s.hollow) + ",\"hollow_at_risk\":" +
           (s.hollow_at_risk ? "true" : "false") + ",\"other_mods\":" + js_list(others) + ",\"fluffy\":" + js(to_utf8(s.fluffy_mod)) +
           ",\"fluffy_backups\":" + std::to_string(s.fluffy_backups) + ",\"foreign_paks\":" + std::to_string(s.foreign_paks) +
           ",\"others\":" + (s.others ? "true" : "false") + "}";
}

std::string uninstall_json(const UninstallResult& r) {
    static const char* const kAgsName[] = { "none", "restored", "deleted", "foreign", "failed" };
    static const char* const kSteamName[] = { "none", "opened", "failed" };
    static const char* const kRefName[] = { "none", "kept", "removed", "restored" };
    return std::string("{\"ok\":") + (r.ok ? "true" : "false") + ",\"refused\":" + js(r.refused) + ",\"ags\":\"" + kAgsName[(int)r.ags] +
           "\",\"removed\":" + js_list(r.removed) + ",\"recycled\":" + js_list(r.recycled) + ",\"kept\":" + js_list(r.kept) +
           ",\"errors\":" + js_list(r.errors) + ",\"in_use\":" + js_list(r.in_use) + ",\"data_kept\":" + (r.data_kept ? "true" : "false") +
           ",\"fluffy\":" + js(to_utf8(r.fluffy_mod)) + ",\"hollow\":" + std::to_string(r.hollow) + ",\"other_mods\":" +
           std::to_string(r.other_mods) + ",\"manager_deferred\":" + (r.manager_deferred ? "true" : "false") + ",\"log\":" +
           js(to_utf8(r.log_path)) + ",\"steam\":\"" + kSteamName[(int)r.steam] + "\",\"ref\":\"" + kRefName[(int)r.ref] +
           "\",\"recycled_mods\":" + std::to_string(r.recycled_mods) + ",\"recycled_data\":" + std::to_string(r.recycled_data) + "}";
}
