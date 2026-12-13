// net_guard_test.cpp -- offline tests of common/net_guard.hpp and common/net_json.hpp (no game, no network, no file).
// Build and run: common\tests\build_net_guard_test.bat
#include <cstdio>
#include <string>

#include "../net_guard.hpp"
#include "../net_json.hpp"

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; std::printf("  FAIL %s\n", what); }
}

int main() {
    using namespace sf6net;

    // ---- ids that become file names
    check(id_ok("cb_0123abcd") && id_ok("a-b_c.d") && id_ok("case1.v2"), "ids: the usual ones");
    check(!id_ok("") && !id_ok(".") && !id_ok("..") && !id_ok(".hidden") && !id_ok("x."), "ids: empty, dots, hidden, trailing dot");
    check(!id_ok("../x") && !id_ok("..\\x") && !id_ok("a/b") && !id_ok("a\\b") && !id_ok("C:x") && !id_ok("C:\\x") && !id_ok("\\\\srv\\share\\x") && !id_ok("/abs"), "ids: traversal, absolute, UNC, drive");
    check(!id_ok(std::string("a\0b", 3)) && !id_ok(std::string("a\0", 2)), "ids: an embedded NUL");
    check(!id_ok("a b") && !id_ok("a:b") && !id_ok("a*b") && !id_ok("a?b") && !id_ok("a\"b") && !id_ok("a<b") && !id_ok("a|b") && !id_ok("é"), "ids: other characters");
    check(id_ok(std::string(64, 'a')) && !id_ok(std::string(65, 'a')) && id_ok(std::string(100, 'a'), 128), "ids: bounded length");
    for (const char* d : { "CON", "con", "NUL", "nul.json", "Aux", "PRN.txt", "COM1", "com9.json", "LPT3", "lpt1.x", "CONIN$", "CONOUT$", "NUL.tar.gz" })
        check(!id_ok(d) && is_device_name(d), (std::string("ids: device ") + d).c_str());
    check(id_ok("CONSOLE") && id_ok("COM10") && id_ok("NULL") && id_ok("com") && id_ok("LPT"), "ids: names that only look like devices");

    // ---- file names built from a title
    check(safe_stem("_erased") == "erased" && safe_stem("_names") == "names" && safe_stem("_reversal_rows") == "reversal_rows", "stem: the mod's own files lose the leading underscore");
    check(safe_stem("..hidden") == "hidden" && safe_stem(" a ") == "a" && safe_stem("a. ") == "a", "stem: leading dots, spaces and a trailing dot");
    check(safe_stem("CON").empty() && safe_stem("nul.x").empty() && safe_stem("___").empty() && safe_stem("...").empty() && safe_stem("").empty(), "stem: devices and nothing left");
    check(safe_stem(std::string(300, 'a')).size() == 100, "stem: bounded");

    // ---- rich text
    check(escape_rich("<color 66DD66>[V]</color>Eve") == "(color 66DD66)(V)(/color)Eve", "escape: a fake verified mark is plain text");
    check(escape_rich("a\nb\r\nc\td") == "a b  c d" && escape_rich("a\nb\r\nc", true) == "a\nb\nc", "escape: line breaks");
    check(escape_rich(std::string("a\x01" "b\x7f" "c")) == "abc", "escape: controls go");
    check(escape_rich("plain é 日本") == "plain é 日本", "escape: other text unchanged");

    // ---- addresses
    check(parse_url("https://api.example.com/x?y=1").ok && parse_url("https://api.example.com/x?y=1").host == "api.example.com" && parse_url("https://api.example.com").path == "/", "url: https");
    check(parse_url("https://API.Example.COM:8443/p").port == 8443 && parse_url("https://a.b").port == 443 && parse_url("http://127.0.0.1:8790").port == 8790, "url: ports, lower case");
    check(!parse_url("ftp://x").ok && !parse_url("//x").ok && !parse_url("https://").ok && !parse_url("https://a b").ok && !parse_url("https://a\\b").ok, "url: schemes and junk");
    check(!parse_url("https://user:pw@evil.com/").ok && !parse_url("https://good.com@evil.com/").ok, "url: no user info (the host could be another one)");
    check(!parse_url("https://a.com:99999/").ok && !parse_url("https://a.com:x/").ok && !parse_url("https://a.com:/").ok, "url: bad ports");
    check(transport_ok("https://api.example.com") && !transport_ok("http://api.example.com") && !transport_ok("http://127.0.0.1.evil.com") && !transport_ok("http://localhost.evil.com"), "transport: https, or http to this PC only");
    check(transport_ok("http://127.0.0.1:8790") && transport_ok("http://localhost:1") && transport_ok("http://[::1]:5/") && transport_ok("http://127.5.5.5"), "transport: loopback");
    check(base_ok("https://api.example.com") && !base_ok("http://api.example.com") && !base_ok("") && !base_ok("api.example.com") && base_ok("http://127.0.0.1:9"), "base: api_base rule");
    check(credentials_ok("https://api.example.com/api/x", "https://api.example.com") && !credentials_ok("https://evil.com/api/x", "https://api.example.com") &&
          !credentials_ok("http://api.example.com/x", "https://api.example.com") && !credentials_ok("https://api.example.com.evil.com/x", "https://api.example.com") &&
          !credentials_ok("https://api.example.com:444/x", "https://api.example.com") && !credentials_ok("https://api.example.com/x", "http://api.example.com") &&
          credentials_ok("http://127.0.0.1:5/x", "http://127.0.0.1:5") && !credentials_ok("http://127.0.0.1:6/x", "http://127.0.0.1:5") && !credentials_ok("https://a/x", ""), "credentials: only the configured host, port and scheme");
    const char* base = "https://api.example.com";
    check(picture_url_ok("https://api.example.com/p/1.png", base) && picture_url_ok("https://raw.githubusercontent.com/Wael3rd/x/main/a.png", base) && picture_url_ok("https://github.com/x/y.png", base), "picture: the server and GitHub");
    check(!picture_url_ok("http://api.example.com/p.png", base) && !picture_url_ok("https://evil.com/p.png", base) && !picture_url_ok("http://raw.githubusercontent.com/a.png", base) &&
          !picture_url_ok("https://raw.githubusercontent.com.evil.com/a.png", base) && !picture_url_ok("https://api.example.com/" + std::string(600, 'a'), base) && !picture_url_ok("http://127.0.0.1/p.png", "http://127.0.0.1"), "picture: https only, no other host, bounded, no loopback");
    // the real addresses: the Worker on workers.dev, its own pictures (news.js / doctor.js: origin + /api/...), the default and the release assets
    const char* real = "https://sf6-community.example-user.workers.dev";
    check(base_ok(real) && credentials_ok(std::string(real) + "/api/doctor/cases", real) &&
          picture_url_ok(std::string(real) + "/api/news/picture/1.70.1.png?v=1733700000", real) && picture_url_ok(std::string(real) + "/api/doctor/picture/c_1a2b.png", real) &&
          picture_url_ok("https://raw.githubusercontent.com/Wael3rd/SF6-ModSuite/main/packaging/art/news_picture.png", real) &&
          picture_url_ok("https://github.com/Wael3rd/SF6-ModSuite/releases/download/v1.70.1/news.png", real), "real: the Worker's own address and pictures, GitHub's");
    check(credentials_ok("HTTPS://API.Example.com./x", "https://api.example.com") && credentials_ok("https://api.example.com:443/x", "https://api.example.com"), "url: scheme and host case, a trailing dot, the default port written out");
    check(!credentials_ok("https://evil.com#@api.example.com/x", "https://api.example.com") && !credentials_ok("https://evil.com?@api.example.com", "https://api.example.com") &&
          !transport_ok("https://b\xC3\xBC" "cher.de/") && !transport_ok("https://evil%2ecom/") && !transport_ok("http://0x7f000001/") && !transport_ok("http://[::ffff:127.0.0.1]/") &&
          !transport_ok("https://[api.example.com]x/"), "url: '#' / '?' before an '@', IDN, percent signs, hex or mapped loopback, a bracket left open");

    // ---- JSON depth
    check(!parse_limited(R"({"a":[1,2,{"b":null}]})").is_discarded() && parse_limited(R"({"a":[1,2,{"b":null}]})")["a"].size() == 3, "json: an ordinary body");
    check(parse_limited("{").is_discarded() && parse_limited("").is_discarded() && parse_limited("not json").is_discarded(), "json: a broken body is a bad answer");
    auto nested = [](int levels) { return std::string(static_cast<size_t>(levels), '[') + std::string(static_cast<size_t>(levels), ']'); };
    check(!parse_limited(nested(kMaxDepth)).is_discarded(), "json: 64 levels pass");
    check(parse_limited(nested(kMaxDepth + 1)).is_discarded(), "json: 65 levels refused");
    check(parse_limited(nested(100000)).is_discarded(), "json: 100 000 levels refused (and no stack overflow)");
    std::string obj;
    for (int i = 0; i < 100000; ++i) obj += "{\"a\":";
    obj += "1";
    for (int i = 0; i < 100000; ++i) obj += "}";
    check(parse_limited(obj).is_discarded(), "json: 100 000 nested objects refused");

    // ---- get_or: a value of the wrong kind, null included, gives the default and never throws (13/12: "picture": null)
    {
        const nlohmann::json j = parse_limited(R"({"picture":null,"s":"x","n":3,"f":2.5,"b":true,"o":{},"bad":"7"})");
        check(get_or(j, "picture", std::string()).empty() && get_or(j, "picture", "dflt") == "dflt", "get_or: null gives the default");
        check(get_or(j, "s", std::string()) == "x" && get_or(j, "n", 0) == 3 && get_or(j, "f", 0.0) == 2.5 && get_or(j, "b", false), "get_or: the right kinds are read");
        check(get_or(j, "n", 0.0) == 3.0 && get_or(j, "f", 0) == 2, "get_or: a number of the other kind is converted");
        check(get_or(j, "bad", 0) == 0 && get_or(j, "s", false) == false && get_or(j, "n", std::string("d")) == "d" && get_or(j, "o", 5) == 5, "get_or: another kind gives the default");
        check(get_or(j, "missing", static_cast<int64_t>(9)) == 9 && get_or(nlohmann::json(), "s", 1) == 1 && get_or(nlohmann::json::array(), "s", 1) == 1, "get_or: no key, not an object");
    }
    const std::string wide = "{\"x\":" + nested(100000) + ",\"y\":1}";
    check(parse_limited(wide).is_discarded(), "json: a deep member among others: the whole body is refused");

    std::printf("net_guard_test: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
