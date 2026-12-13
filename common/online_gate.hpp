// online_gate.hpp -- "may this online feature of OVERDRIVE EDITION run now?": ONE answer, shared by every DLL of the suite.
// Header only (Windows and the standard library), no export of the Native Core: the Slots Loader's plugin (the updater compiled into
// it) asks it with no core installed.
//
// Two states decide; both are shared by every module of the game's process:
//   1. the player's "Disable Online" (the Native Core's row in Options > Interface > Other Settings, core/src/online.cpp), kept in
//      reframework/data/sf6core/online.json {"disable_online": true}. Read on the first question of the session, so before any
//      request can leave, then followed live.
//   2. the Community server's switches (the Worker's features.js, v20): drills_upload, drills_browse, combos_upload, combos_browse,
//      doctor, reports. The core asks them once per start (GET /api/features); any module whose request is answered feature_off
//      sets that switch off at once (on_answer). Within a session the set only GROWS (add_server_off ORs): a late or stale answer
//      saying "on" (another Worker isolate's 30 s cache) never puts back a switch a feature_off answer turned off. A switch turned
//      back on shows at the next start.
// allowed(f) = the player has not disabled online AND the server has not switched f off (drills_upload also needs drills_browse,
// combos_upload combos_browse, as on the server). Unknown (no answer yet, file missing or unreadable, no shared block) = allowed:
// the behaviour before this gate.
//
// The shared block is a named page of this process's memory (CreateFileMapping "Local\SF6OverdriveOnline-<pid>"), opened by each
// DLL that includes this header on its first question and kept for the process's life. Its first word is kMagic: a block that
// holds another magic (a later layout under the same name) is never read; that module keeps its own memory (foreign(), logged by the
// core) and reads online.json itself. A question is two atomic reads (a screen
// may ask every frame): no thread, no timer, no file watched. revision() moves with every change, so a screen can keep its last
// decision and look again only when it moved.
// Every module's request helper asks request_allowed(method, url) before it sends anything (its one choke point: a call site
// cannot leak a request) and gives the answer to on_answer().
// Offline tests: common/tests/online_gate_test.cpp.
#pragma once
#include <windows.h>   // (the including module's own settings: WIN32_LEAN_AND_MEAN, NOMINMAX are left to it)

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>

namespace sf6online {

// The server's switches, in the Worker's order (features.js FEATURES). None: a request no switch covers (the player's choice alone).
enum class Feature : int { None = -1, DrillsUpload = 0, DrillsBrowse, CombosUpload, CombosBrowse, Doctor, Reports, Count };
constexpr int kFeatureCount = static_cast<int>(Feature::Count);
inline const char* feature_name(Feature f) {
    static const char* const kNames[kFeatureCount] = { "drills_upload", "drills_browse", "combos_upload", "combos_browse", "doctor", "reports" };
    const int i = static_cast<int>(f);
    return i >= 0 && i < kFeatureCount ? kNames[i] : "online";
}
inline Feature feature_by_name(std::string_view s) {
    for (int i = 0; i < kFeatureCount; ++i) if (s == feature_name(static_cast<Feature>(i))) return static_cast<Feature>(i);
    return Feature::None;
}
// the switch a feature also needs (the server's REQUIRES): an upload needs its list
inline Feature parent_of(Feature f) {
    return f == Feature::DrillsUpload ? Feature::DrillsBrowse : f == Feature::CombosUpload ? Feature::CombosBrowse : Feature::None;
}
inline uint32_t bit(Feature f) { const int i = static_cast<int>(f); return i >= 0 && i < kFeatureCount ? (1u << i) : 0u; }

// ---------------------------------------------------------------- the routes (the Worker's routeSwitch, features.js)

namespace detail {
inline bool starts(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.compare(0, p.size(), p) == 0; }
// the path of a url from its "/api/" (the server's address may carry a path of its own); query and fragment dropped. "" = none.
inline std::string_view api_path(std::string_view url) {
    const size_t at = url.find("/api/");
    if (at == std::string_view::npos) return {};
    std::string_view p = url.substr(at);
    const size_t end = p.find_first_of("?#");
    return end == std::string_view::npos ? p : p.substr(0, end);
}
// the string value of "key" in a flat JSON body ("" = none). Only the server's own answers are read this way, and only to switch
// something OFF: a misread can never turn a feature on. A quote inside a string value comes escaped (\"), so a player's text in
// the body cannot fake a key.
inline std::string string_of(std::string_view body, std::string_view key) {
    const std::string k = "\"" + std::string(key) + "\"";
    size_t at = body.find(k);
    while (at != std::string_view::npos) {
        size_t i = at + k.size();
        while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) ++i;
        if (i < body.size() && body[i] == ':') {
            ++i;
            while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) ++i;
            if (i < body.size() && body[i] == '"') {
                const size_t end = body.find('"', i + 1);
                if (end != std::string_view::npos && end - i - 1 <= 64) return std::string(body.substr(i + 1, end - i - 1));
            }
            return {};
        }
        at = body.find(k, at + 1);
    }
    return {};
}
// the boolean value of "key": 1 true, 0 false, -1 none (absent, or not a boolean)
inline int bool_of(std::string_view body, std::string_view key) {
    const std::string k = "\"" + std::string(key) + "\"";
    for (size_t at = body.find(k); at != std::string_view::npos; at = body.find(k, at + 1)) {
        size_t i = at + k.size();
        while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) ++i;
        if (i >= body.size() || body[i] != ':') continue;
        ++i;
        while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) ++i;
        if (body.compare(i, 4, "true") == 0) return 1;
        if (body.compare(i, 5, "false") == 0) return 0;
        return -1;
    }
    return -1;
}
}  // namespace detail

// GET /api/features's answer {"format":"sf6features-1","features":{"drills_upload":true,...}} (the Worker's handlePublicFeatures)
// -> the switches that are off (a bit per Feature). A switch missing or not a boolean: on. False: not that format (nothing to take).
inline bool parse_switches(std::string_view body, uint32_t* off_mask) {
    if (detail::string_of(body, "format") != "sf6features-1" || body.find("\"features\"") == std::string_view::npos) return false;
    uint32_t off = 0;
    for (int i = 0; i < kFeatureCount; ++i)
        if (detail::bool_of(body, feature_name(static_cast<Feature>(i))) == 0) off |= bit(static_cast<Feature>(i));
    *off_mask = off;
    return true;
}

// The switch a request of the Community server depends on. The client is stricter than the server where the screens that send a
// request are gone with the switch (a combos route other than share = the list's; every /api/report* = Report a bug's window).
inline Feature route_feature(std::string_view method, std::string_view url) {
    using detail::starts;
    const std::string_view p = detail::api_path(url);
    if (p.empty()) return Feature::None;
    const bool post = method == "POST";
    if (post && p == "/api/share") return Feature::DrillsUpload;
    if (p == "/api/list" || p == "/api/changes" || starts(p, "/api/download/") || starts(p, "/api/vote/") || starts(p, "/api/delete/"))
        return Feature::DrillsBrowse;
    if (post && p == "/api/combos/share") return Feature::CombosUpload;
    if (p == "/api/combos" || starts(p, "/api/combos/")) return Feature::CombosBrowse;
    if (starts(p, "/api/doctor/")) return Feature::Doctor;
    if (p == "/api/report" || starts(p, "/api/report/")) return Feature::Reports;
    return Feature::None;
}

// ---------------------------------------------------------------- the shared state

class Gate {
public:
    // file: the player's choice (online.json); name: the shared block's name ("" = this module's own memory only)
    Gate(std::wstring file, std::wstring name) : file_(std::move(file)), name_(std::move(name)) {}
    Gate(const Gate&) = delete;
    Gate& operator=(const Gate&) = delete;

    // the player has not turned Disable Online on
    bool online_allowed() { return load(block()->player_off) == 0; }
    // online allowed and the server has not switched f (nor the switch it needs) off. Feature::None: the player's choice alone.
    bool allowed(Feature f) {
        Block* b = block();
        if (load(b->player_off) != 0) return false;
        const uint32_t off = static_cast<uint32_t>(load(b->server_off));
        return !(off & bit(f)) && !(off & bit(parent_of(f)));
    }
    // moves with every change of either state
    uint32_t revision() { return static_cast<uint32_t>(load(block()->rev)); }
    bool player_disabled() { return !online_allowed(); }
    uint32_t server_off_mask() { return static_cast<uint32_t>(load(block()->server_off)); }

    // The player's choice, applied at once in every module and written to online.json (false: the file could not be written; the
    // choice still holds for this session).
    bool set_player_disabled(bool on) {
        Block* b = block();
        if (InterlockedExchange(&b->player_off, on ? 1 : 0) != (on ? 1 : 0)) InterlockedIncrement(&b->rev);
        return write_file(on);
    }
    // The server's answer to GET /api/features: these switches off too (a bit per Feature). ORed: never turns a switch back on.
    void add_server_off(uint32_t off_mask) {
        Block* b = block();
        off_mask &= (1u << kFeatureCount) - 1;
        if (!off_mask) return;
        const uint32_t before = static_cast<uint32_t>(InterlockedOr(&b->server_off, static_cast<LONG>(off_mask)));
        if ((before | off_mask) != before) InterlockedIncrement(&b->rev);
    }
    // Tests only (the game never calls it): exactly these switches off, the others back on
    void test_set_server_off(uint32_t off_mask) {
        Block* b = block();
        off_mask &= (1u << kFeatureCount) - 1;
        if (static_cast<uint32_t>(InterlockedExchange(&b->server_off, static_cast<LONG>(off_mask))) != off_mask) InterlockedIncrement(&b->rev);
    }
    // A request was answered feature_off: that switch is off for the session
    void mark_server_off(Feature f) {
        const uint32_t m = bit(f);
        if (!m) return;
        Block* b = block();
        if (!(static_cast<uint32_t>(InterlockedOr(&b->server_off, static_cast<LONG>(m))) & m)) InterlockedIncrement(&b->rev);
    }

    // The block is shared with the other modules (false: this module's own memory, the file read once)
    bool shared() { block(); return shared_; }
    // The named block held another magic (another layout): not read, this module's own memory instead (shared() false)
    bool foreign() { block(); return foreign_; }
    // what online.json held at the first question: 1 disabled, 0 not, -1 missing or unreadable (= allowed); a module that found the block
    // already made (read_here() false) knows only the block's word: 1 or 0, never -1
    int file_state() { block(); return file_state_; }
    // this module read online.json itself (false: another module of the process made the block first)
    bool read_here() { block(); return read_here_; }
    const std::wstring& file() const { return file_; }

    // the file's text -> 1 disabled, 0 not, -1 unreadable (pure, for the tests)
    static int parse(std::string_view text) {
        const size_t at = text.find("\"disable_online\"");
        if (at == std::string_view::npos) return -1;
        size_t i = at + 16;
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n')) ++i;
        if (i >= text.size() || text[i] != ':') return -1;
        ++i;
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n')) ++i;
        if (text.compare(i, 4, "true") == 0) return 1;
        if (text.compare(i, 5, "false") == 0) return 0;
        return -1;
    }

private:
    struct Block {
        volatile LONG magic;       // kMagic once made
        volatile LONG init;        // 0 nobody yet, 1 a module is reading online.json, 2 ready
        volatile LONG player_off;  // 1 = Disable Online is on
        volatile LONG server_off;  // a bit per Feature the server switched off
        volatile LONG rev;         // + 1 at every change
    };
    static constexpr LONG kMagic = 0x4E4F3653;   // "S6ON"

    static LONG load(volatile LONG& v) { return InterlockedCompareExchange(&v, 0, 0); }

    Block* block() {
        Block* b = block_.load(std::memory_order_acquire);
        if (b) return b;
        std::lock_guard<std::mutex> lk(mx_);
        b = block_.load(std::memory_order_relaxed);
        if (b) return b;
        b = start(open());
        block_.store(b, std::memory_order_release);
        return b;
    }
    Block* open() {
        if (!name_.empty()) {
            HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, name_.c_str());
            if (h) {
                void* v = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Block));
                if (v) { shared_ = true; return static_cast<Block*>(v); }   // the handle stays open: the block lives as long as the process
                CloseHandle(h);
            }
        }
        shared_ = false;
        return &own_;
    }
    // The first module reads online.json into the block; the others wait for it (a file of a few bytes), at most about 2 s: a reader
    // that never finished is replaced by a read of their own.
    // A block whose first word is neither 0 (being made) nor kMagic: another layout, never read (own_ instead)
    static bool other_layout(Block* b) { const LONG m = load(b->magic); return m != 0 && m != kMagic; }
    Block* own_block() {
        shared_ = false;
        foreign_ = true;
        file_state_ = read_file();
        read_here_ = true;
        own_.player_off = file_state_ == 1 ? 1 : 0;
        own_.magic = kMagic;
        own_.init = 2;
        return &own_;
    }
    Block* start(Block* b) {
        if (b != &own_ && other_layout(b)) return own_block();
        if (load(b->init) == 2) {
            if (load(b->magic) != kMagic) return own_block();   // (a block marked ready by another layout)
            file_state_ = load(b->player_off) ? 1 : 0;
            return b;
        }
        if (InterlockedCompareExchange(&b->init, 1, 0) == 0) {
            file_state_ = read_file();
            read_here_ = true;
            InterlockedExchange(&b->player_off, file_state_ == 1 ? 1 : 0);
            InterlockedExchange(&b->magic, kMagic);
            InterlockedExchange(&b->init, 2);
            return b;
        }
        for (int i = 0; i < 2000 && load(b->init) != 2 && !other_layout(b); ++i) Sleep(i < 50 ? 0 : 1);
        if (other_layout(b)) return own_block();
        if (load(b->init) != 2) {
            file_state_ = read_file();
            read_here_ = true;
            InterlockedExchange(&b->player_off, file_state_ == 1 ? 1 : 0);
            InterlockedExchange(&b->magic, kMagic);
            InterlockedExchange(&b->init, 2);
            return b;
        }
        if (load(b->magic) != kMagic) return own_block();
        file_state_ = load(b->player_off) ? 1 : 0;
        return b;
    }
    int read_file() const {
        HANDLE f = CreateFileW(file_.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return -1;
        char buf[4096];
        DWORD got = 0;
        const BOOL ok = ReadFile(f, buf, sizeof buf, &got, nullptr);
        CloseHandle(f);
        if (!ok) return -1;
        return parse(std::string_view(buf, got));
    }
    // written whole beside it, then moved over it: a reader never sees half a file
    bool write_file(bool on) const {
        const size_t slash = file_.find_last_of(L"\\/");
        if (slash != std::wstring::npos) CreateDirectoryW(file_.substr(0, slash).c_str(), nullptr);
        const std::wstring tmp = file_ + L".tmp";
        HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        const char* text = on ? "{\n    \"disable_online\": true\n}\n" : "{\n    \"disable_online\": false\n}\n";
        DWORD put = 0;
        const DWORD n = static_cast<DWORD>(std::strlen(text));
        const BOOL ok = WriteFile(f, text, n, &put, nullptr) && put == n;
        CloseHandle(f);
        if (!ok || !MoveFileExW(tmp.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tmp.c_str());
            return false;
        }
        return true;
    }

    std::wstring file_, name_;
    std::mutex mx_;
    std::atomic<Block*> block_{nullptr};
    Block own_{};
    bool shared_ = false;
    bool foreign_ = false;
    bool read_here_ = false;
    int file_state_ = -1;
};

namespace detail {
inline std::wstring game_folder() {
    std::wstring exe(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
        if (n == 0) return L".";
        if (n < exe.size()) { exe.resize(n); break; }
        exe.resize(exe.size() * 2);
    }
    const size_t slash = exe.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : exe.substr(0, slash);
}
}  // namespace detail

// this module's view of the process's gate
inline Gate& gate() {
    static Gate g(detail::game_folder() + L"\\reframework\\data\\sf6core\\online.json",
                  L"Local\\SF6OverdriveOnline-" + std::to_wstring(GetCurrentProcessId()));
    return g;
}

inline bool online_allowed() { return gate().online_allowed(); }
inline bool allowed(Feature f) { return gate().allowed(f); }
inline uint32_t revision() { return gate().revision(); }

// A request may leave: the player has not disabled online and the switch of its route (route_feature) is not off.
inline bool request_allowed(Gate& g, std::string_view method, std::string_view url, Feature* out = nullptr) {
    const Feature f = route_feature(method, url);
    if (out) *out = f;
    return g.allowed(f);
}
inline bool request_allowed(std::string_view method, std::string_view url, Feature* out = nullptr) {
    return request_allowed(gate(), method, url, out);
}

// The server's answer to a request: 503 {"error":"feature_off","feature":"<name>"} (a Worker before the name: the route's switch),
// or a Doctor's Office read answered 200 with "feature_off":"doctor". Sets that switch off; the switch, or None.
inline Feature on_answer(Gate& g, std::string_view method, std::string_view url, int status, std::string_view body) {
    Feature f = Feature::None;
    if (status == 503 && detail::string_of(body, "error") == "feature_off") {
        f = feature_by_name(detail::string_of(body, "feature"));
        if (f == Feature::None) f = route_feature(method, url);
    } else if (status == 200 && route_feature(method, url) == Feature::Doctor && detail::string_of(body, "feature_off") == "doctor") {
        f = Feature::Doctor;
    }
    if (f != Feature::None) g.mark_server_off(f);
    return f;
}
inline Feature on_answer(std::string_view method, std::string_view url, int status, std::string_view body) {
    return on_answer(gate(), method, url, status, body);
}

}  // namespace sf6online
