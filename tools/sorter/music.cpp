// SF6_ModSorter -- added music: what music_mods holds, its series, and the series' logos (see music.hpp).

#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <wincodec.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>

#include "music.hpp"
#include "archive.hpp"
#include "music_logo_default.hpp"   // stages/loader: the loader's default logo
#include "music_title.hpp"          // common: the title and the order of a track, the loader's rule
#include "pictures.hpp"             // archive_mutex
#include "music_wem.hpp"            // stages/loader: the audio extensions the loader takes

namespace {

template <class T> void release(T*& p) { if (p) { p->Release(); p = nullptr; } }

std::wstring ext_of(const std::wstring& n) {
    const size_t d = n.rfind(L'.');
    return d == std::wstring::npos ? std::wstring() : lower_w(n.substr(d));
}
std::wstring stem_of(const std::wstring& n) {
    const size_t d = n.rfind(L'.');
    return d == std::wstring::npos ? n : n.substr(0, d);
}

struct Entry { std::wstring name; bool dir; uint64_t stamp; };
// A folder's entries in the loader's order (_wcsicmp of the names)
std::vector<Entry> list_dir(const std::wstring& dir) {
    std::vector<Entry> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        const uint64_t stamp = ((uint64_t(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime) ^
                               ((uint64_t(fd.nFileSizeLow) << 32) | fd.nFileSizeHigh);
        out.push_back({n, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, stamp});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    return out;
}

bool has_natives(const std::wstring& dir) {
    for (auto& e : list_dir(dir)) if (e.dir && _wcsicmp(e.name.c_str(), L"natives") == 0) return true;
    return false;
}

std::wstring music_root(const std::wstring& game_dir) { return game_dir + L"\\" + kMusicDir; }

bool read_all(const std::wstring& path, std::vector<uint8_t>& out);

// The titles read so far, by path, size and date (a file read once while it does not change)
std::mutex g_titles_m;
std::map<std::wstring, TrackTitle> g_titles;
std::wstring title_key(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(long_path_w(path).c_str(), GetFileExInfoStandard, &fa)) return {};
    wchar_t b[64];
    swprintf(b, 64, L"|%llu|%llu", (unsigned long long)((uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow),
             (unsigned long long)((uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime));
    return lower_w(path) + b;
}
bool cached_title(const std::wstring& key, TrackTitle& t) {
    std::lock_guard<std::mutex> l(g_titles_m);
    auto it = g_titles.find(key);
    if (it == g_titles.end()) return false;
    t = it->second;
    return true;
}
void keep_title(const std::wstring& key, const TrackTitle& t) {
    if (key.empty()) return;
    std::lock_guard<std::mutex> l(g_titles_m);
    g_titles[key] = t;
}
// modinfo.ini's name= as the loader reads it (key in any case, the value up to its end, \r and trailing spaces off)
bool modinfo_name(const std::wstring& ini, std::string& name) {
    std::vector<uint8_t> raw;
    if (!read_all(ini, raw)) return false;
    const std::string s(raw.begin(), raw.end());
    name.clear();
    for (size_t i = 0; i < s.size();) {
        const size_t e = s.find('\n', i);
        std::string line = s.substr(i, e == std::string::npos ? std::string::npos : e - i);
        i = e == std::string::npos ? s.size() : e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (_strnicmp(line.c_str(), "name=", 5) == 0 && line.size() > 5) { name = line.substr(5); break; }
    }
    return true;
}
// The folder holding natives under dir (3 folders down at most, as the loader looks), relative with '\\', "" when dir has it
bool find_natives_parent(const std::wstring& dir, const std::wstring& rel, int depth, std::wstring& out) {
    for (auto& e : list_dir(dir + (rel.empty() ? L"" : L"\\" + rel))) {
        if (!e.dir) continue;
        if (_wcsicmp(e.name.c_str(), L"natives") == 0) { out = rel; return true; }
        if (depth < 3 && find_natives_parent(dir, rel.empty() ? e.name : rel + L"\\" + e.name, depth + 1, out)) return true;
    }
    return false;
}
thread_local const std::vector<std::wstring>* t_keep = nullptr;
bool keep_listed(const std::wstring& entry) {
    std::wstring l = lower_w(entry);
    for (auto& c : l) if (c == L'\\') c = L'/';
    return std::find(t_keep->begin(), t_keep->end(), l) != t_keep->end();
}

bool name_ok(const std::wstring& n, Msg& why) {
    if (n.empty() || n.size() > 100) { why = {T_NOTE_SERIES_BAD_NAME, {}}; return false; }
    for (wchar_t c : n) if (!music_name_char_ok(c)) { why = {T_NOTE_SERIES_BAD_NAME, {}}; return false; }
    if (n[0] == L'.' || n[0] == L'_' || n.back() == L'.' || n.back() == L' ' || n[0] == L' ') { why = {T_NOTE_SERIES_BAD_NAME, {}}; return false; }
    static const wchar_t* const kReserved[] = { L"con", L"prn", L"aux", L"nul", L"com1", L"com2", L"com3", L"com4", L"lpt1", L"lpt2", L"lpt3" };
    const std::wstring l = lower_w(stem_of(n));
    for (auto r : kReserved) if (l == r) { why = {T_NOTE_SERIES_BAD_NAME, {}}; return false; }
    return true;
}

IWICImagingFactory* wic_factory() {
    IWICImagingFactory* f = nullptr;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    return f;
}

bool read_all(const std::wstring& path, std::vector<uint8_t>& out) {
    HANDLE h = CreateFileW(long_path_w(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && sz.QuadPart <= (256ll << 20);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD n = 0;
        ok = ReadFile(h, out.data(), (DWORD)out.size(), &n, nullptr) && n == out.size();
    }
    CloseHandle(h);
    return ok;
}

// The first frame of a picture held in memory (the file is not kept open: the crop may write over it)
bool open_frame(IWICImagingFactory* wic, const std::vector<uint8_t>& raw, IWICStream*& st, IWICBitmapDecoder*& dec,
                IWICBitmapFrameDecode*& fr) {
    return SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromMemory(const_cast<BYTE*>(raw.data()), (DWORD)raw.size())) &&
           SUCCEEDED(wic->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnDemand, &dec)) && SUCCEEDED(dec->GetFrame(0, &fr));
}

}  // namespace

bool music_audio_name(const std::wstring& name) { return music_wem::audio_extension(ext_of(name)); }
bool music_logo_name(const std::wstring& name) { const std::wstring e = ext_of(name); return e == L".png" || e == L".jpg" || e == L".jpeg"; }
bool music_archive_name(const std::wstring& name) { const std::wstring e = ext_of(name); return e == L".7z" || e == L".zip" || e == L".rar"; }
bool music_hidden_name(const std::wstring& n) { return n.empty() || n[0] == L'.' || n[0] == L'_' || _wcsicmp(n.c_str(), L"README.txt") == 0; }
bool music_name_char_ok(wchar_t c) { return c >= 0x20 && !wcschr(L"\\/:*?\"<>|", c); }

std::wstring music_series_logo(const std::wstring& dir, uint64_t* stamp) {
    std::wstring cover, first;
    uint64_t cs = 0, fs = 0;
    for (auto& e : list_dir(dir)) {
        if (e.dir || music_hidden_name(e.name) || !music_logo_name(e.name)) continue;
        if (_wcsicmp(stem_of(e.name).c_str(), L"cover") == 0) { cover = dir + L"\\" + e.name; cs = e.stamp; }   // the last one wins
        else if (first.empty()) { first = dir + L"\\" + e.name; fs = e.stamp; }
    }
    if (stamp) *stamp = cover.empty() ? fs : cs;
    return cover.empty() ? first : cover;
}

TrackTitle music_audio_title(const std::wstring& path) {
    const std::wstring key = title_key(path);
    TrackTitle t;
    if (!key.empty() && cached_title(key, t)) return t;
    const std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
    const std::string stem = to_utf8(stem_of(name));
    std::vector<uint8_t> raw;
    read_all(path, raw);
    const std::string tag = raw.empty() ? std::string() : music_title::tag_title(raw.data(), raw.size());
    if (!tag.empty()) t = {tag, TitleFrom::Tag};
    else {
        t.title = music_title::cut_order_prefix(stem);
        t.from = t.title != stem ? TitleFrom::NameCut : TitleFrom::Name;
    }
    keep_title(key, t);
    return t;
}

TrackTitle music_mod_title_in(const std::wstring& dir, const std::wstring& natives_parent, const std::wstring& name) {
    TrackTitle t{to_utf8(stem_of(name)), TitleFrom::Name};
    std::wstring np = natives_parent;
    while (!np.empty() && (np.back() == L'/' || np.back() == L'\\')) np.pop_back();
    for (auto& c : np) if (c == L'/') c = L'\\';
    std::string n;
    // the loader: the mod's root first, then the folder holding natives; the first modinfo.ini found decides
    for (const std::wstring& d : {dir, np.empty() ? dir : dir + L"\\" + np})
        if (modinfo_name(d + L"\\modinfo.ini", n)) {
            if (!n.empty()) t = {n, TitleFrom::Modinfo};
            break;
        }
    return t;
}

TrackTitle music_mod_title(const std::wstring& path) {
    const std::wstring key = title_key(path);
    TrackTitle t;
    if (!key.empty() && cached_title(key, t)) return t;
    const std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
    if (dir_exists_w(path)) {
        std::wstring np;
        find_natives_parent(path, L"", 0, np);
        t = music_mod_title_in(path, np, name);
    } else {
        // an archive: its modinfo.ini (the root's, or the one beside natives) unpacked for a moment, nothing else
        t = {to_utf8(stem_of(name)), TitleFrom::Name};
        std::vector<std::wstring> names;
        std::lock_guard<std::mutex> lock(archive_mutex());
        if (archive_list(long_path_w(path), names)) {
            std::wstring np;
            for (auto& e : names) {
                std::wstring l = lower_w(e);
                for (auto& c : l) if (c == L'\\') c = L'/';
                const size_t at = l.rfind(L"natives/", 0) == 0 ? 0 : l.find(L"/natives/");
                if (at != std::wstring::npos) { np = at ? l.substr(0, at + 1) : std::wstring(); break; }
            }
            std::vector<std::wstring> want = {L"modinfo.ini", np + L"modinfo.ini"};
            wchar_t tmp[MAX_PATH + 1];
            GetTempPathW(MAX_PATH + 1, tmp);
            const std::wstring dir = std::wstring(tmp) + L"SF6_ModSorter\\" + std::to_wstring(GetCurrentProcessId()) + L"\\modinfo";
            delete_tree(dir);
            t_keep = &want;
            const ArchiveResult r = archive_extract(long_path_w(path), dir, keep_listed);
            t_keep = nullptr;
            // its names as the archive writes them: the files are found by the loader's way, case-insensitively by Windows
            if (r.ok) t = music_mod_title_in(dir, np, name);
            delete_tree(dir);
        }
    }
    keep_title(key, t);
    return t;
}

bool music_order_less(const std::wstring& a, const std::wstring& b) { return music_title::natural_less(to_utf8(a), to_utf8(b)); }

std::vector<MusicSeries> music_scan(const std::wstring& game_dir) {
    std::vector<MusicSeries> out(1);
    if (game_dir.empty()) return out;
    const std::wstring root = music_root(game_dir);
    for (auto& e : list_dir(root)) {
        if (music_hidden_name(e.name)) continue;
        const std::wstring full = root + L"\\" + e.name;
        if (!e.dir) {
            if (music_audio_name(e.name)) out[0].tracks.push_back({e.name, false, e.stamp, music_audio_title(full)});
            else if (music_archive_name(e.name)) out[0].tracks.push_back({e.name, true, e.stamp, music_mod_title(full)});
            continue;
        }
        if (has_natives(full)) { out[0].tracks.push_back({e.name, true, e.stamp, music_mod_title(full)}); continue; }
        MusicSeries s;
        s.folder = e.name;
        for (auto& f : list_dir(full))
            if (!f.dir && !music_hidden_name(f.name) && music_audio_name(f.name))
                s.tracks.push_back({f.name, false, f.stamp, music_audio_title(full + L"\\" + f.name)});
        s.logo = music_series_logo(full, &s.logo_stamp);
        out.push_back(std::move(s));
    }
    {   // the series in the game's order: their numbers in the loader's registry (a folder it has not seen yet: after them, by name)
        std::vector<uint8_t> raw;
        std::map<std::wstring, uint32_t> ids;
        if (read_all(game_dir + L"\\reframework\\data\\SF6_MusicSlots_Data\\registry.json", raw)) {
            const std::string s(raw.begin(), raw.end());
            for (size_t i = s.find("\"kind\": \"series\""); i != std::string::npos; i = s.find("\"kind\": \"series\"", i + 1)) {
                const size_t e = s.find('}', i);
                const std::string line = s.substr(i, e == std::string::npos ? std::string::npos : e - i);
                const size_t k = line.find("\"key\": \""), d = line.find("\"id\": ");
                if (k == std::string::npos || d == std::string::npos) continue;
                std::string key;
                for (size_t j = k + 8; j < line.size() && line[j] != '"'; ++j) {
                    if (line[j] == '\\' && j + 1 < line.size()) ++j;
                    key += line[j];
                }
                ids[lower_w(from_utf8(key))] = (uint32_t)strtoul(line.c_str() + d + 6, nullptr, 10);
            }
        }
        auto id_of = [&](const MusicSeries& m) { auto it = ids.find(lower_w(m.folder)); return it == ids.end() ? 0xFFFFFFFFu : it->second; };
        std::stable_sort(out.begin() + 1, out.end(), [&](const MusicSeries& a, const MusicSeries& b) { return id_of(a) < id_of(b); });
    }
    for (auto& s : out)   // the game's order: the file names, numbers compared as numbers
        std::stable_sort(s.tracks.begin(), s.tracks.end(), [](const MusicTrack& a, const MusicTrack& b) { return music_order_less(a.file, b.file); });
    return out;
}

std::vector<std::wstring> music_series_folders(const std::wstring& game_dir) {   // the folders alone: no title read
    std::vector<std::wstring> v;
    if (game_dir.empty()) return v;
    const std::wstring root = music_root(game_dir);
    for (auto& e : list_dir(root))
        if (e.dir && !music_hidden_name(e.name) && !has_natives(root + L"\\" + e.name)) v.push_back(e.name);
    return v;
}

std::wstring music_default_logo_file() {
    const std::wstring dir = pictures_cache_dir();
    if (dir.empty()) return {};
    const std::wstring p = dir + L"\\music_default_logo.jpg";
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow == sizeof kMusicDefaultLogoJpg) return p;
    for (size_t i = 3; i < dir.size(); ++i) if (dir[i] == L'\\') CreateDirectoryW(dir.substr(0, i).c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    DWORD n = 0;
    const bool ok = WriteFile(h, kMusicDefaultLogoJpg, sizeof kMusicDefaultLogoJpg, &n, nullptr) && n == sizeof kMusicDefaultLogoJpg;
    CloseHandle(h);
    return ok ? p : std::wstring();
}

MoveResult music_new_series(const std::wstring& game_dir, const std::wstring& name) {
    MoveResult r;
    r.dest = std::wstring(kMusicDir) + L"\\" + name;
    if (game_dir.empty()) { r.error = {E_NO_GAME, {}}; return r; }
    if (!name_ok(name, r.error)) return r;
    const std::wstring root = music_root(game_dir), dir = root + L"\\" + name;
    if (GetFileAttributesW(long_path_w(dir).c_str()) != INVALID_FILE_ATTRIBUTES) { r.error = {T_NOTE_SERIES_EXISTS, {to_utf8(name)}}; return r; }
    CreateDirectoryW(long_path_w(game_dir + L"\\reframework").c_str(), nullptr);
    CreateDirectoryW(long_path_w(root).c_str(), nullptr);
    if (!CreateDirectoryW(long_path_w(dir).c_str(), nullptr)) { r.error = {T_NOTE_SERIES_FAILED, {win_error(GetLastError())}}; return r; }
    r.ok = true;
    return r;
}

MoveResult music_rename_series(const std::wstring& game_dir, const std::wstring& from, const std::wstring& to) {
    MoveResult r;
    r.dest = std::wstring(kMusicDir) + L"\\" + to;
    if (game_dir.empty()) { r.error = {E_NO_GAME, {}}; return r; }
    if (!name_ok(to, r.error)) return r;
    const std::wstring root = music_root(game_dir);
    const bool same = _wcsicmp(from.c_str(), to.c_str()) == 0;   // a change of case only: Windows renames it in place
    if (!same && GetFileAttributesW(long_path_w(root + L"\\" + to).c_str()) != INVALID_FILE_ATTRIBUTES) {
        r.error = {T_NOTE_SERIES_EXISTS, {to_utf8(to)}};
        return r;
    }
    if (!MoveFileExW(long_path_w(root + L"\\" + from).c_str(), long_path_w(root + L"\\" + to).c_str(), 0)) {
        r.error = {T_NOTE_SERIES_FAILED, {win_error(GetLastError())}};
        return r;
    }
    r.ok = true;
    return r;
}

MoveResult music_move_track(const std::wstring& game_dir, const std::wstring& from_folder, const std::wstring& file,
                            const std::wstring& to_folder) {
    MoveResult r;
    const std::wstring root = music_root(game_dir);
    const std::wstring to_dir = to_folder.empty() ? root : root + L"\\" + to_folder;
    r.dest = std::wstring(kMusicDir) + (to_folder.empty() ? L"" : L"\\" + to_folder) + L"\\" + file;
    if (game_dir.empty()) { r.error = {E_NO_GAME, {}}; return r; }
    const std::wstring src = (from_folder.empty() ? root : root + L"\\" + from_folder) + L"\\" + file, dst = to_dir + L"\\" + file;
    if (GetFileAttributesW(long_path_w(dst).c_str()) != INVALID_FILE_ATTRIBUTES) {
        r.error = {T_NOTE_TRACK_EXISTS, {to_folder.empty() ? std::string(kDefaultSeries) : to_utf8(to_folder)}};
        return r;
    }
    CreateDirectoryW(long_path_w(to_dir).c_str(), nullptr);
    if (!MoveFileExW(long_path_w(src).c_str(), long_path_w(dst).c_str(), 0)) {   // never over a file of that name
        r.error = {T_NOTE_SERIES_FAILED, {win_error(GetLastError())}};
        return r;
    }
    r.ok = true;
    return r;
}

MoveResult music_remove_series(const std::wstring& game_dir, const std::wstring& folder) {
    MoveResult r;
    r.dest = std::wstring(kMusicDir) + L"\\" + folder;
    if (game_dir.empty() || folder.empty()) { r.error = {E_NO_GAME, {}}; return r; }
    const std::wstring dir = music_root(game_dir) + L"\\" + folder;
    for (auto& e : list_dir(dir))
        if (!e.dir && !music_hidden_name(e.name) && music_audio_name(e.name)) { r.error = {T_NOTE_SERIES_FAILED, {cause("it holds tracks")}}; return r; }
    std::wstring from = dir;
    from.push_back(L'\0');   // SHFileOperation's list: double-null ended
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    const int e = SHFileOperationW(&op);
    if (e != 0 || op.fAnyOperationsAborted || dir_exists_w(dir)) { r.error = {T_NOTE_SERIES_FAILED, {win_error((DWORD)e)}}; return r; }
    r.ok = true;
    return r;
}

// ---- the crop tool ----

CoverSource music_cover_source(const std::wstring& dir) {
    CoverSource s;
    for (auto& e : list_dir(dir)) {
        if (e.dir) continue;
        const std::wstring l = lower_w(e.name);
        if (stem_of(l) == L"_cover_source") { s.path = dir + L"\\" + e.name; break; }
    }
    if (!s.path.empty()) {
        FILE* f = nullptr;
        if (!_wfopen_s(&f, long_path_w(dir + L"\\_cover_crop.ini").c_str(), L"rb") && f) {
            char line[256];
            int x = -1, y = -1, side = 0;
            while (fgets(line, sizeof line, f)) {
                sscanf_s(line, "x=%d", &x);
                sscanf_s(line, "y=%d", &y);
                sscanf_s(line, "side=%d", &side);
            }
            fclose(f);
            if (x >= 0 && y >= 0 && side > 0) { s.have_zone = true; s.x = x; s.y = y; s.side = side; }
        }
        return s;
    }
    s.path = music_series_logo(dir);
    return s;
}

bool image_decode(const std::wstring& path, int max_side, DecodedImage& out) {
    out = DecodedImage();
    std::vector<uint8_t> raw;
    if (!read_all(path, raw)) return false;
    IWICImagingFactory* wic = wic_factory();
    if (!wic) return false;
    IWICStream* st = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICBitmapScaler* sc = nullptr;
    IWICFormatConverter* conv = nullptr;
    bool ok = open_frame(wic, raw, st, dec, fr);
    UINT w = 0, h = 0;
    ok = ok && SUCCEEDED(fr->GetSize(&w, &h)) && w > 0 && h > 0 && w <= 32768 && h <= 32768;
    IWICBitmapSource* src = fr;
    UINT ow = w, oh = h;
    if (ok && max_side > 0 && (int)std::max(w, h) > max_side) {
        const double k = double(max_side) / std::max(w, h);
        ow = std::max(1u, UINT(w * k + 0.5));
        oh = std::max(1u, UINT(h * k + 0.5));
        ok = SUCCEEDED(wic->CreateBitmapScaler(&sc)) && SUCCEEDED(sc->Initialize(fr, ow, oh, WICBitmapInterpolationModeFant));
        src = sc;
    }
    ok = ok && SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
         SUCCEEDED(conv->Initialize(src, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom));
    if (ok) {
        out.pbgra.resize(size_t(ow) * oh * 4);
        ok = SUCCEEDED(conv->CopyPixels(nullptr, ow * 4, (UINT)out.pbgra.size(), out.pbgra.data()));
        out.w = (int)ow; out.h = (int)oh; out.full_w = (int)w; out.full_h = (int)h;
    }
    release(conv); release(sc); release(fr); release(dec); release(st); release(wic);
    if (!ok) out = DecodedImage();
    return ok;
}

int music_cover_out_side(int zone_side) { return std::max(512, std::min(1024, zone_side)); }

CoverSaved music_cover_save(const std::wstring& src, int x, int y, int side, const std::wstring& dir) {
    CoverSaved r;
    std::vector<uint8_t> raw;
    if (!read_all(src, raw)) { r.error = "the picture cannot be read"; return r; }
    IWICImagingFactory* wic = wic_factory();
    if (!wic) { r.error = "Windows Imaging Component unavailable"; return r; }
    IWICStream* st = nullptr, *ost = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* conv = nullptr;
    IWICBitmapClipper* clip = nullptr;
    IWICBitmapScaler* sc = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* fe = nullptr;
    UINT w = 0, h = 0;
    bool ok = open_frame(wic, raw, st, dec, fr) && SUCCEEDED(fr->GetSize(&w, &h));
    if (!ok) r.error = "not a picture Windows can read";
    // the zone inside the picture, a square
    side = std::max(1, std::min(side, (int)std::min(w, h)));
    x = std::max(0, std::min(x, (int)w - side));
    y = std::max(0, std::min(y, (int)h - side));
    const int out_side = music_cover_out_side(side);
    const std::wstring tmp = dir + L"\\.sf6sorter_cover.png";
    if (ok) {
        const WICRect rc{x, y, side, side};
        ok = SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
             SUCCEEDED(conv->Initialize(fr, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
             SUCCEEDED(wic->CreateBitmapClipper(&clip)) && SUCCEEDED(clip->Initialize(conv, &rc)) &&
             SUCCEEDED(wic->CreateBitmapScaler(&sc));
        // the best of Windows' scalers (HighQualityCubic: Windows 10), else Fant
        ok = ok && (SUCCEEDED(sc->Initialize(clip, out_side, out_side, (WICBitmapInterpolationMode)4)) ||
                    SUCCEEDED(sc->Initialize(clip, out_side, out_side, WICBitmapInterpolationModeFant)));
        DeleteFileW(long_path_w(tmp).c_str());
        ok = ok && SUCCEEDED(wic->CreateStream(&ost)) && SUCCEEDED(ost->InitializeFromFilename(long_path_w(tmp).c_str(), GENERIC_WRITE)) &&
             SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(ost, WICBitmapEncoderNoCache)) &&
             SUCCEEDED(enc->CreateNewFrame(&fe, nullptr)) && SUCCEEDED(fe->Initialize(nullptr)) && SUCCEEDED(fe->SetSize(out_side, out_side));
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
        ok = ok && SUCCEEDED(fe->SetPixelFormat(&fmt)) && SUCCEEDED(fe->WriteSource(sc, nullptr)) && SUCCEEDED(fe->Commit()) && SUCCEEDED(enc->Commit());
        if (!ok) r.error = "the PNG could not be written";
    }
    release(fe); release(enc); release(ost); release(sc); release(clip); release(conv); release(fr); release(dec); release(st); release(wic);
    if (!ok) { DeleteFileW(long_path_w(tmp).c_str()); return r; }

    // the original kept as _cover_source.<ext> (the loader skips a name starting with _), unless it is that file already
    const std::wstring src_name = src.substr(src.find_last_of(L"\\/") + 1);
    std::wstring ext = ext_of(src_name);
    if (ext.empty()) ext = L".png";
    if (lower_w(stem_of(src_name)) != L"_cover_source") {
        const std::wstring keep = dir + L"\\_cover_source" + ext, keep_tmp = dir + L"\\.sf6sorter_source" + ext;
        HANDLE hf = CreateFileW(long_path_w(keep_tmp).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD n = 0;
        const bool kept = hf != INVALID_HANDLE_VALUE && WriteFile(hf, raw.data(), (DWORD)raw.size(), &n, nullptr) && n == raw.size();
        if (hf != INVALID_HANDLE_VALUE) CloseHandle(hf);
        if (kept) {
            for (auto& e : list_dir(dir))   // an older original of another kind goes
                if (!e.dir && lower_w(stem_of(e.name)) == L"_cover_source" && _wcsicmp(e.name.c_str(), (L"_cover_source" + ext).c_str()) != 0)
                    DeleteFileW(long_path_w(dir + L"\\" + e.name).c_str());
            MoveFileExW(long_path_w(keep_tmp).c_str(), long_path_w(keep).c_str(), MOVEFILE_REPLACE_EXISTING);
        } else {
            DeleteFileW(long_path_w(keep_tmp).c_str());
        }
    }
    if (!MoveFileExW(long_path_w(tmp).c_str(), long_path_w(dir + L"\\cover.png").c_str(), MOVEFILE_REPLACE_EXISTING)) {
        r.error = win_error(GetLastError());
        DeleteFileW(long_path_w(tmp).c_str());
        return r;
    }
    char ini[160];
    const int n = snprintf(ini, sizeof ini, "; the zone of _cover_source the Mod Sorter's crop kept as cover.png\r\nx=%d\r\ny=%d\r\nside=%d\r\n", x, y, side);
    HANDLE hi = CreateFileW(long_path_w(dir + L"\\_cover_crop.ini").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hi != INVALID_HANDLE_VALUE) { DWORD wn = 0; WriteFile(hi, ini, (DWORD)n, &wn, nullptr); CloseHandle(hi); }
    r.ok = true;
    r.side = out_side;
    return r;
}
