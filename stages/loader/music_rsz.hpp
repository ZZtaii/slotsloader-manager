#pragma once
// A small RSZ (version 16) reader / writer for the game files an added music track edits, driven by each type's field list:
// every instance parsed, new instances inserted, the file written again. The game's file must rebuild byte-identical from its
// parse before anything is changed (rebuild() == original is checked by the callers): a schema that does not fit is never used.
// Works on .user files (USR, the RSZ offset at +32) and scenes (SCN, at +56; the GameObject table before it is kept as it is).
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace music_rsz {

enum class F : uint8_t { U8, U32, Ref, Str, Guid, Raw8, F32, Vec48, Bools4, Refs };
struct Value { uint32_t u = 0; std::string s; std::vector<uint8_t> raw; std::vector<uint32_t> refs; };
using Schema = std::map<uint32_t, std::vector<F>>;

inline size_t al(size_t o, size_t a) { return (o + a - 1) / a * a; }

struct File {
    std::vector<uint8_t> head;           // everything before the RSZ block (USR / SCN header and tables)
    uint32_t ver = 0, reserved = 0;
    int64_t inst_off = 0;
    std::vector<int32_t> objs;
    std::vector<uint32_t> types, crcs;
    std::vector<std::vector<Value>> inst; // [0] = the null instance
    const Schema* schema = nullptr;
    size_t rsz_at = 0;
    std::string err;

    bool parse(const std::vector<uint8_t>& b, const Schema& sc, bool scene) {
        schema = &sc;
        auto u32 = [&](size_t o) { uint32_t v; memcpy(&v, b.data() + o, 4); return v; };
        auto i64 = [&](size_t o) { int64_t v; memcpy(&v, b.data() + o, 8); return v; };
        if (b.size() < 64) { err = "too small"; return false; }
        if (!scene) {
            if (memcmp(b.data(), "USR", 3) != 0) { err = "not a USR file"; return false; }
            if (u32(4) != 0 || u32(8) != 0) { err = "resources / child files not handled"; return false; }
            rsz_at = size_t(i64(32));
        } else {
            if (memcmp(b.data(), "SCN", 3) != 0) { err = "not a scene"; return false; }
            if (u32(8) || u32(12) || u32(16) || u32(20)) { err = "scene with resources / folders / prefabs / userdata"; return false; }
            rsz_at = size_t(i64(56));
        }
        const size_t r = rsz_at;
        if (r + 48 > b.size() || u32(r) != 0x5A5352) { err = "no RSZ block"; return false; }
        ver = u32(r + 4);
        const uint32_t on = u32(r + 8), inn = u32(r + 12), un = u32(r + 16);
        reserved = u32(r + 20);
        inst_off = i64(r + 24);
        const int64_t dat_off = i64(r + 32);
        if (un) { err = "RSZ userdata not handled"; return false; }
        head.assign(b.begin(), b.begin() + r);
        objs.clear(); types.clear(); crcs.clear(); inst.clear();
        for (uint32_t k = 0; k < on; ++k) objs.push_back(int32_t(u32(r + 48 + 4 * k)));
        for (uint32_t k = 0; k < inn; ++k) { types.push_back(u32(r + inst_off + 8 * k)); crcs.push_back(u32(r + inst_off + 8 * k + 4)); }
        size_t p = r + size_t(dat_off);
        inst.push_back({});
        for (uint32_t k = 1; k < inn; ++k) {
            auto it = sc.find(types[k]);
            if (it == sc.end()) { err = "type not in the schema"; return false; }
            std::vector<Value> vals;
            for (F f : it->second) {
                Value v;
                switch (f) {
                    case F::U8: if (p + 1 > b.size()) goto cut; v.u = b[p]; p += 1; break;
                    case F::U32: case F::Ref: case F::F32: p = al(p, 4); if (p + 4 > b.size()) goto cut; v.u = u32(p); p += 4; break;
                    case F::Raw8: p = al(p, 4); if (p + 8 > b.size()) goto cut; v.raw.assign(b.begin() + p, b.begin() + p + 8); p += 8; break;
                    case F::Guid: p = al(p, 8); if (p + 16 > b.size()) goto cut; v.raw.assign(b.begin() + p, b.begin() + p + 16); p += 16; break;
                    case F::Vec48: p = al(p, 16); if (p + 48 > b.size()) goto cut; v.raw.assign(b.begin() + p, b.begin() + p + 48); p += 48; break;
                    case F::Bools4: if (p + 4 > b.size()) goto cut; v.raw.assign(b.begin() + p, b.begin() + p + 4); p += 4; break;
                    case F::Str: {
                        p = al(p, 4); if (p + 4 > b.size()) goto cut;
                        const uint32_t n = u32(p);
                        if (n > (b.size() - p - 4) / 2) goto cut;
                        for (uint32_t c = 0; c < n; ++c) { const uint16_t ch = uint16_t(b[p + 4 + 2 * c] | (b[p + 5 + 2 * c] << 8)); if (ch) v.s.push_back(char(ch)); }
                        p += 4 + 2 * size_t(n);
                        break;
                    }
                    case F::Refs: {
                        p = al(p, 4); if (p + 4 > b.size()) goto cut;
                        const uint32_t n = u32(p);
                        if (n > (b.size() - p - 4) / 4) goto cut;
                        for (uint32_t c = 0; c < n; ++c) v.refs.push_back(u32(p + 4 + 4 * c));
                        p += 4 + 4 * size_t(n);
                        break;
                    }
                }
                vals.push_back(std::move(v));
            }
            inst.push_back(std::move(vals));
        }
        if (p != b.size()) { err = "trailing bytes: the schema does not fit"; return false; }
        return true;
    cut:
        err = "cut short: the schema does not fit";
        return false;
    }

    std::vector<uint8_t> data() const {
        std::vector<uint8_t> o;
        auto pad = [&](size_t a) { while (o.size() % a) o.push_back(0); };
        auto put32 = [&](uint32_t v) { for (int k = 0; k < 4; ++k) o.push_back(uint8_t(v >> (8 * k))); };
        for (size_t k = 1; k < inst.size(); ++k) {
            const auto& fs = schema->at(types[k]);
            for (size_t i = 0; i < fs.size(); ++i) {
                const Value& v = inst[k][i];
                switch (fs[i]) {
                    case F::U8: o.push_back(uint8_t(v.u)); break;
                    case F::U32: case F::Ref: case F::F32: pad(4); put32(v.u); break;
                    case F::Raw8: pad(4); o.insert(o.end(), v.raw.begin(), v.raw.end()); break;
                    case F::Guid: pad(8); o.insert(o.end(), v.raw.begin(), v.raw.end()); break;
                    case F::Vec48: pad(16); o.insert(o.end(), v.raw.begin(), v.raw.end()); break;
                    case F::Bools4: o.insert(o.end(), v.raw.begin(), v.raw.end()); break;
                    case F::Str: {
                        pad(4); put32(uint32_t(v.s.size() + 1));
                        for (char c : v.s) { o.push_back(uint8_t(c)); o.push_back(0); }
                        o.push_back(0); o.push_back(0);
                        break;
                    }
                    case F::Refs: pad(4); put32(uint32_t(v.refs.size())); for (uint32_t x : v.refs) put32(x); break;
                }
            }
        }
        return o;
    }

    std::vector<uint8_t> build() const {
        std::vector<uint8_t> out = head;
        auto put32 = [&](uint32_t v) { for (int k = 0; k < 4; ++k) out.push_back(uint8_t(v >> (8 * k))); };
        auto put64 = [&](int64_t v) { for (int k = 0; k < 8; ++k) out.push_back(uint8_t(uint64_t(v) >> (8 * k))); };
        const size_t r = rsz_at;
        put32(0x5A5352); put32(ver); put32(uint32_t(objs.size())); put32(uint32_t(types.size())); put32(0); put32(reserved);
        const int64_t io = inst_off;
        const int64_t dat = int64_t(al(r + size_t(io) + 8 * types.size(), 16) - r);   // the data 16-aligned in the file
        put64(io); put64(dat); put64(dat);
        for (int32_t x : objs) put32(uint32_t(x));
        while (out.size() < r + size_t(io)) out.push_back(0);
        for (size_t k = 0; k < types.size(); ++k) { put32(types[k]); put32(crcs[k]); }
        while (out.size() < r + size_t(dat)) out.push_back(0);
        const std::vector<uint8_t> d = data();
        out.insert(out.end(), d.begin(), d.end());
        return out;
    }

    uint32_t crc_of(uint32_t type) const {
        for (size_t k = 0; k < types.size(); ++k) if (types[k] == type) return crcs[k];
        return 0;
    }
    // New instances at index `at` (each: its type and values; a Ref / Refs value given as kNew + k means the k-th new one).
    // Every reference to an instance at `at` or after moves with it, the object table too. Returns the new indices.
    static constexpr uint32_t kNew = 0x80000000u;
    std::vector<uint32_t> insert(size_t at, const std::vector<std::pair<uint32_t, std::vector<Value>>>& items) {
        const uint32_t n = uint32_t(items.size());
        auto remap = [&](uint32_t x) { return x >= at ? x + n : x; };
        for (size_t k = 1; k < inst.size(); ++k) {
            const auto& fs = schema->at(types[k]);
            for (size_t i = 0; i < fs.size(); ++i) {
                if (fs[i] == F::Ref) inst[k][i].u = remap(inst[k][i].u);
                if (fs[i] == F::Refs) for (auto& x : inst[k][i].refs) x = remap(x);
            }
        }
        for (auto& o : objs) o = int32_t(remap(uint32_t(o)));
        std::vector<uint32_t> idx;
        for (uint32_t k = 0; k < n; ++k) idx.push_back(uint32_t(at) + k);
        for (uint32_t k = 0; k < n; ++k) {
            const uint32_t t = items[k].first;
            std::vector<Value> vals = items[k].second;
            const auto& fs = schema->at(t);
            for (size_t i = 0; i < fs.size() && i < vals.size(); ++i) {
                if (fs[i] == F::Ref && (vals[i].u & kNew)) vals[i].u = idx[vals[i].u & ~kNew];
                if (fs[i] == F::Refs) for (auto& x : vals[i].refs) if (x & kNew) x = idx[x & ~kNew];
            }
            types.insert(types.begin() + at + k, t);
            crcs.insert(crcs.begin() + at + k, crc_of(t));
            inst.insert(inst.begin() + at + k, std::move(vals));
        }
        return idx;
    }
};

inline Value U(uint32_t v) { Value x; x.u = v; return x; }
inline Value S(const std::string& s) { Value x; x.s = s; return x; }
inline Value Raw(const std::vector<uint8_t>& r) { Value x; x.raw = r; return x; }
inline Value Refs(const std::vector<uint32_t>& r) { Value x; x.refs = r; return x; }

// murmur3 (seed 0xFFFFFFFF) of a string's UTF-16LE bytes: PrefabContainer.DataContainer._KeyNameHash (checked on the game's rows)
inline uint32_t key_hash(const std::string& key) {
    std::vector<uint8_t> d;
    for (char c : key) { d.push_back(uint8_t(c)); d.push_back(0); }
    auto rotl = [](uint32_t x, int r) { return (x << r) | (x >> (32 - r)); };
    const uint32_t c1 = 0xCC9E2D51, c2 = 0x1B873593;
    uint32_t h = 0xFFFFFFFF;
    size_t i = 0;
    for (; i + 4 <= d.size(); i += 4) {
        uint32_t k; memcpy(&k, d.data() + i, 4);
        k *= c1; k = rotl(k, 15); k *= c2; h ^= k; h = rotl(h, 13); h = h * 5 + 0xE6546B64;
    }
    uint32_t k = 0;
    const size_t t = d.size() - i;
    if (t >= 3) k ^= uint32_t(d[i + 2]) << 16;
    if (t >= 2) k ^= uint32_t(d[i + 1]) << 8;
    if (t >= 1) { k ^= d[i]; k *= c1; k = rotl(k, 15); k *= c2; h ^= k; }
    h ^= uint32_t(d.size());
    h ^= h >> 16; h *= 0x85EBCA6B; h ^= h >> 13; h *= 0xC2B2AE35; h ^= h >> 16;
    return h;
}

// ---- the schemas (each checked by a byte-identical rebuild of the game's file before use) ----
// bgmuidatauserdata.user (app.sound.BgmUiDataUserData): three message objects (one GUID each), ItemProvideType (8 bytes), the record
constexpr uint32_t kCatTitle = 0x5a04da15, kCatSeries = 0xc8d936b3, kCatArtist = 0xe14c062c, kCatItem = 0x821ab439,
                   kCatRecord = 0x75fd6150, kCatRoot = 0x3b8b3454;
inline const Schema& catalogue_schema() {
    static const Schema s = {
        { kCatTitle, { F::Guid } }, { kCatSeries, { F::Guid } }, { kCatArtist, { F::Guid } }, { kCatItem, { F::Raw8 } },
        { kCatRecord, { F::U32, F::U32, F::Ref, F::U32, F::Ref, F::U32, F::U32, F::U32, F::Ref, F::U8, F::Ref, F::U8, F::U32 } },
        { kCatRoot, { F::Refs } } };
    return s;
}
// bgmseriesmessageuserdata.user: {series id, sort, name GUID}
constexpr uint32_t kSerRecord = 0x2c50027d, kSerRoot = 0x014233cd;
inline const Schema& series_schema() {
    static const Schema s = { { kSerRecord, { F::U32, F::U32, F::Guid } }, { kSerRoot, { F::Refs } } };
    return s;
}
// bgmlogotexturecatalogdata_ver*.user: prefab {u32, path}, row {series id, small, large}, root {version, rows}
constexpr uint32_t kLogoPrefab = 0xef147f2e, kLogoRow = 0xd09cf254, kLogoRoot = 0xb1a632c2;
inline const Schema& logo_schema() {
    static const Schema s = { { kLogoPrefab, { F::U32, F::Str } }, { kLogoRow, { F::U32, F::Ref, F::Ref } }, { kLogoRoot, { F::U32, F::Refs } } };
    return s;
}
// flow/version_update/*/snd_cmn.scn: GameObject, Transform, PrefabContainer component, its rows (DataContainer) and their prefabs
constexpr uint32_t kGo = 0xc902a417, kTr = 0xdfac3046, kCmp = 0xab64d1de, kPf = 0xf53c28f9, kDc = 0xff2eca3c;
inline const Schema& scene_schema() {
    static const Schema s = {
        { kGo, { F::Str, F::Str, F::U8, F::U8, F::F32 } }, { kTr, { F::Vec48, F::Str, F::Bools4 } },
        { kCmp, { F::U8, F::U8, F::U32, F::Str, F::U8, F::Refs, F::U32 } }, { kPf, { F::U8, F::Str } }, { kDc, { F::Str, F::U32, F::Ref } } };
    return s;
}

}  // namespace music_rsz
