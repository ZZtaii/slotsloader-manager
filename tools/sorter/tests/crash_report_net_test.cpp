// crash_report_net_test.cpp - offline checks of the crash report's sign-in and send (crash_report.cpp): the Bearer token goes over
// https only (plain http to this PC for a test server), to the server the identity's token was issued by and to no other, and a
// redirect is never followed. A stub server on 127.0.0.1 stands for the Worker; nothing leaves this PC, the game folder is a
// scratch one. Build and run: tools\sorter\tests\build_crash_report_net_test.bat
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../crash_report.hpp"
#include "../sorter.hpp"

// the few helpers of sorter.hpp that crash_report.cpp calls (the real ones live in the Manager's other files)
std::string win_error(unsigned long e) { return "error " + std::to_string(e); }
std::string to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring from_utf8(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string cause(const std::string& s) { return s; }
std::wstring long_path_w(const std::wstring& p) { return p; }

namespace fs = std::filesystem;
static int g_n = 0, g_fail = 0;
static void check(bool ok, const std::string& what) { ++g_n; if (!ok) { ++g_fail; std::printf("FAIL %s\n", what.c_str()); } }

struct Stub {
    SOCKET ls = INVALID_SOCKET;
    int port = 0;
    std::thread th;
    std::atomic<bool> stop_{ false };
    std::mutex mx;
    std::vector<std::string> heads;
    std::string response;   // the whole HTTP answer
    bool start() {
        WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
        ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(ls, (sockaddr*)&a, sizeof a) != 0) return false;
        int len = sizeof a; getsockname(ls, (sockaddr*)&a, &len); port = ntohs(a.sin_port);
        listen(ls, 4);
        th = std::thread([this] {
            while (!stop_) {
                fd_set f; FD_ZERO(&f); FD_SET(ls, &f); timeval tv{ 0, 100000 };
                if (select(0, &f, nullptr, nullptr, &tv) <= 0) continue;
                SOCKET c = accept(ls, nullptr, nullptr);
                if (c == INVALID_SOCKET) continue;
                std::string in; char buf[65536];
                size_t he = std::string::npos, want = 0;
                while (true) {
                    const int n = recv(c, buf, sizeof buf, 0);
                    if (n <= 0) break;
                    in.append(buf, (size_t)n);
                    if (he == std::string::npos) {
                        he = in.find("\r\n\r\n");
                        if (he != std::string::npos) {
                            const size_t cl = in.find("Content-Length: ");
                            want = cl != std::string::npos && cl < he ? std::stoul(in.substr(cl + 16)) : 0;
                        }
                    }
                    if (he != std::string::npos && in.size() >= he + 4 + want) break;
                }
                { std::lock_guard lk(mx); heads.push_back(in.substr(0, he == std::string::npos ? in.size() : he)); }
                send(c, response.data(), (int)response.size(), 0);
                closesocket(c);
            }
        });
        return true;
    }
    void end() { stop_ = true; if (ls != INVALID_SOCKET) closesocket(ls); if (th.joinable()) th.join(); }
    std::vector<std::string> take() { std::lock_guard lk(mx); auto v = std::move(heads); heads.clear(); return v; }
    std::string base() const { return "http://127.0.0.1:" + std::to_string(port); }
};

static void identity(const fs::path& game, const std::string& api, const std::string& token) {
    const fs::path p = game / "reframework/data/SF6_Community_data/identity.json";
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc) << "{\"api_base\":\"" << api << "\",\"token\":\"" << token << "\"}";
}

int main() {
    const fs::path game = fs::absolute("crash_game");
    fs::remove_all(game);
    SetEnvironmentVariableW(L"SF6CR_API", nullptr);
    SetEnvironmentVariableW(L"SF6CR_TOKEN", nullptr);

    Stub a, b;
    check(a.start() && b.start(), "stubs start");

    // ---- sign-in
    identity(game, "https://api.example.test", "TOK");
    CrashSignin s = crash_signin(game.wstring());
    check(s.ok && s.api == "https://api.example.test" && s.token == "TOK", "https identity: signed in");
    identity(game, "http://evil.example", "TOK");
    check(!crash_signin(game.wstring()).ok, "an http:// api_base in identity.json: refused");
    identity(game, a.base(), "TOK");
    check(crash_signin(game.wstring()).ok, "http to this PC: allowed (a test server)");
    identity(game, "https://api.example.test", "TOK");
    SetEnvironmentVariableW(L"SF6CR_API", L"https://evil.example");
    check(!crash_signin(game.wstring()).ok, "SF6CR_API naming another server: the identity's token is not given to it");
    SetEnvironmentVariableW(L"SF6CR_API", L"http://evil.example");
    SetEnvironmentVariableW(L"SF6CR_TOKEN", L"MINE");
    check(!crash_signin(game.wstring()).ok, "SF6CR_API over plain http: refused even with a token of the caller's own");
    SetEnvironmentVariableW(L"SF6CR_API", L"https://other.example");
    s = crash_signin(game.wstring());
    check(s.ok && s.token == "MINE" && s.api == "https://other.example", "the caller's own SF6CR_API + SF6CR_TOKEN over https: allowed");
    SetEnvironmentVariableW(L"SF6CR_API", nullptr);
    SetEnvironmentVariableW(L"SF6CR_TOKEN", nullptr);

    // ---- the Slots Loader's lines: whose DLL, the paks, the mod folders, its last start only, and all of it in what is sent
    auto put = [&](const char* rel, const std::string& text) { fs::create_directories((game / rel).parent_path()); std::ofstream(game / rel, std::ios::binary) << text; };
    auto state = [&] { std::string t; for (auto& l : crash_loader_state(game.wstring())) t += l + "\n"; return t; };
    std::string t = state();
    check(t.find("amd_ags_x64.dll: MISSING") != std::string::npos && t.find("SF6_CostumeLoader.log: none") != std::string::npos &&
          t.find("mod folders: none") != std::string::npos && t.find("the dump") == std::string::npos, "no loader, no mod, no dump: said so");
    put("amd_ags_x64.dll", "not a DLL");
    put("re_chunk_000.pak.patch_002.pak", "12345");
    put("reframework/costume_mods/Ryu/x.txt", "");
    put("reframework/costume_mods/a.zip", "");
    put("reframework/costume_mods/costume_slots.ini", "");
    put("reframework/ui_mods/.cache/x", "");
    put("SF6_CostumeLoader.log", "[1] === SF6 Costume Slot Loader ===\r\n[1] old start\r\n[2] === SF6 Costume Slot Loader ===\r\n[2] new start\r\n");
    std::string dump = "MDMP";
    for (char c : std::string("C:\\Game\\AMD_ags_x64_real.dll")) { dump += c; dump += '\0'; }
    put("reframework_crash.dmp", dump);
    t = state();
    check(t.find("amd_ags_x64.dll: another program's, 9 bytes") != std::string::npos && t.find("patch_002.pak: 5 bytes") != std::string::npos, "a DLL that is not the loader's, and the pak");
    check(t.find("costume_mods 2\n") != std::string::npos, "one folder and one archive counted, neither the .ini nor the cache");
    check(t.find("new start") != std::string::npos && t.find("old start") == std::string::npos, "the last start only");
    check(t.find("the loader was running") != std::string::npos, "the dump holds the loader's module");
    put("reframework_crash.dmp", "MDMP");
    check(state().find("the loader was NOT running") != std::string::npos, "the dump does not");
    CrashReport full;
    full.stage_tail = std::string(90000, 's');
    full.loader_state = "STATE LINE";
    full.costume_tail = std::string(70000, 'o') + "LAST OUTFIT";
    bool left = false;
    check(crash_payload(full, left).find("=== Slots Loader ===\\r\\nSTATE LINE\",\"plugin\":") != std::string::npos, "sent at the end of the loader's log, never cut off by it");

    const std::string body = crash_payload(full, left);
    check(body.find("LAST OUTFIT\"}") != std::string::npos && body.size() < 200000, "the costume module's log: its end is sent, cut to its share");
    check(crash_costume_tail(game.wstring()).empty(), "no costume log: nothing, no error");
    put("reframework/data/SF6_CostumeSlots_data/native_log.old.txt", "old outfit\r\n");
    put("reframework/data/SF6_CostumeSlots_data/native_log.txt", "new outfit\r\n");
    check(crash_costume_tail(game.wstring()) == "old outfit\r\nnew outfit", "a log just moved: the old one first");
    put("reframework/data/SF6_CostumeSlots_data/native_log.txt", std::string(31000, 'n') + "\r\n");
    check(crash_costume_tail(game.wstring()).find("old outfit") == std::string::npos, "a log long enough: alone");

    // ---- send: a redirect is the answer
    b.response = "HTTP/1.1 200 OK\r\nContent-Length: 11\r\nConnection: close\r\n\r\n{\"ok\":true}";
    a.response = "HTTP/1.1 307 Temporary Redirect\r\nLocation: " + b.base() + "/api/report/crash\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    CrashReport r;
    r.log_text = "x";
    CrashSignin si; si.api = a.base(); si.token = "TOK"; si.ok = true;
    const CrashSent sent = crash_send(r, si);
    const auto ha = a.take();
    check(!sent.ok && ha.size() == 1 && ha[0].find("Authorization: Bearer TOK") != std::string::npos, "the configured server got the token, the 307 is the answer (not ok)");
    check(b.take().empty(), "the redirect target got nothing: the token is not resent");
    CrashSignin bad; bad.api = "http://evil.example"; bad.token = "TOK"; bad.ok = true;
    check(!crash_send(r, bad).ok && a.take().empty(), "crash_send refuses plain http to another host by itself");

    a.end(); b.end();
    std::printf("crash_report_net_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
