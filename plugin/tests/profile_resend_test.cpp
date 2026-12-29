// Unit test of plugin/src/profile_resend_logic.hpp (the fighter profile asked for again between sets), with random_logic.hpp's
// and carrier.hpp's rules around it. Build and run: build_profile_resend_test.bat (prints "all ok" and exits 0).
#include "../src/carrier.hpp"
#include "../src/profile_resend_logic.hpp"
#include "../src/random_logic.hpp"

#include <cstdio>

using namespace slots;
using namespace slots::resend;

static int fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-110s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
using Do = Asker::Do;

// One character on Random in one room, in real time: sets of `games` matches, the game's queue, a server that takes a profile
// `answer` ms after the ask, and matches that hold what the server had when the set was made. As resend_tick drives the logic.
struct Room {
    std::vector<rnd::Draw> draws;
    std::set<int> owned = { 0 };
    int carrier_no = 0;
    Mode mode = Mode::On;
    bool can_send = true, ends_seen = true, mirror_colour = false;
    bool login_sends = true;                    // false: as the game does since (the user's logs, 30/12): nothing until we ask
    uint64_t answer = 700, gap = 5000;          // ms to a profile sent; between the end of a set and the next one's files
    int queue = 1;
    int menu_before = -1;                       // Battle Settings opened and closed before that set

    uint64_t now = 100000;
    size_t at = 0;
    rnd::Draw next;
    Save server, going;
    uint64_t arrives = 0;
    Ledger book;
    Asker ask;
    std::vector<int> cards;                     // "Outfit Others See" on Random: the carrier drawn again after each set
    carrier::Deck deck;
    uint32_t seed = 7;
    void draw_carrier() { if (!cards.empty()) carrier_no = carrier::draw(deck, cards, [this](size_t n) { seed = seed * 1664525 + 1013904223; return size_t((seed >> 8) % n); }); }
    int requests = 0, during_a_set = 0;
    bool in_set = false;
    std::vector<int> opponent_sees, i_see;

    rnd::Draw draw() { return draws[at++ % draws.size()]; }
    bool sendable(int c) const { return c < 5 && owned.count(c) != 0; }
    Worn save() const {                         // costumes.cpp rand_apply_save
        const bool ours = !sendable(next.costume);
        const rnd::Draw d = rnd::save_holds(next, ours, !ours);
        return d.valid() ? Worn{ d.costume, carrier::safe_colour(d.color) ? d.color : 0 } : Worn{ carrier_no, 0 };
    }
    void sent(const Save& s) {
        book.built(s, now);
        if (book.going_out(now)) ask.went_out();
        server = s;
    }
    void frame(bool menu = false) {
        now += 16;
        if (arrives && now >= arrives) { arrives = 0; sent(going); }
        ask.too_long(now);
        if (!ask.active(menu) || !ask.moment(now, menu)) return;
        const Save s = { { 1, save() } };
        if (ask.decide(now, !book.due(s).empty(), queue, can_send && mode == Mode::On) != Do::Ask) return;
        ++requests;
        if (in_set) ++during_a_set;
        going = s;
        if (answer) arrives = now + answer;
    }
    void wait(uint64_t ms, bool menu = false) { for (const uint64_t end = now + ms; now < end;) frame(menu); }
    void sets(int n, int games = 3) {
        next = draw();
        draw_carrier();
        if (login_sends) sent({ { 1, save() } });
        else { server = { { 1, { 0, 0 } } }; ask.title_left(now); wait(8000); }
        for (int i = 0; i < n; ++i) {
            if (i == menu_before) { wait(3000, true); sent({ { 1, save() } }); wait(1000); }
            Worn match = server[1];
            if (mirror_colour) match.col = 7;
            ask.set_begins();
            in_set = true;
            ask.match(book.match(1, match));
            const rnd::Bind b = rnd::bind_set(next, !sendable(next.costume), match.cos, match.col);
            opponent_sees.push_back(match.cos);
            i_see.push_back(b.set.costume);
            if (b.consumed) next = draw();
            for (int g = 0; g < games; ++g) wait(60000);
            in_set = false;
            if (ends_seen) { ask.set_over(now); draw_carrier(); }
            wait(gap);
        }
    }
};

int main() {
    // ---- off means off ----
    check(mode_of(true, false, "") == Mode::Off && mode_of(false, false, "") == Mode::Off && mode_of(false, false, "yes") == Mode::Off, "settings.json: false, no value, anything else: off");
    check(mode_of(true, true, "") == Mode::On && mode_of(false, false, "log") == Mode::Log && mode_of(false, false, "force") == Mode::Off, "settings.json: true, \"log\"; the former test's \"force\" is off");

    // ---- the ledger ----
    Ledger l;
    check(l.due({ { 1, { 3, 0 } } }) == std::vector<int>{ 1 } && l.match(1, { 3, 0 }), "no profile yet this session: what the server holds is not known, all is due; a match says nothing");
    check(!l.built({ { 1, { 0, 0 } }, { 2, { 1, 1 } } }, 1000) && !l.any(), "built only (a comparison, a screen opened): it never left");
    check(l.going_out(1500) && l.any() && l.due({ { 1, { 0, 0 } }, { 2, { 1, 1 } } }).empty(), "then sent: the save as it held it, nothing due");
    check(!l.built({ { 1, { 3, 0 } } }, 60000) && l.due({ { 1, { 3, 0 } } }) == std::vector<int>{ 1 }, "built later with another outfit and not sent: still due");
    check(!l.going_out(60000 + Ledger::kPair + 1) && l.due({ { 1, { 3, 0 } } }) == std::vector<int>{ 1 }, "a call that sends something long after: not that profile");
    Ledger m;
    m.going_out(5000);
    check(m.built({ { 1, { 0, 0 } }, { 2, { 1, 1 } } }, 5010), "the call that sends it builds it itself: it counts");
    check(!m.going_out(5200) && !m.built({ { 1, { 7, 0 } } }, 9000) && m.due({ { 1, { 7, 0 } } }) == std::vector<int>{ 1 }, "a second call of the same sending: the next profile built does not count for it");
    m = Ledger{}; m.going_out(5000); m.built({ { 1, { 0, 0 } }, { 2, { 1, 1 } } }, 5010);
    check(m.going_out(9000) == false && m.built({ { 1, { 0, 0 } }, { 2, { 1, 1 } } }, 9010), "a new sending later on counts again");
    check(m.due({ { 1, { 0, 1 } }, { 2, { 1, 1 } } }) == std::vector<int>{ 1 }, "another colour: due");
    check(m.due({ { 1, { 0, 0 } }, { 9, { 0, 0 } } }) == std::vector<int>{ 9 }, "a character the profile did not name: due");
    check(m.match(1, { 0, 0 }) && m.match(1, { 0, 91 }), "the match holds the outfit sent, in whatever colour");
    check(!m.match(2, { 0, 1 }) && m.due({ { 1, { 0, 0 } }, { 2, { 1, 1 } } }) == std::vector<int>{ 2 }, "the match holds an older outfit: due again, though the save did not change");

    // ---- the game's own call ----
    const std::string A = "System.Action`1<app.network.api.HatoClientAPI.Component.", R = "System.Action`1<app.network.rpc.CommonSessionRpc.ErrorCodeRes>";
    const std::vector<std::string> known = { A + "PostFighterBattleSettingsEditOut>", A + "CommonErrorOutput>", R, R };
    check(upload_shape(false, known, "System.Void"), "the upload as it is known");
    check(!upload_shape(true, known, "System.Void") && !upload_shape(false, known, "System.Boolean") && !upload_shape(false, { known[0], known[1] }, "System.Void")
          && !upload_shape(false, { A + "PostFighterProfileParameterSetOut>", known[1], R, R }, "System.Void") && !upload_shape(false, { known[0], "System.Int32", R, R }, "System.Void"),
          "any other shape (a game update), or what sends no outfit: never called");

    // ---- when ----
    {
        Asker a;
        check(!a.active(false) && !a.moment(1000, false), "nothing happened: nothing to do, no frame asked for");
        a.set_begins(); a.setting_changed(1000);
        check(!a.active(false) && !a.moment(50000, false), "a set runs: nothing, whatever changed");
        a.set_over(60000);
        check(a.active(false) && !a.moment(60000, false) && a.moment(60000 + Asker::kAfterSet, false), "the set is over: half a second later");
        check(!a.active(true) && !a.moment(70000, true), "Battle Settings open: not then");
        check(a.active(false) && a.moment(80000, false), "... and it waits for it to close");
        check(a.decide(80000, true, 0, true) == Do::Later && !a.moment(80100, false) && a.moment(80600, false), "the game's queue is busy: tried again");
        check(a.decide(80600, true, 0, true) == Do::Later && a.moment(200000, false) && a.decide(200000, true, 0, true) == Do::Nothing && !a.active(false), "... for a minute at most");
    }
    {
        Asker a;
        a.set_over(1000);
        check(a.moment(2000, false) && a.decide(2000, true, -1, true) == Do::Nothing && !a.active(false), "whether the queue is free is not known: nothing");
        a.set_over(3000);
        check(a.moment(4000, false) && a.decide(4000, false, 1, true) == Do::Nothing && !a.active(false) && a.asks() == 0, "the server has it already: nothing");
        a.set_over(5000);
        check(a.moment(6000, false) && a.decide(6000, true, 1, true) == Do::Ask && a.waiting(), "due, free, known: asked");
        a.set_over(7000);
        check(!a.moment(8000, false), "one ask at a time");
        check(a.went_out() && !a.went_out() && !a.moment(8000, false) && a.moment(6000 + Asker::kGap, false), "and ten seconds between two");
    }
    {
        Asker a;
        a.title_left(1000);
        check(a.active(false) && a.moment(1000 + Asker::kAfterTitle, false) && a.decide(5000, false, 1, true) == Do::Nothing, "the title screen left at the login");
        a.title_left(90000);
        check(!a.active(false), "the title screen's flow destroyed again (a battle loads): nothing");
    }
    // ---- stopping ----
    auto once = [](Asker& a, uint64_t& t, int how) {   // how: 0 nothing goes out, 1 too late for the match, 2 in time
        t += 100000; a.set_over(t); t += 1000;
        if (!a.moment(t, false) || a.decide(t, true, 1, true) != Do::Ask) return false;
        if (how == 0) { check(!a.too_long(t + Asker::kAnswer) && a.too_long(t + Asker::kAnswer + 1), "given a minute, then given up"); return true; }
        a.went_out(); a.match(how == 2);
        return true;
    };
    {
        Asker a; uint64_t t = 0; int n = 0;
        while (n < 50 && once(a, t, 0)) ++n;
        check(n == Asker::kInARow && a.stopped() && !a.active(false), "nothing ever goes out: three asks, then none");
        Asker b; t = 0; n = 0;
        while (n < 50 && once(b, t, 1)) ++n;
        check(n == Asker::kInARow, "always too late: three asks, then none");
        Asker d; t = 0; n = 0;
        while (n < 50 && once(d, t, n % 3 == 2 ? 2 : 1)) ++n;
        check(n < 10 && d.worked() > 0, "two late, one in time, again and again: it stops too");
        Asker e; t = 0; n = 0;
        while (n < 1000 && once(e, t, 2)) ++n;
        check(n == Asker::kAsks, "a session has an end");
        Asker g;
        for (int i = 0; i < 9; ++i) { g.went_out(); g.match(false); }
        check(!g.stopped(), "the game's own profiles never count against it");
    }

    // ---- sets in one room ----
    const std::vector<rnd::Draw> mixed = { { 19, 0 }, { 3, 0 }, { 5, 2 }, { 1, 1 }, { 4, 0 }, { 0, 0 } };   // slot, Outfit 4, slot, Outfit 2, DriveTech, Outfit 1
    const std::vector<int> today = { 0, 0, 0, 0, 0, 0 }, mine = { 19, 3, 5, 1, 4, 0 };
    auto room = [&](auto set) { Room r; r.draws = mixed; r.owned = { 0, 1, 3, 4 }; set(r); return r; };
    for (Mode m2 : { Mode::Off, Mode::Log }) {
        Room r = room([&](Room& x) { x.mode = m2; });
        r.sets(6);
        check(r.opponent_sees == today && r.i_see == mine && r.requests == 0, m2 == Mode::Off ? "off: the opponent sees Outfit 1 in every set (TZ's report)" : "log only: the same");
    }
    {
        Room r = room([](Room&) {}); r.sets(6);
        check(r.opponent_sees == std::vector<int>({ 0, 3, 0, 1, 4, 0 }) && r.i_see == mine, "on: Outfit 4, 2 and DriveTech are seen, an extra outfit is Outfit 1");
        check(r.requests <= 6 && r.during_a_set == 0, "one ask at most per set of three games, and none while a set runs");
    }
    {
        Room r = room([](Room& x) { x.carrier_no = 4; }); r.sets(6);
        check(r.opponent_sees == std::vector<int>({ 4, 3, 4, 1, 4, 0 }), "extra outfits seen as DriveTech");
        Room q = room([](Room& x) { x.carrier_no = 2; x.owned = { 0, 1, 2, 3, 4 }; }); q.sets(6);
        check(q.opponent_sees == std::vector<int>({ 2, 3, 2, 1, 4, 0 }), "extra outfits seen as Outfit 3");
        Room o = room([](Room& x) { x.owned = { 0, 4 }; }); o.sets(6);
        check(o.opponent_sees == std::vector<int>({ 0, 0, 0, 0, 4, 0 }) && o.i_see == mine, "an outfit the account does not own is never sent");
    }
    {
        Room r = room([](Room& x) { x.draws = { { 3, 0 } }; }); r.sets(6);
        check(r.opponent_sees == std::vector<int>({ 3, 3, 3, 3, 3, 3 }) && r.requests == 0, "one outfit in the pool: sent once, never asked again");
        Room s = room([](Room& x) { x.draws = { { 19, 0 }, { 20, 0 } }; }); s.sets(8);
        check(s.requests == 0, "extra outfits alone: the server's outfit never changes, nothing is asked");
    }
    auto as_today = [&](Room r, const char* what, int most) {
        Room o = room([](Room& x) { x.mode = Mode::Off; }); o.sets(12);
        r.sets(12);
        check(r.opponent_sees == o.opponent_sees && r.i_see == o.i_see && r.requests <= most, what);
    };
    as_today(room([](Room& x) { x.answer = 0; }), "asks that send nothing: every set is as without it, and it stops", Asker::kInARow);
    as_today(room([](Room& x) { x.can_send = false; }), "the upload is not the one known, or no empty callback: never asked, as without it", 0);
    as_today(room([](Room& x) { x.ends_seen = false; }), "the end of a set is not seen: never asked, as without it", 0);
    as_today(room([](Room& x) { x.queue = -1; }), "the queue is not known: never asked, as without it", 0);
    as_today(room([](Room& x) { x.queue = 0; }), "the queue is always busy: never asked, as without it", 0);
    {
        Room r = room([](Room& x) { x.answer = 20000; }); r.sets(12);
        check(r.during_a_set == 0 && r.ask.stopped() && r.requests == Asker::kInARow, "a server slower than the room (20 s for 5): three asks, then none");
    }
    {
        Room r = room([](Room& x) { x.mirror_colour = true; }); r.sets(6);
        check(!r.ask.stopped() && r.opponent_sees == std::vector<int>({ 0, 3, 0, 1, 4, 0 }), "another colour in the match: not a failure");
        Room t = room([](Room& x) { x.mode = Mode::Off; x.menu_before = 1; }); t.sets(2);
        check(t.opponent_sees == std::vector<int>({ 0, 3 }), "today's way round: Battle Settings opened and closed between the sets");
        Room u = room([](Room& x) { x.menu_before = 1; }); u.sets(6);
        check(u.opponent_sees == std::vector<int>({ 0, 3, 0, 1, 4, 0 }), "Battle Settings opened between two sets with it on: the same outfits");
    }

    {
        Asker a; a.set_begins(); a.setting_changed(1000);
        check(!a.active(false) && !a.moment(5000, false), "a match whose end is not seen, back to Outfit 1 meanwhile: nothing is asked during it");
        a.set_begins(); a.set_over(9000); check(a.moment(9500, false), "... and the next set's end asks again");
    }

    {
        Asker a; const bool before = a.idle(); a.set_begins(); a.setting_changed(1000);
        check(before && !a.idle(), "Random left during a set: it stays on for the outfit chosen now");
        a.set_over(9000); check(a.moment(9500, false) && a.decide(9500, true, 1, true) == Asker::Do::Ask && !a.idle(), "... which is sent after the set");
        a.went_out(); check(a.idle(), "... then nothing is left");
    }

    // ---- "Outfit Others See" on Random: extra outfits only, the carrier drawn after each set ----
    {
        Room r = room([](Room& x) { x.draws = { { 19, 0 }, { 20, 0 } }; x.cards = { 0, 1, 4 }; x.login_sends = false; }); r.sets(30);
        std::map<int, int> n;
        int same = 0;
        for (size_t i = 0; i < r.opponent_sees.size(); ++i) { ++n[r.opponent_sees[i]]; same += i && r.opponent_sees[i] == r.opponent_sees[i - 1]; }
        check(n.size() == 3 && n[0] == 10 && n[1] == 10 && n[4] == 10 && same == 0, "Random: the three owned outfits, ten sets each of thirty, never twice in a row, the first one drawn at the login");
        check(r.requests == 31 && r.during_a_set == 0 && !r.ask.stopped() && r.i_see[0] == 19 && r.i_see[1] == 20, "one upload at the login and one after each set, none while a set runs; this PC wears the extra outfits");
        Room o = room([](Room& x) { x.draws = { { 19, 0 } }; x.cards = { 0 }; x.login_sends = false; }); o.sets(12);
        check(o.opponent_sees == std::vector<int>(12, 0) && o.requests == 1, "one owned outfit: always that one, uploaded once");
        Room q = room([](Room& x) { x.draws = { { 19, 0 } }; x.cards = { 0, 4 }; x.can_send = false; }); q.sets(12);
        check(q.opponent_sees == std::vector<int>(12, q.opponent_sees[0]), "no way to send: the opponent keeps seeing the last one sent");
    }

    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
