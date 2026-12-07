#pragma once
// "Hollow" files: a file whose bytes are kept elsewhere (the pak built from it, the archive it was unpacked from) is
// emptied on the disk and keeps its name, its size and its dates, so that whoever looks at the file (the lasting key of a
// build, a scan, a fingerprint) sees the same file. NTFS sparse: the range after the first kKeepHead bytes is zeroed and
// given back to the volume (FSCTL_SET_SPARSE + FSCTL_SET_ZERO_DATA), the head stays real (a reader that only looks at a
// file's first bytes, like the texture check, needs nothing refilled). Windows only; no loader state in here.
//   supported(path)       the volume of path can make sparse files (NTFS, FILE_SUPPORTS_SPARSE_FILES)
//   hollow_file(...)      empties one file, then puts its dates back; the MB given back are measured on the volume
//   is_sparse(...)        the file carries the sparse flag (the loader's own files never do but a hollow one)
//   tail_is_zero(path)    the last bytes of a file past kKeepHead are all zero: its bytes say it was emptied (a real zip, 7z or
//                         rar ends with its directory, never with zeros)
//   same_head(a, b, n)    the first n bytes of two files are the same (a refill checks the archive still holds that file)
//   set_times / get_times the dates of a file (creation, access, write) saved and put back
// Reading a hollow file returns zeros: every reader goes through the loader's guard (costumes/loader/loader_core.cpp,
// cache_guard), which fills the file again from its archive before the read.

#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <cstdint>
#include <string>

namespace hollow {

constexpr uint64_t kKeepHead = 64 * 1024;       // the first bytes of a hollow file stay real (NTFS sparse unit: 64 KiB)
constexpr uint64_t kMinSize = 1024 * 1024;      // a smaller file frees too little to be worth its three calls

struct Times { FILETIME created{}, accessed{}, written{}; };

inline bool supported(const std::wstring& long_path) {
    wchar_t root[MAX_PATH + 8] = {};
    if (!GetVolumePathNameW(long_path.c_str(), root, MAX_PATH)) return false;
    DWORD flags = 0;
    if (!GetVolumeInformationW(root, nullptr, 0, nullptr, nullptr, &flags, nullptr, 0)) return false;
    return (flags & FILE_SUPPORTS_SPARSE_FILES) != 0;
}

inline bool is_sparse(const std::wstring& long_path, uint64_t* size = nullptr) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(long_path.c_str(), GetFileExInfoStandard, &fa)) return false;
    if (size) *size = (uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
    return (fa.dwFileAttributes & FILE_ATTRIBUTE_SPARSE_FILE) != 0;
}

// What the file holds on the disk (GetCompressedFileSize: the allocated bytes of a sparse file)
inline uint64_t allocated(const std::wstring& long_path) {
    DWORD hi = 0;
    DWORD lo = GetCompressedFileSizeW(long_path.c_str(), &hi);
    if (lo == INVALID_FILE_SIZE && GetLastError() != NO_ERROR) return 0;
    return (uint64_t(hi) << 32) | lo;
}

inline bool get_times(const std::wstring& long_path, Times& t) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(long_path.c_str(), GetFileExInfoStandard, &fa)) return false;
    t.created = fa.ftCreationTime; t.accessed = fa.ftLastAccessTime; t.written = fa.ftLastWriteTime;
    return true;
}

inline bool set_times(const std::wstring& long_path, const Times& t) {
    HANDLE h = CreateFileW(long_path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const BOOL ok = SetFileTime(h, &t.created, &t.accessed, &t.written);
    CloseHandle(h);
    return ok != FALSE;
}

// Empties the file past kKeepHead and puts its dates back. freed: the bytes the volume got back. False (file untouched, or
// the sparse flag set with nothing zeroed: the guard treats a sparse file as hollow, so it is then filled again) on failure.
inline bool hollow_file(const std::wstring& long_path, uint64_t& freed) {
    freed = 0;
    Times t;
    if (!get_times(long_path, t)) return false;
    if (!set_times(long_path, t)) return false;   // the dates must be settable: nothing is emptied that cannot get them back
    const uint64_t before = allocated(long_path);
    HANDLE h = CreateFileW(long_path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    bool ok = GetFileSizeEx(h, &sz) && uint64_t(sz.QuadPart) > kKeepHead;
    DWORD got = 0;
    if (ok) ok = DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &got, nullptr) != FALSE;
    if (ok) {
        FILE_ZERO_DATA_INFORMATION z{};
        z.FileOffset.QuadPart = (LONGLONG)kKeepHead;
        z.BeyondFinalZero.QuadPart = sz.QuadPart;
        ok = DeviceIoControl(h, FSCTL_SET_ZERO_DATA, &z, sizeof z, nullptr, 0, &got, nullptr) != FALSE;
    }
    SetFileTime(h, &t.created, &t.accessed, &t.written);   // set on this handle: closing it does not move the write time again
    CloseHandle(h);
    if (!ok) return false;
    bool back = false;
    for (int i = 0; i < 3 && !back; i++) {
        Times n;
        set_times(long_path, t);
        back = get_times(long_path, n) && n.written.dwLowDateTime == t.written.dwLowDateTime
            && n.written.dwHighDateTime == t.written.dwHighDateTime;
    }
    if (!back) return false;   // emptied with other dates: the caller must not count the file as hollow
    const uint64_t after = allocated(long_path);
    freed = before > after ? before - after : 0;
    return true;
}

// True when the file is longer than kKeepHead and its last bytes (up to 4 KiB) are all zero
inline bool tail_is_zero(const std::wstring& long_path) {
    HANDLE h = CreateFileW(long_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    bool zero = false;
    if (GetFileSizeEx(h, &sz) && uint64_t(sz.QuadPart) > kKeepHead) {
        const DWORD n = (DWORD)(std::min<uint64_t>(4096, uint64_t(sz.QuadPart) - kKeepHead));
        LARGE_INTEGER at; at.QuadPart = sz.QuadPart - n;
        char buf[4096];
        DWORD got = 0;
        if (SetFilePointerEx(h, at, nullptr, FILE_BEGIN) && ReadFile(h, buf, n, &got, nullptr) && got == n) {
            zero = true;
            for (DWORD i = 0; i < n; i++) if (buf[i]) { zero = false; break; }
        }
    }
    CloseHandle(h);
    return zero;
}

inline bool same_head(const std::wstring& a, const std::wstring& b, size_t n) {
    HANDLE ha = CreateFileW(a.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE hb = CreateFileW(b.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    bool same = false;
    if (ha != INVALID_HANDLE_VALUE && hb != INVALID_HANDLE_VALUE) {
        std::string x(n, '\0'), y(n, '\0');
        DWORD ra = 0, rb = 0;
        same = ReadFile(ha, &x[0], (DWORD)n, &ra, nullptr) && ReadFile(hb, &y[0], (DWORD)n, &rb, nullptr)
            && ra == rb && x.compare(0, ra, y, 0, rb) == 0;
    }
    if (ha != INVALID_HANDLE_VALUE) CloseHandle(ha);
    if (hb != INVALID_HANDLE_VALUE) CloseHandle(hb);
    return same;
}

}  // namespace hollow
