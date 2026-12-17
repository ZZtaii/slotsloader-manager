#include "mod_remove.hpp"

#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <cwctype>
#include <vector>

#include "keep_pak.hpp"
#include "sorter.hpp"

namespace {

const wchar_t* kHold = L"SF6_Manager_removed";

std::wstring holding_dir(const std::wstring& game_dir) { return game_dir + L"\\" + kHold; }

bool exists(const std::wstring& p) { return GetFileAttributesW(long_path_w(p).c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring base_name(const std::wstring& p) {
    const size_t k = p.find_last_of(L'\\');
    return k == std::wstring::npos ? p : p.substr(k + 1);
}
std::wstring parent_of(const std::wstring& p) {
    const size_t k = p.find_last_of(L'\\');
    return k == std::wstring::npos ? std::wstring() : p.substr(0, k);
}

// Several levels of folders created when missing (a character's folder that went away meanwhile)
void make_dirs(const std::wstring& d) {
    if (d.size() < 3 || exists(d)) return;
    make_dirs(parent_of(d));
    CreateDirectoryW(long_path_w(d).c_str(), nullptr);
}

// An empty folder removed, and its parent when that is empty too, up to (not including) stop
void prune(std::wstring d, const std::wstring& stop) {
    while (d.size() > stop.size() && _wcsicmp(d.c_str(), stop.c_str()) != 0 && RemoveDirectoryW(long_path_w(d).c_str())) d = parent_of(d);
}

// The Recycle Bin (or SF6_MANAGER_FAKE_BIN): the paths that are there now gone from where they were
std::vector<std::wstring> recycle_paths(void* hwnd, const std::vector<std::wstring>& paths) {
    std::vector<std::wstring> gone;
    wchar_t fake[MAX_PATH * 2] = {};
    const DWORD fl = GetEnvironmentVariableW(L"SF6_MANAGER_FAKE_BIN", fake, (DWORD)std::size(fake));
    if (fl > 0 && fl < std::size(fake)) {
        static std::atomic<int> n{0};
        CreateDirectoryW(fake, nullptr);
        for (auto& p : paths) {
            const std::wstring to = std::wstring(fake) + L"\\" + std::to_wstring(GetTickCount64()) + L"_" + std::to_wstring(++n) + L"_" + base_name(p);
            if (MoveFileExW(long_path_w(p).c_str(), long_path_w(to).c_str(), 0)) gone.push_back(p);
        }
        return gone;
    }
    std::wstring from;   // SHFileOperation's list: each path ended by a null, the list by a second one
    for (auto& p : paths) { from += p; from.push_back(L'\0'); }
    from.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.hwnd = static_cast<HWND>(hwnd);
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    // No FOF_NOCONFIRMATION, no FOF_NOERRORUI: when the Bin cannot take a mod, Windows says so and asks, as for any file
    op.fFlags = FOF_ALLOWUNDO | FOF_SILENT;
    SHFileOperationW(&op);
    for (auto& p : paths) if (!exists(p)) gone.push_back(p);
    return gone;
}

}  // namespace

std::vector<std::wstring> recycle_paths_now(void* hwnd, const std::vector<std::wstring>& paths) {
    return paths.empty() ? std::vector<std::wstring>() : recycle_paths(hwnd, paths);
}

bool mod_hold(const std::wstring& game_dir, const std::wstring& orig, HeldMod& out, std::string& why) {
    static std::atomic<int> n{0};
    const std::wstring dir = holding_dir(game_dir) + L"\\" + std::to_wstring(GetTickCount64()) + L"_" + std::to_wstring(++n);
    make_dirs(dir);
    // where it came from, for the next start's leftovers
    {
        FILE* f = nullptr;
        if (!_wfopen_s(&f, long_path_w(dir + L"\\orig.txt").c_str(), L"wb") && f) {
            const std::string u = to_utf8(orig);
            fwrite(u.data(), 1, u.size(), f);
            fclose(f);
        }
    }
    const std::wstring held = dir + L"\\" + base_name(orig);
    if (!MoveFileExW(long_path_w(orig).c_str(), long_path_w(held).c_str(), 0)) {
        why = win_error(GetLastError());
        DeleteFileW(long_path_w(dir + L"\\orig.txt").c_str());
        prune(dir, game_dir);
        return false;
    }
    out.orig = orig;
    out.held = held;
    return true;
}

bool mod_unhold(const HeldMod& h, std::string& why) {
    if (exists(h.orig)) { why = "a mod of that name is already there"; return false; }
    make_dirs(parent_of(h.orig));
    if (!MoveFileExW(long_path_w(h.held).c_str(), long_path_w(h.orig).c_str(), 0)) { why = win_error(GetLastError()); return false; }
    const std::wstring dir = parent_of(h.held);
    DeleteFileW(long_path_w(dir + L"\\orig.txt").c_str());
    prune(dir, parent_of(dir));   // the numbered folder
    RemoveDirectoryW(long_path_w(parent_of(dir)).c_str());   // the holding folder when it is empty
    return true;
}

void mods_recycle(void* hwnd, const std::wstring& game_dir, const std::vector<HeldMod>& items, std::vector<HeldMod>& kept) {
    kept.clear();
    std::vector<std::wstring> paths;
    std::vector<const HeldMod*> back;
    for (auto& h : items) {
        std::string why;
        // back to its place first: the Bin then remembers where it came from. A name taken meanwhile: from the holding folder.
        if (mod_unhold(h, why)) { paths.push_back(h.orig); back.push_back(&h); }
        else paths.push_back(h.held), back.push_back(&h);
    }
    if (paths.empty()) return;
    const std::vector<std::wstring> gone = recycle_paths(hwnd, paths);
    for (size_t k = 0; k < paths.size(); ++k) {
        bool g = false;
        for (auto& x : gone) g = g || x == paths[k];
        if (g) {   // final: its record in overdrive_installed.json goes too (an archive, or the archives under a folder)
            const std::wstring& o = back[k]->orig;
            if (o.size() > game_dir.size() + 1 && _wcsnicmp(o.c_str(), game_dir.c_str(), game_dir.size()) == 0) keep_pak_forget(game_dir, o.substr(game_dir.size() + 1));
            continue;
        }
        // not recycled: it stays where it is (installed again), never lost
        HeldMod h = *back[k];
        if (paths[k] == h.held) { std::string why; mod_unhold(h, why); }
        kept.push_back(h);
    }
    const std::wstring root = holding_dir(game_dir);
    WIN32_FIND_DATAW fd;   // the numbered folders left empty
    HANDLE f = FindFirstFileW(long_path_w(root + L"\\*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (fd.cFileName[0] == L'.' || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            const std::wstring d = root + L"\\" + fd.cFileName;
            DeleteFileW(long_path_w(d + L"\\orig.txt").c_str());
            RemoveDirectoryW(long_path_w(d).c_str());
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    RemoveDirectoryW(long_path_w(root).c_str());
}

int mods_recycle_leftovers(void* hwnd, const std::wstring& game_dir) {
    if (game_dir.empty()) return 0;
    const std::wstring root = holding_dir(game_dir);
    std::vector<std::wstring> paths;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(long_path_w(root + L"\\*").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return 0;
    do {
        if (fd.cFileName[0] == L'.' || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        const std::wstring d = root + L"\\" + fd.cFileName;
        WIN32_FIND_DATAW e;
        HANDLE g = FindFirstFileW(long_path_w(d + L"\\*").c_str(), &e);
        if (g == INVALID_HANDLE_VALUE) continue;
        do {
            if (e.cFileName[0] == L'.' || _wcsicmp(e.cFileName, L"orig.txt") == 0) continue;
            paths.push_back(d + L"\\" + e.cFileName);
        } while (FindNextFileW(g, &e));
        FindClose(g);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    int n = 0;
    if (!paths.empty()) n = (int)recycle_paths(hwnd, paths).size();
    HANDLE h2 = FindFirstFileW(long_path_w(root + L"\\*").c_str(), &fd);
    if (h2 != INVALID_HANDLE_VALUE) {
        do {
            if (fd.cFileName[0] == L'.' || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            const std::wstring d = root + L"\\" + fd.cFileName;
            DeleteFileW(long_path_w(d + L"\\orig.txt").c_str());
            RemoveDirectoryW(long_path_w(d).c_str());
        } while (FindNextFileW(h2, &fd));
        FindClose(h2);
    }
    RemoveDirectoryW(long_path_w(root).c_str());
    return n;
}

std::wstring mod_clean_name(const std::wstring& file_name) {
    std::wstring s = file_name;
    // an archive extension (and the colour packs' .user.2) is not part of the name
    static const wchar_t* const kExt[] = {L".user.2", L".zip", L".7z", L".rar", L".pak"};
    const std::wstring l = lower_w(s);
    for (const wchar_t* e : kExt) {
        const size_t k = wcslen(e);
        if (l.size() > k && l.compare(l.size() - k, k, e) == 0) { s.resize(s.size() - k); break; }
    }
    // Another download name: "<name> <mod id> <version> <date>T<time>Z <code>" (spaces): from the mod id on is the download's own
    {
        std::vector<std::wstring> w;
        for (size_t k = 0; k <= s.size();) {
            const size_t e = s.find(L' ', k);
            w.push_back(s.substr(k, e == std::wstring::npos ? std::wstring::npos : e - k));
            if (e == std::wstring::npos) break;
            k = e + 1;
        }
        auto digits = [](const std::wstring& x) { if (x.empty()) return false; for (wchar_t ch : x) if (!iswdigit(ch)) return false; return true; };
        for (size_t t = 3; t < w.size(); ++t) {
            const std::wstring& d = w[t];
            const bool iso = d.size() >= 12 && iswdigit(d[0]) && iswdigit(d[3]) && d[4] == L'-' && d.find(L'T') != std::wstring::npos && d.back() == L'Z';
            if (iso && digits(w[t - 1]) && digits(w[t - 2])) {
                std::wstring r;
                for (size_t k = 0; k + 2 < t; ++k) r += (k ? L" " : L"") + w[k];
                if (!r.empty()) s = r;
                break;
            }
        }
    }
    // Nexus Mods' tail "-<mod id>-<version parts>-<unix time>": two or more "-digits" groups at the end, the last one a time
    // (10 digits) or three groups and more
    size_t end = s.size(), groups = 0, last_len = 0, first_len = 0;
    for (;;) {
        size_t d = end;
        while (d > 0 && iswdigit(s[d - 1])) --d;
        if (d == end || d == 0 || s[d - 1] != L'-') break;
        if (!groups) last_len = end - d;
        first_len = end - d;
        ++groups;
        end = d - 1;
    }
    (void)first_len;
    if (groups >= 2 && (last_len >= 9 || groups >= 3) && end > 0) s.resize(end);
    while (!s.empty() && (s.back() == L' ' || s.back() == L'-' || s.back() == L'_')) s.pop_back();
    return s.empty() ? file_name : s;
}
