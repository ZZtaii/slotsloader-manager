// update_host_test.cpp -- the in-game host (update_host.cpp) with the game stubbed (game_stub.cpp): Disable Online and the updater.
//  - init() puts the gate on the updater's one choke point: with Disable Online on, a request of the updater opens no connection (a
//    listening socket on 127.0.0.1:443 counts them: 0), and the same request does connect once it is off (1). Fails if init() no
//    longer calls set_request_gate.
//  - Held: elected with Disable Online on, no check; turned off, the check runs.
//  - case 4: Disable Online turned on as the check starts: its manifest request is refused, the host goes back to Held (not Done), and
//    turning it off runs the check again in the same session.
// No game, no internet: every request here is refused by the gate or goes to 127.0.0.1. Files only under the exe's folder
// (build\update_tests\reframework\data\...). Build: updater\tests\build_update_tests.bat
#include "../../common/tests/local_server.hpp"   // (winsock2 before windows.h)
#include <windows.h>

#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "../src/update_host.hpp"
#include "../src/update_net.hpp"
#include "../../common/online_gate.hpp"

extern bool g_stub_disable_on_check;
extern int g_stub_checks;

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_failed; std::printf("  FAIL %s\n", what.c_str()); }
}
static std::mutex g_mx;
static std::vector<std::string> g_lines;
static void on_log(const char* l) { std::lock_guard lk(g_mx); g_lines.push_back(l); }
static int count(const char* part) {
    std::lock_guard lk(g_mx);
    int n = 0;
    for (auto& l : g_lines) n += l.find(part) != std::string::npos ? 1 : 0;
    return n;
}
// frames until `part` was logged `times` times (the workers' lines reach the host's log on the next frame), 10 s at most
static bool frames_until(const char* part, int times) {
    for (int i = 0; i < 1000; ++i) {
        sf6up::host::frame();
        if (count(part) >= times) return true;
        Sleep(10);
    }
    return false;
}

int main() {
    auto& gate = sf6online::gate();
    DeleteFileW(gate.file().c_str());                  // a Disable Online left by a crashed run
    gate.test_set_server_off(0);

    // ---- init(): the gate on the updater's requests
    sf6up::host::HostInfo info;
    info.role = sf6up::host::kRoleCore;
    info.log = on_log;
    sf6up::host::init(info);
    {
        LocalServer srv;
        const bool listening = srv.start(443);
        check(listening, "a local server listens on 127.0.0.1:443 (the updater speaks https on 443 only)");
        gate.set_player_disabled(true);
        std::string body;
        sf6up::HttpResult r = sf6up::http_get("https://127.0.0.1/manifest.json", 1 << 16, &body);
        Sleep(200);
        check(!r.ok && r.why == sf6up::kGateRefused && srv.accepted.load() == 0, "init's gate: Disable Online on: refused, no connection (0 accepted)");
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring part = exe;
        part = part.substr(0, part.find_last_of(L"\\/") + 1) + L"host_test_download.bin";
        r = sf6up::http_get_file("https://127.0.0.1/pkg.zip", 1 << 16, part);
        DeleteFileW(part.c_str());
        DeleteFileW((part + L".part").c_str());
        check(!r.ok && r.why == sf6up::kGateRefused && srv.accepted.load() == 0, "init's gate: a download refused too, no connection");
        gate.set_player_disabled(false);
        r = sf6up::http_get("https://127.0.0.1/manifest.json", 1 << 16, &body);   // (TLS fails on our plain answer: the connection is what counts)
        check(!r.ok && r.why != sf6up::kGateRefused && srv.accepted.load() >= 1, "init's gate: Disable Online off: the same request connects (accepted)");
    }

    // ---- Held: elected with Disable Online on, nothing checked; turned off, the check runs
    gate.set_player_disabled(true);
    g_stub_disable_on_check = true;                    // case 4 below: the player turns it on again as the check starts
    check(frames_until("Disable Online is on: no update check", 1), "Held: elected with Disable Online on: no check");
    for (int i = 0; i < 50; ++i) { sf6up::host::frame(); Sleep(2); }
    check(g_stub_checks == 0 && count("the update check runs") == 0, "Held: still nothing checked while it stays on");
    gate.set_player_disabled(false);
    check(frames_until("Disable Online was turned off: the update check runs", 1) && g_stub_checks == 1, "Held -> the check: turned off, the check starts");

    // ---- case 4: turned on as the check starts -> the manifest request refused -> Held (not Done) -> off again: checked again
    check(frames_until("no manifest: Disable Online is on", 1), "case 4: the check's request refused by the gate");
    check(count(sf6up::kGateRefused) >= 1 && count("no manifest from the latest release") == 0, "case 4: refused by the gate, not an ordinary failure (Done)");
    for (int i = 0; i < 50; ++i) { sf6up::host::frame(); Sleep(2); }
    check(g_stub_checks == 1, "case 4: held while Disable Online stays on (no new check)");
    gate.set_player_disabled(false);
    check(frames_until("Disable Online was turned off: the update check runs", 2) && g_stub_checks == 2, "case 4: turned off again: the check runs again this session");
    check(frames_until("no manifest: Disable Online is on", 2), "case 4: (turned on again by the stub: refused and held again)");

    gate.set_player_disabled(false);
    DeleteFileW(gate.file().c_str());
    std::printf("update_host_test: %d checks, %d failed\n", g_checks, g_failed);
    std::fflush(stdout);
    ExitProcess(g_failed ? 1 : 0);                     // (the host's detached workers are not waited for)
}
