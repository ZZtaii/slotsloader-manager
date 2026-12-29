// SF6 Slots — the carrier of the online alias. Pure logic, no game access (plugin/tests).
//
// While a fighter wears a slot chosen in Battle Settings, the save data and the network see one of
// the game's own outfits, the carrier, and the plugin dresses the player's own fighter in the slot on
// the player's screen only. The carrier is the player's setting (Options > Interface > Other Settings,
// "Outfit Others See", settings.json "online_outfit"): Outfit 1 (costume 0, every fighter's default,
// the default since Slots Loader 1.15) or Outfit 2, 3, 4 or DriveTech (costume 4), for a fighter that has it and
// whose outfit the account really owns (owned_carrier); Outfit 1 for any other; or Random: one of those five drawn per character,
// another after each online set (draw, below). Who the opponent is does not
// matter: every game has every outfit's files, the server checks the sender's account alone.
// A fighter with neither in the game's costume table is left out of the alias.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace slots::carrier {

constexpr int kOutfit1 = 0, kDriveTech = 4;
constexpr int kRandom = kDriveTech + 1;      // the setting's last value, never a costume: a carrier is always one of the five above

// settings.json's "online_outfit": "Outfit 1" to "Outfit 4", "DriveTech" (any case) -> the costume number wanted; anything else
// (an older or a newer version's word) is Outfit 1
inline int wanted_of(const std::string& text) {
    std::string t;
    for (char c : text) if (c != ' ') t += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    if (t == "drivetech") return kDriveTech;
    if (t == "random") return kRandom;
    if (t.size() == 7 && t.compare(0, 6, "outfit") == 0 && t[6] >= '1' && t[6] <= '4') return t[6] - '1';
    return kOutfit1;
}
inline std::string wanted_text(int costume) {
    return costume == kRandom ? "Random" : costume == kDriveTech ? "DriveTech" : "Outfit " + std::to_string(costume > 0 && costume < kDriveTech ? costume + 1 : 1);
}

// The fighter's carrier from the costume numbers the game's costume table has for it and the setting
// (`wanted`: the costume number asked for); -1 when it has neither Outfit 1, DriveTech nor that one (left out of the alias)
inline int choose(const std::set<int>& costumes, int wanted = kOutfit1) {
    if (costumes.count(wanted)) return wanted;
    if (costumes.count(kOutfit1)) return kOutfit1;
    return costumes.count(kDriveTech) ? kDriveTech : -1;
}

// The save data holds a former carrier: it goes to the carrier. `saved` is the carrier the save was
// given before (state.json; DriveTech when it names none: Slots Loader 1.14 and before used
// DriveTech for every fighter that has it), or before the setting changed. Moved only when a slot is
// the intent (the plugin put that costume there), or when the fighter does not have that costume at
// all; otherwise the costume is the player's own choice.
inline bool stale(int saved, int carrier, int save_cos, bool intent, bool fighter_has_it) {
    return carrier >= 0 && saved != carrier && save_cos == saved && (intent || !fighter_has_it);
}

// ---- Wael 21/11: "tout spoof le costume 1 ou drive tech, couleur 1 ou 2" ----
// From 21/11 to 24/11/2026 the save and the network held only Outfit 1 or DriveTech, in colour 1 or 2 (0 or 1): anything else
// (a slot, the game's Outfit 2 / 3 / 4..., a colour from 3 on) was worn on this PC only, over the carrier. A game outfit or
// colour sent as it is raised the server's communication error 50301-30003 for players whose game counts as theirs what their
// account does not have (an unlock-all script). Since 24/11/2026 what the account really owns is sent as it is (decide below).

// The outfits sent from 21/11 to 24/11/2026: Outfit 1 or DriveTech (today: owned_carrier, decide)
inline bool safe_outfit(int costume) { return costume == kOutfit1 || costume == kDriveTech; }
// A colour every outfit has for every player who has the outfit: Color 1 or Color 2 (no colour record: never bought)
inline bool safe_colour(int colour) { return colour == 0 || colour == 1; }

// The colour the save holds for a choice worn in `colour` over a carrier whose colours are `carrier_colours` (empty: not
// known): the colour itself when it is Color 1 or 2 and the carrier has it, else Color 1 (Color 2 when only that one is
// listed). Never Color 3 or later, whatever the list says.
inline int net_colour(int colour, const std::set<int>& carrier_colours) {
    auto has = [&](int c) { return carrier_colours.empty() || carrier_colours.count(c) != 0; };
    if (safe_colour(colour) && has(colour)) return colour;
    if (!has(0) && has(1)) return 1;
    return 0;
}

// ---- Wael 24/11/2026: "si on a vraiment le costume 2, il faut que l'adversaire le voie" ----
// What the ACCOUNT really owns goes on the network as it is; everything else is worn on this PC only, over the carrier
// (true_owner.hpp reads the ownership: an unlock-all script makes the game's own lists count outfits and colours the
// account does not have, and the server answers 50301-30003 when one is sent). In every mode the save feeds (ranked,
// casual, Battle Hub and its CPU battles, rooms, online training, team battle), whatever the save held before:
//   - a mod slot never goes on the network: the carrier, in Color 1 or 2 (net_colour);
//   - a game outfit the account really owns is sent as it is; one only an unlock-all script gives: the carrier, worn here;
//   - a colour from Color 3 on (number >= 2) of an outfit sent as it is: sent when the account really owns it, else Color 1
//     goes on the network and the colour is worn here; on the carrier the colour is always Color 1 or 2;
//   - not known (the ownership not read yet, no Steam to ask about a DLC, a choice nobody can name): Color 1 of the carrier,
//     which is Outfit 1 unless another is asked for and known to be owned; never the save's value. An outfit known to be
//     owned whose colour is not known goes in Color 1 (every player has Color 1 of an outfit they own).
// What the player sees on their own screen never changes: always the real choice.

enum class Own : uint8_t { Unknown, No, Yes };   // the account really owns it; Unknown: the plugin cannot tell

// Why an outfit or a colour would be the account's (true_owner.hpp reads them)
struct Grounds {
    bool standard = false;      // every player's (isDefault), or a colour that comes with its outfit (isBundleCostume)
    bool saved = false;         // bought or won: in the save
    bool dlc_owned = false;     // given by a DLC the account owns on Steam
    bool dlc_unknown = false;   // given by a DLC Steam cannot be asked about
};
// No ground at all is "not owned": Random draws from the game's whole table, where 15 outfits and every special colour (numbers
// 100 and up) are given by no DLC. Counted as owned until 24/12/2026, they were sent and the match refused (50301-30003).
inline Own own_of(const Grounds& g) {
    if (g.standard || g.saved || g.dlc_owned) return Own::Yes;
    return g.dlc_unknown ? Own::Unknown : Own::No;
}

// The carrier: the outfit the setting asks for when the fighter has it AND the account really owns it (`own`; "costume 1 ou
// drive tech selon le choix et dispo du costume"); else Outfit 1. -1: the fighter has neither (left out of the alias).
inline int owned_carrier(const std::set<int>& costumes, int wanted, Own own) {
    if (own != Own::Yes) return costumes.count(kOutfit1) ? kOutfit1 : -1;
    return choose(costumes, wanted);
}

// ---- Random (30/12/2026): the outfit others see, drawn ----
// settings.json "online_outfit_chances": how often each of the five comes up, Outfit 1 to 4 then DriveTech (0: never; none: 1 each).
constexpr int kMaxChance = 20;               // as the Random list's repeats (random_logic.hpp kMaxRepeat)
using Chances = std::array<int, kDriveTech + 1>;
constexpr Chances kEven = { 1, 1, 1, 1, 1 };
inline Chances chances_of(const std::vector<int>& v) {
    Chances c = kEven;
    for (size_t i = 0; i < c.size() && i < v.size(); ++i) c[i] = std::clamp(v[i], 0, kMaxChance);
    return c;
}
// The cards a character's deck is made of: each outfit it has and the account really owns, as many times as its chance. `own`:
// costume -> Own (Outfit 1 is every player's). None: nothing to draw, Outfit 1.
template <class F> std::vector<int> cards(const std::set<int>& costumes, const Chances& chances, F&& own) {
    std::vector<int> v;
    for (int c = kOutfit1; c <= kDriveTech; ++c)
        if (costumes.count(c) && (c == kOutfit1 || own(c) == Own::Yes)) v.insert(v.end(), static_cast<size_t>(chances[c]), c);
    return v;
}
struct Deck { std::vector<int> made_of, left; int last = -1; };
// The next card: every card once, then all of them again, so the chances hold over a few sets; never the outfit of the time before
// while another one is left. `pick`: n -> a number below n. -1: no cards.
template <class F> int draw(Deck& d, const std::vector<int>& of, F&& pick) {
    if (d.made_of != of) { d.made_of = of; d.left.clear(); }
    if (d.left.empty()) d.left = of;
    if (d.left.empty()) return -1;
    std::vector<size_t> from;
    for (size_t i = 0; i < d.left.size(); ++i) if (d.left[i] != d.last) from.push_back(i);
    const size_t at = from.empty() ? static_cast<size_t>(pick(d.left.size())) : from[static_cast<size_t>(pick(from.size()))];
    d.last = d.left[at];
    d.left.erase(d.left.begin() + static_cast<std::ptrdiff_t>(at));
    return d.last;
}

// What the player chose: an outfit (a slot's or the game's number) and its colour (-1: not known, Color 1)
struct Choice { int costume = -1, colour = -1; };
// What the plugin keeps besides the save (state.json's intent): the outfit worn when the network holds another one, else 0;
// the colour worn when only the colour differs from the network's (or with that outfit), else -1
struct Kept { int slot = 0, color = -1; };

enum class Kind : uint8_t { NotKnown, Slot, Game };
struct Ask {
    Kind kind = Kind::NotKnown;          // Slot: one of the loader's outfits (the Random outfit included); Game: the game's own
    int costume = -1, colour = -1;       // the real choice
    Own outfit = Own::Unknown;           // Game: the account really owns that outfit (Outfit 1: always, every fighter's default)
    Own colour_own = Own::Unknown;       // Game, colour >= 2: the account really owns that colour of that outfit
    int carrier = -1;                    // owned_carrier(); -1: Outfit 1
    const std::set<int>* carrier_colours = nullptr;   // the carrier's colours (none: not known)
};
struct Pick {
    int net_cos = kOutfit1, net_col = 0;      // what the save and the network hold
    int worn_cos = kOutfit1, worn_col = 0;    // what the player's fighter wears on this PC
    const char* why = "";
};

// THE decision: what the network gets and what this PC wears for the player's real choice
inline Pick decide(const Ask& a) {
    static const std::set<int> none;
    const std::set<int>& cc = a.carrier_colours ? *a.carrier_colours : none;
    const int car = a.carrier >= 0 ? a.carrier : kOutfit1;
    const int col = a.colour >= 0 ? a.colour : 0;
    Pick p;
    p.net_cos = p.worn_cos = car;
    p.net_col = p.worn_col = 0;
    if (a.kind == Kind::NotKnown || a.costume < 0) {
        p.why = "not known what the player chose: the carrier in Color 1";
        return p;
    }
    p.worn_cos = a.costume;
    p.worn_col = col;
    if (a.kind == Kind::Slot) {
        p.net_col = net_colour(col, cc);
        p.why = "a mod slot never goes on the network: the carrier";
        return p;
    }
    const Own o = a.costume == kOutfit1 ? Own::Yes : a.outfit;
    if (o == Own::No) {
        p.net_col = net_colour(col, cc);
        p.why = "an outfit the account does not really own (only an unlock-all script gives it): the carrier";
        return p;
    }
    if (o == Own::Unknown) {
        p.why = "not known whether the account owns that outfit: the carrier in Color 1";
        return p;
    }
    p.net_cos = a.costume;
    if (safe_colour(col) || a.colour_own == Own::Yes) {
        p.net_col = col;
        p.why = safe_colour(col) ? "an outfit the account owns: sent as it is" : "an outfit and a colour the account owns: sent as they are";
        return p;
    }
    p.net_col = 0;
    p.why = a.colour_own == Own::No ? "a colour the account does not really own: Color 1 sent, the colour worn on this PC"
                                    : "not known whether the account owns that colour: Color 1 sent, the colour worn on this PC";
    return p;
}

// The intent the plugin keeps for a pick (what this PC wears that the network does not hold)
inline Kept intent_of(const Pick& p) {
    if (p.worn_cos != p.net_cos) return { p.worn_cos, p.worn_col };
    if (p.worn_col != p.net_col) return { 0, p.worn_col };
    return {};
}

// The player's real choice outside Battle Settings, from what the save holds and the intent kept (`intent_slot` 0: none,
// `intent_col` -1: none). `outfit_ok` / `colour_ok`: the network may hold the save's outfit / its colour as they are (decide).
//   - the save's outfit the network may not hold (a slot's number, an outfit only an unlock-all script gives): put there
//     outside the menu (a choice the plugin did not see, a save of an older version), it is the choice, in the save's colour;
//   - else an intent outfit (the save holds the carrier the plugin wrote for it): that outfit, in a colour from Color 3 on
//     found in the save (the plugin writes Color 1 / 2 only there), else in the intent's colour;
//   - else the save's outfit: a colour the network may not hold found in the save is the choice; Color 1 / 2 in the save
//     with an intent colour (worn on this PC over what the plugin wrote): the intent's; else the save's.
inline Choice real_choice(int save_cos, int save_col, int intent_slot, int intent_col, bool outfit_ok, bool colour_ok) {
    if (!outfit_ok) return { save_cos, save_col };
    if (intent_slot > 0) return { intent_slot, !safe_colour(save_col) && save_col >= 0 ? save_col : intent_col >= 0 ? intent_col : save_col };
    if (!colour_ok) return { save_cos, save_col };
    if (intent_col >= 0 && safe_colour(save_col)) return { save_cos, intent_col };
    return { save_cos, save_col };
}

} // namespace slots::carrier
