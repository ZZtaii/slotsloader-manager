// SF6_ModSorter -- the crash report (see crash_report.hpp): tools/crash_report/SF6_CrashReport.bat's PowerShell, line by line,
// in C++. Kept the same on purpose: what a player's zip holds does not depend on which of the two made it, except the Slots Loader's state (crash_loader_state), which only this one writes.

#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <dxgi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <regex>

#include "../../updater/src/update_pe.hpp"   // whose amd_ags_x64.dll
#include "../../common/net_guard.hpp"   // https only, the token to the configured server's host only
#include "crash_report.hpp"
#include "miniz.h"
#include "sorter.hpp"

#pragma comment(lib, "version.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "winhttp.lib")

namespace {

bool read_bytes(const std::wstring& p, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(long_path_w(p).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart < (1ll << 31);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        size_t got = 0;
        while (ok && got < out.size()) {
            DWORD n = 0;
            ok = ReadFile(h, &out[got], (DWORD)std::min<size_t>(out.size() - got, 1u << 24), &n, nullptr) && n > 0;
            got += n;
        }
    }
    CloseHandle(h);
    return ok;
}
// Get-Content -Raw -Encoding UTF8: the text without its byte order mark
std::string text_of(const std::wstring& p) {
    std::string s;
    read_bytes(p, s);
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
    return s;
}
std::vector<std::string> split_lines(const std::string& s) {   // on \n, a \r before it dropped (PowerShell's -split "`r?`n")
    std::vector<std::string> v;
    size_t at = 0;
    for (;;) {
        const size_t e = s.find('\n', at);
        std::string l = s.substr(at, e == std::string::npos ? std::string::npos : e - at);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        v.push_back(l);
        if (e == std::string::npos) break;
        at = e + 1;
    }
    return v;
}
std::string join(const std::vector<std::string>& v, const char* sep) {
    std::string o;
    for (size_t i = 0; i < v.size(); ++i) o += (i ? sep : "") + v[i];
    return o;
}
// Get-Content -Tail n, joined with CRLF
std::string tail(const std::wstring& p, size_t n, bool& found) {
    found = GetFileAttributesW(long_path_w(p).c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!found) return {};
    std::vector<std::string> l = split_lines(text_of(p));
    if (!l.empty() && l.back().empty()) l.pop_back();   // a last line break makes no line
    if (l.size() > n) l.erase(l.begin(), l.end() - n);
    return join(l, "\r\n");
}

bool file_info(const std::wstring& p, WIN32_FILE_ATTRIBUTE_DATA& fa) {
    return GetFileAttributesExW(long_path_w(p).c_str(), GetFileExInfoStandard, &fa) && !(fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
}
std::string local_time(const FILETIME& ft, const char* fmt) {   // fmt: 'M' minutes, 'S' seconds
    FILETIME lt;
    SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &lt);
    FileTimeToSystemTime(&lt, &st);
    char b[40];
    if (*fmt == 'S') snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    else snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return b;
}
std::string now_text(bool stamp) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char b[40];
    if (stamp) snprintf(b, sizeof b, "%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    else snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}
uint64_t size_of(const WIN32_FILE_ATTRIBUTE_DATA& fa) { return (uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow; }

std::string sha12(const std::wstring& p) {   // the start of the SHA-256, lower case
    std::string data;
    if (!read_bytes(p, data)) return "?";
    BCRYPT_ALG_HANDLE alg = nullptr;
    UCHAR h[32];
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
              BCryptHash(alg, nullptr, 0, (PUCHAR)data.data(), (ULONG)data.size(), h, 32) == 0;
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return "?";
    char b[13];
    for (int i = 0; i < 6; ++i) snprintf(b + i * 2, 3, "%02x", h[i]);
    return b;
}
std::string file_version(const std::wstring& p) {   // VersionInfo.FileVersion: the string of the version resource
    DWORD dummy = 0;
    const DWORD n = GetFileVersionInfoSizeW(p.c_str(), &dummy);
    if (!n) return {};
    std::vector<uint8_t> buf(n);
    if (!GetFileVersionInfoW(p.c_str(), 0, n, buf.data())) return {};
    struct Tr { WORD lang, cp; }* tr = nullptr;
    UINT len = 0;
    if (VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &len) && len >= sizeof(Tr)) {
        wchar_t key[64];
        swprintf(key, 64, L"\\StringFileInfo\\%04x%04x\\FileVersion", tr->lang, tr->cp);
        wchar_t* v = nullptr;
        if (VerQueryValueW(buf.data(), key, (void**)&v, &len) && v && len) return to_utf8(std::wstring(v, wcsnlen(v, len)));
    }
    return {};
}

std::vector<std::pair<std::wstring, WIN32_FIND_DATAW>> list(const std::wstring& pattern, bool dirs) {
    std::vector<std::pair<std::wstring, WIN32_FIND_DATAW>> v;
    const std::wstring dir = pattern.substr(0, pattern.find_last_of(L'\\'));
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        if (((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) != dirs) continue;
        v.push_back({dir + L"\\" + fd.cFileName, fd});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    // the order Get-ChildItem gives on NTFS: the names in upper case, compared code by code
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return CompareStringOrdinal(a.second.cFileName, -1, b.second.cFileName, -1, TRUE) == CSTR_LESS_THAN; });
    return v;
}

std::string reg_sz(HKEY root, const wchar_t* key, const wchar_t* value) {
    wchar_t buf[512];
    DWORD size = sizeof buf;
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return {};
    std::string s = to_utf8(buf);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    return s;
}
std::string windows_text() {   // Win32_OperatingSystem: "<Caption> build <BuildNumber>"
    const wchar_t* k = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::string name = reg_sz(HKEY_LOCAL_MACHINE, k, L"ProductName"), build = reg_sz(HKEY_LOCAL_MACHINE, k, L"CurrentBuildNumber");
    if (name.empty()) return "?";
    if (atoi(build.c_str()) >= 22000) { const size_t p = name.find("Windows 10"); if (p != std::string::npos) name.replace(p, 10, "Windows 11"); }
    return "Microsoft " + name + " build " + build;
}
std::string gpu_text() {   // Win32_VideoController: "<name> (driver <version>)", "; " between them
    IDXGIFactory1* f = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f)) || !f) return "?";
    std::vector<std::string> out;
    IDXGIAdapter1* ad = nullptr;
    for (UINT i = 0; f->EnumAdapters1(i, &ad) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d{};
        ad->GetDesc1(&d);
        if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            LARGE_INTEGER v{};
            std::string s = to_utf8(d.Description);
            if (SUCCEEDED(ad->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v))) {
                char b[64];
                snprintf(b, sizeof b, " (driver %u.%u.%u.%u)", HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart));
                s += b;
            }
            if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
        }
        ad->Release();
    }
    f->Release();
    return out.empty() ? "?" : join(out, "; ");
}
std::string memory_text() {
    MEMORYSTATUSEX m{sizeof m};
    if (!GlobalMemoryStatusEx(&m)) return "?";
    char b[64];
    snprintf(b, sizeof b, "%.1f GB, %.1f GB free", m.ullTotalPhys / 1073741824.0, m.ullAvailPhys / 1073741824.0);
    return b;
}

std::string pad(std::string s, int w, bool left) {
    if ((int)s.size() >= w) return s;
    return left ? s + std::string(w - s.size(), ' ') : std::string(w - s.size(), ' ') + s;
}

std::string env_utf8(const wchar_t* n) {
    wchar_t b[512];
    const DWORD k = GetEnvironmentVariableW(n, b, 512);
    return k && k < 512 ? to_utf8(std::wstring(b, k)) : std::string();
}

char lower_ascii(char c) { return (c >= 'A' && c <= 'Z') ? char(c + 32) : c; }

std::wstring desktop_dir() {
    PWSTR p = nullptr;
    std::wstring d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &p)) && p) d = p;
    if (p) CoTaskMemFree(p);
    return d;
}

}  // namespace

// The .bat's Clean: C:\Users\<name> -> C:\Users\USER, the user's and the PC's names (3 letters or more, any case) -> USER,
// a SteamID (7656119 and 10 digits) -> <id>
std::string crash_clean(const std::string& in) {
    std::string s;
    s.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        // [A-Z]:[\\/]+Users[\\/]+
        size_t j = i;
        bool m = j + 2 < in.size() && isalpha((unsigned char)in[j]) && in[j + 1] == ':';
        if (m) {
            j += 2;
            size_t k = j;
            while (k < in.size() && (in[k] == '\\' || in[k] == '/')) ++k;
            m = k > j && k + 5 <= in.size() && _strnicmp(in.c_str() + k, "users", 5) == 0;
            if (m) {
                j = k + 5;
                k = j;
                while (k < in.size() && (in[k] == '\\' || in[k] == '/')) ++k;
                m = k > j;
                j = k;
            }
            if (m) {
                size_t e = j;
                while (e < in.size() && !strchr("\\/\r\n\"<>|:*?", in[e])) ++e;
                m = e > j;
                if (m) { s.append(in, i, j - i); s += "USER"; i = e; continue; }
            }
        }
        s += in[i++];
    }
    for (const std::string& n : {env_utf8(L"USERNAME"), env_utf8(L"COMPUTERNAME")}) {
        if (n.size() < 3) continue;
        std::string o;
        for (size_t i = 0; i < s.size();) {
            bool eq = i + n.size() <= s.size();
            for (size_t k = 0; eq && k < n.size(); ++k) eq = lower_ascii(s[i + k]) == lower_ascii(n[k]);
            if (eq) { o += "USER"; i += n.size(); } else o += s[i++];
        }
        s.swap(o);
    }
    std::string o;
    for (size_t i = 0; i < s.size();) {
        bool id = i + 17 <= s.size() && s.compare(i, 7, "7656119") == 0;
        for (size_t k = 7; id && k < 17; ++k) id = isdigit((unsigned char)s[i + k]) != 0;
        if (id) { o += "<id>"; i += 17; } else o += s[i++];
    }
    return o;
}

// ---- Steam's own crash at the game's exit (crash_report.hpp) ----
namespace {
template <class T> bool peek(const std::string& b, uint64_t at, T& v) {
    if (at > b.size() || b.size() - at < sizeof(T)) return false;
    memcpy(&v, b.data() + at, sizeof(T));
    return true;
}
// Where an exported function starts and the next export begins (RVAs), and the file's time stamp, from a DLL's bytes on disk
bool export_range(const std::string& f, const char* name, uint32_t& lo, uint32_t& hi, uint32_t& stamp) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if (!peek(f, 0, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || !peek(f, (uint32_t)dos.e_lfanew, nt) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    stamp = nt.FileHeader.TimeDateStamp;
    const uint64_t sections = (uint64_t)dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    auto at = [&](uint32_t rva) -> uint64_t {   // an RVA's place in the file; past the end: not found
        for (uint32_t i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
            IMAGE_SECTION_HEADER s;
            if (!peek(f, sections + i * sizeof s, s)) break;
            if (rva >= s.VirtualAddress && rva - s.VirtualAddress < s.SizeOfRawData) return (uint64_t)s.PointerToRawData + (rva - s.VirtualAddress);
        }
        return f.size();
    };
    IMAGE_EXPORT_DIRECTORY ex;
    if (!peek(f, at(nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress), ex) || ex.NumberOfNames > 65536 ||
        ex.NumberOfFunctions > 65536) return false;
    const uint64_t names = at(ex.AddressOfNames), ords = at(ex.AddressOfNameOrdinals), funcs = at(ex.AddressOfFunctions);
    const size_t len = strlen(name) + 1;
    lo = 0;
    for (uint32_t i = 0; i < ex.NumberOfNames && !lo; ++i) {
        uint32_t n = 0;
        uint16_t o = 0;
        if (!peek(f, names + i * 4ull, n) || !peek(f, ords + i * 2ull, o)) return false;
        const uint64_t p = at(n);
        if (p < f.size() && f.size() - p >= len && memcmp(f.data() + p, name, len) == 0 && !peek(f, funcs + o * 4ull, lo)) return false;
    }
    if (!lo) return false;
    hi = UINT32_MAX;
    for (uint32_t i = 0; i < ex.NumberOfFunctions; ++i) {
        uint32_t v = 0;
        if (!peek(f, funcs + i * 4ull, v)) return false;
        if (v > lo && v < hi) hi = v;
    }
    return hi != UINT32_MAX;
}
}  // namespace

bool crash_at_steam_exit(const std::string& d, const std::string& steam_api) {
    // the few parts of a minidump used here, by their offsets (minidumpapiset.h: packed on 4 bytes)
    uint32_t magic = 0, streams = 0, dir = 0;
    if (!peek(d, 0, magic) || magic != 0x504D444D || !peek(d, 8, streams) || !peek(d, 12, dir) || streams > 256) return false;
    uint32_t threads = 0, modules = 0, exception = 0;
    for (uint32_t i = 0; i < streams; ++i) {
        uint32_t type = 0, rva = 0;
        if (!peek(d, dir + i * 12ull, type) || !peek(d, dir + i * 12ull + 8, rva)) return false;
        if (type == 3) threads = rva;
        else if (type == 4) modules = rva;
        else if (type == 6) exception = rva;
    }
    uint32_t crashed = 0, ex_ctx = 0, n = 0;
    uint64_t where = 0, ex_rsp = 0;
    if (!threads || !modules || !exception || !peek(d, exception, crashed) || !peek(d, exception + 24ull, where) ||
        !peek(d, exception + 164ull, ex_ctx) || !peek(d, ex_ctx + 0x98ull, ex_rsp)) return false;

    struct Range { uint64_t lo, hi; };
    std::vector<Range> plugins;
    Range client{}, api{};
    uint32_t api_stamp = 0;
    if (!peek(d, modules, n) || n > 8192) return false;
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t m = modules + 4ull + i * 108ull;
        uint64_t base = 0;
        uint32_t size = 0, stamp = 0, name = 0, bytes = 0;
        if (!peek(d, m, base) || !peek(d, m + 8, size) || !peek(d, m + 16, stamp) || !peek(d, m + 20, name) || !peek(d, name, bytes) ||
            bytes > 65534 || (uint64_t)name + 4 + bytes > d.size()) return false;
        std::string path;   // its ASCII letters are enough: lower case
        for (uint32_t k = 0; k + 1 < bytes; k += 2) {
            const unsigned char c = (unsigned char)d[name + 4 + k];
            path += d[name + 5 + k] || c > 126 ? '?' : lower_ascii((char)c);
        }
        const Range r{base, base + size};
        const std::string file = path.substr(path.find_last_of('\\') + 1);
        if (file == "steamclient64.dll") client = r;
        else if (file == "steam_api64.dll") { api = r; api_stamp = stamp; }
        else if (path.find("\\reframework\\plugins\\") != std::string::npos) plugins.push_back(r);
    }
    if (!client.hi || where < client.lo || where >= client.hi || !api.hi) return false;
    uint32_t lo = 0, hi = 0, stamp = 0;
    if (!export_range(steam_api, "SteamAPI_Shutdown", lo, hi, stamp) || stamp != api_stamp) return false;
    const Range shutdown{api.lo + lo, api.lo + hi};

    bool seen = false, closing = false;
    if (!peek(d, threads, n) || n > 8192) return false;
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t t = threads + 4ull + i * 48ull;
        uint32_t id = 0, bytes = 0, rva = 0, ctx = 0;
        uint64_t start = 0, rsp = 0;
        if (!peek(d, t, id) || !peek(d, t + 24, start) || !peek(d, t + 32, bytes) || !peek(d, t + 36, rva) || !peek(d, t + 44, ctx)) return false;
        if (id == crashed) rsp = ex_rsp;   // where it was at the crash, not in the dump's writer
        else if (!peek(d, ctx + 0x98ull, rsp)) return false;
        if (rsp < start || rsp - start >= bytes) {
            if (id == crashed) return false;
            continue;
        }
        seen = seen || id == crashed;
        for (uint64_t o = (rsp - start + 7) & ~7ull; o + 8 <= bytes; o += 8) {
            uint64_t v = 0;
            if (!peek(d, rva + o, v)) return false;
            if (id != crashed) closing = closing || (v > shutdown.lo && v < shutdown.hi);
            else for (const Range& p : plugins) if (v >= p.lo && v < p.hi) return false;
        }
    }
    return seen && closing;
}

namespace {
bool dump_at_steam_exit(const std::wstring& game, uint64_t dump_size) {
    std::string d, api;
    return dump_size < (64u << 20) && read_bytes(game + L"\\reframework_crash.dmp", d) && read_bytes(game + L"\\steam_api64.dll", api) &&
           crash_at_steam_exit(d, api);
}
}  // namespace

CrashLook crash_look(const std::wstring& game) {
    CrashLook c;
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    c.has_log = file_info(game + L"\\re2_framework_log.txt", fa);
    if (c.has_log) {
        const std::string t = text_of(game + L"\\re2_framework_log.txt");
        std::string l = t;
        for (auto& ch : l) ch = lower_ascii(ch);
        c.log_has_crash = l.find("exception occurred") != std::string::npos;
    }
    c.has_dump = file_info(game + L"\\reframework_crash.dmp", fa);
    if (c.has_dump) {
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        const uint64_t a = (uint64_t(now.dwHighDateTime) << 32) | now.dwLowDateTime,
                       b = (uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime;
        c.dump_age_h = a > b ? double(a - b) / 36e9 : 0;
        c.dump_size = size_of(fa);
        c.dump_time = local_time(fa.ftLastWriteTime, "M");
        c.steam_exit = dump_at_steam_exit(game, c.dump_size);
    }
    return c;
}

// The Slots Loader as this PC has it: Steam's file check puts the game's own amd_ags_x64.dll back over the loader, and the mods of its last
// paks then stay in the game whatever is added or removed since (a player's crash, 27/12: nothing in the report said so). Whose the DLL
// is, whether the loader was running in the crashed session (the dump's list of modules: only the loader loads amd_ags_x64_real.dll),
// the paks above the game's, how many mods each folder holds, and the loader's own lines of its last start.
std::vector<std::string> crash_loader_state(const std::wstring& game) {
    std::vector<std::string> v;
    const std::wstring data = game + L"\\reframework\\";
    for (const wchar_t* n : {L"amd_ags_x64.dll", L"amd_ags_x64_real.dll", L"amd_ags_x64_chain.dll"}) {
        const std::wstring p = game + L"\\" + n;
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        const bool there = file_info(p, fa);
        if (!there && wcscmp(n, L"amd_ags_x64_chain.dll") == 0) continue;
        const char* whose = "MISSING";
        if (there) switch (sf6up::file_ags_kind(p)) {
            case sf6up::AgsKind::Ours: whose = "the Slots Loader"; break;
            case sf6up::AgsKind::Amd: whose = "AMD's own"; break;
            default: whose = "another program's"; break;
        }
        v.push_back(to_utf8(n) + ": " + whose + (there ? ", " + std::to_string(size_of(fa)) + " bytes, " + local_time(fa.ftLastWriteTime, "M") + ", sha " + sha12(p) : std::string()));
    }
    std::string dump;
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (file_info(game + L"\\reframework_crash.dmp", fa) && size_of(fa) < (64u << 20) && read_bytes(game + L"\\reframework_crash.dmp", dump)) {
        std::string l, name;
        for (char c : dump) l += lower_ascii(c);
        for (char c : std::string("\\amd_ags_x64_real.dll")) { name += c; name += '\0'; }
        v.push_back(std::string("In the crashed session (the dump): ") + (l.find(name) != std::string::npos ? "the loader was running" : "the loader was NOT running"));
    }
    for (auto& [p, fd] : list(game + L"\\re_chunk_000.pak.patch_*", false))
        v.push_back(to_utf8(fd.cFileName) + ": " + std::to_string((uint64_t(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow) + " bytes, " + local_time(fd.ftLastWriteTime, "M"));
    std::string mods;
    for (const wchar_t* n : {L"costume_mods", L"costume_mods_nsfw", L"stage_mods", L"ui_mods", L"title_mods", L"vfx_mods", L"sound_mods", L"music_mods"}) {
        size_t k = 0;
        for (bool dirs : {false, true})
            for (auto& f : list(data + n + L"\\*", dirs)) {
                const std::wstring name = f.second.cFileName, ext = name.substr(std::min(name.size(), name.find_last_of(L'.')));
                k += dirs ? name[0] != L'.' : !_wcsicmp(ext.c_str(), L".zip") || !_wcsicmp(ext.c_str(), L".rar") || !_wcsicmp(ext.c_str(), L".7z") || !_wcsicmp(ext.c_str(), L".pak");
            }
        if (k) mods += (mods.empty() ? "" : ", ") + to_utf8(n) + " " + std::to_string(k);
    }
    v.push_back("Folders and archives in the mod folders: " + (mods.empty() ? std::string("none") : mods));
    for (const wchar_t* n : {L"SF6_CostumeLoader.log", L"SF6_StageSlots.log"})
        v.push_back(to_utf8(n) + ": " + (file_info(game + L"\\" + n, fa) ? "last written " + local_time(fa.ftLastWriteTime, "S") : std::string("none")));
    bool found = false;
    std::vector<std::string> last;                         // the costume loader's last start, its last 150 lines
    for (const std::string& l : split_lines(tail(game + L"\\SF6_CostumeLoader.log", 4000, found))) {
        if (l.find("=== SF6 Costume Slot Loader ===") != std::string::npos) last.clear();
        if (!l.empty()) last.push_back(l);
    }
    if (!last.empty()) v.push_back("The costume loader's last start (" + std::to_string(last.size()) + " lines):");
    for (size_t i = last.size() > 150 ? last.size() - 150 : 0; i < last.size(); ++i) v.push_back("  " + last[i]);
    return v;
}

// The costume module's own log (SF6_CostumeSlotsNative.dll): the outfit each screen shows, its meshes and the options changed on
// it, which the game's log does not hold (report 9fcb12e3, 01/01/2027: a crash in a fighter's cloth, the outfit unknown). It goes on
// over the game's starts; past 512 KB a start moves it to native_log.old.txt, read first when the new one is still short.
std::string crash_costume_tail(const std::wstring& game) {
    const std::wstring dir = game + L"\\reframework\\data\\SF6_CostumeSlots_data\\";
    bool found = false, old_found = false;
    std::string t = tail(dir + L"native_log.txt", 3000, found);
    if (t.size() < 30000) {
        const std::string old = tail(dir + L"native_log.old.txt", 1000, old_found);
        if (!old.empty()) t = old + "\r\n" + t;
    }
    return t;
}

CrashReport crash_make(const std::wstring& game, bool with_dump_asked, const std::wstring& out_dir) {
    CrashReport r;
    if (game.empty()) { r.error = {E_NO_GAME, {}}; return r; }
    const std::wstring dmp = game + L"\\reframework_crash.dmp", log = game + L"\\re2_framework_log.txt",
                       core = game + L"\\reframework\\data\\sf6core\\sf6core.log", stages = game + L"\\SF6_StageSlots.log";
    WIN32_FILE_ATTRIBUTE_DATA dfa{}, lfa{};
    const bool has_dmp = file_info(dmp, dfa), has_log = file_info(log, lfa);
    if (!has_log && !has_dmp) { r.error = {T_CR_NOTHING, {}}; return r; }
    const bool with_dmp = has_dmp && with_dump_asked;
    const std::string log_text = has_log ? text_of(log) : std::string();

    // the crash as the log has it: its [error] lines, and the call stack's (a function's name, then "<module> + 0x<offset>")
    const std::vector<std::string> all = split_lines(log_text);
    std::vector<std::string> crash_lines;
    static const std::regex err("\\[error\\]", std::regex::icase),
        frame("^\\s+\\S.*\\.(dll|exe) \\+ 0x[0-9a-fA-F]+\\s*$", std::regex::icase), indented("^\\s+\\S");
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string& l = all[i];
        if (std::regex_search(l, err)) crash_lines.push_back(l);
        else if (std::regex_search(l, frame)) {
            if (i > 0 && std::regex_search(all[i - 1], indented) && all[i - 1].find('[') == std::string::npos) crash_lines.push_back(all[i - 1]);
            crash_lines.push_back(l);
        }
    }
    std::string low = log_text;
    for (auto& ch : low) ch = lower_ascii(ch);
    r.log_has_crash = low.find("exception occurred") != std::string::npos;

    // the mods found: name, size, date, version, the start of the SHA-256 (which build exactly)
    std::vector<std::string> mods;
    auto files = list(game + L"\\dinput8.dll", false);
    for (auto& f : list(game + L"\\reframework\\plugins\\*.dll", false)) files.push_back(f);
    for (auto& [p, fd] : files) {
        const uint64_t sz = (uint64_t(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
        mods.push_back(pad(to_utf8(fd.cFileName), 34, true) + " " + pad(std::to_string(sz), 10, false) + " bytes  " +
                       local_time(fd.ftLastWriteTime, "M") + "  sha " + sha12(p) + "  " + file_version(p));
    }
    std::vector<std::string> lua, data;
    for (auto& f : list(game + L"\\reframework\\autorun\\*.lua", false)) lua.push_back(to_utf8(f.second.cFileName));
    for (auto& f : list(game + L"\\reframework\\data\\*", true)) data.push_back(to_utf8(f.second.cFileName));

    std::vector<std::string> rep;
    rep.push_back("SF6 crash report, made " + now_text(false));
    rep.push_back("Game folder: " + to_utf8(game));
    rep.push_back("Crash dump: " + (has_dmp ? local_time(dfa.ftLastWriteTime, "S") + ", " + std::to_string(size_of(dfa)) + " bytes, " +
                                     (with_dmp ? "in this report" : "left out by the player") : std::string("none")));
    rep.push_back("REFramework log: " + (has_log ? local_time(lfa.ftLastWriteTime, "S") + ", crash inside: " +
                                          (r.log_has_crash ? "yes" : "NO (the game was started again since)") : std::string("none")));
    rep.push_back("");
    r.windows = windows_text();
    r.cpu = reg_sz(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");
    if (r.cpu.empty()) r.cpu = "?";
    r.gpu = gpu_text();
    {
        MEMORYSTATUSEX ms{sizeof ms};
        if (GlobalMemoryStatusEx(&ms)) r.memory_gb = std::round(ms.ullTotalPhys / 1073741824.0 * 10) / 10;
    }
    rep.push_back("Windows: " + r.windows);
    rep.push_back("CPU: " + r.cpu);
    rep.push_back("GPU: " + r.gpu);
    rep.push_back("Memory: " + memory_text());
    rep.push_back("");
    rep.push_back("Mods found (" + std::to_string(mods.size()) + "):");
    for (auto& m : mods) rep.push_back("  " + m);
    rep.push_back("Lua scripts in autorun (" + std::to_string(lua.size()) + "): " + join(lua, ", "));
    rep.push_back("Data folders: " + join(data, ", "));
    rep.push_back("");
    const std::vector<std::string> loader = crash_loader_state(game);
    rep.push_back("Slots Loader:");
    for (auto& l : loader) rep.push_back("  " + l);
    rep.push_back("");
    rep.push_back("The crash, as REFramework's log has it (" + std::to_string(crash_lines.size()) + " lines):");
    for (auto& l : crash_lines) rep.push_back("  " + l);

    bool core_found = false;
    const std::string core_tail = tail(core, 4000, core_found);
    // the stage loader's log (written again at each start of the game): the stage mods, the one chosen. Without its line per VFX
    // colour slot, thousands of them
    bool stages_found = false;
    std::string stage_tail;
    for (const std::string& l : split_lines(tail(stages, 12000, stages_found)))
        if (l.find("vfx_mods:") == std::string::npos && l.find("vfx slots:") == std::string::npos) stage_tail += l + "\r\n";

    // what a send carries: the same material
    r.crash_lines = crash_lines;
    r.mods = mods;
    for (auto& [p, fd] : files) r.versions.push_back({to_utf8(fd.cFileName), sha12(p)});
    r.log_text = log_text;
    r.core_tail = core_tail;
    r.stage_tail = stage_tail;
    r.costume_tail = crash_costume_tail(game);
    r.loader_state = join(loader, "\r\n");
    r.has_dump = has_dmp;
    r.with_dump = with_dmp;
    r.steam_exit = has_dmp && dump_at_steam_exit(game, size_of(dfa));
    r.dump_path = dmp;
    const WIN32_FILE_ATTRIBUTE_DATA& ref = has_dmp ? dfa : lfa;   // the crash's identity: its dump, else the log
    r.ref_time = (uint64_t(ref.ftLastWriteTime.dwHighDateTime) << 32) | ref.ftLastWriteTime.dwLowDateTime;
    r.ref_size = size_of(ref);

    std::wstring out = out_dir.empty() ? desktop_dir() : out_dir;
    if (out.empty()) { r.error = {T_CR_FAILED, {cause("no Desktop folder")}}; return r; }
    for (size_t i = 3; i <= out.size(); ++i) if (i == out.size() || out[i] == L'\\') CreateDirectoryW(long_path_w(out.substr(0, i)).c_str(), nullptr);
    r.zip = out + L"\\SF6_CrashReport_" + from_utf8(now_text(true)) + L".zip";
    const std::wstring tmp = r.zip + L".part";

    FILE* zf = nullptr;
    if (_wfopen_s(&zf, long_path_w(tmp).c_str(), L"wb") || !zf) { r.error = {T_CR_FAILED, {win_error(GetLastError())}}; return r; }
    mz_zip_archive z{};
    bool ok = mz_zip_writer_init_cfile(&z, zf, 0) != 0;
    time_t now = time(nullptr);
    auto add_text = [&](const char* name, const std::string& text) {
        const std::string c = crash_clean(text);
        if (ok) ok = mz_zip_writer_add_mem_ex_v2(&z, name, c.data(), c.size(), nullptr, 0, MZ_DEFAULT_LEVEL, 0, 0, &now, nullptr, 0, nullptr, 0) != 0;
        if (ok) r.files.push_back(name);
    };
    add_text("report.txt", join(rep, "\r\n"));
    if (has_log) add_text("re2_framework_log.txt", log_text);
    if (core_found && !core_tail.empty()) add_text("sf6core.log", core_tail);
    if (stages_found && !stage_tail.empty()) add_text("SF6_StageSlots.log", stage_tail);
    if (!r.costume_tail.empty()) add_text("native_log.txt", r.costume_tail);
    if (ok && with_dmp) {
        FILE* df = nullptr;
        if (!_wfopen_s(&df, long_path_w(dmp).c_str(), L"rb") && df) {
            time_t ft = time_t((((uint64_t(dfa.ftLastWriteTime.dwHighDateTime) << 32) | dfa.ftLastWriteTime.dwLowDateTime) - 116444736000000000ull) / 10000000ull);
            ok = mz_zip_writer_add_cfile(&z, "reframework_crash.dmp", df, size_of(dfa), &ft, nullptr, 0, MZ_DEFAULT_LEVEL, nullptr, 0, nullptr, 0) != 0;
            fclose(df);
            if (ok) r.files.push_back("reframework_crash.dmp");
        } else ok = false;
    }
    if (ok) ok = mz_zip_writer_finalize_archive(&z) != 0;
    const std::string zerr = ok ? std::string() : mz_zip_get_error_string(mz_zip_get_last_error(&z));
    mz_zip_writer_end(&z);
    fclose(zf);
    if (!ok || !MoveFileExW(long_path_w(tmp).c_str(), long_path_w(r.zip).c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(long_path_w(tmp).c_str());
        r.error = {T_CR_FAILED, {zerr.empty() ? win_error(GetLastError()) : cause("the zip file could not be written")}};
        r.files.clear();
        return r;
    }
    WIN32_FILE_ATTRIBUTE_DATA zfa{};
    if (file_info(r.zip, zfa)) r.zip_size = size_of(zfa);
    r.ok = true;
    return r;
}

// ---------------------------------------------------------------------------------------------
// Sending: SF6_CrashReport.bat's "Send?" part, the same body to the same address with the same rules
// ---------------------------------------------------------------------------------------------

namespace {

std::string json_esc(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            case '\b': o += "\\b"; break;
            case '\f': o += "\\f"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
                else o += (char)c;
        }
    }
    return o + "\"";
}
// PowerShell's Last: the last n characters (UTF-16 units, as .NET counts them)
std::string last_chars(const std::string& s, size_t n) {
    const std::wstring w = from_utf8(s);
    return w.size() > n ? to_utf8(w.substr(w.size() - n)) : s;
}
std::string sha256_hex(const std::string& data) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    UCHAR h[32];
    std::string o;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptHash(alg, nullptr, 0, (PUCHAR)data.data(), (ULONG)data.size(), h, 32) == 0)
        for (UCHAR b : h) { char x[3]; snprintf(x, sizeof x, "%02x", b); o += x; }
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return o;
}
std::string base64(const std::string& d) {
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    size_t i = 0;
    for (; i + 2 < d.size(); i += 3) {
        const uint32_t v = (uint8_t(d[i]) << 16) | (uint8_t(d[i + 1]) << 8) | uint8_t(d[i + 2]);
        o += k[v >> 18]; o += k[(v >> 12) & 63]; o += k[(v >> 6) & 63]; o += k[v & 63];
    }
    if (i + 1 == d.size()) { const uint32_t v = uint8_t(d[i]) << 16; o += k[v >> 18]; o += k[(v >> 12) & 63]; o += "=="; }
    else if (i + 2 == d.size()) { const uint32_t v = (uint8_t(d[i]) << 16) | (uint8_t(d[i + 1]) << 8); o += k[v >> 18]; o += k[(v >> 12) & 63]; o += k[(v >> 6) & 63]; o += '='; }
    return o;
}
// Compress-Archive -LiteralPath <dump>: a zip holding reframework_crash.dmp, made in memory
bool dump_zip(const std::wstring& dmp, std::string& out) {
    FILE* df = nullptr;
    if (_wfopen_s(&df, long_path_w(dmp).c_str(), L"rb") || !df) return false;
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    GetFileAttributesExW(long_path_w(dmp).c_str(), GetFileExInfoStandard, &fa);
    time_t ft = time_t((((uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime) - 116444736000000000ull) / 10000000ull);
    mz_zip_archive z{};
    bool ok = mz_zip_writer_init_heap(&z, 0, 0) &&
              mz_zip_writer_add_cfile(&z, "reframework_crash.dmp", df, size_of(fa), &ft, nullptr, 0, MZ_DEFAULT_LEVEL, nullptr, 0, nullptr, 0);
    fclose(df);
    void* buf = nullptr;
    size_t n = 0;
    ok = ok && mz_zip_writer_finalize_heap_archive(&z, &buf, &n);
    if (ok) out.assign(static_cast<const char*>(buf), n);
    if (buf) mz_free(buf);   // the finalized archive is the caller's
    mz_zip_writer_end(&z);
    return ok;
}
std::string json_field(const std::string& j, const char* name) {   // a string field of a small JSON object
    const std::string k = std::string("\"") + name + "\"";
    size_t i = j.find(k);
    if (i == std::string::npos) return {};
    i = j.find(':', i + k.size());
    if (i == std::string::npos) return {};
    i = j.find('"', i);
    if (i == std::string::npos) return {};
    std::string v;
    for (++i; i < j.size() && j[i] != '"'; ++i) {
        if (j[i] == '\\' && i + 1 < j.size()) ++i;
        v += j[i];
    }
    return v;
}
bool json_true(const std::string& j, const char* name) {
    const std::string k = std::string("\"") + name + "\"";
    size_t i = j.find(k);
    if (i == std::string::npos) return false;
    i = j.find(':', i + k.size());
    if (i == std::string::npos) return false;
    while (++i < j.size() && (j[i] == ' ' || j[i] == '\t')) {}
    return j.compare(i, 4, "true") == 0;
}

}  // namespace

CrashSignin crash_signin(const std::wstring& game) {
    CrashSignin s;
    s.api = env_utf8(L"SF6CR_API");
    s.token = env_utf8(L"SF6CR_TOKEN");
    std::string identity_api;                       // the server the Recording Manager's token was issued by
    if (s.api.empty() || s.token.empty()) {
        const std::string j = text_of(game + L"\\reframework\\data\\SF6_Community_data\\identity.json");
        identity_api = json_field(j, "api_base");
        if (s.api.empty()) s.api = identity_api;
        if (s.token.empty()) s.token = json_field(j, "token");
    }
    // https only (plain http to this PC only). The identity's token goes to the identity's own server and no other, so an
    // SF6CR_API (or a hand-edited address) cannot receive it; a token given in SF6CR_TOKEN is the caller's own choice.
    const bool token_from_identity = env_utf8(L"SF6CR_TOKEN").empty();
    s.ok = !s.api.empty() && !s.token.empty() && sf6net::base_ok(s.api) &&
           (!token_from_identity || sf6net::credentials_ok(s.api + "/", identity_api + "/"));
    return s;
}

std::string crash_payload(const CrashReport& r, bool& dump_left_out) {
    dump_left_out = false;
    // the crash's identity: its dump's (else the log's) time and size; sending the same crash again replaces it
    const uint64_t ticks = r.ref_time + 504911232000000000ull;   // .NET's DateTime.Ticks of the UTC write time
    const std::string key = "crash:" + sha256_hex(std::to_string(ticks) + ":" + std::to_string(r.ref_size)).substr(0, 16);
    const long long crashed_at = (long long)((r.ref_time - 116444736000000000ull) / 10000000ull);
    std::string dump_state = !r.has_dump ? "none" : r.with_dump ? "sent" : "left out by the player";
    std::string dump_b64;
    if (r.with_dump) {
        std::string z;
        if (dump_zip(r.dump_path, z) && z.size() <= 450000) dump_b64 = base64(z);
        else { dump_state = "left out: its zip is over 450 KB"; dump_left_out = true; }
    }
    std::string lines;
    for (size_t i = 0; i < r.crash_lines.size(); ++i) lines += (i ? "\n" : "") + r.crash_lines[i];
    char mem[32];
    snprintf(mem, sizeof mem, "%g", r.memory_gb);
    std::string j = "{";
    j += "\"crash_key\":" + json_esc(key);
    j += ",\"crashed_at\":" + std::to_string(crashed_at);
    j += ",\"client_version\":\"crash-bat 1\"";
    j += ",\"crash\":{\"source\":\"SF6_ModSorter\"";
    j += std::string(",\"log_has_crash\":") + (r.log_has_crash ? "true" : "false");
    j += ",\"dump\":" + json_esc(dump_state);
    j += ",\"windows\":" + json_esc(r.windows) + ",\"cpu\":" + json_esc(r.cpu) + ",\"gpu\":" + json_esc(r.gpu);
    j += std::string(",\"memory_gb\":") + mem;
    j += ",\"lines\":" + json_esc(last_chars(crash_clean(lines), 9000)) + "}";
    j += ",\"logs\":{\"crash\":" + json_esc(last_chars(crash_clean(r.log_text), 120000)) +
         ",\"core\":" + json_esc(last_chars(crash_clean(r.core_tail), 120000)) + ",\"loader\":" + json_esc(last_chars(crash_clean(r.stage_tail), 35000) + "\r\n=== Slots Loader ===\r\n" + last_chars(crash_clean(r.loader_state), 24000)) +
         ",\"plugin\":" + json_esc(last_chars(crash_clean(r.costume_tail), 60000)) + "}";
    j += ",\"versions\":{";
    for (size_t i = 0; i < r.versions.size(); ++i) j += (i ? "," : "") + json_esc(r.versions[i].first) + ":" + json_esc(r.versions[i].second);
    j += "},\"mods\":[";
    for (size_t i = 0; i < r.mods.size(); ++i) j += (i ? "," : "") + json_esc(crash_clean(r.mods[i]));
    j += "],\"notes\":[]";
    if (!dump_b64.empty()) j += ",\"dump\":" + json_esc(dump_b64);
    return j + "}";
}

CrashSent crash_send(const CrashReport& r, const CrashSignin& s) {
    CrashSent out;
    if (!s.ok) { out.why = {T_CR_WHY_SIGNIN, {}}; return out; }
    const std::string body = crash_payload(r, out.dump_left_out);
    out.bytes = body.size();
    if (body.size() > 1900000) { out.why = {T_CR_WHY_TOO_LARGE, {}}; return out; }
    std::string base = s.api;
    while (!base.empty() && base.back() == '/') base.pop_back();
    if (!sf6net::base_ok(base)) { out.why = {T_CR_WHY_UNREACHABLE, {cause("bad address")}}; return out; }   // (the token only goes over https)
    const std::wstring url = from_utf8(base + "/api/report/crash");
    URL_COMPONENTS uc{sizeof uc};
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) { out.why = {T_CR_WHY_UNREACHABLE, {cause("bad address")}}; return out; }
    int status = 0;
    std::string resp, err;
    HINTERNET ses = WinHttpOpen(L"SF6-CrashReport/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET con = ses ? WinHttpConnect(ses, host, uc.nPort, 0) : nullptr;
    HINTERNET req = con ? WinHttpOpenRequest(con, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (ses) WinHttpSetTimeouts(ses, 60000, 60000, 60000, 60000);   // -TimeoutSec 60
    if (req) {
        DWORD no_redirect = WINHTTP_DISABLE_REDIRECTS;      // a 3xx is the answer: the token never goes to a next hop
        WinHttpSetOption(req, WINHTTP_OPTION_DISABLE_FEATURE, &no_redirect, sizeof no_redirect);
        const std::wstring hdr =L"Content-Type: application/json; charset=utf-8\r\nAuthorization: Bearer " + from_utf8(s.token) +
                                 L"\r\nx-client-version: crash-bat 1\r\n";
        if (WinHttpSendRequest(req, hdr.c_str(), (DWORD)-1L, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD code = 0, len = sizeof code;
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
            status = (int)code;
            for (DWORD avail = 0; WinHttpQueryDataAvailable(req, &avail) && avail && resp.size() < (1u << 20);) {
                std::string chunk(avail, '\0');
                DWORD got = 0;
                if (!WinHttpReadData(req, &chunk[0], avail, &got) || !got) break;
                resp.append(chunk.data(), got);
            }
        }
    }
    if (!status) {   // WinHTTP's own errors have their text in winhttp.dll
        const DWORD e = GetLastError();
        wchar_t* buf = nullptr;
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS, GetModuleHandleW(L"winhttp.dll"), e, 0,
                       (LPWSTR)&buf, 0, nullptr);
        std::wstring w = buf ? buf : L"";
        if (buf) LocalFree(buf);
        while (!w.empty() && (w.back() == L'\n' || w.back() == L'\r' || w.back() == L' ' || w.back() == L'.')) w.pop_back();
        err = w.empty() ? win_error(e) : to_utf8(w) + " (" + std::to_string(e) + ")";
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    if (ses) WinHttpCloseHandle(ses);
    // the .bat's answers: Invoke-RestMethod throws on anything but 2xx
    if (status >= 200 && status < 300) {
        if (json_true(resp, "ok")) { out.ok = true; out.replaced = json_true(resp, "replaced"); }
        else out.why = {T_CR_WHY_REFUSED, {}};
        return out;
    }
    switch (status) {
        case 401: case 426: out.why = {T_CR_WHY_SIGNIN_OLD, {}}; break;
        case 429: out.why = {T_CR_WHY_LIMIT, {}}; break;
        case 404: out.why = {T_CR_WHY_NOT_YET, {}}; break;
        case 413: out.why = {T_CR_WHY_TOO_LARGE, {}}; break;
        case 0: out.why = {T_CR_WHY_UNREACHABLE, {err}}; break;
        default: out.why = {T_CR_WHY_CODE, {std::to_string(status)}}; break;
    }
    return out;
}