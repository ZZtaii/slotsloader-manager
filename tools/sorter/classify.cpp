// SF6_ModSorter -- what a dropped item is and where it goes.
//
// The decision is the loaders' (probes.hpp): the costume loader says whether it makes outfits of it and for which fighters
// (from the files, never from a folder name), the stage loader whether it changes stages, holds a title screen or interface
// files, the Color Mod's file rule whether it holds colours. In this order, the first that takes it wins:
//   Costume      the costume loader finds costume files of a known outfit (whole outfits, or parts that become options)
//   Title pack   a natives tree with title screen files (title_slots::is_title_movie), or a .pak holding some (by their hashes)
//   Stage        files of the stage index outside the menus' pictures (the stage loader makes variants of it)
//   Colours      colour files (esfFFF_CCC_cmd_KKK.user.2, not empty)
//   Interface    a natives tree with interface files (natives/stm/[streaming/]product/gui/): ui_mods serves any Fluffy option
//   Not recognised, with the reason, otherwise. Nothing is placed then.
//
// An archive is read the way the loaders read it, through common/archive.cpp: its names first (no data), then the entries whose
// bytes are read unpacked for real (modinfo.ini, .pak, nested archives, colour files, and the first natives file, which proves the
// archive can be unpacked), every other natives file as an empty file at its path (the loaders tell those apart by their paths
// alone). Nothing is ever run from an archive.

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "keep_pak.hpp"
#include "archive.hpp"
#include "colour_files.hpp"
#include "fighter_names.hpp"
#include "music.hpp"
#include "music_wem.hpp"
#include "pak.hpp"
#include "probes.hpp"
#include "sorter.hpp"
#include "sound_mods.hpp"

// ---------------------------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------------------------

std::string to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring from_utf8(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::string to_acp(const std::wstring& w) {   // the loaders' narrow paths (their w2a)
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(n - 1, 0);
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring lower_w(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

std::wstring long_path_w(const std::wstring& p) {
    if (p.size() < 240 || p.rfind(L"\\\\?\\", 0) == 0 || p.size() < 3 || p[1] != L':') return p;
    std::wstring q = p;
    for (auto& c : q) if (c == L'/') c = L'\\';
    return L"\\\\?\\" + q;
}

bool file_exists_w(const std::wstring& p) {
    DWORD a = GetFileAttributesW(long_path_w(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool dir_exists_w(const std::wstring& p) {
    DWORD a = GetFileAttributesW(long_path_w(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

void delete_tree(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            const std::wstring full = dir + L"\\" + fd.cFileName;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                delete_tree(full);
            } else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                RemoveDirectoryW(long_path_w(full).c_str());
            } else {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(long_path_w(full).c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(long_path_w(full).c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(long_path_w(dir).c_str());
}

static std::wstring leaf_of(const std::wstring& p) {
    std::wstring q = p;
    while (!q.empty() && (q.back() == L'\\' || q.back() == L'/')) q.pop_back();
    const size_t s = q.find_last_of(L"\\/");
    return s == std::wstring::npos ? q : q.substr(s + 1);
}

static std::wstring parent_of(const std::wstring& p) {
    std::wstring q = p;
    while (!q.empty() && (q.back() == L'\\' || q.back() == L'/')) q.pop_back();
    const size_t s = q.find_last_of(L"\\/");
    return s == std::wstring::npos ? std::wstring() : q.substr(0, s);
}

static std::wstring ext_of(const std::wstring& name) {
    const size_t d = name.find_last_of(L'.');
    return d == std::wstring::npos || d == 0 ? std::wstring() : lower_w(name.substr(d));
}

static std::wstring stem_of(const std::wstring& name) {
    const size_t d = name.find_last_of(L'.');
    return d == std::wstring::npos || d == 0 ? name : name.substr(0, d);
}

static bool make_dirs(const std::wstring& dir) {
    for (size_t i = 3; i <= dir.size(); ++i)
        if (i == dir.size() || dir[i] == L'\\') CreateDirectoryW(long_path_w(dir.substr(0, i)).c_str(), nullptr);
    return dir_exists_w(dir);
}

static std::string num(size_t n) { return std::to_string(n); }

const char* category_key(Category c) {
    switch (c) {
        case Category::Costume: return "costume";
        case Category::Stage: return "stage";
        case Category::UIPack: return "ui_pack";
        case Category::Hud: return "battle_hud";
        case Category::TitlePack: return "title_pack";
        case Category::Colours: return "colours";
        case Category::Music: return "music";
        case Category::Sound: return "sound";
        case Category::Vfx: return "vfx";
        default: return "unknown";
    }
}

TextId category_text(Category c) {
    switch (c) {
        case Category::Costume: return T_CAT_COSTUME;
        case Category::Stage: return T_CAT_STAGE;
        case Category::UIPack: return T_CAT_UI;
        case Category::Hud: return T_CAT_HUD;
        case Category::TitlePack: return T_CAT_TITLE;
        case Category::Colours: return T_CAT_COLOURS;
        case Category::Music: return T_CAT_MUSIC;
        case Category::Sound: return T_CAT_SOUND;
        case Category::Vfx: return T_CAT_VFX;
        default: return T_CAT_UNKNOWN;
    }
}

std::string fighter_folder(int fighter, const ClassifyContext& ctx) {
    std::string s = colour_files::character_folder(fighter);   // the costume_mods / color_mods list
    if (!s.empty()) return s;
    for (auto& [id, name] : ctx.game_names)                    // a fighter added by a game update: the loader's own naming
        if (id == fighter) {
            s = fighter_folder_name(name);
            if (!s.empty()) return s;
        }
    char b[16];
    snprintf(b, sizeof b, "esf%03d", fighter);
    return b;
}

// ---------------------------------------------------------------------------------------------
// Archives: names, then the entries whose bytes matter
// ---------------------------------------------------------------------------------------------

namespace {

std::vector<std::wstring> g_real;          // sorted: entries unpacked for real
bool g_first_natives = false;              // the first natives entry is unpacked too (it proves the archive can be unpacked)

bool is_natives_entry(const std::wstring& low) {
    return low.rfind(L"natives/", 0) == 0 || low.find(L"/natives/") != std::wstring::npos;
}

bool keep_real(const std::wstring& entry) {
    if (std::binary_search(g_real.begin(), g_real.end(), entry)) return true;
    if (!g_first_natives && is_natives_entry(lower_w(entry))) { g_first_natives = true; return true; }
    return false;
}

struct Materialised {
    bool ok = false;
    Msg error;
    size_t entries = 0;
    std::vector<std::wstring> names;   // every entry ('/' separators), for the music rules
};

Materialised materialise(const std::wstring& archive, const std::wstring& dest) {
    Materialised m;
    std::vector<std::wstring> names;
    if (!archive_list(archive, names)) { m.error = {R_ARCHIVE_UNREADABLE, {}}; return m; }
    m.entries = names.size();
    g_real.clear();
    g_first_natives = false;
    std::vector<std::wstring> empty;
    for (auto& n : names) {
        const std::wstring low = lower_w(n);
        const std::wstring base = leaf_of(low);
        const std::wstring ext = ext_of(base);
        const bool real = base == L"modinfo.ini" || ext == L".pak" || ext == L".zip" || ext == L".7z" || ext == L".rar" ||
                          colour_files::is_colour_name(to_utf8(base));
        if (real) g_real.push_back(n);
        else if (is_natives_entry(low)) empty.push_back(n);
    }
    std::sort(g_real.begin(), g_real.end());
    m.names = names;
    if (!make_dirs(dest)) { m.error = {R_ARCHIVE_UNPACK, {cause("cannot create a scratch folder")}}; return m; }
    const ArchiveResult r = archive_extract(archive, dest, keep_real);
    if (!r.ok) { m.error = {R_ARCHIVE_UNPACK, {cause(r.error)}}; return m; }
    for (auto& n : empty) {
        std::wstring p = dest + L"\\" + n;
        for (auto& c : p) if (c == L'/') c = L'\\';
        if (file_exists_w(p)) continue;   // the first natives entry, unpacked
        make_dirs(parent_of(p));
        HANDLE h = CreateFileW(long_path_w(p).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }
    m.ok = true;
    return m;
}

// Colour files under a folder (the Color Mod's catalogue: the name rule, not empty; dot folders and files skipped)
struct ColourCount { std::map<std::pair<int, int>, int> per;   // (fighter, costume folder) -> colours
                     size_t files = 0, empty = 0, all_files = 0; };

void walk_colours(const std::wstring& dir, ColourCount& cc, int depth = 0) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        const std::wstring full = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 24 && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) walk_colours(full, cc, depth + 1);
            continue;
        }
        ++cc.all_files;
        const std::string n = to_utf8(fd.cFileName);
        if (!colour_files::is_colour_name(n)) continue;
        if (fd.nFileSizeHigh == 0 && fd.nFileSizeLow == 0) { ++cc.empty; continue; }
        ++cc.files;
        cc.per[{atoi(n.substr(3, 3).c_str()), atoi(n.substr(7, 3).c_str())}]++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// ---- music (the Slots Loader's music_slots.cpp rules) ----
// What an item's files say about music: a music mod is a natives tree of the game's sound files only, with its music containers
// (snd_container\cnt_bgm\cnt_bgm_<use>\*.user.2: battle_replace, jukebox, jukebox_preview); a series is music files
struct MusicLook {
    size_t natives = 0, sound = 0, paks = 0, archives = 0;
    bool containers = false, jukebox = false;
    std::wstring natives_parent;           // the folder holding the first natives folder ('/', lower case, "" the root)
    std::map<std::wstring, int> audio;     // music files by folder ('/', lower case, ending with '/'; "" the root)
    std::map<std::wstring, std::vector<std::wstring>> pictures;   // the logos' candidates by folder (names as they are)
};

void walk_names(const std::wstring& root, const std::wstring& rel, int depth, std::vector<std::wstring>& out) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(root + (rel.empty() ? L"" : L"\\" + rel) + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L".." || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        const std::wstring r = rel.empty() ? n : rel + L"/" + n;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth < 12 && out.size() < 50000) walk_names(root, r, depth + 1, out); }
        else if (out.size() < 50000) out.push_back(r);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

MusicLook look_music(const std::vector<std::wstring>& names) {
    MusicLook m;
    bool parent_set = false;
    for (auto& n : names) {
        std::wstring l = lower_w(n);
        for (auto& ch : l) if (ch == L'\\') ch = L'/';
        const std::wstring base = leaf_of(l), ext = ext_of(base);
        if (ext == L".pak") ++m.paks;
        if (ext == L".zip" || ext == L".7z" || ext == L".rar") ++m.archives;
        size_t at = l.rfind(L"natives/", 0) == 0 ? 0 : l.find(L"/natives/");
        if (at != std::wstring::npos) {
            if (at) ++at;   // past the '/'
            ++m.natives;
            if (!parent_set) { m.natives_parent = l.substr(0, at); parent_set = true; }
            const std::wstring rest = l.substr(at + 8);
            if (rest.rfind(L"stm/product/sound/", 0) == 0 || rest.rfind(L"stm/streaming/product/sound/", 0) == 0) ++m.sound;
            const std::wstring cnt = L"stm/product/sound/resource/snd_container/cnt_bgm/cnt_bgm_";
            if (rest.rfind(cnt, 0) == 0 && ext == L".2") {
                const std::wstring use = rest.substr(cnt.size(), rest.find(L'/', cnt.size()) - cnt.size());
                if (use == L"battle_replace" || use == L"jukebox" || use == L"jukebox_preview") m.containers = true;
                if (use == L"jukebox") m.jukebox = true;
            }
            continue;
        }
        const size_t s = l.find_last_of(L'/');
        const std::wstring dir = s == std::wstring::npos ? std::wstring() : l.substr(0, s + 1);
        if (music_audio_name(base) && !music_hidden_name(leaf_of(n))) m.audio[dir]++;
        else if (music_logo_name(base) && !music_hidden_name(leaf_of(n))) m.pictures[dir].push_back(leaf_of(n));
    }
    return m;
}

// ---- sound mods (the Slots Loader's sound_mods.hpp rules) ----
// What an item's files say about the game's sounds: its natives files under product/sound, the fighters' voice banks among them
struct SoundLook {
    size_t natives = 0, sound = 0, other = 0;   // other: sound files that are not a fighter's voice media bank
    std::set<int> fighters;
    std::map<std::pair<int, std::string>, int> voices;   // (fighter, language) -> its media banks (battle, character select...)
    std::vector<std::string> banks;                      // its voice media banks' natives paths (lower case, '/')
};

SoundLook look_sound(const std::vector<std::wstring>& names) {
    SoundLook s;
    for (auto& n : names) {
        std::wstring l = lower_w(n);
        for (auto& ch : l) if (ch == L'\\') ch = L'/';
        size_t at = l.rfind(L"natives/", 0) == 0 ? 0 : l.find(L"/natives/");
        if (at == std::wstring::npos) continue;
        if (at) ++at;
        ++s.natives;
        const std::string np = to_utf8(l.substr(at));
        if (!sound_mods::is_sound_path(np)) continue;
        ++s.sound;
        sound_mods::BankName bn;
        const int f = sound_mods::fighter_of(np);
        if (f >= 0) s.fighters.insert(f);
        if (sound_mods::bank_name(np, bn) && bn.media && bn.fighter >= 0) {
            s.voices[{bn.fighter, bn.lang}]++;
            s.banks.push_back(np);
        } else {
            ++s.other;
        }
    }
    std::sort(s.banks.begin(), s.banks.end());
    s.banks.erase(std::unique(s.banks.begin(), s.banks.end()), s.banks.end());
    return s;
}

// ---- VFX mods ----
// What an item's natives files say about visual effects, as the Slots Loader's VFX loader (stages/loader/vfx_mods.cpp) takes them: every
// file under natives/stm/product/vfx/ (any case). A fighter's effects are natives/stm/product/vfx/character/fgm/esfNNN/...; the
// others (character/cmn/..., resource/texture, material, mesh, UV sequences, curves...) are common effects and what effects name.
struct VfxLook {
    size_t natives = 0, vfx = 0;
    size_t fighter_files = 0;    // of vfx: under character/fgm/esfNNN/
    std::map<int, size_t> per;   // fighter -> its effect files
};

VfxLook look_vfx(const std::vector<std::wstring>& names) {
    static const std::wstring kVfxRoot = L"natives/stm/product/vfx/";
    static const std::wstring kRoot = L"natives/stm/product/vfx/character/fgm/esf";
    VfxLook v;
    for (auto& n : names) {
        std::wstring l = lower_w(n);
        for (auto& ch : l) if (ch == L'\\') ch = L'/';
        size_t at = l.rfind(L"natives/", 0) == 0 ? 0 : l.find(L"/natives/");
        if (at == std::wstring::npos) continue;
        if (at) ++at;
        ++v.natives;
        const std::wstring np = l.substr(at);
        if (np.size() <= kVfxRoot.size() || np.compare(0, kVfxRoot.size(), kVfxRoot) != 0) continue;
        if (np.back() == L'/') continue;   // a folder entry
        ++v.vfx;
        if (np.compare(0, kRoot.size(), kRoot) != 0 || np.size() < kRoot.size() + 4) continue;
        const wchar_t* d = np.c_str() + kRoot.size();
        if (!iswdigit(d[0]) || !iswdigit(d[1]) || !iswdigit(d[2]) || d[3] != L'/') continue;
        ++v.fighter_files;
        v.per[(d[0] - L'0') * 100 + (d[1] - L'0') * 10 + (d[2] - L'0')]++;
    }
    return v;
}

// The logo the loader would take among a series' pictures: cover.*, else the first by name
std::wstring logo_pick(std::vector<std::wstring> pics) {
    std::sort(pics.begin(), pics.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    std::wstring cover;
    for (auto& p : pics) if (lower_w(stem_of(p)) == L"cover") cover = p;
    return !cover.empty() ? cover : pics.empty() ? std::wstring() : pics[0];
}

std::string fighter_list(const std::vector<std::string>& v) {
    std::string s;
    for (auto& x : v) s += (s.empty() ? "" : ", ") + x;
    return s;
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// Context
// ---------------------------------------------------------------------------------------------

void classify_init(ClassifyContext& ctx) {
    ctx.costume_ok = ctx.stage_ok = false;
    ctx.costume_note.clear();
    ctx.stage_note.clear();
    ctx.game_names.clear();
    if (ctx.game_dir.empty()) return;
    make_dirs(ctx.work_dir);
    ctx.costume_ok = probe::costume_init(ctx.game_dir, ctx.work_dir + L"\\cache", ctx.costume_note);
    ctx.stage_ok = probe::stage_init(ctx.game_dir, ctx.stage_note);
    for (auto& kv : game_fighter_names(to_acp(ctx.game_dir))) ctx.game_names.push_back(kv);
}

// ---------------------------------------------------------------------------------------------
// One item
// ---------------------------------------------------------------------------------------------

static Classification classify_base(const std::wstring& path_in, const ClassifyContext& ctx, int seq, VfxLook* vfx_out) {
    Classification c;
    std::wstring path = path_in;
    while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/')) path.pop_back();
    c.path = path;
    c.name = leaf_of(path);
    const DWORD attr = GetFileAttributesW(long_path_w(path).c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) { c.kind = ItemKind::Missing; c.reason = {R_NOT_FOUND, {}}; return c; }

    std::wstring root, pak_name, tree;
    int kind = -1;
    size_t files_inside = 0;
    std::vector<std::wstring> archive_names;
    if (attr & FILE_ATTRIBUTE_DIRECTORY) {
        c.kind = ItemKind::Folder;
        root = path;
        kind = 0;
    } else {
        const ArchiveKind ak = archive_sniff(long_path_w(path));
        const std::wstring ext = ext_of(c.name);
        if (ak != ArchiveKind::None) {
            c.kind = ItemKind::Archive;
            c.archive_kind = archive_kind_name(ak);
            if (keep_pak_is_hollow(L"", path)) { c.reason = {R_ARCHIVE_UNREADABLE, {}}; return c; }   // emptied by the Slots Loader: never opened
            tree = ctx.work_dir + L"\\item" + std::to_wstring(seq);
            delete_tree(tree);
            Materialised m = materialise(long_path_w(path), tree);
            if (!m.ok) { c.reason = m.error; delete_tree(tree); return c; }
            files_inside = m.entries;
            archive_names = std::move(m.names);
            root = tree;
            kind = 1;
        } else if (ext == L".pak") {
            c.kind = ItemKind::Pak;
            PakReader pr;
            if (!pr.open(to_acp(path).c_str())) { c.reason = {R_PAK_UNREADABLE, {}}; return c; }
            files_inside = pr.entry_count();
            root = parent_of(path);
            pak_name = c.name;
            kind = 2;
        } else if (colour_files::is_colour_name(to_utf8(c.name))) {
            c.kind = ItemKind::ColourFile;
            WIN32_FILE_ATTRIBUTE_DATA fa{};
            GetFileAttributesExW(long_path_w(path).c_str(), GetFileExInfoStandard, &fa);
            if (fa.nFileSizeHigh == 0 && fa.nFileSizeLow == 0) { c.reason = {R_EMPTY_COLOUR, {}}; return c; }
            const std::string n = to_utf8(c.name);
            const int f = atoi(n.substr(3, 3).c_str()), cf = atoi(n.substr(7, 3).c_str());
            c.cat = Category::Colours;
            c.fighters = {f};
            c.characters = {fighter_folder(f, ctx)};
            c.found.push_back({T_F_COLOUR_FILE, {}});
            c.found.push_back({T_F_COLOUR_1, {c.characters[0], probe::outfit_name(cf - 1)}});
            c.dest_dir = L"reframework\\color_mods\\" + from_utf8(c.characters[0]);
            c.dest_name = c.name;
            return c;
        } else if (music_audio_name(c.name)) {
            // ---- Music: a track (the loader takes it by its extension; its first bytes say whether it can decode it) ----
            c.kind = ItemKind::Audio;
            uint8_t head[64] = {};
            DWORD got = 0;
            HANDLE h = CreateFileW(long_path_w(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) { ReadFile(h, head, sizeof head, &got, nullptr); CloseHandle(h); }
            const std::string kind = music_wem::audio_kind(head, got);
            if (kind.empty()) { c.reason = {R_AUDIO_UNREADABLE, {to_utf8(ext)}}; return c; }
            c.cat = Category::Music;
            c.music = Classification::Track;
            c.tracks = 1;
            const TrackTitle tt = music_audio_title(path);
            c.title = tt.title;
            c.title_from = (int)tt.from;
            c.found.push_back({T_F_AUDIO, {kind}});
            c.dest_dir = kMusicDir;
            c.dest_name = c.name;
            return c;
        } else {
            c.kind = ItemKind::Other;
            if (ext == L".lua") c.reason = {R_SCRIPT, {}};
            else if (ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".gif" || ext == L".webp" || ext == L".bmp" || ext == L".dds")
                c.reason = {R_IMAGE, {}};
            else if (ext == L".txt" || ext == L".md" || ext == L".ini" || ext == L".json" || ext == L".log" || ext == L".pdf")
                c.reason = {R_TEXT, {}};
            else c.reason = {R_OTHER_FILE, {ext.empty() ? std::string("?") : to_utf8(ext)}};
            return c;
        }
    }

    // ---- music first: a music mod's files are the game's sound files only, which no other loader takes; music files with no
    // natives tree are a series (music_slots.cpp's rules: they are read at the top of a folder of music_mods) ----
    // every file of a folder or an archive, for the music and the sound rules
    std::vector<std::wstring> names;
    if (kind == 0) walk_names(root, L"", 0, names);
    else if (kind == 1) names = archive_names;
    const SoundLook sl = look_sound(names);
    if (vfx_out) *vfx_out = look_vfx(names);
    if (kind == 0 || kind == 1) {
        const MusicLook ml = look_music(names);
        const std::wstring ext = ext_of(c.name);
        auto whole = [&]() {
            if (c.kind == ItemKind::Archive) c.found.insert(c.found.begin(), Msg{files_inside == 1 ? T_F_ARCHIVE_1 : T_F_ARCHIVE, {c.archive_kind, num(files_inside)}});
            else c.found.insert(c.found.begin(), Msg{names.size() == 1 ? T_F_FOLDER_1 : T_F_FOLDER, {num(names.size())}});
        };
        auto done = [&]() { if (!tree.empty()) delete_tree(tree); whole(); return c; };
        if (ml.natives > 0 && ml.sound == ml.natives && ml.containers && ml.paks == 0) {
            if (!ml.jukebox) { c.reason = {R_MUSIC_NO_JUKEBOX, {}}; return done(); }
            const int depth = (int)std::count(ml.natives_parent.begin(), ml.natives_parent.end(), L'/');
            if (c.kind == ItemKind::Archive && depth > 3) { c.reason = {R_MUSIC_TOO_DEEP, {}}; return done(); }
            c.cat = Category::Music;
            c.music = Classification::MusicMod;
            c.tracks = 1;
            c.found.push_back({T_F_MUSIC_MOD, {kDefaultSeries}});
            c.dest_dir = kMusicDir;
            const bool named = ext == L".zip" || ext == L".7z" || ext == L".rar";
            c.dest_name = c.kind == ItemKind::Archive && !named ? c.name + L"." + from_utf8(c.archive_kind) : c.name;
            {   // its title in the game: modinfo.ini's name (the mod's root, else the folder holding natives), else its name
                const TrackTitle tt = c.kind == ItemKind::Archive ? music_mod_title_in(root, ml.natives_parent, c.dest_name)
                                                                  : music_mod_title_in(root + (ml.natives_parent.empty() ? L"" : L"\\" +
                                                                    ml.natives_parent.substr(0, ml.natives_parent.size() - 1)), L"", c.dest_name);
                c.title = tt.title;
                c.title_from = (int)tt.from;
            }
            if (c.kind == ItemKind::Folder && !ml.natives_parent.empty()) {
                // the loader takes a folder of music_mods as a mod when natives is right inside it: the folder that holds it
                std::wstring sub = ml.natives_parent.substr(0, ml.natives_parent.size() - 1);
                std::vector<std::wstring> parts;
                for (size_t a0 = 0;;) { const size_t e = sub.find(L'/', a0); parts.push_back(sub.substr(a0, e == std::wstring::npos ? std::wstring::npos : e - a0)); if (e == std::wstring::npos) break; a0 = e + 1; }
                std::wstring cur = root;   // its names as they are on disk
                for (auto& p : parts) {
                    WIN32_FIND_DATAW fd;
                    HANDLE h = FindFirstFileW(long_path_w(cur + L"\\" + p).c_str(), &fd);
                    cur += L"\\" + (h != INVALID_HANDLE_VALUE ? std::wstring(fd.cFileName) : p);
                    if (h != INVALID_HANDLE_VALUE) FindClose(h);
                }
                c.copy_root = cur;
            }
            return done();
        }
        if (ml.natives == 0 && ml.paks == 0 && ml.archives == 0 && !ml.audio.empty()) {
            // the folder whose music files make the series: the item's top, else its only folder holding some
            std::wstring dir;
            if (!ml.audio.count(L"")) {
                if (ml.audio.size() > 1) { c.reason = {R_MUSIC_SUBFOLDERS, {num(ml.audio.size())}}; return done(); }
                dir = ml.audio.begin()->first;
            }
            const int n = ml.audio.at(dir);
            std::wstring series = dir.empty() ? (c.kind == ItemKind::Archive ? stem_of(c.name) : c.name) : leaf_of(dir.substr(0, dir.size() - 1));
            // the name as the item has it (the look is in lower case)
            if (!dir.empty())
                for (auto& nm : names) {
                    std::wstring l = lower_w(nm);
                    for (auto& ch : l) if (ch == L'\\') ch = L'/';
                    if (l.rfind(dir, 0) == 0) {
                        std::wstring d = nm.substr(0, dir.size() - 1);
                        for (auto& ch : d) if (ch == L'\\') ch = L'/';
                        series = leaf_of(d);
                        if (kind == 0) { c.copy_root = root + L"\\" + d; for (auto& ch : c.copy_root) if (ch == L'/') ch = L'\\'; }
                        break;
                    }
                }
            while (!series.empty() && (series[0] == L'.' || series[0] == L'_' || series[0] == L' ')) series.erase(0, 1);   // hidden by the loader
            if (series.empty()) series = L"Music";
            c.cat = Category::Music;
            c.music = Classification::Series;
            c.tracks = n;
            c.found.push_back({n == 1 ? T_F_SERIES_1 : T_F_SERIES, {num((size_t)n), to_utf8(series)}});
            const auto pk = ml.pictures.find(dir);
            const std::wstring logo = pk == ml.pictures.end() ? std::wstring() : logo_pick(pk->second);
            c.found.push_back(logo.empty() ? Msg{T_F_LOGO_DEFAULT, {}} : Msg{T_F_LOGO, {to_utf8(logo)}});
            if (c.kind == ItemKind::Archive) {
                c.unpack = true;
                c.unpack_dir = dir;
                c.found.push_back({T_F_UNPACKED, {}});
            }
            c.dest_dir = kMusicDir;
            c.dest_name = series;
            return done();
        }
    }

    // ---- the loaders' view ----
    const std::string rel = "sorter/" + to_acp(c.name);
    probe::CostumeProbe cp;
    if (ctx.costume_ok) cp = probe::costume_probe(root, rel, kind, pak_name);
    c.loader_log = cp.log;
    const std::string stem_u = to_utf8(kind == 0 ? c.name : stem_of(c.name));
    probe::StageProbe sp = probe::stage_probe(root, kind == 2 ? rel : rel, stem_u, kind, pak_name);
    ColourCount cc;
    if (kind != 2) walk_colours(root, cc);
    if (kind == 0) files_inside = cc.all_files;
    if (!tree.empty()) delete_tree(tree);

    // what it is as a whole
    if (c.kind == ItemKind::Archive) c.found.push_back({files_inside == 1 ? T_F_ARCHIVE_1 : T_F_ARCHIVE, {c.archive_kind, num(files_inside)}});
    else if (c.kind == ItemKind::Folder) c.found.push_back({files_inside == 1 ? T_F_FOLDER_1 : T_F_FOLDER, {num(files_inside)}});
    else c.found.push_back({T_F_PAK, {num(files_inside)}});

    const std::wstring ext = ext_of(c.name);
    const bool named_archive = ext == L".zip" || ext == L".7z" || ext == L".rar";
    // a costume / colour archive must be named .zip / .7z / .rar (those loaders list archives by extension): the copy gets one
    const std::wstring archive_name = c.kind == ItemKind::Archive && !named_archive
                                      ? c.name + L"." + from_utf8(c.archive_kind) : c.name;

    // a colour pack's files are costume files too for the costume loader (parts of the outfit they colour): an item whose costume
    // files are all colour files, with no whole outfit, is the Color Mod's
    bool whole = false;
    for (auto& o : cp.outfits) whole = whole || o.full;
    const bool colour_pack = !whole && cp.files > 0 && cp.colour_files == cp.files;
    if ((!cp.outfits.empty() || cp.shared_only > 0) && !colour_pack) {
        // ---- Costume ----
        c.cat = Category::Costume;
        for (int f : cp.fighters) { c.fighters.push_back(f); c.characters.push_back(fighter_folder(f, ctx)); }
        std::map<std::tuple<int, int, bool>, int> groups;
        std::set<int> named;
        for (auto& o : cp.outfits) { groups[{o.fighter, o.costume_no, !o.full}]++; named.insert(o.fighter); }
        for (auto& [k, n] : groups) {
            const auto [f, no, parts] = k;
            const bool full = !parts;   // whole outfits listed before parts
            const std::string who = fighter_folder(f, ctx), what = probe::outfit_name(no);
            if (!full) c.found.push_back({T_F_PARTS, {who, what}});
            else if (n == 1) c.found.push_back({T_F_OUTFIT, {who, what}});
            else c.found.push_back({T_F_OUTFIT_N, {who, what, num((size_t)n)}});
        }
        for (int f : cp.fighters) if (!named.count(f)) c.found.push_back({T_F_SHARED, {fighter_folder(f, ctx)}});
        std::wstring sub;
        if (c.fighters.size() == 1) sub = L"\\" + from_utf8(c.characters[0]);
        else if (c.kind == ItemKind::Archive) c.found.push_back({T_F_MULTI_ARCHIVE, {}});
        else { sub = L"\\" + from_utf8(c.characters[0]); c.found.push_back({T_F_MULTI_FOLDER, {}}); }
        c.dest_dir = L"reframework\\costume_mods" + sub;
        c.dest_dir_nsfw = L"reframework\\costume_mods_nsfw" + sub;
        // A .pak goes in the character's folder as it is, like an archive. Not in a folder of its own: a mod alone in a
        // sub-folder is its own outfit for the loader and left out of its add-on rules (an accessory would never attach).
        c.dest_name = archive_name;
        c.nsfw_guess = cp.nsfw;
        if (cp.nsfw) {
            std::string why = cp.nsfw_why;   // "<rel> (<where> \"<name>\": \"<keyword>\"): an NSFW mod, ..."
            const size_t a = why.find(" ("), b = why.find("): ");
            if (a != std::string::npos && b != std::string::npos && b > a) why = why.substr(a + 2, b - a - 2);
            // The loader says where in English ("archive name"): the name and the keyword alone read in every language
            const size_t q = why.find('"');
            if (q != std::string::npos && q > 0) why = why.substr(q);
            c.nsfw_why = {T_NSFW_NAME, {why}};
        } else {
            c.nsfw_why = {T_NSFW_NONE, {}};
        }
        c.nsfw_options = cp.nsfw_options;
        if (!cp.nsfw && !cp.nsfw_options.empty())
            c.found.push_back({cp.nsfw_options.size() == 1 ? T_NSFW_OPTION_1 : T_NSFW_OPTIONS, {num(cp.nsfw_options.size())}});
        // the costume loader makes outfits only: the game sounds it carries (a voice...) are not served (a second step, Wael 15/12)
        if (sl.sound) c.found.push_back({sl.sound == 1 ? T_F_COSTUME_SOUNDS_1 : T_F_COSTUME_SOUNDS, {num(sl.sound)}});
        return c;
    }
    if (sp.title_files + sp.pak_title_files > 0) {
        // ---- Title pack ---- (a natives tree, or a .pak: alone, or in the archive or folder; the stage loader reads both)
        c.cat = Category::TitlePack;
        c.found.push_back({T_F_TITLE_FILES, {num(sp.title_files + sp.pak_title_files),
                                             num(sp.natives_files - sp.title_files + sp.pak_title_others)}});
        c.dest_dir = L"reframework\\title_mods";
        c.dest_name = c.name;
        return c;
    }
    if (!sp.variants.empty()) {
        // ---- Stage ----
        c.cat = Category::Stage;
        for (auto& v : sp.variants) {
            if (v.music) c.found.push_back({T_F_STAGE_MUSIC, {v.option}});   // a music option: a track of the music list, no variation
            else c.found.push_back({v.tile ? T_F_STAGE_TILE : T_F_STAGE_VAR, {v.ess, v.option}});
        }
        c.dest_dir = L"reframework\\stage_mods";
        c.dest_name = c.name;
        return c;
    }
    if (cc.files > 0) {
        // ---- Colours ----
        c.cat = Category::Colours;
        std::set<int> fs;
        for (auto& [k, n] : cc.per) fs.insert(k.first);
        for (int f : fs) { c.fighters.push_back(f); c.characters.push_back(fighter_folder(f, ctx)); }
        for (auto& [k, n] : cc.per)
            c.found.push_back({n == 1 ? T_F_COLOUR_1 : T_F_COLOURS, {fighter_folder(k.first, ctx), probe::outfit_name(k.second - 1), num((size_t)n)}});
        c.dest_dir = L"reframework\\color_mods\\" + (fs.size() == 1 ? from_utf8(c.characters[0]) : std::wstring(L"all_chars"));
        c.dest_name = archive_name;
        return c;
    }
    if (kind != 2 && sp.ui_files > 0) {
        // ---- Interface pack ----
        // (a battle HUD goes to the same folder; it is not a pack of options but one entry of the game's Battle HUD Design)
        c.cat = sp.huds.empty() || sp.hud_nodes < sp.ui_nodes ? Category::UIPack : Category::Hud;
        for (auto& h : sp.huds) c.found.push_back({T_F_HUD, {h}});
        c.found.push_back({sp.ui_files == 1 ? T_F_UI_FILE_1 : T_F_UI_FILES, {num(sp.ui_files)}});
        if (sp.ui_nodes > 1 && c.cat == Category::UIPack) c.found.push_back({T_F_UI_NODES, {num(sp.ui_nodes - sp.hud_nodes)}});
        if (sp.gui_files) c.found.push_back({T_F_GUI_ONLY, {num(sp.gui_files)}});
        c.dest_dir = L"reframework\\ui_mods";
        c.dest_name = c.name;
        return c;
    }
    if (kind != 2 && sl.sound > 0 && sl.sound == sl.natives) {
        // ---- Sound ---- (the game's own sound files only: the Slots Loader fits a voice bank to the game's when it builds)
        c.cat = Category::Sound;
        for (int f : sl.fighters) { c.fighters.push_back(f); c.characters.push_back(fighter_folder(f, ctx)); }
        for (auto& [k, n] : sl.voices) {
            const TextId id = k.second == "jpn" ? T_F_VOICE_JPN : k.second == "eng" ? T_F_VOICE_ENG : T_F_VOICE_OTHER;
            c.found.push_back({id, {fighter_folder(k.first, ctx), k.second}});
        }
        if (sl.other) c.found.push_back({sl.other == 1 ? T_F_SOUND_OTHER_1 : T_F_SOUND_OTHER, {num(sl.other)}});
        // as the costumes: a character's folder (the Installed page groups them so); an archive for several or none at the top, a
        // folder for several in its first character's (for none: all_chars)
        std::wstring sub;
        if (c.fighters.size() == 1 || (c.kind == ItemKind::Folder && !c.fighters.empty())) sub = L"\\" + from_utf8(c.characters[0]);
        else if (c.kind == ItemKind::Folder) sub = L"\\all_chars";
        c.dest_dir = L"reframework\\sound_mods" + sub;
        c.dest_name = archive_name;
        c.sound_banks = sl.banks;   // several mods of one voice live side by side: the game's Character-Specific Settings chooses
        return c;
    }
    // ---- Not recognised: why ----
    const bool costume_paths = cp.units > 0 || sp.natives_files > 0;
    const bool stage_paths = sp.first_other.find("/environment/stage/") != std::string::npos;
    if (kind == 2 || (sp.natives_files == 0 && sp.pak_entries > 0)) {
        // a pak's entries are hashes: only the loaders' indexes name them
        if (!ctx.costume_ok || !ctx.stage_ok) c.reason = {R_PAK_NO_INDEX, {!ctx.costume_ok ? ctx.costume_note : ctx.stage_note}};
        else c.reason = {R_PAK_UNKNOWN, {num(kind == 2 ? files_inside : sp.pak_entries)}};
    } else if (sp.natives_files == 0 && sp.options == 0 && cp.units == 0 && cc.empty == 0) {
        c.reason = {R_NOTHING_INSIDE, {}};
    } else if (cc.empty > 0 && sp.natives_files == 0) {
        c.reason = {R_EMPTY_COLOUR, {}};
    } else if (!ctx.costume_ok && costume_paths && cp.units == 0 && sp.first_other.find("/model/esf/") != std::string::npos) {
        c.reason = {R_NO_COSTUME_INDEX, {ctx.costume_note}};
    } else if (cp.loaded > 0 || sp.first_other.find("/product/model/esf/") != std::string::npos) {
        // costume files the loader read, but for no outfit it knows (a model folder no costume uses, a partial with no target)
        std::string ex = sp.first_other.empty() ? std::string("natives/stm/product/model/esf/...") : sp.first_other;
        c.reason = {R_COSTUME_PARTS_UNKNOWN, {ex}};
    } else if (!ctx.stage_ok && stage_paths) {
        c.reason = {R_NO_STAGE_INDEX, {ctx.stage_note}};
    } else {
        c.reason = {R_OTHER_FILES, {sp.first_other.empty() ? std::string("?") : sp.first_other}};
    }
    if (ctx.game_dir.empty() && (c.reason.id == R_NO_COSTUME_INDEX || c.reason.id == R_NO_STAGE_INDEX || c.reason.id == R_PAK_NO_INDEX))
        c.reason = {R_NO_GAME, {}};
    if (sp.gui_files) c.found.push_back({T_F_GUI_ONLY, {num(sp.gui_files)}});
    return c;
}

// ---------------------------------------------------------------------------------------------
// VFX (stages/loader/vfx_mods.cpp): what the VFX loader takes of a pack is every file under natives/stm/product/vfx/. A pack with
// such files is a VFX mod for each fighter whose folder (character/fgm/esfNNN) it changes; with none it is a "common" pack (the
// common effects, and what effects name: textures, materials, meshes, UV sequences, curves). The loader leaves the pack's other files
// to the other loaders, so a pack that is also a costume, colours, a stage... is BOTH: its main kind as before, and a VFX entry
// (Classification::also_vfx, a second copy placed in vfx_mods by place_item).
// ---------------------------------------------------------------------------------------------

// Where a VFX entry goes, and its lines: `c` has its path, name and kind; `found` receives one line per fighter (or the common one)
static void fill_vfx(Classification& c, const VfxLook& vl, const std::wstring& archive_name, const ClassifyContext& ctx, std::vector<Msg>& found) {
    c.cat = Category::Vfx;
    c.fighters.clear();
    c.characters.clear();
    for (auto& [f, n] : vl.per) {
        c.fighters.push_back(f);
        c.characters.push_back(fighter_folder(f, ctx));
        found.push_back({T_F_VFX_FILES, {fighter_folder(f, ctx), num(n)}});
    }
    const size_t common = vl.vfx - vl.fighter_files;   // the files of no fighter's folder
    if (c.fighters.empty()) found.push_back({T_F_VFX_COMMON, {num(common)}});
    else if (common > 0) found.push_back({T_F_VFX_ALSO_COMMON, {num(common)}});
    // as the sounds: a character's folder; an archive for several at the top, a folder for several in all_chars; a pack of common
    // effects alone in "common" (the Installed page names that folder)
    std::wstring sub;
    if (c.fighters.empty()) sub = L"\\common";
    else if (c.fighters.size() == 1 || (c.kind == ItemKind::Folder && !c.fighters.empty())) sub = L"\\" + from_utf8(c.characters[0]);
    else if (c.kind == ItemKind::Folder) sub = L"\\all_chars";
    c.dest_dir = L"reframework\\vfx_mods" + sub;
    c.dest_name = archive_name;   // several VFX mods of one character live side by side: each is a choice in the game
}

Classification classify(const std::wstring& path_in, const ClassifyContext& ctx, int seq) {
    VfxLook vl;
    Classification c = classify_base(path_in, ctx, seq, &vl);
    // a pak's entries are hashes, a lone file has no tree: only archives and folders are read for VFX files
    if (vl.vfx == 0 || (c.kind != ItemKind::Archive && c.kind != ItemKind::Folder) || c.cat == Category::Vfx || c.cat == Category::Music) return c;
    const std::wstring ext = ext_of(c.name);
    const bool named_archive = ext == L".zip" || ext == L".7z" || ext == L".rar";
    const std::wstring archive_name = c.kind == ItemKind::Archive && !named_archive ? c.name + L"." + from_utf8(c.archive_kind) : c.name;
    if (c.cat == Category::Unknown) {
        // nothing else claimed it: the VFX loader takes its VFX files, the rest is left out
        c.reason = Msg{};
        fill_vfx(c, vl, archive_name, ctx, c.found);
        return c;
    }
    // another kind AND VFX files: both entries
    auto part = std::make_shared<Classification>();
    part->path = c.path;
    part->name = c.name;
    part->kind = c.kind;
    part->archive_kind = c.archive_kind;
    fill_vfx(*part, vl, archive_name, ctx, part->found);
    c.found.push_back({T_F_VFX_ALSO, {num(vl.vfx)}});
    for (auto& m : part->found) c.found.push_back(m);
    c.also_vfx = part;
    return c;
}

// ---------------------------------------------------------------------------------------------
// One JSON line (--classify)
// ---------------------------------------------------------------------------------------------

static std::string jstr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char ch : s) {
        if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
        else if (ch == '\n') o += "\\n";
        else if (ch == '\r') o += "\\r";
        else if (ch == '\t') o += "\\t";
        else if (ch < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", ch); o += b; }
        else o += (char)ch;
    }
    return o + "\"";
}

static const char* kind_key(ItemKind k) {
    switch (k) {
        case ItemKind::Folder: return "folder";
        case ItemKind::Archive: return "archive";
        case ItemKind::Pak: return "pak";
        case ItemKind::ColourFile: return "colour_file";
        case ItemKind::Audio: return "audio";
        case ItemKind::Other: return "other";
        default: return "missing";
    }
}

std::string classification_json(const Classification& c, const ClassifyContext&, bool verbose) {
    std::string j = "{";
    j += "\"path\": " + jstr(to_utf8(c.path));
    j += ", \"kind\": " + jstr(kind_key(c.kind));
    j += ", \"category\": " + jstr(category_key(c.cat));
    j += ", \"character\": " + jstr(fighter_list(c.characters));
    j += ", \"fighters\": [";
    for (size_t i = 0; i < c.fighters.size(); ++i) j += (i ? ", " : "") + std::to_string(c.fighters[i]);
    j += "]";
    std::string reason;
    if (c.cat == Category::Unknown) reason = tr_en(c.reason);
    else for (size_t i = 1; i < c.found.size(); ++i) reason += (reason.empty() ? "" : "; ") + tr_en(c.found[i]);
    j += ", \"reason\": " + jstr(reason);
    j += ", \"destination\": " + jstr(c.cat == Category::Unknown ? std::string() : to_utf8(destination_rel(c, false)));
    if (c.cat == Category::Costume) j += ", \"destination_nsfw\": " + jstr(to_utf8(destination_rel(c, true)));
    if (c.cat == Category::Music) {
        j += std::string(", \"music\": ") + jstr(c.music == Classification::Track ? "track" : c.music == Classification::Series ? "series" : "mod");
        j += ", \"tracks\": " + std::to_string(c.tracks);
        if (c.unpack) j += ", \"unpacked_from\": " + jstr(to_utf8(c.unpack_dir));
        if (c.music != Classification::Series) {
            static const char* const kFrom[4] = { "name", "name_number_cut", "tag", "modinfo" };
            j += ", \"title\": " + jstr(c.title) + ", \"title_from\": " + jstr(kFrom[c.title_from & 3]);
        }
        if (!c.copy_root.empty()) j += ", \"copied_from\": " + jstr(to_utf8(c.copy_root));
    }
    if (c.cat == Category::Sound) {
        j += ", \"voice_banks\": [";
        for (size_t i = 0; i < c.sound_banks.size(); ++i) j += (i ? ", " : "") + jstr(c.sound_banks[i]);
        j += "]";
    }
    if (c.also_vfx) j += ", \"also_vfx\": " + jstr(to_utf8(destination_rel(*c.also_vfx, false)));
    j += std::string(", \"nsfw_guess\": ") + (c.nsfw_guess ? "true" : "false");
    if (c.cat == Category::Costume) j += ", \"nsfw_reason\": " + jstr(tr_en(c.nsfw_why));
    if (!c.nsfw_options.empty()) {
        j += ", \"nsfw_options\": [";
        for (size_t i = 0; i < c.nsfw_options.size(); ++i) j += (i ? ", " : "") + jstr(c.nsfw_options[i]);
        j += "]";
    }
    j += ", \"found\": [";
    for (size_t i = 0; i < c.found.size(); ++i) j += (i ? ", " : "") + jstr(tr_en(c.found[i]));
    j += "]";
    if (verbose) j += ", \"loader_log\": " + jstr(c.loader_log);
    j += "}";
    return j;
}
