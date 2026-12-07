// See update_push.hpp.
#define NOMINMAX
#include "update_push.hpp"

#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <random>
#include <thread>

#include "version.hpp"

#pragma comment(lib, "winhttp.lib")

bool push_version_ok(const std::string& v) {
    int dots = 0;
    if (v.empty() || v.size() > 24 || v.front() == '.' || v.back() == '.') return false;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '.') { if (v[i - 1] == '.') return false; ++dots; }
        else if (v[i] < '0' || v[i] > '9') return false;
    }
    return dots == 2;
}

// A JSON string value of `key`, without a parser: {"version":"1.69.0"} (the body is the server's, short and flat)
static std::string json_string(const std::string& body, const std::string& key) {
    const std::string k = "\"" + key + "\"";
    size_t p = body.find(k);
    if (p == std::string::npos) return "";
    p = body.find(':', p + k.size());
    if (p == std::string::npos) return "";
    p = body.find_first_not_of(" \t\r\n", p + 1);
    if (p == std::string::npos || body[p] != '"') return "";
    const size_t e = body.find('"', p + 1);
    return e == std::string::npos ? "" : body.substr(p + 1, e - p - 1);
}

double push_time_scale() {
    wchar_t sc[32];
    if (GetEnvironmentVariableW(L"SF6_MANAGER_UPDATES_SCALE", sc, 32)) { const double v = _wtof(sc); if (v >= 1.0) return v; }
    return 1.0;
}

std::string push_parse_version(const std::string& body) {
    const std::string v = json_string(body, "version");
    return push_version_ok(v) ? v : "";
}

namespace {

using Clock = std::chrono::steady_clock;

struct Url { std::wstring host, path; INTERNET_PORT port = 0; bool secure = true; bool ok = false; };

Url crack(const std::string& base, const std::string& path) {
    Url u;
    std::wstring w(base.begin(), base.end());
    while (!w.empty() && w.back() == L'/') w.pop_back();
    w += std::wstring(path.begin(), path.end());
    URL_COMPONENTS uc{sizeof uc};
    wchar_t host[256] = {}, p[512] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 255;
    uc.lpszUrlPath = p; uc.dwUrlPathLength = 511;
    if (!WinHttpCrackUrl(w.c_str(), (DWORD)w.size(), 0, &uc)) return u;
    if (uc.nScheme != INTERNET_SCHEME_HTTPS && uc.nScheme != INTERNET_SCHEME_HTTP) return u;
    u.host = host; u.path = p; u.port = uc.nPort; u.secure = uc.nScheme == INTERNET_SCHEME_HTTPS; u.ok = true;
    return u;
}

struct Handle {
    HINTERNET h = nullptr;
    Handle() = default;
    explicit Handle(HINTERNET x) : h(x) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { if (h) WinHttpCloseHandle(h); }
};

std::wstring user_agent() { return std::wstring(L"SF6-OVERDRIVE-Manager/") + std::wstring(kSorterVersion, kSorterVersion + strlen(kSorterVersion)); }

}  // namespace

struct UpdatePush::Shared {
    std::mutex m;
    std::condition_variable cv;
    bool quit = false;
    HWND target = nullptr;
    UINT msg = 0;
    HINTERNET ws = nullptr;           // the open socket (closed by stop() to wake the receive)
    double scale = 1.0;

    void post(WPARAM kind, const std::string& text) {
        auto* s = new std::string(text);
        if (!target || !PostMessageW(target, msg, kind, (LPARAM)s)) delete s;
    }
    void log(const std::string& line) { post(1, line); }
    bool wait(std::chrono::milliseconds ms) {   // false: asked to quit
        std::unique_lock<std::mutex> l(m);
        cv.wait_for(l, ms, [&] { return quit; });
        return !quit;
    }
    bool stopped() { std::lock_guard<std::mutex> l(m); return quit; }
    std::chrono::milliseconds scaled(double ms) const { return std::chrono::milliseconds((long long)std::max(1.0, ms / scale)); }
};

namespace {

using Shared = UpdatePush::Shared;

// GET /api/updates/latest: the version, "" when none or on any failure
std::string poll_latest(Shared& s, const std::string& base, std::string* why) {
    const Url u = crack(base, "/api/updates/latest");
    if (!u.ok) { *why = "bad address"; return ""; }
    Handle ses(WinHttpOpen(user_agent().c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!ses.h) { *why = "WinHttpOpen"; return ""; }
    WinHttpSetTimeouts(ses.h, 10000, 10000, 10000, 15000);
    Handle con(WinHttpConnect(ses.h, u.host.c_str(), u.port, 0));
    if (!con.h) { *why = "connect"; return ""; }
    Handle req(WinHttpOpenRequest(con.h, L"GET", u.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, u.secure ? WINHTTP_FLAG_SECURE : 0));
    if (!req.h) { *why = "request"; return ""; }
    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(req.h, nullptr)) {
        *why = "no answer (" + std::to_string(GetLastError()) + ")";
        return "";
    }
    DWORD status = 0, sz = sizeof status;
    WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    if (status == 204) return "";
    if (status != 200) { *why = "status " + std::to_string(status); return ""; }
    std::string body;
    char buf[1024];
    DWORD got = 0;
    while (body.size() < 4096 && WinHttpReadData(req.h, buf, sizeof buf, &got) && got) body.append(buf, got);
    return push_parse_version(body);   // published_at is a number (unix seconds): never needed
}

// One WebSocket session: true when it was opened (it ends when the server or the network closes it, or at stop)
bool socket_session(Shared& s, const std::string& base, std::string* why) {
    const Url u = crack(base, "/api/updates/ws");
    if (!u.ok) { *why = "bad address"; return false; }
    Handle ses(WinHttpOpen(user_agent().c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!ses.h) { *why = "WinHttpOpen"; return false; }
    WinHttpSetTimeouts(ses.h, 10000, 10000, 10000, 0);   // no receive timeout: the socket is quiet for minutes
    Handle con(WinHttpConnect(ses.h, u.host.c_str(), u.port, 0));
    if (!con.h) { *why = "connect"; return false; }
    Handle req(WinHttpOpenRequest(con.h, L"GET", u.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, u.secure ? WINHTTP_FLAG_SECURE : 0));
    if (!req.h) { *why = "request"; return false; }
    if (!WinHttpSetOption(req.h, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) { *why = "upgrade option"; return false; }
    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(req.h, nullptr)) {
        *why = "no answer (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    HINTERNET ws = WinHttpWebSocketCompleteUpgrade(req.h, 0);
    if (!ws) { *why = "upgrade refused (" + std::to_string(GetLastError()) + ")"; return false; }
    {
        std::lock_guard<std::mutex> l(s.m);
        if (s.quit) { WinHttpCloseHandle(ws); return false; }
        s.ws = ws;
    }
    s.log("push: connected");
    // the ping, from its own thread (a send and a receive may be on the way together)
    std::mutex pm;
    std::condition_variable pcv;
    bool over = false;
    std::thread pinger([&] {
        for (;;) {
            std::unique_lock<std::mutex> l(pm);
            if (pcv.wait_for(l, s.scaled(4 * 60 * 1000.0), [&] { return over; })) return;
            l.unlock();
            const char ping[] = "ping";
            WinHttpWebSocketSend(ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (PVOID)ping, 4);
        }
    });
    std::string msg;
    for (;;) {
        char buf[2048];
        DWORD got = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type{};
        const DWORD r = WinHttpWebSocketReceive(ws, buf, sizeof buf, &got, &type);
        if (r != NO_ERROR) { *why = "socket error " + std::to_string(r); break; }
        if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) { *why = "closed by the server"; break; }
        if (type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE || type == WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE) { msg.clear(); continue; }
        if (msg.size() + got <= 4096) msg.append(buf, got); else msg.clear();
        if (type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) continue;
        if (json_string(msg, "type") == "latest") {
            const std::string v = push_parse_version(msg);
            if (!v.empty()) { s.log("push: the server says the latest is " + v); s.post(0, v); }
        }                                      // "pong" and anything else: nothing to do
        msg.clear();
    }
    { std::lock_guard<std::mutex> l(pm); over = true; }
    pcv.notify_all();
    pinger.join();
    bool close_it = false;
    {
        std::lock_guard<std::mutex> l(s.m);
        close_it = s.ws == ws;     // else stop() closed it already
        s.ws = nullptr;
    }
    if (close_it) WinHttpCloseHandle(ws);
    return true;
}

void run(std::shared_ptr<Shared> sp) {
    Shared& s = *sp;
    std::string base = kUpdatesUrl;
    wchar_t env[512];
    if (GetEnvironmentVariableW(L"SF6_MANAGER_UPDATES_URL", env, 512) && env[0]) {
        base.clear();
        for (wchar_t* c = env; *c; ++c) base.push_back((char)*c);   // an address: ASCII
    }
    s.scale = push_time_scale();
    std::mt19937 rng{std::random_device{}()};
    double backoff = 30000.0;                       // 30 s, doubling up to 10 min
    auto last_poll = Clock::now() - std::chrono::hours(24);
    const auto poll_every = s.scaled(30 * 60 * 1000.0);
    while (!s.stopped()) {
        std::string why;
        const bool was_open = socket_session(s, base, &why);
        if (s.stopped()) return;
        s.log(std::string("push: ") + (was_open ? "disconnected: " : "not connected: ") + why);
        if (was_open) backoff = 30000.0;
        // down: wait (with jitter), asking /latest now and then
        const double jitter = std::uniform_real_distribution<double>(0.0, backoff * 0.25)(rng);
        auto until = Clock::now() + s.scaled(backoff + jitter);
        backoff = std::min(backoff * 2.0, 600000.0);
        while (!s.stopped()) {
            if (Clock::now() - last_poll >= poll_every) {
                last_poll = Clock::now();
                std::string pw;
                const std::string v = poll_latest(s, base, &pw);
                if (!v.empty()) { s.log("push: polled /latest: " + v); s.post(0, v); }
                else if (!pw.empty()) s.log("push: poll failed: " + pw);
            }
            const auto left = until - Clock::now();
            if (left <= std::chrono::milliseconds(0)) break;
            const auto next_poll = last_poll + poll_every - Clock::now();
            if (!s.wait(std::max(std::chrono::milliseconds(1), std::chrono::duration_cast<std::chrono::milliseconds>(std::min(left, next_poll))))) return;
        }
    }
}

}  // namespace

void UpdatePush::start(HWND target, UINT msg) {
    s_ = std::make_shared<Shared>();
    s_->target = target;
    s_->msg = msg;
    std::thread([s = s_] { run(s); }).detach();
}

void UpdatePush::stop() {
    if (!s_) return;
    std::lock_guard<std::mutex> l(s_->m);
    s_->quit = true;
    s_->target = nullptr;
    if (s_->ws) { WinHttpCloseHandle(s_->ws); s_->ws = nullptr; }   // wakes a receive
    s_->cv.notify_all();
}
