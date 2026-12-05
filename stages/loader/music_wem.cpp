#include "music_wem.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "dr_flac.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"
#undef L
#undef C
#undef R

namespace music_wem {
namespace {

uint32_t rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
uint16_t rd16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
void put16(std::vector<uint8_t>& o, uint16_t v) { o.push_back(uint8_t(v)); o.push_back(uint8_t(v >> 8)); }
void put32(std::vector<uint8_t>& o, uint32_t v) { for (int k = 0; k < 4; ++k) o.push_back(uint8_t(v >> (8 * k))); }

// A packed Wwise channel config (AkChannelConfig, standard): (mask << 12) | 0x100 | count
uint32_t channel_config(uint32_t channels) {
    const uint32_t mask = channels == 1 ? 0x4u : channels == 2 ? 0x3u : (1u << channels) - 1;
    return (mask << 12) | 0x100u | channels;
}

const int kStep[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
                        118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
                        1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
                        6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
                        29794, 32767 };
const int kIndex[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
constexpr size_t kBlockBytes = 0x24;     // per channel
constexpr size_t kBlockSamples = 64;     // the header sample + 63 nibbles

uint8_t ima_nibble(int s, int& pred, int& idx) {
    int step = kStep[idx], diff = s - pred, code = 0;
    if (diff < 0) { code = 8; diff = -diff; }
    int delta = step >> 3;
    if (diff >= step) { code |= 4; diff -= step; delta += step; }
    step >>= 1;
    if (diff >= step) { code |= 2; diff -= step; delta += step; }
    step >>= 1;
    if (diff >= step) { code |= 1; delta += step; }
    pred = (code & 8) ? pred - delta : pred + delta;
    pred = std::max(-32768, std::min(32767, pred));
    idx = std::max(0, std::min(88, idx + kIndex[code & 7]));
    return uint8_t(code);
}

std::vector<uint8_t> riff(uint16_t tag, const Pcm& p, uint32_t avg, uint16_t align, uint16_t bits, uint16_t extra16,
                          const std::vector<uint8_t>& data) {
    std::vector<uint8_t> fmt;
    put16(fmt, tag); put16(fmt, uint16_t(p.channels)); put32(fmt, p.rate); put32(fmt, avg); put16(fmt, align); put16(fmt, bits);
    put16(fmt, 6); put16(fmt, extra16); put32(fmt, channel_config(p.channels));
    std::vector<uint8_t> o = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' };
    put32(o, uint32_t(fmt.size()));
    o.insert(o.end(), fmt.begin(), fmt.end());
    o.insert(o.end(), { 'd', 'a', 't', 'a' });
    put32(o, uint32_t(data.size()));
    o.insert(o.end(), data.begin(), data.end());
    if (data.size() & 1) o.push_back(0);
    const uint32_t body = uint32_t(o.size() - 8);
    memcpy(o.data() + 4, &body, 4);
    return o;
}

}  // namespace

std::string audio_kind(const uint8_t* p, size_t n) {
    if (n >= 4 && memcmp(p, "OggS", 4) == 0) return "Ogg Vorbis";
    if (n >= 4 && memcmp(p, "fLaC", 4) == 0) return "FLAC";
    if (n >= 3 && memcmp(p, "ID3", 3) == 0) return "MP3";
    if (n >= 2 && p[0] == 0xFF && (p[1] & 0xE0) == 0xE0 && (p[1] & 0x06) != 0) return "MP3";
    if (n >= 12 && memcmp(p, "RIFF", 4) == 0 && memcmp(p + 8, "WAVE", 4) == 0) return "WAV";
    return "";
}

bool audio_extension(const std::wstring& ext) {
    return ext == L".mp3" || ext == L".ogg" || ext == L".wav" || ext == L".flac";
}

bool decode(const uint8_t* p, size_t n, Pcm& out, std::string* err) {
    out = Pcm{};
    const std::string kind = audio_kind(p, n);
    auto fail = [&](const char* why) { if (err) *err = (kind.empty() ? std::string("unknown format") : kind) + ": " + why; out = Pcm{}; return false; };
    if (kind == "WAV") {
        drwav w;
        if (!drwav_init_memory(&w, p, n, nullptr)) return fail("not readable");
        out.rate = w.sampleRate; out.channels = w.channels;
        out.s.resize(size_t(w.totalPCMFrameCount) * w.channels);
        const drwav_uint64 got = drwav_read_pcm_frames_s16(&w, w.totalPCMFrameCount, out.s.data());
        drwav_uninit(&w);
        out.s.resize(size_t(got) * out.channels);
    } else if (kind == "MP3") {
        drmp3_config cfg{};
        drmp3_uint64 frames = 0;
        drmp3_int16* d = drmp3_open_memory_and_read_pcm_frames_s16(p, n, &cfg, &frames, nullptr);
        if (!d) return fail("not readable");
        out.rate = cfg.sampleRate; out.channels = cfg.channels;
        out.s.assign(d, d + size_t(frames) * cfg.channels);
        drmp3_free(d, nullptr);
    } else if (kind == "FLAC") {
        unsigned int ch = 0, rate = 0;
        drflac_uint64 frames = 0;
        drflac_int16* d = drflac_open_memory_and_read_pcm_frames_s16(p, n, &ch, &rate, &frames, nullptr);
        if (!d) return fail("not readable");
        out.rate = rate; out.channels = ch;
        out.s.assign(d, d + size_t(frames) * ch);
        drflac_free(d, nullptr);
    } else if (kind == "Ogg Vorbis") {
        int ch = 0, rate = 0;
        short* d = nullptr;
        const int frames = stb_vorbis_decode_memory(p, int(n), &ch, &rate, &d);
        if (frames <= 0 || !d) { free(d); return fail("not readable"); }
        out.rate = uint32_t(rate); out.channels = uint32_t(ch);
        out.s.assign(d, d + size_t(frames) * size_t(ch));
        free(d);
    } else {
        return fail("not an MP3, Ogg Vorbis, WAV or FLAC file");
    }
    if (!out.rate || !out.channels || out.channels > 8 || out.s.empty()) return fail("no samples");
    return true;
}

void to_stereo(Pcm& p) {
    if (p.channels == 2) return;
    const size_t n = p.frames(), c = p.channels;
    if (c == 1) {
        std::vector<int16_t> s(n * 2);
        for (size_t i = 0; i < n; ++i) s[i * 2] = s[i * 2 + 1] = p.s[i];
        p.s.swap(s);
        p.channels = 2;
        return;
    }
    const float k = 0.70710678f;
    std::vector<float> mix(n * 2);
    float peak = 0;
    for (size_t i = 0; i < n; ++i) {
        const int16_t* f = &p.s[i * c];
        float l = f[0], r = f[1];
        if (c >= 3) { l += k * f[2]; r += k * f[2]; }                     // centre
        for (size_t ch = 4; ch < c; ++ch) ((ch % 2 == 0) ? l : r) += k * f[ch];   // back / side pairs (index 3 = LFE, left out)
        mix[i * 2] = l; mix[i * 2 + 1] = r;
        peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
    }
    const float g = peak > 32767.f ? 32767.f / peak : 1.f;
    p.s.resize(n * 2);
    for (size_t i = 0; i < n * 2; ++i) p.s[i] = int16_t(std::lrint(mix[i] * g));
    p.channels = 2;
}

void resample(Pcm& p, uint32_t rate) {
    if (p.rate == rate || !p.rate || p.frames() < 2) return;
    const size_t n = p.frames(), c = p.channels;
    const double step = double(p.rate) / rate;
    const size_t m = size_t(double(n) / step);
    std::vector<int16_t> o(m * c);
    auto at = [&](long long i, size_t ch) -> float { i = std::max(0LL, std::min((long long)n - 1, i)); return p.s[size_t(i) * c + ch]; };
    for (size_t j = 0; j < m; ++j) {
        const double x = j * step;
        const long long i = (long long)std::floor(x);
        const float t = float(x - double(i));
        for (size_t ch = 0; ch < c; ++ch) {                               // Catmull-Rom
            const float p0 = at(i - 1, ch), p1 = at(i, ch), p2 = at(i + 1, ch), p3 = at(i + 2, ch);
            const float v = p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
            o[j * c + ch] = int16_t(std::max(-32768.f, std::min(32767.f, std::round(v))));
        }
    }
    p.s.swap(o);
    p.rate = rate;
}

namespace {
// One biquad (direct form I, doubles)
struct Biquad {
    double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    double run(double x) {
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};
// BS.1770's K-weighting at `rate`: the high shelf (+4 dB above ~1.7 kHz), then the RLB high-pass (~38 Hz); the analogue
// prototypes' values as libebur128 has them (its 48 kHz coefficients are BS.1770's table)
void k_weighting(double rate, Biquad& shelf, Biquad& hp) {
    const double pi = 3.14159265358979323846;
    double f0 = 1681.974450955533, g = 3.999843853973347, q = 0.7071752369554196;
    double k = std::tan(pi * f0 / rate);
    const double vh = std::pow(10.0, g / 20.0), vb = std::pow(vh, 0.4996667741545416);
    double a0 = 1.0 + k / q + k * k;
    shelf = { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
    f0 = 38.13547087602444; q = 0.5003270373238773;
    k = std::tan(pi * f0 / rate);
    a0 = 1.0 + k / q + k * k;
    hp = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
}
}  // namespace

bool levels(const Pcm& p, Levels& out) {
    const size_t n = p.frames(), c = p.channels, step = p.rate / 10;      // 100 ms
    if (!n || !c || step == 0 || n < step * 4) return false;
    // each 100 ms step: the K-weighted squares summed over the channels
    std::vector<double> sub(n / step, 0.0);
    for (size_t ch = 0; ch < c; ++ch) {
        Biquad shelf{}, hp{};
        k_weighting(double(p.rate), shelf, hp);
        for (size_t i = 0; i < sub.size() * step; ++i) {
            const double y = hp.run(shelf.run(p.s[i * c + ch] / 32768.0));
            sub[i / step] += y * y;
        }
    }
    // windows of `len` steps every 100 ms: their mean square (sum of the channels' means)
    auto windows = [&](size_t len) {
        std::vector<double> z;
        if (sub.size() < len) return z;
        z.reserve(sub.size() - len + 1);
        double run = 0;
        for (size_t b = 0; b < len; ++b) run += sub[b];
        for (size_t b = 0;; ++b) {
            z.push_back(run / double(step * len));
            if (b + len >= sub.size()) break;
            run += sub[b + len] - sub[b];
        }
        return z;
    };
    auto lk = [](double ms) { return -0.691 + 10.0 * std::log10(ms); };
    auto ms_of = [](double l) { return std::pow(10.0, (l + 0.691) / 10.0); };
    const double abs_ms = ms_of(-70.0);
    // integrated: 400 ms blocks, gated at -70 LUFS then 10 LU under the gated mean
    const std::vector<double> z = windows(4);
    double sum = 0;
    size_t m = 0;
    for (double v : z) if (v > abs_ms) { sum += v; ++m; }
    if (!m) return false;
    const double rel_ms = ms_of(lk(sum / double(m)) - 10.0);
    double sum2 = 0;
    size_t m2 = 0;
    for (double v : z) if (v > abs_ms && v > rel_ms) { sum2 += v; ++m2; }
    if (!m2) return false;
    out.integrated = lk(sum2 / double(m2));
    // typical: the median of the 3 s short-term loudness every 100 ms, gated at -70 LUFS and 20 LU under the integrated value
    // (EBU Tech 3342's gates for the loudness range). A track under 3 s has no short-term value: its integrated value
    std::vector<double> st;
    const double st_gate = ms_of(out.integrated - 20.0);
    for (double v : windows(30)) if (v > abs_ms && v > st_gate) st.push_back(v);
    if (st.empty()) { out.typical = out.integrated; return true; }
    const size_t mid = st.size() / 2;
    std::nth_element(st.begin(), st.begin() + mid, st.end());
    double med = st[mid];
    if (st.size() % 2 == 0) med = (med + *std::max_element(st.begin(), st.begin() + mid)) / 2;
    out.typical = lk(med);
    return true;
}

bool loudness(const Pcm& p, double& lufs) {
    Levels l;
    if (!levels(p, l)) return false;
    lufs = l.integrated;
    return true;
}

double peak_db(const Pcm& p) {
    int peak = 0;
    for (int16_t v : p.s) peak = std::max(peak, std::abs(int(v)));
    return peak ? 20.0 * std::log10(peak / 32768.0) : -HUGE_VAL;
}

Norm normalize(Pcm& p, double target, double ceiling) {
    Norm r;
    Levels l;
    if (!levels(p, l)) return r;
    r.measured = true;
    r.lufs = l.integrated;
    r.typical = l.typical;
    double gain = target - l.typical;
    if (gain > 0) {
        const double room = ceiling - peak_db(p);
        if (gain > room) { gain = std::max(0.0, room); r.capped = true; }
    }
    r.gain_db = gain;
    if (std::fabs(gain) < 0.01) return r;
    const double g = std::pow(10.0, gain / 20.0);
    for (auto& v : p.s) v = int16_t(std::max(-32768.0, std::min(32767.0, std::round(v * g))));
    return r;
}

size_t wem_header_size() { return 12 + 8 + 0x18 + 8; }
size_t wem_block_frames(Codec c) { return c == Codec::Pcm ? 1 : kBlockSamples; }
size_t wem_block_bytes(const Pcm& p, Codec c) { return c == Codec::Pcm ? size_t(p.channels) * 2 : kBlockBytes * p.channels; }

std::vector<uint8_t> wem(const Pcm& p, Codec c) {
    const size_t n = p.frames(), ch = p.channels;
    if (c == Codec::Pcm) {
        std::vector<uint8_t> data(p.s.size() * 2);
        memcpy(data.data(), p.s.data(), data.size());
        return riff(0xFFFE, p, uint32_t(p.rate * ch * 2), uint16_t(ch * 2), 16, 0, data);
    }
    std::vector<uint8_t> data;
    data.reserve((n / kBlockSamples + 1) * kBlockBytes * ch);
    std::vector<int> idx(ch, 0);
    for (size_t b0 = 0; b0 < n; b0 += kBlockSamples) {
        for (size_t k = 0; k < ch; ++k) {
            auto sample = [&](size_t i) -> int { return b0 + i < n ? p.s[(b0 + i) * ch + k] : 0; };
            int pred = sample(0), id = idx[k];
            put16(data, uint16_t(int16_t(pred)));
            data.push_back(uint8_t(id));
            data.push_back(0);
            uint8_t nib[kBlockSamples];
            for (size_t i = 1; i < kBlockSamples; ++i) nib[i - 1] = ima_nibble(sample(i), pred, id);
            nib[kBlockSamples - 1] = 0;
            for (size_t i = 0; i < kBlockSamples; i += 2) data.push_back(uint8_t(nib[i] | (nib[i + 1] << 4)));
            idx[k] = id;
        }
    }
    const uint32_t block = uint32_t(kBlockBytes * ch);
    return riff(0x0002, p, uint32_t(uint64_t(p.rate) * block / kBlockSamples), uint16_t(block), 4, uint16_t(kBlockSamples), data);
}

}  // namespace music_wem
