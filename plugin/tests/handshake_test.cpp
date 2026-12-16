// Unit test of plugin/src/handshake_logic.hpp (the Test Room's input handshake: the pattern, its search in the READY history, the
// decision, the match's gate). build_handshake_test.bat
#include <cstdio>
#include <cstring>
#include <string>
#include "../src/handshake_logic.hpp"

using namespace slots::hs;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-100s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}

// A READY history: every frame simulated with `fill`, the mod's pattern sent on its frames and landed `delay` frames later
static History sent(int delay, uint8_t fill = 0) {
    History h;
    for (int f = 0; f < kFrames; ++f) { h.seen[f] = 1; h.dir[f] = fill; }
    for (int f = kSendFrom; f <= kSendTo; ++f)
        if (f + delay < kFrames) h.dir[f + delay] = static_cast<uint8_t>(sent_dir(f));
    return h;
}

// A READY history holding the pattern from `start`, step i held len[i] frames, neutral elsewhere
static History by_runs(int start, const int (&len)[kSteps]) {
    History h;
    for (int f = 0; f < kFrames; ++f) h.seen[f] = 1;
    int j = start;
    for (int i = 0; i < kSteps; ++i)
        for (int t = 0; t < len[i]; ++t) h.dir[j++] = kPattern[i];
    return h;
}

int main() {
    std::printf("the pattern sent\n");
    check(sent_dir(kSendFrom - 1) == -1 && sent_dir(kSendTo + 1) == -1 && sent_dir(kSendFrom) == 1 && sent_dir(kSendFrom + 1) == 1 &&
              sent_dir(kSendFrom + 2) == 2 && sent_dir(kSendTo) == 8,
          "READY frames 20..39 only, each step 2 frames: U U D D ... R R");
    bool changes = true, clean = true;
    for (int i = 0; i < kSteps; ++i) {
        if (i && kPattern[i] == kPattern[i - 1]) changes = false;
        if (!kPattern[i] || (kPattern[i] & 3) == 3 || (kPattern[i] & 12) == 12) clean = false;
    }
    check(changes && clean, "every step a change, never neutral, never up+down or left+right (the game would clean them)");
    check(with_dir(0x12345670u, 9) == 0x12345679u && with_dir(0x0000001Fu, 2) == 0x00000012u && with_dir(0xABCDu, -1) == 0xABCDu,
          "the 4 direction bits replaced, the buttons and the rest of the word kept; outside: the word untouched");
    check(mirrored(4) == 8 && mirrored(8) == 4 && mirrored(5) == 9 && mirrored(6) == 10 && mirrored(1) == 1 && mirrored(2) == 2, "left / right mirrored");
    {
        // the version (16/12): the 15/12 builds' pattern (U D L R UL DR UR DL U R) is never taken, as sent or mirrored, any delay
        static const uint8_t k1512[kSteps] = { 1, 2, 4, 8, 5, 10, 9, 6, 1, 8 };
        bool never = true;
        for (int mir = 0; mir < 2; ++mir)
            for (int delay = 0; delay <= 24; ++delay) {
                History h;
                for (int f = 0; f < kFrames; ++f) h.seen[f] = 1;
                for (int f = kSendFrom; f <= kSendTo; ++f) {
                    const uint8_t d = k1512[(f - kSendFrom) / kHold];
                    h.dir[f + delay] = mir ? mirrored(d) : d;
                }
                never = never && find(h).start < 0;
            }
        bool differs = false;
        for (int i = 0; i < kSteps; ++i) differs = differs || kPattern[i] != k1512[i];
        check(never && differs, "the 15/12 builds' pattern (another version): never found, mirrored or not, any delay 0..24");
    }

    std::printf("the search\n");
    {
        const Found f0 = find(sent(0)), f3 = find(sent(3)), f24 = find(sent(24));
        check(f0.start == kSendFrom && f0.end == kSendTo && !f0.mirror, "no delay: found on frames 20..39");
        check(f3.start == kSendFrom + 3 && f3.end == kSendTo + 3, "3 frames of input delay: found 3 frames later");
        check(f24.start == kSendFrom + 24, "24 frames of delay: still found (the window's end)");
        check(find(sent(25)).start < 0, "25 frames of delay: past the window, not found");
        check(find(sent(4, 1)).start >= 0, "the player held up (the first step's direction) before: still found");
        check(find(sent(4, 8)).start >= 0 && find(sent(4, 8)).end == kSendTo + 4 + 2, "the player holds right (the last step's) after: found, the end counted at 4");
    }
    {
        check(find(by_runs(25, { 2, 2, 3, 1, 2, 2, 2, 2, 2, 2 })).start == 25, "a frame repeated or dropped by the delay changing: still found (each step 1..4 frames)");
        check(find(by_runs(25, { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 })).start == 25 && find(by_runs(25, { 4, 4, 4, 4, 4, 4, 4, 4, 4, 4 })).start == 25,
              "every step 1 frame, or every step 4 frames: found");
        check(find(by_runs(25, { 2, 2, 5, 2, 2, 2, 2, 2, 2, 2 })).start < 0, "a step held 5 frames: not found");
        check(find(by_runs(25, { 2, 2, 2, 2, 2, 2, 2, 2, 2, 9 })).start == 25, "the last step held on by the player: found");
    }
    {
        History h = sent(2);
        for (int f = 0; f < kFrames; ++f) h.dir[f] = mirrored(h.dir[f]);
        const Found f = find(h);
        check(f.start == kSendFrom + 2 && f.mirror, "the history read left / right mirrored: found, said");
    }
    {
        History h = sent(2);
        h.dir[kSendFrom + 2 + 9] = 0;                          // step 5 (UL) became neutral on its second frame and step 6 never came
        h.dir[kSendFrom + 2 + 10] = 0;
        h.dir[kSendFrom + 2 + 11] = 0;
        const Found f = find(h);
        check(f.start < 0 && f.step == 5 && f.want == 10 && f.got == 0, "a step missing: not found, the furthest step told (step 6, wanted 10, got 0)");
        check(found_text(f).find("step 6 of 10") != std::string::npos, "the log says which step");
        History u = sent(2);
        u.seen[kSendFrom + 2 + 6] = 0;
        check(find(u).start < 0, "a frame of the pattern never simulated (recording missed it): not found");
        History none;
        check(find(none).start < 0 && find(none).step <= 0, "nothing recorded: not found");
    }
    {
        // a human: every direction in turn, each held 3 frames (a fast player rolling the stick): not the pattern
        History h;
        for (int f = 0; f < kFrames; ++f) { h.seen[f] = 1; h.dir[f] = static_cast<uint8_t>("\x01\x09\x08\x0a\x02\x06\x04\x05"[(f / 3) % 8]); }
        check(find(h).start < 0, "a player rolling the stick round and round: not the pattern");
        History k;
        for (int f = 0; f < kFrames; ++f) { k.seen[f] = 1; k.dir[f] = static_cast<uint8_t>((f % 2) ? 4 : 8); }
        check(find(k).start < 0, "a player shaking left / right every frame: not the pattern");
    }

    std::printf("the decision\n");
    {
        History both[2] = { sent(3), sent(3) };
        const Verdict v = decide(both, false, true);
        check(v.apply && std::strcmp(v.code, "both") == 0, "both patterns seen: applied");
        History p2[2] = { sent(3), sent(0, 0) };
        p2[1] = History{};
        for (int f = 0; f < kFrames; ++f) p2[1].seen[f] = 1;
        const Verdict w = decide(p2, false, true);
        check(!w.apply && std::strcmp(w.code, "p2_missing") == 0, "P2 without the mod (its READY all neutral): nothing applied, P2 named");
        History p1[2] = { History{}, sent(4) };
        check(!decide(p1, false, true).apply && std::strcmp(decide(p1, false, true).code, "p1_missing") == 0, "P1's missing: nothing, P1 named");
        check(!decide(both, true, true).apply && std::strcmp(decide(both, true, true).code, "vanilla") == 0, "two_pc_vanilla: never applied");
        check(!decide(both, false, false).apply && std::strcmp(decide(both, false, false).code, "off") == 0, "the handshake off: never applied");
        History a[2] = { sent(3), sent(5) }, b[2] = { sent(3), sent(5) };
        check(decide(a, false, true).digest == decide(b, true, true).digest, "the same histories: the same digest on both PCs (vanilla or not)");
        b[1].dir[kShowTo] ^= 1;
        check(decide(a, false, true).digest != decide(b, false, true).digest, "one frame apart: another digest");
        check(history_text(sent(0)).size() == static_cast<size_t>(kShowTo - kShowFrom + 1) && history_text(sent(0)).compare(0, 8, "00001122") == 0 &&
                  history_text(History{})[0] == '.',
              "the history shown: one hex digit per frame from 16, '.' never simulated");
    }

    std::printf("the match's gate\n");
    {
        Gate g;
        Obs o;
        o.battle = true; o.pl0 = 1; o.pl1 = 2; o.room = true; o.n = 10; o.p = 5; o.x = 100; o.r = 1;
        o.round = 0; o.fight = 0; o.stage = 1;
        Event e = g.step(o);
        check(e.arm && g.may_send() && !g.applies(), "the battle seen at STAGE_INIT: armed, may send, nothing applied yet");
        o.fight = 2; o.stage = 40;
        e = g.step(o);
        check(!e.arm && !e.decide && g.may_send(), "the intro: waiting");
        o.fight = kReady;
        o.stage = kDecideAt - 1;
        check(!g.step(o).decide, "READY before frame 150: waiting");
        o.stage = kDecideAt;
        e = g.step(o);
        check(e.decide && !e.late, "READY frame 150: decide (40 frames before FIGHT)");
        g.settle(true, e.late);
        check(g.applies() && !g.may_send() && g.n == 10 && g.r == 1, "both seen: the room's values apply, nothing more sent");
        o.fight = 4; o.stage = 1000; o.round = 1; o.room = false;
        e = g.step(o);
        check(g.applies() && !e.end, "round 2, the room not read this frame: still applied (decided once per match)");
        o.fight = kFinish;
        g.step(o);
        o.round = 0; o.fight = 0;
        e = g.step(o);
        check(e.end && e.ended_decided && e.arm && !g.applies() && g.may_send(), "FINISH then round 1 again: the match over (its check), a new match armed");
        o.battle = false;
        e = g.step(o);
        check(e.end && !e.ended_ready_seen && g.st == Gate::Idle, "the battle over: ended (the new match never reached READY: no check line wanted)");
    }
    {
        Gate g;
        Obs o;
        o.battle = true; o.pl0 = 1; o.pl1 = 2; o.room = true; o.n = 10; o.round = 0; o.fight = 0; o.stage = 0;
        g.step(o);
        o.fight = kReady; o.stage = kDecideAt;
        g.settle(true, g.step(o).late);
        o.fight = 6; o.stage = 3000;
        g.step(o);
        o.round = 0; o.fight = 1; o.stage = 0;
        Event e0 = g.step(o);
        check(!e0.end && g.applies(), "round 2 starting, ROUND_INIT read once with RoundNo still 0: the same match (no FINISH seen)");
        Gate w;
        o.round = 1; o.fight = 0;
        w.step(o);
        o.round = 0; o.fight = 4; o.stage = 200;
        Event e = w.step(o);
        check(e.decide && e.late && !w.may_send(), "first seen in round 2: never sent; the fight on: decided late (said)");
        check(!Gate{}.may_send(), "idle: nothing sent");
        Gate h;
        Obs q = o;
        q.round = 0; q.fight = kReady; q.stage = 30;
        h.step(q);
        check(!h.may_send(), "armed in READY (late): its pattern never sent (so the other PC cannot apply either)");
        Gate k;
        Obs r = o;
        r.round = 0; r.fight = 0; r.room = false;
        k.step(r);
        r.fight = kReady; r.stage = kDecideAt;
        e = k.step(r);
        k.settle(true, e.late);
        check(e.decide && !k.applies(), "not a Test Room: never applies, both patterns or not");
        Gate m;
        Obs s = o;
        s.round = 0; s.fight = 0; s.pl0 = 1; s.pl1 = 2;
        m.step(s);
        s.fight = kReady; s.stage = kDecideAt;
        m.settle(true, m.step(s).late);
        s.pl1 = 3;
        e = m.step(s);
        check(e.end && e.arm && !m.applies(), "other fighters: the match over, a new one armed, nothing applied");
    }

    std::printf("the game's direction flags (15/12 21:02: the layers)\n");
    {
        const DirFlags def;
        check(def.usable() && dir_of(0x12345679u, def) == 9 && with_dir_f(0x12345670u, 9, def) == 0x12345679u && with_dir_f(0xABCDu, -1, def) == 0xABCDu,
              "flags 1 2 4 8: the same as with_dir, read back the same");
        DirFlags odd;
        odd.u = 0x10; odd.d = 0x20; odd.l = 0x40; odd.r = 0x80;
        check(odd.usable() && with_dir_f(0x0000000Fu, 5, odd) == 0x0000005Fu && dir_of(0x0000005Fu, odd) == 5,
              "other flags (0x10..0x80): the pattern written in them, the low bits kept, read back");
        DirFlags bad;
        bad.l = bad.u;
        check(!bad.usable(), "two directions on one bit: not usable (1 2 4 8 kept)");
    }
    std::printf("the decision over the layers\n");
    {
        static History L[kLayers][2];
        History zero;
        for (int f = 0; f < kFrames; ++f) zero.seen[f] = 1;
        for (int i = 0; i < kLayers; ++i) L[i][0] = L[i][1] = zero;
        Verdict v = decide_any(L, false, true);
        check(!v.apply && std::strcmp(v.code, "none") == 0 && v.layer == -1, "15/12 21:02 (every layer neutral): nothing, \"none\"");
        const uint32_t d0 = v.digest;
        L[2][0] = sent(3);
        L[2][1] = sent(3);
        L[3][0] = sent(3);
        L[3][1] = sent(3);
        v = decide_any(L, false, true);
        check(v.apply && v.layer == 2 && v.digest != d0, "both patterns in Info._InputNew (the command word neutral): applied, its layer the first holding both");
        L[2][1] = zero;
        L[3][1] = zero;
        L[1][1] = sent(5);
        v = decide_any(L, false, true);
        check(!v.apply && std::strcmp(v.code, "split") == 0, "P1's in one layer, P2's only in another: nothing (\"split\")");
        L[1][1] = zero;
        v = decide_any(L, false, true);
        check(!v.apply && std::strcmp(v.code, "p2_missing") == 0, "P2's nowhere: nothing (P2 without the mod?)");
        check(!decide_any(L, true, true).apply && std::strcmp(decide_any(L, true, true).code, "vanilla") == 0 && !decide_any(L, false, false).apply,
              "vanilla, or the handshake off: never");
        History again = L[2][0];
        L[0][0] = again;
        L[0][1] = sent(3);
        v = decide_any(L, false, true);
        check(v.apply && v.layer == 0, "both in the command word: that layer first (as before)");
    }
    {
        uint32_t w[8] = { 0, 0, 1, 1, 2, 0, 0, 0 };
        uint8_t seen[8] = { 1, 1, 1, 1, 1, 0, 0, 1 };
        const std::string rt = runs_text(w, seen, 0, 7);
        check(rt == "f0-1 00000000, f2-3 00000001, f4 00000002, f5-6 -, f7 00000000", "raw words shown as runs");
        if (rt != "f0-1 00000000, f2-3 00000001, f4 00000002, f5-6 -, f7 00000000") std::printf("    got: %s\n", rt.c_str());
    }

    std::printf(g_fails ? "\n%d FAIL\n" : "\nall ok\n", g_fails);
    return g_fails ? 1 : 0;
}
