// crash_at_steam_exit (tools\sorter\crash_report.cpp) on real dumps, which are players' and stay out of the repository:
//   steam_exit_test <the game's steam_api64.dll> <yes|no> <dump> [<yes|no> <dump> ...]
// Each dump must answer as said; a "yes" one is then cut and damaged in many places: never a crash of ours, and no answer read
// past the end. Without another build's steam_api64.dll (its time stamp changed here): always no.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "../crash_report.hpp"

// what crash_report.cpp takes from the rest of the tool, not used by the function tested
std::string cause(const std::string& s) { return s; }
std::string win_error(unsigned long) { return ""; }
std::string to_utf8(const std::wstring&) { return ""; }
std::wstring from_utf8(const std::string&) { return L""; }
std::wstring long_path_w(const std::wstring& s) { return s; }

static std::string bytes_of(const char* p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
int main(int argc, char** argv) {
    if (argc < 4) { puts("usage: steam_exit_test <steam_api64.dll> <yes|no> <dump> ..."); return 2; }
    const std::string api = bytes_of(argv[1]);
    int bad = 0, n = 0;
    auto check = [&](bool ok, const char* what, const char* of) { ++n; if (!ok) { ++bad; printf("FAILED: %s: %s\n", what, of); } };
    for (int i = 2; i + 1 < argc; i += 2) {
        const bool want = argv[i][0] == 'y';
        const std::string d = bytes_of(argv[i + 1]);
        check(!d.empty(), "readable", argv[i + 1]);
        const bool got = crash_at_steam_exit(d, api);
        printf("%s  %s\n", got ? "Steam at exit" : "another crash", argv[i + 1]);
        check(got == want, "the answer", argv[i + 1]);
        if (!want) continue;
        check(!crash_at_steam_exit(d, ""), "no steam_api64.dll", argv[i + 1]);
        std::string other = api;
        other[*reinterpret_cast<const uint32_t*>(api.data() + 0x3C) + 8] ^= 1;
        check(!crash_at_steam_exit(d, other), "another build of steam_api64.dll", argv[i + 1]);
        for (size_t k = 0; k < 2000; ++k) crash_at_steam_exit(d.substr(0, d.size() * k / 2000), api);   // cut short
        uint32_t seed = 1;
        for (int k = 0; k < 20000; ++k) {   // four bytes written anywhere in the tables (the first 64 KB), then in the DLL's head
            std::string x = d.substr(0), y;
            for (int j = 0; j < 4; ++j) { seed = seed * 1664525u + 1013904223u; x[(seed >> 8) % 65536] = (char)(seed >> 3); }
            crash_at_steam_exit(x, api);
            if (k % 20 == 0) { y = api; seed = seed * 1664525u + 1013904223u; y[(seed >> 8) % 1024] = (char)(seed >> 3); crash_at_steam_exit(d, y); }
        }
        ++n;
    }
    printf("%d checks, %d failed\n", n, bad);
    return bad ? 1 : 0;
}
