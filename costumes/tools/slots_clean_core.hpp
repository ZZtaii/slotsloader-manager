// The Slots Loader's runtime footprint in a game folder, and how it is taken out: its patch paks (found by their marker, never
// by number), its state files, and the archives the SF6 OVERDRIVE Manager installed that exist only in its costume pak.
// SF6_SlotsClean.exe (slots_clean.cpp) and SF6 OVERDRIVE MANAGER's Uninstall (tools/sorter/uninstall.cpp) both use these steps,
// so there is one copy of the technique; each one says and logs the steps in its own words. Header only; narrow (ANSI) paths,
// as the loaders' own.
//
// The game reads the patch paks as an unbroken row from patch_001 (a gap gives a black screen, see the launch mutex in
// proxy/slots_proxy.cpp). So a pak of ours is deleted only when no pak that is not ours has a higher number; otherwise it is
// replaced in place by a pak holding only the marker (same name): the row stays unbroken, nothing of ours is loaded, and the
// loader finds it again as its own.
#pragma once

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "hollow_file.hpp"
#include "pak.hpp"

namespace slots_clean {

struct PatchPak { int num; std::string name, path; PatchPakKind kind; uint32_t entries; };

inline bool file_exists(const std::string& p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

inline bool dir_exists(const std::string& p) {
    DWORD a = GetFileAttributesA(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// Every re_chunk_000.pak.patch_NNN.pak of the folder with what it is (classify_patch_pak), by number
inline std::vector<PatchPak> list_patch_paks(const std::string& dir) {
    std::vector<PatchPak> out;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\re_chunk_000.pak.patch_*.pak").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::string name = fd.cFileName;
        size_t ps = name.find("patch_");
        if (ps == std::string::npos) continue;
        PatchPak p{ atoi(name.c_str() + ps + 6), name, dir + "\\" + name, PatchPakKind::Mod, 0 };
        p.kind = classify_patch_pak(p.path.c_str(), &p.entries);
        out.push_back(p);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const PatchPak& a, const PatchPak& b) { return a.num < b.num; });
    return out;
}

// A pak of the costume or the stage loader
inline bool is_ours(const PatchPak& p) { return p.kind == PatchPakKind::Costume || p.kind == PatchPakKind::Stage; }

// The highest number of a pak that is not ours (an unreadable one counts as foreign), 0 when there is none
inline int top_foreign(const std::vector<PatchPak>& paks) {
    int top = 0;
    for (auto& p : paks)
        if (p.kind == PatchPakKind::Mod || p.kind == PatchPakKind::Unreadable) top = (std::max)(top, p.num);
    return top;
}

// What becomes of a pak of ours: deleted when no foreign pak is above it; else left when it is a marker-only pak already, else
// replaced by one (keeps the row unbroken)
enum class PakAction { Delete, KeepMarker, ReplaceMarker };
inline PakAction pak_action(const PatchPak& p, int top_foreign_num) {
    if (p.num > top_foreign_num) return PakAction::Delete;
    return p.entries == 1 ? PakAction::KeepMarker : PakAction::ReplaceMarker;
}

// That step done on the disk: true when done (KeepMarker: nothing to do). A replacement is written beside the pak first
// (<pak>.slotsclean.tmp) and moved over it, so the pak is never half written. False: *err holds Windows' error
inline bool apply_pak_action(const PatchPak& p, PakAction a, DWORD* err) {
    if (err) *err = 0;
    if (a == PakAction::KeepMarker) return true;
    if (a == PakAction::Delete) {
        if (DeleteFileA(p.path.c_str())) return true;
        if (err) *err = GetLastError();
        return false;
    }
    const std::string tmp = p.path + ".slotsclean.tmp";
    if (write_marker_pak(tmp.c_str(), p.kind) && MoveFileExA(tmp.c_str(), p.path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    if (err) *err = GetLastError();
    DeleteFileA(tmp.c_str());
    return false;
}

// The loaders' runtime state (full paths): each registry is written again at the next start. Shipped files (loader\), the
// mods' folders, the player's choices (state.json, overdrive.json, shuffle.json, game_title.*), logs and other data are not in it
inline std::vector<std::string> runtime_state_files(const std::string& game) {
    const std::string costume_data = game + "\\reframework\\data\\SF6_Costumes_Data";
    const std::string stage_data = game + "\\reframework\\data\\SF6_StageSlots_Data";
    const std::string title_data = game + "\\reframework\\data\\SF6_TitleSlots_Data";
    const std::string ui_data = game + "\\reframework\\data\\SF6_UISlots_Data";
    return {
        costume_data + "\\registry.json", costume_data + "\\outfits.json", costume_data + "\\pak_sources.tsv",
        costume_data + "\\pak_sources.prev.tsv", costume_data + "\\loose_probes.tsv", costume_data + "\\build_cache.bin",
        stage_data + "\\registry.json", stage_data + "\\loader\\variants.tsv",
        title_data + "\\registry.json", ui_data + "\\registry.json",
    };
}

inline std::string read_whole(const std::string& path) {
    std::string s;
    if (FILE* f = fopen(path.c_str(), "rb")) {
        char buf[8192]; size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
        fclose(f);
    }
    return s;
}

// The first line of a small text file, without its line end and trailing blanks ("" when the file is not there)
inline std::string read_first_line(const std::string& path) {
    std::string s;
    if (FILE* f = fopen(path.c_str(), "rb")) {
        char buf[1024]; size_t n = fread(buf, 1, sizeof(buf) - 1, f); fclose(f);
        s.assign(buf, n);
    }
    size_t e = s.find_first_of("\r\n");
    if (e != std::string::npos) s.resize(e);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    return s;
}

// Fluffy Mod Manager's folder as the costume loader wrote it (SF6_Costumes_Data\fluffy_location.txt), "" when not known
inline std::string fluffy_folder(const std::string& game) {
    return read_first_line(game + "\\reframework\\data\\SF6_Costumes_Data\\fluffy_location.txt");
}

inline std::wstring wide_path(const std::string& s) {
    std::wstring w(s.begin(), s.end());
    if (w.size() > 240 && w.compare(0, 4, L"\\\\?\\") != 0) w = L"\\\\?\\" + w;
    return w;
}

// The archives the Manager installed that are emptied on the disk (the costume pak holds their files: SF6_Costumes_Data\
// hollow_archives.txt, overdrive_installed.json): from hollow_archives.txt (a listed archive that is gone from its place counts:
// the Manager's Undo window) and from the sparse archives of overdrive_installed.json whose bytes are zeros past their head.
// Paths relative to reframework\ ("costume_mods/Ryu/x.zip"). Deleting the costume pak or its list loses them for good.
inline std::vector<std::string> hollow_installed_archives(const std::string& game, const std::string& costume_data) {
    std::vector<std::string> out;
    auto add = [&](const std::string& rel) {
        for (auto& o : out) if (_stricmp(o.c_str(), rel.c_str()) == 0) return;
        out.push_back(rel);
    };
    auto full_of = [&](std::string rel) { for (auto& c : rel) if (c == '/') c = '\\'; return game + "\\reframework\\" + rel; };
    const std::string list = read_whole(costume_data + "\\hollow_archives.txt");
    for (size_t a = 0; a < list.size();) {
        size_t b = list.find('\n', a);
        if (b == std::string::npos) b = list.size();
        std::string l = list.substr(a, b - a);
        a = b + 1;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        const size_t bar = l.find('|');
        if (bar == std::string::npos || bar == 0) continue;
        const std::string rel = l.substr(0, bar), path = full_of(rel);
        if (!file_exists(path) || hollow::tail_is_zero(wide_path(path))) add(rel);
    }
    const std::string js = read_whole(costume_data + "\\overdrive_installed.json");
    for (size_t p = 0; (p = js.find("\"path\"", p)) != std::string::npos;) {
        p += 6;
        const size_t q1 = js.find('"', js.find(':', p));
        if (q1 == std::string::npos) break;
        const size_t q2 = js.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        std::string rel = js.substr(q1 + 1, q2 - q1 - 1);
        p = q2;
        for (auto& c : rel) if (c == '\\') c = '/';
        const std::string path = full_of(rel);
        uint64_t sz = 0;
        if (file_exists(path) && hollow::is_sparse(wide_path(path), &sz) && sz > hollow::kKeepHead && hollow::tail_is_zero(wide_path(path))) add(rel);
    }
    return out;
}

}  // namespace slots_clean
