// See keep_pak.hpp. Compiled with the suite's updater (C++20, nlohmann).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <mutex>

#include "../../common/file_sha256.hpp"
#include "../../common/hollow_file.hpp"
#include "keep_pak.hpp"
#include "mod_remove.hpp"
#include "nlohmann/json.hpp"
#include "pictures.hpp"
#include "sorter.hpp"

namespace {

struct Rec { std::string path, sha256; uint64_t size = 0, mtime = 0; };

std::mutex g_mu;   // the placing thread and the window's thread both write the list

std::string slash_rel(std::wstring rel) {   // "reframework\costume_mods\..." -> "costume_mods/..."
    for (auto& c : rel) if (c == L'\\') c = L'/';
    std::string s = to_utf8(rel);
    std::string l = s;
    for (auto& c : l) c = (char)tolower((unsigned char)c);
    if (l.compare(0, 12, "reframework/") == 0) s = s.substr(12);
    return s;
}

bool read_all(const std::wstring& p, std::string& out) {
    FILE* f = _wfopen(long_path_w(p).c_str(), L"rb");
    if (!f) return false;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

std::vector<Rec> load(const std::wstring& game_dir) {
    std::vector<Rec> v;
    std::string t;
    if (!read_all(game_dir + L"\\" + kInstalledJsonRel, t)) return v;
    auto j = nlohmann::json::parse(t, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("archives") || !j["archives"].is_array()) return v;
    for (auto& e : j["archives"]) {
        if (!e.is_object() || !e.contains("path") || !e["path"].is_string()) continue;
        Rec r;
        r.path = e["path"].get<std::string>();
        if (e.contains("size") && e["size"].is_number_unsigned()) r.size = e["size"].get<uint64_t>();
        if (e.contains("mtime") && e["mtime"].is_string()) r.mtime = strtoull(e["mtime"].get<std::string>().c_str(), nullptr, 10);
        else if (e.contains("mtime") && e["mtime"].is_number_unsigned()) r.mtime = e["mtime"].get<uint64_t>();
        if (e.contains("sha256") && e["sha256"].is_string()) r.sha256 = e["sha256"].get<std::string>();
        if (r.sha256.size() != 64) continue;
        v.push_back(std::move(r));
    }
    return v;
}

void save(const std::wstring& game_dir, const std::vector<Rec>& v) {
    const std::wstring file = game_dir + L"\\" + kInstalledJsonRel;
    const std::wstring dir = file.substr(0, file.find_last_of(L'\\'));
    for (size_t i = game_dir.size() + 1; i <= dir.size(); ++i)
        if (i == dir.size() || dir[i] == L'\\') CreateDirectoryW(long_path_w(dir.substr(0, i)).c_str(), nullptr);
    std::string out = "{\"version\":1,\"archives\":[";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += ",";
        out += "{\"path\":" + nlohmann::json(v[i].path).dump() + ",\"size\":" + std::to_string(v[i].size) + ",\"mtime\":\"" +
               std::to_string(v[i].mtime) + "\",\"sha256\":\"" + v[i].sha256 + "\"}";
    }
    out += "]}";
    const std::wstring tmp = file + L".tmp";
    FILE* f = _wfopen(long_path_w(tmp).c_str(), L"wb");
    if (!f) return;
    const bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    if (!ok || !MoveFileExW(long_path_w(tmp).c_str(), long_path_w(file).c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(long_path_w(tmp).c_str());
}

std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }

bool is_costume_archive(const std::string& rel) {
    const std::string l = lower(rel);
    if (l.compare(0, 13, "costume_mods/") != 0 && l.compare(0, 18, "costume_mods_nsfw/") != 0) return false;
    for (const char* ext : {".zip", ".7z", ".rar"}) {
        const size_t n = strlen(ext);
        if (l.size() > n && l.compare(l.size() - n, n, ext) == 0) return true;
    }
    return false;
}

// Records game_dir\<rel> (unlocked, setting not looked at): true when its line is in the list afterwards
bool record_one(std::vector<Rec>& v, const std::wstring& game_dir, const std::wstring& rel, const std::string& p) {
    const std::wstring full = game_dir + L"\\" + rel;
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(long_path_w(full).c_str(), GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    Rec r;
    r.path = p;
    r.size = (uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
    r.mtime = (uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime;
    r.sha256 = file_sha256::hex(long_path_w(full).c_str());
    if (r.sha256.size() != 64) return false;
    v.push_back(std::move(r));
    return true;
}

// The archives of one folder tree: sub-folders searched, ".cache" and any folder that is a mod itself (a natives tree, a
// modinfo.ini, a .pak) left alone: a person's own folders are never emptied
void collect_archives(const std::wstring& dir, const std::wstring& rel, int depth, std::vector<std::wstring>& out) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    std::vector<std::wstring> subs, archives;
    bool is_mod = false;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        const std::wstring l = lower_w(n);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (l == L"natives") is_mod = true;
            else if (!n.empty() && n[0] != L'.') subs.push_back(n);
        } else if (l == L"modinfo.ini" || (l.size() > 4 && l.compare(l.size() - 4, 4, L".pak") == 0)) {
            is_mod = true;
        } else if (is_costume_archive("costume_mods/" + to_utf8(n))) {
            archives.push_back(n);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (is_mod) return;
    for (auto& a : archives) out.push_back(rel + L"\\" + a);
    if (depth >= 6) return;
    for (auto& d : subs) collect_archives(dir + L"\\" + d, rel + L"\\" + d, depth + 1, out);
}

}  // namespace

int keep_pak_existing(const std::wstring& game_dir, bool record) {
    if (game_dir.empty()) return 0;
    std::lock_guard<std::mutex> lock(g_mu);
    std::vector<Rec> v = load(game_dir);
    std::vector<std::wstring> found;
    for (const wchar_t* top : {L"costume_mods", L"costume_mods_nsfw"})
        collect_archives(game_dir + L"\\reframework\\" + top, std::wstring(L"reframework\\") + top, 0, found);
    int n = 0;
    bool changed = false;
    for (auto& rel : found) {
        const std::string p = slash_rel(rel);
        const std::string lp = lower(p);
        bool known = false;
        for (auto& r : v) if (lower(r.path) == lp) { known = true; break; }
        if (known) continue;
        const std::wstring full = game_dir + L"\\" + rel;
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        if (!GetFileAttributesExW(long_path_w(full).c_str(), GetFileExInfoStandard, &fa)) continue;
        if ((uint64_t(fa.nFileSizeHigh) << 32 | fa.nFileSizeLow) < hollow::kMinSize) continue;
        if (hollow::is_sparse(long_path_w(full)) || hollow::tail_is_zero(long_path_w(full))) continue;   // already emptied: its bytes are gone
        if (!record) { n++; continue; }
        if (record_one(v, game_dir, rel, p)) { n++; changed = true; }
    }
    if (changed) save(game_dir, v);
    return n;
}

bool keep_pak_enabled() { return settings_value(kKeepPakSetting) != "0"; }
void keep_pak_set(bool on) { save_settings_value(kKeepPakSetting, on ? "1" : "0"); }

void keep_pak_installed(const std::wstring& game_dir, const std::wstring& rel) {
    if (game_dir.empty()) return;
    const std::string p = slash_rel(rel);
    if (!is_costume_archive(p)) return;
    std::lock_guard<std::mutex> lock(g_mu);
    std::vector<Rec> v = load(game_dir);
    const std::string lp = lower(p);
    bool had = false;
    for (size_t i = v.size(); i-- > 0;) if (lower(v[i].path) == lp) { v.erase(v.begin() + i); had = true; }
    if (keep_pak_enabled()) {
        if (record_one(v, game_dir, rel, p)) save(game_dir, v);
        else if (had) save(game_dir, v);
    } else if (had) {
        save(game_dir, v);
    }
}

void keep_pak_forget(const std::wstring& game_dir, const std::wstring& rel) {
    if (game_dir.empty()) return;
    const std::string lp = lower(slash_rel(rel));
    std::lock_guard<std::mutex> lock(g_mu);
    std::vector<Rec> v = load(game_dir);
    bool changed = false;
    for (size_t i = v.size(); i-- > 0;) {
        const std::string l = lower(v[i].path);
        if (l == lp || (l.size() > lp.size() && l.compare(0, lp.size(), lp) == 0 && l[lp.size()] == '/')) { v.erase(v.begin() + i); changed = true; }
    }
    if (changed) save(game_dir, v);
}

void keep_pak_renamed(const std::wstring& game_dir, const std::wstring& from_rel, const std::wstring& to_rel) {
    if (game_dir.empty()) return;
    const std::string lf = lower(slash_rel(from_rel)), to = slash_rel(to_rel);
    std::lock_guard<std::mutex> lock(g_mu);
    std::vector<Rec> v = load(game_dir);
    bool changed = false;
    for (auto& r : v) if (lower(r.path) == lf) { r.path = to; changed = true; }
    if (changed) save(game_dir, v);
}

bool keep_pak_is_hollow(const std::wstring& game_dir_in, const std::wstring& path) {
    std::wstring game_dir = game_dir_in;
    if (game_dir.empty()) {   // a full path: the game folder is what is before reframework/costume_mods
        const std::wstring l = lower_w(path);
        const size_t k = l.find(L"\\reframework\\costume_mods");
        if (k == std::wstring::npos) return false;
        game_dir = path.substr(0, k);
    }
    if (game_dir.empty()) return false;
    std::string t;
    if (!read_all(game_dir + L"\\" + kHollowListRel, t)) return false;
    std::wstring rel = path;
    const std::wstring pre = game_dir + L"\\";
    if (rel.size() > pre.size() && _wcsnicmp(rel.c_str(), pre.c_str(), pre.size()) == 0) rel = rel.substr(pre.size());
    const std::string key = lower(slash_rel(rel));
    if (key.compare(0, 12, "costume_mods") != 0) return false;
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(long_path_w(game_dir + L"\\reframework\\" + from_utf8(key)).c_str(), GetFileExInfoStandard, &fa)) return false;
    const uint64_t size = (uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
    const uint64_t mt = (uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime;
    size_t at = 0;
    while (at < t.size()) {
        size_t e = t.find('\n', at);
        if (e == std::string::npos) e = t.size();
        std::string ln = t.substr(at, e - at);
        at = e + 1;
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
        const size_t b1 = ln.rfind('|'), b2 = b1 == std::string::npos || b1 == 0 ? std::string::npos : ln.rfind('|', b1 - 1);
        if (b2 == std::string::npos) continue;
        std::string p = ln.substr(0, b2);
        for (auto& c : p) if (c == '\\') c = '/';
        if (lower(p) != key) continue;
        // the list names the file, and the file's bytes say it is emptied (a reinstalled copy with the same size and date is whole)
        if (strtoull(ln.c_str() + b2 + 1, nullptr, 10) == size && strtoull(ln.c_str() + b1 + 1, nullptr, 10) == mt)
            return hollow::tail_is_zero(long_path_w(game_dir + L"\\reframework\\" + from_utf8(key)));
    }
    return false;
}

std::vector<NeedsReinstall> keep_pak_needs_reinstall(const std::wstring& game_dir) {
    std::vector<NeedsReinstall> out;
    std::string t;
    if (game_dir.empty() || !read_all(game_dir + L"\\" + kNeedsReinstallJsonRel, t)) return out;
    auto j = nlohmann::json::parse(t, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("mods") || !j["mods"].is_array()) return out;
    for (auto& e : j["mods"]) {
        if (!e.is_object() || !e.contains("archive") || !e["archive"].is_string()) continue;
        NeedsReinstall n;
        std::string a = e["archive"].get<std::string>();
        for (auto& c : a) if (c == '\\') c = '/';
        n.archive_lc = lower(a);
        n.archive = a;
        if (e.contains("mod") && e["mod"].is_string()) n.mod = e["mod"].get<std::string>();
        if (e.contains("name") && e["name"].is_string()) n.name = e["name"].get<std::string>();
        // a file of an older loader (v1.69.0 to v1.73.3) has no "gone": it listed only the mods it left out, each gone unless its
        // reason is a read that failed (its bytes are still in the pak); the loader writes it again at its next start
        if (e.contains("gone")) n.gone = e["gone"].is_boolean() && e["gone"].get<bool>();
        else n.gone = !(e.contains("why") && e["why"].is_string() && e["why"].get<std::string>() == "its files could not be read");
        out.push_back(std::move(n));
    }
    return out;
}

std::string keep_pak_lost_name(const NeedsReinstall& n) {
    if (!n.name.empty()) return n.name;
    std::string m = n.mod;
    if (m.empty()) m = n.archive.substr(n.archive.find_last_of('/') + 1);
    return to_utf8(mod_clean_name(from_utf8(m)));
}

std::string keep_pak_recorded_sha(const std::wstring& game_dir, const std::string& archive) {
    std::string a = archive;
    for (auto& c : a) if (c == '\\') c = '/';
    const std::string la = lower(a);
    std::lock_guard<std::mutex> lock(g_mu);
    for (auto& r : load(game_dir)) if (lower(r.path) == la) return r.sha256;
    return std::string();
}

LostVerdict keep_pak_lost_check(const std::wstring& game_dir, const std::string& archive, const std::wstring& src, std::string* sha_out) {
    const std::string have = file_sha256::hex(long_path_w(src).c_str());
    if (sha_out) *sha_out = have;
    const std::string rec = keep_pak_recorded_sha(game_dir, archive);
    if (rec.size() != 64 || have.size() != 64) return LostVerdict::Unknown;
    return lower(rec) == lower(have) ? LostVerdict::Same : LostVerdict::Differs;
}

bool keep_pak_lost_place(const std::wstring& game_dir, const std::string& archive_in, const std::wstring& src, std::string& why) {
    std::string archive = archive_in;
    for (auto& c : archive) if (c == '\\') c = '/';
    if (game_dir.empty() || !is_costume_archive(archive) || archive.find("..") != std::string::npos || archive.find(':') != std::string::npos) {
        why = "not a costume_mods archive path";
        return false;
    }
    std::wstring rel = L"reframework\\" + from_utf8(archive);
    for (auto& c : rel) if (c == L'/') c = L'\\';
    const std::wstring dest = game_dir + L"\\" + rel;
    const std::wstring dir = dest.substr(0, dest.find_last_of(L'\\'));
    for (size_t i = game_dir.size() + 1; i <= dir.size(); ++i)
        if (i == dir.size() || dir[i] == L'\\') CreateDirectoryW(long_path_w(dir.substr(0, i)).c_str(), nullptr);
    const std::wstring tmp = dest + L".reinstall.tmp";
    DeleteFileW(long_path_w(tmp).c_str());
    if (!CopyFileW(long_path_w(src).c_str(), long_path_w(tmp).c_str(), FALSE)) {
        why = win_error(GetLastError());
        return false;
    }
    SetFileAttributesW(long_path_w(dest).c_str(), FILE_ATTRIBUTE_NORMAL);   // the emptied file may be read-only / sparse: replaced as a whole
    if (!MoveFileExW(long_path_w(tmp).c_str(), long_path_w(dest).c_str(), MOVEFILE_REPLACE_EXISTING)) {
        why = win_error(GetLastError());
        DeleteFileW(long_path_w(tmp).c_str());
        return false;
    }
    keep_pak_installed(game_dir, rel);   // path, size, mtime and sha256 of the file now in place
    pictures_make_now(dest);              // its pictures, before the build empties it again (pictures.hpp)
    return true;
}
