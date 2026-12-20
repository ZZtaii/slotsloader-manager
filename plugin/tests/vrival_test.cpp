// Unit test of plugin\src\vrival_logic.hpp: the outfit of a V-Rival match (what the popup starts on, what is worn, what is sent)
#include "../src/vrival_logic.hpp"

#include <cstdio>

using namespace slots;
using namespace slots::carrier;
using namespace slots::vrival;

static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) { ++fails; std::printf("FAIL %s\n", what); } }
static bool is(const Choice& c, int cos, int col) { return c.costume == cos && c.colour == col; }

static Pick pick(Kind k, int cos, int col, Own outfit = Own::Yes, Own colour = Own::Yes, int car = kOutfit1) {
    Ask a;
    a.kind = k; a.costume = cos; a.colour = col; a.outfit = outfit; a.colour_own = colour; a.carrier = car;
    return decide(a);
}

int main() {
    // ---- what the popup starts on ----
    { Shown s; s.save = { 0, 0 }; check(is(shown_choice(s), 0, 0), "nothing kept: the save's"); }
    { Shown s; s.save = { 2, 5 }; check(is(shown_choice(s), 2, 5), "an owned outfit in the save: the save's"); }
    { Shown s; s.save = { 0, 0 }; s.slot = 5; s.colour = 0; s.held = 0; s.worn = true;
      check(is(shown_choice(s), 5, 0), "a mod outfit in Battle Settings: the popup starts on it (Wael 19/12)"); }
    { Shown s; s.save = { 0, 1 }; s.slot = 5; s.colour = 7; s.held = 0; s.worn = true;
      check(is(shown_choice(s), 5, 7), "its colour, not the save's"); }
    { Shown s; s.save = { 0, 1 }; s.slot = 5; s.colour = -1; s.held = 0; s.worn = true;
      check(is(shown_choice(s), 5, 1), "no colour kept: the save's"); }
    { Shown s; s.save = { 4, 0 }; s.slot = 5; s.colour = 2; s.held = 4; s.worn = true;
      check(is(shown_choice(s), 5, 2), "DriveTech as the outfit others see: the same"); }
    { Shown s; s.save = { 0, 0 }; s.slot = 5; s.colour = 2; s.held = 0; s.worn = false;
      check(is(shown_choice(s), 0, 0), "a hidden outfit: the save's"); }
    { Shown s; s.save = { 2, 3 }; s.slot = 5; s.colour = 2; s.held = 0; s.worn = true;
      check(is(shown_choice(s), 2, 3), "the save holds another choice since: that one"); }
    { Shown s; s.save = { 2, 3 }; s.slot = 104; s.colour = 0; s.random = true;
      check(is(shown_choice(s), 104, 0), "Random: Random, whatever its draw left in the save"); }
    { Shown s; s.save = { 0, 0 }; s.colour = 6; s.colour_kept = true;
      check(is(shown_choice(s), 0, 6), "Outfit 1 in a colour worn on this PC only: that colour"); }
    { Shown s; s.save = { 0, 1 }; s.colour = 6; s.colour_kept = false;
      check(is(shown_choice(s), 0, 1), "... not when the save holds another colour"); }
    { Shown s; s.save = { 0, 0 }; s.slot = 5; s.colour = 1; s.held = 0; s.worn = true; s.random_colour = 8;
      check(is(shown_choice(s), 5, 8), "a Random colour: the one it will wear"); }

    // ---- what is worn and what the server gets ----
    { const Worn w = worn_of(pick(Kind::Slot, 5, 0), 0);
      check(is(w.net, 0, 0) && w.slot == 5 && w.value == 0, "a mod outfit: Outfit 1 sent, the mod outfit worn"); }
    { const Worn w = worn_of(pick(Kind::Slot, 5, 7), 7);
      check(is(w.net, 0, 0) && w.slot == 5 && w.value == 7, "a mod outfit in Color 8: Color 1 sent, Color 8 worn"); }
    { const Worn w = worn_of(pick(Kind::Slot, 5, 1, Own::Yes, Own::Yes, kDriveTech), 1);
      check(is(w.net, 4, 1) && w.slot == 5, "... over DriveTech when others see DriveTech"); }
    { const Worn w = worn_of(pick(Kind::Game, 0, 0), 0);
      check(is(w.net, 0, 0) && w.slot == 0, "Outfit 1 left on the popup: Outfit 1 worn, whatever Battle Settings holds"); }
    { const Worn w = worn_of(pick(Kind::Game, 4, 1), 1);
      check(is(w.net, 4, 1) && w.slot == 0, "an owned DriveTech: sent as it is"); }
    { const Worn w = worn_of(pick(Kind::Game, 2, 3, Own::No), 3);
      check(is(w.net, 0, 0) && w.slot == 2 && w.value == 3, "an outfit the account does not own: Outfit 1 sent, that outfit worn"); }
    { const Worn w = worn_of(pick(Kind::Game, 2, 6, Own::Yes, Own::No), 6);
      check(is(w.net, 2, 0) && w.slot == 0 && w.value == 6, "a colour the account does not own: Color 1 sent, that colour worn"); }
    { const Worn w = worn_of(pick(Kind::NotKnown, 77, 3), 3);
      check(is(w.net, 0, 0) && w.slot == 0, "a number nobody knows: Outfit 1, nothing worn over it"); }

    // ---- the choice a match's parameters stand for ----
    const Choice carrier_{ 0, 0 }, mod{ 5, 0 };
    check(is(stands_for(From::Save, carrier_, mod, nullptr).c, 5, 0),
          "a mod outfit in Battle Settings, the popup not opened or left with Back: that outfit (Wael 19/12: fought in Outfit 1)");
    check(is(stands_for(From::Popup, mod, mod, nullptr).c, 5, 0), "... the popup confirmed as it was: that outfit");
    check(is(stands_for(From::Popup, carrier_, mod, nullptr).c, 0, 0), "Outfit 1 confirmed in the popup: Outfit 1");
    check(is(stands_for(From::Popup, mod, carrier_, nullptr).c, 5, 0), "a mod outfit confirmed there, Outfit 1 in Battle Settings: the mod outfit");
    check(is(stands_for(From::Popup, { 4, 1 }, mod, nullptr).c, 4, 1), "DriveTech confirmed there: DriveTech");
    { const Memory m{ { 5, 7 }, { 0, 0 } };
      check(is(stands_for(From::Match, { 0, 0 }, carrier_, &m).c, 5, 7), "a rematch, the menu after the match: the choice they stood for");
      check(is(stands_for(From::Match, { 4, 0 }, { 2, 2 }, &m).c, 2, 2), "another outfit there since: what Battle Settings shows");
      check(is(stands_for(From::Match, { 0, 1 }, { 2, 2 }, &m).c, 2, 2), "another colour there since: the same");
      check(is(stands_for(From::Match, { 0, 0 }, { 2, 2 }, nullptr).c, 2, 2), "another fighter: what Battle Settings shows");
      check(is(stands_for(From::Popup, { 0, 0 }, mod, &m).c, 0, 0), "Outfit 1 confirmed after a match in a mod outfit: Outfit 1");
      check(is(stands_for(From::Save, { 0, 0 }, { 2, 2 }, &m).c, 2, 2), "the battle page opened again from the save: what Battle Settings shows"); }
    { const Memory m{ { 0, 0 }, { 0, 0 } };
      check(is(stands_for(From::Match, { 0, 0 }, mod, &m).c, 0, 0), "Outfit 1 confirmed, then a rematch: Outfit 1 again"); }

    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
