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
