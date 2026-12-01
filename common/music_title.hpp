#pragma once
// The title and the order of an added music track (the Slots Loader's music_mods, the Mod Sorter's list): the rule in one place.
// Self-contained: standard C++17 headers only.
//
//   Title: the file's own title tag when it has one (not empty, not only spaces):
//            MP3  ID3v2 (2.2 TT2, 2.3 / 2.4 TIT2: Latin-1, UTF-16 with its BOM, UTF-16BE, UTF-8), else ID3v1 (the last 128 bytes)
//            OGG  the Vorbis comment header's TITLE=          FLAC  the VORBIS_COMMENT block's TITLE=
//            WAV  LIST / INFO / INAM
//          otherwise the file name without its extension, an ordering prefix cut off: leading digits then an explicit
//          separator, ".", "-", "_" or ")" with optional spaces around ("123.music name", "01 - Artist - Song", "07_x", "3) y").
//          Digits followed only by a space are not a prefix ("99 Luftballons"), nor a number such as "1.5 Remix" or "2-4-6-8 Motorway" (the separator then a digit); a name
//          that is only a number, or a cut that would leave nothing, keeps the whole name.
//   Order: by file name, case-insensitive, runs of digits compared as numbers ("2 ..." before "10 ...").
//   audio_digest: a file's audio, tags left out (the loader's track identity; not needed for a list).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace music_title {

namespace detail {
inline void put_utf8(std::string& o, uint32_t c) {
    if (c < 0x80) o += char(c);
    else if (c < 0x800) { o += char(0xC0 | (c >> 6)); o += char(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { o += char(0xE0 | (c >> 12)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
    else { o += char(0xF0 | (c >> 18)); o += char(0x80 | ((c >> 12) & 0x3F)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
}
inline std::string latin1(const uint8_t* p, size_t n) {
    std::string o;
    for (size_t i = 0; i < n && p[i]; ++i) put_utf8(o, p[i]);
    return o;
}
inline bool valid_utf8(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n;) {
        const uint8_t c = p[i];
        const size_t k = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!k || i + k > n) return false;
        for (size_t j = 1; j < k; ++j) if ((p[i + j] & 0xC0) != 0x80) return false;
        i += k;
    }
    return true;
}
inline std::string utf8(const uint8_t* p, size_t n) {   // up to the first NUL; Latin-1 when it is not valid UTF-8
    size_t e = 0;
    while (e < n && p[e]) ++e;
    if (e >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) { p += 3; e -= 3; }
    return valid_utf8(p, e) ? std::string(reinterpret_cast<const char*>(p), e) : latin1(p, e);
}
inline std::string utf16(const uint8_t* p, size_t n, bool big) {   // up to the first NUL character; a BOM decides the order
    if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) { big = false; p += 2; n -= 2; }
    else if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF) { big = true; p += 2; n -= 2; }
    std::string o;
    for (size_t i = 0; i + 1 < n; i += 2) {
        uint32_t c = big ? (p[i] << 8 | p[i + 1]) : (p[i + 1] << 8 | p[i]);
        if (!c) break;
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) {
            const uint32_t d = big ? (p[i + 2] << 8 | p[i + 3]) : (p[i + 3] << 8 | p[i + 2]);
            if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i += 2; }
        }
        put_utf8(o, c);
    }
    return o;
}
inline std::string trim(std::string s) {
    auto sp = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\0'; };
    while (!s.empty() && sp(s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && sp(s[i])) ++i;
    return s.substr(i);
}
inline uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline uint32_t le32(const uint8_t* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }
inline uint32_t syncsafe(const uint8_t* p) { return uint32_t(p[0] & 0x7F) << 21 | uint32_t(p[1] & 0x7F) << 14 | uint32_t(p[2] & 0x7F) << 7 | (p[3] & 0x7F); }
inline std::vector<uint8_t> unsync(const uint8_t* p, size_t n) {   // 0xFF 0x00 -> 0xFF
    std::vector<uint8_t> o;
    o.reserve(n);
    for (size_t i = 0; i < n; ++i) { o.push_back(p[i]); if (p[i] == 0xFF && i + 1 < n && p[i + 1] == 0) ++i; }
    return o;
}
// An ID3v2 text frame's content: its encoding byte then the text (several values separated by NULs: the first)
inline std::string id3_text(const uint8_t* p, size_t n) {
    if (!n) return {};
    const uint8_t enc = p[0];
    ++p; --n;
    if (enc == 0) return latin1(p, n);
    if (enc == 1) return utf16(p, n, false);   // its BOM decides
    if (enc == 2) return utf16(p, n, true);
    if (enc == 3) return utf8(p, n);
    return {};
}
// The ID3v2 tag at the start of a file: its title frame, "" when none
inline std::string id3v2_title(const uint8_t* d, size_t n) {
    if (n < 10 || memcmp(d, "ID3", 3) != 0) return {};
    const int ver = d[3];
    const uint8_t flags = d[5];
    const size_t size = syncsafe(d + 6);
    if (ver < 2 || ver > 4 || size > n - 10) return {};
    std::vector<uint8_t> tag(d + 10, d + 10 + size);
    if ((flags & 0x80) && ver < 4) tag = unsync(tag.data(), tag.size());   // 2.2 / 2.3: the whole tag unsynchronised
    const bool all_unsync = (flags & 0x80) && ver == 4;                   // 2.4: every frame unsynchronised
    size_t p = 0;
    if ((flags & 0x40) && ver >= 3 && tag.size() >= 4) {                  // extended header
        const size_t ext = ver == 4 ? syncsafe(&tag[0]) : be32(&tag[0]) + 4;
        if (ext > tag.size()) return {};
        p = ext;
    }
    const size_t idlen = ver == 2 ? 3 : 4, hdr = ver == 2 ? 6 : 10;
    while (p + hdr <= tag.size()) {
        if (tag[p] == 0) break;                                           // padding
        const char* id = reinterpret_cast<const char*>(&tag[p]);
        size_t len = ver == 2 ? (size_t(tag[p + 3]) << 16 | size_t(tag[p + 4]) << 8 | tag[p + 5])
                              : ver == 4 ? syncsafe(&tag[p + 4]) : be32(&tag[p + 4]);
        const uint8_t fflags = ver == 4 ? tag[p + 9] : 0;
        const size_t body = p + hdr;
        if (len > tag.size() - body) break;
        if (memcmp(id, ver == 2 ? "TT2" : "TIT2", idlen) == 0) {
            const uint8_t* b = &tag[body];
            size_t bl = len;
            if (fflags & 0x01 && bl >= 4) { b += 4; bl -= 4; }              // 2.4: a data length indicator first
            if (fflags & 0x0C) return {};                                  // compressed or encrypted: not read
            if ((fflags & 0x02) || all_unsync) { std::vector<uint8_t> u = unsync(b, bl); return id3_text(u.data(), u.size()); }
            return id3_text(b, bl);
        }
        p = body + len;
    }
    return {};
}
// The ID3v1 tag (the file's last 128 bytes): its title
inline std::string id3v1_title(const uint8_t* d, size_t n) {
    if (n < 128 || memcmp(d + n - 128, "TAG", 3) != 0) return {};
    return utf8(d + n - 125, 30);   // Latin-1 by the standard; UTF-8 when it is valid UTF-8 (what many taggers write)
}
// A Vorbis comment block (vendor, then the comments): the first TITLE=
inline std::string vorbis_comment_title(const uint8_t* p, size_t n) {
    if (n < 8) return {};
    size_t q = 4 + size_t(le32(p));
    if (q + 4 > n) return {};
    const uint32_t count = le32(p + q);
    q += 4;
    for (uint32_t k = 0; k < count && q + 4 <= n; ++k) {
        const size_t len = le32(p + q);
        q += 4;
        if (len > n - q) return {};
        if (len > 6 && (p[q] | 0x20) == 't' && (p[q + 1] | 0x20) == 'i' && (p[q + 2] | 0x20) == 't' && (p[q + 3] | 0x20) == 'l' &&
            (p[q + 4] | 0x20) == 'e' && p[q + 5] == '=') {
            const std::string t = trim(utf8(p + q + 6, len - 6));
            if (!t.empty()) return t;
        }
        q += len;
    }
    return {};
}
// Ogg Vorbis: the second packet of the first stream (the comment header, "\x03vorbis"), put back together from its pages
inline std::string ogg_title(const uint8_t* d, size_t n) {
    std::vector<uint8_t> packet;
    int packets = 0;
    size_t p = 0;
    uint32_t serial = 0;
    bool first = true;
    while (p + 27 <= n && memcmp(d + p, "OggS", 4) == 0 && packets < 2) {
        const uint32_t s = le32(d + p + 14);
        if (first) { serial = s; first = false; }
        const uint8_t segs = d[p + 26];
        if (p + 27 + segs > n) break;
        size_t body = p + 27 + segs;
        for (int i = 0; i < segs && packets < 2; ++i) {
            const uint8_t l = d[p + 27 + i];
            if (body + l > n) return {};
            if (s == serial && packets == 1) packet.insert(packet.end(), d + body, d + body + l);
            body += l;
            if (l < 255 && s == serial) ++packets;                          // a packet ends on a lacing value under 255
        }
        size_t total = 0;
        for (int i = 0; i < segs; ++i) total += d[p + 27 + i];
        p += 27 + segs + total;
        if (packet.size() > (8u << 20)) return {};
    }
    if (packet.size() < 7 || packet[0] != 3 || memcmp(&packet[1], "vorbis", 6) != 0) return {};
    return vorbis_comment_title(packet.data() + 7, packet.size() - 7);
}
// FLAC: the VORBIS_COMMENT metadata block (type 4)
inline std::string flac_title(const uint8_t* d, size_t n) {
    if (n < 8 || memcmp(d, "fLaC", 4) != 0) return {};
    size_t p = 4;
    while (p + 4 <= n) {
        const uint8_t h = d[p];
        const size_t len = size_t(d[p + 1]) << 16 | size_t(d[p + 2]) << 8 | d[p + 3];
        if (len > n - p - 4) return {};
        if ((h & 0x7F) == 4) return vorbis_comment_title(d + p + 4, len);
        if (h & 0x80) break;                                                // the last block
        p += 4 + len;
    }
    return {};
}
// WAV: LIST / INFO / INAM
inline std::string wav_title(const uint8_t* d, size_t n) {
    if (n < 12 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0) return {};
    for (size_t p = 12; p + 8 <= n;) {
        const size_t len = le32(d + p + 4);
        if (len > n - p - 8) return {};
        if (memcmp(d + p, "LIST", 4) == 0 && len >= 4 && memcmp(d + p + 8, "INFO", 4) == 0)
            for (size_t q = p + 12; q + 8 <= p + 8 + len;) {
                const size_t sl = le32(d + q + 4);
                if (sl > p + 8 + len - q - 8) break;
                if (memcmp(d + q, "INAM", 4) == 0) return utf8(d + q + 8, sl);
                q += 8 + sl + (sl & 1);
            }
        p += 8 + len + (len & 1);
    }
    return {};
}
}  // namespace detail

// The title tag of an audio file's bytes (MP3, Ogg Vorbis, FLAC, WAV), trimmed; "" when it has none or only spaces
inline std::string tag_title(const uint8_t* d, size_t n) {
    using namespace detail;
    std::string t;
    if (n >= 4 && memcmp(d, "OggS", 4) == 0) t = ogg_title(d, n);
    else if (n >= 4 && memcmp(d, "fLaC", 4) == 0) t = flac_title(d, n);
    else if (n >= 12 && memcmp(d, "RIFF", 4) == 0) t = wav_title(d, n);
    else {
        t = trim(id3v2_title(d, n));
        if (t.empty()) t = id3v1_title(d, n);
    }
    return trim(t);
}

// A file name without its extension, its ordering prefix cut off (see the top)
inline std::string cut_order_prefix(const std::string& name) {
    size_t i = 0;
    while (i < name.size() && name[i] >= '0' && name[i] <= '9') ++i;
    if (i == 0 || i == name.size()) return name;                           // no leading digits, or only digits
    size_t j = i;
    while (j < name.size() && name[j] == ' ') ++j;
    if (j >= name.size() || !(name[j] == '.' || name[j] == '-' || name[j] == '_' || name[j] == ')')) return name;
    if (name[j] != ')' && j + 1 < name.size() && name[j + 1] >= '0' && name[j + 1] <= '9') return name;   // "1.5 x", "2-4-6-8 x": a number
    ++j;
    while (j < name.size() && name[j] == ' ') ++j;
    const std::string rest = detail::trim(name.substr(j));
    return rest.empty() ? name : rest;
}

// The title shown: the tag's, else the name's with its ordering prefix cut. from_tag tells which.
inline std::string title_of(const uint8_t* d, size_t n, const std::string& name_without_ext, bool* from_tag = nullptr) {
    std::string t = tag_title(d, n);
    if (from_tag) *from_tag = !t.empty();
    return t.empty() ? cut_order_prefix(name_without_ext) : t;
}

// Natural order of file names: case-insensitive (ASCII), runs of digits compared as numbers
inline bool natural_less(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    auto dig = [](char c) { return c >= '0' && c <= '9'; };
    auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    while (i < a.size() && j < b.size()) {
        if (dig(a[i]) && dig(b[j])) {
            size_t i2 = i, j2 = j;
            while (i2 < a.size() && a[i2] == '0') ++i2;
            while (j2 < b.size() && b[j2] == '0') ++j2;
            size_t ie = i2, je = j2;
            while (ie < a.size() && dig(a[ie])) ++ie;
            while (je < b.size() && dig(b[je])) ++je;
            if (ie - i2 != je - j2) return ie - i2 < je - j2;
            const int c = a.compare(i2, ie - i2, b, j2, je - j2);
            if (c) return c < 0;
            if ((ie - i) != (je - j)) return (ie - i) > (je - j);           // "01" and "1": the longer first, a fixed order
            i = ie; j = je;
            continue;
        }
        const char x = low(a[i]), y = low(b[j]);
        if (x != y) return (unsigned char)x < (unsigned char)y;
        ++i; ++j;
    }
    if ((a.size() - i) != (b.size() - j)) return a.size() - i < b.size() - j;
    return a < b;
}

// The audio of a file, its tags left out: the same after a title edit, a rename or a move (the Slots Loader's track identity
// and conversion cache). MP3: after the ID3v2 tag(s), before an APEv2 / ID3v1 tag at the end. Ogg: the page bodies after the
// three Vorbis headers (a comment edit may repaginate the headers, not the audio pages' bodies). FLAC: after the metadata
// blocks. WAV: the data chunk. Anything else: the whole file. "<FNV-1a 64 hex>_<bytes hashed>", "" for an empty file.
inline std::string audio_digest(const uint8_t* d, size_t n) {
    using namespace detail;
    uint64_t h = 1469598103934665603ull;
    size_t len = 0;
    auto feed = [&](const uint8_t* p, size_t k) { for (size_t i = 0; i < k; ++i) { h ^= p[i]; h *= 1099511628211ull; } len += k; };
    bool done = false;
    if (n >= 4 && memcmp(d, "OggS", 4) == 0) {
        int packets = 0;
        const uint32_t serial = n >= 27 ? le32(d + 14) : 0;
        for (size_t p = 0; p + 27 <= n && memcmp(d + p, "OggS", 4) == 0;) {
            const uint8_t segs = d[p + 26];
            if (p + 27 + segs > n) break;
            size_t body = p + 27 + segs, total = 0;
            for (int i = 0; i < segs; ++i) total += d[p + 27 + i];
            if (body + total > n) total = n - body;
            const bool mine = le32(d + p + 14) == serial;
            if (mine && packets >= 3) feed(d + body, total);
            else if (mine)
                for (int i = 0; i < segs; ++i)
                    if (d[p + 27 + i] < 255 && ++packets == 3 && i + 1 < segs) {   // audio after the setup header on its page
                        size_t off = 0;
                        for (int j = 0; j <= i; ++j) off += d[p + 27 + j];
                        if (off < total) feed(d + body + off, total - off);
                        break;
                    }
            p = body + total;
        }
        done = len > 0;
    } else if (n >= 4 && memcmp(d, "fLaC", 4) == 0) {
        size_t p = 4;
        while (p + 4 <= n) {
            const uint8_t hd = d[p];
            const size_t l = size_t(d[p + 1]) << 16 | size_t(d[p + 2]) << 8 | d[p + 3];
            p += 4 + l;
            if (hd & 0x80) break;
        }
        if (p < n) { feed(d + p, n - p); done = true; }
    } else if (n >= 12 && memcmp(d, "RIFF", 4) == 0 && memcmp(d + 8, "WAVE", 4) == 0) {
        for (size_t p = 12; p + 8 <= n;) {
            size_t l = le32(d + p + 4);
            if (memcmp(d + p, "data", 4) == 0) { feed(d + p + 8, (std::min)(l, n - p - 8)); done = true; break; }
            if (l > n - p - 8) break;
            p += 8 + l + (l & 1);
        }
    } else {
        size_t b = 0, e = n;
        while (e - b >= 10 && memcmp(d + b, "ID3", 3) == 0 && d[b + 3] >= 2 && d[b + 3] <= 4) {
            const size_t sz = 10 + syncsafe(d + b + 6) + ((d[b + 5] & 0x10) ? 10 : 0);
            if (sz > e - b) break;
            b += sz;
        }
        for (bool more = true; more;) {
            more = false;
            if (e - b >= 128 && memcmp(d + e - 128, "TAG", 3) == 0) { e -= 128; more = true; }
            if (e - b >= 32 && memcmp(d + e - 32, "APETAGEX", 8) == 0) {
                const size_t sz = le32(d + e - 20) + ((le32(d + e - 12) & 0x80000000u) ? 32 : 0);
                if (sz <= e - b) { e -= sz; more = true; }
            }
        }
        if (e > b) { feed(d + b, e - b); done = true; }
    }
    if (!done) { h = 1469598103934665603ull; len = 0; feed(d, n); }
    if (!n) return {};
    char out[48];
    snprintf(out, sizeof out, "%016llx_%zu", (unsigned long long)h, len);
    return out;
}

}  // namespace music_title
