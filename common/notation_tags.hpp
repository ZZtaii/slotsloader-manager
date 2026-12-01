#pragma once
// notation_tags.hpp - a move's notation as the game's own tag text, the text a via.gui.Text draws as the game's input icons:
// <ICON 2> (a direction), <ICON +>, <ICON mk>M (a button and its level's letter, as the game writes its rows), <CMD _236> (a
// motion), <ICON next> (the next hit of a target combo), <ICON cn> (a held direction). Pure (std only), no game in it.
// Used by Custom Combos (custom_combos/cc_labels.hpp: recipe lines, the example bar) and Training Lab's Distance Viewer (the zone
// text's move, the Range Lines labels). Moved here from cc_labels.hpp on 29/11 unchanged.
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace sf6tags {

inline bool sp(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
inline bool alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool digit(char c) { return c >= '0' && c <= '9'; }
inline bool upper(char c) { return c >= 'A' && c <= 'Z'; }

// The throw's icon: Modern controls' THROW button, the hand in a grey disc (Wael 29/11: "the THROW icon of Modern mode"). The game's
// command lists write a throw "<CMDBTN Throw>" (Modern's list draws it "L M or" the hand): a command-button tag only the game's own
// message pass resolves, which draws nothing in a text of ours (seen 29/11, as Custom Combos found for <CMDBTN> in 13/11). The hand
// itself is an icon tag the game's messages also write directly ("... <CMDBTN DriveP> or <ICON tr> while holding ...", 14 languages
// of one Modern guide line): that one draws in any text. Custom Combos keeps its explicit LP + LK pair (pair_tag("Throw")).
inline const char* throw_tag() { return "<ICON tr>"; }

inline const char* pair_tag(const std::string& name) {
    if (name == "DriveP") return "<ICON mp>M<ICON mk>M";
    if (name == "DriveI") return "<ICON hp>H<ICON hk>H";
    if (name == "Throw") return "<ICON lp>L<ICON lk>L";
    return nullptr;
}

inline const char* note_btn(const std::string& b) {
    static const std::pair<const char*, const char*> k[] = {
        { "LP", "lp>L" }, { "MP", "mp>M" }, { "HP", "hp>H" }, { "LK", "lk>L" }, { "MK", "mk>M" }, { "HK", "hk>H" },
        { "P", "p>" }, { "K", "k>" }, { "PP", "p><ICON p>" }, { "KK", "k><ICON k>" },
        { "PPP", "p><ICON p><ICON p>" }, { "KKK", "k><ICON k><ICON k>" } };
    for (const auto& e : k) if (b == e.first) return e.second;
    return nullptr;
}

inline std::optional<std::string> note_word(const std::string& n) {
    if (n == "DRC" || n == "RAW DR") return std::string("<ICON 6><ICON 6>");
    if (n == "DP") return std::string(pair_tag("DriveP"));
    if (n == "DI") return std::string(pair_tag("DriveI"));
    if (n == "Throw") return std::string(pair_tag("Throw"));
    if (n == "4+THROW") return "<ICON 4><ICON +>" + std::string(pair_tag("Throw"));
    if (n == "6+DI") return "<ICON 6><ICON +>" + std::string(pair_tag("DriveI"));
    return std::nullopt;
}

// one button word of a notation as the game's text ("HP" -> the HP icon and its H, "THROW" -> the throw's pair)
inline std::optional<std::string> note_btn_text(const std::string& w) {
    if (const char* b = note_btn(w)) return "<ICON " + std::string(b);
    if (auto x = note_word(w)) return x;
    std::string u;
    for (char c : w) u += static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
    if (u == "THROW") return std::string(pair_tag("Throw"));
    return std::nullopt;
}

// A notation as the game's own tag text. One grammar, the same as Combo Studio's noteText (SF6_ComboStudio.html):
//   [>] [j.] [[n]] [digits] [+button]...   ">4+HP", "j.214+P", "[4]646+LP+MP", "236236+K", "214+LP+LK+MK", "j.Throw"
// ">" the next hit of a chain (<ICON next>), "j." a jump (<ICON 8>), "[n]" a held direction (<ICON cn>, the charge
// icon of the game's own texts), one digit an arrow, several a motion (<CMD _...>), the buttons joined by <ICON +>.
// A notation that cannot be read comes back unchanged: it then shows as text, which is a defect to see, not to hide
// (Wael, 15/11/2026: Juri's ">4+HP" drawn as digits; 121 such steps of the lists, counted in the editor).
inline std::string note_text(const std::string& note) {
    if (auto w = note_word(note)) return *w;
    std::string n;
    for (char c : note) if (!sp(c)) n += c;
    std::string out;
    if (!n.empty() && n[0] == '>') {
        out += "<ICON next>";
        n = n.substr(1);
        if (n.empty()) return note;
    }
    if (auto w = note_word(n)) return out + *w;
    if (n.size() > 2 && n[0] == 'j' && n[1] == '.') { out += "<ICON 8>"; n = n.substr(2); }
    if (n.size() > 3 && n[0] == '[' && digit(n[1]) && n[2] == ']') { out += "<ICON c" + std::string(1, n[1]) + ">"; n = n.substr(3); }
    bool all_digits = !n.empty();
    for (char c : n) if (!digit(c)) all_digits = false;
    if (all_digits) {                                        // directions alone (a dash): one arrow each
        for (char c : n) out += "<ICON " + std::string(1, c) + ">";
        return out;
    }
    size_t i = 0;
    while (i < n.size() && digit(n[i])) ++i;
    const std::string dirs = n.substr(0, i);
    std::string rest = n.substr(i);
    if (!rest.empty() && rest[0] == '+') rest = rest.substr(1);      // "2+MK" and "2MK" both
    std::vector<std::string> btns;
    for (size_t a = 0; a <= rest.size();) {
        const size_t b = std::min(rest.find('+', a), rest.size());
        const auto t = note_btn_text(rest.substr(a, b - a));
        if (!t) return note;
        btns.push_back(*t);
        a = b + 1;
    }
    if (rest.empty() || btns.empty()) return note;
    if (dirs.size() > 1) out += "<CMD _" + dirs + ">";
    else if (dirs.size() == 1) out += "<ICON " + dirs + ">";
    for (size_t k = 0; k < btns.size(); ++k) out += ((k > 0 || !dirs.empty()) ? "<ICON +>" : "") + btns[k];
    return out;
}

}  // namespace sf6tags
