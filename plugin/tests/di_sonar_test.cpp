// Unit test of plugin/src/di_sonar_logic.hpp (Drive Impact Sonar: the schedule, pitch, volume, the row's level, the file and its
// migration, the frame stamps, the queue, the ping's sound and its mix, the clip; no game call is hooked). build_di_sonar_test.bat
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include "../src/di_sonar_logic.hpp"

using namespace slots::disonar;
using slots::Json;
using slots::json_parse;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-100s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}

// Feeds frames to a track, one read per entry; returns the action frames pings fired at (index order)
struct Fired { int index, frame; };
static std::vector<Fired> run(Track& t, const std::vector<std::pair<int, int>>& reads, uint32_t& now, int fighter = 1, int* dropped = nullptr) {
    std::vector<Fired> out;
    for (auto [action, frame] : reads) {
        const Step s = track(t, is_di(fighter, action), action, frame, now++);
        if (s.ping >= 0) out.push_back({ s.ping, frame });
        if (dropped) *dropped += s.dropped;
    }
    return out;
}
static bool frames_are(const std::vector<Fired>& f, std::vector<int> want_frames, std::vector<int> want_idx) {
    if (f.size() != want_frames.size()) return false;
    for (size_t i = 0; i < f.size(); ++i) if (f[i].frame != want_frames[i] || f[i].index != want_idx[i]) return false;
    return true;
}

// Magnitude of `hz` in x (Goertzel)
static double goertzel(const std::vector<float>& x, size_t from, size_t n, double hz, double rate) {
    const double w = 2.0 * 3.14159265358979323846 * hz / rate, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (size_t i = from; i < from + n && i < x.size(); ++i) { const double s = x[i] + c * s1 - s2; s2 = s1; s1 = s; }
    return std::sqrt(s1 * s1 + s2 * s2 - c * s1 * s2);
}
static float peak(const std::vector<float>& x) { float p = 0; for (float v : x) p = std::max(p, std::fabs(v)); return p; }

// What the first build (9db030f4, Off / On) reads from di_sonar.json: its parse_on, word for word. An older Slots Loader meeting a file
// this one wrote must read it sensibly.
static bool old_build_parse_on(std::string text, bool& ok) {
    ok = true;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    if (text.empty()) return false;
    Json j;
    if (!json_parse(text, j) || j.kind != Json::Object) { ok = false; return false; }
    const Json* v = j.get("on");
    if (!v) return false;
    if (v->kind == Json::Bool) return v->b;
    if (v->kind == Json::Number) return v->num != 0;
    return false;
}
// What the first build wrote (its write_on)
static std::string old_build_write_on(bool on) {
    return "{\n    \"_readme\": \"Drive Impact Sonar (SF6 OVERDRIVE EDITION, Slots Loader; Options > Audio): the Drive Impact's startup sound "
           "becomes 7 rising sonar pings until the hit. on: true / false.\",\n    \"on\": " + std::string(on ? "true" : "false") + "\n}\n";
}

// The 7 pings as the game frames would start them (one every 4 frames at 60 fps), mono, rendered in 480-frame buffers
static std::vector<float> sequence(uint32_t rate, size_t seconds_x10, int sides, float gain = 1.0f) {
    Synth s; s.prepare(rate);
    const size_t total = rate * seconds_x10 / 10;
    std::vector<float> out(total, 0.0f);
    const size_t every = static_cast<size_t>(std::lround(rate * 4.0 / 60.0));
    int next = 0;
    for (size_t at = 0; at < total; at += 480) {
        while (next < kPings && static_cast<size_t>(next) * every <= at) { for (int k = 0; k < sides; ++k) s.start(next, gain); ++next; }
        s.render_add(&out[at], std::min<size_t>(480, total - at), 1);
    }
    return out;
}

int main() {
    std::printf("DI sonar: the Drive Impact\n");
    check(is_di(1, 855) && is_di(-1, 855) && !is_di(1, 862) && !is_di(1, 854), "action 855 for the fighters (and an unread fighter)");
    check(is_di(kFighterJamie, 862) && is_di(kFighterJamie, 863) && !is_di(kFighterJamie, 855), "Jamie: 862 / 863, not 855");
    check(frame_of_sfix(0) == 0 && frame_of_sfix(4 << 16) == 4 && frame_of_sfix((24 << 16) | 0x8000) == 24 && frame_of_sfix(-(1 << 16)) == -1,
          "via.sfix: the whole frame is the raw value >> 16");
    check(ping_frame(0) == 0 && ping_frame(6) == 24 && ping_frame(6) == kHitFrame - 1, "pings at 0..24, the last one frame before the hit");

    std::printf("DI sonar: the schedule\n");
    {
        Track t; uint32_t now = 100;
        std::vector<std::pair<int, int>> r;
        for (int f = 0; f <= 40; ++f) r.push_back({ 855, f });
        r.push_back({ 1, 0 });
        auto f = run(t, r, now);
        check(frames_are(f, { 0, 4, 8, 12, 16, 20, 24 }, { 0, 1, 2, 3, 4, 5, 6 }), "one frame per read: pings 0..6 at frames 0, 4 ... 24");
    }
    {   // the frame read once per game frame but the DI entered at frame 1 (the request's frame)
        Track t; uint32_t now = 0;
        std::vector<std::pair<int, int>> r = { { 3, 9 } };
        for (int f = 1; f <= 26; ++f) r.push_back({ 855, f });
        auto f = run(t, r, now);
        check(frames_are(f, { 1, 4, 8, 12, 16, 20, 24 }, { 0, 1, 2, 3, 4, 5, 6 }), "first seen at frame 1: ping 0 at once, then on time");
    }
    {   // hit-stop holds the frame: nothing fires twice, nothing early
        Track t; uint32_t now = 0;
        std::vector<std::pair<int, int>> r;
        for (int f = 0; f <= 10; ++f) r.push_back({ 855, f });
        for (int k = 0; k < 12; ++k) r.push_back({ 855, 10 });   // armour absorbed a hit: the frame held
        for (int f = 11; f <= 30; ++f) r.push_back({ 855, f });
        auto f = run(t, r, now);
        check(frames_are(f, { 0, 4, 8, 12, 16, 20, 24 }, { 0, 1, 2, 3, 4, 5, 6 }), "hit-stop (the frame held 12 reads): the same 7 pings");
    }
    {   // an online rollback moves the frame back: no ping again
        Track t; uint32_t now = 0;
        std::vector<std::pair<int, int>> r;
        for (int f = 0; f <= 9; ++f) r.push_back({ 855, f });
        for (int f = 5; f <= 30; ++f) r.push_back({ 855, f });    // back to 5
        auto f = run(t, r, now);
        check(frames_are(f, { 0, 4, 8, 12, 16, 20, 24 }, { 0, 1, 2, 3, 4, 5, 6 }), "rollback (frame 9 -> 5): each ping once");
    }
    {   // a DI first seen late (a rollback showed it at frame 6): the latest due ping only
        Track t; uint32_t now = 0;
        std::vector<std::pair<int, int>> r = { { 1, 3 } };
        for (int f = 6; f <= 30; ++f) r.push_back({ 855, f });
        int dropped = 0;
        auto f = run(t, r, now, 1, &dropped);
        check(frames_are(f, { 6, 8, 12, 16, 20, 24 }, { 1, 2, 3, 4, 5, 6 }) && dropped == 1, "first seen at frame 6: ping 1 (ping 0 dropped), then on time");
    }
    {   // frames skipped (a hitch, a faster replay): no burst
        Track t; uint32_t now = 0;
        auto f = run(t, { { 855, 0 }, { 855, 2 }, { 855, 13 }, { 855, 14 }, { 855, 25 } }, now);
        check(frames_are(f, { 0, 13, 25 }, { 0, 3, 6 }), "frames 2 -> 13 -> 25: one ping per read, the latest due");
    }
    {   // left before 24: the rest dropped; a real new DI later starts again
        Track t; uint32_t now = 0;
        std::vector<std::pair<int, int>> r;
        for (int f = 0; f <= 13; ++f) r.push_back({ 855, f });
        Step last;
        for (auto [a, fr] : r) last = track(t, true, a, fr, now++);
        const Step out = track(t, false, 200, 0, now++);          // hit: the DI left at frame 13
        check(out.left && out.done.count() == 4 && out.done.fired_at[3] == 12 && out.done.fired_at[4] == -1, "left at frame 13: 4 pings, the rest dropped");
        for (int k = 0; k < 40; ++k) track(t, false, 200, k, now++);
        const Step again = track(t, true, 855, 0, now++);
        check(again.entered && again.ping == 0, "a new DI 40 frames later: a new entry, ping 0");
    }
    {   // a rollback undoes the DI for a few frames then puts it back: the same DI
        Track t; uint32_t now = 0;
        for (int f = 0; f <= 9; ++f) track(t, true, 855, f, now++);
        track(t, false, 1, 3, now++);
        track(t, false, 1, 4, now++);
        const Step back = track(t, true, 855, 8, now++);
        check(back.resumed && !back.entered && back.ping == -1, "DI -> 2 frames of another action -> DI again (frame 8): resumed, no ping again");
        const Step at12 = track(t, true, 855, 12, now++);
        check(at12.ping == 3, "...and it goes on: ping 3 at frame 12");
    }
    {   // Jamie's two DIs: 862 -> 863 is one DI
        Track t; uint32_t now = 0;
        std::vector<std::pair<int, int>> r;
        for (int f = 0; f <= 10; ++f) r.push_back({ 862, f });
        for (int f = 11; f <= 26; ++f) r.push_back({ 863, f });
        auto f = run(t, r, now, kFighterJamie);
        check(frames_are(f, { 0, 4, 8, 12, 16, 20, 24 }, { 0, 1, 2, 3, 4, 5, 6 }), "Jamie 862 then 863: one DI, 7 pings");
    }

    std::printf("DI sonar: pitch, volume\n");
    {
        bool up = true;
        for (int i = 1; i < kPings; ++i) up = up && ping_hz(i) > ping_hz(i - 1);
        const double rise = 12.0 * std::log2(ping_hz(6) / ping_hz(0));
        check(up && std::fabs(rise - kRiseSemitones) < 1e-9, "each ping higher, 5 semitones from the first to the last");
        check(ping_hz(0) >= 1150 && ping_hz(0) <= 1250 && ping_hz(6) > 1500 && ping_hz(6) < 1700, "1180 Hz to about 1575 Hz");
        check(ping_hz(-3) == ping_hz(0) && ping_hz(9) == ping_hz(6), "out-of-range indexes clamped");
        check(volume_gain(10, 10) == 1.0f && volume_gain(0, 10) == 0.0f && volume_gain(10, 0) == 0.0f && std::fabs(volume_gain(5, 8) - 0.4f) < 1e-6f &&
                  volume_gain(14, 99) == 1.0f && volume_gain(-1, 10) == 0.0f, "volume: SE x master, each step / 10, clamped");
        const double db6to10 = 20.0 * std::log10(step_gain(10) / step_gain(6));
        check(std::fabs(db6to10 - 4.4) < 0.1, "6 to 10 = 4.4 dB, as the game's measured steps (master_gain_logic.hpp)");
    }

    std::printf("DI sonar: the row's level\n");
    {
        check(kLevelDefault == 0 && kLevelMax == 10 && kLevelOn == 1, "0..10, default 0 (Off), the first build's On read as 1");
        auto db = [](float g) { return 20.0 * std::log10(static_cast<double>(g)); };
        check(level_gain(0) == 0.0f, "0 = nothing");
        check(std::fabs(level_gain(1) - 1.9953f) < 1e-3f && std::fabs(db(level_gain(1)) - 6.0) < 1e-4,
              "1 = +6 dB over the first build's On (the first 0..10 row's 10)");
        bool steps = true;
        for (int v = 1; v < kLevelMax; ++v) steps = steps && std::fabs(db(level_gain(v + 1)) - db(level_gain(v)) - 2.0) < 1e-4;
        check(steps, "each step +2 dB");
        check(std::fabs(db(level_gain(10)) - 24.0) < 1e-4, "10 = +24 dB over the first build's On (x15.8)");
        check(level_gain(-4) == 0.0f && level_gain(25) == level_gain(10), "out of range clamped");
        bool prod = true;
        for (int v = 0; v <= 10; ++v) for (int se = 0; se <= 10; ++se) for (int m = 0; m <= 10; ++m)
            prod = prod && ping_gain(v, se, m) == level_gain(v) * volume_gain(se, m);
        check(prod, "level x SE x Master, for every level / SE / Master");
        check(ping_gain(0, 10, 10) == 0.0f && ping_gain(10, 0, 10) == 0.0f, "level 0 or SE 0: silent");
        check(clamp_level(0) == 0 && clamp_level(7) == 7 && clamp_level(6.6) == 7 && clamp_level(6.4) == 6 && clamp_level(-2) == 0 &&
                  clamp_level(11) == 10 && clamp_level(1e30) == 10 && clamp_level(std::nan("")) == 0, "a row / file value read: rounded, 0..10, NaN = 0");
        Synth z; z.prepare(48000);
        z.start(0, ping_gain(0, 10, 10));
        check(!z.active(), "level 0: no voice started, nothing played");
    }

    std::printf("DI sonar: the file\n");
    {
        bool ok = false, legacy = false;
        check(parse_level("", ok, &legacy) == 0 && ok && !legacy && parse_level("{}", ok, &legacy) == 0 && ok && !legacy, "missing / empty: 0 (Off)");
        check(parse_level("{\"level\": 7}", ok, &legacy) == 7 && ok && !legacy && parse_level("{\"level\": 0}", ok) == 0 &&
                  parse_level("{\"level\": 10}", ok) == 10, "level read");
        check(parse_level("{\"level\": 14}", ok) == 10 && parse_level("{\"level\": -3}", ok) == 0 && parse_level("{\"level\": 6.6}", ok) == 7,
              "level clamped, rounded");
        check(parse_level("{\"level\": 7, \"on\": false}", ok) == 7 && parse_level("{\"level\": 0, \"on\": true}", ok, &legacy) == 0 && !legacy,
              "level wins over on");
        check(parse_level("{\"level\": \"x\", \"on\": true}", ok, &legacy) == kLevelOn && legacy, "a level that is no number: on read instead");
        check(parse_level("\xEF\xBB\xBF{\"level\": 3}", ok) == 3 && ok, "a BOM");
        check(parse_level("{broken", ok) == 0 && !ok, "unreadable: 0, refused (never written over)");
        // the first build's files
        check(parse_level(old_build_write_on(true), ok, &legacy) == kLevelOn && ok && legacy, "the first build's On file: level 1 (the nearest)");
        check(parse_level(old_build_write_on(false), ok, &legacy) == 0 && ok && legacy, "the first build's Off file: 0");
        check(parse_level("{\"on\": true}", ok) == 1 && parse_level("{\"on\": false}", ok) == 0 && parse_level("{\"on\": 1}", ok) == 1 &&
                  parse_level("{\"on\": 0}", ok) == 0, "on: true / 1 = 1, false / 0 = 0");
        bool round = true;
        for (int v = 0; v <= kLevelMax; ++v) round = round && parse_level(write_level(v), ok, &legacy) == v && ok && !legacy;
        check(round, "every level written then read back");
        check(parse_level(write_level(25), ok) == 10 && parse_level(write_level(-1), ok) == 0, "a level out of range written clamped");
        // a file this build wrote, read by the first build
        bool old_ok = true;
        for (int v = 0; v <= kLevelMax; ++v) {
            bool o = false;
            old_ok = old_ok && old_build_parse_on(write_level(v), o) == (v > 0) && o;
        }
        check(old_ok, "an older build reads this file: 0 = Off, 1..10 = On (its one level, = 5)");
    }

    std::printf("DI sonar: the frame stamps\n");
    {
        check(stamp_diff(5, 3) == 2 && stamp_diff(3, 5) == -2 && stamp_diff(1, kStampMask) == 2 && stamp_diff(kStampMask, 1) == -2, "stamps across the wrap");
    }

    std::printf("DI sonar: the queue\n");
    {
        PingQueue q;
        PingEvent e;
        check(q.empty() && !q.pop(e), "empty");
        int pushed = 0;
        for (int i = 0; i < 40; ++i) { PingEvent x; x.index = i % 7; pushed += q.push(x); }
        check(pushed == static_cast<int>(PingQueue::kSize), "full at 32: the rest refused");
        int popped = 0, order_ok = 1;
        while (q.pop(e)) { order_ok &= e.index == popped % 7; ++popped; }
        check(popped == 32 && order_ok && q.empty(), "taken in order");
        // one producer, one consumer on two threads
        PingQueue q2;
        const int N = 200000;
        long long sum = 0;
        std::thread cons([&] { int got = 0; PingEvent x; while (got < N) if (q2.pop(x)) { sum += x.stamp; ++got; } });
        for (int i = 0; i < N;) { PingEvent x; x.stamp = static_cast<uint32_t>(i); if (q2.push(x)) ++i; }
        cons.join();
        check(sum == static_cast<long long>(N) * (N - 1) / 2, "two threads: every event once, none torn");
    }

    std::printf("DI sonar: the ping's sound\n");
    for (uint32_t rate : { 48000u, 44100u }) {
        char what[160];
        Synth s; s.prepare(rate);
        std::vector<float> one(rate / 2, 0.0f);
        s.start(0, 1.0f);
        s.render_add(one.data(), one.size(), 1);
        const float p1 = peak(one);
        std::snprintf(what, sizeof what, "%u Hz: one ping peaks at %.3f (%.1f dBFS), near -12 dBFS", rate, p1, 20.0 * std::log10(p1));
        check(p1 > 0.18f && p1 < 0.30f, what);
        bool soft = std::fabs(one[0]) < 1e-6f;
        for (size_t i = 0; i < 8; ++i) soft = soft && std::fabs(one[i]) < 0.03f;
        check(soft, "it starts from silence (no click), the attack ramps");
        float jump = 0;
        for (size_t i = 1; i < one.size(); ++i) jump = std::max(jump, std::fabs(one[i] - one[i - 1]));
        const float max_jump = static_cast<float>(kBaseAmp * 2.0 * 3.14159265358979323846 * ping_hz(0) * kPartialRatio / rate * 1.5);
        check(jump < max_jump, "no step anywhere (a sine's largest step at most)");
        const size_t at150 = rate * 150 / 1000, at200 = rate * 200 / 1000;
        float tail = 0;
        for (size_t i = at200; i < at200 + rate / 100; ++i) tail = std::max(tail, std::fabs(one[i]));
        check(tail < p1 * 0.05f && tail > 0.0f, "decayed by more than 26 dB at 200 ms (the echo still ringing)");
        float mid = 0, late = 0;
        for (size_t i = at150 - rate / 200; i < at150; ++i) mid = std::max(mid, std::fabs(one[i]));
        for (size_t i = rate * 300 / 1000; i < rate * 310 / 1000; ++i) late = std::max(late, std::fabs(one[i]));
        check(mid < p1 * 0.15f, "at 150 ms under -16 dB (the ping at -32 dB, its echo 40 ms into its own decay)");
        check(late < p1 * 0.01f, "at 300 ms, ping and echo under -40 dB");
        // the tone: the strongest of the 7 pitches is its own
        for (int i : { 0, 3, 6 }) {
            Synth t; t.prepare(rate);
            std::vector<float> x(rate / 10, 0.0f);
            t.start(i, 1.0f);
            t.render_add(x.data(), x.size(), 1);
            const size_t n = rate * 40 / 1000;
            const double own = goertzel(x, 0, n, ping_hz(i), rate);
            bool best = true;
            for (int k = 0; k < kPings; ++k) if (k != i) best = best && goertzel(x, 0, n, ping_hz(k), rate) < own;
            std::snprintf(what, sizeof what, "%u Hz: ping %d sounds at %.0f Hz (the strongest of the 7 pitches)", rate, i, ping_hz(i));
            check(best, what);
        }
        // the echo: 110 ms later, faint
        {
            const size_t e0 = static_cast<size_t>(rate * kEchoMs / 1000.0);
            float echo = 0;
            for (size_t i = e0; i < e0 + rate / 50; ++i) echo = std::max(echo, std::fabs(one[i]));
            float pre = 0;
            for (size_t i = e0 - rate / 200; i < e0; ++i) pre = std::max(pre, std::fabs(one[i]));
            check(echo > pre * 2.0f && echo < p1 * 0.3f, "a faint echo 110 ms later");
        }
        check(!s.active() || s.playing() == 0, "after 500 ms: every voice ended");
        // the 7 pings, one side and both sides at once
        const std::vector<float> seq = sequence(rate, 8, 1), both = sequence(rate, 8, 2);
        std::snprintf(what, sizeof what, "%u Hz: the 7 pings peak at %.3f (%.1f dBFS): under -6 dBFS", rate, peak(seq), 20.0 * std::log10(peak(seq)));
        check(peak(seq) < 0.5f, what);
        std::snprintf(what, sizeof what, "%u Hz: both sides' DIs on the same frame peak at %.3f: under full scale", rate, peak(both));
        check(peak(both) < 0.95f, what);
        check(peak(sequence(rate, 8, 1, 0.3f)) < peak(seq) * 0.31f, "a lower volume scales the pings");
        // level 1: the first 0..10 row's 10 (x2), sample for sample (under the limiter's knee: untouched)
        const std::vector<float> seq1 = sequence(rate, 8, 1, level_gain(1)), seq10 = sequence(rate, 8, 1, level_gain(10));
        bool same = seq1.size() == seq.size() && peak(seq1) < kLimitKnee;
        for (size_t i = 0; same && i < seq.size(); ++i) same = std::fabs(seq1[i] - level_gain(1) * seq[i]) < 1e-5f;
        std::snprintf(what, sizeof what, "%u Hz: level 1's 7 pings peak at %.3f (%.1f dBFS): the previous 10, untouched by the limiter", rate,
                      peak(seq1), 20.0 * std::log10(peak(seq1)));
        check(same, what);
        // level 10: limited, never past the ceiling, and far louder (its energy over the 7 pings)
        auto energy = [](const std::vector<float>& v) { double e = 0; for (float x : v) e += static_cast<double>(x) * x; return e; };
        const double louder = 10.0 * std::log10(energy(seq10) / energy(seq1));
        std::snprintf(what, sizeof what, "%u Hz: level 10's 7 pings peak at %.3f (under %.2f) and carry %+.1f dB of energy over level 1's",
                      rate, peak(seq10), kLimitCeil, louder);
        check(peak(seq10) <= kLimitCeil && louder > 9.0, what);
    }

    std::printf("DI sonar: the mix\n");
    {
        Synth s; s.prepare(48000);
        s.start(2, 1.0f);
        std::vector<float> st(2 * 4800, 0.25f), six(6 * 4800, 0.25f), mono(4800, 0.0f);
        s.render_add(st.data(), 4800, 2);
        Synth s6; s6.prepare(48000); s6.start(2, 1.0f);
        s6.render_add(six.data(), 4800, 6);
        Synth s1; s1.prepare(48000); s1.start(2, 1.0f);
        s1.render_add(mono.data(), 4800, 1);
        bool same = true, others = true, added = false;
        for (size_t f = 0; f < 4800; ++f) {
            same = same && st[f * 2] == st[f * 2 + 1] && st[f * 2] == six[f * 6] && six[f * 6] == six[f * 6 + 1] && std::fabs(st[f * 2] - 0.25f - mono[f]) < 1e-7f;
            for (int c = 2; c < 6; ++c) others = others && six[f * 6 + c] == 0.25f;
            added = added || std::fabs(st[f * 2] - 0.25f) > 0.05f;
        }
        check(same && added, "added onto what is there, front left = front right (stereo, 5.1, mono the same)");
        check(others, "5.1: centre, LFE and surrounds untouched");
        std::vector<float> keep(2 * 480, 0.5f);
        Synth idle; idle.prepare(48000);
        idle.render_add(keep.data(), 480, 2);
        bool untouched = true;
        for (float v : keep) untouched = untouched && v == 0.5f;
        check(untouched && !idle.active(), "no voice: the buffer bit for bit as it was");
        Synth zero; zero.prepare(48000); zero.start(0, 0.0f);
        check(!zero.active(), "volume 0: no voice at all");
        Synth many; many.prepare(48000);
        for (int k = 0; k < 40; ++k) many.start(k % 7, 1.0f);
        check(many.playing() == kVoices, "more pings than voices: the quietest make room, never more than 32");
    }

    std::printf("DI sonar: the clip\n");
    {
        check(mix_clip(0.25f, 0.5f) == 0.75f && mix_clip(-0.25f, -0.5f) == -0.75f, "under full scale: the plain sum");
        check(mix_clip(0.8f, 0.5f) == 1.0f && mix_clip(-0.8f, -0.5f) == -1.0f && mix_clip(1.0f, 1.0f) == 1.0f, "past full scale: hard-clipped at +-1.0");
        check(mix_clip(1.4f, -0.2f) == 1.0f && mix_clip(0.9f, -2.5f) == -1.0f, "never past +-1.0 whatever the sum");
        // the limiter: untouched up to the knee, continuous, rising, never past the ceiling
        check(ping_limit(0.3f) == 0.3f && ping_limit(-0.6f) == -0.6f && ping_limit(0.0f) == 0.0f, "ping_limit: unchanged up to the knee");
        bool mono = true, capped = true;
        float prev = 0.0f;
        for (int i = 0; i <= 4000; ++i) {
            const float x = static_cast<float>(i) / 200.0f, y = ping_limit(x);
            mono = mono && y >= prev && std::fabs(ping_limit(-x) + y) < 1e-7f;
            capped = capped && y <= kLimitCeil;
            prev = y;
        }
        check(mono && capped && std::fabs(ping_limit(kLimitKnee + 1e-4f) - kLimitKnee) < 2e-4f, "ping_limit: continuous, rising, odd, never past the ceiling");
        // the row at 10, both sides' DIs on the same frame, onto a loud game sound (a 0.9 square wave): every sample the clamp of the
        // game's sound plus the limited pings (no wrap, a hard clip at most). The pings' own samples: rendered alone at level 10.
        for (uint32_t ch : { 1u, 2u, 6u }) {
            const size_t frames = 48000 * 8 / 10;
            const size_t every = 48000 * 4 / 60;
            auto render = [&](float gain, float* out, uint32_t chans) {
                Synth s; s.prepare(48000);
                int next = 0;
                for (size_t at = 0; at < frames; at += 480) {
                    while (next < kPings && static_cast<size_t>(next) * every <= at) { s.start(next, gain); s.start(next, gain); ++next; }
                    s.render_add(out + at * chans, std::min<size_t>(480, frames - at), chans);
                }
            };
            std::vector<float> ref(frames, 0.0f), game(frames * ch), buf;
            render(ping_gain(10, 10, 10), ref.data(), 1);
            for (size_t f = 0; f < frames; ++f) for (uint32_t c = 0; c < ch; ++c) game[f * ch + c] = ((f / 40) % 2 ? 0.9f : -0.9f);
            buf = game;
            render(ping_gain(10, 10, 10), buf.data(), ch);
            bool bounded = true, exact = true, others = true;
            int past = 0;
            for (size_t f = 0; f < frames; ++f) {
                for (uint32_t c = 0; c < ch; ++c) {
                    const float v = buf[f * ch + c], g = game[f * ch + c];
                    if (c >= 2) { others = others && v == g; continue; }
                    const float sum = g + ref[f];
                    past += std::fabs(sum) > 1.0f;
                    bounded = bounded && v >= -1.0f && v <= 1.0f;
                    exact = exact && std::fabs(v - std::clamp(sum, -1.0f, 1.0f)) < 1e-5f;
                }
            }
            char what[200];
            std::snprintf(what, sizeof what, "%u channel(s), level 10, both sides on a 0.9 game sound: within +-1.0, the clamped sum everywhere (%d sample(s) past full scale)",
                          ch, past);
            check(bounded && exact && past > 0, what);
            if (ch == 6) check(others, "5.1 at level 10: centre, LFE and surrounds untouched");
        }
    }

    std::printf(g_fails ? "\n%d FAILED\n" : "\nall passed\n", g_fails);
    return g_fails ? 1 : 0;
}
