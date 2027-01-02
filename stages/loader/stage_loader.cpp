// Stage slots: startup pass. See stage_loader.hpp.

#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wctype.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "archive.hpp"
#include "cache_dirs.hpp"
#include "pak.hpp"
#include "patch.hpp"          // texture_mip_check, shared with the costume loader
#include "crc_migrations.hpp" // old type signatures of stage mods made before a game update, shared with the costume loader
#include "preview_tex.hpp"
#include "stage_classify.hpp"
#include "stage_loader.hpp"
#include "stage_log.hpp"
#include "title_slots.hpp"
#include "music_slots.hpp"
#include "title_audio.hpp"
#include "sound_mods.hpp"
#include "vfx_mods.hpp"
#include "vfx_colour_table.hpp"  // the Color Mod's colour tables: every fighter's colour slots
#include "ui_slots.hpp"
#include "pic_cache.hpp"
#include "build_progress.hpp"
#include "mod_name.hpp"

namespace {

const char* STAGE_MARKER = STAGE_SLOTS_MARKER;
const char* COSTUME_MARKER = COSTUME_SLOTS_MARKER;
// Part of the fingerprint: bump it when the pak layout, the preview conversion or the checks of the
// mods' files change. 5: GUI files kept out of the redirection. 7: tile / variation guess and banner source in the table,
// previews from the mod's own menu pictures first. 8: a stage the mod only lends files to its scenes is no variant of its own
// (its files go with the stage that uses them, "B" lines), the stages' root level scenes in the table ("L" lines). 9: a stage
// mod's add-ons (music options) are looks of its variant (its redirects with theirs over them, no pictures of their own,
// "look_of" in the table and the registry). 10: a music option is no look nor variation but an added track (music_slots.hpp
// StageSong), its former look's key moved to its mod's variant ("M" lines, "moved" in the registry). 11: the mods' scenes,
// prefabs and user files brought to the current type signatures (crc_migrations.hpp; a new row there bumps this too).
const char* FORMAT_VERSION = "stageslots-11";
const char* FORMAT_WITH_STAGES = "stageslots-12";     // 12: a texture with a broken mip table rebuilt (24/12); a folder without a stage mod keeps its pak
// The game's menu pictures (stage select image and thumbnail, arcade images, their prefabs...)
const char* GUI_PREFIX = "natives/stm/product/gui/";
const char* TEX_SUFFIX = ".tex.241101895";

// ---------------------------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------------------------

std::wstring lower_w(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
std::string lower_a(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

bool ends_with(const std::wstring& s, const wchar_t* suf) {
    size_t n = wcslen(suf);
    return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, suf) == 0;
}

uint64_t fnv64(const std::string& s, uint64_t h = 1469598103934665603ull) {
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    return h;
}

std::string hex16(uint64_t v) {
    char b[17];
    sprintf_s(b, "%016llx", (unsigned long long)v);
    return b;
}

// Mod trees go deep (natives\stm\product\environment\props\resource\sm0x\...): under the archive
// cache their paths pass MAX_PATH, so file calls take the \\?\ form of long absolute paths.
std::wstring lp(const std::wstring& p) {
    if (p.size() < MAX_PATH - 12 || p.compare(0, 4, L"\\\\?\\") == 0 || p.size() < 3 || p[1] != L':') return p;
    std::wstring q = L"\\\\?\\" + p;
    for (auto& c : q) if (c == L'/') c = L'\\';
    return q;
}

bool file_exists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(lp(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool dir_exists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(lp(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring leaf(const std::wstring& p) {
    size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? p : p.substr(s + 1);
}

std::wstring stem(const std::wstring& name) {
    size_t d = name.find_last_of(L'.');
    return d == std::wstring::npos || d == 0 ? name : name.substr(0, d);
}

bool read_file(const std::wstring& p, std::vector<uint8_t>& out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(p).c_str(), L"rb") != 0 || !f) return false;
    _fseeki64(f, 0, SEEK_END);
    long long n = _ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
    out.resize(n > 0 ? (size_t)n : 0);
    bool ok = n <= 0 || fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}

// Written next to the target then moved over it: a reader never sees half a file.
bool write_text(const std::wstring& p, const std::string& text) {
    std::wstring tmp = p + L".tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmp.c_str(), L"wb") != 0 || !f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = fclose(f) == 0 && ok;
    return ok && MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
}

struct DirEntry { std::wstring name; bool dir; uint64_t size; uint64_t mtime; };

std::vector<DirEntry> list_dir(const std::wstring& dir) {
    std::vector<DirEntry> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(lp(dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        DirEntry e;
        e.name = fd.cFileName;
        e.dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        e.size = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        e.mtime = ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        out.push_back(e);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    return out;
}

bool delete_with_retry(const std::wstring& p) {
    for (int i = 0; i < 20; ++i) {
        if (DeleteFileW(p.c_str())) return true;
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return true;
        Sleep(500);
    }
    return false;
}

// PakWriter takes a narrow path: the short form of the folder keeps it ASCII.
std::string ascii_path(const std::wstring& dir, const std::wstring& file) {
    wchar_t sh[MAX_PATH * 2];
    DWORD n = GetShortPathNameW(dir.c_str(), sh, MAX_PATH * 2);
    std::wstring d = (n > 0 && n < MAX_PATH * 2) ? std::wstring(sh) : dir;
    std::wstring full = d + L"\\" + file;
    char buf[MAX_PATH * 4];
    int m = WideCharToMultiByte(CP_ACP, 0, full.c_str(), -1, buf, sizeof(buf), nullptr, nullptr);
    return m > 0 ? std::string(buf) : std::string();
}

std::string json_escape(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; sprintf_s(b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o;
}

std::string tsv_clean(std::string s) {
    for (auto& c : s) if (c == '\t' || c == '\r' || c == '\n') c = ' ';
    return s;
}

// ---------------------------------------------------------------------------------------------
// KPKA index (wide paths; entries are copied raw, never decompressed)
// ---------------------------------------------------------------------------------------------

struct KpkaEntry { uint64_t hash; int64_t offset, csize, dsize, attrib; };

bool kpka_index(FILE* f, std::vector<KpkaEntry>& out) {
    #pragma pack(push, 1)
    struct Header { uint32_t magic; uint8_t major, minor; int16_t feature; uint32_t count, fingerprint; } h;
    struct Entry { uint32_t lo, hi; int64_t offset, csize, dsize, attrib, checksum; };
    #pragma pack(pop)
    if (fread(&h, 1, sizeof(h), f) != sizeof(h)) return false;
    if (h.magic != 0x414B504B || h.major != 4 || h.feature != 0 || h.count > 4000000) return false;
    std::vector<Entry> raw(h.count);
    if (h.count && fread(raw.data(), sizeof(Entry), h.count, f) != h.count) return false;
    out.clear();
    out.reserve(h.count);
    for (auto& e : raw) out.push_back({ ((uint64_t)e.hi << 32) | e.lo, e.offset, e.csize, e.dsize, e.attrib });
    return true;
}

// ---------------------------------------------------------------------------------------------
// The game's patch paks: mods, ours, the costume loader's
// ---------------------------------------------------------------------------------------------

enum class PakKind { Mod, Stage, Costume };
struct PatchPak { int num; std::wstring path; PakKind kind; size_t entries; };

std::wstring patch_path(const std::wstring& game_dir, int num) {
    wchar_t b[64];
    swprintf_s(b, L"re_chunk_000.pak.patch_%03d.pak", num);
    return game_dir + L"\\" + b;
}

std::vector<PatchPak> classify_patch_paks(const std::wstring& game_dir) {
    std::vector<PatchPak> out;
    const uint64_t stage_h = pak_path_hash(std::string_view(STAGE_MARKER));
    const uint64_t costume_h = pak_path_hash(std::string_view(COSTUME_MARKER));
    for (auto& e : list_dir(game_dir)) {
        if (e.dir || _wcsnicmp(e.name.c_str(), L"re_chunk_000.pak.patch_", 23) != 0 || !ends_with(e.name, L".pak")) continue;
        int num = _wtoi(e.name.c_str() + 23);
        if (num <= 0) continue;
        std::wstring p = game_dir + L"\\" + e.name;
        {   // an update in place of the costume pak cut short: the pak as it was, before it is read (pak.hpp)
            const std::string ap = ascii_path(game_dir, e.name);
            if (!ap.empty()) pak_undo_apply(ap.c_str());
        }
        PakKind kind = PakKind::Mod;
        size_t entries = 0;
        FILE* f = nullptr;
        if (_wfopen_s(&f, p.c_str(), L"rb") == 0 && f) {
            std::vector<KpkaEntry> idx;
            if (kpka_index(f, idx)) {
                entries = idx.size();
                for (auto& k : idx) {
                    if (k.hash == stage_h) { kind = PakKind::Stage; break; }
                    if (k.hash == costume_h) { kind = PakKind::Costume; break; }
                }
            }
            fclose(f);
        }
        out.push_back({ num, p, kind, entries });
    }
    std::sort(out.begin(), out.end(), [](const PatchPak& a, const PatchPak& b) { return a.num < b.num; });
    return out;
}

// ---------------------------------------------------------------------------------------------
// Stage index: every vanilla path that belongs to a stage, hashed -> its stage code
// ---------------------------------------------------------------------------------------------

bool ess_code_in(const std::string& p, std::string& code) {
    for (size_t i = 0; i + 10 <= p.size(); ++i) {
        if (p[i] != 'e' || p[i + 1] != 's' || p[i + 2] != 's') continue;
        bool ok = true;
        for (int k = 3; k < 7; ++k) ok = ok && isdigit((unsigned char)p[i + k]);
        ok = ok && p[i + 7] == '_' && isdigit((unsigned char)p[i + 8]) && isdigit((unsigned char)p[i + 9]);
        if (ok) { code = p.substr(i, 10); return true; }
    }
    return false;
}

uint32_t stage_id_of(const std::string& ess) {
    return (uint32_t)atoi(ess.substr(3, 4).c_str()) * 100 + (uint32_t)atoi(ess.substr(8, 2).c_str());
}

// gui: the paths of the index under GUI_PREFIX, by hash (a pak entry has no path of its own); paths: every path, by hash
// (lower case: the tile / variation guess of a pak's entries)
bool load_stage_index(const std::wstring& path, std::unordered_map<uint64_t, std::string>& out,
                      std::unordered_map<uint64_t, std::string>& gui, std::unordered_map<uint64_t, std::string>& paths) {
    std::vector<uint8_t> data;
    if (!read_file(path, data)) return false;
    std::string text(data.begin(), data.end());
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        std::string code;
        if (line.empty() || !ess_code_in(line, code)) continue;
        const uint64_t h = pak_path_hash(std::string_view(line));
        out[h] = code;
        paths[h] = lower_a(line);
        if (lower_a(line).compare(0, strlen(GUI_PREFIX), GUI_PREFIX) == 0) gui[h] = line;
    }
    return !out.empty();
}

// ---------------------------------------------------------------------------------------------
// Mods: sources (what sits in stage_mods) and options (what the game would install)
// ---------------------------------------------------------------------------------------------

// path: natives trees only, in lower case (cased: as in the archive); file: where it is on disk (natives trees only), to read it
// later when listed without its data
struct OptFile {
    uint64_t hash = 0; std::vector<uint8_t> data; int64_t attrib = 0; int64_t dsize = 0; std::string path; std::wstring file; std::string cased;
    int64_t pak_offset = -1, csize = 0;        // listed from a pak (title packs): its data is csize bytes at pak_offset of file, stored as attrib says
};
struct Option {
    std::string name, author, bundle, rel;     // bundle: Fluffy's nameAsBundle
    std::wstring screenshot;
    std::vector<OptFile> files;
    std::string modinfo;                       // its modinfo.ini's text (UI packs only)
    std::string addon_for, requires_;          // AddonFor, Requires (a stage mod's add-ons: stage_classify.hpp stage_addon_parents)
    bool dummy = false;                        // DummyMod=True
    int priority = 0;                          // MenuPriority (Fluffy lists the higher first)
    bool named = false;                        // its name is its modinfo.ini's (else its folder's or archive's)
    std::string shown;                         // sound mods: the name the player knows it by (its modinfo's, else its archive's or folder's)
};

bool is_image(const std::wstring& n) {
    return ends_with(n, L".png") || ends_with(n, L".jpg") || ends_with(n, L".jpeg");
}

bool archive_keep(const std::wstring& entry) {
    std::wstring l = lower_w(entry);
    return l.find(L"natives/") != std::wstring::npos || ends_with(l, L".pak") || ends_with(l, L".ini") || is_image(l);
}

void read_modinfo(const std::wstring& dir, Option& opt) {
    std::string& name = opt.name;
    std::string& author = opt.author;
    std::string& bundle = opt.bundle;
    std::wstring& screenshot = opt.screenshot;
    std::vector<uint8_t> data;
    if (!read_file(dir + L"\\modinfo.ini", data)) return;
    std::string text(data.begin(), data.end());
    if (text.size() >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF) text.erase(0, 3);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = lower_a(line.substr(0, eq)), v = line.substr(eq + 1);
        while (!k.empty() && k.back() == ' ') k.pop_back();
        while (!v.empty() && v.front() == ' ') v.erase(0, 1);
        if (k == "name" && !v.empty()) name = v;
        else if (k == "author") author = v;
        else if (k == "nameasbundle") bundle = v;
        else if (k == "screenshot" && !v.empty()) screenshot = dir + L"\\" + widen(v);
        else if (k == "addonfor") opt.addon_for = v;
        else if (k == "requires") opt.requires_ = v;
        else if (k == "dummymod") opt.dummy = lower_a(v) == "true" || v == "1";
        else if (k == "menupriority") opt.priority = int(strtol(v.c_str(), nullptr, 10));
    }
}

// read: false lists the files without reading them (dsize is the size on disk; title packs: only the chosen one is read)
// cased: rel in the archive's case ("": rel), for the resource paths the plugin is given (UI packs)
void add_natives(const std::wstring& dir, const std::string& rel, Option& opt, bool read = true, const std::string& cased = std::string()) {
    for (auto& e : list_dir(dir)) {
        std::wstring full = dir + L"\\" + e.name;
        std::string r = rel + "/" + lower_a(narrow(e.name));
        std::string c = (cased.empty() ? rel : cased) + "/" + narrow(e.name);
        if (e.dir) { add_natives(full, r, opt, read, c); continue; }
        OptFile f;
        if (read && !read_file(full, f.data)) { slog("  cannot read %s", narrow(full).c_str()); continue; }
        f.hash = pak_path_hash(std::string_view(r));
        f.attrib = 0;
        f.dsize = read ? (int64_t)f.data.size() : (int64_t)e.size;
        f.path = r;
        f.file = full;
        f.cased = c;
        opt.files.push_back(std::move(f));
    }
}

// A pak's entries listed, not read (title packs: only the chosen pack is read). Their paths are not known yet (a pak keeps hashes):
// name_pak_files gives them.
void list_pak(const std::wstring& path, Option& opt) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(path).c_str(), L"rb") != 0 || !f) { slog("  cannot open %s", narrow(path).c_str()); return; }
    std::vector<KpkaEntry> idx;
    const bool ok = kpka_index(f, idx);
    fclose(f);
    if (!ok) { slog("  not a readable pak: %s", narrow(path).c_str()); return; }
    for (auto& k : idx) {
        OptFile of;
        of.hash = k.hash;
        of.attrib = k.attrib;
        of.dsize = k.dsize;
        of.file = path;
        of.pak_offset = k.offset;
        of.csize = k.csize;
        opt.files.push_back(std::move(of));
    }
}

// The data of a listed file: from its pak (as stored there: attrib and dsize stay the entry's) or its file on disk
bool read_listed(OptFile& f) {
    if (f.pak_offset < 0) {
        if (!read_file(f.file, f.data)) return false;
        f.dsize = (int64_t)f.data.size();
        return true;
    }
    FILE* h = nullptr;
    if (_wfopen_s(&h, lp(f.file).c_str(), L"rb") != 0 || !h) return false;
    f.data.resize((size_t)f.csize);
    const bool ok = _fseeki64(h, f.pak_offset, SEEK_SET) == 0 && fread(f.data.data(), 1, f.data.size(), h) == f.data.size();
    fclose(h);
    if (!ok) f.data.clear();
    return ok;
}

void add_pak(const std::wstring& path, Option& opt) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(path).c_str(), L"rb") != 0 || !f) { slog("  cannot open %s", narrow(path).c_str()); return; }
    std::vector<KpkaEntry> idx;
    if (!kpka_index(f, idx)) { slog("  not a readable pak: %s", narrow(path).c_str()); fclose(f); return; }
    for (auto& k : idx) {
        OptFile of;
        of.hash = k.hash;
        of.attrib = k.attrib;
        of.dsize = k.dsize;
        of.data.resize((size_t)k.csize);
        if (_fseeki64(f, k.offset, SEEK_SET) != 0 || fread(of.data.data(), 1, of.data.size(), f) != of.data.size()) {
            slog("  truncated entry in %s", narrow(path).c_str());
            continue;
        }
        opt.files.push_back(std::move(of));
    }
    fclose(f);
}

// A folder holding a .pak or a natives tree is one option, as Fluffy Mod Manager installs it;
// otherwise its sub-folders are looked at (bundles: one option per sub-folder).
// read: false lists the files without reading them (title packs, UI packs, the Mod Sorter's probe); a .pak is then left out,
// unless list_paks (title packs): its entries listed too (list_pak; their paths found afterwards, name_pak_files).
// nodes (UI packs, ui_slots.hpp): a folder holding only a modinfo.ini is an option too (a Fluffy title, DummyMod), its text is
// kept, and the folders beside an option's natives tree are looked at as well (some add-ons sit inside their parent's folder).
// titles (stage mods): such a folder's modinfo goes there instead (a DummyMod title an add-on's AddonFor may name, 11/12).
void collect_options(const std::wstring& dir, const std::string& rel, const std::string& default_name,
                     bool is_root, int depth, std::vector<Option>& out, bool read = true, bool nodes = false, bool list_paks = false,
                     std::vector<Option>* titles = nullptr) {
    auto entries = list_dir(dir);
    bool has_pak = false, has_natives = false, has_info = false, pak_left = false;
    for (auto& e : entries) {
        if (!e.dir && ends_with(e.name, L".pak")) (read || list_paks ? has_pak : pak_left) = true;
        if (e.dir && _wcsicmp(e.name.c_str(), L"natives") == 0) has_natives = true;
        if (!e.dir && _wcsicmp(e.name.c_str(), L"modinfo.ini") == 0) has_info = true;
    }
    if (nodes && pak_left) slog("  ui_mods: %s: a .pak inside is not read", rel.c_str());
    if (titles && has_info && !has_pak && !has_natives) {
        Option t;
        t.rel = rel;
        read_modinfo(dir, t);
        if (!t.name.empty()) titles->push_back(std::move(t));
    }
    if (has_pak || has_natives || (nodes && has_info)) {
        Option opt;
        opt.rel = rel;
        read_modinfo(dir, opt);
        opt.named = !opt.name.empty();
        if (opt.name.empty()) opt.name = is_root ? default_name : narrow(leaf(dir));
        if (!opt.screenshot.empty() && !file_exists(opt.screenshot)) opt.screenshot.clear();
        for (auto& e : entries) {
            if (opt.screenshot.empty() && !e.dir && is_image(e.name)) opt.screenshot = dir + L"\\" + e.name;
            if (!e.dir && ends_with(e.name, L".pak")) {
                if (read) add_pak(dir + L"\\" + e.name, opt);
                else if (list_paks) list_pak(dir + L"\\" + e.name, opt);
            }
            if (e.dir && _wcsicmp(e.name.c_str(), L"natives") == 0) add_natives(dir + L"\\" + e.name, "natives", opt, read);
        }
        if (nodes && has_info) {
            std::vector<uint8_t> text;
            if (read_file(dir + L"\\modinfo.ini", text)) opt.modinfo.assign(text.begin(), text.end());
        }
        out.push_back(std::move(opt));
        if (!nodes) return;
    }
    if (depth >= 6) return;
    for (auto& e : entries) {
        if (!e.dir || e.name[0] == L'.' || (nodes && _wcsicmp(e.name.c_str(), L"natives") == 0)) continue;
        collect_options(dir + L"\\" + e.name, rel + "/" + narrow(e.name), default_name, false, depth + 1, out, read, nodes, list_paks, titles);
    }
}

// A texture whose mip table is inconsistent never finishes loading, and every screen that shows it
// waits for it forever: Stage Lighting Overhaul's Training Room previews (1920x480, 9 levels, the
// last three declared with fractional-block row pitches) hung the game on its way to the Fighting
// Ground menu, which loads Training Room's pictures, whenever one of them was selected (reproduced,
// then gone with the repair, 2026-10-02). Repaired the way the costume loader
// repairs costume textures, else written again level by level (texture_rebuild); one that stays inconsistent is
// left out of the option, so the game's own file is served in its place. Never when the game has none (of_game,
// when given, says so): a file nobody serves is waited for forever too. Seen 24/12/2026: Bleak Falls Barrow's
// bf_aurora.tex, a file of the mod's own whose table ends 16 bytes past the file, left out: Training Room never
// loaded, a Ranked match with it; rebuilt, it loads in 4 seconds.
void check_textures(Option& opt, const std::function<bool(const OptFile&)>& of_game = {}) {
    int repaired = 0, dropped = 0, kept = 0;
    for (size_t i = 0; i < opt.files.size();) {
        OptFile& f = opt.files[i];
        const int comp = int(f.attrib & 0xFF);
        // A stored file that is not a texture is not copied (a title pack's movies are tens of MB)
        if (!comp && (f.data.size() < 4 || memcmp(f.data.data(), "TEX\0", 4) != 0)) { ++i; continue; }
        std::vector<uint8_t> plain = comp ? pak_decompress(f.data, comp, f.dsize) : f.data;
        if (plain.size() < 4 || memcmp(plain.data(), "TEX\0", 4) != 0) { ++i; continue; }
        int fixed = 0;
        int bad = texture_mip_check(plain, true, &fixed);
        if (bad && texture_rebuild(plain)) { bad = 0; ++fixed; }
        if (bad && of_game && !of_game(f)) { ++kept; ++i; continue; }
        if (bad) {
            opt.files.erase(opt.files.begin() + i);
            ++dropped;
            continue;
        }
        if (fixed) {
            f.dsize = (int64_t)plain.size();
            f.data = std::move(plain);
            f.attrib = 0;
            ++repaired;
        }
        ++i;
    }
    if (repaired) slog("  %s: %d texture(s) with a wrong mip table, repaired", opt.rel.c_str(), repaired);
    if (kept) slog("  %s: %d texture(s) with a mip table that cannot be repaired, served as they are (the game has none of its own)", opt.rel.c_str(), kept);
    if (dropped) slog("  %s: %d texture(s) with a mip table that cannot be repaired, left out (the game's own is used)",
                      opt.rel.c_str(), dropped);
}

struct Source { std::wstring name, path; bool dir; ArchiveKind archive; uint64_t size, mtime; };

std::vector<Source> list_sources(const std::wstring& mods_dir) {
    std::vector<Source> out;
    for (auto& e : list_dir(mods_dir)) {
        if (e.name[0] == L'.') continue;
        Source s{ e.name, mods_dir + L"\\" + e.name, e.dir, ArchiveKind::None, e.size, e.mtime };
        if (!e.dir) {
            s.archive = archive_sniff(s.path);
            if (s.archive == ArchiveKind::None && !ends_with(e.name, L".pak")) continue;   // notes, images...
        }
        out.push_back(s);
    }
    return out;
}

void fingerprint_dir(const std::wstring& dir, const std::string& rel, std::string& acc) {
    for (auto& e : list_dir(dir)) {
        std::string r = rel + "/" + narrow(e.name);
        if (e.dir) fingerprint_dir(dir + L"\\" + e.name, r, acc);
        else acc += r + "|" + std::to_string(e.size) + "|" + std::to_string(e.mtime) + "\n";
    }
}

// title: the title packs' part (scan_titles), "" without title_mods: the fingerprint is then the one it always was
std::string compute_fingerprint(const std::vector<Source>& sources, const std::wstring& index_path, const std::string& title) {
    std::string acc = sources.empty() ? FORMAT_VERSION : FORMAT_WITH_STAGES;
    acc += "\n";
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(index_path.c_str(), GetFileExInfoStandard, &fa))
        acc += "index|" + std::to_string(fa.nFileSizeLow) + "|" + std::to_string(fa.ftLastWriteTime.dwLowDateTime) + "\n";
    for (auto& s : sources) {
        std::string n = narrow(s.name);
        if (s.dir) fingerprint_dir(s.path, n, acc);
        else acc += n + "|" + std::to_string(s.size) + "|" + std::to_string(s.mtime) + "\n";
    }
    acc += title;
    return hex16(fnv64(acc));
}

// Archives are unpacked once into stage_mods\.cache\<key>\ (title_mods, ui_mods: the same), reused while the archive is unchanged.
// The keys asked for in a pass, per cache folder (lower case): what prune_archive_caches keeps once the pass completed.
std::map<std::wstring, std::set<std::wstring>> g_unpacked;

bool unpack_archive(const Source& s, const std::wstring& cache_root, std::wstring& out_dir) {
    std::string key = hex16(fnv64(narrow(s.name) + "|" + std::to_string(s.size) + "|" + std::to_string(s.mtime)));
    g_unpacked[lower_w(cache_root)].insert(widen(key));
    out_dir = cache_root + L"\\" + widen(key);
    std::wstring done = out_dir + L"\\.complete";
    if (file_exists(done)) return true;
    CreateDirectoryW(cache_root.c_str(), nullptr);
    SetFileAttributesW(cache_root.c_str(), FILE_ATTRIBUTE_HIDDEN);
    CreateDirectoryW(out_dir.c_str(), nullptr);
    ArchiveResult r = archive_extract(s.path, out_dir, archive_keep);
    if (!r.ok) { slog("  %s: cannot unpack (%s)", narrow(s.name).c_str(), r.error.c_str()); return false; }
    slog("  %s: unpacked %d files (%.1f MB)", narrow(s.name).c_str(), r.files_written, r.bytes_written / 1048576.0);
    write_text(done, "ok\n");
    return true;
}

// ---------------------------------------------------------------------------------------------
// Saved table (variants.tsv)
// ---------------------------------------------------------------------------------------------

std::vector<std::pair<uint64_t, uint32_t>> g_roots;   // stage_loader_roots: saved with the table ("L" lines)
// A music option's former look key -> its mod's variant of that stage (stageslots-10: the option became an added track): saved with
// the table ("M" lines), in registry.json's "moved" (the plugin moves a saved choice of the old key to its tile)
std::vector<std::pair<std::string, std::string>> g_moved;

bool load_table(const std::wstring& path, std::string& fingerprint, size_t& pak_entries, std::vector<StageVariant>& out,
                std::vector<std::pair<uint64_t, uint32_t>>& roots, std::vector<std::pair<std::string, std::string>>& moved) {
    std::vector<uint8_t> data;
    if (!read_file(path, data)) return false;
    std::string text(data.begin(), data.end());
    std::unordered_map<std::string, size_t> by_key;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        std::vector<std::string> f;
        size_t a = 0;
        for (;;) {
            size_t t = line.find('\t', a);
            f.push_back(line.substr(a, t == std::string::npos ? std::string::npos : t - a));
            if (t == std::string::npos) break;
            a = t + 1;
        }
        if (f[0] == "#fingerprint" && f.size() >= 2) fingerprint = f[1];
        else if (f[0] == "#pak" && f.size() >= 2) pak_entries = static_cast<size_t>(strtoull(f[1].c_str(), nullptr, 10));
        else if (f[0] == "V" && f.size() >= 8) {
            StageVariant v;
            v.key = f[1];
            v.stage_id = (uint32_t)strtoul(f[2].c_str(), nullptr, 10);
            v.ess = f[3];
            v.has_preview = f[4] == "1";
            v.name = f[5];
            v.author = f[6];
            v.source = f[7];
            if (f.size() >= 9) v.bundle = f[8];
            if (f.size() >= 10) v.has_thumb = f[9] == "1";
            if (f.size() >= 11) v.tile_auto = f[10] == "tile";
            if (f.size() >= 12) v.reason_auto = f[11];
            if (f.size() >= 13) v.banner = f[12];
            if (f.size() >= 14) v.look_of = f[13];
            by_key[v.key] = out.size();
            out.push_back(v);
        } else if ((f[0] == "R" || f[0] == "B") && f.size() >= 4) {
            auto it = by_key.find(f[1]);
            if (it == by_key.end()) continue;
            auto& list = f[0] == "R" ? out[it->second].redirects : out[it->second].borrowed;
            list.push_back({ strtoull(f[2].c_str(), nullptr, 16), strtoull(f[3].c_str(), nullptr, 16) });
        } else if (f[0] == "L" && f.size() >= 3) {
            roots.push_back({ strtoull(f[1].c_str(), nullptr, 16), (uint32_t)strtoul(f[2].c_str(), nullptr, 10) });
        } else if (f[0] == "M" && f.size() >= 3) {
            moved.push_back({ f[1], f[2] });
        }
    }
    return !fingerprint.empty();
}

// variants.tsv: the build's result (the mod's own names, the automatic tile / variation guess)
bool save_table(const std::wstring& data_dir, const std::string& fingerprint, size_t pak_entries, const std::vector<StageVariant>& vars,
                const std::vector<std::pair<uint64_t, uint32_t>>& roots, const std::vector<std::pair<std::string, std::string>>& moved) {
    std::string tsv = "#fingerprint\t" + fingerprint + "\n#pak\t" + std::to_string(pak_entries) + "\n";
    for (auto& [h, id] : roots) tsv += "L\t" + hex16(h) + "\t" + std::to_string(id) + "\n";
    for (auto& [from, to] : moved) tsv += "M\t" + from + "\t" + to + "\n";
    for (auto& v : vars) {
        tsv += "V\t" + v.key + "\t" + std::to_string(v.stage_id) + "\t" + v.ess + "\t" + (v.has_preview ? "1" : "0") + "\t" +
               tsv_clean(v.mod_name.empty() ? v.name : v.mod_name) + "\t" + tsv_clean(v.author) + "\t" + tsv_clean(v.source) + "\t" +
               tsv_clean(v.bundle) + "\t" + (v.has_thumb ? "1" : "0") + "\t" + (v.tile_auto ? "tile" : "variation") + "\t" +
               tsv_clean(v.reason_auto) + "\t" + tsv_clean(v.banner) + "\t" + v.look_of + "\n";
        for (auto& r : v.redirects) tsv += "R\t" + v.key + "\t" + hex16(r.first) + "\t" + hex16(r.second) + "\n";
        for (auto& r : v.borrowed) tsv += "B\t" + v.key + "\t" + hex16(r.first) + "\t" + hex16(r.second) + "\n";
    }
    return write_text(data_dir + L"\\loader\\variants.tsv", tsv);
}

// stage_slots.ini on the variants (tile / variation, name): the automatic guess unless a section names the variant. The
// template is written when the file does not exist.
void apply_overrides(const std::wstring& mods_dir, std::vector<StageVariant>& vars) {
    const std::wstring ini = mods_dir + L"\\stage_slots.ini";
    std::vector<uint8_t> data;
    if (!read_file(ini, data)) {
        if (write_text(ini, kStageOverridesTemplate)) slog("  wrote stage_slots.ini (template: tile / variation and names per mod)");
    }
    std::vector<std::string> bad;
    const auto list = parse_stage_overrides(std::string(data.begin(), data.end()), &bad);
    for (auto& b : bad) slog("  stage_slots.ini: line not understood, ignored: %s", b.c_str());
    // a bundle name two variants of one source carry is no tile's name (stage_classify.hpp tidy_tile_name)
    auto bundle_id = [](const StageVariant& v) { return lower_a(v.source.substr(0, v.source.find('/'))) + "|" + lower_a(v.bundle); };
    std::map<std::string, int> bundled;
    for (auto& v : vars) if (v.look_of.empty() && !v.bundle.empty()) ++bundled[bundle_id(v)];
    int changed = 0, tidied = 0;
    std::vector<TileName> names;                    // the tiles' names, before and tidied (tidy_without_clash)
    std::vector<StageVariant*> named;
    for (auto& v : vars) {
        if (!v.mod_name.empty()) { v.name = v.mod_name; v.mod_name.clear(); }
        v.tile = v.tile_auto;
        v.kind_reason = v.reason_auto;
        // a tile's name as shown when the ini gives none; a section written with it or with the mod's own name names the variant
        const std::string shown = v.look_of.empty() ? tidy_tile_name(v.name, v.bundle.empty() || bundled[bundle_id(v)] > 1 ? std::string() : v.bundle) : v.name;
        const StageOverride* o = find_stage_override(list, v.key, v.name, v.source, shown);
        if (o) {
            if (!o->kind.empty() && (o->kind == "tile") != v.tile_auto && v.look_of.empty()) {
                v.tile = o->kind == "tile";
                v.kind_reason = "stage_slots.ini [" + o->section + "] (guess: " + (v.tile_auto ? "tile, " : "variation, ") + v.reason_auto + ")";
                ++changed;
            }
            if (!o->name.empty() && o->name != v.name) {
                v.mod_name = v.name;
                v.name = o->name;
                ++changed;
            }
        }
        if (v.tile && v.look_of.empty()) {
            names.push_back({ v.stage_id, v.name, !o || o->name.empty() ? shown : v.name });
            named.push_back(&v);
        }
    }
    const std::vector<std::string> tidy = tidy_without_clash(names);
    for (size_t i = 0; i < named.size(); ++i) {
        StageVariant& v = *named[i];
        if (tidy[i] == v.name) continue;
        v.mod_name = v.name;
        v.name = tidy[i];
        ++tidied;
    }
    // a look: its mod variant's kind (the music option of a tile is a look of that tile, of a variation a variation)
    int tiles = 0, looks = 0;
    for (auto& v : vars) {
        if (!v.look_of.empty())
            for (auto& m : vars)
                if (m.key == v.look_of && m.stage_id == v.stage_id) { v.tile = m.tile; break; }
        if (v.look_of.empty()) tiles += v.tile ? 1 : 0;
        else looks += v.tile ? 1 : 0;
    }
    slog("  %d tile(s), %d look(s) of tiles, %zu variation(s)%s%s", tiles, looks, vars.size() - tiles - looks,
         changed ? (", " + std::to_string(changed) + " change(s) from stage_slots.ini").c_str() : "",
         tidied ? (", " + std::to_string(tidied) + " tile name(s) tidied").c_str() : "");
}

// registry.json: what the plugin shows (stage_slots.ini applied). Written only when its text changes.
bool save_registry(const std::wstring& data_dir, const std::string& fingerprint, const std::vector<StageVariant>& vars,
                   const std::vector<std::pair<std::string, std::string>>& moved) {
    std::map<uint32_t, std::vector<const StageVariant*>> by_stage;
    for (auto& v : vars) by_stage[v.stage_id].push_back(&v);
    std::string js = "{\n  \"version\": 1,\n  \"fingerprint\": \"" + fingerprint + "\",\n  \"stages\": [";
    bool first_stage = true;
    for (auto& [id, list] : by_stage) {
        js += first_stage ? "\n" : ",\n";
        first_stage = false;
        js += "    { \"stage_id\": " + std::to_string(id) + ", \"ess\": \"" + list[0]->ess + "\", \"variants\": [";
        for (size_t i = 0; i < list.size(); ++i) {
            auto* v = list[i];
            const std::string& pics = v->look_of.empty() ? v->key : v->look_of;   // a look shows its mod variant's pictures
            js += i ? ",\n" : "\n";
            js += "      { \"key\": \"" + v->key + "\", \"name\": \"" + json_escape(v->name) + "\", \"author\": \"" +
                  json_escape(v->author) + "\", \"bundle\": \"" + json_escape(v->bundle) + "\", \"source\": \"" + json_escape(v->source) + "\", \"preview\": \"" +
                  (v->has_preview ? stage_preview_resource(pics) : std::string()) + "\", \"thumb\": \"" +
                  (v->has_thumb ? stage_thumb_resource(pics) : std::string()) + "\", \"files\": " +
                  std::to_string(v->redirects.size()) + ", \"kind\": \"" + (v->tile ? "tile" : "variation") +
                  "\", \"kind_reason\": \"" + json_escape(v->kind_reason) + "\", \"banner\": \"" + json_escape(v->banner) +
                  "\", \"mod_name\": \"" + json_escape(v->mod_name) + "\", \"look_of\": \"" + v->look_of + "\" }";
        }
        js += "\n    ] }";
    }
    js += "\n  ]";
    // a music option's former look key -> its mod's variant (the plugin moves a saved choice of it there)
    if (!moved.empty()) {
        js += ",\n  \"moved\": {";
        for (size_t i = 0; i < moved.size(); ++i) js += std::string(i ? ", " : "") + "\"" + moved[i].first + "\": \"" + moved[i].second + "\"";
        js += "}";
    }
    js += "\n}\n";
    const std::wstring path = data_dir + L"\\registry.json";
    std::vector<uint8_t> old;
    if (read_file(path, old) && std::string(old.begin(), old.end()) == js) return true;
    return write_text(path, js);
}

// ---------------------------------------------------------------------------------------------
// Taking a pak of ours out of the row of patch paks
// ---------------------------------------------------------------------------------------------

// The game reads the patch paks as an unbroken row from patch_001 (a hole = black screen). A pak of
// ours that sits below a mod's pak is therefore not deleted but replaced in place by a pak holding
// only the marker (a placeholder, like the costume loader's); it goes for good once no mod's pak is
// above it. True once done; `stub` tells which.
bool retire_pak(const std::wstring& game_dir, const PatchPak& p, int max_mod, bool& stub) {
    stub = false;
    if (p.num > max_mod) return delete_with_retry(p.path);
    const std::wstring tmp = p.path + L".tmp";
    const std::string ap = ascii_path(game_dir, leaf(tmp));
    if (ap.empty() || !write_marker_pak(ap.c_str(), PatchPakKind::Stage)) { DeleteFileW(tmp.c_str()); return false; }
    for (int i = 0; i < 20; ++i) {
        if (MoveFileExW(tmp.c_str(), p.path.c_str(), MOVEFILE_REPLACE_EXISTING)) { stub = true; return true; }
        Sleep(500);
    }
    DeleteFileW(tmp.c_str());
    return false;
}

// ---------------------------------------------------------------------------------------------
// Title screen packs (title_slots.hpp): listed at every start; the chosen one's files go into the stage pak at their
// real paths (no redirection: the title screen and the boot screens are loaded once, before any menu). Every pack's
// picture (its modinfo screenshot) goes in too, for the plugin's preview on the Options screen.
// ---------------------------------------------------------------------------------------------

// Part of the title packs' fingerprint: bump it when what is written of a pack changes.
const char* TITLE_FORMAT_VERSION = "titleslots-18";      // 2: the packs' pictures; 3: at 1920x1080, and the game's own; 4: Random's mosaic;
                                                        // 5: every background's title files at private paths (the live switch);
                                                        // 6: streamed copies under natives/stm/streaming/_titleslots (the core's playlist);
                                                        // 7: their resource files beside them; 11: packs shipped as a .pak;
                                                        // 12: the title's sound banks are title files (private copies, the game's own);
                                                        // 13: a pack's banks checked against the game's sounds (adapted event banks, refused banks);
                                                        // 14: no adaptation (kAdaptTitleSounds): a differing bank is refused;
                                                        // 15: adaptation on again, with the PCM media's channel field rewritten;
                                                        // 16: only a size of the game's codec adapted (kAdaptTitleSizes);
                                                        // 17: a pack's plain audio media (WAV / Ogg / MP3) converted (title_audio);
                                                        // 18: a music bank that cannot be used: the pack's movie's PCM track instead

struct TitlePack { title_slots::Pack info; Option opt; };   // opt: its natives files, listed, not read

struct TitleScan {
    bool present = false;              // reframework\title_mods exists: nothing is done without it
    std::vector<TitlePack> packs;      // registry order
    title_slots::Settings settings;
    title_slots::Choice choice;
    std::string fingerprint;           // added to the stage pak's ("" without title_mods)
    std::wstring game_picture;         // SF6_TitleSlots_Data\game_title.*: the game's own title's picture ("": none)
    std::wstring bag_path;             // SF6_TitleSlots_Data\shuffle.json: Random's bag
    bool game_preview = false;         // that picture is in the pak
    bool random_preview = false;       // Random's picture (the mosaic of the packs' pictures) is in the pak
};

const std::string& title_key(const TitleScan& t, int i) {
    static const std::string none;
    return i >= 0 ? t.packs[size_t(i)].info.key : none;
}

const char* title_name(const TitleScan& t, int i) {
    return i >= 0 ? t.packs[size_t(i)].info.name.c_str() : "";
}

// The paths of the files listed from a pak, by their hashes: title_slots::known_paths() and the paths of every file listed from a
// folder (another pack's). A file named by neither keeps no path: a startup file. Logged per pack.
void name_pak_files(std::vector<Option>& options) {
    std::unordered_map<uint64_t, std::string> names;
    for (auto& p : title_slots::known_paths()) names.emplace(pak_path_hash(std::string_view(p)), p);
    for (auto& o : options)
        for (auto& f : o.files)
            if (f.pak_offset < 0) names.emplace(f.hash, f.path);
    for (auto& o : options) {
        size_t from_pak = 0, unnamed = 0;
        for (auto& f : o.files) {
            if (f.pak_offset < 0) continue;
            ++from_pak;
            auto it = names.find(f.hash);
            if (it != names.end()) f.path = it->second;
            else ++unnamed;
        }
        if (from_pak)
            slog("  title_mods: %s: %zu file(s) in a .pak%s", o.rel.c_str(), from_pak,
                 unnamed ? (", " + std::to_string(unnamed) + " of a path no pack shows (taken as startup files)").c_str() : "");
    }
}

// The packs of title_mods (archives unpacked once into title_mods\.cache, like stage mods), the settings and the choice.
TitleScan scan_titles(const std::wstring& game_dir) {
    TitleScan t;
    const std::wstring dir = game_dir + L"\\reframework\\title_mods";
    if (!dir_exists(dir)) return t;
    t.present = true;
    const auto sources = list_sources(dir);
    std::vector<Option> options;
    for (auto& s : sources) {
        const std::string n = narrow(s.name);
        if (s.dir) {
            collect_options(s.path, n, n, true, 0, options, false, false, true);
        } else if (s.archive != ArchiveKind::None) {
            std::wstring out;
            if (unpack_archive(s, dir + L"\\.cache", out)) collect_options(out, n, narrow(stem(s.name)), true, 0, options, false, false, true);
        } else {
            Option o;                              // a .pak alone: one pack, named after its file
            o.rel = n;
            o.name = narrow(stem(s.name));
            list_pak(s.path, o);
            options.push_back(std::move(o));
        }
    }
    name_pak_files(options);
    for (auto& o : options) {
        if (o.files.empty()) {
            slog("  title_mods: %s: no file in a natives tree or a .pak, ignored", o.rel.c_str());
            continue;
        }
        TitlePack p;
        p.info.key = title_slots::pack_key(o.rel);
        p.info.name = o.name;
        p.info.author = o.author;
        p.info.source = o.rel;
        p.info.preview = !o.screenshot.empty() && image_header_ok(lp(o.screenshot));   // the build may still find it unreadable
        for (auto& f : o.files) ++(title_slots::is_title_file(f.path) ? p.info.title_files : p.info.startup_files);
        p.opt = std::move(o);
        t.packs.push_back(std::move(p));
    }
    std::stable_sort(t.packs.begin(), t.packs.end(),
                     [](const TitlePack& a, const TitlePack& b) { return title_slots::pack_before(a.info, b.info); });
    // Random's mosaic is made from the packs' pictures: there is one when a pack has a picture (the build says so again, and a pak
    // up to date was built with the same answer: the registry written then and now agree)
    t.random_preview = std::any_of(t.packs.begin(), t.packs.end(), [](const TitlePack& p) { return p.info.preview; });

    std::vector<uint8_t> data;
    const bool have_settings = read_file(game_dir + L"\\reframework\\data\\SF6_CostumeSlots_data\\settings.json", data);
    if (have_settings) t.settings = title_slots::parse_settings(std::string(data.begin(), data.end()));
    std::vector<title_slots::Pack> infos;
    for (auto& p : t.packs) infos.push_back(p.info);
    std::mt19937_64 rng(uint64_t(std::chrono::system_clock::now().time_since_epoch().count()) ^ (uint64_t(GetCurrentProcessId()) << 32));
    t.choice = title_slots::resolve_choice(infos, t.settings, rng());
    // Random: the launch's background from the bag (no pack again before every one has shown), the bag kept for the session
    t.bag_path = game_dir + L"\\reframework\\data\\SF6_TitleSlots_Data\\shuffle.json";
    if (t.choice.random) {
        std::vector<std::string> all = { title_slots::kGamePictureKey };
        for (auto& p : t.packs) if (p.info.title_files) all.push_back(p.info.key);
        std::vector<std::string> pool = title_slots::random_selection(all, t.settings.has_pool, t.settings.pool);
        if (pool.empty()) pool = title_slots::random_selection(all, false, {});   // a selection naming no background left: every pack
        std::vector<uint8_t> raw;
        title_slots::Bag bag = read_file(t.bag_path, raw) ? title_slots::parse_bag(std::string(raw.begin(), raw.end())) : title_slots::Bag{};
        const std::string key = title_slots::bag_next(bag, pool, [&] { return rng(); });
        if (!key.empty()) {
            title_slots::Settings one = t.settings;
            one.pack = key == title_slots::kGamePictureKey ? std::string() : key;   // the game's own: no pack's title files
            t.choice = title_slots::resolve_choice(infos, one, 0);
            t.choice.random = true;
            CreateDirectoryW((game_dir + L"\\reframework\\data\\SF6_TitleSlots_Data").c_str(), nullptr);
            write_text(t.bag_path, title_slots::bag_text(bag));
            slog("  random: \"%s\" from the bag, %zu left this round", key.c_str(), bag.left.size());
        }
    }

    // What the pak would hold: the resolved choice (after the draw) and the sources, by name, size and date
    t.fingerprint = std::string(TITLE_FORMAT_VERSION) + "\npack|" + title_key(t, t.choice.title) + "\nstartup|" +
                    title_key(t, t.choice.startup) + "\nskip|" + (t.settings.skip_intro ? "1" : "0") + "\nsound|" +
                    (t.settings.sound_pcm ? "pcm" : "adpcm") + "\n";
    for (auto& s : sources) {
        const std::string n = narrow(s.name);
        if (s.dir) fingerprint_dir(s.path, "title_mods/" + n, t.fingerprint);
        else t.fingerprint += "title_mods/" + n + "|" + std::to_string(s.size) + "|" + std::to_string(s.mtime) + "\n";
    }
    // the game's own title's picture, when there is one
    for (const wchar_t* ext : { L".png", L".jpg", L".jpeg" }) {
        const std::wstring gp = game_dir + L"\\reframework\\data\\SF6_TitleSlots_Data\\game_title" + ext;
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (!GetFileAttributesExW(lp(gp).c_str(), GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        t.game_picture = gp;
        t.game_preview = image_header_ok(lp(gp));
        const uint64_t size = (uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
        const uint64_t mtime = (uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime;
        t.fingerprint += "game_title|" + narrow(ext) + "|" + std::to_string(size) + "|" + std::to_string(mtime) + "\n";
        slog("  the game's own title's picture: %s%s", narrow(leaf(gp)).c_str(), t.game_preview ? "" : " (not a readable PNG or JPEG: none)");
        break;
    }

    std::string names;
    for (auto& p : t.packs) names += (names.empty() ? "" : ", ") + ("\"" + p.info.name + "\"");
    slog("title_mods: %zu pack(s)%s%s", t.packs.size(), names.empty() ? "" : ": ", names.c_str());
    slog("  title_pack \"%s\", skip_intro %s%s", t.settings.pack.c_str(), t.settings.skip_intro ? "on" : "off",
         have_settings ? "" : " (no settings.json: the defaults)");
    if (t.choice.unknown) slog("  title_pack \"%s\" names no pack: the game's own title", t.settings.pack.c_str());
    if (t.choice.random)
        slog("  random: %s; the stage pak is rebuilt whenever the draw differs from the last launch's",
             t.choice.title >= 0 ? ("drew \"" + t.packs[size_t(t.choice.title)].info.name + "\" (" + title_key(t, t.choice.title) + ")").c_str()
                                 : "no pack with title files, the game's own title");
    slog("  title screen: %s; startup files (skip_intro): %s",
         t.choice.title >= 0 ? ("\"" + std::string(title_name(t, t.choice.title)) + "\" (" + title_key(t, t.choice.title) + ")").c_str()
                             : "the game's own",
         t.choice.startup >= 0 ? ("\"" + std::string(title_name(t, t.choice.startup)) + "\"").c_str() : "none");
    return t;
}

// The game's own files: re_chunk_000.pak and the DLC paks under it, read through one reader (subs must outlive base's use)
bool open_game_paks(const std::wstring& game_dir, PakReader& base, std::vector<std::unique_ptr<PakReader>>& subs) {
    if (!base.open(ascii_path(game_dir, L"re_chunk_000.pak").c_str())) return false;
    for (int k = 0; k < 16; ++k) {
        wchar_t name[64];
        swprintf_s(name, L"re_chunk_000.pak.sub_%03d.pak", k);
        if (!file_exists(game_dir + L"\\" + name)) continue;
        auto r = std::make_unique<PakReader>();
        if (r->open(ascii_path(game_dir, name).c_str())) { base.add_overlay(r.get()); subs.push_back(std::move(r)); }
    }
    return true;
}

// Every pack's title files (movies and title sound banks) at their private paths (title_slots::private_title_path: the switch on a return to the title),
// the chosen pack's at their real paths too (this launch's title, served before any hook: the same data, stored once), and,
// with skip_intro, the chosen startup pack's startup files at their real paths. Read now, one pack at a time; their textures
// checked like a stage mod's. Then the game's own title files (re_chunk_000.pak and its sub paks) at the private paths of
// "game", to switch back to it. n_private: the copies added.
void add_title_files(TitleScan& t, PakWriter& writer, const std::wstring& game_dir, size_t& n_title, size_t& n_startup, size_t& n_private) {
    n_title = n_startup = n_private = 0;
    auto read_sel = [&](TitlePack& p, bool title_files, Option& sel) {
        sel.rel = "title_mods/" + p.opt.rel;
        for (auto& f : p.opt.files) {
            if (title_slots::is_title_file(f.path) != title_files) continue;
            OptFile g = f;   // listed: no data yet
            if (!read_listed(g)) { slog("  cannot read %s", narrow(g.file).c_str()); continue; }
            sel.files.push_back(std::move(g));
        }
        check_textures(sel);
    };
    std::map<std::string, uint64_t> title_paths;          // every title file a pack has: the game's own copy of each
    PakReader base;
    std::vector<std::unique_ptr<PakReader>> subs;
    const bool game_ok = !t.packs.empty() && open_game_paks(game_dir, base, subs);
    // The game's title event banks (the sounds that play the title's media), read once, when a pack has a title bank
    std::vector<title_slots::EventBank> game_events;
    std::vector<title_slots::wwise::Media> game_media;     // the game's own title media (their formats)
    bool events_read = false;
    auto read_game_events = [&] {
        if (events_read || !game_ok) return;
        events_read = true;
        for (auto& path : title_slots::known_paths()) {
            if (!title_slots::is_title_sound(path)) continue;
            const PakEntry* e = base.find(pak_path_hash(std::string_view(path)));
            if (!e) continue;
            title_slots::EventBank eb{ path, base.read(*e), false };
            std::vector<title_slots::wwise::Sound> s;
            std::vector<title_slots::wwise::Media> m;
            if (title_slots::wwise::sounds_of(eb.data, s)) game_events.push_back(std::move(eb));
            else if (title_slots::wwise::media_of(eb.data, m)) game_media.insert(game_media.end(), m.begin(), m.end());
        }
    };
    // A listed file's bytes as the game reads them (a pack's .pak may store them compressed)
    auto plain = [](const OptFile& f) {
        const int comp = int(f.attrib & 0xFF);
        return comp ? pak_decompress(f.data, comp, f.dsize) : f.data;
    };
    size_t adapted_packs = 0;
    for (size_t i = 0; i < t.packs.size(); ++i) {
        TitlePack& p = t.packs[i];
        Option sel;
        read_sel(p, true, sel);
        const bool chosen = (int)i == t.choice.title;
        // Its title sound banks against the sounds that play them (title_slots::check_title_bank): a bank that cannot play is
        // not written (the game's own plays), a codec or size that differs is adapted in copies of the game's event banks
        std::set<size_t> refused;
        std::vector<std::pair<std::string, std::vector<uint8_t>>> adapted;   // event bank path -> its patched copy
        std::map<size_t, std::vector<std::pair<size_t, uint32_t>>> fields_of; // a media bank (index in sel.files) -> its channel fields rewritten
        std::map<size_t, std::vector<uint8_t>> converted_of;  // a media bank whose plain audio media were converted (title_audio): its new bytes
        if (std::any_of(sel.files.begin(), sel.files.end(), [](const OptFile& f) { return title_slots::is_title_sound(f.path); })) {
            read_game_events();
            std::vector<title_slots::EventBank> events = game_events;          // the pack's own event banks replace the game's
            for (auto& f : sel.files) {
                if (!title_slots::is_title_sound(f.path)) continue;
                title_slots::EventBank own{ f.path, plain(f), true };
                std::vector<title_slots::wwise::Sound> s;
                if (!title_slots::wwise::sounds_of(own.data, s)) continue;
                events.erase(std::remove_if(events.begin(), events.end(), [&](const title_slots::EventBank& e) { return e.path == f.path; }),
                             events.end());
                events.push_back(std::move(own));
            }
            std::vector<title_slots::SoundPatch> patches;
            std::string note;
            std::vector<std::string> refused_what, reasons;    // "music", "narrator"; why, each once
            size_t media = 0, channel_fixed = 0, converted = 0, from_movie = 0, silences = 0;
            uint32_t from = 0, to = 0;
            const title_audio::Codec codec = t.settings.sound_pcm ? title_audio::Codec::Pcm : title_audio::Codec::Adpcm;
            auto leaf_of = [&](size_t k) {
                const std::string& fp = sel.files[k].path;
                return fp.substr(fp.rfind('/') + 1, fp.find(".sbnk") - fp.rfind('/') - 1);
            };
            auto is_music = [&](size_t k) { return leaf_of(k).compare(0, 3, "ui_") == 0; };   // ui_title_m; narration_title_m: the narrator
            std::map<size_t, std::string> why_of;              // a refused bank: why
            for (size_t k = 0; k < sel.files.size(); ++k) {
                const OptFile& f = sel.files[k];
                if (!title_slots::is_title_sound(f.path)) continue;
                const title_slots::BankVerdict v = title_slots::check_title_bank(plain(f), events, game_media);
                const std::string leaf = leaf_of(k);
                // A plain audio file (WAV / Ogg / MP3) as a media: converted to a Wwise media the game plays, same ids (title_audio)
                if (v.refuse) {
                    title_audio::Converted c = title_audio::convert_title_bank(plain(f), events, codec);
                    for (auto& line : c.info) slog("    %s: %s", leaf.c_str(), line.c_str());
                    if (c.ok) {
                        converted_of[k] = std::move(c.bank);
                        converted += c.media;
                        if (!from) { from = title_slots::wwise::kVorbis; to = title_audio::plugin_of(codec); }
                        media += c.media;
                        patches.insert(patches.end(), c.patches.begin(), c.patches.end());
                        continue;
                    }
                    if (!c.why.empty()) slog("    %s: not converted: %s", leaf.c_str(), c.why.c_str());
                }
                if (v.refuse) {
                    refused.insert(k);
                    why_of[k] = v.why;
                    continue;
                }
                if (!v.fields.empty()) { fields_of[k] = v.fields; channel_fixed += v.fields.size(); }
                for (auto& line : v.media_info) slog("    %s: %s", leaf.c_str(), line.c_str());
                if (v.patches.empty()) continue;
                if (!from) { from = v.from; to = v.to; }
                media += v.adapted;
                patches.insert(patches.end(), v.patches.begin(), v.patches.end());
            }
            // Its music bank cannot be used: the pack's title movie's own audio track (PCM in the container) becomes the music,
            // what else of its refused banks cannot be used (the narrator's too) silence of its own length; all of them or none
            // (title_audio, titleslots-18). A movie whose track is not PCM: said, the game's own sounds are kept.
            if (std::any_of(refused.begin(), refused.end(), is_music)) {
                title_audio::Pcm track;
                std::string movie, what;
                title_audio::Track got = title_audio::Track::None;
                for (const char* name : { "/title_start.", "/title_loop.", "/title_end." }) {
                    for (const OptFile& f : sel.files) {
                        if (!title_slots::is_title_movie(f.path) || title_slots::detail::lower(f.path).find(name) == std::string::npos) continue;
                        const int comp = int(f.attrib & 0xFF);
                        std::vector<uint8_t> unpacked;
                        if (comp) unpacked = pak_decompress(f.data, comp, f.dsize);
                        const std::vector<uint8_t>& d = comp ? unpacked : f.data;
                        got = title_audio::movie_track(d.data(), d.size(), track, &what);
                        movie = std::string(name).substr(1, strlen(name) - 2);
                        break;
                    }
                    if (got != title_audio::Track::None) break;
                }
                if (got == title_audio::Track::Pcm) {
                    title_audio::downmix_stereo(track);
                    std::map<size_t, title_audio::Converted> done;
                    std::string fail;
                    for (size_t k : refused) {
                        title_audio::Converted c = title_audio::convert_title_bank(plain(sel.files[k]), events, codec, &track, is_music(k));
                        if (!c.ok) { fail = leaf_of(k) + ": " + (c.why.empty() ? "nothing to convert" : c.why); break; }
                        if (is_music(k) && !c.movie_used) { fail = leaf_of(k) + ": the movie's track has no media to take"; break; }
                        done[k] = std::move(c);
                    }
                    if (fail.empty()) {
                        slog("  title sounds: %s: its music taken from %s's own audio track (%s), converted to %s", p.info.name.c_str(),
                             movie.c_str(), what.c_str(), title_audio::codec_label(codec));
                        for (auto& [k, c] : done) {
                            for (auto& line : c.info) slog("    %s: %s", leaf_of(k).c_str(), line.c_str());
                            converted_of[k] = std::move(c.bank);
                            from_movie += c.movie_used ? 1 : 0;
                            silences += c.silenced;
                            media += c.media;
                            if (!from) { from = title_slots::wwise::kVorbis; to = title_audio::plugin_of(codec); }
                            patches.insert(patches.end(), c.patches.begin(), c.patches.end());
                            refused.erase(k);
                        }
                    } else {
                        slog("  title sounds: %s: %s's audio track (%s) not used: %s", p.info.name.c_str(), movie.c_str(), what.c_str(), fail.c_str());
                    }
                } else if (got == title_audio::Track::Other) {
                    slog("  title sounds: %s: %s's audio track not read (%s): the game's own sounds are kept", p.info.name.c_str(),
                         movie.c_str(), what.c_str());
                }
            }
            for (size_t k : refused) {
                const std::string leaf = leaf_of(k);
                const std::string what = leaf.find("narration") != std::string::npos ? "narrator" : is_music(k) ? "music" : leaf;
                if (std::find(refused_what.begin(), refused_what.end(), what) == refused_what.end()) refused_what.push_back(what);
                if (std::find(reasons.begin(), reasons.end(), why_of[k]) == reasons.end()) reasons.push_back(why_of[k]);
            }
            std::string banks;
            for (size_t e = 0; e < events.size(); ++e) {
                if (std::none_of(patches.begin(), patches.end(), [&](const title_slots::SoundPatch& sp) { return sp.bank == e; })) continue;
                std::vector<uint8_t> copy = events[e].data;
                title_slots::apply_sound_patches(copy, e, patches);
                const size_t n = (size_t)std::count_if(patches.begin(), patches.end(), [&](const title_slots::SoundPatch& sp) { return sp.bank == e; });
                const std::string& ep = events[e].path;
                banks += (banks.empty() ? "" : ", ") + ep.substr(ep.rfind('/') + 1, ep.find(".sbnk") - ep.rfind('/') - 1) + " (" +
                         std::to_string(n) + " sound" + (n == 1 ? "" : "s") + ")";
                adapted.push_back({ ep, std::move(copy) });
            }
            if (!adapted.empty() || channel_fixed) {
                ++adapted_packs;
                std::string what;
                if (!adapted.empty() && from == to)
                    what = std::to_string(media) + " media in the game's codec (" + title_slots::wwise::codec_name(to) + ") of another size";
                else if (!adapted.empty())
                    what = std::to_string(media) + " media in " + title_slots::wwise::codec_name(to) + " where the game plays " +
                           title_slots::wwise::codec_name(from) + " (or of another size)";
                if (channel_fixed) what += (what.empty() ? "" : ", ") + std::string("channel field rewritten for ") + std::to_string(channel_fixed) + " media";
                if (converted) what += (what.empty() ? "" : ", ") + std::to_string(converted) + " plain audio media converted to " +
                                       title_audio::codec_label(codec);
                if (from_movie || silences)
                    what += (what.empty() ? "" : ", ") + std::string(from_movie ? "the movie's audio track" : "") +
                            (from_movie && silences ? " and " : "") + (silences ? std::to_string(silences) + " silence(s)" : "") + " written in " +
                            title_audio::codec_label(codec);
                if (!adapted.empty()) what += "; the game's " + banks + " adapted for this pack";
                slog("  title sounds: %s: adapted: %s", p.info.name.c_str(), what.c_str());
            }
            if (!refused_what.empty()) {
                std::string what, why;
                std::stable_partition(refused_what.begin(), refused_what.end(), [](const std::string& w) { return w == "music"; });
                for (size_t k = 0; k < refused_what.size(); ++k)
                    what += (k == 0 ? "" : k + 1 == refused_what.size() ? " and " : ", ") + refused_what[k];
                for (auto& r : reasons) why += (why.empty() ? "" : "; ") + r;
                slog("  title sounds: %s: its %s %s not in the game's format (%s): the game's own sounds are kept", p.info.name.c_str(),
                     what.c_str(), refused_what.size() == 1 ? "is" : "are", why.c_str());
            }
        }
        for (size_t k = 0; k < sel.files.size(); ++k) {
            OptFile& f = sel.files[k];
            title_paths[f.path] = f.hash;
            if (refused.count(k)) continue;
            const auto cv = converted_of.find(k);
            if (cv != converted_of.end()) {                // its media converted: the new bytes, the zip untouched
                std::vector<uint8_t> copy = std::move(cv->second);
                const std::string src = "title:" + p.info.key + ":" + f.path + (t.settings.sound_pcm ? ":converted-pcm" : ":converted-adpcm");
                const uint64_t priv = pak_path_hash(std::string_view(title_slots::private_title_path(p.info.key, f.path)));
                if (chosen) writer.add_uncompressed(priv, copy);
                else writer.add_uncompressed(priv, std::move(copy));
                writer.note_source(src);
                ++n_private;
                if (!chosen) continue;
                writer.add_uncompressed(f.hash, std::move(copy));
                ++n_title;
                continue;
            }
            const auto fx = fields_of.find(k);
            if (fx != fields_of.end()) {                   // its channel fields rewritten: a copy of its bytes, the zip untouched
                std::vector<uint8_t> copy = plain(f);
                title_slots::apply_media_fields(copy, fx->second);
                const std::string src = "title:" + p.info.key + ":" + f.path + ":wwise-channels";
                const int64_t size = int64_t(copy.size());
                const uint64_t priv = pak_path_hash(std::string_view(title_slots::private_title_path(p.info.key, f.path)));
                if (chosen) writer.add_raw(priv, copy, 0, size);
                else writer.add_raw(priv, std::move(copy), 0, size);
                writer.note_source(src);
                ++n_private;
                if (!chosen) continue;
                if (!writer.add_same_source(f.hash, src)) writer.add_raw(f.hash, std::move(copy), 0, size);
                ++n_title;
                continue;
            }
            const std::string src = "title:" + p.info.key + ":" + f.path;
            writer.add_raw(pak_path_hash(std::string_view(title_slots::private_title_path(p.info.key, f.path))), std::move(f.data), f.attrib, f.dsize);
            writer.note_source(src);
            ++n_private;
            if (!chosen) continue;
            if (writer.add_same_source(f.hash, src)) { ++n_title; continue; }
            OptFile again = f;                             // not shared after all: read again for the real path
            if (read_listed(again)) { writer.add_raw(f.hash, std::move(again.data), f.attrib, f.dsize); ++n_title; }
        }
        // the adapted event banks: this pack's title files like the rest (make_title_tables finds them by their private paths)
        for (auto& [path, data] : adapted) {
            const uint64_t real = pak_path_hash(std::string_view(path));
            title_paths[path] = real;
            if (chosen) { writer.add_uncompressed(real, data); ++n_title; }
            writer.add_uncompressed(pak_path_hash(std::string_view(title_slots::private_title_path(p.info.key, path))), std::move(data));
            ++n_private;
        }
    }
    if (adapted_packs) slog("  title sounds: %zu pack(s) played through adapted copies of the game's event banks", adapted_packs);
    if (t.choice.startup >= 0) {
        Option sel;
        read_sel(t.packs[size_t(t.choice.startup)], false, sel);
        for (auto& f : sel.files) {
            writer.add_raw(f.hash, std::move(f.data), f.attrib, f.dsize);
            ++n_startup;
        }
    }
    if (title_paths.empty()) return;
    if (!game_ok) {
        slog("  the game's own title files: re_chunk_000.pak not readable, no switch back to it on a return to the title");
        return;
    }
    // Every background's resource file of each streamed title file (the game's own, from its pak: the same small file for all),
    // beside the private data: the core's playlist gives the movies those resources
    std::vector<std::string> keys;
    for (auto& p : t.packs) keys.push_back(p.info.key);
    keys.push_back(title_slots::kGamePictureKey);
    size_t stubs = 0;
    for (auto& [path, hash] : title_paths) {
        const std::string res = title_slots::resource_file_of(path);
        const PakEntry* e = res.empty() ? nullptr : base.find(pak_path_hash(std::string_view(res)));
        if (!e) continue;
        const std::vector<uint8_t> raw = base.read(*e);
        if (raw.empty()) continue;
        for (auto& k : keys) {
            writer.add_uncompressed(pak_path_hash(std::string_view(title_slots::private_title_path(k, res))), raw);
            ++stubs;
            ++n_private;
        }
    }
    slog("  the title movies' resource files: %zu copied beside the private copies", stubs);
    size_t found = 0;
    for (auto& [path, hash] : title_paths) {
        const PakEntry* e = base.find(hash);
        if (!e) continue;
        std::vector<uint8_t> raw = base.read_raw(*e);
        if (raw.empty()) continue;
        writer.add_raw(pak_path_hash(std::string_view(title_slots::private_title_path(title_slots::kGamePictureKey, path))), std::move(raw),
                       e->attributes, e->decompressed_size);
        ++found;
        ++n_private;
    }
    slog("  the game's own title files: %zu of %zu copied for the switch back to it", found, title_paths.size());
}

// The title tables for the redirect: every background's real -> private hashes, kept only where the stage pak holds the
// copy (an up-to-date pak was built by this same code from the same packs; a copy that could not be made is left out)
TitleTables g_titles;
void make_title_tables(const TitleScan& t, const std::wstring& pak_path) {
    g_titles = TitleTables{};
    if (!t.present || t.packs.empty()) return;
    std::unordered_map<uint64_t, bool> held;
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(pak_path).c_str(), L"rb") == 0 && f) {
        std::vector<KpkaEntry> idx;
        if (kpka_index(f, idx)) for (auto& k : idx) held[k.hash] = true;
        fclose(f);
    }
    std::map<std::string, uint64_t> title_paths;          // every title file a pack has (the game's own copy of each is in the pak)
    for (auto& p : t.packs)
        for (auto& file : p.opt.files)
            if (title_slots::is_title_file(file.path)) title_paths[file.path] = file.hash;
    // The core's playlist gives the title's three movies a background's own copies (title.cpp: _titleslots/<key>/.../title_start,
    // title_loop and title_end, always the three): each one whole in the pak (data + resource file), or the background is left out
    // of the playlist. A pack that lacks a movie has no copy of it under its key; its visits, through the switch, show the game's
    // own copy of what it lacks (below).
    auto playable = [&](const std::string& key) {
        for (auto& path : title_slots::known_paths()) {
            const std::string res = title_slots::resource_file_of(path);
            if (!title_slots::is_title_file(path) || res.empty()) continue;
            if (!held.count(pak_path_hash(std::string_view(title_slots::private_title_path(key, path)))) ||
                !held.count(pak_path_hash(std::string_view(title_slots::private_title_path(key, res)))))
                return false;
        }
        return true;
    };
    size_t entries = 0, with_sound = 0;
    for (auto& p : t.packs) {
        std::vector<std::pair<uint64_t, uint64_t>> r;
        size_t movies = 0, sounds = 0;
        bool music_off = false, narrator_off = false;      // a bank the build refused (add_title_files said why): not in the pak
        size_t adapted_banks = 0;                          // the game's event banks adapted for this pack, in the pak
        for (auto& file : p.opt.files) {
            if (!title_slots::is_title_file(file.path)) continue;
            const uint64_t h = pak_path_hash(std::string_view(title_slots::private_title_path(p.info.key, file.path)));
            if (held.count(h)) {
                r.push_back({ file.hash, h });
                ++(title_slots::is_title_sound(file.path) ? sounds : movies);
            } else if (title_slots::is_title_sound(file.path)) {
                (file.path.find("narration") != std::string::npos ? narrator_off : music_off) = true;
            }
            if (file.path.find("/title_start.") != std::string::npos &&
                std::find(g_titles.start_hashes.begin(), g_titles.start_hashes.end(), file.hash) == g_titles.start_hashes.end())
                g_titles.start_hashes.push_back(file.hash);
        }
        // the game's event banks adapted for this pack (add_title_files): in the pak under its key, not among its files
        for (auto& path : title_slots::known_paths()) {
            if (!title_slots::is_title_sound(path)) continue;
            const uint64_t real = pak_path_hash(std::string_view(path));
            const uint64_t h = pak_path_hash(std::string_view(title_slots::private_title_path(p.info.key, path)));
            if (!held.count(h) || std::any_of(r.begin(), r.end(), [&](const std::pair<uint64_t, uint64_t>& e) { return e.first == real; })) continue;
            if (std::any_of(p.opt.files.begin(), p.opt.files.end(), [&](const OptFile& f) { return f.hash == real; })) continue;
            r.push_back({ real, h });
            ++sounds;
            ++adapted_banks;
            title_paths[path] = real;
        }
        if (adapted_banks)
            slog("  title sounds: %s: played through %zu adapted cop%s of the game's event banks", p.info.name.c_str(), adapted_banks,
                 adapted_banks == 1 ? "y" : "ies");
        if (music_off || narrator_off)
            slog("  title sounds: %s: its %s not in the game's format: the game's own sounds are kept", p.info.name.c_str(),
                 music_off && narrator_off ? "music and narrator are" : music_off ? "music is" : "narrator is");
        if (r.empty()) continue;
        entries += r.size();
        if (sounds) {
            ++with_sound;
            slog("  title_mods: %s: %zu title sound bank(s), switched with its movies", p.opt.rel.c_str(), sounds);
        }
        g_titles.random_pool.push_back(p.info.key);
        if (playable(p.info.key)) g_titles.playlist_pool.push_back(p.info.key);
        else slog("  title_mods: %s: %zu of the 3 title movies: left out of the playlist on the title screen", p.opt.rel.c_str(), movies);
        g_titles.backgrounds.push_back({ p.info.key, std::move(r) });
    }
    std::vector<std::pair<uint64_t, uint64_t>> game;
    size_t game_movies = 0, game_sounds = 0;
    for (auto& [path, hash] : title_paths) {
        const uint64_t h = pak_path_hash(std::string_view(title_slots::private_title_path(title_slots::kGamePictureKey, path)));
        if (!held.count(h)) continue;
        game.push_back({ hash, h });
        ++(title_slots::is_title_sound(path) ? game_sounds : game_movies);
    }
    if (with_sound) slog("  the game's own title sound banks: %zu copied (the music and narrator of the packs without them)", game_sounds);
    // A pack that lacks a title file another background has: the game's own copy of it (title_slots::fill_from_game), what the
    // real path holds when that pack is the launch's. Without it the switch left there the file of the pack the launch wrote.
    size_t from_game = 0;
    for (auto& [key, r] : g_titles.backgrounds) from_game += title_slots::fill_from_game(r, game);
    entries += from_game;
    if (from_game) slog("  title switch: %zu title file(s) of the packs that lack them served from the game's own copies", from_game);
    entries += game.size();
    if (!game.empty()) {
        g_titles.random_pool.insert(g_titles.random_pool.begin(), title_slots::kGamePictureKey);
        if (playable(title_slots::kGamePictureKey)) g_titles.playlist_pool.insert(g_titles.playlist_pool.begin(), title_slots::kGamePictureKey);
        else slog("  the game's own title: %zu of the 3 title movies copied (only those a pack has): left out of the playlist", game_movies);
        g_titles.backgrounds.push_back({ title_slots::kGamePictureKey, std::move(game) });
    }
    g_titles.has_selection = t.settings.has_pool;
    g_titles.selection = t.settings.pool;
    g_titles.launch = t.choice.title >= 0 ? t.packs[size_t(t.choice.title)].info.key : std::string(title_slots::kGamePictureKey);
    g_titles.bag_path = t.bag_path;
    g_titles.choice = t.settings.pack;
    slog("title switch on a return to the title: %zu background(s), %zu file(s); this launch: %s; the playlist: %zu background(s)",
         g_titles.backgrounds.size(), entries, g_titles.launch.c_str(), g_titles.playlist_pool.size());
}

// The converted pictures kept on disk (pic_cache.hpp): <mods folder>\.cache\_pictures\<key>.pic. A picture whose screenshot did not
// change (path, size, last write time) is read back instead of decoded and compressed again. Files nobody asked for in a pass that
// wrote the pak are removed, so the folder does not grow for ever.
struct PicCache {
    std::wstring dir;
    std::set<std::wstring> used;     // file names asked for this pass
    bool active = false;             // opened this pass (its mods folder exists)
    size_t hits = 0, made = 0;
};
PicCache g_pic_title, g_pic_ui;

void pic_open(PicCache& c, const std::wstring& dir) {
    c = PicCache{};
    c.dir = dir;
    c.active = true;
    const std::wstring parent = dir.substr(0, dir.find_last_of(L'\\'));
    CreateDirectoryW(parent.c_str(), nullptr);
    SetFileAttributesW(parent.c_str(), FILE_ATTRIBUTE_HIDDEN);
    CreateDirectoryW(dir.c_str(), nullptr);
}

// make_title_preview_tex through the cache; the same arguments, plus the cache's namespace (its key)
bool pic_make(PicCache& c, const std::string& ns, const std::wstring& shot, std::vector<uint8_t>& tex, std::string& err,
              std::vector<uint8_t>* cell = nullptr, int cell_w = 0, int cell_h = 0, std::vector<uint8_t>* thumb = nullptr,
              std::vector<uint8_t>* band = nullptr) {
    std::wstring file;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (c.active && GetFileAttributesExW(lp(shot).c_str(), GetFileExInfoStandard, &fa)) {
        const uint64_t size = (uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
        const uint64_t mtime = (uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime;
        const std::wstring name = widen(pic_cache::key(ns, narrow(shot), size, mtime, cell ? cell_w : 0, cell ? cell_h : 0)) + L".pic";
        file = c.dir + L"\\" + name;
        c.used.insert(name);
        std::vector<uint8_t> raw;
        pic_cache::Parts p;
        if (read_file(file, raw) && pic_cache::unpack(raw, p) && (!cell || !p.cell.empty()) && (!thumb || !p.thumb.empty()) && (!band || !p.band.empty())) {
            tex = std::move(p.tex);
            if (cell) *cell = std::move(p.cell);
            if (thumb) *thumb = std::move(p.thumb);
            if (band) *band = std::move(p.band);
            ++c.hits;
            return true;
        }
    }
    if (!make_title_preview_tex(lp(shot), tex, err, cell, cell_w, cell_h, thumb, band)) return false;
    ++c.made;
    if (!file.empty()) {
        pic_cache::Parts p;
        p.tex = tex;
        if (cell) p.cell = *cell;
        if (thumb) p.thumb = *thumb;
        if (band) p.band = *band;
        const std::vector<uint8_t> raw = pic_cache::pack(p);
        write_text(file, std::string(raw.begin(), raw.end()));      // a failure only means the next pass converts it again
    }
    return true;
}

void pic_prune(PicCache& c) {
    if (!c.active) return;
    size_t removed = 0;
    for (auto& e : list_dir(c.dir))
        if (!e.dir && !c.used.count(e.name) && DeleteFileW(lp(c.dir + L"\\" + e.name).c_str())) ++removed;
    if (removed) slog("  picture cache %s: %zu unused file(s) removed", narrow(c.dir.substr(c.dir.find(L"reframework"))).c_str(), removed);
    c.active = false;
}

// Once a pass completed (its pak written, or none needed): in the archive cache of stage_mods, title_mods, ui_mods, music_mods, sound_mods and vfx_mods, the unpacked
// archives no archive of this pass asked for (removed, or changed: another key) go. They used to stay for ever (a player's caches
// reached 27.4 GB, 11/2026). Only the folders unpack_archive makes (cache_dirs::is_hex16): the pictures' folder (pic_prune), any other
// name, every file and every link are left alone, a link is never followed (common/cache_dirs.hpp). One that cannot be removed is
// said once and tried again at the next pass that rebuilds the pak, not at every launch.
void prune_archive_caches(const std::wstring& game_dir) {
    std::string summary;
    for (const wchar_t* folder : { L"stage_mods", L"title_mods", L"ui_mods", L"music_mods", L"sound_mods", L"vfx_mods" }) {
        const std::wstring root = game_dir + L"\\reframework\\" + folder + L"\\.cache";
        const std::set<std::wstring>& used = g_unpacked[lower_w(root)];
        const cache_dirs::Pruned r = cache_dirs::prune(root, cache_dirs::is_hex16, [&](const std::wstring& n) { return used.count(n) > 0; });
        const std::string where = narrow(folder) + "\\.cache";
        std::string s = narrow(folder) + " ";
        if (!r.there) {
            s += "none";
        } else if (r.link) {
            s += "not looked at";
            slog("  WARN: %s is a link to another folder: nothing removed there", where.c_str());
        } else if (r.list_error) {
            s += "not read";
            slog("  WARN: %s cannot be listed (error %lu): nothing removed", where.c_str(), r.list_error);
        } else {
            char b[96];
            snprintf(b, sizeof(b), "%zu in use, %zu removed (%.1f MB)", r.kept, r.removed.size(), r.bytes / 1048576.0);
            s += b;
            if (!r.failed.empty()) s += ", " + std::to_string(r.failed.size()) + " could not be";
        }
        for (auto& [name, f] : r.failed) {
            const std::wstring p = f.path.compare(0, 4, L"\\\\?\\") == 0 ? f.path.substr(4) : f.path;
            slog("  WARN: %s\\%s not removed (error %lu on %s): tried again at the next rebuild", where.c_str(), narrow(name).c_str(), f.error,
                 narrow(p).c_str());
        }
        summary += (summary.empty() ? "" : "; ") + s;
    }
    slog("  archive caches: %s", summary.c_str());
}

// Every pack's picture, at natives/stm/<preview_resource>.<tex version>: 1280x720 from its screenshot. One that cannot
// be made is left out, and the registry says so (preview ""). Returns how many were added.
size_t add_title_previews(TitleScan& t, PakWriter& writer) {
    size_t n = 0;
    int listed = 0;
    for (auto& p : t.packs) listed += p.info.preview ? 1 : 0;
    const MosaicLayout lay = title_mosaic_layout(listed);
    std::vector<std::vector<uint8_t>> cells;                 // Random's mosaic: each picture made, in the packs' order
    for (auto& p : t.packs) {
        if (!p.info.preview) continue;
        std::vector<uint8_t> tex, cell, thumb, band;
        std::string err;
        if (!pic_make(g_pic_title, "title", p.opt.screenshot, tex, err, &cell, lay.cell_w, lay.cell_h, &thumb, &band)) {
            p.info.preview = false;
            slog("  title_mods: %s: no picture (%s)", p.opt.rel.c_str(), err.c_str());
            continue;
        }
        writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/_titleslots/" + p.info.key + "/preview" + TEX_SUFFIX)), std::move(tex));
        if (!thumb.empty())
            writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/_titleslots/" + p.info.key + "/thumb" + TEX_SUFFIX)), std::move(thumb));
        if (!band.empty())
            writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/_titleslots/" + p.info.key + "/band" + TEX_SUFFIX)), std::move(band));
        cells.push_back(std::move(cell));
        ++n;
    }
    for (bool on : { false, true }) {                       // the Random list's check boxes (only with packs: no pak for them alone)
        if (t.packs.empty()) break;
        std::vector<uint8_t> tex;
        if (make_check_box_tex(on, tex)) {
            writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/" + std::string(on ? "_titleslots/ui/check_on" : "_titleslots/ui/check_off") + TEX_SUFFIX)), std::move(tex));
            ++n;
        }
    }
    t.random_preview = false;
    if (!cells.empty()) {
        std::vector<uint8_t> tex;
        std::string err;
        if (make_title_mosaic_tex(cells, lay, tex, err)) {
            writer.add_uncompressed(pak_path_hash(std::string_view(std::string("natives/stm/_titleslots/") + title_slots::kRandomPictureKey + "/preview" + TEX_SUFFIX)),
                                    std::move(tex));
            t.random_preview = true;
            slog("  Random's picture: %zu picture(s), %d x %d places of %dx%d", cells.size(), lay.cols, lay.rows, lay.place_w, lay.place_h);
        } else {
            slog("  Random's picture: none (%s)", err.c_str());
        }
    }
    if (t.game_preview) {
        std::vector<uint8_t> tex, thumb, band;
        std::string err;
        if (pic_make(g_pic_title, "titlegame", t.game_picture, tex, err, nullptr, 0, 0, &thumb, &band)) {
            writer.add_uncompressed(pak_path_hash(std::string_view(std::string("natives/stm/_titleslots/") + title_slots::kGamePictureKey + "/preview" + TEX_SUFFIX)),
                                    std::move(tex));
            if (!thumb.empty())
                writer.add_uncompressed(pak_path_hash(std::string_view(std::string("natives/stm/_titleslots/") + title_slots::kGamePictureKey + "/thumb" + TEX_SUFFIX)),
                                        std::move(thumb));
            if (!band.empty())
                writer.add_uncompressed(pak_path_hash(std::string_view(std::string("natives/stm/_titleslots/") + title_slots::kGamePictureKey + "/band" + TEX_SUFFIX)),
                                        std::move(band));
            ++n;
        } else {
            t.game_preview = false;
            slog("  the game's own title's picture: none (%s)", err.c_str());
        }
    }
    return n;
}

// reframework\data\SF6_TitleSlots_Data\registry.json: the packs, for the plugin, and what this launch applied. Written
// only when its text changes, and only when title_mods exists; title_mods gone, the file goes too (the plugin offers no pack).
bool save_title_registry(const std::wstring& game_dir, const TitleScan& t) {
    const std::wstring dir = game_dir + L"\\reframework\\data\\SF6_TitleSlots_Data";
    const std::wstring path = dir + L"\\registry.json";
    if (!t.present) {
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && DeleteFileW(path.c_str()))
            slog("title_mods is gone: the title packs' registry removed");
        return true;
    }
    std::string js = "{\n  \"version\": 1,\n  \"packs\": [";
    for (size_t i = 0; i < t.packs.size(); ++i) {
        const auto& p = t.packs[i].info;
        js += i ? ",\n" : "\n";
        js += "    { \"key\": \"" + p.key + "\", \"name\": \"" + json_escape(p.name) + "\", \"author\": \"" + json_escape(p.author) +
              "\", \"source\": \"" + json_escape(p.source) + "\", \"preview\": \"" +
              (p.preview ? title_slots::preview_resource(p.key) : std::string()) + "\", \"thumb\": \"" +
              (p.preview ? title_slots::thumb_resource(p.key) : std::string()) + "\", \"band\": \"" +
              (p.preview ? title_slots::band_resource(p.key) : std::string()) + "\" }";
    }
    js += t.packs.empty() ? "],\n" : "\n  ],\n";
    js += "  \"game_picture\": \"" + (t.game_preview ? title_slots::preview_resource(title_slots::kGamePictureKey) : std::string()) + "\",\n";
    js += "  \"random_picture\": \"" + (t.random_preview ? title_slots::preview_resource(title_slots::kRandomPictureKey) : std::string()) + "\",\n";
    js += "  \"game_thumb\": \"" + (t.game_preview ? title_slots::thumb_resource(title_slots::kGamePictureKey) : std::string()) + "\",\n";
    js += "  \"game_band\": \"" + (t.game_preview ? title_slots::band_resource(title_slots::kGamePictureKey) : std::string()) + "\",\n";
    js += "  \"check_off\": \"" + title_slots::check_resource(false) + "\", \"check_on\": \"" + title_slots::check_resource(true) + "\",\n";
    js += "  \"applied\": { \"pack\": \"" + title_key(t, t.choice.title) + "\", \"skip_intro\": " +
          (t.settings.skip_intro ? "true" : "false") + ", \"random\": " + (t.choice.random ? "true" : "false") + " }\n}\n";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::vector<uint8_t> old;
    if (read_file(path, old) && std::string(old.begin(), old.end()) == js) return true;
    return write_text(path, js);
}

// ---------------------------------------------------------------------------------------------
// UI packs (ui_slots.hpp): the Fluffy options of reframework\ui_mods, in the stage pak. Every option's files at private paths
// (the live switch: the redirect serves the ticked ones), the launch's winner of each real file at its real path too (the game
// reads some UI files once, at boot, before the hook may be armed, and keeps them: the character select's portraits, 10/11),
// the game's own copy of each real path written that way (switching back to it in the game), and the pictures.
// ---------------------------------------------------------------------------------------------

// Part of the UI packs' fingerprint: bump it when what is written of a pack changes
const char* UI_FORMAT_VERSION = "uislots-3";              // 2: roots gathered only when alternatives (Jaccard), a later pack wins
                                                          // 3: the pak also holds the game's own fighter textures; subset choices (<id>@<fid>)
// The pictures stop there (1920x1080 BC1: 1 MB each), so a ui_mods of hundreds of options does not grow the pak without end
const uint64_t UI_PICTURES_BUDGET = 256ull << 20;

struct UIScan {
    bool present = false;              // reframework\ui_mods exists: nothing is done without it
    std::vector<Option> opts;          // every node found, its files listed (not read), by path (ui_slots::Node::found)
    std::vector<ui_slots::Pack> packs; // registry order
    ui_slots::Choices applied;         // settings.json's ui_choices that name an option: what this launch writes at the real paths
    std::string fingerprint;           // added to the stage pak's ("" without ui_mods)
};

std::string ui_tex_entry(const std::string& resource) { return "natives/stm/" + resource + ".241101895"; }

UIScan scan_ui(const std::wstring& game_dir) {
    UIScan u;
    const std::wstring dir = game_dir + L"\\reframework\\ui_mods";
    if (!dir_exists(dir)) return u;
    u.present = true;
    const auto sources = list_sources(dir);
    for (auto& s : sources) {
        const std::string n = narrow(s.name);
        if (s.dir) {
            collect_options(s.path, n, n, true, 0, u.opts, false, true);
        } else if (s.archive != ArchiveKind::None) {
            std::wstring out;
            if (unpack_archive(s, dir + L"\\.cache", out)) collect_options(out, n, narrow(stem(s.name)), true, 0, u.opts, false, true);
        } else {
            slog("  ui_mods: %s: a .pak is not read as a UI pack, ignored", n.c_str());
        }
    }
    std::stable_sort(u.opts.begin(), u.opts.end(), [](const Option& a, const Option& b) { return lower_a(a.rel) < lower_a(b.rel); });
    std::vector<ui_slots::Found> found;
    for (auto& o : u.opts) {
        ui_slots::Found f;
        f.path = o.rel;
        f.info = ui_slots::parse_modinfo(o.modinfo);
        if (f.info.name.empty()) f.info.name = ui_slots::to_utf8(o.name);   // no modinfo: the folder's or the archive's name
        for (auto& file : o.files) {
            f.files.push_back(file.hash);
            ui_slots::hud_look(f.hud, file.path);
        }
        found.push_back(std::move(f));
    }
    std::vector<std::string> notes;
    u.packs = ui_slots::build_all(found, &notes);
    for (auto& s : notes) slog("  ui_mods: %s", s.c_str());

    std::vector<uint8_t> data;
    const bool have_settings = read_file(game_dir + L"\\reframework\\data\\SF6_CostumeSlots_data\\settings.json", data);
    for (auto& p : u.packs)                                // the fighter folders of each node's files: what "<id>@<fid>" may name
        for (auto& nd : p.nodes) {
            if (nd.title || p.hud) continue;
            std::set<std::string> fids;
            for (auto& file : u.opts[nd.found].files) {
                const std::string fid = ui_slots::fighter_of_path(file.path);
                if (!fid.empty()) fids.insert(fid);
            }
            nd.fids.assign(fids.begin(), fids.end());
        }
    const ui_slots::Choices choices = have_settings ? ui_slots::parse_settings_choices(std::string(data.begin(), data.end())) : ui_slots::Choices{};
    u.applied = ui_slots::applied(u.packs, choices);
    size_t ticked = 0, ignored = 0;
    for (auto& [key, ids] : choices) {
        auto a = u.applied.find(key);
        const size_t kept = a == u.applied.end() ? 0 : a->second.size();
        ticked += kept;
        ignored += ids.size() - kept;
    }

    // What the pak holds: the sources by name, size and date, and the ticked options (written at the real paths)
    u.fingerprint = std::string(UI_FORMAT_VERSION) + "\n";
    for (auto& s : sources) {
        const std::string n = narrow(s.name);
        if (s.dir) fingerprint_dir(s.path, "ui_mods/" + n, u.fingerprint);
        else u.fingerprint += "ui_mods/" + n + "|" + std::to_string(s.size) + "|" + std::to_string(s.mtime) + "\n";
    }
    for (auto& p : u.packs)                                // only with a battle HUD: every other pak stays up to date
        if (p.hud) u.fingerprint += "hud-4|" + p.key + "|" + std::to_string(p.hud) + "\n";
    for (auto& [key, ids] : u.applied) {
        u.fingerprint += "ticked|" + key;
        for (auto& id : ids) u.fingerprint += "|" + id;
        u.fingerprint += "\n";
    }

    std::string names;
    for (auto& p : u.packs) {
        if (p.hud) {
            names += (names.empty() ? "\"" : ", \"") + p.name + "\" (a battle HUD, " + std::to_string(p.nodes.size()) + " part(s), on the game's HUD " +
                     std::to_string(p.hud) + ")";
            continue;
        }
        size_t options = 0, one = 0, groups = 0;
        std::vector<std::string> seen;
        for (auto& nd : p.nodes) {
            if (nd.title) continue;
            ++options;
            if (!nd.one) continue;
            ++one;
            if (std::find(seen.begin(), seen.end(), nd.group) == seen.end()) { seen.push_back(nd.group); ++groups; }
        }
        names += (names.empty() ? "\"" : ", \"") + p.name + "\" (" + std::to_string(options) + " option(s): " + std::to_string(groups) +
                 " one-of group(s), " + std::to_string(options - one) + " box(es)" + (p.gathered ? ", gathered" : "") + ")";
    }
    slog("ui_mods: %zu node(s), %zu pack(s)%s%s", u.opts.size(), u.packs.size(), names.empty() ? "" : ": ", names.c_str());
    slog("  ui_choices: %zu option(s) ticked in %zu pack(s)%s%s", ticked, u.applied.size(),
         ignored ? (", " + std::to_string(ignored) + " id(s) that name no option ignored").c_str() : "",
         have_settings ? "" : " (no settings.json: nothing ticked)");
    // The choices are written at the real paths: one changed in the game since the last launch rebuilds the stage pak (said
    // plainly: the build takes a while and the user did nothing but tick a box)
    std::vector<uint8_t> old;
    if (read_file(game_dir + L"\\reframework\\data\\SF6_UISlots_Data\\registry.json", old)) {
        const std::string was(old.begin(), old.end()), now = ui_slots::registry_text({}, u.applied, {});
        const size_t a = was.find("\"applied\""), b = now.find("\"applied\"");
        if (a != std::string::npos && was.substr(a) != now.substr(b))
            slog("  ui_choices differ from the last launch's: the stage pak is rebuilt to write them at the real paths");
    }
    return u;
}

// Every option's files at its private paths, read one option at a time and checked like a stage mod's; then the launch's winner
// of each real file (ui_slots::winners of the ticked options) at its real path, the same data stored once; then the game's own
// copy of each real path written, from re_chunk_000.pak and its sub paks (the switch back to it).
void add_ui_files(UIScan& u, PakWriter& writer, const std::wstring& game_dir, size_t& n_private, size_t& n_real, size_t& n_game) {
    n_private = n_real = n_game = 0;
    if (!u.present) return;
    using Clock = std::chrono::steady_clock;
    auto since = [](Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); };
    const auto t_start = Clock::now();
    double ms_read = 0, ms_check = 0;                     // reading the files, check_textures
    std::vector<ui_slots::Served> served;
    struct Copy { std::string src; OptFile listed; };
    std::unordered_map<uint64_t, Copy> copies;            // private hash -> what its data was read from
    std::map<uint64_t, std::string> fighter_tex;          // real hash -> path, for every fighter texture of any option
    PakReader face_base;                                  // the game's own portraits' prefabs, for the battle HUDs' (ui_slots::hud_face)
    std::vector<std::unique_ptr<PakReader>> face_subs;
    const bool faces = std::any_of(u.packs.begin(), u.packs.end(), [](const ui_slots::Pack& p) { return p.hud != 0; }) &&
                       open_game_paks(game_dir, face_base, face_subs);
    size_t n_faces = 0;
    struct Screens { std::map<std::string, std::vector<uint8_t>> files; std::vector<std::string> have; };   // resource path -> data (not the pictures')
    std::map<std::string, Screens> screens;               // a battle HUD's key -> its announcements' files (ui_slots::hud_kept)
    for (size_t pi = 0; pi < u.packs.size(); ++pi) {
        const ui_slots::Pack& p = u.packs[pi];
        for (size_t k = 0; k < p.nodes.size(); ++k) {
            const ui_slots::Node& nd = p.nodes[k];
            if (nd.title) continue;
            const Option& o = u.opts[nd.found];
            Option sel;
            sel.rel = "ui_mods/" + o.rel;
            const auto t_read = Clock::now();
            for (auto& f : o.files) {
                OptFile g = f;                                // listed: no data yet
                if (!read_file(g.file, g.data)) { slog("  cannot read %s", narrow(g.file).c_str()); continue; }
                g.dsize = (int64_t)g.data.size();
                sel.files.push_back(std::move(g));
            }
            ms_read += since(t_read);
            const auto t_check = Clock::now();
            check_textures(sel);
            ms_check += since(t_check);
            ui_slots::Served s{ p.key, nd.id, nd.depth, int(k), {}, int(pi), {} };
            for (auto& f : sel.files) {
                const uint64_t h = pak_path_hash(std::string_view(ui_slots::private_path(p.key, nd.id, f.path)));
                const std::string fid = p.hud ? std::string() : ui_slots::fighter_of_path(f.path);   // a HUD's portraits: no choice per fighter
                if (!fid.empty()) {
                    s.fid[f.hash] = fid;
                    if (!ui_slots::texture_resource(f.cased).empty()) fighter_tex[f.hash] = f.path;
                }
                Copy c{ "ui:" + nd.id + ":" + f.path, OptFile{ f.hash, {}, 0, 0, f.path, f.file, f.cased } };
                const std::string face = p.hud && faces ? ui_slots::hud_face(f.path) : std::string();
                std::vector<uint8_t> face_pfb;
                std::string face_tex;
                if (const PakEntry* e = face.empty() ? nullptr : face_base.find(pak_path_hash(std::string_view(ui_slots::hud_face_game(face))))) {
                    face_pfb = face_base.read(*e);
                    face_tex = ui_slots::hud_pfb_patch(face_pfb, p.key, "face_" + face);
                }
                if (p.hud && ui_slots::hud_kept(f.path)) {
                    ui_slots::HudPath at;
                    ui_slots::hud_path(f.path, at);
                    Screens& sc = screens[p.key];
                    const std::string own = ui_slots::hud_own_entry(p.key, f.path);
                    if (!ui_slots::hud_is(at.resource, ".tex")) {
                        sc.files[at.resource] = f.data;
                    } else if (!own.empty()) {
                        writer.add_raw(pak_path_hash(std::string_view(own)), std::vector<uint8_t>(f.data), f.attrib, f.dsize);
                        sc.have.push_back(at.resource);
                    }
                }
                if (!face_tex.empty())
                    writer.add_raw(pak_path_hash(std::string_view(ui_tex_entry(face_tex))), std::vector<uint8_t>(f.data), f.attrib, f.dsize);
                writer.add_raw(h, std::move(f.data), f.attrib, f.dsize);
                writer.note_source(c.src);
                if (!face_tex.empty()) {
                    writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/" + ui_slots::hud_face_pfb(p.key, face) + ".17")), std::move(face_pfb));
                    ++n_faces;
                }
                copies[h] = std::move(c);
                s.files.push_back({ f.hash, h });
                ++n_private;
            }
            std::sort(s.files.begin(), s.files.end());
            served.push_back(std::move(s));
        }
    }
    const double ms_private = since(t_start);
    if (faces) slog("  ui_mods: battle HUDs: %zu portrait(s) with a prefab of their own", n_faces);
    for (auto& [key, sc] : screens) {
        // the mod's own file, else the game's
        auto file = [&](const std::string& resource, const std::string& version, bool& mods) {
            auto it = sc.files.find(resource);
            mods = it != sc.files.end();
            if (mods) return it->second;
            const PakEntry* e = faces ? face_base.find(pak_path_hash(std::string_view("natives/stm/" + resource + version))) : nullptr;
            return e ? face_base.read(*e) : std::vector<uint8_t>();
        };
        std::map<std::string, std::vector<uint8_t>> made;
        std::vector<std::string> links;
        for (int n = 30201; n <= 30219; ++n) {
            const std::string id = "ui" + std::to_string(n);
            bool mods = false;
            std::vector<uint8_t> gui = file(std::string(ui_slots::kHudScreens) + id + "/" + id + ".gui", ".530035", mods);
            if (gui.empty()) continue;
            for (auto& l : ui_slots::hud_screen_links(gui)) if (std::find(links.begin(), links.end(), l) == links.end()) links.push_back(l);
            made[id] = std::move(gui);
        }
        const std::vector<std::string> pictures = sc.have;
        for (auto& l : links) {
            bool mods = false;
            const std::string version = ui_slots::hud_is(l, ".uvs") ? ".7" : ".31";
            std::vector<uint8_t> data = file(l, version, mods);
            const std::string own = ui_slots::hud_own(key, l);
            if (data.empty() || own.empty() || (ui_slots::hud_screen_patch(data, key, pictures) == 0 && !mods)) continue;
            writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/" + own + version)), std::move(data));
            sc.have.push_back(l);
        }
        std::string names;
        for (auto& [id, gui] : made) {
            const bool mods = sc.files.count(std::string(ui_slots::kHudScreens) + id + "/" + id + ".gui") != 0;
            if (ui_slots::hud_screen_patch(gui, key, sc.have) == 0 && !mods) continue;
            writer.add_uncompressed(pak_path_hash(std::string_view(ui_slots::hud_screen_entry(key, id))), std::move(gui));
            names += " " + id;
        }
        slog("  ui_mods: battle HUD %s: announcements of its own:%s (%zu picture(s), %zu material(s) and sheet(s))", key.c_str(),
             names.empty() ? " none" : names.c_str(), pictures.size(), sc.have.size() - pictures.size());
    }
    const ui_slots::HashMap written = ui_slots::winners(served, u.applied);
    for (auto& [real, h] : written) {
        const Copy& c = copies[h];
        if (writer.add_same_source(real, c.src)) { ++n_real; continue; }
        Option again;                                         // not shared after all: read (and checked) again for the real path
        again.rel = "ui_mods/" + c.src;
        OptFile g = c.listed;
        if (!read_file(g.file, g.data)) { slog("  cannot read %s", narrow(g.file).c_str()); continue; }
        g.dsize = (int64_t)g.data.size();
        again.files.push_back(std::move(g));
        check_textures(again);
        if (again.files.empty()) continue;
        writer.add_raw(real, std::move(again.files[0].data), again.files[0].attrib, again.files[0].dsize);
        ++n_real;
    }
    if (written.empty() && fighter_tex.empty()) return;
    const auto t_game = Clock::now();
    PakReader base;
    std::vector<std::unique_ptr<PakReader>> subs;
    if (!open_game_paks(game_dir, base, subs)) {
        slog("  ui packs: re_chunk_000.pak not readable: no copy of the game's own files, unticking in the game keeps this launch's");
        return;
    }
    std::unordered_map<uint64_t, bool> done;              // real hashes whose game copy is in the pak
    for (auto& [real, h] : written) {
        const PakEntry* e = base.find(real);
        if (!e) continue;
        std::vector<uint8_t> raw = base.read_raw(*e);
        if (raw.empty()) continue;
        writer.add_raw(pak_path_hash(std::string_view(ui_slots::game_path(copies[h].listed.path))), std::move(raw), e->attributes,
                       e->decompressed_size);
        done[real] = true;
        ++n_game;
    }
    // the game's own copy of every fighter texture of any option (the plugin shows it for "the game's own" value), written or not
    size_t n_fighter = 0;
    for (auto& [real, path] : fighter_tex) {
        if (done.count(real)) continue;
        const PakEntry* e = base.find(real);
        if (!e) continue;
        std::vector<uint8_t> raw = base.read_raw(*e);
        if (raw.empty()) continue;
        writer.add_raw(pak_path_hash(std::string_view(ui_slots::game_path(path))), std::move(raw), e->attributes, e->decompressed_size);
        done[real] = true;
        ++n_fighter;
    }
    slog("  ui packs: %zu file(s) of the ticked options at the real paths, the game's own of %zu of them copied for the switch back, "
         "and of %zu more fighter texture(s) for the plugin (private copies %.0f ms: read %.0f, checked %.0f; game paks %.0f ms)",
         n_real, n_game, n_fighter, ms_private, ms_read, ms_check, since(t_game));
}

// The battle HUDs' thumbnails: the game's own prefabs of its default HUD's (small, large), naming the mod's picture (`tex`, its first
// part's). The registry says "" for a HUD without them: the plugin shows the thumbnail of the HUD it stands in for.
std::string hud_thumb_entry(const std::string& key, bool large) { return "natives/stm/" + ui_slots::hud_thumb(key, large) + ".17"; }
void add_hud_thumbs(const std::map<std::string, std::vector<uint8_t>>& pictures, PakWriter& writer, const std::wstring& game_dir) {
    if (pictures.empty()) return;
    PakReader base;
    std::vector<std::unique_ptr<PakReader>> subs;
    if (!open_game_paks(game_dir, base, subs)) { slog("  ui_mods: re_chunk_000.pak not readable: the battle HUDs without thumbnails"); return; }
    for (auto& [key, tex] : pictures) {
        std::vector<uint8_t> pfb[2];
        std::string picture[2];
        for (int large = 0; large < 2; ++large) {
            const PakEntry* e = base.find(pak_path_hash(std::string_view(std::string("natives/stm/product/gui/data/hudvariant/thumbnail/prefab/battlehud_") +
                                                                         (large ? "l" : "s") + "_01_im.pfb.17")));
            if (e) pfb[large] = base.read(*e);
            if (!pfb[large].empty()) picture[large] = ui_slots::hud_pfb_patch(pfb[large], key, "hud");
        }
        if (picture[0].empty() || picture[1].empty()) { slog("  ui_mods: %s: no thumbnail (the game's own not found, or not as expected)", key.c_str()); continue; }
        for (int large = 0; large < 2; ++large) {
            if (large == 0 || picture[1] != picture[0]) writer.add_uncompressed(pak_path_hash(std::string_view(ui_tex_entry(picture[large]))), tex);
            writer.add_uncompressed(pak_path_hash(std::string_view(hud_thumb_entry(key, large != 0))), std::move(pfb[large]));
        }
    }
}

// Every node's picture (its modinfo screenshot, else the first image of its folder) at 1920x1080 like a title pack's, and the
// pack's: the first of its nodes that has one (the root's when it has one). Identical pictures are stored once (the writer
// compares contents). Past UI_PICTURES_BUDGET the others are left out (the registry says so: preview "").
size_t add_ui_previews(UIScan& u, PakWriter& writer, const std::wstring& game_dir) {
    size_t n = 0;
    uint64_t bytes = 0;
    const auto t_start = std::chrono::steady_clock::now();
    struct Done {                                          // the line, whichever way the function ends
        size_t& n; const PicCache& c; std::chrono::steady_clock::time_point t;
        ~Done() {
            slog("  ui packs: %zu picture(s), %zu from the cache, %zu converted (%.0f ms)", n, c.hits, c.made,
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
        }
    } done{ n, g_pic_ui, t_start };
    std::map<std::string, std::vector<uint8_t>> huds;      // a battle HUD's key -> its picture
    struct Thumbs {                                        // written whichever way the function ends
        std::map<std::string, std::vector<uint8_t>>& h; PakWriter& w; const std::wstring& g;
        ~Thumbs() { add_hud_thumbs(h, w, g); }
    } thumbs{ huds, writer, game_dir };
    for (auto& p : u.packs) {
        bool pack_done = false;
        for (auto& nd : p.nodes) {
            const Option& o = u.opts[nd.found];
            if (o.screenshot.empty() || !image_header_ok(lp(o.screenshot))) continue;
            if (bytes >= UI_PICTURES_BUDGET) {
                slog("  ui_mods: the pictures reached %llu MB: the others are left out", (unsigned long long)(UI_PICTURES_BUDGET >> 20));
                return n;
            }
            std::vector<uint8_t> tex;
            std::string err;
            if (!pic_make(g_pic_ui, "ui", o.screenshot, tex, err)) {
                slog("  ui_mods: %s: no picture (%s)", o.rel.c_str(), err.c_str());
                continue;
            }
            bytes += tex.size();
            if (!pack_done) writer.add_uncompressed(pak_path_hash(std::string_view(ui_tex_entry(ui_slots::pack_preview(p.key)))), tex);
            if (p.hud && !pack_done) huds[p.key] = tex;
            pack_done = true;
            if (p.hud) break;                              // one picture: a HUD is one entry
            writer.add_uncompressed(pak_path_hash(std::string_view(ui_tex_entry(ui_slots::node_preview(p.key, nd.id)))), std::move(tex));
            ++n;
        }
    }
    return n;
}

// The UI tables for the redirect, kept only where the stage pak holds the copy (an up-to-date pak was built by this same code
// from the same mods and choices; a texture left out by check_textures has no copy), and the pictures the pak holds.
ui_slots::Tables g_ui;
void make_ui_tables(UIScan& u, const std::wstring& pak_path) {
    g_ui = ui_slots::Tables{};
    g_ui.present = u.present;
    if (!u.present) return;
    std::unordered_map<uint64_t, bool> held;
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(pak_path).c_str(), L"rb") == 0 && f) {
        std::vector<KpkaEntry> idx;
        if (kpka_index(f, idx)) for (auto& k : idx) held[k.hash] = true;
        fclose(f);
    }
    auto has = [&](const std::string& path) { return held.count(pak_path_hash(std::string_view(path))) != 0; };
    std::unordered_map<uint64_t, const OptFile*> listed;   // real hash -> a file of that path (its natives path, its case)
    size_t copies = 0;
    for (size_t pi = 0; pi < u.packs.size(); ++pi) {
        ui_slots::Pack& p = u.packs[pi];
        p.picture = has(ui_tex_entry(ui_slots::pack_preview(p.key)));
        p.thumbs = p.hud && has(hud_thumb_entry(p.key, false)) && has(hud_thumb_entry(p.key, true));
        for (int n = 30201; p.hud && n <= 30219; ++n)
            if (has(ui_slots::hud_screen_entry(p.key, "ui" + std::to_string(n)))) p.screens.push_back("ui" + std::to_string(n));
        for (size_t k = 0; k < p.nodes.size(); ++k) {
            ui_slots::Node& nd = p.nodes[k];
            nd.preview = has(ui_tex_entry(ui_slots::node_preview(p.key, nd.id)));
            if (nd.title) continue;
            ui_slots::Served s{ p.key, nd.id, nd.depth, int(k), {}, int(pi), {} };
            nd.fighters.clear();
            size_t under_fighter = 0;
            for (auto& file : u.opts[nd.found].files) {
                const uint64_t h = pak_path_hash(std::string_view(ui_slots::private_path(p.key, nd.id, file.path)));
                if (!held.count(h)) continue;
                if (p.hud) {
                    if (ui_slots::hud_kept(file.path)) continue;   // the plugin gives the screen (Pack::screens)
                    const std::string face = ui_slots::hud_face(file.path);
                    if (!face.empty() && has("natives/stm/" + ui_slots::hud_face_pfb(p.key, face) + ".17")) {
                        p.faces.push_back(face);           // the plugin hands it over: the real file stays the game's
                        continue;
                    }
                }
                s.files.push_back({ file.hash, h });
                if (p.hud) continue;                       // served while a fight is loaded with it: nothing on screen is changed for it
                listed[file.hash] = &file;
                const std::string fid = ui_slots::fighter_of_path(file.path);
                if (!fid.empty()) {
                    s.fid[file.hash] = fid;
                    ++under_fighter;
                    nd.fighters[fid];                      // the key exists even when none of its files is a texture
                }
                const std::string res = ui_slots::texture_resource(file.cased);
                if (res.empty()) continue;
                g_ui.names[file.hash] = res;
                g_ui.names[h] = ui_slots::texture_resource(ui_slots::private_path(p.key, nd.id, file.cased));
                if (fid.empty()) continue;
                nd.fighters[fid].push_back(res);
                const uint64_t gh = pak_path_hash(std::string_view(ui_slots::game_path(file.path)));
                if (held.count(gh)) g_ui.game_textures[res] = ui_slots::texture_resource(ui_slots::game_path(file.cased));
            }
            std::sort(s.files.begin(), s.files.end());
            for (auto& [fid, res] : nd.fighters) {
                std::sort(res.begin(), res.end());
                res.erase(std::unique(res.begin(), res.end()), res.end());
            }
            nd.fighters_only = under_fighter > 0 && under_fighter == s.files.size();
            nd.files = s.files.size();
            copies += s.files.size();
            g_ui.options.push_back(std::move(s));
        }
    }
    g_ui.launch = u.applied;
    for (auto& w : ui_slots::winners(g_ui.options, u.applied)) {
        if (!held.count(w.first)) continue;
        g_ui.written.push_back(w);
        const OptFile* file = listed[w.first];
        const uint64_t gh = pak_path_hash(std::string_view(ui_slots::game_path(file->path)));
        if (!held.count(gh)) continue;
        g_ui.game.push_back({ w.first, gh });
        const std::string res = ui_slots::texture_resource(file->cased);
        if (!res.empty()) g_ui.names[gh] = ui_slots::texture_resource(ui_slots::game_path(file->cased));
    }
    g_ui.packs = u.packs;
    slog("ui packs: %zu pack(s), %zu option(s), %zu private copies; this launch: %zu file(s) at the real paths, %zu copies of the game's own",
         u.packs.size(), g_ui.options.size(), copies, g_ui.written.size(), g_ui.game.size());
}

// reframework\data\SF6_UISlots_Data\registry.json: the packs, for the plugin, and what this launch wrote. Written only when its
// text changes, and only when ui_mods exists; ui_mods gone, the file goes too (the plugin offers no pack).
bool save_ui_registry(const std::wstring& game_dir, const UIScan& u) {
    const std::wstring dir = game_dir + L"\\reframework\\data\\SF6_UISlots_Data";
    const std::wstring path = dir + L"\\registry.json";
    if (!u.present) {
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && DeleteFileW(path.c_str()))
            slog("ui_mods is gone: the UI packs' registry removed");
        return true;
    }
    const std::string js = ui_slots::registry_text(u.packs, u.applied, g_ui.game_textures);
    CreateDirectoryW(dir.c_str(), nullptr);
    std::vector<uint8_t> old;
    if (read_file(path, old) && std::string(old.begin(), old.end()) == js) return true;
    return write_text(path, js);
}

// ---------------------------------------------------------------------------------------------
// The suite's own pictures: reframework\data\SF6_SuitePictures\<name>.png / .jpg (the Profile Mod's Zen screen: zen_bg, zen_dot),
// each at natives/stm/_suite/<name>.tex (make_suite_picture_tex). What the pak holds is listed in packed.txt there (one name a
// line), written once the pak is: a module loads a picture only when it is listed (a resource the game does not have is never asked
// for). Removed at the start of every rebuild, so it never lists what an older pak had.
// ---------------------------------------------------------------------------------------------
constexpr const char* SUITE_FORMAT_VERSION = "suite pictures 1";
struct SuiteScan {
    struct Pic { std::string name; std::wstring path; };
    std::vector<Pic> pics;
    std::string fingerprint;           // added to the stage pak's ("" without pictures)
    std::wstring dir;
};
SuiteScan scan_suite(const std::wstring& game_dir) {
    SuiteScan s;
    s.dir = game_dir + L"\\reframework\\data\\SF6_SuitePictures";
    if (!dir_exists(s.dir)) return s;
    std::vector<DirEntry> files = list_dir(s.dir);
    std::sort(files.begin(), files.end(), [](const DirEntry& a, const DirEntry& b) { return a.name < b.name; });
    for (const DirEntry& e : files) {
        if (e.dir) continue;
        const std::wstring ext = lower_w(e.name.substr(stem(e.name).size()));
        if (ext != L".png" && ext != L".jpg" && ext != L".jpeg") continue;
        std::string name = narrow(lower_w(stem(e.name)));
        bool plain = !name.empty();
        for (char c : name) plain = plain && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-');
        if (!plain) { slog("  suite pictures: %s skipped (a name of a-z, 0-9, _ and - only)", narrow(e.name).c_str()); continue; }
        s.pics.push_back({ name, s.dir + L"\\" + e.name });
        s.fingerprint += "suite/" + narrow(e.name) + "|" + std::to_string(e.size) + "|" + std::to_string(e.mtime) + "\n";
    }
    if (!s.fingerprint.empty()) s.fingerprint = std::string(SUITE_FORMAT_VERSION) + "\n" + s.fingerprint;
    return s;
}
size_t add_suite_pictures(const SuiteScan& s, PakWriter& writer, std::string& packed) {
    size_t n = 0;
    for (const SuiteScan::Pic& p : s.pics) {
        std::vector<uint8_t> tex;
        std::string err;
        bool full = false;
        if (!make_suite_picture_tex(p.path, tex, err, &full)) { slog("  suite pictures: %s: not added (%s)", p.name.c_str(), err.c_str()); continue; }
        const size_t bytes = tex.size();
        writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/_suite/" + p.name + TEX_SUFFIX)), std::move(tex));
        packed += p.name + "\n";
        ++n;
        slog("  suite pictures: %s (%s, %zu KB)", p.name.c_str(), full ? "the whole screen" : "its own size", bytes / 1024);
    }
    return n;
}

// ---------------------------------------------------------------------------------------------
// Sound mods (reframework\sound_mods, sound_mods.hpp): the game's own sound files changed, a fighter's voice first
// ---------------------------------------------------------------------------------------------

// Part of the stage pak's fingerprint: bump it when what is written of a sound mod changes (2: a fighter's voice at private paths, one
// copy per mod and fighter, chosen in the game; nothing of it at the real paths)
const char* SOUND_FORMAT_VERSION = "soundmods-2";

struct SoundScan {
    bool present = false;              // reframework\sound_mods exists
    std::vector<Option> mods;          // each mod found (a folder or an archive's tree holding natives: its sound files listed, not
                                       // read), in the order of their paths in sound_mods, case-insensitive: of two mods that change
                                       // the same file, the later one's is used (said in the log)
    std::string fingerprint;           // added to the stage pak's ("" without a sound mod: the fingerprint is then the one it always was)
    std::vector<vfx_colour::Table> colour;   // vfx_mods only: the Color Mod's colour tables, one per fighter (its colour slots P1, P2)
};

// The game's paks as a fingerprint's lines: a game update (its paks changed) rebuilds what is made from the game's files
std::string game_paks_fingerprint(const std::wstring& game_dir) {
    std::string fp;
    for (int k = -1; k < 16; ++k) {
        wchar_t name[64];
        if (k < 0) wcscpy_s(name, L"re_chunk_000.pak");
        else swprintf_s(name, L"re_chunk_000.pak.sub_%03d.pak", k);
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (!GetFileAttributesExW((game_dir + L"\\" + name).c_str(), GetFileExInfoStandard, &fa)) continue;
        fp += "game|" + narrow(name) + "|" + std::to_string((uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow) + "|" +
              std::to_string((uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime) + "\n";
    }
    return fp;
}

// What the Manager places (sound_mods\<Character>\<mod>, or sound_mods\<mod> for several characters) and what a player puts there by
// hand: folders (their natives tree at any depth, as Fluffy installs them) and archives, at the top or in a character's folder.
// keep: the files of a mod taken from it; need: a mod without one of these is no mod of this folder.
SoundScan scan_mod_folder(const std::wstring& game_dir, const wchar_t* folder, const std::string& tag, bool (*keep)(const std::string&),
                          bool (*need)(const std::string&), const char* format_version) {
    SoundScan s;
    const std::wstring dir = game_dir + L"\\reframework\\" + folder;
    if (!dir_exists(dir)) return s;
    s.present = true;
    const std::wstring cache = dir + L"\\.cache";
    std::string fp;
    // the name a voice choice shows: its modinfo's, else its archive's (the Manager's name for it), else its folder's
    auto shown = [&](size_t from, const std::string& archive) {
        for (size_t k = from; k < s.mods.size(); ++k) s.mods[k].shown = s.mods[k].named || archive.empty() ? s.mods[k].name : archive;
    };
    auto take_archive = [&](const Source& a, const std::string& rel) {
        std::wstring out;
        const size_t from = s.mods.size();
        if (unpack_archive(a, cache, out)) collect_options(out, rel, narrow(stem(a.name)), true, 0, s.mods, false);
        shown(from, narrow(stem(a.name)));
    };
    for (auto& src : list_sources(dir)) {
        const std::string n = narrow(src.name);
        if (src.dir) {
            const size_t from = s.mods.size();
            collect_options(src.path, n, n, true, 0, s.mods, false);
            shown(from, std::string());
            for (auto& in : list_sources(src.path))   // a character's folder: its archives
                if (!in.dir && in.archive != ArchiveKind::None) take_archive(in, n + "/" + narrow(in.name));
                else if (!in.dir) slog("  %s: %s/%s: a .pak is not read as a mod of this folder, ignored", tag.c_str(), n.c_str(), narrow(in.name).c_str());
            fingerprint_dir(src.path, tag + "/" + n, fp);
        } else if (src.archive != ArchiveKind::None) {
            take_archive(src, n);
            fp += tag + "/" + n + "|" + std::to_string(src.size) + "|" + std::to_string(src.mtime) + "\n";
        } else {
            slog("  %s: %s: a .pak is not read as a mod of this folder, ignored", tag.c_str(), n.c_str());
        }
    }
    // only their sound files: anything else is another loader's (a costume, a stage) and left out here
    std::string names;
    size_t files = 0;
    for (size_t i = s.mods.size(); i-- > 0;) {
        Option& o = s.mods[i];
        const size_t before = o.files.size();
        o.files.erase(std::remove_if(o.files.begin(), o.files.end(), [&](const OptFile& f) { return !keep(f.path); }),
                      o.files.end());
        if (o.files.size() != before)
            slog("  %s: %s: %zu file(s) of another kind left out", tag.c_str(), o.rel.c_str(), before - o.files.size());
        if (std::none_of(o.files.begin(), o.files.end(), [&](const OptFile& f) { return need(f.path); })) s.mods.erase(s.mods.begin() + i);
    }
    std::stable_sort(s.mods.begin(), s.mods.end(), [](const Option& a, const Option& b) { return lower_a(a.rel) < lower_a(b.rel); });
    for (auto& o : s.mods) {
        files += o.files.size();
        names += (names.empty() ? "\"" : ", \"") + o.rel + "\" (" + std::to_string(o.files.size()) + ")";
    }
    slog("%s: %zu mod(s), %zu file(s)%s%s", tag.c_str(), s.mods.size(), files, names.empty() ? "" : ": ", names.c_str());
    if (s.mods.empty()) return s;
    // The merged banks hold the game's own lines: a game update (its paks changed) rebuilds them
    s.fingerprint = std::string(format_version) + "\n" + fp + game_paks_fingerprint(game_dir);
    return s;
}

SoundScan scan_sounds(const std::wstring& game_dir) {
    return scan_mod_folder(game_dir, L"sound_mods", "sound_mods", sound_mods::is_sound_path, sound_mods::is_sound_path, SOUND_FORMAT_VERSION);
}

// VFX mods (reframework\vfx_mods, vfx_mods.hpp): their efx and provider files, nothing else. Part of the stage pak's fingerprint: bump the
// version when what is written of a VFX mod changes (2: the chain found from the costume scenes, the mod's provider files used). The chain
// is built from the game's own files, so a game update rebuilds it too.
// 3 (18/12): every VFX file of a mod, common slots, shapes; 4 (19/12): colour slots; 5 (20/12): the resources a mod's effects name
// outside the VFX folder, the colour slots' reflection maps in grey; 9 (22/12): a mod's textures of before 241101895, the flipped copies
// of a common effect's words, the merged slots (a fighter's slot with a common one), a 7th and an 8th column; 10, 11 (2/1/2027): the
// combined slots (a fighter's mod with his colour)
const char* VFX_FORMAT_VERSION = "vfxmods-11";
SoundScan scan_vfx(const std::wstring& game_dir) {
    SoundScan s = scan_mod_folder(game_dir, L"vfx_mods", "vfx_mods", [](const std::string& p) { return vfx_mods::is_vfx_path(p) || vfx_mods::is_resource_path(p); },
                                  vfx_mods::is_vfx_path, VFX_FORMAT_VERSION);
    // A folder named _colour_p1 / _colour_p2: a colour slot's test copy (19/12 night), made from the colour tables now
    for (size_t i = s.mods.size(); i-- > 0;) {
        const std::string& rel = s.mods[i].rel;
        const size_t sl = rel.find_last_of('/');
        const std::string leaf = lower_a(sl == std::string::npos ? rel : rel.substr(sl + 1));
        if (leaf != "_colour_p1" && leaf != "_colour_p2") continue;
        slog("  vfx_mods: %s: a colour slot's old test copy, left out (the colour slots come from the Color Mod's colour tables)", rel.c_str());
        s.mods.erase(s.mods.begin() + i);
    }
    // The Color Mod's colour tables (vfx_colour_table.hpp): each fighter's two colour slots, made from the game's files
    const std::wstring dir = game_dir + L"\\reframework\\data\\SF6_ColorModNative_data\\vfx_colour";
    std::vector<std::pair<std::wstring, WIN32_FIND_DATAW>> found;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\esf*.txt").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) found.emplace_back(fd.cFileName, fd); } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string fp, bad;
    size_t colours = 0;
    for (auto& [name, f] : found) {
        vfx_colour::Table t;
        std::string why;
        if (!vfx_colour::read(dir + L"\\" + name, t, &why)) { bad += (bad.empty() ? "" : ", ") + narrow(name) + " (" + why + ")"; continue; }
        for (auto& e : t.efx) colours += e.tri.size();
        fp += "vfxcolour|" + narrow(name) + "|" + std::to_string((uint64_t(f.nFileSizeHigh) << 32) | f.nFileSizeLow) + "|" +
              std::to_string((uint64_t(f.ftLastWriteTime.dwHighDateTime) << 32) | f.ftLastWriteTime.dwLowDateTime) + "\n";
        s.colour.push_back(std::move(t));
    }
    if (!bad.empty()) slog("  vfx colour: table(s) not read: %s", bad.c_str());
    if (!s.colour.empty()) {
        if (s.fingerprint.empty()) s.fingerprint = std::string(VFX_FORMAT_VERSION) + "\n" + game_paks_fingerprint(game_dir);
        s.fingerprint += fp;
    }
    slog("vfx colour: %zu table(s), %zu colour(s)", s.colour.size(), colours);
    return s;
}

// A mod's voice banks of each fighter (sound_mods::is_voice_bank), by fighter: one voice slot each
std::map<int, std::vector<const OptFile*>> voice_banks_of(const Option& mod) {
    std::map<int, std::vector<const OptFile*>> out;
    for (auto& f : mod.files) {
        sound_mods::BankName bn;
        if (sound_mods::bank_name(f.path, bn) && sound_mods::is_voice_bank(bn)) out[bn.fighter].push_back(&f);
    }
    return out;
}
bool is_voice_file(const std::string& path) {
    sound_mods::BankName bn;
    return sound_mods::bank_name(path, bn) && sound_mods::is_voice_bank(bn);
}

// Each mod's voice of each fighter is a voice slot (sound_mods.hpp): its copies at private paths, the game's own files untouched. Its
// media banks are merged into the game's own (sound_mods::merge) and the game's event bank of their lines patched in one copy for that
// slot; a mod's own event bank is copied as it is, with the media banks of its group as they are. Any other sound file is at its real
// path, from the mod that wins it (the last in alphabetical order, said in the log): a media bank merged as a voice's, the game's event
// bank patched in one copy per path. n_files: the entries added.
void add_sound_files(const SoundScan& s, PakWriter& writer, const std::wstring& game_dir, size_t& n_files) {
    n_files = 0;
    if (s.mods.empty()) return;
    PakReader base;
    std::vector<std::unique_ptr<PakReader>> subs;
    const bool game = open_game_paks(game_dir, base, subs);
    if (!game) slog("  sound_mods: re_chunk_000.pak not readable: no bank can be fitted to the game's, only other sound files are served");
    auto game_file = [&](const std::string& path, std::vector<uint8_t>& out) {
        const PakEntry* e = game ? base.find(pak_path_hash(std::string_view(path))) : nullptr;
        if (!e) return false;
        out = base.read(*e);
        return !out.empty();
    };
    auto add_hash = [&](uint64_t h, const std::string& path, std::vector<uint8_t> data) {
        if (writer.find(h)) { slog("  sound_mods: %s is written by a title pack or the added music already: the mod's is left out", path.c_str()); return false; }
        writer.add_uncompressed(h, std::move(data));
        ++n_files;
        return true;
    };

    // ---- the voice slots ----
    size_t n_slots = 0;
    for (const Option& mod : s.mods) {
        for (auto& [fighter, files] : voice_banks_of(mod)) {
            const std::string key = sound_mods::voice_key(mod.rel, fighter);
            const char* who = mod.rel.c_str();
            auto add_priv = [&](const std::string& path, std::vector<uint8_t> data) {
                const std::string pp = sound_mods::private_voice_path(key, path);
                return add_hash(pak_path_hash(std::string_view(pp)), pp, std::move(data));
            };
            std::set<std::string> own_events;             // the mod's own event banks of this fighter
            for (const OptFile* f : files) {
                sound_mods::BankName bn;
                if (sound_mods::bank_name(f->path, bn) && bn.event) own_events.insert(f->path);
            }
            struct Event { bool read = false, ok = false; std::vector<uint8_t> data; std::vector<title_slots::SoundPatch> patches; size_t banks = 0; };
            std::map<std::string, Event> events;          // the game's event bank path -> its copy for this slot
            size_t media = 0;
            for (const OptFile* pf : files) {
                sound_mods::BankName bn;
                if (!sound_mods::bank_name(pf->path, bn) || !bn.media) continue;
                OptFile f = *pf;
                if (!read_listed(f)) { slog("  sound_mods: cannot read %s", narrow(f.file).c_str()); continue; }
                const std::string ev = sound_mods::event_bank_of(f.path);
                if (own_events.count(ev)) {
                    if (add_priv(f.path, std::move(f.data))) ++media;
                    slog("  sound_mods: %s (%s): as it is, with the mod's own event bank", f.path.c_str(), who);
                    continue;
                }
                std::vector<uint8_t> game_bank;
                if (!game_file(f.path, game_bank)) {
                    slog("  sound_mods: %s (%s): not a bank of the game: left out (the game never asks for it)", f.path.c_str(), who);
                    continue;
                }
                Event& e = events[ev];
                if (!e.read) { e.read = true; e.ok = game_file(ev, e.data); }
                if (!e.ok) {
                    slog("  sound_mods: %s (%s): not used: its event bank %s is not in the game", f.path.c_str(), who, ev.c_str());
                    continue;
                }
                const sound_mods::Merged m = sound_mods::merge(game_bank, f.data, e.data);
                if (!m.ok) {
                    slog("  sound_mods: %s (%s): not used: %s", f.path.c_str(), who, m.why.c_str());
                    continue;
                }
                const size_t bytes = m.bank.size();
                if (!add_priv(f.path, m.bank)) continue;
                ++media;
                e.patches.insert(e.patches.end(), m.patches.begin(), m.patches.end());
                ++e.banks;
                slog("  sound_mods: %s (%s): %zu of the game's %zu line(s) from the mod: %zu as they are, %zu of another size, %zu ADPCM, "
                     "%zu converted to ADPCM (%.1f MB -> %.1f MB); the game's own kept: %zu streamed, %zu of a format not known here; %zu line(s) "
                     "the game does not have left out; bank %zu -> %zu bytes, %zu sound(s) to patch",
                     f.path.c_str(), who, m.as_is + m.resized + m.adpcm + m.converted, m.game_media, m.as_is, m.resized, m.adpcm, m.converted,
                     m.converted_from / 1048576.0, m.converted_to / 1048576.0, m.kept_streamed, m.kept_unknown, m.unused, f.data.size(), bytes,
                     m.patches.size());
                for (auto& line : m.info) slog("    %s", line.c_str());
            }
            for (auto& [ev, e] : events) {
                if (e.patches.empty()) continue;
                std::vector<uint8_t> copy = e.data;
                title_slots::apply_sound_patches(copy, 0, e.patches);
                if (add_priv(ev, std::move(copy)))
                    slog("  sound_mods: %s: the game's event bank, %zu sound(s) told their line's new codec and size (%zu media bank(s))", ev.c_str(),
                         e.patches.size(), e.banks);
            }
            for (auto& ev : own_events) {
                for (const OptFile* pf : files) {
                    if (pf->path != ev) continue;
                    OptFile f = *pf;
                    if (read_listed(f) && add_priv(f.path, std::move(f.data))) slog("  sound_mods: %s (%s): the mod's own event bank, as it is", ev.c_str(), who);
                }
            }
            if (media) ++n_slots;
            slog(media ? "  sound_mods: %s: fighter %d's voice: choice %s (copies at private paths, served when chosen in the game)"
                       : "  sound_mods: %s: fighter %d's voice: no bank of it can be used: no choice for it%s",
                 who, fighter, media ? key.c_str() : "");
        }
    }
    if (n_slots) slog("  sound_mods: %zu voice choice(s)", n_slots);

    // ---- every other sound file, at its real path ----
    struct Pick { size_t mod; const OptFile* f; };
    std::map<std::string, Pick> pick;                     // natives path (lower case) -> the file used
    for (size_t i = 0; i < s.mods.size(); ++i)
        for (auto& f : s.mods[i].files) {
            if (is_voice_file(f.path)) continue;          // a voice slot's, above
            auto it = pick.find(f.path);
            if (it != pick.end())
                slog("  sound_mods: %s: \"%s\" is used, not \"%s\" (alphabetical order: the last wins)", f.path.c_str(), s.mods[i].rel.c_str(),
                     s.mods[it->second.mod].rel.c_str());
            pick[f.path] = { i, &f };
        }
    auto add = [&](const std::string& path, std::vector<uint8_t> data) {
        return add_hash(pak_path_hash(std::string_view(path)), path, std::move(data));
    };
    struct Event { bool read = false, ok = false, own = false; std::vector<uint8_t> data; std::vector<title_slots::SoundPatch> patches; size_t banks = 0; };
    std::map<std::string, Event> events;                  // event bank path -> the one its media banks are played by
    auto event_for = [&](const std::string& path) -> Event& {
        Event& e = events[path];
        if (e.read) return e;
        e.read = true;
        auto own = pick.find(path);
        if (own != pick.end()) {
            OptFile g = *own->second.f;
            e.own = true;
            e.ok = read_listed(g);
            e.data = std::move(g.data);
        } else {
            e.ok = game_file(path, e.data);
        }
        return e;
    };
    for (auto& [path, p] : pick) {
        sound_mods::BankName bn;
        const bool bank = sound_mods::bank_name(path, bn);
        if (bank && bn.event) continue;                   // with the media banks that need it, below
        const char* who = s.mods[p.mod].rel.c_str();
        OptFile f = *p.f;
        if (!read_listed(f)) { slog("  sound_mods: cannot read %s", narrow(f.file).c_str()); continue; }
        if (!bank || !bn.media) {
            if (add(path, std::move(f.data))) slog("  sound_mods: %s (%s): served as it is", path.c_str(), who);
            continue;
        }
        std::vector<uint8_t> game_bank;
        if (!game_file(path, game_bank)) {
            if (add(path, std::move(f.data))) slog("  sound_mods: %s (%s): not a bank of the game, served as it is", path.c_str(), who);
            continue;
        }
        const std::string ev = sound_mods::event_bank_of(path);
        Event& e = event_for(ev);
        if (!e.ok) {
            slog("  sound_mods: %s (%s): not used: its event bank %s is not in the game; the game's own lines play", path.c_str(), who, ev.c_str());
            continue;
        }
        if (e.own) {
            if (add(path, std::move(f.data))) slog("  sound_mods: %s (%s): served as it is, with the mod's own event bank", path.c_str(), who);
            continue;
        }
        const sound_mods::Merged m = sound_mods::merge(game_bank, f.data, e.data);
        if (!m.ok) {
            slog("  sound_mods: %s (%s): not used: %s; the game's own lines play", path.c_str(), who, m.why.c_str());
            continue;
        }
        const size_t bytes = m.bank.size();
        if (!add(path, m.bank)) continue;
        e.patches.insert(e.patches.end(), m.patches.begin(), m.patches.end());
        ++e.banks;
        slog("  sound_mods: %s (%s): %zu of the game's %zu line(s) from the mod: %zu as they are, %zu of another size, %zu ADPCM, "
             "%zu converted to ADPCM (%.1f MB -> %.1f MB); the game's own kept: %zu streamed, %zu of a format not known here; %zu line(s) "
             "the game does not have left out; bank %zu -> %zu bytes, %zu sound(s) to patch",
             path.c_str(), who, m.as_is + m.resized + m.adpcm + m.converted, m.game_media, m.as_is, m.resized, m.adpcm, m.converted,
             m.converted_from / 1048576.0, m.converted_to / 1048576.0, m.kept_streamed, m.kept_unknown, m.unused, f.data.size(), bytes,
             m.patches.size());
        for (auto& line : m.info) slog("    %s", line.c_str());
    }
    for (auto& [path, e] : events) {
        if (e.own) {
            if (e.ok && add(path, e.data)) slog("  sound_mods: %s: the mod's own event bank, served as it is", path.c_str());
            continue;
        }
        if (e.patches.empty()) continue;
        std::vector<uint8_t> copy = e.data;
        title_slots::apply_sound_patches(copy, 0, e.patches);
        if (add(path, std::move(copy)))
            slog("  sound_mods: %s: the game's event bank, %zu sound(s) told their line's new codec and size (%zu media bank(s))", path.c_str(),
                 e.patches.size(), e.banks);
    }
    for (auto& [path, p] : pick) {                        // a mod's event bank no media bank of it named: as it is
        sound_mods::BankName bn;
        if (!sound_mods::bank_name(path, bn) || !bn.event || events.count(path)) continue;
        OptFile f = *p.f;
        if (read_listed(f) && add(path, std::move(f.data)))
            slog("  sound_mods: %s (%s): the mod's own event bank, served as it is", path.c_str(), s.mods[p.mod].rel.c_str());
    }
}

// The voice slots for the redirect, kept only where the stage pak holds the copy (an up-to-date pak was built by this same code from
// the same mods): a slot's media banks and their event banks (the game's patched copy or the mod's own). A slot with no media bank in
// the pak is no choice.
std::vector<sound_mods::VoiceSlot> g_voice;
void make_voice_tables(const SoundScan& s, const std::wstring& pak_path) {
    g_voice.clear();
    if (s.mods.empty()) return;
    std::unordered_map<uint64_t, bool> held;
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(pak_path).c_str(), L"rb") == 0 && f) {
        std::vector<KpkaEntry> idx;
        if (kpka_index(f, idx)) for (auto& k : idx) held[k.hash] = true;
        fclose(f);
    }
    std::string names;
    for (const Option& mod : s.mods) {
        for (auto& [fighter, files] : voice_banks_of(mod)) {
            sound_mods::VoiceSlot v;
            v.key = sound_mods::voice_key(mod.rel, fighter);
            v.fighter = fighter;
            v.name = mod_display_name(mod.shown.empty() ? mod.name : mod.shown);   // no archive extension, no Nexus tail
            v.rel = mod.rel;
            std::set<std::string> paths;                  // the slot's files: its banks and the event banks of its media banks
            bool jpn = false, eng = false;
            for (const OptFile* of : files) {
                sound_mods::BankName bn;
                sound_mods::bank_name(of->path, bn);
                const std::string priv = sound_mods::private_voice_path(v.key, of->path);
                if (!held.count(pak_path_hash(std::string_view(priv)))) continue;
                paths.insert(of->path);
                if (bn.media) {
                    paths.insert(sound_mods::event_bank_of(of->path));
                    if (bn.lang == "jpn") jpn = true;
                    else eng = true;
                }
            }
            if (!jpn && !eng) continue;
            v.lang = jpn ? "jpn" : "eng";
            for (auto& p : paths) {
                const uint64_t h = pak_path_hash(std::string_view(sound_mods::private_voice_path(v.key, p)));
                if (held.count(h)) v.files.push_back({ pak_path_hash(std::string_view(p)), h });
            }
            names += (names.empty() ? "" : ", ") + v.key + " \"" + v.name + "\" (fighter " + std::to_string(fighter) + ", " + v.lang + ", " +
                     std::to_string(v.files.size()) + " file(s))";
            g_voice.push_back(std::move(v));
        }
    }
    slog("voice choices: %zu%s%s", g_voice.size(), names.empty() ? "" : ": ", names.c_str());
}

// ---------------------------------------------------------------------------------------------
// VFX slots (vfx_mods.hpp): a mod's efx of a fighter and the private copy of that fighter's effect chain, in the stage pak
// ---------------------------------------------------------------------------------------------

std::vector<vfx_mods::Slot> g_vfx_built;     // the slots this pass wrote (add_vfx_files)
std::vector<vfx_mods::Slot> g_vfx;           // the slots the pak holds, for the plugin (make_vfx_tables)
bool g_vfx_ready = false;

// The VFX slots of every mod (vfx_mods::slot_fighters): one per fighter whose folder it changes, else one common slot; each slot's
// private chain built from the game's own files (read, never written) and added to the pak. n_files: entries added.
void add_vfx_files(const SoundScan& s, PakWriter& writer, const std::wstring& game_dir, size_t& n_files) {
    n_files = 0;
    g_vfx_built.clear();
    if (s.mods.empty() && s.colour.empty()) return;
    PakReader base;
    std::vector<std::unique_ptr<PakReader>> subs;
    if (!open_game_paks(game_dir, base, subs)) { slog("  vfx_mods: re_chunk_000.pak not readable: no VFX slot can be built"); return; }
    const vfx_mods::ReadFn game = [&](const std::string& path, std::vector<uint8_t>& out) {
        const PakEntry* e = base.find(pak_path_hash(std::string_view(path)));
        if (!e) return false;
        out = base.read(*e);
        return !out.empty();
    };
    const vfx_mods::ReadHashFn game_hash = [&](uint64_t hash, std::vector<uint8_t>& out) {
        const PakEntry* e = base.find(hash);
        if (!e) return false;
        out = base.read(*e);
        return !out.empty();
    };
    vfx_mods::GameCache cache;                                  // the game's files read once for every slot of the pass
    std::vector<vfx_mods::MergePart> fighters_parts, common_parts;   // what the merged slots are made from
    std::vector<size_t> mod_parts;                              // the mods' slots in fighters_parts (the colours come after every mod)
    std::vector<vfx_mods::Slot> combined;                       // a mod's slot with a colour of the same fighter's
    size_t combined_files = 0;
    uint64_t combined_bytes = 0;
    auto combine = [&](size_t colour_part) {
        std::set<std::string> common;                           // what the common slots hold (every mod is read before the colours)
        for (const vfx_mods::MergePart& cp : common_parts) for (auto& [l, pr] : cp.priv) common.insert(l);
        for (const size_t i : mod_parts) {
            if (fighters_parts[i].fighter != fighters_parts[colour_part].fighter) continue;
            std::vector<std::pair<std::string, std::vector<uint8_t>>> made;
            vfx_mods::Slot v;
            vfx_mods::MergePart part;
            if (!vfx_mods::combine_slots(fighters_parts[i], fighters_parts[colour_part], common, made, v, part)) continue;
            size_t effects = 0;
            for (auto& [path, data] : made) {
                const uint64_t h = pak_path_hash(std::string_view(path));
                if (writer.find(h)) { slog("  vfx_mods: %s is in the pak already: left out", path.c_str()); continue; }
                effects += path.find(".efx.") != std::string::npos;
                combined_bytes += data.size();
                writer.add_uncompressed(h, data);
                ++n_files;
                ++combined_files;
            }
            slog("  vfx_mods: slot %s with colour %s: %s, %zu container(s), %zu file(s) (%zu effect(s))", v.with_fighter.c_str(), v.with_common.c_str(),
                 v.key.c_str(), v.containers.size(), made.size(), effects);
            combined.push_back(std::move(v));
            fighters_parts.push_back(std::move(part));           // merged with each common slot like any other
        }
        fighters_parts[colour_part].leaves.clear();
    };
    const auto t_pass = std::chrono::steady_clock::now();
    // The slots of one mod (its rel: the slot keys), from its VFX files (natives path, lower case -> bytes)
    auto add_slots = [&](const std::string& rel, const std::string& shown, const std::map<std::string, std::vector<uint8_t>>& files,
                         int colour = 0) {                        // colour: the fighter of a colour slot, 0 for a mod
        const char* who = rel.c_str();
        const auto t_mod = std::chrono::steady_clock::now();
        vfx_mods::ModIndex index = vfx_mods::index_mod(files, game);
        index.common_stays = colour != 0;
        if (!colour) {
            const std::string pictures = vfx_mods::find_backwards(index, [](const std::vector<uint8_t>& tex, std::vector<uint8_t>& rgba, int& w, int& h) {
                std::string why;
                return decode_game_tex_rgba(tex, rgba, w, h, why);
            });
            if (!index.backwards.empty()) slog("  vfx_mods: %s: pictures drawn backwards for the one who is hit: %s", who, pictures.c_str());
        }
        std::vector<int> fighters = vfx_mods::slot_fighters(index, game);
        if (colour) fighters.assign(1, colour);                  // its table holds other fighters' effects he plays: no slot of theirs
        if (fighters.empty()) { slog("  vfx_mods: %s: no VFX file differs from the game's (%zu file(s)): no slot", who, index.files.size()); return; }
        const double compare_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_mod).count();
        for (const int fighter : fighters) {
            const std::string key = vfx_mods::vfx_key(rel, fighter);
            const auto t_slot = std::chrono::steady_clock::now();
            const size_t reads0 = cache.reads;
            const vfx_mods::Chain c = vfx_mods::build_chain(key, fighter, index, game, game_hash, &cache);
            for (auto& sk : c.skipped) slog("  vfx_mods: %s (fighter %d): %s", who, fighter, sk.c_str());
            if (!c.ok) { slog("  vfx_mods: %s: fighter %d: no VFX slot: %s", who, fighter, c.why.c_str()); continue; }
            size_t added = 0;
            for (auto& [path, data] : c.files) {
                const uint64_t h = pak_path_hash(std::string_view(path));
                if (writer.find(h)) { slog("  vfx_mods: %s is in the pak already: left out", path.c_str()); continue; }
                writer.add_uncompressed(h, data);
                ++added;
            }
            n_files += added;
            vfx_mods::Slot v;
            v.key = key;
            v.fighter = fighter;
            v.name = shown;
            v.rel = rel;
            v.containers = c.containers;
            v.shapes = c.shapes;
            v.words = c.words;
            if (c.words_made) slog("  vfx_mods: %s (fighter %d): %zu word(s) in %zu effect(s), each with a flipped copy for a fighter who faces left", who, fighter, c.words_made, c.words.size());
            g_vfx_built.push_back(std::move(v));
            {
                vfx_mods::MergePart part;
                part.key = key;
                part.fighter = fighter;
                part.priv = c.priv;
                if (fighter) { part.namers = c.namers; part.containers = c.containers; part.shapes = c.shapes; part.served = c.served; }
                const bool with_mod = colour && std::any_of(mod_parts.begin(), mod_parts.end(), [&](size_t i) { return fighters_parts[i].fighter == fighter; });
                if (with_mod)                                    // combined below: its effects' copies, for those that name a file of the mod's
                    for (auto& [l, at] : c.copy_of) {
                        const vfx_mods::Kind k = vfx_mods::kind_of(l);
                        if (k == vfx_mods::kFighterEfx || k == vfx_mods::kOtherEfx || k == vfx_mods::kMaterial || k == vfx_mods::kUvs) part.leaves[l] = c.files[at].second;
                    }
                std::vector<vfx_mods::MergePart>& parts = fighter ? fighters_parts : common_parts;
                parts.push_back(std::move(part));
                if (fighter && !colour) mod_parts.push_back(parts.size() - 1);
                if (with_mod) combine(parts.size() - 1);
            }
            std::string kinds;
            for (int k = 0; k < vfx_mods::kKinds; ++k) {
                const auto& n = c.kinds[k];
                if (!n.changed && !n.added && !n.identical && !n.other_version && !n.game) continue;
                char b[200];
                snprintf(b, sizeof b, "%s%s %zu/%zu served (%zu changed, %zu new, %zu identical, %zu other version; %zu of the game's)",
                         kinds.empty() ? "" : ", ", vfx_mods::kind_name(k), n.served, n.changed + n.added, n.changed, n.added, n.identical,
                         n.other_version, n.game);
                kinds += b;
            }
            slog("  vfx_mods: %s: %s \"%s\", slot %s: %zu container(s) (%zu the mod's) of %zu + %zu common, %zu file(s) reached, %zu copies = %zu "
                 "file(s), %.1f MB, %.0f ms (+ %.0f ms comparing the mod, once), %zu game file(s) read; %zu costume scene(s); %zu private file(s) "
                 "without a private form, %zu reference(s) left at the game's path; %s",
                 who, fighter ? ("fighter " + std::to_string(fighter)).c_str() : "common", g_vfx_built.back().name.c_str(), key.c_str(),
                 c.containers.size(), c.containers_mod, c.roots, c.roots_common, c.reached, c.files.size(), added, double(c.bytes) / 1048576.0,
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_slot).count(), compare_ms,
                 cache.reads - reads0, c.scenes, c.no_private_form, c.left, kinds.c_str());
        }
    };
    for (const Option& mod : s.mods) {
        std::map<std::string, std::vector<uint8_t>> files;
        std::set<std::string> named;                             // the references of the files read (lower case)
        auto take = [&](const OptFile& pf) {
            OptFile f = pf;
            if (!read_listed(f)) { slog("  vfx_mods: cannot read %s", narrow(f.file).c_str()); return; }
            for (const vfx_mods::Ref& r : vfx_mods::refs_in(f.data)) named.insert(lower_a(r.text));
            files[f.path] = std::move(f.data);
        };
        std::vector<const OptFile*> res;                         // its resources outside the VFX folder
        for (const OptFile& pf : mod.files) {
            if (vfx_mods::is_vfx_path(pf.path)) take(pf);
            else if (vfx_mods::is_resource_path(pf.path)) res.push_back(&pf);
        }
        // ... read when a file read names them (a pack's costume textures are none of these), or, outside the fighters' models, in
        // any case: an effect of the game may name the file the mod changes
        for (bool more = true; more;) {
            more = false;
            for (const OptFile*& r : res) {
                if (!r || (!named.count(vfx_mods::ref_of(r->path)) && r->path.rfind("natives/stm/product/model/", 0) == 0)) continue;
                take(*r);
                r = nullptr;
                more = true;
            }
        }
        add_slots(mod.rel, mod_display_name(mod.shown.empty() ? mod.name : mod.shown), files);
    }
    // The colour slots (vfx_colour_table.hpp): per fighter, P1's and P2's copies of its effects, each colour nudged by the page, made
    // from the game's files where they are still the ones the table was made from
    for (const vfx_colour::Table& t : s.colour) {
        std::map<std::string, std::vector<uint8_t>> page[2];
        size_t efx = 0, prov = 0, absent = 0, other = 0, pictures = 0;
        auto take = [&](const std::string& path, auto& f, size_t& n) {
            std::vector<uint8_t> d;
            if (!game(path, d)) { ++absent; return; }
            std::vector<uint8_t> d2 = d;
            if (!vfx_colour::nudge(f, d, 1) || !vfx_colour::nudge(f, d2, 2)) { ++other; return; }
            page[0][path] = std::move(d);
            page[1][path] = std::move(d2);
            ++n;
        };
        for (const auto& f : t.efx) take(f.path, f, efx);
        for (const auto& f : t.prov) take(f.path, f, prov);
        // The reflection maps its effects name (product/light/localcubemap/): in grey, the colour comes from the effect. A pink room in
        // JP's crystals stayed pink under every colour (20/12).
        std::set<std::string> maps;
        for (const auto& [path, data] : page[0])
            for (const vfx_mods::Ref& r : vfx_mods::refs_in(data)) {
                const std::string l = lower_a(r.text);
                if (l.rfind("product/light/localcubemap/", 0) == 0 && l.size() > 4 && l.compare(l.size() - 4, 4, ".tex") == 0) maps.insert(l);
            }
        for (const std::string& l : maps) {
            const std::string path = vfx_mods::natives_of(l, vfx_mods::game_version(l));
            std::vector<uint8_t> d, grey;
            std::string why = "not in the game";
            if (!game(path, d) || !make_grey_map_tex(d, grey, why)) { slog("  vfx colour: fighter %d: reflection map %s stays the game's: %s", t.fighter, l.c_str(), why.c_str()); continue; }
            slog("  vfx colour: fighter %d: reflection map %s in grey (%.1f MB)", t.fighter, l.c_str(), grey.size() / 1048576.0);
            page[0][path] = grey;
            page[1][path] = std::move(grey);
        }
        // The pictures of light and fire that hold one hue themselves (the table's "tex": its colours carry that hue), in grey too
        for (const vfx_colour::TexFile& x : t.tex) {
            std::vector<uint8_t> d, grey;
            std::string why = "not in the game";
            const bool got = game(x.path, d);
            if (got && (d.size() != x.size || vfx_colour::crc32(d.data(), d.size()) != x.crc)) why = "changed by a game update since the table";
            else if (got && make_grey_light_tex(d, grey, why)) {
                page[0][x.path] = grey;
                page[1][x.path] = std::move(grey);
                ++pictures;
                continue;
            }
            slog("  vfx colour: fighter %d: picture %s stays the game's: %s", t.fighter, x.path.c_str(), why.c_str());
        }
        slog("  vfx colour: fighter %d: %zu of %zu effect file(s), %zu of %zu provider(s), %zu picture(s) in grey%s%s", t.fighter, efx, t.efx.size(), prov,
             t.prov.size(), pictures, other ? (", " + std::to_string(other) + " changed by a game update since the table (left out)").c_str() : "",
             absent ? (", " + std::to_string(absent) + " not in the game (left out)").c_str() : "");
        for (int p = 1; p <= 2; ++p) {
            if (page[p - 1].empty()) continue;
            char shown[64];
            snprintf(shown, sizeof shown, "esf%03d colour P%d", t.fighter, p);
            add_slots(vfx_colour::slot_rel(t.fighter, p), shown, page[p - 1], t.fighter);
        }
    }
    // The combined slots before the merged ones, which name them
    const size_t alone = g_vfx_built.size();
    const size_t n_combined = combined.size();
    for (vfx_mods::Slot& v : combined) g_vfx_built.push_back(std::move(v));
    if (n_combined)
        slog("  vfx_mods: %zu combined slot(s) (a mod with a VFX colour), %zu file(s), %.1f MB", n_combined, combined_files, double(combined_bytes) / 1048576.0);
    // The merged slots: every fighter's slot with every common one, the few files that name both
    size_t merged_files = 0;
    uint64_t merged_bytes = 0;
    for (const auto& cp : common_parts)
        for (const auto& fp : fighters_parts) {
            std::vector<std::pair<std::string, std::vector<uint8_t>>> made;
            vfx_mods::Slot v;
            if (!vfx_mods::merge_slots(fp, cp, made, v)) continue;
            for (auto& [path, data] : made) {
                const uint64_t h = pak_path_hash(std::string_view(path));
                if (writer.find(h)) { slog("  vfx_mods: %s is in the pak already: left out", path.c_str()); continue; }
                merged_bytes += data.size();
                writer.add_uncompressed(h, data);
                ++n_files;
                ++merged_files;
            }
            g_vfx_built.push_back(std::move(v));
        }
    if (!common_parts.empty())
        slog("  vfx_mods: %zu merged slot(s) (%zu fighters' x %zu common), %zu file(s), %.1f MB", g_vfx_built.size() - alone - n_combined, fighters_parts.size(),
             common_parts.size(), merged_files, double(merged_bytes) / 1048576.0);
    slog("  vfx_mods: %zu slot(s), %zu game file(s) read, %.0f ms", alone, cache.reads,
         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_pass).count());
}

// The slots of this pass, kept for the next launches that find the pak up to date (the chain is not built again):
// "key\tfighter\tname\trel\tcontainers\tshapes\twords\t<fighter slot>+<common slot>" (the last two may be empty)
bool save_vfx_slots(const std::wstring& path) {
    std::string t;
    auto clean = [](std::string x) { for (auto& ch : x) if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' '; return x; };
    auto join = [](const std::vector<std::string>& v) { std::string s; for (auto& x : v) s += (s.empty() ? "" : ";") + x; return s; };
    for (auto& v : g_vfx_built)
        t += v.key + "\t" + std::to_string(v.fighter) + "\t" + clean(v.name) + "\t" + clean(v.rel) + "\t" + join(v.containers) + "\t" +
             join(v.shapes) + "\t" + join(v.words) + "\t" + (v.with_common.empty() ? std::string() : v.with_fighter + "+" + v.with_common) + "\n";
    return write_text(path, t);
}

// The slots for the plugin, kept only where the stage pak holds every private container (an up-to-date pak was built by this same code)
void make_vfx_tables(const std::wstring& pak_path, const std::wstring& slots_path) {
    g_vfx.clear();
    g_vfx_ready = true;
    std::vector<uint8_t> raw;
    if (!read_file(slots_path, raw) || raw.empty()) return;
    std::unordered_map<uint64_t, bool> held;
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(pak_path).c_str(), L"rb") == 0 && f) {
        std::vector<KpkaEntry> idx;
        if (kpka_index(f, idx)) for (auto& k : idx) held[k.hash] = true;
        fclose(f);
    }
    std::string text(raw.begin(), raw.end()), names;
    size_t merged = 0;
    for (size_t pos = 0; pos < text.size();) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::vector<std::string> col;
        for (size_t a = pos, b; a <= e; a = b + 1) {
            b = text.find('\t', a);
            if (b == std::string::npos || b > e) b = e;
            col.push_back(text.substr(a, b - a));
            if (b == e) break;
        }
        pos = e + 1;
        if (col.size() < 6) continue;                          // before vfxmods-3: 5 columns (VFX_FORMAT_VERSION rebuilds the pak)
        vfx_mods::Slot v;
        v.key = col[0];
        v.fighter = atoi(col[1].c_str());
        v.name = col[2];
        v.rel = col[3];
        bool all = !col[4].empty();
        for (size_t a = 0; a < col[4].size();) {
            size_t b = col[4].find(';', a);
            if (b == std::string::npos) b = col[4].size();
            const std::string c = col[4].substr(a, b - a);
            if (!c.empty()) {
                if (!held.count(pak_path_hash(std::string_view(vfx_mods::container_pak_path(c))))) all = false;
                v.containers.push_back(c);
            }
            a = b + 1;
        }
        for (size_t a = 0; a <= col[5].size();) {
            size_t b = col[5].find(';', a);
            if (b == std::string::npos) b = col[5].size();
            v.shapes.push_back(col[5].substr(a, b - a));
            a = b + 1;
        }
        if (v.shapes.size() != v.containers.size()) all = false;
        if (!all) continue;
        for (size_t a = 0; col.size() > 6 && a < col[6].size();) {
            size_t b = col[6].find(';', a);
            if (b == std::string::npos) b = col[6].size();
            v.words.push_back(col[6].substr(a, b - a));
            a = b + 1;
        }
        if (const size_t plus = col.size() > 7 ? col[7].find('+') : std::string::npos; plus != std::string::npos) {
            v.with_fighter = col[7].substr(0, plus);
            v.with_common = col[7].substr(plus + 1);
            ++merged;
            g_vfx.push_back(std::move(v));
            continue;                                           // not a choice of its own: counted, not named
        }
        names += (names.empty() ? "" : ", ") + v.key + " \"" + v.name + "\" (" + (v.fighter ? "fighter " + std::to_string(v.fighter) : std::string("common")) + ", " + std::to_string(v.containers.size()) + " container(s))";
        g_vfx.push_back(std::move(v));
    }
    slog("vfx slots: %zu%s%s", g_vfx.size() - merged, names.empty() ? "" : ": ", names.c_str());
    if (merged) slog("vfx slots: %zu merged (a fighter's with a common one or with his VFX colour)", merged);
}

// ---------------------------------------------------------------------------------------------
// The pass
// ---------------------------------------------------------------------------------------------

void run(const std::wstring& game_dir, std::vector<StageVariant>& out) {
    auto t0 = std::chrono::steady_clock::now();
    auto ms = [&]() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };

    const std::wstring mods_dir = game_dir + L"\\reframework\\stage_mods";
    const std::wstring data_dir = game_dir + L"\\reframework\\data\\SF6_StageSlots_Data";
    const std::wstring index_path = data_dir + L"\\loader\\stage_paths.txt";
    const std::wstring table_path = data_dir + L"\\loader\\variants.tsv";
    CreateDirectoryW((game_dir + L"\\reframework").c_str(), nullptr);
    CreateDirectoryW(mods_dir.c_str(), nullptr);
    CreateDirectoryW((game_dir + L"\\reframework\\data").c_str(), nullptr);
    CreateDirectoryW(data_dir.c_str(), nullptr);
    CreateDirectoryW((data_dir + L"\\loader").c_str(), nullptr);
    g_unpacked.clear();
    g_roots.clear();
    g_moved.clear();

    auto sources = list_sources(mods_dir);
    TitleScan title = scan_titles(game_dir);
    UIScan ui = scan_ui(game_dir);
    music_slots::Scan music = music_slots::scan(game_dir);   // reframework\music_mods: added music ("" without any); stage mods' music below
    const SuiteScan suite = scan_suite(game_dir);                   // reframework\data\SF6_SuitePictures ("" without any)
    const SoundScan sounds = scan_sounds(game_dir);                 // reframework\sound_mods ("" without any)
    const SoundScan vfx = scan_vfx(game_dir);                       // reframework\vfx_mods ("" without any)
    const std::wstring vfx_slots_path = data_dir + L"\\loader\\vfx_slots.tsv";
    const std::string fp = compute_fingerprint(sources, index_path, title.fingerprint + ui.fingerprint + music.fingerprint + suite.fingerprint +
                                                                    sounds.fingerprint + vfx.fingerprint);

    auto paks = classify_patch_paks(game_dir);
    int max_mod = 0;
    std::vector<PatchPak> stage_paks, stubs;   // stubs: marker-only placeholders, ours and the costume loader's
    for (auto& p : paks) {
        if (p.kind == PakKind::Mod) max_mod = std::max(max_mod, p.num);
        if (p.kind != PakKind::Mod && p.entries == 1) stubs.push_back(p);
        else if (p.kind == PakKind::Stage) stage_paks.push_back(p);
    }
    // A placeholder with no mod's pak above it any more is not needed (it would sit where a real pak goes)
    for (auto& p : stubs) {
        if (p.num > max_mod && delete_with_retry(p.path)) slog("  removed placeholder %s", narrow(leaf(p.path)).c_str());
    }
    const int target = max_mod + 1;
    const std::wstring target_path = patch_path(game_dir, target);
    slog("%zu source(s) in stage_mods, mod paks up to patch_%03d, stage pak goes to patch_%03d", sources.size(), max_mod, target);

    // Nothing changed: the saved table is the answer. The pak must be the one the table was saved
    // with (its entry count): a pak rewritten since for other mods, under a table put back, held
    // none of the variants' files and the stage never finished loading (03/10). A pak was written when
    // the table counts its entries: variants, or title or UI pack files alone.
    {
        std::string saved_fp;
        size_t saved_entries = 0;
        std::vector<StageVariant> saved;
        std::vector<std::pair<uint64_t, uint32_t>> roots;
        std::vector<std::pair<std::string, std::string>> moved;
        if (load_table(table_path, saved_fp, saved_entries, saved, roots, moved) && saved_fp == fp) {
            const bool had_pak = !saved.empty() || saved_entries > 0;
            bool pak_ok = !had_pak ? stage_paks.empty()
                                   : (stage_paks.size() == 1 && stage_paks[0].num == target
                                      && stage_paks[0].entries == saved_entries);
            if (pak_ok) {
                out = std::move(saved);
                g_roots = std::move(roots);
                g_moved = std::move(moved);
                apply_overrides(mods_dir, out);
                if (!save_registry(data_dir, fp, out, g_moved)) slog("ERROR: cannot write the registry");
                if (!save_title_registry(game_dir, title)) slog("ERROR: cannot write the title packs' registry");
                make_title_tables(title, target_path);
                make_ui_tables(ui, target_path);
                if (!save_ui_registry(game_dir, ui)) slog("ERROR: cannot write the UI packs' registry");
                make_voice_tables(sounds, target_path);
                make_vfx_tables(target_path, vfx_slots_path);
                slog("up to date: %zu variant(s), %.1f ms", out.size(), ms());
                return;
            }
        }
    }

    // A rebuild: the suite pictures' list goes until this pak is written (it would name what the old pak had)
    const std::wstring suite_list = suite.dir + L"\\packed.txt";
    if (file_exists(suite_list) && !DeleteFileW(lp(suite_list).c_str())) slog("  WARN: %s not removed", narrow(suite_list).c_str());

    // The stage index is needed for stage mods only (title or UI packs alone build without it)
    std::unordered_map<uint64_t, std::string> index, gui_index, index_paths;
    if (!load_stage_index(index_path, index, gui_index, index_paths) && !sources.empty()) {
        slog("ERROR: %s missing or empty: stage mods cannot be recognised", narrow(index_path).c_str());
        return;
    }
    // Every stage's root level scenes: level/scene/ess/<ess>v.scn.* and <ess>v_high.scn.*
    {
        const std::string level = "natives/stm/product/level/scene/ess/";
        for (auto& [h, p] : index_paths) {
            if (p.compare(0, level.size(), level) != 0) continue;
            auto code = index.find(h);
            if (code == index.end()) continue;
            const std::string rest = p.substr(level.size()), ess = lower_a(code->second);
            if (rest.compare(0, ess.size() + 6, ess + "v.scn.") == 0 || rest.compare(0, ess.size() + 11, ess + "v_high.scn.") == 0)
                g_roots.push_back({ h, stage_id_of(code->second) });
        }
        std::sort(g_roots.begin(), g_roots.end());
    }

    // Options of every source (and the DummyMod titles an add-on's AddonFor may name)
    std::vector<Option> options, titles;
    uint64_t scanned = 0;   // build_progress.hpp: a source each
    for (auto& s : sources) {
        build_progress::report("stages.scan", scanned++, sources.size());
        std::string n = narrow(s.name);
        if (s.dir) {
            collect_options(s.path, n, n, true, 0, options, true, false, false, &titles);
        } else if (s.archive != ArchiveKind::None) {
            std::wstring dir;
            if (unpack_archive(s, mods_dir + L"\\.cache", dir)) collect_options(dir, n, narrow(stem(s.name)), true, 0, options, true, false, false, &titles);
        } else {
            Option opt;
            opt.rel = n;
            opt.name = narrow(stem(s.name));
            add_pak(s.path, opt);
            options.push_back(std::move(opt));
        }
    }

    // One variant per option and per stage it changes.
    // GUI files (natives/stm/product/gui/**) are never redirected: the menus load them once and the
    // resource cache keeps them for the session, so a picture served while a variant was selected
    // (the Fighting Ground menu loads Training Room's at boot) stayed on the vanilla stage whatever was
    // selected later (Dotonbori At Night, 16/10). A battle loads none of them; the variant's name and
    // preview on the menus are the plugin's. Known by their path (natives trees) or, for a pak's
    // entries, by the stage index.
    PakWriter writer;
    // the title packs' movies are hundreds of MB: big data waits in a scratch file instead of memory (deleted with the writer)
    writer.spill_to(ascii_path(data_dir + L"\\loader", L"stage_spill.tmp").c_str(), 1 << 20, 64ull << 20);
    // A stage mod made before a game update: its scenes, prefabs and user files brought to the current type signatures, the
    // rows this game confirms only (crc_migrations.hpp, as the costume loader does); the game refuses them as they are
    // (a stage that never finishes loading). Every other file is copied as it is.
    std::vector<CrcMigration> crc_ok, crc_no;
    {
        PakReader gbase;
        std::vector<std::unique_ptr<PakReader>> gsubs;
        if (open_game_paks(game_dir, gbase, gsubs)) confirm_crc_migrations(gbase, crc_ok, crc_no);
        else for (auto& row : CRC_MIGRATIONS) crc_no.push_back(row.m);
    }
    std::set<std::string> crc_fixed;                       // "<mod>: <path>"
    std::map<uint32_t, std::set<std::string>> crc_stale;   // a row the game does not confirm -> files left with its old signature
    auto add_stage_file = [&](uint64_t moved, const OptFile& f, const Option& o, const std::string& path) {
        auto has = [&](const char* suf) { const size_t n = strlen(suf); return path.size() >= n && path.compare(path.size() - n, n, suf) == 0; };
        const bool rsz = path.empty() ? f.dsize > 0 && f.dsize <= (16 << 20) : has(".scn.20") || has(".pfb.17") || has(".user.2");
        if (rsz) {
            try {
                const int comp = int(f.attrib & 0xFF);
                std::vector<uint8_t> plain = comp ? pak_decompress(f.data, comp, f.dsize) : f.data;
                std::unordered_set<uint32_t> stale;
                const size_t n = migrate_rsz_crcs(plain, crc_ok, crc_no, &stale);
                const std::string name = o.rel + ": " + (path.empty() ? hex16(f.hash) : path);
                for (uint32_t t : stale) crc_stale[t].insert(name);
                if (n) { crc_fixed.insert(name); writer.add_uncompressed(moved, std::move(plain)); return; }
            } catch (const std::exception&) {}   // not one: copied as it is
        }
        writer.add_raw(moved, f.data, f.attrib, f.dsize);
    };

    // A stage mod's add-ons (its music options, stage_classify.hpp stage_addon_parents): per option, the option it is an add-on
    // of (its variants become looks of that option's, below), -1 none, -2 not offered (its mod is not installed)
    std::vector<int> addon_of;
    {
        std::vector<AddonNode> nodes;
        auto node = [](const Option& o, bool dummy) {
            AddonNode a;
            a.source = o.rel.substr(0, o.rel.find('/'));
            a.name = o.name; a.bundle = o.bundle; a.addon_for = o.addon_for; a.requires_ = o.requires_;
            a.dummy = dummy;
            return a;
        };
        for (auto& opt : options) {
            AddonNode a = node(opt, opt.dummy && opt.files.empty());
            std::set<std::string> stages;
            bool sound = false, other = false;
            for (auto& f : opt.files) {
                auto it = index.find(f.hash);
                if (it == index.end()) continue;
                stages.insert(lower_a(it->second));
                auto ip = index_paths.find(f.hash);
                const std::string p = !f.path.empty() ? lower_a(f.path) : ip != index_paths.end() ? ip->second : std::string();
                (p.find("/product/sound/") != std::string::npos ? sound : other) = true;
            }
            a.sound_only = sound && !other;
            a.stages.assign(stages.begin(), stages.end());
            nodes.push_back(std::move(a));
        }
        for (auto& t : titles) nodes.push_back(node(t, true));
        std::vector<std::string> why;
        const std::vector<int> parent = stage_addon_parents(nodes, &why);
        for (auto& w : why) slog("  add-on: %s", w.c_str());
        addon_of.assign(parent.begin(), parent.begin() + static_cast<std::ptrdiff_t>(options.size()));
    }
    // A stage mod's music options (Wael 11/12: "variations must be visual only; the musics go into the whole music list, the stage
    // stays alone, normal"): an option whose stage files are all music files (stage_classify.hpp stage_music_only) is no look and no
    // variation. It is handed to the added music (music_slots.hpp StageSong): a track of the game's music list, in a series named
    // after its stage mod, or nothing when it carries no song of its own (said in the log). Its former look's key moves to its mod's
    // variant of that stage (g_moved). A main option shipping music keeps it: it is a tile or a variation by its other files.
    auto path_of_file = [&](const OptFile& f) -> std::string {
        if (!f.path.empty()) return lower_a(f.path);
        auto ip = index_paths.find(f.hash);
        return ip != index_paths.end() ? ip->second : std::string();
    };
    std::vector<bool> music_opt(options.size(), false);
    for (size_t oi = 0; oi < options.size(); ++oi) {
        std::vector<std::string> paths;
        for (auto& f : options[oi].files) if (index.count(f.hash)) paths.push_back(path_of_file(f));
        music_opt[oi] = addon_of[oi] != -2 && stage_music_only(paths);
    }
    auto variant_key = [](const std::string& rel, const std::string& ess) { return "s" + hex16(fnv64(rel + "|" + ess)).substr(0, 12); };
    std::vector<std::pair<std::string, std::string>> moving;   // a music option's former look key -> its mod's variant key
    std::vector<StageVariant> vars;
    std::vector<size_t> var_opt;   // each variant's option
    uint64_t made = 0;   // build_progress.hpp: an option each
    for (size_t oi = 0; oi < options.size(); ++oi) {
        Option& opt = options[oi];
        build_progress::report("stages.variants", made++, options.size());
        if (addon_of[oi] == -2) {
            slog("  %s: an add-on of a mod that is not installed: not offered", opt.rel.c_str());
            continue;
        }
        if (music_opt[oi]) {
            const int p = addon_of[oi];
            music_slots::StageSong ss;
            if (p >= 0) {                                // its mod's name as its tile shows it
                const Option& mod = options[static_cast<size_t>(p)];
                ss.series = tidy_tile_name(mod.name, mod.bundle);
                ss.picture = mod.screenshot;
            } else if (!opt.bundle.empty()) {
                ss.series = opt.bundle;
            } else {                                     // the archive or folder it comes from (an archive without its extension)
                ss.series = opt.rel.substr(0, opt.rel.find('/'));
                for (auto& s : sources) if (!s.dir && narrow(s.name) == ss.series) ss.series = narrow(stem(s.name));
            }
            if (ss.picture.empty()) ss.picture = opt.screenshot;
            ss.title = opt.name;
            const size_t slash = opt.rel.find('/');
            ss.option = slash == std::string::npos ? opt.name : opt.rel.substr(slash + 1);
            ss.source = opt.rel;
            std::set<std::string> stages;
            for (auto& f : opt.files) {
                const std::string path = path_of_file(f);
                auto it = index.find(f.hash);
                if (it != index.end()) stages.insert(it->second);
                if (path.empty()) continue;
                const int comp = int(f.attrib & 0xFF);
                ss.files.push_back({ path, comp ? pak_decompress(f.data, comp, f.dsize) : std::move(f.data) });
            }
            if (p >= 0)
                for (auto& ess : stages) moving.push_back({ variant_key(opt.rel, ess), variant_key(options[static_cast<size_t>(p)].rel, ess) });
            slog("  %s: music only: handed to the added music (a track of the series \"%s\"), no look nor variation", opt.rel.c_str(), ss.series.c_str());
            music.stage.push_back(std::move(ss));
            continue;
        }
        const bool addon = addon_of[oi] >= 0;   // a look: its mod variant's pictures, none of its own
        check_textures(opt, [&](const OptFile& f) { return index.count(f.hash) || gui_index.count(f.hash); });
        std::map<std::string, std::vector<size_t>> by_ess, gui_by_ess;
        std::vector<size_t> shared, gui_shared;
        for (size_t i = 0; i < opt.files.size(); ++i) {
            const OptFile& f = opt.files[i];
            auto it = index.find(f.hash);
            const bool gui = lower_a(f.path).compare(0, strlen(GUI_PREFIX), GUI_PREFIX) == 0 || gui_index.count(f.hash);
            if (it != index.end()) (gui ? gui_by_ess : by_ess)[it->second].push_back(i);
            else (gui ? gui_shared : shared).push_back(i);
        }
        if (by_ess.empty()) {
            slog("  %s: no stage file among %zu%s, skipped", opt.rel.c_str(), opt.files.size(),
                 gui_by_ess.empty() && gui_shared.empty() ? "" : " (GUI files are not redirected)");
            continue;
        }
        auto gui_name = [&](size_t i) {
            const OptFile& f = opt.files[i];
            auto g = gui_index.find(f.hash);
            const std::string& p = !f.path.empty() ? f.path : g != gui_index.end() ? g->second : std::string();
            return p.empty() ? hex16(f.hash) : p.substr(p.find_last_of('/') + 1);
        };
        // The game path of a file (lower case): its own, else the stage index's (a pak entry)
        auto path_of = [&](size_t i) -> std::string {
            const OptFile& f = opt.files[i];
            if (!f.path.empty()) return lower_a(f.path);
            auto ip = index_paths.find(f.hash);
            return ip != index_paths.end() ? ip->second : std::string();
        };
        // Stages the mod only lends files to the scenes it builds (stage_classify.hpp, stage_group_builds): every file of the
        // group sits in a folder that a file of the mod outside the group names. lent[ess] = the stages whose variants take them.
        std::map<std::string, std::set<std::string>> lent;
        if (by_ess.size() > 1) {
            std::set<std::string> builders;
            for (auto& [ess, idx] : by_ess) {
                std::vector<std::string> paths;
                for (size_t i : idx) paths.push_back(path_of(i));
                if (stage_group_builds(ess, paths)) builders.insert(ess);
            }
            // The texts that may name the lent files, lowered: the builders' and the new files' (a new file is in every variant)
            std::vector<std::pair<std::string, std::vector<uint8_t>>> texts;   // group ("" a new file), bytes
            auto add_text = [&](const std::string& group, size_t i) {
                const OptFile& f = opt.files[i];
                const std::string p = path_of(i);
                if (p.empty() ? f.dsize > (16 << 20) : !may_name_files(p)) return;
                const int comp = int(f.attrib & 0xFF);
                std::vector<uint8_t> t = comp ? pak_decompress(f.data, comp, f.dsize) : f.data;
                for (auto& c : t) if (c >= 'A' && c <= 'Z') c = uint8_t(c + 32);
                texts.push_back({ group, std::move(t) });
            };
            if (!builders.empty() && builders.size() < by_ess.size()) {
                for (auto& b : builders) for (size_t i : by_ess[b]) add_text(b, i);
                for (size_t i : shared) add_text(std::string(), i);
            }
            for (auto& [ess, idx] : by_ess) {
                if (builders.count(ess) || texts.empty()) continue;
                std::set<std::string> users;
                bool all = true;
                for (size_t i : idx) {
                    const std::string folder = resource_folder(path_of(i));
                    bool named = false;
                    for (auto& [group, t] : texts) {
                        if (folder.empty() || !data_names(t, folder)) continue;
                        named = true;
                        if (group.empty()) users.insert(builders.begin(), builders.end());
                        else users.insert(group);
                    }
                    if (!named) { all = false; break; }
                }
                if (!all) continue;
                lent[ess] = users;
                std::string to;
                for (auto& u : users) to += (to.empty() ? "" : ", ") + u;
                slog("  %s: its %zu file(s) of %s are used by its %s scenes: no variant of their own, served with %s only while %s",
                     opt.rel.c_str(), idx.size(), ess.c_str(), to.c_str(), users.size() > 1 ? "those variants" : "that variant",
                     users.size() > 1 ? "their stages load" : "its stage loads");
            }
        }
        const size_t variants_of_opt = by_ess.size() - lent.size();
        for (auto& [ess, idx] : by_ess) {
            if (lent.count(ess)) continue;
            StageVariant v;
            v.ess = ess;
            v.stage_id = stage_id_of(ess);
            v.name = variants_of_opt > 1 ? opt.name + " (" + ess + ")" : opt.name;
            v.author = opt.author;
            v.bundle = opt.bundle;
            v.source = opt.rel;
            v.key = "s" + hex16(fnv64(opt.rel + "|" + ess)).substr(0, 12);
            std::vector<size_t> all = idx;
            all.insert(all.end(), shared.begin(), shared.end());
            std::vector<std::string> kind_paths;
            for (size_t i : all) {
                const OptFile& f = opt.files[i];
                uint64_t moved = pak_path_hash(std::string_view("natives/stm/_stageslots/" + v.key + "/" + hex16(f.hash)));
                add_stage_file(moved, f, opt, path_of_file(f));
                v.redirects.push_back({ f.hash, moved });
                auto ip = index_paths.find(f.hash);
                if (!f.path.empty()) kind_paths.push_back(lower_a(f.path));
                else if (ip != index_paths.end()) kind_paths.push_back(ip->second);
            }
            // The files other stages of the mod lend this one: served only while this stage loads (stage_redirect.cpp)
            for (auto& [from, users] : lent) {
                if (!users.count(ess)) continue;
                for (size_t i : by_ess[from]) {
                    const OptFile& f = opt.files[i];
                    uint64_t moved = pak_path_hash(std::string_view("natives/stm/_stageslots/" + v.key + "/" + hex16(f.hash)));
                    add_stage_file(moved, f, opt, path_of_file(f));
                    v.borrowed.push_back({ f.hash, moved });
                }
            }
            const StageKind kind = classify_stage_variant(ess, kind_paths, shared.size());
            v.tile_auto = kind.tile;
            v.reason_auto = kind.reason;
            // Its menu pictures: the mod's own (tex_StageImage / tex_StageThumb of the stage, the streaming copy first: the
            // base file of a streaming texture lacks its largest levels), else cut from its screenshot (below), else none
            // (the plugin shows the vanilla stage's picture and the variant's name).
            auto own_picture = [&](const char* what, bool thumb, std::vector<uint8_t>& out_tex) {
                for (const char* root : { "natives/stm/streaming/product/", "natives/stm/product/" }) {
                    const std::string p = std::string(root) + "gui/data/area_image/ess/" + ess + "/" + what + ess + "_im" + TEX_SUFFIX;
                    const uint64_t h = pak_path_hash(std::string_view(p));
                    for (auto& f : opt.files) {
                        if (f.hash != h) continue;
                        const int comp = int(f.attrib & 0xFF);
                        std::vector<uint8_t> plain = comp ? pak_decompress(f.data, comp, f.dsize) : f.data;
                        std::string err;
                        if (make_stage_tex_from_game_tex(plain, thumb, out_tex, err)) return true;
                        slog("  %s: its %s%s cannot be used (%s)", opt.rel.c_str(), root + 11, what, err.c_str());
                    }
                }
                return false;
            };
            if (!addon) {
                std::vector<uint8_t> tex, thumb;
                const bool own_img = own_picture("tex_stageimage_", false, tex);
                bool own_thumb = own_picture("tex_stagethumb_", true, thumb);
                if (!own_thumb && own_img) {   // the thumbnail cut from the mod's own picture
                    own_thumb = own_picture("tex_stageimage_", true, thumb);
                }
                if (own_img) {
                    writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/_stageslots/" + v.key + "/preview" + TEX_SUFFIX)), std::move(tex));
                    v.has_preview = true;
                }
                if (own_thumb) {
                    writer.add_uncompressed(pak_path_hash(std::string_view("natives/stm/_stageslots/" + v.key + "/thumb" + TEX_SUFFIX)), std::move(thumb));
                    v.has_thumb = true;
                }
                if (own_img || own_thumb) v.banner = "mod";
            }
            if (!addon && !opt.screenshot.empty() && !(v.has_preview && v.has_thumb)) {
                std::string err;
                bool made = false;
                if (!v.has_preview) {
                    std::vector<uint8_t> tex;
                    if (make_stage_preview_tex(lp(opt.screenshot), tex, err)) {
                        std::string p = "natives/stm/_stageslots/" + v.key + "/preview" + TEX_SUFFIX;
                        writer.add_uncompressed(pak_path_hash(std::string_view(p)), std::move(tex));
                        v.has_preview = made = true;
                    } else {
                        slog("  %s: no preview (%s)", opt.rel.c_str(), err.c_str());
                    }
                }
                if (!v.has_thumb) {
                    std::vector<uint8_t> thumb;
                    if (make_stage_thumb_tex(lp(opt.screenshot), thumb, err)) {
                        std::string p = "natives/stm/_stageslots/" + v.key + "/thumb" + TEX_SUFFIX;
                        writer.add_uncompressed(pak_path_hash(std::string_view(p)), std::move(thumb));
                        v.has_thumb = made = true;
                    } else {
                        slog("  %s: no thumb (%s)", opt.rel.c_str(), err.c_str());
                    }
                }
                if (made && v.banner.empty()) v.banner = "screenshot";
            }
            slog("  variant %s: \"%s\" -> %s (stage %u), %zu files (%zu of the stage%s)%s%s, %s (%s)", v.key.c_str(), v.name.c_str(),
                 ess.c_str(), v.stage_id, all.size() + v.borrowed.size(), idx.size(),
                 v.borrowed.empty() ? "" : (", " + std::to_string(v.borrowed.size()) + " of other stages while it loads").c_str(),
                 v.has_preview ? (v.has_thumb ? ", preview+thumb" : ", preview") : "",
                 v.banner.empty() ? "" : (" from " + v.banner).c_str(), v.tile_auto ? "TILE" : "variation", v.reason_auto.c_str());
            std::vector<size_t> kept = gui_shared;
            if (auto g = gui_by_ess.find(ess); g != gui_by_ess.end()) kept.insert(kept.begin(), g->second.begin(), g->second.end());
            if (!kept.empty()) {
                std::string names;
                for (size_t i : kept) names += (names.empty() ? "" : ", ") + gui_name(i);
                slog("  variant %s: %zu GUI file(s) not redirected (menus keep them for the session): %s",
                     v.key.c_str(), kept.size(), names.c_str());
            }
            vars.push_back(std::move(v));
            var_opt.push_back(oi);
        }
    }
    // An add-on's variant becomes a look of its mod's variant of the same stage: that variant's redirects under its own (the
    // same copies in the pak, nothing copied twice), its lent files, its pictures. A mod that changes nothing of that stage: the
    // add-on stays a variant of its own.
    {
        std::map<std::pair<size_t, std::string>, size_t> var_at;   // (option, stage) -> variant
        for (size_t i = 0; i < vars.size(); ++i) var_at[{ var_opt[i], vars[i].ess }] = i;
        for (size_t i = 0; i < vars.size(); ++i) {
            const int p = addon_of[var_opt[i]];
            if (p < 0) continue;
            StageVariant& v = vars[i];
            auto m = var_at.find({ static_cast<size_t>(p), v.ess });
            if (m == var_at.end()) {
                slog("  variant %s: \"%s\" is an add-on of %s, which changes nothing of %s: a variant of its own", v.key.c_str(),
                     v.name.c_str(), options[static_cast<size_t>(p)].rel.c_str(), v.ess.c_str());
                continue;
            }
            const StageVariant& mv = vars[m->second];
            std::set<uint64_t> own;
            for (auto& r : v.redirects) own.insert(r.first);
            const size_t own_files = v.redirects.size();
            for (auto& r : mv.redirects) if (!own.count(r.first)) v.redirects.push_back(r);
            for (auto& r : mv.borrowed) if (!own.count(r.first)) v.borrowed.push_back(r);
            v.look_of = mv.key;
            v.has_preview = mv.has_preview;
            v.has_thumb = mv.has_thumb;
            v.banner = mv.banner;
            v.tile_auto = mv.tile_auto;
            v.reason_auto = "a look of \"" + mv.name + "\", its add-on (" + v.reason_auto + ")";
            slog("  variant %s: a look of %s \"%s\": %zu file(s) of its own over its %zu", v.key.c_str(), mv.key.c_str(), mv.name.c_str(),
                 own_files, mv.redirects.size());
        }
    }
    // By stage, then by name; a look right after its mod's variant, by MenuPriority (Fluffy's order: the higher first), then by
    // its folder (the archives number their options)
    {
        std::map<std::string, std::pair<std::string, size_t>> group;   // a variant's key -> its name, its place before the sort
        std::map<std::string, int> priority;
        for (size_t i = 0; i < vars.size(); ++i) {
            group[vars[i].key] = { vars[i].name, i };
            priority[vars[i].key] = options[var_opt[i]].priority;
        }
        std::stable_sort(vars.begin(), vars.end(), [&](const StageVariant& a, const StageVariant& b) {
            if (a.stage_id != b.stage_id) return a.stage_id < b.stage_id;
            const auto& ga = group.at(a.look_of.empty() ? a.key : a.look_of);
            const auto& gb = group.at(b.look_of.empty() ? b.key : b.look_of);
            if (ga.second != gb.second) {
                const int c = _stricmp(ga.first.c_str(), gb.first.c_str());
                return c != 0 ? c < 0 : ga.second < gb.second;
            }
            if (a.look_of.empty() != b.look_of.empty()) return a.look_of.empty();
            const int pa = priority.at(a.key), pb = priority.at(b.key);
            if (pa != pb) return pa > pb;
            return _stricmp(a.source.c_str(), b.source.c_str()) < 0;
        });
    }
    // the music options' former look keys whose mod has a variant of that stage: a saved choice of one goes to that variant
    for (auto& [from, to] : moving)
        for (auto& v : vars)
            if (v.key == to && v.look_of.empty()) { g_moved.push_back({ from, to }); break; }
    if (!music.stage.empty())
        slog("  %zu music option(s) handed to the added music, %zu former look key(s) moved to their mod's variant", music.stage.size(), g_moved.size());

    // The title packs' files: every pack's at its private paths, the chosen one's at the real paths too
    size_t title_files = 0, startup_files = 0, title_private = 0;
    add_title_files(title, writer, game_dir, title_files, startup_files, title_private);
    if (dir_exists(game_dir + L"\\reframework\\title_mods")) pic_open(g_pic_title, game_dir + L"\\reframework\\title_mods\\.cache\\_pictures");
    const double t_titlepics = ms();
    const size_t title_pictures = add_title_previews(title, writer);
    if (title_pictures)
        slog("  title pack pictures: %zu of %zu pack(s) (%zu from the cache, %zu converted, %.0f ms)", title_pictures, title.packs.size(),
             g_pic_title.hits, g_pic_title.made, ms() - t_titlepics);
    if (title.choice.title >= 0 || title.choice.startup >= 0)
        slog("  title pack files: %zu title file(s)%s, %zu startup file(s)%s", title_files,
             title.choice.title >= 0 ? (" of \"" + std::string(title_name(title, title.choice.title)) + "\"").c_str() : "",
             startup_files, title.choice.startup >= 0 ? (" of \"" + std::string(title_name(title, title.choice.startup)) + "\"").c_str() : "");

    // The UI packs' files: every option's at its private paths, the ticked ones' at the real paths too, and their pictures
    size_t ui_private = 0, ui_real = 0, ui_game = 0;
    if (ui.present) pic_open(g_pic_ui, game_dir + L"\\reframework\\ui_mods\\.cache\\_pictures");
    const double t_ui = ms();
    add_ui_files(ui, writer, game_dir, ui_private, ui_real, ui_game);
    const size_t ui_pictures = add_ui_previews(ui, writer, game_dir);
    if (ui.present) slog("  ui packs: %zu private copies, %zu picture(s) (%.0f ms in all)", ui_private, ui_pictures, ms() - t_ui);

    // Added music (music_slots.cpp): its tracks', series' and the game tables' files at their real paths (music_mods' and the stage
    // mods' music options)
    music_slots::Result music_res;
    if (!music.fingerprint.empty() || !music.stage.empty()) {
        PakReader mbase;
        std::vector<std::unique_ptr<PakReader>> msubs;
        if (open_game_paks(game_dir, mbase, msubs)) {
            auto unpack = [&](const music_slots::Source& m, std::wstring& out_dir) {
                Source src{ m.name, m.path, false, archive_sniff(m.path), m.size, m.mtime };
                return src.archive != ArchiveKind::None && unpack_archive(src, game_dir + L"\\reframework\\music_mods\\.cache", out_dir);
            };
            music_slots::build(music, writer, mbase, unpack, music_res);
        } else {
            slog("  music: re_chunk_000.pak not readable: no added music");
        }
    }

    // Sound mods (sound_mods.hpp): their sound files at the real paths, voice banks merged into the game's
    size_t sound_files = 0;
    const double t_sounds = ms();
    add_sound_files(sounds, writer, game_dir, sound_files);
    if (!sounds.mods.empty()) slog("  sound mods: %zu file(s) written (%.0f ms)", sound_files, ms() - t_sounds);

    // VFX mods (vfx_mods.hpp): each mod's efx of a fighter and the private copy of that fighter's effect chain
    size_t vfx_files = 0;
    const double t_vfx = ms();
    add_vfx_files(vfx, writer, game_dir, vfx_files);
    if (!vfx.mods.empty() || !vfx.colour.empty()) slog("  vfx mods: %zu file(s) written (%.0f ms)", vfx_files, ms() - t_vfx);

    // The suite's own pictures (the Profile Mod's Zen screen)
    std::string suite_packed;
    const size_t suite_pictures = add_suite_pictures(suite, writer, suite_packed);

    // Our old pak goes; the costume loader's pak moves up when it sits where ours goes (it is
    // rebuilt right after us anyway, its mod list having changed).
    for (auto& p : stage_paks) {
        bool stub = false;
        if (!retire_pak(game_dir, p, max_mod, stub)) {
            slog("ERROR: %s is in use (another Street Fighter 6 still running?): stages not updated", narrow(p.path).c_str());
            return;
        }
        slog(stub ? "  old pak %s replaced by a marker-only pak (a mod's pak sits above it)" : "  removed old pak %s",
             narrow(leaf(p.path)).c_str());
    }
    size_t pak_entries = 0;
    if (!vars.empty() || title_files + startup_files + title_pictures + title_private + ui_private + ui_real + ui_game + ui_pictures + music_res.files + suite_pictures + sound_files + vfx_files > 0) {
        if (file_exists(target_path)) {
            std::wstring up = patch_path(game_dir, target + 1);
            if (file_exists(up) || !MoveFileW(target_path.c_str(), up.c_str())) {
                slog("ERROR: cannot free %s for the stage pak", narrow(leaf(target_path)).c_str());
                return;
            }
            slog("  moved %s up to %s", narrow(leaf(target_path)).c_str(), narrow(leaf(up)).c_str());
        }
        std::vector<uint8_t> marker(21);
        memcpy(marker.data(), "SF6_StageSlots v1\n\0\0\0", 21);
        writer.add_uncompressed(pak_path_hash(std::string_view(STAGE_MARKER)), std::move(marker));
        std::string ap = ascii_path(game_dir, leaf(target_path));
        if (ap.empty() || !writer.write(ap.c_str())) {
            DeleteFileW(target_path.c_str());
            slog("ERROR: cannot write %s", narrow(leaf(target_path)).c_str());
            return;
        }
        slog("  wrote %s (%zu entries)", narrow(leaf(target_path)).c_str(), writer.entry_count());
        pak_entries = writer.entry_count();
        if (!suite_packed.empty() && !write_text(suite_list, suite_packed)) slog("ERROR: cannot write %s", narrow(suite_list).c_str());
    }
    if (!save_table(data_dir, fp, pak_entries, vars, g_roots, g_moved)) slog("ERROR: cannot write the table");
    apply_overrides(mods_dir, vars);
    if (!save_registry(data_dir, fp, vars, g_moved)) slog("ERROR: cannot write the registry");
    if (!save_title_registry(game_dir, title)) slog("ERROR: cannot write the title packs' registry");
    make_title_tables(title, target_path);
    make_ui_tables(ui, target_path);
    if (!save_ui_registry(game_dir, ui)) slog("ERROR: cannot write the UI packs' registry");
    make_voice_tables(sounds, target_path);
    if (!save_vfx_slots(vfx_slots_path)) slog("ERROR: cannot write %s", narrow(vfx_slots_path).c_str());
    make_vfx_tables(target_path, vfx_slots_path);
    // The pass completed (its pak written, or none needed): what the caches hold for no source of this pass goes
    pic_prune(g_pic_title);
    pic_prune(g_pic_ui);
    prune_archive_caches(game_dir);
    out = std::move(vars);
    if (!crc_fixed.empty()) {
        slog("  %zu stage mod scene, prefab and user file(s) brought to the current type signatures (made before a game update)", crc_fixed.size());
        size_t k = 0;
        for (auto& n : crc_fixed) { if (++k > 20) { slog("    ..."); break; } slog("    %s", n.c_str()); }
    }
    for (auto& [t, files] : crc_stale) {
        const char* nm = crc_migration_name(t);
        slog("  WARN %zu stage mod file(s) hold an old signature of %s that this game does not confirm: left as they are (e.g. %s)",
             files.size(), nm ? nm : "a type", files.begin()->c_str());
    }
    slog("built: %zu variant(s) from %zu option(s), %zu title pack file(s), %zu UI pack file(s), %zu added track(s), %zu sound mod file(s), %zu VFX mod file(s), %.1f ms",
         out.size(), options.size(), title_files + startup_files, ui_private + ui_real + ui_game, music_res.tracks, sound_files, vfx_files, ms());
}

} // namespace

const TitleTables& stage_loader_titles() { return g_titles; }
const ui_slots::Tables& stage_loader_ui() { return g_ui; }
const std::vector<sound_mods::VoiceSlot>& stage_loader_voice() { return g_voice; }

int stage_loader_vfx_list(char* buf, int cap, bool merged) {
    if (!g_vfx_ready) return -1;
    const std::string text = merged ? vfx_mods::merged_text(g_vfx) : vfx_mods::slots_text(g_vfx);
    if (!buf || cap <= 0 || text.size() + 1 > static_cast<size_t>(cap)) return static_cast<int>(text.size());
    memcpy(buf, text.c_str(), text.size() + 1);
    return static_cast<int>(text.size());
}
const std::vector<std::pair<uint64_t, uint32_t>>& stage_loader_roots() { return g_roots; }

std::string stage_thumb_resource(const std::string& key) {
    return "_stageslots/" + key + "/thumb.tex";
}

std::string stage_preview_resource(const std::string& key) {
    return "_stageslots/" + key + "/preview.tex";
}

void stage_loader_run(const wchar_t* game_dir, std::vector<StageVariant>& out) {
    slog("=== SF6 Stage Slots: loader ===");
    run(game_dir, out);
}
