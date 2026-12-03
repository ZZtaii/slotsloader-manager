#include "title_audio.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>

namespace title_audio {
namespace {

uint32_t rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
uint16_t rd16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
void put32(std::vector<uint8_t>& o, uint32_t v) { for (int k = 0; k < 4; ++k) o.push_back(uint8_t(v >> (8 * k))); }

// The RIFF/WAVE "fmt " chunk: its tag and length; false when the bytes are not a RIFF/WAVE
bool riff_fmt(const uint8_t* p, size_t n, uint16_t& tag, uint32_t& len, size_t& at) {
    if (n < 20 || memcmp(p, "RIFF", 4) != 0 || memcmp(p + 8, "WAVE", 4) != 0) return false;
    for (size_t i = 12; i + 8 <= n;) {
        const uint32_t l = rd32(p + i + 4);
        if (l > n - i - 8) return false;
        if (memcmp(p + i, "fmt ", 4) == 0) {
            if (l < 16) return false;
            tag = rd16(p + i + 8); len = l; at = i + 8;
            return true;
        }
        i += 8 + l + (l & 1);
    }
    return false;
}

}  // namespace

std::string plain_audio_kind(const uint8_t* p, size_t n) {
    if (n >= 4 && memcmp(p, "OggS", 4) == 0) return "Ogg Vorbis";
    if (n >= 4 && memcmp(p, "fLaC", 4) == 0) return "FLAC";
    if (n >= 3 && memcmp(p, "ID3", 3) == 0) return "MP3";
    if (n >= 2 && p[0] == 0xFF && (p[1] & 0xE0) == 0xE0 && (p[1] & 0x06) != 0) return "MP3";   // a frame sync, layer set
    uint16_t tag = 0; uint32_t len = 0; size_t at = 0;
    if (!riff_fmt(p, n, tag, len, at)) return "";
    if (tag == 0x0001 || tag == 0x0003) return "WAV";
    // WAVE_FORMAT_EXTENSIBLE as a WAV file writes it (cbSize 22, a SubFormat GUID); Wwise's own PCM has 0x18 bytes, cbSize 6
    static const uint8_t ks_tail[14] = { 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };
    if (tag == 0xFFFE && len >= 40 && rd16(p + at + 16) >= 22) {
        const uint16_t sub = rd16(p + at + 24);
        if ((sub == 1 || sub == 3) && memcmp(p + at + 26, ks_tail, sizeof(ks_tail)) == 0) return "WAV";
    }
    return "";
}

bool decode(const uint8_t* p, size_t n, Pcm& out, std::string* err) {
    out = Pcm{};
    if (plain_audio_kind(p, n).empty()) {          // a Wwise media is a RIFF/WAVE too: never decoded as a WAV here
        if (err) *err = "not a plain audio file";
        return false;
    }
    return music_wem::decode(p, n, out, err);
}

void downmix_stereo(Pcm& p) {
    if (p.channels > 2) music_wem::to_stereo(p);
}

bool media_length(const uint8_t* w, size_t n, uint64_t& frames, uint32_t& rate) {
    frames = 0; rate = 0;
    uint16_t tag = 0; uint32_t len = 0; size_t at = 0;
    if (!riff_fmt(w, n, tag, len, at)) return false;
    const uint16_t ch = rd16(w + at + 2), align = rd16(w + at + 12), bits = rd16(w + at + 14);
    rate = rd32(w + at + 4);
    size_t data = 0, vorb = 0;
    uint32_t data_len = 0;
    for (size_t i = 12; i + 8 <= n;) {                 // the data chunk; Wwise Vorbis of older layouts: its vorb chunk
        const uint32_t l = rd32(w + i + 4);
        if (l > n - i - 8) break;
        if (memcmp(w + i, "data", 4) == 0) { data = i + 8; data_len = l; }
        if (memcmp(w + i, "vorb", 4) == 0 && l >= 4) vorb = i + 8;
        i += 8 + l + (l & 1);
    }
    if (tag == 0xFFFF) {                               // Wwise Vorbis: the sample count opens the vorb data (in fmt since 2012)
        if (vorb) frames = rd32(w + vorb);
        else if (len >= 0x1C) frames = rd32(w + at + 0x18);
    } else if ((tag == 0x0001 || tag == 0xFFFE) && ch && bits >= 8 && data) {
        frames = data_len / (uint64_t(ch) * (bits / 8));
    } else if (tag == 0x0002 && ch && align && data && len >= 0x14) {   // Wwise IMA ADPCM: samples per block in the extra field
        frames = uint64_t(data_len / align) * rd16(w + at + 0x12);
    }
    if (!frames || !rate) { frames = 0; rate = 0; return false; }
    return true;
}

Pcm silence(uint64_t frames, uint32_t rate) {
    Pcm p;
    p.rate = rate;
    p.channels = 2;
    p.s.assign(size_t(frames) * 2, 0);
    return p;
}

// ---- A title movie's audio track (QuickTime / ISO media container) ----
namespace {

uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint64_t be64(const uint8_t* p) { return uint64_t(be32(p)) << 32 | be32(p + 4); }

struct Box { size_t body = 0, end = 0; char type[5] = {}; };
// The box at `o` in [o, end): false at the end or when it does not fit
bool box_at(const uint8_t* p, size_t o, size_t end, Box& b) {
    if (o + 8 > end) return false;
    uint64_t size = be32(p + o);
    size_t h = 8;
    if (size == 1) { if (o + 16 > end) return false; size = be64(p + o + 8); h = 16; }
    else if (size == 0) size = end - o;
    if (size < h || size > end - o) return false;
    memcpy(b.type, p + o + 4, 4);
    b.body = o + h;
    b.end = o + size_t(size);
    return true;
}
bool find_box(const uint8_t* p, size_t o, size_t end, const char* type, Box& out) {
    for (Box b; box_at(p, o, end, b); o = b.end)
        if (memcmp(b.type, type, 4) == 0) { out = b; return true; }
    return false;
}
bool find_path(const uint8_t* p, Box in, std::initializer_list<const char*> path, Box& out) {
    for (const char* t : path)
        if (!find_box(p, in.body, in.end, t, in)) return false;
    out = in;
    return true;
}

struct PcmLayout { uint32_t channels = 0, bits = 0, rate = 0; bool fp = false, big = false, unsigned8 = false; };

// One frame's samples to 16 bits (the high bits kept, as dr_wav does)
int16_t sample16(const uint8_t* s, const PcmLayout& l) {
    const uint32_t bytes = l.bits / 8;
    if (l.fp) {
        double v = 0;
        if (l.bits == 32) { uint32_t u = l.big ? be32(s) : rd32(s); float f; memcpy(&f, &u, 4); v = f; }
        else { uint64_t u = l.big ? be64(s) : (uint64_t(rd32(s + 4)) << 32 | rd32(s)); memcpy(&v, &u, 8); }
        v = v * 32768.0;
        return int16_t(std::max(-32768.0, std::min(32767.0, v)));
    }
    if (bytes == 1) return int16_t(l.unsigned8 ? (int(s[0]) - 128) * 256 : int(int8_t(s[0])) * 256);
    const uint8_t hi = l.big ? s[0] : s[bytes - 1], lo = l.big ? s[1] : s[bytes - 2];
    return int16_t(uint16_t(hi << 8 | lo));
}

}  // namespace

Track movie_track(const uint8_t* p, size_t n, Pcm& out, std::string* what) {
    out = Pcm{};
    auto say = [&](const std::string& s) { if (what) *what = s; };
    Box moov;
    if (!find_box(p, 0, n, "moov", moov)) { say("not a QuickTime / MP4 movie"); return Track::None; }
    // the first track whose handler is "soun"
    Box trak, stbl;
    bool found = false;
    for (size_t o = moov.body; box_at(p, o, moov.end, trak); o = trak.end) {
        if (memcmp(trak.type, "trak", 4) != 0) continue;
        Box hdlr;
        if (!find_path(p, trak, { "mdia", "hdlr" }, hdlr) || hdlr.end - hdlr.body < 12) continue;
        if (memcmp(p + hdlr.body + 8, "soun", 4) != 0) continue;
        if (!find_path(p, trak, { "mdia", "minf", "stbl" }, stbl)) { say("an audio track without a sample table"); return Track::Other; }
        found = true;
        break;
    }
    if (!found) { say("no audio track"); return Track::None; }
    Box stsd, stsz, stsc, stco;
    if (!find_box(p, stbl.body, stbl.end, "stsd", stsd) || stsd.end - stsd.body < 8 + 8 + 28) { say("an audio track without a description"); return Track::Other; }
    Box entry;
    if (!box_at(p, stsd.body + 8, stsd.end, entry) || entry.end - entry.body < 28) { say("an audio track without a description"); return Track::Other; }
    const std::string fourcc(entry.type, 4);
    const uint8_t* e = p + entry.body;
    const uint16_t version = be16(e + 8);
    PcmLayout l;
    size_t children = entry.body + 28;
    if (version == 2 && entry.end - entry.body >= 64) {                 // QuickTime SoundDescription v2 (lpcm)
        double rate = 0;
        const uint64_t u = be64(e + 32);
        memcpy(&rate, &u, 8);
        l.rate = uint32_t(rate + 0.5);
        l.channels = be32(e + 40);
        l.bits = be32(e + 48);
        const uint32_t flags = be32(e + 52);              // kAudioFormatFlagIsFloat 1, IsBigEndian 2, IsSignedInteger 4
        l.fp = flags & 1;
        l.big = flags & 2;
        l.unsigned8 = !(flags & 4) && !l.fp && l.bits == 8;
        children = entry.body + 64;
    } else {                                                            // v0 / v1, ISO AudioSampleEntry
        l.channels = be16(e + 16);
        l.bits = be16(e + 18);
        l.rate = be32(e + 24) >> 16;
        if (version == 1 && entry.end - entry.body >= 44) {
            const uint32_t bytes_per_sample = be32(e + 40);
            if (bytes_per_sample >= 1 && bytes_per_sample <= 8 && fourcc != "sowt" && fourcc != "twos") l.bits = bytes_per_sample * 8;
            children = entry.body + 44;
        }
    }
    // the little-endian flag of QuickTime's in24 / in32 / fl32 / fl64 (enda, also inside a wave box); ISO's pcmC
    bool little = false;
    for (Box c, w; box_at(p, children, entry.end, c); children = c.end) {
        if (memcmp(c.type, "enda", 4) == 0 && c.end - c.body >= 2) little = be16(p + c.body) != 0;
        if (memcmp(c.type, "wave", 4) == 0 && find_box(p, c.body, c.end, "enda", w) && w.end - w.body >= 2) little = be16(p + w.body) != 0;
        if (memcmp(c.type, "pcmC", 4) == 0 && c.end - c.body >= 6) { little = (p[c.body + 4] & 1) != 0; l.bits = p[c.body + 5]; }
    }
    if (fourcc == "lpcm") {
    } else if (fourcc == "sowt") { l.big = false; }
    else if (fourcc == "twos") { l.big = true; }
    else if (fourcc == "raw ") { l.bits = 8; l.unsigned8 = true; }
    else if (fourcc == "in24") { l.bits = 24; l.big = !little; }
    else if (fourcc == "in32") { l.bits = 32; l.big = !little; }
    else if (fourcc == "fl32") { l.bits = 32; l.fp = true; l.big = !little; }
    else if (fourcc == "fl64") { l.bits = 64; l.fp = true; l.big = !little; }
    else if (fourcc == "ipcm" || fourcc == "fpcm") { l.fp = fourcc == "fpcm"; l.big = !little; }
    else { say("audio in " + fourcc + ", not PCM"); return Track::Other; }
    const bool bits_ok = l.fp ? (l.bits == 32 || l.bits == 64) : (l.bits == 8 || l.bits == 16 || l.bits == 24 || l.bits == 32);
    char b[160];
    if (!bits_ok || !l.channels || l.channels > 8 || l.rate < 8000 || l.rate > 192000) {
        snprintf(b, sizeof(b), "PCM (%s) of a layout not read: %u-bit%s, %u ch, %u Hz", fourcc.c_str(), l.bits, l.fp ? " float" : "", l.channels, l.rate);
        say(b);
        return Track::Other;
    }
    const bool co64 = !find_box(p, stbl.body, stbl.end, "stco", stco) && find_box(p, stbl.body, stbl.end, "co64", stco);
    if (!find_box(p, stbl.body, stbl.end, "stsz", stsz) || !find_box(p, stbl.body, stbl.end, "stsc", stsc) || !stco.end ||
        stsz.end - stsz.body < 12 || stsc.end - stsc.body < 8 || stco.end - stco.body < 8) {
        say("PCM without a readable sample table");
        return Track::Other;
    }
    const uint32_t frame = l.channels * (l.bits / 8);
    const uint32_t sample_size = be32(p + stsz.body + 4), samples = be32(p + stsz.body + 8);
    const uint32_t chunks = be32(p + stco.body + 4), runs = be32(p + stsc.body + 4);
    if ((sample_size == 0 && stsz.end - stsz.body - 12 < uint64_t(samples) * 4) || stsc.end - stsc.body - 8 < uint64_t(runs) * 12 ||
        stco.end - stco.body - 8 < uint64_t(chunks) * (co64 ? 8 : 4) || !runs) {
        say("PCM without a readable sample table");
        return Track::Other;
    }
    out.rate = l.rate;
    out.channels = l.channels;
    uint32_t sample = 0, run = 0;
    for (uint32_t c = 0; c < chunks; ++c) {
        while (run + 1 < runs && be32(p + stsc.body + 8 + (run + 1) * 12) <= c + 1) ++run;
        const uint32_t in_chunk = be32(p + stsc.body + 8 + run * 12 + 4);
        const uint64_t at = co64 ? be64(p + stco.body + 8 + uint64_t(c) * 8) : be32(p + stco.body + 8 + uint64_t(c) * 4);
        uint64_t bytes = 0;
        if (sample_size == 0)
            for (uint32_t k = 0; k < in_chunk && sample + k < samples; ++k) bytes += be32(p + stsz.body + 12 + uint64_t(sample + k) * 4);
        else bytes = uint64_t(in_chunk) * (sample_size == 1 ? frame : sample_size);   // 1: QuickTime's legacy "one frame"
        sample += in_chunk;
        if (at > n || bytes > n - at) { say("PCM whose data lies past the file's end"); out = Pcm{}; return Track::Other; }
        if (out.frames() + bytes / frame > uint64_t(l.rate) * 600) { say("PCM longer than ten minutes: not read"); out = Pcm{}; return Track::Other; }
        const uint64_t frames = bytes / frame;
        const size_t base = out.s.size();
        out.s.resize(base + size_t(frames) * l.channels);
        for (uint64_t f = 0; f < frames; ++f)
            for (uint32_t ch = 0; ch < l.channels; ++ch)
                out.s[base + size_t(f) * l.channels + ch] = sample16(p + at + f * frame + ch * (l.bits / 8), l);
    }
    if (out.s.empty()) { say("PCM without samples"); out = Pcm{}; return Track::Other; }
    snprintf(b, sizeof(b), "PCM %u-bit%s %u ch %u Hz %.2f s", l.bits, l.fp ? " float" : "", l.channels, l.rate, double(out.frames()) / l.rate);
    say(b);
    return Track::Pcm;
}

Converted convert_title_bank(const std::vector<uint8_t>& bank, const std::vector<title_slots::EventBank>& events, Codec c,
                             const Pcm* movie, bool music_bank) {
    namespace ww = title_slots::wwise;
    Converted out;
    std::vector<ww::Chunk> cs;
    std::vector<ww::Media> media;
    if (!ww::chunks(bank, cs) || !ww::media_of(bank, media)) return out;
    const ww::Chunk* data = ww::chunk(cs, "DATA");
    const ww::Chunk* didx = ww::chunk(cs, "DIDX");
    std::vector<std::vector<ww::Sound>> sounds(events.size());
    for (size_t e = 0; e < events.size(); ++e) ww::sounds_of(events[e].data, sounds[e]);
    std::map<uint32_t, std::vector<uint8_t>> repl;     // media id -> its converted WEM
    struct Unusable { size_t k; uint64_t frames; uint32_t rate; };
    std::vector<Unusable> unusable;                    // (with the movie's track) Wwise media its sounds cannot play as it is
    bool any_plain = false, blocked = false;           // blocked: (with the track) such a media that cannot be replaced
    char b[256];
    for (size_t k = 0; k < media.size(); ++k) {
        const ww::Media& m = media[k];
        const uint32_t off = ww::rd32(bank, didx->data + k * 12 + 4);
        const uint8_t* w = bank.data() + data->data + off;
        const std::string kind = plain_audio_kind(w, m.size);
        bool played = false, differs = false, streamed = false, own = false;
        for (size_t e = 0; e < events.size(); ++e)
            for (auto& s : sounds[e])
                if (s.media == m.id) {
                    played = true;
                    differs |= s.plugin != m.codec || s.size != m.size;
                    streamed |= s.stream != 0;
                    own |= events[e].pack_own;
                }
        if (kind.empty()) {
            if (!played || !differs || (!m.codec && !movie)) continue;   // plays as it is, or no sound plays it
            if (!movie) {                              // a Wwise media the game cannot play as its sounds say: nothing to convert
                snprintf(b, sizeof(b), "media %u is a Wwise media of another codec or size than the game's sound", m.id);
                out.why = b;
                continue;
            }
            if (streamed) { snprintf(b, sizeof(b), "media %u is played streamed", m.id); out.why = b; blocked = true; continue; }
            if (own) { snprintf(b, sizeof(b), "media %u is played by the pack's own event bank", m.id); out.why = b; blocked = true; continue; }
            Unusable u{ k, 0, 0 };
            media_length(w, m.size, u.frames, u.rate);
            unusable.push_back(u);
            continue;
        }
        any_plain = true;
        if (!played) continue;                         // no sound plays it: left as it is
        if (streamed) { snprintf(b, sizeof(b), "media %u is played streamed", m.id); out.why = b; continue; }
        if (own) { snprintf(b, sizeof(b), "media %u is played by the pack's own event bank", m.id); out.why = b; continue; }
        Pcm pcm;
        std::string err;
        if (!title_audio::decode(w, m.size, pcm, &err)) { snprintf(b, sizeof(b), "media %u: %s", m.id, err.c_str()); out.why = b; continue; }
        const uint32_t ch0 = pcm.channels;
        title_audio::downmix_stereo(pcm);
        std::vector<uint8_t> o = wem(pcm, c);
        snprintf(b, sizeof(b), "media %u: %s %u ch %u Hz %.2f s -> %s %u ch, %zu -> %zu bytes", m.id, kind.c_str(), ch0, pcm.rate,
                 double(pcm.frames()) / pcm.rate, codec_label(c), pcm.channels, size_t(m.size), o.size());
        out.info.push_back(b);
        repl[m.id] = std::move(o);
    }
    // With the movie's track: in the music bank the longest media that cannot be used takes it, the others become silence
    if (movie && !unusable.empty() && out.why.empty()) {
        size_t music = SIZE_MAX;
        double longest = -1;
        if (music_bank)
            for (auto& u : unusable) {
                const double sec = u.rate ? double(u.frames) / u.rate : 0;
                if (sec > longest) { longest = sec; music = u.k; }
            }
        for (auto& u : unusable) {
            const ww::Media& m = media[u.k];
            const std::string was = ww::codec_name(m.codec);
            std::vector<uint8_t> o;
            if (u.k == music) {
                o = wem(*movie, c);
                snprintf(b, sizeof(b), "media %u (%s, %.2f s) <- the movie's audio track (%u ch %u Hz %.2f s): %s %u ch, %zu -> %zu bytes", m.id,
                         was.c_str(), u.rate ? double(u.frames) / u.rate : 0.0, movie->channels, movie->rate,
                         double(movie->frames()) / movie->rate, codec_label(c), movie->channels, size_t(m.size), o.size());
                out.movie_used = true;
            } else if (!u.frames) {
                snprintf(b, sizeof(b), "media %u (%s): its length is not readable, no silence of its length", m.id, was.c_str());
                out.why = b;
                break;
            } else {
                o = wem(silence(u.frames, u.rate), c);
                snprintf(b, sizeof(b), "media %u (%s, %.2f s) -> silence of its length: %s 2 ch, %zu -> %zu bytes", m.id, was.c_str(),
                         double(u.frames) / u.rate, codec_label(c), size_t(m.size), o.size());
                ++out.silenced;
            }
            out.info.push_back(b);
            repl[m.id] = std::move(o);
        }
    }
    const bool any = any_plain || !unusable.empty() || blocked;
    if (!any || !out.why.empty() || repl.empty()) {
        if (any && out.why.empty()) out.why = "no sound of the game plays its plain audio media";
        if (!any) out.why.clear();
        out.info.clear();
        return out;
    }
    // The bank again: same chunks in the same order, DIDX in the same order with the new offsets and sizes, DATA 16-aligned
    std::vector<uint8_t> nd, ni;
    for (size_t k = 0; k < media.size(); ++k) {
        const uint32_t id = media[k].id;
        const uint32_t off = ww::rd32(bank, didx->data + k * 12 + 4);
        while (nd.size() % 16) nd.push_back(0);
        const uint32_t at = uint32_t(nd.size());
        auto it = repl.find(id);
        if (it != repl.end()) nd.insert(nd.end(), it->second.begin(), it->second.end());
        else nd.insert(nd.end(), bank.begin() + data->data + off, bank.begin() + data->data + off + media[k].size);
        put32(ni, id); put32(ni, at); put32(ni, uint32_t(nd.size() - at));
    }
    for (auto& ch : cs) {
        const std::vector<uint8_t>* body = nullptr;
        if (ch.tag == "DIDX") body = &ni;
        else if (ch.tag == "DATA") body = &nd;
        out.bank.insert(out.bank.end(), ch.tag.begin(), ch.tag.end());
        if (body) { put32(out.bank, uint32_t(body->size())); out.bank.insert(out.bank.end(), body->begin(), body->end()); }
        else { put32(out.bank, uint32_t(ch.size)); out.bank.insert(out.bank.end(), bank.begin() + ch.data, bank.begin() + ch.data + ch.size); }
    }
    for (size_t e = 0; e < events.size(); ++e)
        for (auto& s : sounds[e]) {
            auto it = repl.find(s.media);
            if (it != repl.end()) out.patches.push_back({ e, s.at, plugin_of(c), uint32_t(it->second.size()) });
        }
    out.media = repl.size();
    out.ok = true;
    return out;
}

}  // namespace title_audio
