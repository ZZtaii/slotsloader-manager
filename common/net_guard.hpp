// net_guard.hpp -- what every module that talks to the Community server (or shows what comes from it) checks, in ONE place.
// Header only, no dependency beyond the standard library, no game and no export of the core: each module includes it.
//   1. id_ok / file_name_ok   a server-given string is put into a path only after this check (traversal, absolute and UNC
//                             paths, NUL, Windows device names, hidden files)
//   2. escape_rich            a server-given or player-given text shown in the game: the game's rich-text tags cannot start
//                             (the mods' own tags are added by code AFTER the escape, never inside the escaped text).
//                             The depth-limited JSON parse of every network body is in net_json.hpp.
//   3. parse_url / transport_ok / credentials_ok / picture_url_ok
//                             https only (plain http only to this PC: the offline tests' mock server), credentials only to
//                             the configured server's own host, a picture only from that host or the project's GitHub.
// Offline tests: common/tests/net_guard_test.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace sf6net {

namespace detail {
inline char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
inline bool ieq(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (lower(a[i]) != lower(b[i])) return false;
    return true;
}
inline bool is_digit(char c) { return c >= '0' && c <= '9'; }
inline bool is_alnum(char c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
}  // namespace detail

// ---------------------------------------------------------------- 1. names that become files

// CON, PRN, AUX, NUL, COM0-9, LPT0-9, CONIN$, CONOUT$: Windows opens a device, not a file, whatever the extension
// ("NUL.json", "com1.txt"); the part before the first dot decides, trailing spaces ignored.
inline bool is_device_name(std::string_view name) {
    size_t dot = name.find('.');
    std::string_view stem = name.substr(0, dot);
    while (!stem.empty() && stem.back() == ' ') stem.remove_suffix(1);
    if (detail::ieq(stem, "CON") || detail::ieq(stem, "PRN") || detail::ieq(stem, "AUX") || detail::ieq(stem, "NUL") ||
        detail::ieq(stem, "CONIN$") || detail::ieq(stem, "CONOUT$") || detail::ieq(stem, "CLOCK$")) return true;
    if (stem.size() == 4 && (detail::ieq(stem.substr(0, 3), "COM") || detail::ieq(stem.substr(0, 3), "LPT")) && detail::is_digit(stem[3])) return true;
    return false;
}

// An id the server made (cb_<hex>, a case id, a replay id ...), the only kind of server text put into a path: not empty, at most
// max_len bytes, only [A-Za-z0-9_.-], not "." / "..", no leading dot, not a device name, no trailing dot.
inline bool id_ok(std::string_view id, size_t max_len = 64) {
    if (id.empty() || id.size() > max_len) return false;
    for (const char c : id) if (!(detail::is_alnum(c) || c == '_' || c == '-' || c == '.')) return false;
    if (id[0] == '.' || id.back() == '.') return false;       // ".", "..", hidden files, "x." (Windows drops the dot)
    return !is_device_name(id);
}

// A file name the mod builds from a title (the caller kept [A-Za-z0-9 _.-]): a bare name, not hidden, not one of the mod's own
// files (a leading '_': _erased, _names, _reversal_rows ...), not a device. The leading '_', '.', ' ' are removed first.
// "" when nothing is left.
inline std::string safe_stem(std::string_view s, size_t max_len = 100) {
    size_t a = 0;
    while (a < s.size() && (s[a] == '_' || s[a] == '.' || s[a] == ' ')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == '.' || s[b - 1] == ' ')) --b;
    std::string out(s.substr(a, b - a));
    if (out.size() > max_len) out.resize(max_len);
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    if (out.empty() || is_device_name(out)) return std::string();
    return out;
}

// ---------------------------------------------------------------- 2. text shown in the game

// The game's rich text starts at '<' (tags) and its key / icon marks at '[': both become parentheses, so a player's name cannot
// draw a fake "<color 66DD66>[V]</color>". Tabs become spaces, other controls go, a carriage return goes (a space when
// newlines are flattened). keep_newlines: a text of several lines (a description) keeps its '\n'; else a line break is a space.
inline std::string escape_rich(std::string_view s, bool keep_newlines = false) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '<' || c == '[') out += '(';
        else if (c == '>' || c == ']') out += ')';
        else if (c == '\n') out += keep_newlines ? '\n' : ' ';
        else if (c == '\r') { if (!keep_newlines) out += ' '; }
        else if (c == '\t') out += ' ';
        else if (u < 0x20 || u == 0x7F) continue;
        else out += c;
    }
    return out;
}

// ---------------------------------------------------------------- 3. addresses

struct Url {
    bool ok = false;
    bool secure = false;     // https
    std::string host;        // lower case, an IPv6 literal without its brackets
    int port = 0;            // 443 / 80 when the address gives none
    std::string path;        // from the first '/', "/" when none (the query stays)
};

inline Url parse_url(std::string_view u) {
    Url r;
    if (u.size() > 2048) return r;
    for (const char c : u) if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) == 0x7F || c == '\\') return r;
    size_t p = 0;
    if (u.size() >= 8 && detail::ieq(u.substr(0, 8), "https://")) { r.secure = true; p = 8; }
    else if (u.size() >= 7 && detail::ieq(u.substr(0, 7), "http://")) { p = 7; }
    else return r;
    size_t end = u.find_first_of("/?#", p);
    if (end == std::string_view::npos) end = u.size();
    std::string_view auth = u.substr(p, end - p);
    if (auth.empty() || auth.find('@') != std::string_view::npos) return r;       // no user:pass@host: the host could be another one
    std::string_view host = auth, port;
    if (auth[0] == '[') {
        const size_t rb = auth.find(']');
        if (rb == std::string_view::npos) return r;
        host = auth.substr(1, rb - 1);
        if (rb + 1 < auth.size()) { if (auth[rb + 1] != ':') return r; port = auth.substr(rb + 2); }
    } else {
        const size_t colon = auth.rfind(':');
        if (colon != std::string_view::npos) { host = auth.substr(0, colon); port = auth.substr(colon + 1); }
    }
    if (host.empty()) return r;
    for (const char c : host) if (!(detail::is_alnum(c) || c == '.' || c == '-' || c == ':')) return r;
    for (const char c : host) r.host += detail::lower(c);
    while (!r.host.empty() && r.host.back() == '.' && r.host != ".") r.host.pop_back();   // "example.com." is example.com
    if (r.host.empty()) return r;
    int pn = r.secure ? 443 : 80;
    if (!port.empty() || (auth.size() && auth.back() == ':' && auth[0] != '[')) {
        if (port.empty() || port.size() > 5) return r;
        pn = 0;
        for (const char c : port) { if (!detail::is_digit(c)) return r; pn = pn * 10 + (c - '0'); }
        if (pn < 1 || pn > 65535) return r;
    }
    r.port = pn;
    r.path = end < u.size() ? std::string(u.substr(end)) : std::string("/");
    if (r.path[0] != '/') r.path = "/" + r.path;
    r.ok = true;
    return r;
}

// this PC only: the offline tests' mock server
inline bool is_loopback_host(std::string_view host) {
    if (host == "localhost" || host == "::1") return true;
    if (host.size() >= 4 && host.substr(0, 4) == "127.") {
        int dots = 0;
        for (const char c : host) { if (c == '.') ++dots; else if (!detail::is_digit(c)) return false; }
        return dots == 3;
    }
    return false;
}

// https, or plain http to this PC only
inline bool transport_ok(const Url& u) { return u.ok && (u.secure || is_loopback_host(u.host)); }
inline bool transport_ok(std::string_view url) { return transport_ok(parse_url(url)); }

// the configured server's address (api_base): an address with a scheme the rule above accepts
inline bool base_ok(std::string_view base) { return transport_ok(parse_url(base)); }

// A request may carry the key and the token only when the transport is allowed and it goes to the host and port of the
// configured server's address.
inline bool credentials_ok(std::string_view url, std::string_view api_base) {
    const Url u = parse_url(url), b = parse_url(api_base);
    return transport_ok(u) && transport_ok(b) && u.host == b.host && u.port == b.port && u.secure == b.secure;
}

// A picture the game downloads itself: https only, on the server's own host or the project's GitHub hosts.
inline bool picture_url_ok(std::string_view url, std::string_view api_base) {
    if (url.size() > 512) return false;
    const Url u = parse_url(url);
    if (!u.ok || !u.secure || u.port != 443) return false;
    static const char* const kHosts[] = { "raw.githubusercontent.com", "github.com", "objects.githubusercontent.com", "user-images.githubusercontent.com" };
    for (const char* h : kHosts) if (u.host == h) return true;
    const Url b = parse_url(api_base);
    return b.ok && b.secure && b.port == 443 && u.host == b.host;
}

}  // namespace sf6net
