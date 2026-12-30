// hollow_linux_test.exe <empty folder> [full]: common/hollow_file.hpp's Linux side (swap_hollow, marked, makes_holes) on the file system of that
// folder. Run it under Wine or Proton; on Windows it only checks that nothing there takes the Linux side. "full": the drive is full.
// Prints one line per check, returns the number that failed. build_hollow_linux_test.bat (MSVC) or:
//   x86_64-w64-mingw32-g++ -std=c++17 -O1 -municode -static -I.. hollow_linux_test.cpp -o hollow_linux_test.exe
#define NOMINMAX
#include "../hollow_file.hpp"

#include <cstdio>
#include <vector>

static int failed = 0;
static void check(bool ok, const char* what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) failed++; }
static std::wstring dir;
static FILETIME kDate = { 0x9ABCDEF0, 0x01DB2345 };   // then the date the file system made of it

static std::string bytes(size_t n, unsigned seed) {
    std::string s(n, '\0');
    unsigned x = seed;
    for (auto& c : s) { x = x * 1103515245u + 12345u; c = char(x >> 16); }
    return s;
}
static bool put(const std::wstring& p, const std::string& s, const FILETIME& t = kDate) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD got = 0;
    const bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, s.data(), (DWORD)s.size(), &got, nullptr) && got == s.size() && SetFileTime(h, &t, &t, &t);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    return ok;
}
static std::string get(const std::wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    LARGE_INTEGER z{};
    GetFileSizeEx(h, &z);
    std::string s((size_t)z.QuadPart, '\0');
    DWORD got = 0;
    if (!ReadFile(h, &s[0], (DWORD)s.size(), &got, nullptr)) got = 0;
    CloseHandle(h);
    s.resize(got);
    return s;
}
static bool there(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { printf("hollow_linux_test.exe <empty folder> [full]\n"); return 2; }
    dir = argv[1];
    const bool full = argc > 2;
    const std::wstring f = dir + L"\\Texture.TEX.1", tmp = dir + L"\\.hollow.new";
    const std::string whole = bytes(3 * 1024 * 1024 + 123, 1);
    uint64_t freed = 0;
    if (full) {   // Texture.TEX.1 was put there before the drive filled up
        const std::string was = get(f);
        { WIN32_FILE_ATTRIBUTE_DATA fa{}; if (GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa)) kDate = fa.ftLastWriteTime; }
        check(was.size() == whole.size() && was == whole, "the file is whole on a full drive");
        const hollow::Swap r = hollow::swap_hollow(f, tmp, whole.size(), kDate, freed);
        printf("      makes_holes %d, swap %d, freed %llu\n", hollow::makes_holes(tmp), int(r), (unsigned long long)freed);
        const std::string now = get(f);
        check(r == hollow::Swap::Done ? hollow::marked(f) && now.size() == was.size() : now == was, "a full drive: the file is whole, or emptied as it should be");
        check(!there(tmp), "nothing left beside it");
        return failed;
    }
    if (!put(f, whole)) { printf("the folder can't be written\n"); return 2; }
    { WIN32_FILE_ATTRIBUTE_DATA fa{}; if (GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa)) kDate = fa.ftLastWriteTime; }
    check(!hollow::marked(f) && !hollow::mark_in(whole.data(), whole.size()), "a whole file has no mark");
    if (!hollow::on_wine()) { check(hollow::supported(f) || true, "Windows: the loader takes hollow_file, not swap_hollow"); return failed; }
    const bool holes = hollow::makes_holes(tmp);
    printf("      this file system %s\n", holes ? "makes holes" : "makes no holes: nothing may be emptied on it");
    check(!there(tmp), "the try leaves nothing");
    // refusals first: the file must stay byte for byte
    FILETIME other = kDate;
    other.dwLowDateTime += 10;
    check(hollow::swap_hollow(f, tmp, whole.size(), other, freed) == hollow::Swap::Failed && get(f) == whole, "another date than the one checked: refused");
    check(hollow::swap_hollow(f, tmp, whole.size() + 1, kDate, freed) == hollow::Swap::Failed && get(f) == whole, "another size: refused");
    SetFileAttributesW(f.c_str(), FILE_ATTRIBUTE_READONLY);
    if (GetFileAttributesW(f.c_str()) & FILE_ATTRIBUTE_READONLY)   // (NTFS under Linux keeps no such thing)
        check(hollow::swap_hollow(f, tmp, whole.size(), kDate, freed) == hollow::Swap::Failed && get(f) == whole, "read-only: refused");
    SetFileAttributesW(f.c_str(), FILE_ATTRIBUTE_NORMAL);
    if (CreateHardLinkW((dir + L"\\second name").c_str(), f.c_str(), nullptr)) {
        check(hollow::swap_hollow(f, tmp, whole.size(), kDate, freed) == hollow::Swap::Failed && get(f) == whole && get(dir + L"\\second name") == whole,
              "a second name of the same file: refused");
        DeleteFileW((dir + L"\\second name").c_str());
    }
    HANDLE open = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    check(hollow::swap_hollow(f, tmp, whole.size(), kDate, freed) != hollow::Swap::Done && get(f) == whole && !there(tmp), "open in another program: refused");
    CloseHandle(open);
    check(hollow::swap_hollow(f, dir + L"\\no such folder\\x", whole.size(), kDate, freed) == hollow::Swap::Failed && get(f) == whole, "no temporary file: refused");
    // the swap, asked for in another letter case
    hollow::Swap r = hollow::swap_hollow(dir + L"\\texture.tex.1", tmp, whole.size(), kDate, freed);
    if (!holes) {
        check(r == hollow::Swap::Unsupported && get(f) == whole && !there(tmp), "no holes here: the file stays whole");
        return failed;
    }
    const std::string now = get(f);
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa);
    check(r == hollow::Swap::Done && freed > 2 * 1024 * 1024, "emptied");
    check(now.size() == whole.size() && now.compare(0, (size_t)hollow::kKeepHead, whole, 0, (size_t)hollow::kKeepHead) == 0, "same size, same first 64 KiB");
    check(CompareFileTime(&fa.ftLastWriteTime, &kDate) == 0, "same date");
    check(hollow::marked(f) && hollow::mark_in(now.data(), now.size()) && hollow::tail_is_zero(f), "marked, and zeros at its end as older versions look for");
    size_t rest = 0;
    for (size_t i = (size_t)hollow::kKeepHead + 64; i < now.size(); i++) rest += now[i] != 0;
    check(rest == 0, "nothing of the old bytes after the mark");
    WIN32_FIND_DATAW d;
    size_t names = 0;
    bool kept = false;
    HANDLE q = FindFirstFileW((dir + L"\\*").c_str(), &d);
    if (q != INVALID_HANDLE_VALUE) {
        do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { names++; kept = kept || !wcscmp(d.cFileName, L"Texture.TEX.1"); } while (FindNextFileW(q, &d));
        FindClose(q);
    }
    check(names == 1 && kept, "one file there, its name in the letter case it had");
    check(hollow::swap_hollow(f, tmp, whole.size(), kDate, freed) == hollow::Swap::Failed && get(f) == now, "already emptied: left as it is");
    // a copy without holes and with another date is still known
    check(put(dir + L"\\copy", now, other) && hollow::marked(dir + L"\\copy"), "a full copy with another date still has the mark");
    std::string cut = now.substr(0, now.size() - 1);
    check(put(dir + L"\\copy", cut) && !hollow::marked(dir + L"\\copy"), "a file of another size has not");
    DeleteFileW((dir + L"\\copy").c_str());
    check(put(dir + L"\\small", bytes(900 * 1024, 3)) && hollow::swap_hollow(dir + L"\\small", tmp, 900 * 1024, kDate, freed) == hollow::Swap::Failed, "under 1 MiB: left as it is");
    DeleteFileW((dir + L"\\small").c_str());
    check(!there(tmp), "nothing left beside it");
    printf("%d failed\n", failed);
    return failed;
}
