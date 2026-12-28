// SF6 Slots -- Drive Impact Sonar (di_sonar.cpp, Wael 21/12/2026): the pure parts. No game access (plugin/tests/di_sonar_test.cpp).
//
// When a fighter starts a Drive Impact, 7 sonar pings made here are added to the game's own sound (its startup sound, battle SE 287
// "Drive Impact", plays as always), at the DI action's frames 0, 4, 8, 12, 16, 20, 24 (every 4 game frames), each a little
// higher than the one before: 5 semitones in all, the highest at frame 24, one frame before the hit (frames 25-26). Offline and
// online, both players. Options > Audio row, a value 0..10 (0 = Off, the default; 5 = the level the first On / Off row had; 10 = twice it).
//
// What was established before this code (21/12):
//   - DI = action 855 for 31 fighters; Jamie (fighter 21) uses 862 / 863. Every DI's hit box is at action frames 25-26 (0-based).
//   - 287 is requested by the game's code at the DI's entry (frame 0 or 1); Jamie's 863 by his move data (SEKey frame 1, the common
//     table). It does not go through app.sound.SoundBattleManager.TriggerSE by its id (that method's "unique id" is a running request
//     count): the first build's mute through it silenced an unrelated request instead. Nothing of the game's is muted any more.
//
// The rules here:
//   - Pings follow the action frame, never a timer: hit-stop holds the frame, so nothing fires meanwhile. A ping fires when the frame
//     reaches its frame; several due at once (a frame skipped, a DI first seen late after an online rollback): only the latest fires,
//     the others are dropped (no burst; the rise still ends on the highest at 24).
//   - One DI, each ping once: the next ping index is kept per side, so a rollback moving the frame back fires nothing again. A DI
//     left and entered again within kReentryFrames of our frames is the same DI (a rollback undoing then redoing it: a real new DI
//     cannot come that soon). Left before frame 24: the remaining pings are dropped (the one ringing decays as it would).
//   - Volume: the game's Sound Effects volume times its Master volume (Options' steps 0..10), each linear in the step, 10 = x1, as
//     Profile Mod's chimes (zen_volume_logic.hpp: the game sends (step - 10) x 10 to a Wwise bus and the curve is in its banks). It
//     agrees with the game's steps measured near the top (master_gain_logic.hpp: 6 to 10 = 4.4 dB; linear gives 4.44 dB). Master
//     above 10 (Master Volume above the game's top) is the stage's gain, applied after the pings are added (master_gain.cpp).
//   - Level: one ping peaks near -12 dBFS at full volume (kBaseAmp), about the game's own 287 (its two layers play at -4.5 / -6.5 dB
//     in the game's mix); seven overlapping pings stay under -6 dBFS, both sides at once under full scale (tests). That was the first
//     build's On. The row (Wael 22/12: "10 doit être 1 et 10 doit être vraiment très fort"): 1 = +6 dB over it (the 0..10 row's first
//     10, peak ~-5.5 dBFS), each step +2 dB more, 10 = +24 dB. Past kLimitKnee the pings' own sum is rounded off by a soft limiter
//     (ping_limit, tanh up to kLimitCeil): louder levels get denser and longer instead of crackling. Where the limited pings and the
//     game's sound add up past full scale, the sum is hard-clipped at +-1.0 (mix_clip): never a wrap, never more than a hard clip.
//
// The ping: a sine (kBaseHz rising by kRiseSemitones over the 7 pings: 1180 Hz to 1575 Hz) with an inharmonic partial at x2.76
// (-15 dB, decaying faster), a 2 ms raised-cosine attack, an exponential decay (time constant 40 ms: -40 dB at ~185 ms), and a
// faint echo (the same ping 110 ms later at -14 dB, its partial softer). Synthesised sample by sample at the output's rate (a
// rotating phasor per tone): no table, no allocation on the render thread. It goes into the front left / right channels (a mono
// output: its one channel); a 5.1 / 7.1 output's other channels are not touched.
#pragma once

#include "json.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace slots::disonar {

// ---- the Drive Impact ------------------------------------------------------------------------------------------------------
constexpr int kActionDi = 855;
constexpr int kFighterJamie = 21;
constexpr int kActionDiJamieA = 862, kActionDiJamieB = 863;
constexpr int kHitFrame = 25;                 // the DI's hit box: action frames 25-26
constexpr int kPings = 7;
constexpr int kPingEvery = 4;                 // game frames between pings: 0, 4 ... 24
constexpr uint32_t kReentryFrames = 10;       // a DI left and entered again within this (our frames): the same DI

// The fighter's Drive Impact action (fighter -1: not read, 855 then)
inline bool is_di(int fighter, int action) {
    if (fighter == kFighterJamie) return action == kActionDiJamieA || action == kActionDiJamieB;
    return action == kActionDi;
}
inline int ping_frame(int i) { return i * kPingEvery; }
// via.sfix (AP_Action.ActionFrame): 16 fraction bits, the whole frame above (raw_dr.cpp, two_pc.cpp read it so)
inline int frame_of_sfix(int32_t raw) { return raw >> 16; }

// ---- the schedule ------------------------------------------------------------------------------------------------------------
struct Track {
    bool in = false;                          // in a Drive Impact
    bool recent = false;                      // a DI left within kReentryFrames: its pings kept (rollback)
    int action = -1;
    int next = 0;                             // the next ping to fire (kPings: all done)
    int first_frame = -1;                     // the action frame it was first seen at
    int last_frame = -1;
    uint32_t left_at = 0;                     // our frame it was left at (recent)
    int fired_at[kPings] = { -1, -1, -1, -1, -1, -1, -1 };   // the action frame each ping fired at (-1: not fired)
    int count() const { int n = 0; for (int f : fired_at) n += f >= 0; return n; }
};
struct Step {
    int ping = -1;                            // the ping to fire now (-1 none)
    int dropped = 0;                          // pings due at once and dropped (only the latest fires)
    bool entered = false;                     // a new DI
    bool resumed = false;                     // a DI entered again soon after it was left: the same DI (rollback)
    bool left = false;                        // the DI was left (`done` = its track as it was)
    Track done;
};
// One read of a side: `di` its action is the fighter's DI, `frame` the action frame, `now` our frame counter
inline Step track(Track& t, bool di, int action, int frame, uint32_t now) {
    Step s;
    if (!di) {
        if (t.in) {
            s.left = true;
            s.done = t;
            t.in = false;
            t.recent = true;
            t.left_at = now;
        } else if (t.recent && now - t.left_at > kReentryFrames) {
            t = Track{};
        }
        return s;
    }
    if (!t.in) {
        if (t.recent && now - t.left_at <= kReentryFrames) {
            s.resumed = true;                 // keeps next and the frames fired
        } else {
            t = Track{};
            t.first_frame = frame;
            s.entered = true;
        }
        t.in = true;
        t.recent = false;
    }
    t.action = action;
    t.last_frame = frame;
    while (t.next < kPings && frame >= ping_frame(t.next)) {
        if (s.ping >= 0) ++s.dropped;
        s.ping = t.next++;
    }
    if (s.ping >= 0) t.fired_at[s.ping] = frame;
    return s;
}

// ---- pitch, volume -----------------------------------------------------------------------------------------------------------
constexpr double kBaseHz = 1180.0;
constexpr double kRiseSemitones = 5.0;
inline double ping_hz(int i) {
    i = std::clamp(i, 0, kPings - 1);
    return kBaseHz * std::pow(2.0, kRiseSemitones * static_cast<double>(i) / static_cast<double>(kPings - 1) / 12.0);
}
constexpr int kVolMax = 10;                   // the game's Basic Sound Settings steps
inline float step_gain(int step) { return static_cast<float>(std::clamp(step, 0, kVolMax)) / 10.0f; }
inline float volume_gain(int se, int master) { return step_gain(se) * step_gain(master); }

// ---- the row's level: Options > Audio, a value 0..10 as the game's volume rows beside it ------------------------------------------
constexpr int kLevelMax = 10;
constexpr int kLevelOn = 1;                   // an older file's "on": true (the first build's On, now under level 1: the nearest)
constexpr double kLevel1Db = 6.0;             // level 1 = the first 0..10 row's 10 (x2 over the first build's On)
constexpr double kLevelStepDb = 2.0;          // each step 2 dB more: 10 = +24 dB over the first build's On
constexpr int kLevelDefault = 0;              // 0 = Off: no hook work, nothing played
inline int clamp_level(double v) {
    if (!(v > 0.0)) return 0;                 // (NaN too)
    if (v >= kLevelMax) return kLevelMax;
    return static_cast<int>(std::lround(v));
}
// The pings' gain for a level, relative to the first build's On: 0 = none, 1 = +6 dB (x2), each step +2 dB, 10 = +24 dB (x15.8)
inline float level_gain(int level) {
    level = std::clamp(level, 0, kLevelMax);
    if (level == 0) return 0.0f;
    return static_cast<float>(std::pow(10.0, (kLevel1Db + kLevelStepDb * static_cast<double>(level - 1)) / 20.0));
}
// The pings' own sum, before it is added to the game's sound: unchanged up to kLimitKnee (level 1's seven pings peak ~0.54), above
// it rounded off towards kLimitCeil (tanh): never past the ceiling, so a loud level saturates smoothly instead of hard-clipping
constexpr float kLimitKnee = 0.6f;
constexpr float kLimitCeil = 0.98f;
inline float ping_limit(float s) {
    const float a = std::fabs(s);
    if (!(a > kLimitKnee)) return s;
    const float r = kLimitKnee + (kLimitCeil - kLimitKnee) * std::tanh((a - kLimitKnee) / (kLimitCeil - kLimitKnee));
    return s < 0.0f ? -r : r;
}
// What a ping is started at: the row's level x the game's Sound Effects x Master
inline float ping_gain(int level, int se, int master) { return level_gain(level) * volume_gain(se, master); }
// A ping added onto a sample of the output: the sum hard-clipped at full scale (a float output's sample is never sent past +-1.0
// by a ping; an integer one is clamped again by master_gain's from_float): never a wrap, never more than a hard clip
inline float mix_clip(float x, float add) { return std::clamp(x + add, -1.0f, 1.0f); }

// ---- the file: reframework/data/SF6_CostumeSlots_data/di_sonar.json { "level": 0..10, "on": level > 0 } -------------------------
// "level" (a number) wins. Without it, a file of the first build: "on": true = level 1 (kLevelOn, the nearest to the sound it made), false = 0.
// Missing, empty, neither key: 0 (Off). `ok` false: unreadable (0, never written over). `legacy` true: read from "on" alone.
// "on" is written beside "level" for an older build, which reads only it: On (its one level, = 5 here) when level > 0, else Off.
inline int parse_level(std::string text, bool& ok, bool* legacy = nullptr) {
    ok = true;
    if (legacy) *legacy = false;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    if (text.empty()) return kLevelDefault;
    Json j;
    if (!json_parse(text, j) || j.kind != Json::Object) { ok = false; return kLevelDefault; }
    if (const Json* l = j.get("level"); l && l->kind == Json::Number) return clamp_level(l->num);
    const Json* v = j.get("on");
    if (!v) return kLevelDefault;
    if (legacy) *legacy = true;
    if (v->kind == Json::Bool) return v->b ? kLevelOn : 0;
    if (v->kind == Json::Number) return v->num != 0 ? kLevelOn : 0;
    return kLevelDefault;
}
inline std::string write_level(int level) {
    level = std::clamp(level, 0, kLevelMax);
    return "{\n    \"_readme\": \"Drive Impact Sonar (SF6 OVERDRIVE EDITION, Slots Loader; Options > Audio): 7 rising sonar pings added to the "
           "Drive Impact's startup sound until the hit. level: 0 (Off) to 10, 1 = +6 dB over the first version's On, each step +2 dB, 10 = +24 dB (soft-limited). "
           "on: what an older version reads (true when level > 0).\",\n    \"level\": " + std::to_string(level) +
           ",\n    \"on\": " + std::string(level > 0 ? "true" : "false") + "\n}\n";
}

// ---- our frame counter, 20 bits (a ping's stamp, checked by the render thread) ---------------------------------------------------
constexpr uint32_t kStampMask = 0xFFFFF;
// Frames from stamp a to stamp b (20-bit counters), signed
inline int stamp_diff(uint32_t b, uint32_t a) {
    int d = static_cast<int>((b - a) & kStampMask);
    return d > static_cast<int>(kStampMask / 2) ? d - static_cast<int>(kStampMask) - 1 : d;
}

// ---- pings to the render thread: one producer (the game thread), one consumer (the thread mixing) --------------------------------
struct PingEvent {
    int index = 0;                            // 0..6
    float gain = 1.0f;                        // volume_gain at the push
    uint32_t stamp = 0;                       // our frame at the push (a stale one is dropped)
};
class PingQueue {
public:
    static constexpr uint32_t kSize = 32;
    bool push(const PingEvent& e) {
        const uint32_t h = head_.load(std::memory_order_relaxed);
        if (h - tail_.load(std::memory_order_acquire) >= kSize) return false;
        buf_[h % kSize] = e;
        head_.store(h + 1, std::memory_order_release);
        return true;
    }
    bool pop(PingEvent& e) {
        const uint32_t t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire)) return false;
        e = buf_[t % kSize];
        tail_.store(t + 1, std::memory_order_release);
        return true;
    }
    bool empty() const { return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire); }
private:
    std::atomic<uint32_t> head_{ 0 }, tail_{ 0 };
    PingEvent buf_[kSize];
};

// ---- the ping's sound ----------------------------------------------------------------------------------------------------------
constexpr double kAttackMs = 2.0;
constexpr double kDecayMs = 40.0;             // time constant: -40 dB at ~185 ms, -60 dB at ~275 ms
constexpr double kPartialRatio = 2.76;
constexpr double kPartialAmp = 0.18;          // -15 dB
constexpr double kPartialDecayMs = 16.0;
constexpr double kEchoMs = 110.0;
constexpr double kEchoGain = 0.2;             // -14 dB
constexpr double kEchoPartial = 0.5;          // the echo's partial, relative (softer)
constexpr float kBaseAmp = 0.22f;             // a ping's peak at full volume, about -12 dBFS with its partial
constexpr float kEndLevel = 1e-4f;            // -80 dB: the voice ends
constexpr int kVoices = 32;                   // 7 pings x 2 (echo) per side, both sides, some left ringing

class Synth {
public:
    void prepare(uint32_t rate) {
        rate_ = rate ? rate : 48000;
        for (Voice& v : v_) v.on = false;
    }
    uint32_t rate() const { return rate_; }
    // Ping i (0..6) at `gain` (ping_gain), and its echo
    void start(int i, float gain) {
        if (!(gain > 0.0f)) return;
        const double f = ping_hz(i);
        begin(f, kBaseAmp * gain, kPartialAmp, 0);
        begin(f, static_cast<float>(kBaseAmp * gain * kEchoGain), kPartialAmp * kEchoPartial,
              static_cast<uint32_t>(std::lround(kEchoMs * rate_ / 1000.0)));
    }
    int playing() const { int n = 0; for (const Voice& v : v_) n += v.on; return n; }
    bool active() const { return playing() > 0; }
    // Adds `frames` interleaved frames of the pings into `data`: channels 0 and 1 (a mono output: channel 0), the others untouched;
    // the pings' sum soft-limited (ping_limit), then each sum hard-clipped at full scale (mix_clip)
    void render_add(float* data, size_t frames, uint32_t channels) {
        if (!data || !channels || !active()) return;
        for (size_t f = 0; f < frames; ++f) {
            float s = 0.0f;
            for (Voice& v : v_) if (v.on) s += v.next();
            s = ping_limit(s);
            float* p = data + f * channels;
            p[0] = mix_clip(p[0], s);
            if (channels > 1) p[1] = mix_clip(p[1], s);
        }
    }
private:
    struct Voice {
        bool on = false;
        uint32_t delay = 0, t = 0, attack = 96;
        double c1 = 1, s1 = 0, cr1 = 1, sr1 = 0;      // the tone: its phasor and its rotation per sample
        double c2 = 1, s2 = 0, cr2 = 1, sr2 = 0;      // the partial
        double env1 = 1, dec1 = 1, env2 = 1, dec2 = 1;
        double amp = 0, amp2 = 0;
        float next() {
            if (delay) { --delay; return 0.0f; }
            const double a = t < attack ? 0.5 - 0.5 * std::cos(3.14159265358979323846 * static_cast<double>(t) / static_cast<double>(attack)) : 1.0;
            const double out = amp * a * (s1 * env1 + amp2 * s2 * env2);
            double c = c1 * cr1 - s1 * sr1;
            s1 = s1 * cr1 + c1 * sr1;
            c1 = c;
            c = c2 * cr2 - s2 * sr2;
            s2 = s2 * cr2 + c2 * sr2;
            c2 = c;
            env1 *= dec1;
            env2 *= dec2;
            if (!(++t & 255)) {                         // the phasors kept on the unit circle
                const double r1 = 1.0 / std::sqrt(c1 * c1 + s1 * s1), r2 = 1.0 / std::sqrt(c2 * c2 + s2 * s2);
                c1 *= r1; s1 *= r1; c2 *= r2; s2 *= r2;
            }
            if (t > attack && env1 < kEndLevel) on = false;
            return static_cast<float>(out);
        }
    };
    void begin(double hz, float amp, double partial, uint32_t delay) {
        Voice* v = nullptr;
        for (Voice& x : v_) if (!x.on) { v = &x; break; }
        if (!v) {                                       // all ringing: the quietest makes room
            v = &v_[0];
            for (Voice& x : v_) if (x.env1 * x.amp < v->env1 * v->amp) v = &x;
        }
        const double r = static_cast<double>(rate_);
        const double nyq = r * 0.45;
        const double w1 = 2.0 * 3.14159265358979323846 * hz / r;
        const double hz2 = hz * kPartialRatio;
        const double w2 = 2.0 * 3.14159265358979323846 * hz2 / r;
        *v = Voice{};
        v->on = true;
        v->delay = delay;
        v->attack = std::max<uint32_t>(1, static_cast<uint32_t>(std::lround(kAttackMs * r / 1000.0)));
        v->cr1 = std::cos(w1); v->sr1 = std::sin(w1);
        v->cr2 = std::cos(w2); v->sr2 = std::sin(w2);
        v->dec1 = std::exp(-1000.0 / (kDecayMs * r));
        v->dec2 = std::exp(-1000.0 / (kPartialDecayMs * r));
        v->amp = amp;
        v->amp2 = hz2 < nyq ? partial : 0.0;           // (a low output rate: no partial above its band)
    }
    uint32_t rate_ = 48000;
    Voice v_[kVoices];
};

}  // namespace slots::disonar
