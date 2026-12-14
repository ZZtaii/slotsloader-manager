// SF6 Slots -- Master Volume above the game's top (master_gain.cpp): the levels, the gain and the limiter. Pure, no game access
// (plugin/tests/master_gain_test.cpp).
//
// The row "Master Volume" (Options > Audio) shows 0 to 20. 0..10 is the game's own (its save and its audio parameter, untouched);
// 11..20 is the game at 10 plus a gain on what the game sends to the sound card: kDbPerStep per step above 10, never past kMaxDb.
// The game's own value never goes above 10 (the player's save stays valid without the mod); our level is in our own file:
//   reframework/data/SF6_CostumeSlots_data/master_gain.json   { "level": 15 }
// A level is only believed when it agrees with the game's saved value: the game at less than 10 says the level is that value (the
// player lowered it in a build without us), the game at 10 keeps ours (10..20).
//
// The limiter: what the gain makes louder than the ceiling (-1 dBFS) is brought down by a look-ahead limiter (the gain needed by a
// sample is held for the look-ahead window, then smoothed over it, so it is in place before the sample leaves), released slowly
// (~100 ms). It acts only while a gain above 1 is applied (or its release has not finished): at level 10 and below nothing of the
// game's audio is touched, bit for bit. The stage always delays what it handles by kLookAheadMs once it has been engaged.
#pragma once

#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace slots::mastergain {

constexpr int kGameMax = 10;                 // the game's slider top
constexpr int kLevelMax = 20;                // ours
// The game's own steps near its top measure about 1.1 dB (loopback 08/12, the menu music, 24 s windows, 6 to 10: 1.1 dB a step, 8 to 10: 1.05);
// we go on at that size: 20 = +11 dB, never above kMaxDb.
constexpr double kDbPerStep = 1.1;
constexpr double kMaxDb = 12.0;
constexpr double kCeilingDb = -1.0;
constexpr double kLookAheadMs = 2.0;
constexpr double kReleaseMs = 100.0;
constexpr double kRampMs = 40.0;             // a change of gain is reached over this (no click)

inline int clamp_level(int v) { return v < 0 ? 0 : v > kLevelMax ? kLevelMax : v; }
inline int game_value_of(int level) { level = clamp_level(level); return level > kGameMax ? kGameMax : level; }
inline int extra_of(int level) { level = clamp_level(level); return level > kGameMax ? level - kGameMax : 0; }
inline double gain_db(int level, double db_per_step = kDbPerStep) {
    const double db = extra_of(level) * db_per_step;
    return db > kMaxDb ? kMaxDb : db;
}
inline float db_to_lin(double db) { return static_cast<float>(std::pow(10.0, db / 20.0)); }
inline float gain_of(int level) { return extra_of(level) ? db_to_lin(gain_db(level)) : 1.0f; }

// The level to use at start: ours when the game's value is at its top, else the game's
inline int reconcile(int saved_level, int game_value) {
    if (game_value < 0) return kGameMax;                       // the game's value not read: no boost
    if (game_value < kGameMax) return game_value;
    return saved_level > kGameMax ? clamp_level(saved_level) : kGameMax;
}

// ---- the file ----------------------------------------------------------------------------------------------------------------
// Any readable file with "level"; anything else (missing, broken, no number): 10 (no boost). `ok` false: broken (never written over).
inline int parse_level(std::string text, bool& ok) {
    ok = true;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    if (text.empty()) return kGameMax;
    Json j;
    if (!json_parse(text, j) || j.kind != Json::Object) { ok = false; return kGameMax; }
    const Json* l = j.get("level");
    if (!l || l->kind != Json::Number) return kGameMax;
    return clamp_level(static_cast<int>(std::lround(l->num)));
}
inline std::string write_level(int level) {
    return "{\n    \"_readme\": \"Master Volume above 10 (SF6 OVERDRIVE EDITION, Slots Loader): the row in Options > Audio goes to 20; the game keeps 10 and the "
           "extra is a gain on its sound, limited so it never clips. level: 10 to 20.\",\n    \"level\": " + std::to_string(clamp_level(level)) + "\n}\n";
}

// ---- samples -----------------------------------------------------------------------------------------------------------------
enum class Fmt { Unknown, F32, I16, I24, I32 };
inline int bytes_of(Fmt f) { return f == Fmt::F32 || f == Fmt::I32 ? 4 : f == Fmt::I24 ? 3 : f == Fmt::I16 ? 2 : 0; }
// n interleaved samples to float and back (integers: full scale = 1.0)
inline void to_float(const uint8_t* src, Fmt f, size_t n, float* dst) {
    for (size_t i = 0; i < n; ++i) {
        switch (f) {
        case Fmt::F32: std::memcpy(&dst[i], src + i * 4, 4); break;
        case Fmt::I16: { int16_t v; std::memcpy(&v, src + i * 2, 2); dst[i] = static_cast<float>(v) / 32768.0f; break; }
        case Fmt::I24: { const uint8_t* p = src + i * 3; int32_t v = (p[0] | (p[1] << 8) | (p[2] << 16)); if (v & 0x800000) v |= ~0xFFFFFF; dst[i] = static_cast<float>(v) / 8388608.0f; break; }
        case Fmt::I32: { int32_t v; std::memcpy(&v, src + i * 4, 4); dst[i] = static_cast<float>(static_cast<double>(v) / 2147483648.0); break; }
        default: dst[i] = 0; break;
        }
    }
}
inline void from_float(const float* src, Fmt f, size_t n, uint8_t* dst) {
    for (size_t i = 0; i < n; ++i) {
        const float x = std::max(-1.0f, std::min(1.0f, src[i]));
        switch (f) {
        case Fmt::F32: std::memcpy(dst + i * 4, &src[i], 4); break;
        case Fmt::I16: { const int16_t v = static_cast<int16_t>(std::lround(x * 32767.0f)); std::memcpy(dst + i * 2, &v, 2); break; }
        case Fmt::I24: { const int32_t v = static_cast<int32_t>(std::lround(x * 8388607.0f)); uint8_t* p = dst + i * 3; p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; break; }
        case Fmt::I32: { const int32_t v = static_cast<int32_t>(std::llround(static_cast<double>(x) * 2147483647.0)); std::memcpy(dst + i * 4, &v, 4); break; }
        default: break;
        }
    }
}
// Floats that cannot be audio (a format guessed wrong): NaN, or far past full scale
inline bool plausible(const float* x, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (!(std::fabs(x[i]) <= 16.0f)) return false;      // NaN fails the comparison too
    return true;
}

// ---- the stage: gain ramp, look-ahead limiter ------------------------------------------------------------------------------------
class Stage {
public:
    void prepare(uint32_t rate, uint32_t channels) {
        rate_ = rate ? rate : 48000;
        ch_ = channels ? std::min<uint32_t>(channels, 16) : 2;
        look_ = std::max<size_t>(2, static_cast<size_t>(std::lround(rate_ * kLookAheadMs / 1000.0)));
        delay_.assign(look_ * ch_, 0.0f);
        need_.assign(look_ + 1, 1.0f);
        mins_.assign(look_, 1.0f);
        ceil_ = db_to_lin(kCeilingDb);
        rel_ = 1.0f - std::exp(-1.0f / (static_cast<float>(kReleaseMs) / 1000.0f * static_cast<float>(rate_)));
        ramp_ = 1.0f - std::exp(-1.0f / (static_cast<float>(kRampMs) / 1000.0f * static_cast<float>(rate_)));
        pos_ = 0; npos_ = 0; sum_ = static_cast<double>(look_);
        gain_ = 1.0f; lim_ = 1.0f; fade_ = 0;
        engaged_ = false;
    }
    size_t look_ahead() const { return look_; }
    float gain_now() const { return gain_; }
    float limiter_now() const { return lim_; }
    // Handles `frames` interleaved frames in place; the output is the input look_ahead() frames later, times the gain, limited.
    void process(float* data, size_t frames, float target) {
        if (!engaged_) { engaged_ = true; fade_ = look_; }       // the first look_ahead frames come out faded in: no click at the start
        for (size_t f = 0; f < frames; ++f) {
            // the gain: reached over kRampMs, exactly at the end
            if (gain_ != target) {
                gain_ += (target - gain_) * ramp_;
                if (std::fabs(gain_ - target) < 1e-3f) gain_ = target;   // float steps stall near the target: snap
            }
            float* in = data + f * ch_;
            float peak = 0;
            for (size_t c = 0; c < ch_; ++c) {
                in[c] *= gain_;
                peak = std::max(peak, std::fabs(in[c]));
            }
            // the gain this frame needs so that it stays under the ceiling; none while no gain above 1 is applied
            const float need = (gain_ > 1.0f && peak > ceil_) ? ceil_ / peak : 1.0f;
            // the frame leaving is the one pushed look_ frames ago
            float* slot = &delay_[pos_ * ch_];
            float out_f[16];
            for (size_t c = 0; c < ch_; ++c) { out_f[c] = slot[c]; slot[c] = in[c]; }
            // the minimum of the last look_ + 1 needs (the one leaving and the look_ after it): in place before the frame leaves
            need_[npos_] = need;
            npos_ = (npos_ + 1) % (look_ + 1);
            float m = 1.0f;
            for (size_t k = 0; k <= look_; ++k) m = std::min(m, need_[k]);
            // smooth: the average of the last look_ minimums
            sum_ += m - mins_[pos_];
            mins_[pos_] = m;
            float s = static_cast<float>(sum_ / static_cast<double>(look_));
            if (s > 1.0f) s = 1.0f;
            // release: coming back up slowly, going down at once
            if (s < lim_) lim_ = s;
            else {
                lim_ += (s - lim_) * rel_;
                if (1.0f - lim_ < 1e-3f && s >= 1.0f) lim_ = 1.0f;
            }
            const float fade = fade_ ? 1.0f - static_cast<float>(fade_) / static_cast<float>(look_ + 1) : 1.0f;
            if (fade_) --fade_;
            for (size_t c = 0; c < ch_; ++c) data[f * ch_ + c] = out_f[c] * lim_ * fade;
            pos_ = (pos_ + 1) % look_;
        }
    }
    // The whole thing can be left alone: no gain, no limiter work pending (the caller may then skip the buffers; the stage's delay
    // is then dropped, the next process() starts again with its fade-in)
    bool idle(float target) const { return gain_ == 1.0f && target == 1.0f && lim_ == 1.0f; }
    void reset() { prepare(rate_, static_cast<uint32_t>(ch_)); }
private:
    uint32_t rate_ = 48000;
    size_t ch_ = 2, look_ = 96, pos_ = 0, npos_ = 0, fade_ = 0;
    std::vector<float> delay_, need_, mins_;
    double sum_ = 0;
    float ceil_ = 0.89f, rel_ = 0.0002f, ramp_ = 0.0005f, gain_ = 1.0f, lim_ = 1.0f;
    bool engaged_ = false;
};

}  // namespace slots::mastergain
