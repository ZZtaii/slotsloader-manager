// online_gate_test.cpp -- offline tests of common/online_gate.hpp (no game, no network): the player's choice and its file (missing,
// corrupt, written), the server's switches, two modules of one process seeing each other's changes at once, the routes, the
// server's feature_off answers. Files only under the test's own folder (build\common_tests\online_gate\).
// Build and run: common\tests\build_online_gate_test.bat
#include <cstdio>
#include <string>

#include "../online_gate.hpp"

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; std::printf("  FAIL %s\n", what); }
}

static std::wstring g_dir;
static std::wstring path(const wchar_t* name) { return g_dir + L"\\" + name; }
static void put(const std::wstring& file, const char* text) {
    HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD n = 0;
    WriteFile(f, text, static_cast<DWORD>(std::strlen(text)), &n, nullptr);
    CloseHandle(f);
}
static std::string get(const std::wstring& file) {
    HANDLE f = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "<none>";
    char buf[512];
    DWORD n = 0;
    ReadFile(f, buf, sizeof buf, &n, nullptr);
    CloseHandle(f);
    return std::string(buf, n);
}
static int g_names = 0;
// a block name of its own per case: each case is a fresh "process"
static std::wstring fresh_name() { return L"Local\\SF6OnlineGateTest-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++g_names); }

int main() {
    using namespace sf6online;
    {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring d = exe;
        g_dir = d.substr(0, d.find_last_of(L"\\/")) + L"\\online_gate";
        CreateDirectoryW(g_dir.c_str(), nullptr);
        for (const wchar_t* f : { L"missing.json", L"written.json", L"sub\\deep.json" }) DeleteFileW(path(f).c_str());
        RemoveDirectoryW(path(L"sub").c_str());
    }

    // ---- the file's text
    check(Gate::parse("{\"disable_online\": true}") == 1 && Gate::parse("{\n  \"disable_online\" :\tfalse\n}") == 0, "parse: true / false");
    check(Gate::parse("") == -1 && Gate::parse("{}") == -1 && Gate::parse("{\"disable_online\": 1}") == -1 && Gate::parse("garbage") == -1 &&
          Gate::parse("{\"disable_online\" true}") == -1 && Gate::parse("\"disable_online\":") == -1, "parse: corrupt = unreadable");

    // ---- missing file = allowed, nothing written by a question
    {
        Gate g(path(L"missing.json"), fresh_name());
        check(g.online_allowed() && g.allowed(Feature::DrillsBrowse) && g.allowed(Feature::None), "missing file: everything allowed");
        check(g.file_state() == -1 && g.shared(), "missing file: state -1, block shared");
        check(get(path(L"missing.json")) == "<none>", "missing file: a question writes nothing");
    }
    // ---- who read the file: the first module only (the others know the block's word, never -1)
    {
        const std::wstring name = fresh_name();
        Gate a(path(L"missing.json"), name), b(path(L"missing.json"), name);
        check(a.file_state() == -1 && a.read_here(), "first module: it read the file (missing: -1)");
        check(!b.read_here() && b.file_state() == 0 && b.online_allowed(), "second module: not read here, the block's word (0)");
    }
    // ---- corrupt file = allowed
    {
        put(path(L"corrupt.json"), "{\"disable_online\": yes please");
        Gate g(path(L"corrupt.json"), fresh_name());
        check(g.online_allowed() && g.file_state() == -1, "corrupt file: allowed");
    }
    // ---- a file saying disabled: nothing allowed from the first question
    {
        put(path(L"off.json"), "\xEF\xBB\xBF{ \"disable_online\": true }");
        Gate g(path(L"off.json"), fresh_name());
        check(!g.online_allowed() && g.file_state() == 1, "disabled file: online refused from the first question");
        for (int i = -1; i < kFeatureCount; ++i) check(!g.allowed(static_cast<Feature>(i)), "disabled file: every feature refused");
        check(!request_allowed(g, "GET", "https://x.test/api/news") && !request_allowed(g, "POST", "https://x.test/auth/steam/ticket"),
              "disabled file: no request at all, even one no switch covers");
    }
    // ---- the player's choice: live in a second module, written to the file, read by the next start
    {
        const std::wstring name = fresh_name();
        Gate a(path(L"written.json"), name), b(path(L"written.json"), name);   // two DLLs of one process
        check(a.online_allowed() && b.online_allowed(), "two modules: allowed at start");
        const uint32_t r0 = b.revision();
        check(a.set_player_disabled(true), "set: the file is written");
        check(!b.online_allowed() && b.revision() != r0, "two modules: the other one sees Disable Online at once, revision moved");
        check(Gate::parse(get(path(L"written.json"))) == 1, "set: the file says disabled");
        const uint32_t r1 = b.revision();
        a.set_player_disabled(true);
        check(b.revision() == r1, "set: the same value again does not move the revision");
        Gate next(path(L"written.json"), fresh_name());   // the next start
        check(!next.online_allowed(), "next start: still disabled");
        b.set_player_disabled(false);
        check(a.online_allowed() && Gate::parse(get(path(L"written.json"))) == 0, "set off from the other module: both allowed, file says not");
        check(get(path(L"written.json.tmp")) == "<none>", "set: no temporary file left");
    }
    // ---- the file's folder is made when missing
    {
        Gate g(path(L"sub\\deep.json"), fresh_name());
        check(g.set_player_disabled(true) && Gate::parse(get(path(L"sub\\deep.json"))) == 1, "set: the folder is made");
    }
    // ---- a module that cannot share (no name): its own memory, the file still read
    {
        put(path(L"off2.json"), "{\"disable_online\":true}");
        Gate g(path(L"off2.json"), L"");
        check(!g.shared() && !g.online_allowed(), "no block: own memory, the file decides");
    }

    // ---- the server's switches
    {
        const std::wstring name = fresh_name();
        Gate a(path(L"missing.json"), name), b(path(L"missing.json"), name);
        a.test_set_server_off(bit(Feature::Doctor));
        check(!b.allowed(Feature::Doctor) && b.allowed(Feature::CombosBrowse) && b.online_allowed(), "server: doctor off, the rest on, seen by the other module");
        a.test_set_server_off(bit(Feature::DrillsBrowse));
        check(b.allowed(Feature::Doctor) && !b.allowed(Feature::DrillsBrowse) && !b.allowed(Feature::DrillsUpload) && b.allowed(Feature::CombosUpload),
              "server (tests' exact set): drills_browse off = its upload off");
        a.test_set_server_off(bit(Feature::CombosUpload));
        check(b.allowed(Feature::CombosBrowse) && !b.allowed(Feature::CombosUpload), "server: the upload alone off");
        const uint32_t r = b.revision();
        b.mark_server_off(Feature::Reports);
        check(!a.allowed(Feature::Reports) && !a.allowed(Feature::CombosUpload) && a.revision() != r, "server: a feature_off answer adds its switch");
        const uint32_t r2 = a.revision();
        b.mark_server_off(Feature::Reports);
        b.mark_server_off(Feature::None);
        check(a.revision() == r2, "server: the same switch again, or none, moves nothing");
        a.test_set_server_off(0xFFFFFFFFu);
        check(a.server_off_mask() == (1u << kFeatureCount) - 1, "server: unknown bits dropped");
        a.test_set_server_off(0);
        a.set_player_disabled(true);
        check(!b.allowed(Feature::CombosBrowse), "player: Disable Online wins over a server switch that is on");
        a.set_player_disabled(false);
        DeleteFileW(path(L"missing.json").c_str());
    }

    // ---- routes (the Worker's routeSwitch)
    {
        struct R { const char* m; const char* url; Feature f; };
        const R rs[] = {
            { "POST", "https://w.test/api/share", Feature::DrillsUpload },
            { "GET", "https://w.test/api/list?char=Ryu&sort=recent", Feature::DrillsBrowse },
            { "GET", "https://w.test/api/changes?since=1", Feature::DrillsBrowse },
            { "GET", "https://w.test/api/download/abc", Feature::DrillsBrowse },
            { "POST", "https://w.test/api/vote/abc", Feature::DrillsBrowse },
            { "POST", "https://w.test/api/combos/share", Feature::CombosUpload },
            { "GET", "https://w.test/api/combos?char=Ken", Feature::CombosBrowse },
            { "GET", "https://w.test/api/combos/download/cb_1", Feature::CombosBrowse },
            { "POST", "https://w.test/api/combos/vote/cb_1", Feature::CombosBrowse },
            { "GET", "https://w.test/api/doctor/cases", Feature::Doctor },
            { "POST", "https://w.test/api/doctor/prescription", Feature::Doctor },
            { "POST", "http://127.0.0.1:8790/api/doctor/case", Feature::Doctor },
            { "POST", "https://w.test/api/report", Feature::Reports },
            { "POST", "https://w.test/api/report/status", Feature::Reports },
            { "POST", "https://w.test/api/report/crash", Feature::Reports },
            { "POST", "https://w.test/auth/steam/ticket", Feature::None },
            { "GET", "https://w.test/api/me", Feature::None },
            { "GET", "https://w.test/api/news", Feature::None },
            { "GET", "https://w.test/api/features", Feature::None },
            { "GET", "https://w.test/api/reporting", Feature::None },
            { "GET", "https://github.com/Wael3rd/SF6-ModSuite/releases/latest/download/manifest.json", Feature::None },
            { "GET", "https://steamcommunity.com/profiles/1?xml=1", Feature::None },
            { "GET", "https://w.test/prefix/api/list", Feature::DrillsBrowse },
        };
        for (const R& r : rs) check(route_feature(r.m, r.url) == r.f, (std::string("route: ") + r.m + " " + r.url).c_str());
    }

    // ---- the server's answers
    {
        Gate g(L"", fresh_name());   // no file
        const char* list = "https://w.test/api/list?char=Ryu";
        check(on_answer(g, "GET", list, 200, "{\"items\":[]}") == Feature::None && g.allowed(Feature::DrillsBrowse), "answer: a normal 200 changes nothing");
        check(on_answer(g, "GET", list, 503, "<html>Service Unavailable</html>") == Feature::None && g.allowed(Feature::DrillsBrowse),
              "answer: a 503 that is not the switch changes nothing");
        check(on_answer(g, "POST", "https://w.test/api/share", 503,
                        "{\"error\":\"feature_off\",\"feature\":\"drills_browse\",\"message\":\"Shared drills are turned off for now.\"}") == Feature::DrillsBrowse &&
              !g.allowed(Feature::DrillsBrowse) && !g.allowed(Feature::DrillsUpload), "answer: 503 names its switch (drills_browse on a share)");
        check(on_answer(g, "POST", "https://w.test/api/combos/share", 503, "{\"error\": \"feature_off\", \"message\": \"x\"}") == Feature::CombosUpload &&
              !g.allowed(Feature::CombosUpload) && g.allowed(Feature::CombosBrowse), "answer: a Worker without the name: the route's switch");
        check(on_answer(g, "GET", "https://w.test/api/doctor/cases", 200, "{\"cases\":[],\"feature_off\":\"doctor\"}") == Feature::Doctor && !g.allowed(Feature::Doctor),
              "answer: the Doctor's empty 200 with feature_off");
        Gate h(L"", fresh_name());
        check(on_answer(h, "GET", "https://w.test/api/combos?char=Ken", 200, "{\"items\":[{\"name\":\"\\\"feature_off\\\":\\\"doctor\"}],\"feature_off\":\"x\"}") == Feature::None &&
              h.allowed(Feature::Doctor) && h.allowed(Feature::CombosBrowse), "answer: a player's text or a list route never switches anything");
        check(on_answer(h, "GET", "https://w.test/api/list", 503, "{\"error\":\"rate_limited\",\"feature\":\"doctor\"}") == Feature::None && h.allowed(Feature::Doctor),
              "answer: another 503 error never switches anything");
    }

    // ---- GET /api/features (the core asks it once per start: core/src/online.cpp)
    {
        uint32_t off = 77;
        check(parse_switches("{\"format\":\"sf6features-1\",\"features\":{\"drills_upload\":true,\"drills_browse\":true,\"combos_upload\":true,"
                             "\"combos_browse\":true,\"doctor\":true,\"reports\":true}}", &off) && off == 0, "switches: all on");
        check(parse_switches("{\"format\":\"sf6features-1\",\"features\":{\"drills_upload\":false,\"drills_browse\":false,\"combos_upload\":true,"
                             "\"combos_browse\":true,\"doctor\":false,\"reports\":true}}", &off) &&
              off == (bit(Feature::DrillsUpload) | bit(Feature::DrillsBrowse) | bit(Feature::Doctor)), "switches: the off ones, exactly");
        check(parse_switches("{ \"format\" : \"sf6features-1\" , \"features\" : { \"reports\" : false ,\n \"doctor\": 0 } }", &off) &&
              off == bit(Feature::Reports), "switches: spaces; a switch missing or not a boolean is on");
        off = 77;
        check(!parse_switches("{\"format\":\"sf6features-2\",\"features\":{\"doctor\":false}}", &off) && off == 77, "switches: another format: nothing taken");
        check(!parse_switches("<html>404 Not Found</html>", &off) && !parse_switches("", &off) && off == 77, "switches: an older Worker's 404, an empty body");
        Gate g(L"", fresh_name());
        check(parse_switches("{\"format\":\"sf6features-1\",\"features\":{\"combos_browse\":false}}", &off), "switches: combos_browse off read");
        const uint32_t r0 = g.revision();
        g.add_server_off(off);
        check(!g.allowed(Feature::CombosBrowse) && !g.allowed(Feature::CombosUpload) && g.allowed(Feature::Doctor) && g.revision() != r0,
              "switches: taken by the gate (combos_upload follows its list)");
    }

    // ---- within a session the server's set only grows (a late or stale "all on" answer never puts a switch back)
    {
        const std::wstring name = fresh_name();
        Gate a(L"", name), b(L"", name);
        b.mark_server_off(Feature::Doctor);                       // a feature_off answer
        uint32_t off = 77;
        check(parse_switches("{\"format\":\"sf6features-1\",\"features\":{\"drills_upload\":true,\"drills_browse\":true,\"combos_upload\":true,"
                             "\"combos_browse\":true,\"doctor\":true,\"reports\":true}}", &off) && off == 0, "grows: a stale answer, all on");
        const uint32_t r = a.revision();
        a.add_server_off(off);
        check(!a.allowed(Feature::Doctor) && !b.allowed(Feature::Doctor) && a.revision() == r, "grows: the all-on answer leaves doctor off, nothing moves");
        a.add_server_off(bit(Feature::Reports));
        check(!b.allowed(Feature::Reports) && !b.allowed(Feature::Doctor) && a.revision() != r, "grows: a new switch off is added to the old one");
        const uint32_t r2 = a.revision();
        a.add_server_off(bit(Feature::Reports));
        a.add_server_off(0);
        a.add_server_off(1u << 30);                                // an unknown bit: dropped
        check(a.revision() == r2 && a.server_off_mask() == (bit(Feature::Doctor) | bit(Feature::Reports)), "grows: the same, none or unknown bits move nothing");
    }

    // ---- the block's magic: a block of another layout under the same name is never read
    {
        const std::wstring name = fresh_name();
        HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, name.c_str());
        LONG* v = h ? static_cast<LONG*>(MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, 64)) : nullptr;
        check(v != nullptr, "magic: a foreign block made");
        if (v) { v[0] = 0x12345678; v[1] = 2; v[2] = 1; v[3] = 0x3F; v[4] = 9; }   // another layout: its words mean other things
        put(path(L"foreign.json"), "{\"disable_online\": false}");
        Gate g(path(L"foreign.json"), name);
        check(g.foreign() && !g.shared(), "magic: another magic: not shared, said foreign");
        check(g.online_allowed() && g.allowed(Feature::Doctor) && g.file_state() == 0, "magic: its words never read (its player word 1, its switches all off): the file decides");
        g.mark_server_off(Feature::Doctor);
        check(!g.allowed(Feature::Doctor) && v && v[3] == 0x3F, "magic: changes go to the module's own memory, the foreign block untouched");
        Gate fresh(path(L"foreign.json"), fresh_name());
        check(!fresh.foreign() && fresh.shared(), "magic: a fresh block is ours (not foreign)");
        if (v) UnmapViewOfFile(v);
        if (h) CloseHandle(h);
    }

    std::printf("online_gate_test: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
