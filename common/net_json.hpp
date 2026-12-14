// net_json.hpp -- the one way to parse a body that came from the network (or from another player through the server).
// nlohmann's parser itself does not recurse, but copying, comparing, dump() and the mods' own walks do: a body nested 100 000
// levels deep would overflow the game's stack. parse_limited() refuses anything deeper than kMaxDepth: the result is the
// "discarded" value (is_discarded()), which every caller already treats as a bad answer. Offline test: common/tests/net_guard_test.cpp.
#pragma once
#include <string>
#include <string_view>
#include <type_traits>

#include "nlohmann/json.hpp"

namespace sf6net {

constexpr int kMaxDepth = 64;

inline nlohmann::json parse_limited(std::string_view body, int max_depth = kMaxDepth) {
    using json = nlohmann::json;
    bool too_deep = false;
    json::parser_callback_t cb = [&](int depth, json::parse_event_t ev, json&) {
        if (too_deep) return false;
        if ((ev == json::parse_event_t::object_start || ev == json::parse_event_t::array_start) && depth >= max_depth) { too_deep = true; return false; }
        return true;
    };
    json j = json::parse(body.begin(), body.end(), cb, false);
    if (too_deep) return json(json::value_t::discarded);
    return j;
}

// A value read from what a server answered (or a file written from it): dflt unless the key is there with the right kind.
// nlohmann's j.value(k, dflt) THROWS when the key is present with another type, null included (13/12: the community server's
// "picture": null threw out of the News screen's Results tab, the game's tab flow was left stuck): never value() on what the
// network gave, always this.
template <class T>
T get_or(const nlohmann::json& o, const char* k, T dflt) {
    if (!o.is_object()) return dflt;
    const auto it = o.find(k);
    if (it == o.end()) return dflt;
    if constexpr (std::is_same_v<T, bool>) return it->is_boolean() ? it->template get<bool>() : dflt;
    else if constexpr (std::is_arithmetic_v<T>) return it->is_number() ? it->template get<T>() : dflt;
    else return it->is_string() ? it->template get<std::string>() : dflt;
}
inline std::string get_or(const nlohmann::json& o, const char* k, const char* dflt) { return get_or<std::string>(o, k, std::string(dflt)); }

}  // namespace sf6net
