#pragma once
// "Hollow" files: a file whose bytes are kept elsewhere (the pak built from it, the archive it was unpacked from) is
// emptied on the disk and keeps its name, its size and its dates, so that whoever looks at the file (the lasting key of a
// build, a scan, a fingerprint) sees the same file. NTFS sparse: the range after the first kKeepHead bytes is zeroed and
// given back to the volume (FSCTL_SET_SPARSE + FSCTL_SET_ZERO_DATA), the head stays real (a reader that only looks at a
// file's first bytes, like the texture check, needs nothing refilled). No loader state in here.
//   supported(path)       the volume of path can make sparse files (NTFS, FILE_SUPPORTS_SPARSE_FILES)
//   hollow_file(...)      empties one file, then puts its dates back; the MB given back are measured on the volume
//   is_sparse(...)        the file carries the sparse flag (the loader's own files never do but a hollow one)
//   tail_is_zero(path)    the last bytes of a file past kKeepHead are all zero: its bytes say it was emptied (a real zip, 7z or
//                         rar ends with its directory, never with zeros)
//   same_head(a, b, n)    the first n bytes of two files are the same (a refill checks the archive still holds that file)
//   set_times / get_times the dates of a file (creation, access, write) saved and put back
// Linux (the loader runs in Wine or Proton): Wine takes FSCTL_SET_SPARSE and does nothing, refuses FSCTL_SET_ZERO_DATA, and never
// shows a sparse file as one (Wine 8 to 12.0-rc3, Proton 8 to 11: dlls/ntdll/unix/file.c). What works there: a file made longer
// (SetEndOfFile past its end) has a hole for the new part, on every Linux file system that has holes. So the file is not
// changed at all: a second one is made beside it (the real head, a mark, a hole up to the same size, the same dates), checked, and renamed
// over it in one step (rename(2)). A crash or a full disk at any moment leaves the whole file, or the emptied one, never a part.
//   on_wine()             this process runs in Wine or Proton
//   swap_hollow(...)      empties one file that way; Unsupported when the file system gave the hole real space (exFAT, FAT, ntfs3)
//   makes_holes(tmp)      asked once before the first file
//   marked(path)          the file has the mark after its head: it was emptied by swap_hollow, whatever became of the lists beside it, its
//                         dates and its holes (a copy on another drive has none)
//   mark_in(data, size)   the same for bytes already read
//   rest_is_zero(path)    nothing but zeros after the head: what a file emptied by Windows is here, where its sparse flag does not show
// Reading a hollow file returns zeros: every reader goes through the loader's guard (costumes/loader/loader_core.cpp,
// cache_guard), which fills the file again from its archive before the read.

#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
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

// ---- Linux (Wine, Proton) ----

inline bool on_wine() {
    static const bool wine = [] {
        const HMODULE n = GetModuleHandleW(L"ntdll.dll");
        return n && GetProcAddress(n, "wine_get_version") != nullptr;
    }();
    return wine;
}

// Right after the head of a file swap_hollow emptied, followed by the file's size and a line end. No texture has it there, and it is not at
// the file's end (tail_is_zero, by which older loaders and Managers tell, still says "emptied").
constexpr char kMark[] = "SF6-EMPTIED-1|";

inline bool mark_in(const void* data, uint64_t size) {
    const std::string want = kMark + std::to_string(size) + "\n";
    return size >= kMinSize && size > kKeepHead + want.size() && memcmp((const char*)data + kKeepHead, want.data(), want.size()) == 0;
}

inline bool marked(const std::wstring& long_path) {
    HANDLE h = CreateFileW(long_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz, at;
    at.QuadPart = (LONGLONG)kKeepHead;
    bool yes = false;
    if (GetFileSizeEx(h, &sz) && uint64_t(sz.QuadPart) >= kMinSize) {
        const std::string want = kMark + std::to_string((unsigned long long)sz.QuadPart) + "\n";
        char buf[64];
        DWORD got = 0;
        yes = want.size() <= sizeof buf && SetFilePointerEx(h, at, nullptr, FILE_BEGIN) && ReadFile(h, buf, (DWORD)want.size(), &got, nullptr)
            && got == want.size() && memcmp(buf, want.data(), want.size()) == 0;
    }
    CloseHandle(h);
    return yes;
}

// A whole texture answers at its first block with anything in it, so only an emptied file is read to its end
inline bool rest_is_zero(const std::wstring& long_path) {
    HANDLE h = CreateFileW(long_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{}, at;
    at.QuadPart = (LONGLONG)kKeepHead;
    bool zero = GetFileSizeEx(h, &sz) && uint64_t(sz.QuadPart) > kKeepHead && SetFilePointerEx(h, at, nullptr, FILE_BEGIN);
    std::string part((size_t)kKeepHead, '\0');
    for (uint64_t left = zero ? uint64_t(sz.QuadPart) - kKeepHead : 0; zero && left > 0;) {
        DWORD got = 0;
        zero = ReadFile(h, &part[0], (DWORD)(std::min<uint64_t>)(left, part.size()), &got, nullptr) && got > 0
            && std::all_of(part.begin(), part.begin() + got, [](char c) { return c == 0; });
        left -= got;
    }
    CloseHandle(h);
    return zero;
}

// What an open file holds on the disk. Wine: st_blocks (its GetCompressedFileSizeW gives the file's size)
inline bool held(HANDLE h, uint64_t& bytes, DWORD* links = nullptr) {
    FILE_STANDARD_INFO si{};
    if (!GetFileInformationByHandleEx(h, FileStandardInfo, &si, sizeof si)) return false;
    bytes = (uint64_t)si.AllocationSize.QuadPart;
    if (links) *links = si.NumberOfLinks;
    return true;
}

// The file system of tmp (a name, nothing of the user's) makes holes: a 1 MiB file made only by its length holds next to nothing.
// Cheap on one that does not (it fills 1 MiB, not a whole texture).
inline bool makes_holes(const std::wstring& tmp) {
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER end;
    end.QuadPart = (LONGLONG)kMinSize;
    uint64_t bytes = 0;
    const bool ok = SetFilePointerEx(h, end, nullptr, FILE_BEGIN) && SetEndOfFile(h) && FlushFileBuffers(h) && held(h, bytes) && bytes <= kKeepHead;
    CloseHandle(h);
    DeleteFileW(tmp.c_str());
    return ok;
}

enum class Swap { Done, Failed, Unsupported };

// long_path becomes a file of the same name, size and dates that holds its first kKeepHead bytes and the mark. tmp: a name in the same file
// system, nothing of the user's. want_time: the write date the caller checked the bytes at. Not Done: long_path was not touched.
inline Swap swap_hollow(const std::wstring& long_path, const std::wstring& tmp, uint64_t want_size, const FILETIME& want_time, uint64_t& freed) {
    freed = 0;
    const DWORD attr = GetFileAttributesW(long_path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_READONLY))) return Swap::Failed;
    std::string head((size_t)kKeepHead, '\0');
    FILETIME created{}, accessed{}, written{};
    uint64_t before = 0;
    DWORD links = 0, got = 0;
    LARGE_INTEGER sz{};
    HANDLE h = CreateFileW(long_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return Swap::Failed;
    // (links: another name of the same file keeps its bytes, so nothing would be freed)
    const bool read = GetFileSizeEx(h, &sz) && uint64_t(sz.QuadPart) == want_size && want_size >= kMinSize
        && GetFileTime(h, &created, &accessed, &written) && CompareFileTime(&written, &want_time) == 0
        && held(h, before, &links) && links == 1
        && ReadFile(h, &head[0], (DWORD)head.size(), &got, nullptr) && got == head.size();
    CloseHandle(h);
    if (!read) return Swap::Failed;
    if (before <= 2 * kKeepHead) return Swap::Failed;   // (packed by the file system already: nothing worth it to free)

    head += kMark + std::to_string(want_size) + "\n";
    h = CreateFileW(tmp.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return Swap::Failed;
    uint64_t after = 0;
    LARGE_INTEGER end;
    end.QuadPart = (LONGLONG)want_size;
    bool ok = WriteFile(h, head.data(), (DWORD)head.size(), &got, nullptr) && got == head.size()
        && SetFilePointerEx(h, end, nullptr, FILE_BEGIN) && SetEndOfFile(h)
        && SetFileTime(h, &created, &accessed, &written) && FlushFileBuffers(h)   // on the disk before it takes the name
        && GetFileSizeEx(h, &sz) && uint64_t(sz.QuadPart) == want_size && held(h, after);
    // a file system without holes fills the new part, or says it did: nothing is emptied there
    const bool hole = ok && after <= 4 * kKeepHead && after < before;
    // read back what the next reader will see: the head and the mark
    if (hole) {
        std::string back(head.size(), '\0');
        LARGE_INTEGER at{};
        FILETIME t{};
        ok = SetFilePointerEx(h, at, nullptr, FILE_BEGIN) && ReadFile(h, &back[0], (DWORD)back.size(), &got, nullptr) && got == back.size()
            && back == head && GetFileTime(h, nullptr, nullptr, &t) && CompareFileTime(&t, &want_time) == 0;
    }
    CloseHandle(h);
    // the file is still the one that was read
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (ok && hole)
        ok = GetFileAttributesExW(long_path.c_str(), GetFileExInfoStandard, &fa) && CompareFileTime(&fa.ftLastWriteTime, &want_time) == 0
            && ((uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow) == want_size;
    if (!ok || !hole || !MoveFileExW(tmp.c_str(), long_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return ok && !hole ? Swap::Unsupported : Swap::Failed;
    }
    freed = before - after;
    return Swap::Done;
}

}  // namespace hollow
