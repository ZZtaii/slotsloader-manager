#pragma once
// Words shown by an effect, readable on both sides (Wael 22/12, "Text Effects (Common Actions)", Nexus 3129: PUNISH, DRIVE, PARRY...).
// The game plays an effect mirrored when its fighter faces left (via.effect.EffectPlayer MirrorX): every billboard of it is mirrored, no
// setting of an emitter keeps one from it (tried in game 22/12: the parent's scale / rotation relations, a negative scale or size). So the
// loader gives each word a second emitter, a copy whose picture is flipped, and the two are told apart by the emitters' own EmitMask:
//     bit 27 (kBitGame)     what the game gives every fighter's effect players
//     bit 26 (kBitMirror)   used by no file of the game: the Color Mod gives it INSTEAD of bit 27 to the mirrored players of the files
//                           named in Chain::words (colormod/src/vfx/word_side.hpp)
// The word keeps its mask without bit 26, its copy has bit 26 alone, every other emitter of the file with bit 27 takes bit 26 too.
//
// Some pictures are drawn backwards by the mod: an effect played on the one who is hit is mirrored when the attacker faces right, so 3129
// drew PUNISH, IMPACT and SPLAT backwards for those (12 pictures, 3 of them). There the word takes the flip and its copy keeps the
// picture as it is. How a backwards picture is known: reading_score below, judged over the mod's pictures (backwards_of).
//
// What a word is: an emitter of the mod's file that shows ONE still picture the mod adds: a TypeBillboard3D of one particle, not tilted,
// made only of the item types below (no velocity, no shape, no clip...). Everything else keeps the game's mirroring.
//
// The file (efxr version 1, .efx.3474371): header 48 bytes, string table, extern parameters (24 each), binding parameters (8 each), the
// property binding indices (u16), actions, fields, emitters, group data, two group levels (u32 each, 0 or 1 here). An emitter: u32 id, name
// hash, flags, item count, then its items in type order, each u32 type, u32 id, fields. A ParentOptions takes one binding index, in the
// file's order: the copies go last and theirs (0xFFFF, none) at the table's end, two per word: a mod may have added its word without one
// (3129 does: the game then reads one past the table; twelve words without one crashed it, 22/12).
#include <cstdint>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace vfx_words {

constexpr uint32_t kBitGame = 1u << 27, kBitMirror = 1u << 26;

namespace detail {
using Bytes = std::vector<uint8_t>;
inline uint32_t u32(const Bytes& d, size_t o) { uint32_t v = 0; if (o + 4 <= d.size()) std::memcpy(&v, &d[o], 4); return v; }
inline float f32(const Bytes& d, size_t o) { float v = 0; if (o + 4 <= d.size()) std::memcpy(&v, &d[o], 4); return v; }
inline void put(Bytes& d, size_t o, uint32_t v) { std::memcpy(&d[o], &v, 4); }

enum : uint32_t { kParent = 14, kSpawn = 16, kBillboard = 23, kUvs = 91, kEmitMask = 233 };

// The bytes of the item at `o`, 0 when a word has none of its type
inline size_t item_size(const Bytes& d, size_t o) {
    const uint32_t t = u32(d, o);
    if (u32(d, o + 4) >= 0x01000000u) return 0;
    switch (t) {
        case 1: return 48;                                      // FixRandomGenerator
        case 2: { const uint32_t n = u32(d, o + 92); return n <= 4096 ? 96 + n : 0; }          // EffectShader (its path, bytes)
        case 9: return 48;                                      // Transform3D
        case kParent: { const uint32_t n = u32(d, o + 73); return n <= 256 ? 77 + n : 0; }     // ParentOptions (a joint's name, bytes)
        case kSpawn: return 96;
        case kBillboard: return 84;
        case 84: return 16;                                     // ScaleAnimDelayFrame
        case 85: return 72;                                     // ScaleAnim
        case 89: return 44;                                     // Life
        case kUvs: { const uint32_t n = u32(d, o + 36); return n <= 2048 ? 40 + size_t(n) * 2 : 0; }   // UVSequence (its path, characters)
        case 97: return 20;                                     // TextureFilter
        case 102: return 24;                                    // AlphaCorrection
        case 121: return 172;                                   // ShaderSettings
        case 136: return 24;                                    // FadeByDepth
        case 142: return 36;                                    // ScaleByDepth
        case 198: return 8;                                     // EmitterPriority
        case 212: return 8;                                     // IgnorePlayerColor
        case kEmitMask: return 12;
        case 234: return 8;                                     // ParticleTimer
        default: return 0;
    }
}

struct Word { size_t head = 0, end = 0, uvs = 0, mask = 0, after = 0; bool back = false; };   // mask: its EmitMask item, 0 none; after: where one would go

// The emitter at `head` read item by item: true when it is a word whose UVSequence is the item at `uvs`
inline bool read_word(const Bytes& d, size_t head, size_t uvs, size_t limit, Word& w) {
    const uint32_t n = u32(d, head + 12);
    if (n < 5 || n > 24) return false;
    size_t o = head + 16;
    uint32_t last = 0;
    bool parent = false, spawn = false, board = false, seen = false;
    w = Word{ head, 0, uvs, 0, 0 };
    for (uint32_t i = 0; i < n; ++i) {
        if (o + 8 > limit) return false;
        const uint32_t t = u32(d, o);
        const size_t s = item_size(d, o);
        if (!s || t <= last || o + s > limit) return false;
        last = t;
        if (t == kParent) parent = true;
        else if (t == kSpawn) spawn = u32(d, o + 8) == 1;      // maxParticles
        else if (t == kBillboard) board = std::fabs(f32(d, o + 36)) < 0.2f && std::fabs(f32(d, o + 40)) < 0.2f;   // rotation, its range
        else if (t == kUvs) { if (o != uvs) return false; seen = true; }
        else if (t == kEmitMask) w.mask = o;
        if (!w.after && t > kEmitMask) w.after = o;
        o += s;
    }
    w.end = o;
    if (!w.after) w.after = o;
    return parent && spawn && board && seen;
}
}  // namespace detail

// How a picture of words reads: above 0 left to right, below 0 backwards, near 0 unknown. The Latin letters with one full upright have it
// on the left (B D E F K L P R, against J alone): over the picture's separate shapes, the height filled at the left edge less that at the
// right one. rgba: w x h; the words are what is opaque, or bright where the picture has no transparency. Fonts with serifs fool it.
inline double reading_score(const std::vector<uint8_t>& rgba, int w, int h) {
    if (w < 16 || h < 16 || rgba.size() < size_t(w) * h * 4) return 0;
    constexpr int N = 256;
    bool clear = false;
    for (size_t i = 3; i < size_t(w) * h * 4 && !clear; i += 4) clear = rgba[i] < 128;
    std::vector<uint8_t> on(N * N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const int x0 = x * w / N, x1 = (std::max)(x0 + 1, (x + 1) * w / N), y0 = y * h / N, y1 = (std::max)(y0 + 1, (y + 1) * h / N);
            uint64_t s = 0, n = 0;
            for (int b = y0; b < y1; ++b)
                for (int a = x0; a < x1; ++a, ++n) {
                    const uint8_t* p = &rgba[(size_t(b) * w + a) * 4];
                    s += clear ? p[3] : (std::max)({ p[0], p[1], p[2] });
                }
            on[y * N + x] = s > n * 127;
        }
    struct Box { int x0, y0, x1, y1; int id; };
    std::vector<int> id(N * N, 0), todo;
    std::vector<Box> boxes;
    int tallest = 0;
    for (int i = 0; i < N * N; ++i) {
        if (!on[i] || id[i]) continue;
        Box b{ N, N, 0, 0, int(boxes.size()) + 1 };
        todo.assign(1, i);
        id[i] = b.id;
        while (!todo.empty()) {
            const int c = todo.back(), x = c % N, y = c / N;
            todo.pop_back();
            b.x0 = (std::min)(b.x0, x); b.x1 = (std::max)(b.x1, x); b.y0 = (std::min)(b.y0, y); b.y1 = (std::max)(b.y1, y);
            auto go = [&](bool ok, int k) { if (ok && on[k] && !id[k]) { id[k] = b.id; todo.push_back(k); } };
            go(x > 0, c - 1); go(x + 1 < N, c + 1); go(y > 0, c - N); go(y + 1 < N, c + N);
        }
        tallest = (std::max)(tallest, b.y1 - b.y0 + 1);
        boxes.push_back(b);
    }
    double score = 0;
    for (const Box& b : boxes) {
        const int bw = b.x1 - b.x0 + 1, bh = b.y1 - b.y0 + 1, band = (std::max)(1, bw / 5);
        if (bh * 10 < tallest * 6 || bh < 8 || bw < 4 || bw > 3 * bh) continue;   // not a letter
        int left = 0, right = 0;
        for (int y = b.y0; y <= b.y1; ++y) {
            int l = 0, r = 0;
            for (int k = 0; k < band; ++k) { l += id[y * N + b.x0 + k] == b.id; r += id[y * N + b.x1 - k] == b.id; }
            left += l * 2 >= band;
            right += r * 2 >= band;
        }
        score += double(left - right) / bh;
    }
    return score;
}
// Which of a mod's pictures are backwards, from their scores: the clearly negative ones, when most of its pictures read left to right
// (its font is one the score can judge); else none
inline std::vector<bool> backwards_of(const std::vector<double>& scores) {
    size_t right = 0, wrong = 0;
    for (double s : scores) { right += s > 0.1; wrong += s < -0.3; }
    std::vector<bool> out;
    for (double s : scores) out.push_back(right > wrong && s < -0.3);
    return out;
}

// `efx`: a mod's file with its references at the game's paths; adds(ref, lower case): a file the mod adds (the game has none there);
// backwards(ref): a UV sequence whose picture is drawn backwards. Gives each word its flipped copy; returns the words (0: untouched).
inline size_t both_ways(std::vector<uint8_t>& efx, const std::function<bool(const std::string&)>& adds,
                        const std::function<bool(const std::string&)>& backwards = {}) {
    using namespace detail;
    if (efx.size() < 64 || std::memcmp(efx.data(), "efxr", 4) != 0 || u32(efx, 4) != 1) return 0;
    const uint32_t emitters = u32(efx, 8), strings = u32(efx, 12), indices = u32(efx, 40);
    if (!emitters || emitters > 4096 || indices > 65535) return 0;
    const size_t table_end = 48 + size_t(strings) + size_t(u32(efx, 24)) * 24 + size_t(u32(efx, 36)) * 8 + size_t(indices) * 2;
    const size_t closing = 8 + size_t(u32(efx, 32));            // the groups (lists of emitter numbers: the copies go last, no number moves), the two levels
    if (table_end + closing > efx.size()) return 0;
    const size_t limit = efx.size() - closing;
    if (u32(efx, efx.size() - 8) > 1 || u32(efx, efx.size() - 4) > 1) return 0;

    std::vector<Word> words;
    for (size_t o = table_end + 16; o + 40 <= limit; ++o) {
        if (u32(efx, o) != kUvs || !item_size(efx, o)) continue;
        const size_t n = u32(efx, o + 36);
        if (n < 8 || o + 40 + n * 2 > limit) continue;
        std::string ref;
        for (size_t i = 0; i + 1 < n; ++i) {
            const uint8_t c = efx[o + 40 + i * 2];
            if (efx[o + 41 + i * 2] || c <= 0x20 || c >= 0x7f) { ref.clear(); break; }
            ref += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
        }
        if (ref.compare(0, 8, "product/") != 0 || !adds(ref)) continue;
        const uint32_t flip = u32(efx, o + 32) >> 2 & 3;        // flip_h: 0 none, 1 flipped, 2 at random
        if (flip > 1) continue;
        Word w;
        bool found = false;
        for (size_t back = 24; !found && back <= 1400 && o >= table_end + back; ++back) found = read_word(efx, o - back, o, limit, w);
        w.back = backwards && backwards(ref);
        if (found) words.push_back(w);
    }
    if (words.empty()) return 0;

    // the other emitters: seen by a mirrored player too
    for (size_t o = table_end + 16; o + 12 <= limit; ++o)
        if (u32(efx, o) == kEmitMask && u32(efx, o + 4) < 0x01000000u) {
            const uint32_t m = u32(efx, o + 8);
            if (m == kBitGame || m == (kBitGame | 1u << 28)) put(efx, o + 8, m | kBitMirror);   // the values the game's files hold
        }
    // the copies go after the last emitter: the word itself when it ends the file, a stray byte or two before the group levels aside
    // (3129's drive_001_05 has one)
    size_t tail = closing;
    if (limit - words.back().end < 16) tail = efx.size() - words.back().end;
    std::vector<uint8_t> copies;
    for (size_t k = words.size(); k-- > 0;) {                   // the last first: a word may grow by an item
        const Word& w = words[k];
        auto masked = [&](std::vector<uint8_t> e, uint32_t mask, bool flip) {   // the emitter with this mask
            if (flip) put(e, w.uvs - w.head + 32, u32(e, w.uvs - w.head + 32) ^ 4u);
            if (w.mask) { put(e, w.mask - w.head + 8, mask); return e; }
            std::vector<uint8_t> item(12);
            put(item, 0, kEmitMask);
            put(item, 4, u32(e, 20) + 0x1000);                  // an id of its own
            put(item, 8, mask);
            e.insert(e.begin() + (w.after - w.head), item.begin(), item.end());
            put(e, 12, u32(e, 12) + 1);
            return e;
        };
        const std::vector<uint8_t> e(efx.begin() + w.head, efx.begin() + w.end);
        const std::vector<uint8_t> word = masked(e, w.mask ? u32(efx, w.mask + 8) & ~kBitMirror : ~kBitMirror, w.back);
        const std::vector<uint8_t> copy = masked(e, kBitMirror, !w.back);
        copies.insert(copies.begin(), copy.begin(), copy.end());
        efx.erase(efx.begin() + w.head, efx.begin() + w.end);
        efx.insert(efx.begin() + w.head, word.begin(), word.end());
    }
    efx.insert(efx.end() - tail, copies.begin(), copies.end());
    efx.insert(efx.begin() + table_end, words.size() * 4, 0xFF);
    put(efx, 8, emitters + uint32_t(words.size()));
    put(efx, 40, indices + uint32_t(words.size() * 2));
    return words.size();
}

}  // namespace vfx_words
