// net_json.hpp -- the one way to parse a body that came from the network (or from another player through the server).
// nlohmann's parser itself does not recurse, but copying, comparing, dump() and the mods' own walks do: a body nested 100 000
// levels deep would overflow the game's stack. parse_limited() refuses anything deeper than kMaxDepth: the result is the
// "discarded" value (is_discarded()), which every caller already treats as a bad answer. Offline test: common/tests/net_guard_test.cpp.
#pragma once
#include <string_view>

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

}  // namespace sf6net
