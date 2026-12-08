// Unit test of plugin/src/master_gain_logic.hpp (Master Volume above the game's top: levels, gain, limiter, samples).
// build_master_gain_test.bat
#include <cstdio>
#include <cmath>
#include <random>
#include "../src/master_gain_logic.hpp"

using namespace slots::mastergain;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-90s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}

int main() {
    std::printf("Master gain: levels\n");
    check(game_value_of(15) == 10 && game_value_of(7) == 7 && game_value_of(30) == 10 && game_value_of(-2) == 0, "the game's value never above 10");
    check(extra_of(10) == 0 && extra_of(11) == 1 && extra_of(20) == 10 && extra_of(25) == 10, "extra steps above 10");
    check(gain_of(10) == 1.0f && gain_of(5) == 1.0f && gain_of(20) > gain_of(15) && gain_of(15) > gain_of(11) && gain_of(11) > 1.0f, "gain 1 up to 10, growing after");
    check(gain_db(20) <= kMaxDb + 1e-9 && gain_db(20) > 10.0, "20 never above the cap");
    check(gain_db(20, 3.0) == kMaxDb, "a larger step is capped at 12 dB");
    check(reconcile(15, 10) == 15 && reconcile(15, 7) == 7 && reconcile(5, 10) == 10 && reconcile(99, 10) == 20 && reconcile(15, -1) == 10,
          "the saved level agrees with the game's value, else the game's wins");
    bool ok = false;
    check(parse_level("{\"level\": 15}", ok) == 15 && ok && parse_level("{\"level\": 40}", ok) == 20 && parse_level("", ok) == 10 && ok &&
              parse_level("{\"x\": 1}", ok) == 10 && ok && parse_level("{broken", ok) == 10 && !ok && parse_level("\xEF\xBB\xBF{\"level\": 12}", ok) == 12,
          "the file: a level, clamped, a BOM, missing / empty = 10, broken = refused");
    check(parse_level(write_level(17), ok) == 17 && ok, "written then read");

    std::printf("Master gain: samples\n");
    {
        const float x[6] = { 0.5f, -0.25f, 1.0f, -1.0f, 0.0f, 0.1f };
        uint8_t b16[12], b24[18], b32[24];
        float y[6];
        from_float(x, Fmt::I16, 6, b16); to_float(b16, Fmt::I16, 6, y);
        bool ok16 = true; for (int i = 0; i < 6; ++i) ok16 = ok16 && std::fabs(y[i] - x[i]) < 1e-4f;
        from_float(x, Fmt::I24, 6, b24); to_float(b24, Fmt::I24, 6, y);
        bool ok24 = true; for (int i = 0; i < 6; ++i) ok24 = ok24 && std::fabs(y[i] - x[i]) < 1e-6f;
        from_float(x, Fmt::I32, 6, b32); to_float(b32, Fmt::I32, 6, y);
        bool ok32 = true; for (int i = 0; i < 6; ++i) ok32 = ok32 && std::fabs(y[i] - x[i]) < 1e-6f;
        check(ok16 && ok24 && ok32, "int16 / int24 / int32 round trip (full scale = 1.0)");
        const float big[3] = { 3.0f, -3.0f, 0.0f };
        from_float(big, Fmt::I16, 3, b16); to_float(b16, Fmt::I16, 3, y);
        check(y[0] > 0.99f && y[1] < -0.99f, "integers clamp at full scale");
        const float junk[2] = { 1e30f, 0.0f }, nanv[2] = { NAN, 0.0f }, fine[2] = { 0.9f, -0.9f };
        check(!plausible(junk, 2) && !plausible(nanv, 2) && plausible(fine, 2), "a buffer that cannot be audio is told");
    }

    std::printf("Master gain: the stage\n");
    const uint32_t rate = 48000;
    {   // gain 1.0, bit-exact (delayed by the look-ahead), full-scale noise included
        Stage st; st.prepare(rate, 2);
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> d(-1.0f, 1.0f);
        std::vector<float> in(2 * 5000), out;
        for (auto& v : in) v = d(rng);
        out = in;
        for (size_t at = 0; at < 5000; at += 480) st.process(&out[at * 2], std::min<size_t>(480, 5000 - at), 1.0f);
        const size_t L = st.look_ahead();
        size_t bad = 0;
        for (size_t f = L + 1; f < 5000; ++f)
            for (int c = 0; c < 2; ++c) bad += std::memcmp(&out[f * 2 + c], &in[(f - L) * 2 + c], 4) != 0;
        check(bad == 0, "gain 1.0: every sample is the game's, bit for bit, look-ahead later");
        check(st.idle(1.0f), "and the stage is idle");
    }
    {   // +12 dB on a loud sine: never above the ceiling
        Stage st; st.prepare(rate, 2);
        const size_t N = 48000;
        std::vector<float> buf(2 * N);
        for (size_t f = 0; f < N; ++f) {
            const float v = 0.9f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(f) / rate);
            buf[2 * f] = v; buf[2 * f + 1] = v * 0.7f;
        }
        const float target = db_to_lin(12.0);
        for (size_t at = 0; at < N; at += 512) st.process(&buf[at * 2], std::min<size_t>(512, N - at), target);
        float peak = 0;
        for (float v : buf) peak = std::max(peak, std::fabs(v));
        const float ceil_lin = db_to_lin(kCeilingDb);
        std::printf("    peak %.5f, ceiling %.5f\n", peak, ceil_lin);
        check(peak <= ceil_lin + 1e-4f, "a sine at +12 dB (input 0.9) never exceeds -1 dBFS");
        float tail = 0;
        for (size_t f = N - 4800; f < N; ++f) tail = std::max(tail, std::fabs(buf[2 * f]));
        check(tail > 0.7f, "and is still loud, limited, not squashed away");
    }
    {   // a quiet signal at +12 dB: pure gain, the limiter does nothing
        Stage st; st.prepare(rate, 1);
        const size_t N = 24000;
        std::vector<float> buf(N), ref(N);
        for (size_t f = 0; f < N; ++f) ref[f] = buf[f] = 0.1f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<float>(f) / rate);
        const float target = db_to_lin(12.0);
        st.process(buf.data(), N, target);
        const size_t L = st.look_ahead();
        float err = 0;
        for (size_t f = 20000; f < N; ++f) err = std::max(err, std::fabs(buf[f] - ref[f - L] * target));
        check(err < 1e-4f, "a quiet signal: exactly the gain, no limiting");
    }
    {   // a ramp: no step in the gain beyond a small bound
        Stage st; st.prepare(rate, 1);
        std::vector<float> buf(48000, 0.05f);
        const float target = db_to_lin(6.0);
        st.process(buf.data(), buf.size(), target);
        float maxstep = 0;
        for (size_t f = 200; f + 1 < buf.size(); ++f) maxstep = std::max(maxstep, std::fabs(buf[f + 1] - buf[f]));
        std::printf("    largest step %.6f (the gain goes 0.05 -> %.4f)\n", maxstep, 0.05f * target);
        check(maxstep < 0.001f, "a change of gain is a ramp: no jump between two samples");
        check(std::fabs(buf.back() - 0.05f * target) < 1e-4f && st.gain_now() == target, "and it arrives");
    }
    {   // back to 1.0: the gain returns, then the stage is bit-exact and idle again
        Stage st; st.prepare(rate, 1);
        std::vector<float> a(4800, 0.2f), b(96000, 0.3f);
        st.process(a.data(), a.size(), db_to_lin(9.0));
        st.process(b.data(), b.size(), 1.0f);
        check(st.idle(1.0f) && std::fabs(b.back() - 0.3f) < 1e-7f, "back to 1.0: gain and limiter return to exactly 1");
    }
    {   // a transient after silence: limited before it leaves, release smooth
        Stage st; st.prepare(rate, 1);
        st.process(std::vector<float>(100, 0.0f).data(), 100, 1.0f);
        std::vector<float> buf(4800, 0.0f);
        for (size_t f = 2400; f < 2400 + 200; ++f) buf[f] = 0.8f * ((f / 24) % 2 ? 1.0f : -1.0f);
        st.process(buf.data(), buf.size(), db_to_lin(12.0));
        float peak = 0;
        for (float v : buf) peak = std::max(peak, std::fabs(v));
        check(peak <= db_to_lin(kCeilingDb) + 1e-4f, "a loud burst after silence: under the ceiling from its first sample");
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
