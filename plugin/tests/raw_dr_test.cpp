// Unit test of plugin/src/raw_dr_logic.hpp (Options' Parry Drive Rush Specials: the values, the triggers' kinds, the group copy).
// build_raw_dr_test.bat
#include <cstdio>
#include <cstring>
#include <vector>
#include "../src/raw_dr_logic.hpp"

using namespace slots::rawdr;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-90s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}

int main() {
    // Ryu's triggers as his files hold them (15/12): category_flags, function_id, action_id
    std::vector<Trg> t(190);
    auto put = [&](int i, uint64_t cat, int fn, int act) { t[static_cast<size_t>(i)] = Trg{ cat, fn, act }; };
    put(8, 0x1800, 1, 660);                      // a command normal (6HK's kind)
    put(46, 0x100000, 13, 739);                  // the Drive Rush cancel
    put(94, 0x100000, 13, 739);
    put(91, 0x200000, 13, 740);                  // the raw Drive Rush (from Drive Parry)
    put(92, 0x200000, 13, 740);
    put(53, 0xa0002010, 2, 900);                 // Hadoken L
    put(82, 0xa0002010, 2, 900);                 // (its second command)
    put(72, 0x1000020002010, 2, 1036);           // a special with a high tag
    put(150, 0xa0004000, 2, 906);                // OD Hadoken
    put(100, 0x20800, 1, 715);                   // a normal
    put(110, 0x10041, 2, 855);                   // Drive Impact
    put(120, 0xa0008080, 3, 1200);               // Super Art 1
    put(128, 0x20008201, 3, 1233);               // Super Art 3

    std::printf("Parry Drive Rush Specials: the triggers' kinds\n");
    check(is_special(0xa0002010), "Hadoken (MOVE_SP): a special");
    check(is_special(0xa0004000), "OD Hadoken (MOVE_EX): a special");
    check(is_special(0x1000020002010), "a special with a high tag: a special");
    check(!is_special(0xa0008080), "Super Art (MOVE_SA): not");
    check(!is_special(0x10041), "Drive Impact (MOVE_DRIVE): not");
    check(!is_special(0x10000 | 0x2000), "MOVE_SP with MOVE_DRIVE: not (a Drive move)");
    check(!is_special(0x8000 | 0x4000), "MOVE_EX with MOVE_SA: not");
    check(!is_special(0x20800) && !is_special(0x1800), "a normal, a command normal: not");
    check(!is_special(0x200000) && !is_special(0x100000), "the Drive Rushes: not");
    check(is_parry_rush(0x200000, 13) && !is_parry_rush(0x100000, 13) && !is_parry_rush(0x200000, 2), "raw Drive Rush = DRIVE_STEP_P with function 13 only");
    check(std::strcmp(kind_of(0x200000, 13), "a raw Drive Rush") == 0 && std::strcmp(kind_of(0x100000, 13), "a Drive Rush") == 0, "kind: the Drive Rushes");
    check(std::strcmp(kind_of(0x1800, 1), "a command normal") == 0 && std::strcmp(kind_of(0x20800, 1), "a normal") == 0, "kind: normal, command normal");
    check(std::strcmp(kind_of(0xa0002010, 2), "a special") == 0 && std::strcmp(kind_of(0xa0004000, 2), "an OD special") == 0, "kind: special, OD special");
    check(std::strcmp(kind_of(0xa0008080, 3), "a Super Art") == 0 && std::strcmp(kind_of(0x10041, 2), "a Drive move") == 0, "kind: Super Art, Drive move");

    std::printf("Parry Drive Rush Specials: one fighter's table\n");
    const Table tab = read_table(t);
    check(tab.rush.size() == 1 && tab.rush[0] == 740, "Ryu: the raw Drive Rush action is 740 alone (739 is the cancel's)");
    check(tab.rush_triggers.size() == 2 && tab.rush_triggers[0] == 91 && tab.rush_triggers[1] == 92, "its triggers: 91, 92");
    check(tab.specials.count() == 4 && tab.specials.test(53) && tab.specials.test(82) && tab.specials.test(72) && tab.specials.test(150),
          "the specials: 53, 72, 82, 150");
    check(!tab.specials.test(8) && !tab.specials.test(100) && !tab.specials.test(110) && !tab.specials.test(120) && !tab.specials.test(128),
          "never the normals, Drive Impact, Super Arts");
    std::vector<Trg> empty_rows(256);                // a table whose rows are empty (action -1): nothing
    const Table none = read_table(empty_rows);
    check(none.rush.empty() && none.specials.count() == 0, "an empty table: no raw Drive Rush, no special");
    std::vector<Trg> big(300, Trg{ 0x2000, 2, 5 });  // more rows than a TRIGGER_FLAG holds: the first 256 only
    check(read_table(big).specials.count() == kTriggers, "rows past 255 are never read");
    check(trigger_of(t, 900) == 82, "the trigger starting 900: the highest (82, the one the game tries first)");
    check(trigger_of(t, 715) == 100 && trigger_of(t, 12345) == -1, "715 -> 100; an action no trigger starts -> -1");

    std::printf("Parry Drive Rush Specials: the group copy\n");
    Flags g46;                                       // a part of Ryu's group 46
    for (int i : { 8, 53, 72, 82, 100, 110, 120, 128, 150 }) g46.set(i);
    const Flags kept = g46.without(tab.specials);
    check(kept.count() == 5 && kept.test(8) && kept.test(100) && kept.test(110) && kept.test(120) && kept.test(128), "the copy: everything but the specials");
    check(!kept.test(53) && !kept.test(150), "the copy holds no special");
    check(g46.with(tab.specials).count() == 4, "the specials taken out: 4");
    check(g46 != kept && kept == g46.without(tab.specials), "compare");
    Flags hi;
    hi.set(0); hi.set(63); hi.set(64); hi.set(255); hi.set(256); hi.set(-1);
    check(hi.count() == 4 && hi.test(255) && !hi.test(256) && hi.w[0] == (1ull | (1ull << 63)) && hi.w[1] == 1 && hi.w[3] == (1ull << 63),
          "the 256 bits: the words' edges, nothing outside");
    check(copy_id(63, { 46 }, 46) == 64, "Ryu: group 46's copy is 64 (his highest group is 63)");
    check(copy_id(80, { 46, 12, 46 }, 12) == 81 && copy_id(80, { 46, 12, 46 }, 46) == 82, "two groups: numbered in the groups' order");
    check(copy_id(80, { 46 }, 12) == -1 && copy_id(-1, { 46 }, 46) == -1, "not a copied group, or no dictionary read: -1");

    std::printf("Parry Drive Rush Specials: the row\n");
    check(sanitize(1) == 1 && sanitize(0) == 0 && sanitize(2) == 0 && sanitize(-1) == 0, "settings.json: 1 Blocked, anything else Game");
    check(value_of_choice(1) == 0 && value_of_choice(2) == 1 && value_of_choice(7) == 0, "the row's choice 1 Game, 2 Blocked");
    check(choice_of_value(0) == 1 && choice_of_value(1) == 2 && choice_of_value(5) == 1, "a value's choice");

    std::printf("Parry Drive Rush Specials: the check line's tally\n");
    Tally ta;
    ta.add({ 660, false });
    ta.add({ 660, false });
    ta.add({ 741, false });
    ta.add({ 900, true });
    check(ta.rushes == 4 && ta.into_special == 1 && ta.into.size() == 3 && ta.into[0].first == 660 && ta.into[0].second == 2, "counted per action");
    ta.add_follow(true, 1);                      // 670 -> 1029 the next frame (Wael's 04c2fed test): a failure
    ta.add_follow(false, 9);                     // 5MP xx Hadoken on hit, frame 8: the game's own
    ta.add_follow(false, 14);                    // a later cancel
    check(ta.follow_special == 3 && ta.follow_early == 2 && ta.follow_kara == 1 && ta.failures() == 2, "follow-ups: kara = failures, later = the game's own");

    std::printf("Parry Drive Rush Specials: the follow-up's kara window (TriggerKeys as Ryu's files hold them, 15/12)\n");
    Flags sp, g15, g53, g30, g14;
    for (int i : { 48, 53, 54, 55, 56, 66, 72, 150 }) sp.set(i);              // some of his specials (66: the donkey kick)
    for (int i : { 48, 53, 66, 72, 90, 100, 110, 120 }) g15.set(i);          // group 15: specials, parry, throw, DI, SA (no normal)
    g53.set(62);                                                              // group 53: 670's own designed cancel (not in `sp` here)
    for (int i : { 53, 54, 55 }) g30.set(i);
    check(fires_on_whiff(0xd407) && fires_on_whiff(0xc007) && fires_on_whiff(0x7) && fires_on_whiff(0x1c034), "0xd407 / 0xc007 / 0x7 / 0x1c034: fire on a whiff");
    check(!fires_on_whiff(0x144f) && !fires_on_whiff(0x7f), "DEFER (0x40): never fires from its own window");
    check(!fires_on_whiff(0x140b) && !fires_on_whiff(0x144b) && !fires_on_whiff(0x1c030), "no bit 4: on hit / block only");
    check(!fires_on_whiff(0x20004) && !fires_on_whiff(0), "INHIBIT never fires; 0 reads 0x1d43b (no whiff)");
    const std::vector<KeyWin> k670 = { { 1, 19, g53, 0x144f }, { 19, 20, g53, 0x140b }, { 0, 1, g15, 0xd407 }, { 15, 20, g14, 0x140b } };
    const Window w670 = kara_window(670, k670, sp);
    check(w670.action == 670 && w670.end == 1 && !w670.too_long, "6HK 670: frames 0..1 (its frame-0 key, group 15)");
    const std::vector<KeyWin> k605 = { { 0, 1, g15, 0xc007 }, { 3, 5, g30, 0x144f }, { 5, 9, g30, 0x140b } };
    check(kara_window(605, k605, sp).end == 1, "5MP 605: frames 0..1; its 3-5 DEFER and 5-9 on-hit keys are not the kara");
    check(kara_window(614, { { 0, 1, g15, 0x144b } }, sp).end == -1, "a frame-0 key firing on hit only: no window");
    check(kara_window(700, { { 0, 1, g53, 0xc007 } }, sp).end == -1, "a frame-0 key with no special in its group: no window");
    check(kara_window(701, { { 2, 4, g15, 0xc007 } }, sp).end == -1, "a whiff window starting later (a designed follow-up): no window");
    const Window wl = kara_window(702, { { 0, 9, g15, 0xc007 } }, sp);
    check(wl.end == -1 && wl.too_long, "a frame-0 window past 4 frames: not a kara (told, never refused)");
    const std::vector<Window> ws = { kara_window(605, k605, sp), w670 };
    const std::vector<int> rush = { 740 };
    check(refuse(rush, ws, true, 670, 740, 0) && refuse(rush, ws, true, 670, 740, 1), "raw DR -> 670, a special at its frame 0 or 1: refused");
    check(!refuse(rush, ws, true, 670, 740, 2), "frame 2: the game's own");
    check(!refuse(rush, ws, true, 605, 740, 8), "raw DR 5MP xx Hadoken on hit (frame 8): the game's own");
    check(!refuse(rush, ws, true, 670, 739, 0), "after a Drive Rush cancel (739): the game's own");
    check(!refuse(rush, ws, true, 670, 1, 0) && !refuse(rush, ws, true, 670, -1, 0), "in neutral, or no previous action: the game's own");
    check(!refuse(rush, ws, true, 740, 740, 0), "the raw Drive Rush itself (its specials are out of its groups already)");
    check(!refuse(rush, ws, false, 670, 740, 0), "not a special (a Super Art, a normal): the game's own");
    check(!refuse(rush, ws, true, 611, 740, 0), "a follow-up with no window: the game's own");
    check(!refuse(rush, ws, true, 670, 740, -1), "a frame not read: never refused");
    check(window_of(ws, 605) && window_of(ws, 670) && !window_of(ws, 611) && !window_of({}, 670), "the windows by action");

    std::printf("Parry Drive Rush Specials: command grabs stay allowed (Wael 15/12; category_flags bit 18, the files of 15/12)\n");
    check(is_grab(0x20042000) && !is_blocked(0x20042000), "Zangief's SPD (trigger 93: MOVE_SP + bit 18): a command grab, never blocked");
    check(is_grab(0x20044000) && !is_blocked(0x20044000), "his OD SPD (158: MOVE_EX + bit 18): a command grab");
    check(is_grab(0x20042010) && !is_blocked(0x20042010), "Blanka's 236+K (56: MOVE_SP + bit 18, no throw box): the game's grab tag, allowed");
    check(is_blocked(0xa0002010) && !is_grab(0xa0002010) && is_blocked(0xa0004000), "Ryu's Hadoken and OD Hadoken: blocked, not grabs");
    check(!is_grab(0x48000) && !is_blocked(0x48000), "a Super Art grab (MOVE_SA + bit 18): not a special, the game's own");
    check(!is_grab(0x20800) && !is_blocked(0x20800) && !is_grab(0x40800), "the neutral throw (bit 17), a normal with bit 18: not specials");
    check(std::strcmp(kind_of(0x20042000, 2), "a command grab (allowed)") == 0 && std::strcmp(kind_of(0x20044000, 2), "an OD command grab (allowed)") == 0,
          "kind: command grab, OD command grab");
    std::vector<Trg> z(260);                         // a part of Zangief's table (the 15/12 files)
    z[91] = { 0x200000, 13, 740 };                   // his raw Drive Rush
    z[60] = { 0x20002010, 2, 900 };                  // a special (Double Lariat-like)
    z[156] = { 0x20004000, 2, 905 };                 // its OD version
    for (int i : { 93, 94, 95 }) z[static_cast<size_t>(i)] = { 0x20042000, 2, 930 + 5 * (i - 93) };   // 360+LP / MP / HP
    z[158] = { 0x20044000, 2, 945 };                 // 360+PP
    z[87] = { 0x20042000, 2, 1015 };                 // 63214+K
    z[120] = { 0x48000, 3, 1100 };                   // a Super Art grab
    z[8] = { 0x20800, 1, 700 };                      // the neutral throw
    const Table zt = read_table(z);
    check(zt.specials.count() == 2 && zt.specials.test(60) && zt.specials.test(156), "Zangief: the specials blocked: 60, 156 (never a grab)");
    check(zt.grabs.count() == 5 && zt.grabs.test(93) && zt.grabs.test(94) && zt.grabs.test(95) && zt.grabs.test(158) && zt.grabs.test(87),
          "his command grabs: 87, 93, 94, 95, 158");
    check(!zt.grabs.test(120) && !zt.grabs.test(8) && !zt.specials.test(120) && !zt.specials.test(8), "his Super Art grab and neutral throw: neither");
    Flags zg;                                        // his raw Drive Rush's group (a part)
    for (int i : { 8, 60, 87, 93, 94, 95, 120, 156, 158 }) zg.set(i);
    const Flags zkept = zg.without(zt.specials);
    check(zkept.count() == 7 && zkept.with(zt.grabs).count() == 5 && !zkept.test(60) && !zkept.test(156),
          "the copy: 2 specials out (5 command grabs kept): 7 left");
    Flags zgrabs_only;                               // a follow-up whose frame-0 key opens only his grabs (and a normal)
    for (int i : { 8, 93, 158 }) zgrabs_only.set(i);
    check(kara_window(610, { { 0, 1, zgrabs_only, 0xc007 } }, zt.specials).end == -1, "a kara window opening only command grabs: no window (kara SPD allowed)");
    check(kara_window(611, { { 0, 1, zg, 0xc007 } }, zt.specials).end == 1, "one opening his grabs and a special: frames 0..1 (for the special only)");
    const std::vector<Window> zws = { kara_window(611, { { 0, 1, zg, 0xc007 } }, zt.specials) };
    check(!refuse({ 740 }, zws, zt.specials.test(93), 611, 740, 0) && refuse({ 740 }, zws, zt.specials.test(60), 611, 740, 0),
          "raw DR -> 611, frame 0: SPD (93) allowed, the special (60) refused");

    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
