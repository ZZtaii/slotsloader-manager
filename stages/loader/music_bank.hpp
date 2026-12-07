#pragma once
// Wwise (bank version 135, Wwise 2019.2) pieces of an added music track: a bank's chunks, its MusicTrack / MusicSegment fields
// (read so that each payload is consumed exactly: 4 294 tracks and 4 988 segments of the game's battle and Music Player banks
// parse that way), the renumbering of every id a bank defines, the bank of an added track derived from the game's own, and the
// AKPK package (.spck) that streams the media.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace music_bank {

inline uint32_t rd32(const std::vector<uint8_t>& b, size_t o) { uint32_t v; memcpy(&v, b.data() + o, 4); return v; }
inline void wr32(std::vector<uint8_t>& b, size_t o, uint32_t v) { memcpy(b.data() + o, &v, 4); }
inline void wrd(std::vector<uint8_t>& b, size_t o, double v) { memcpy(b.data() + o, &v, 8); }
inline double rdd(const std::vector<uint8_t>& b, size_t o) { double v; memcpy(&v, b.data() + o, 8); return v; }
inline void put32(std::vector<uint8_t>& b, uint32_t v) { for (int k = 0; k < 4; ++k) b.push_back(uint8_t(v >> (8 * k))); }

struct Chunk { std::string tag; size_t data = 0, size = 0; };
inline bool chunks(const std::vector<uint8_t>& b, std::vector<Chunk>& out) {
    out.clear();
    size_t i = 0;
    while (i + 8 <= b.size()) {
        const size_t n = rd32(b, i + 4);
        if (n > b.size() - i - 8) return false;
        out.push_back({ std::string(reinterpret_cast<const char*>(b.data() + i), 4), i + 8, n });
        i += 8 + n;
    }
    return i == b.size() && !out.empty() && out[0].tag == "BKHD" && out[0].size >= 8;
}
inline const Chunk* chunk(const std::vector<Chunk>& cs, const char* tag) {
    for (auto& c : cs) if (c.tag == tag) return &c;
    return nullptr;
}

struct Object { uint8_t type = 0; uint32_t id = 0; size_t at = 0, len = 0; };   // at: the payload (its id first)
enum : uint8_t { kSound = 2, kAction = 3, kEvent = 4, kMusicSegment = 10, kMusicTrack = 11, kMusicSwitch = 12, kMusicRanSeq = 13 };
inline bool objects(const std::vector<uint8_t>& b, std::vector<Object>& out) {
    out.clear();
    std::vector<Chunk> cs;
    if (!chunks(b, cs)) return false;
    const Chunk* h = chunk(cs, "HIRC");
    if (!h || h->size < 4) return false;
    const size_t end = h->data + h->size;
    const uint32_t n = rd32(b, h->data);
    size_t p = h->data + 4;
    for (uint32_t k = 0; k < n; ++k) {
        if (p + 9 > end) return false;
        Object o;
        o.type = b[p];
        o.len = rd32(b, p + 1);
        o.at = p + 5;
        if (o.len < 4 || o.len > end - o.at) return false;
        o.id = rd32(b, o.at);
        out.push_back(o);
        p = o.at + o.len;
    }
    return p == end;
}

// ---- v135 MusicTrack / MusicSegment, read field by field ----
struct Reader {
    const std::vector<uint8_t>& b; size_t p, end; bool ok = true;
    Reader(const std::vector<uint8_t>& b_, size_t at, size_t e) : b(b_), p(at), end(e) {}
    bool need(size_t n) { if (!ok || n > end - p || p > end) ok = false; return ok; }
    uint8_t u8() { if (!need(1)) return 0; return b[p++]; }
    uint16_t u16() { if (!need(2)) return 0; uint16_t v; memcpy(&v, b.data() + p, 2); p += 2; return v; }
    uint32_t u32() { if (!need(4)) return 0; uint32_t v = rd32(b, p); p += 4; return v; }
    double f64() { if (!need(8)) return 0; double v = rdd(b, p); p += 8; return v; }
    void skip(size_t n) { if (need(n)) p += n; }
};
struct NodeBase { uint32_t bus = 0, parent = 0; size_t parent_at = 0; };
inline bool node_base(Reader& r, NodeBase& nb) {
    r.u8();                                     // bIsOverrideParentFX
    const uint8_t fx = r.u8();
    if (fx) { r.u8(); for (int k = 0; k < fx; ++k) { r.u8(); r.u32(); r.u8(); r.u8(); } }
    r.u8();                                     // bOverrideAttachmentParams
    nb.bus = r.u32(); nb.parent_at = r.p; nb.parent = r.u32();
    r.u8();
    uint8_t n = r.u8(); r.skip(size_t(n) * 5);  // AkPropBundle<AkPropValue>
    n = r.u8(); r.skip(size_t(n) * 9);          // ranged modifiers
    const uint8_t pos = r.u8();
    if ((pos & 0x01) && (pos & 0x02)) return false;   // 3D positioning: not in these banks
    if (r.u8() & 0x08) r.skip(16);              // aux sends
    r.u32();                                    // reflectionsAuxBus
    r.u8(); r.u8(); r.u16(); r.u8(); r.u8();    // AdvSettingsParams
    n = r.u8(); r.skip(size_t(n) * 2);          // state properties
    n = r.u8();
    for (int k = 0; k < n && r.ok; ++k) { r.u32(); r.u8(); const uint8_t s = r.u8(); r.skip(size_t(s) * 8); }
    const uint16_t c = r.u16();                 // InitialRTPC
    for (int k = 0; k < c && r.ok; ++k) { r.u32(); r.u8(); r.u8(); r.u8(); r.u32(); r.u8(); const uint16_t pts = r.u16(); r.skip(size_t(pts) * 12); }
    return r.ok;
}
struct Source { size_t at = 0; uint32_t plugin = 0; uint8_t stream = 0; uint32_t media = 0, in_memory = 0; };
struct Clip { size_t at = 0; uint32_t source = 0; double play_at = 0, begin_trim = 0, end_trim = 0, src_duration = 0; };
struct Track { uint32_t id = 0; std::vector<Source> sources; std::vector<Clip> clips; NodeBase nb; bool consumed = false; };
inline bool read_track(const std::vector<uint8_t>& b, const Object& o, Track& t) {
    Reader r(b, o.at, o.at + o.len);
    t = Track{};
    t.id = r.u32(); r.u8();
    const uint32_t ns = r.u32();
    for (uint32_t k = 0; k < ns && r.ok && k < 64; ++k) {
        Source s; s.at = r.p; s.plugin = r.u32(); s.stream = r.u8(); s.media = r.u32(); s.in_memory = r.u32(); r.u8();
        t.sources.push_back(s);
    }
    const uint32_t nc = r.u32();
    for (uint32_t k = 0; k < nc && r.ok && k < 64; ++k) {
        Clip c; c.at = r.p; r.u32(); c.source = r.u32(); r.u32();
        c.play_at = r.f64(); c.begin_trim = r.f64(); c.end_trim = r.f64(); c.src_duration = r.f64();
        t.clips.push_back(c);
    }
    if (nc) r.u32();
    const uint32_t na = r.u32();
    for (uint32_t k = 0; k < na && r.ok; ++k) { r.u32(); r.u32(); const uint32_t pts = r.u32(); r.skip(size_t(pts) * 12); }
    if (!node_base(r, t.nb)) return false;
    if (r.u8() == 3) return false;              // a switch track: not in these banks
    r.u32();
    t.consumed = r.ok && r.p == o.at + o.len;
    return r.ok;
}
struct Marker { uint32_t id = 0; double pos = 0; size_t pos_at = 0; };
struct Segment { uint32_t id = 0; std::vector<uint32_t> children; double duration = 0; size_t duration_at = 0; std::vector<Marker> markers;
                 NodeBase nb; bool consumed = false; };
inline bool read_segment(const std::vector<uint8_t>& b, const Object& o, Segment& s) {
    Reader r(b, o.at, o.at + o.len);
    s = Segment{};
    s.id = r.u32(); r.u8();
    if (!node_base(r, s.nb)) return false;
    const uint32_t nk = r.u32();
    for (uint32_t k = 0; k < nk && r.ok && k < 256; ++k) s.children.push_back(r.u32());
    r.f64(); r.f64(); r.u32(); r.u8(); r.u8(); r.u8();     // meter
    const uint32_t st = r.u32(); r.skip(size_t(st) * 24);  // stingers
    s.duration_at = r.p; s.duration = r.f64();
    const uint32_t nm = r.u32();
    for (uint32_t k = 0; k < nm && r.ok && k < 64; ++k) {
        Marker m; m.id = r.u32(); m.pos_at = r.p; m.pos = r.f64(); const uint32_t sl = r.u32(); r.skip(sl);
        s.markers.push_back(m);
    }
    s.consumed = r.ok && r.p == o.at + o.len;
    return r.ok;
}

// Every id a bank defines: its own (BKHD), its HIRC objects', its media's (DIDX) and `extra` (media its tracks play that the
// bank does not hold)
inline std::set<uint32_t> own_ids(const std::vector<uint8_t>& b, const std::vector<uint32_t>& extra = {}) {
    std::set<uint32_t> own(extra.begin(), extra.end());
    std::vector<Chunk> cs;
    std::vector<Object> os;
    if (!chunks(b, cs) || !objects(b, os)) return {};
    own.insert(rd32(b, cs[0].data + 4));
    for (auto& o : os) own.insert(o.id);
    if (const Chunk* d = chunk(cs, "DIDX"))
        for (size_t k = 0; k + 12 <= d->size; k += 12) own.insert(rd32(b, d->data + k));
    return own;
}
// Every 4-byte value of the HIRC equal to an own id rewritten through `map` (as add_track.py: on SF6's BGM banks these are the
// structural fields only: action target and bank, event actions, parents, children, playlists, sources, clips), the bank id
// in BKHD; DIDX ids too. Returns the rewrites made, -1 when an own id has no new value.
inline int renumber(std::vector<uint8_t>& b, const std::map<uint32_t, uint32_t>& map) {
    std::vector<Chunk> cs;
    std::vector<Object> os;
    if (!chunks(b, cs) || !objects(b, os)) return -1;
    int hits = 0;
    auto sub = [&](size_t at) {
        const uint32_t v = rd32(b, at);
        auto it = map.find(v);
        if (it != map.end()) { wr32(b, at, it->second); ++hits; }
    };
    sub(cs[0].data + 4);
    if (const Chunk* d = chunk(cs, "DIDX"))
        for (size_t k = 0; k + 12 <= d->size; k += 12) sub(d->data + k);
    for (auto& o : os)
        for (size_t q = o.at; q + 4 <= o.at + o.len; ++q) {
            auto it = map.find(rd32(b, q));
            if (it != map.end()) { wr32(b, q, it->second); ++hits; q += 3; }
        }
    return hits;
}

// ---- An added track's bank, derived from the game's own bank of a track (no other data) ----
// The game's BGM banks play, through a MusicRanSeq, an intro segment once then a main segment in a loop (a battle bank also
// holds the MusicSwitch state tree and its silent segments, kept as they are). simplify(): the main segment keeps its main
// track (the longest clip) and loses any other (a short layer: its track object goes too); the intro segment must hold one
// track. retime(): both tracks play the one new media, the intro [0, intro], the main [intro, end], their segments' duration
// and markers follow, DIDX / DATA hold that media's prefetch. Checked on the game's track 70009018 (battle, Music Player,
// preview banks); a bank of another shape is refused (err says why).
struct Derived { uint32_t intro_track = 0, main_track = 0, media = 0; };
inline bool rebuild_hirc(std::vector<uint8_t>& b, const std::vector<std::pair<uint8_t, std::vector<uint8_t>>>& objs) {
    std::vector<Chunk> cs;
    if (!chunks(b, cs)) return false;
    std::vector<uint8_t> hirc;
    put32(hirc, uint32_t(objs.size()));
    for (auto& [t, pl] : objs) { hirc.push_back(t); put32(hirc, uint32_t(pl.size())); hirc.insert(hirc.end(), pl.begin(), pl.end()); }
    std::vector<uint8_t> out;
    for (auto& ch : cs) {
        out.insert(out.end(), ch.tag.begin(), ch.tag.end());
        if (ch.tag == "HIRC") { put32(out, uint32_t(hirc.size())); out.insert(out.end(), hirc.begin(), hirc.end()); }
        else { put32(out, uint32_t(ch.size)); out.insert(out.end(), b.begin() + ch.data, b.begin() + ch.data + ch.size); }
    }
    b.swap(out);
    return true;
}
inline bool simplify(std::vector<uint8_t>& b, Derived& d, std::string* err) {
    std::vector<Object> os;
    if (!objects(b, os)) { if (err) *err = "bank unreadable"; return false; }
    std::map<uint32_t, Track> tracks;
    std::map<uint32_t, Segment> segs;
    for (auto& o : os) {
        if (o.type == kMusicTrack) {
            Track t;
            if (!read_track(b, o, t) || !t.consumed || t.clips.empty() || t.sources.empty()) { if (err) *err = "a track unreadable"; return false; }
            tracks[t.id] = t;
        }
        if (o.type == kMusicSegment) {
            Segment s;
            if (!read_segment(b, o, s) || !s.consumed) { if (err) *err = "a segment unreadable"; return false; }
            segs[s.id] = s;
        }
    }
    std::vector<uint32_t> played;
    for (auto& [id, s] : segs) if (!s.children.empty()) played.push_back(id);
    if (played.size() != 2 || tracks.empty()) { if (err) *err = "not an intro segment and a main segment"; return false; }
    const Track* longest = nullptr;
    for (auto& [id, t] : tracks) if (!longest || t.clips[0].src_duration > longest->clips[0].src_duration) longest = &t;
    const uint32_t main_seg = longest->nb.parent, intro_seg = played[0] == main_seg ? played[1] : played[0];
    if (!segs.count(main_seg) || segs[intro_seg].children.size() != 1) { if (err) *err = "the intro segment does not hold one track"; return false; }
    std::set<uint32_t> drop;
    for (uint32_t k : segs[main_seg].children) if (k != longest->id) drop.insert(k);
    std::vector<std::pair<uint8_t, std::vector<uint8_t>>> keep;
    for (auto& o : os) {
        if (o.type == kMusicTrack && drop.count(o.id)) continue;
        std::vector<uint8_t> pl(b.begin() + o.at, b.begin() + o.at + o.len);
        if (o.type == kMusicSegment && o.id == main_seg && !drop.empty()) {
            // the children list again without the dropped tracks: count, then the ids
            Reader r(b, o.at, o.at + o.len);
            r.u32(); r.u8();
            NodeBase nb;
            node_base(r, nb);
            const size_t at = r.p - o.at;                       // the count, relative to the payload
            const uint32_t n = rd32(pl, at);
            std::vector<uint8_t> np(pl.begin(), pl.begin() + at);
            std::vector<uint32_t> kids;
            for (uint32_t k = 0; k < n; ++k) { const uint32_t id = rd32(pl, at + 4 + 4 * k); if (!drop.count(id)) kids.push_back(id); }
            put32(np, uint32_t(kids.size()));
            for (uint32_t id : kids) put32(np, id);
            np.insert(np.end(), pl.begin() + at + 4 + 4 * n, pl.end());
            pl.swap(np);
        }
        keep.push_back({ o.type, std::move(pl) });
    }
    if (!rebuild_hirc(b, keep)) { if (err) *err = "bank rebuild"; return false; }
    d.intro_track = segs[intro_seg].children[0];
    d.main_track = longest->id;
    d.media = longest->sources[0].media;
    return true;
}
inline bool retime(std::vector<uint8_t>& b, const Derived& d, uint32_t plugin, const std::vector<uint8_t>& prefetch, double dur_ms,
                   double intro_ms, std::string* err) {
    std::vector<Object> os;
    if (!objects(b, os)) { if (err) *err = "bank unreadable"; return false; }
    std::map<uint32_t, Segment> segs;
    for (auto& o : os)
        if (o.type == kMusicSegment) {
            Segment s;
            if (!read_segment(b, o, s) || !s.consumed) { if (err) *err = "a segment unreadable"; return false; }
            segs[s.id] = s;
        }
    int done = 0;
    for (auto& o : os) {
        if (o.type != kMusicTrack || (o.id != d.intro_track && o.id != d.main_track)) continue;
        Track t;
        if (!read_track(b, o, t) || !t.consumed || t.clips.empty() || !segs.count(t.nb.parent)) { if (err) *err = "a track unreadable"; return false; }
        for (auto& s : t.sources) { wr32(b, s.at, plugin); b[s.at + 4] = 1; wr32(b, s.at + 5, d.media); wr32(b, s.at + 9, uint32_t(prefetch.size())); }
        const bool intro = o.id == d.intro_track;
        const Clip& c = t.clips[0];
        wr32(b, c.at + 4, d.media);
        wrd(b, c.at + 12, intro ? -0.0 : -intro_ms);
        wrd(b, c.at + 20, intro ? 0.0 : intro_ms);
        wrd(b, c.at + 28, intro ? -(dur_ms - intro_ms) : 0.0);
        wrd(b, c.at + 36, dur_ms);
        Segment& s = segs[t.nb.parent];
        const double sd = intro ? intro_ms : dur_ms - intro_ms;
        wrd(b, s.duration_at, sd);
        for (size_t k = 0; k < s.markers.size(); ++k)
            if (s.markers[k].pos > sd || k + 1 == s.markers.size()) wrd(b, s.markers[k].pos_at, sd);
        ++done;
    }
    if (done != 2) { if (err) *err = "the intro and main tracks were not both found"; return false; }
    std::vector<Chunk> cs;
    chunks(b, cs);
    std::vector<uint8_t> out;
    for (auto& ch : cs) {
        if (ch.tag == "DIDX" || ch.tag == "DATA") continue;
        if (ch.tag == "HIRC") {
            out.insert(out.end(), { 'D', 'I', 'D', 'X' });
            put32(out, 12); put32(out, d.media); put32(out, 0); put32(out, uint32_t(prefetch.size()));
            out.insert(out.end(), { 'D', 'A', 'T', 'A' });
            put32(out, uint32_t(prefetch.size()));
            out.insert(out.end(), prefetch.begin(), prefetch.end());
        }
        out.insert(out.end(), b.begin() + ch.data - 8, b.begin() + ch.data + ch.size);
    }
    b.swap(out);
    return true;
}
// A bank's media (DIDX) sorted by id, DATA rebuilt in that order 16-aligned (after a renumbering: a replacement mod's bank)
inline bool sort_media(std::vector<uint8_t>& b) {
    std::vector<Chunk> cs;
    if (!chunks(b, cs)) return false;
    const Chunk* di = chunk(cs, "DIDX");
    const Chunk* da = chunk(cs, "DATA");
    if (!di || !da) return true;
    struct M { uint32_t id, off, size; };
    std::vector<M> ms;
    for (size_t k = 0; k + 12 <= di->size; k += 12) ms.push_back({ rd32(b, di->data + k), rd32(b, di->data + k + 4), rd32(b, di->data + k + 8) });
    std::sort(ms.begin(), ms.end(), [](const M& a, const M& c) { return a.id < c.id; });
    std::vector<uint8_t> idx, data;
    for (auto& m : ms) {
        if (size_t(m.off) + m.size > da->size) return false;
        while (data.size() % 16) data.push_back(0);
        put32(idx, m.id); put32(idx, uint32_t(data.size())); put32(idx, m.size);
        data.insert(data.end(), b.begin() + da->data + m.off, b.begin() + da->data + m.off + m.size);
    }
    std::vector<uint8_t> out;
    for (auto& ch : cs) {
        const std::vector<uint8_t>* body = ch.tag == "DIDX" ? &idx : ch.tag == "DATA" ? &data : nullptr;
        out.insert(out.end(), ch.tag.begin(), ch.tag.end());
        if (body) { put32(out, uint32_t(body->size())); out.insert(out.end(), body->begin(), body->end()); }
        else { put32(out, uint32_t(ch.size)); out.insert(out.end(), b.begin() + ch.data, b.begin() + ch.data + ch.size); }
    }
    b.swap(out);
    return true;
}

// The AKPK package of the streamed media: header (the language map "sfx", no bank, one stream entry per media sorted by id, no
// external), then the media back to back. `head` = the header alone (the copy beside the bank), `full` = the streaming file.
inline void spck(const std::vector<std::pair<uint32_t, std::vector<uint8_t>>>& media, std::vector<uint8_t>& head, std::vector<uint8_t>& full) {
    std::vector<std::pair<uint32_t, const std::vector<uint8_t>*>> m;
    for (auto& [id, d] : media) m.push_back({ id, &d });
    std::sort(m.begin(), m.end(), [](auto& a, auto& b) { return a.first < b.first; });
    // language map: 1 entry {offset 12, id 0}, then "sfx" in UTF-16 (padded to 4)
    std::vector<uint8_t> lang;
    put32(lang, 1); put32(lang, 12); put32(lang, 0);
    for (char ch : std::string("sfx")) { lang.push_back(uint8_t(ch)); lang.push_back(0); }
    lang.push_back(0); lang.push_back(0);
    while (lang.size() % 4) lang.push_back(0);
    const uint32_t stm = uint32_t(4 + 20 * m.size());
    const uint32_t header = uint32_t(4 * 5 + lang.size() + 4 + stm + 4);
    head.clear();
    head.insert(head.end(), { 'A', 'K', 'P', 'K' });
    put32(head, header); put32(head, 1); put32(head, uint32_t(lang.size())); put32(head, 4); put32(head, stm); put32(head, 4);
    head.insert(head.end(), lang.begin(), lang.end());
    put32(head, 0);
    put32(head, uint32_t(m.size()));
    uint32_t off = 8 + header;
    for (auto& [id, d] : m) { put32(head, id); put32(head, 1); put32(head, uint32_t(d->size())); put32(head, off); put32(head, 0); off += uint32_t(d->size()); }
    put32(head, 0);
    full = head;
    for (auto& [id, d] : m) full.insert(full.end(), d->begin(), d->end());
}

// The streams of an AKPK (id, size, offset); false when it is not one
struct Stream { uint32_t id = 0, size = 0, offset = 0; };
inline bool spck_streams(const std::vector<uint8_t>& s, std::vector<Stream>& out, size_t* header_end = nullptr) {
    out.clear();
    if (s.size() < 28 || memcmp(s.data(), "AKPK", 4) != 0) return false;
    const uint32_t header = rd32(s, 4), lang = rd32(s, 12), bank = rd32(s, 16), stm = rd32(s, 20);
    if (header_end) *header_end = 8 + header;
    size_t p = 28 + lang + bank;
    if (p + 4 > s.size()) return false;
    const uint32_t n = rd32(s, p);
    if (stm < 4 + 20ull * n || p + 4 + 20ull * n > s.size()) return false;
    for (uint32_t k = 0; k < n; ++k) {
        const size_t q = p + 4 + 20 * k;
        out.push_back({ rd32(s, q), rd32(s, q + 8), rd32(s, q + 12) });
    }
    return true;
}

}  // namespace music_bank
