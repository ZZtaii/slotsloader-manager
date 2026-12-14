#include "music_slots.hpp"

#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "archive.hpp"
#include "music_bank.hpp"
#include "music_logo_default.hpp"
#include "music_numbers.hpp"
#include "music_rsz.hpp"
#include "music_title.hpp"
#include "music_wem.hpp"
#include "pak.hpp"
#include "stage_log.hpp"
#include "structural_msg.hpp"
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"     // the implementation is preview_tex.cpp's
#include "third_party/stb_dxt.h"       // the implementation is preview_tex.cpp's

namespace music_slots {
namespace {

namespace mb = music_bank;
namespace mr = music_rsz;

// Part of the fingerprint: bump it when what is written for a track changes.
const char* MUSIC_FORMAT_VERSION = "musicslots-5";   // 2: titles from the tags, ordering prefix cut, file name order; 3: aliases;
                                                     // 4: each converted track at the game's music level; 5: its typical level
                                                     // at the SF6 character themes' (music_wem::kThemesLevel)
// The converted audio's cache name: the level its typical level was brought to (".lv249t" = -24.9 LUFS; 1.63.0's ".lv260" was
// its integrated loudness at -26.0)
const std::wstring kLevelTag = L".lv" + std::to_wstring(std::lround(-music_wem::kThemesLevel * 10)) + L"t";
constexpr uint32_t kTemplateTrack = 70009018;   // the game track whose files every added track is built from
constexpr uint32_t kFallbackTrack = 70012001;   // a removed track's number plays this game track (SF6's main theme)
constexpr uint32_t kTrigger = 0x84d27bf9;       // the trigger every BGM event list names (the play request)
constexpr double kIntroMs = 1000.0;
const char* kDefaultSeriesName = "Wael3rd";

// ---- small helpers ----
// A long path (a mod's files inside the archive cache can pass MAX_PATH) in its \\?\ form
std::wstring lp(const std::wstring& p) {
    if (p.size() < 240 || p.compare(0, 4, L"\\\\?\\") == 0) return p;
    std::wstring q = p;
    for (auto& c : q) if (c == L'/') c = L'\\';
    return L"\\\\?\\" + q;
}
std::wstring lower_w(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
std::string lower_a(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
uint64_t fnv64(const void* p, size_t n, uint64_t h = 1469598103934665603ull) {
    const uint8_t* b = (const uint8_t*)p;
    for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t fnv64s(const std::string& s) { return fnv64(s.data(), s.size()); }
uint32_t fnv1_32(const std::string& s) {                         // Wwise's id hash (FNV-1, lower case)
    uint32_t h = 2166136261u;
    for (char c : lower_a(s)) { h *= 16777619u; h ^= uint8_t(c); }
    return h;
}
std::string hex16(uint64_t v) { char b[17]; snprintf(b, sizeof b, "%016llx", (unsigned long long)v); return b; }
bool read_file(const std::wstring& p, std::vector<uint8_t>& out) {
    out.clear();
    FILE* f = nullptr;
    if (_wfopen_s(&f, lp(p).c_str(), L"rb") || !f) return false;
    uint8_t buf[1 << 16];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) out.insert(out.end(), buf, buf + n);
    fclose(f);
    return true;
}
bool write_file(const std::wstring& p, const void* d, size_t n) {
    const std::wstring tmp = p + L".tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmp.c_str(), L"wb") || !f) return false;
    const bool ok = fwrite(d, 1, n, f) == n;
    fclose(f);
    if (!ok || !MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}
bool exists(const std::wstring& p) { return GetFileAttributesW(lp(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
std::wstring ext_of(const std::wstring& n) { const size_t d = n.rfind(L'.'); return d == std::wstring::npos ? L"" : lower_w(n.substr(d)); }
std::wstring stem_w(const std::wstring& n) { const size_t d = n.rfind(L'.'); return d == std::wstring::npos ? n : n.substr(0, d); }
struct Entry { std::wstring name; bool dir; uint64_t size, mtime; };
std::vector<Entry> list_dir(const std::wstring& dir) {
    std::vector<Entry> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(lp(dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        out.push_back({ n, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, (uint64_t(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow,
                        (uint64_t(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime });
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    return out;
}
bool hidden_name(const std::wstring& n) { return n.empty() || n[0] == L'.' || n[0] == L'_' || _wcsicmp(n.c_str(), L"README.txt") == 0; }
bool image_ext(const std::wstring& e) { return e == L".png" || e == L".jpg" || e == L".jpeg"; }
bool archive_ext(const std::wstring& e) { return e == L".7z" || e == L".zip" || e == L".rar"; }
std::string json_str(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += char(c);
    }
    return o + "\"";
}
// the value of "field" in a one-line JSON object written by save_registry
bool json_field(const std::string& line, const char* field, std::string& out) {
    const std::string k = std::string("\"") + field + "\":";
    size_t i = line.find(k);
    if (i == std::string::npos) return false;
    i += k.size();
    while (i < line.size() && line[i] == ' ') ++i;
    out.clear();
    if (i < line.size() && line[i] == '"') {
        for (++i; i < line.size() && line[i] != '"'; ++i) {
            if (line[i] == '\\' && i + 1 < line.size()) {
                ++i;
                if (line[i] == 'u' && i + 4 < line.size()) { out += char(strtoul(line.substr(i + 1, 4).c_str(), nullptr, 16)); i += 4; }
                else out += line[i];
            } else out += line[i];
        }
        return true;
    }
    while (i < line.size() && line[i] != ',' && line[i] != '}') out += line[i++];
    return true;
}

// ---- GUIDs (catalogue / message entries): 16 bytes from a name, and their text form (Microsoft byte order) ----
std::vector<uint8_t> guid_bytes(const std::string& name) {
    const uint64_t a = fnv64s("sf6music-guid|" + name), b = fnv64s("sf6music-guid2|" + name);
    std::vector<uint8_t> g(16);
    memcpy(g.data(), &a, 8);
    memcpy(g.data() + 8, &b, 8);
    g[7] = uint8_t((g[7] & 0x0F) | 0x40);           // version 4 in the text form (byte 7 = the high byte of the third field)
    g[8] = uint8_t((g[8] & 0x3F) | 0x80);
    return g;
}
std::string guid_text(const std::vector<uint8_t>& g) {
    char b[40];
    snprintf(b, sizeof b, "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", g[0] | (g[1] << 8) | (g[2] << 16) | (uint32_t(g[3]) << 24),
             g[4] | (g[5] << 8), g[6] | (g[7] << 8), g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
    return b;
}

// ---- the three uses of a track: its files' names and container ----
struct Use { const char* name; const char* prefab_dir; const char* container; };
const Use kUses[3] = { { "battle_replace", "snd_bgm_battle_replace", "BGM_BATTLEJUKEBOX" },
                       { "jukebox", "snd_bgm_jukebox", "BGM_JUKEBOX" },
                       { "jukebox_preview", "snd_bgm_jukebox_preview", "BGM_JUKEBOXPREVIEW" } };
const char* CAT = "natives/stm/product/sound/bgmuidatauserdata.user.2";
const char* TITLE_MSG = "natives/stm/product/message/sound/bgmtitlemessage.msg.21";
const char* SER_USER = "natives/stm/product/message/sound/bgmseriesmessageuserdata.user.2";
const char* SER_MSG = "natives/stm/product/message/sound/bgmseriesmessage.msg.21";
const char* LOGO_CAT = "natives/stm/product/gui/data/musicplayer_logo/bgmlogotexturecatalogdata_ver1230.user.2";
const char* SCENE = "natives/stm/product/flow/version_update/ver_02_0110/snd_cmn.scn.20";
const char* LOGO_DIR = "natives/stm/product/gui/data/musicplayer_logo";

uint64_t H(const std::string& p) { return pak_path_hash(std::string_view(p)); }
bool game_read(PakReader& g, const std::string& p, std::vector<uint8_t>& out) {
    const PakEntry* e = g.find(H(p));
    if (!e) return false;
    out = g.read(*e);
    return !out.empty();
}

// ---- the registry: stable numbers ----
using RegSeries = music_numbers::RegSeries;
using RegTrack = music_numbers::RegTrack;
using Registry = music_numbers::Registry;
Registry load_registry(const std::wstring& path) {
    Registry r;
    std::vector<uint8_t> d;
    if (!read_file(path, d)) return r;
    std::string t(d.begin(), d.end()), line;
    size_t i = 0;
    while (i < t.size()) {
        const size_t e = t.find('\n', i);
        line = t.substr(i, e == std::string::npos ? std::string::npos : e - i);
        i = e == std::string::npos ? t.size() : e + 1;
        std::string kind, key, id, v;
        if (!json_field(line, "kind", kind) || !json_field(line, "key", key) || !json_field(line, "id", id)) continue;
        if (kind == "series") {
            RegSeries s{ key, "", uint32_t(strtoul(id.c_str(), nullptr, 10)) };
            json_field(line, "name", s.name);
            if (s.id >= kDefaultSeries && s.id <= kLastSeries) r.series.push_back(s);
        } else if (kind == "track") {
            RegTrack k;
            k.key = key; k.id = uint32_t(strtoul(id.c_str(), nullptr, 10));
            if (json_field(line, "series", v)) k.series = uint32_t(strtoul(v.c_str(), nullptr, 10));
            json_field(line, "title", k.title);
            json_field(line, "audio", k.audio);
            if (json_field(line, "alias", v)) k.alias = uint32_t(strtoul(v.c_str(), nullptr, 10));
            if (k.id / 10000000 == 7 && k.series >= kDefaultSeries && k.series <= kLastSeries) r.tracks.push_back(k);
        }
    }
    return r;
}
bool save_registry(const std::wstring& path, const Registry& r) {
    std::string t = "{\n  \"version\": 2,\n  \"note\": \"the numbers the added music keeps from one start to the next (SF6 Slots Loader); do not edit\",\n  \"entries\": [\n";
    bool first = true;
    for (auto& s : r.series) {
        t += std::string(first ? "" : ",\n") + "    {\"kind\": \"series\", \"key\": " + json_str(s.key) + ", \"id\": " + std::to_string(s.id) + ", \"name\": " + json_str(s.name) + "}";
        first = false;
    }
    for (auto& k : r.tracks) {
        t += std::string(first ? "" : ",\n") + "    {\"kind\": \"track\", \"key\": " + json_str(k.key) + ", \"id\": " + std::to_string(k.id) + ", \"series\": " +
             std::to_string(k.series) + ", \"title\": " + json_str(k.title) + (k.audio.empty() ? "" : ", \"audio\": " + json_str(k.audio)) +
             (k.alias ? ", \"alias\": " + std::to_string(k.alias) : "") + "}";
        first = false;
    }
    t += "\n  ]\n}\n";
    return write_file(path, t.data(), t.size());
}

// ---- the ids the game's BGM banks use (an added track's own must be none of them), cached per re_chunk_000.pak ----
std::set<uint32_t> game_ids(PakReader& g, const std::wstring& game_dir, const std::wstring& data_dir, const std::vector<uint32_t>& tracks) {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    GetFileAttributesExW((game_dir + L"\\re_chunk_000.pak").c_str(), GetFileExInfoStandard, &fa);
    const uint64_t stamp = (uint64_t(fa.nFileSizeHigh) << 32 | fa.nFileSizeLow) ^ ((uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime) ^
                           (uint64_t(tracks.size()) << 48);
    const std::wstring cache = data_dir + L"\\game_ids.bin";
    std::vector<uint8_t> d;
    std::set<uint32_t> ids;
    if (read_file(cache, d) && d.size() >= 8 && (d.size() - 8) % 4 == 0) {
        uint64_t s;
        memcpy(&s, d.data(), 8);
        if (s == stamp) {
            for (size_t i = 8; i < d.size(); i += 4) { uint32_t v; memcpy(&v, d.data() + i, 4); ids.insert(v); }
            return ids;
        }
    }
    for (uint32_t t : tracks)
        for (int u = 0; u < 3; ++u) {
            const UsePaths p = paths_of(t, u);
            std::vector<uint8_t> b, s;
            if (game_read(g, p.bank, b)) {
                const std::set<uint32_t> own = mb::own_ids(b);
                ids.insert(own.begin(), own.end());
            }
            std::vector<mb::Stream> st;
            if (game_read(g, p.stub, s) && mb::spck_streams(s, st)) for (auto& x : st) ids.insert(x.id);
        }
    std::vector<uint8_t> out(8);
    memcpy(out.data(), &stamp, 8);
    for (uint32_t v : ids) { const size_t o = out.size(); out.resize(o + 4); memcpy(out.data() + o, &v, 4); }
    write_file(cache, out.data(), out.size());
    return ids;
}

// ---- logos: any image centre cut to a square that fills the disc, masked to a disc (anti-aliased), BC3 ----
bool make_logo(const std::vector<uint8_t>& img, const std::vector<uint8_t>& tpl, int S, int m, std::vector<uint8_t>& out, std::string& err) {
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load_from_memory(img.data(), int(img.size()), &w, &h, &n, 4);
    if (!px) { err = "the image cannot be read (PNG or JPEG)"; return false; }
    uint16_t tw = 0, th = 0; uint64_t off = 0; uint32_t size = 0;
    if (tpl.size() < 56) { stbi_image_free(px); err = "the game's logo texture is not readable"; return false; }
    memcpy(&tw, &tpl[8], 2); memcpy(&th, &tpl[10], 2); memcpy(&off, &tpl[0x28], 8); memcpy(&size, &tpl[0x34], 4);
    if (tw != S || th != S || off != 56 || size != uint32_t(S) * S) { stbi_image_free(px); err = "the game's logo texture is not a single-mip square"; return false; }
    const double c = std::min(w, h), sx0 = (w - c) / 2, sy0 = (h - c) / 2;   // the centre square of the picture
    const double box = S - 2.0 * m, scale = box / c;
    const int sub = std::max(1, int(std::ceil(1.0 / scale)));
    const double cx = S / 2.0, r = S / 2.0 - m;
    std::vector<uint8_t> rgba(size_t(S) * S * 4, 0);
    for (int y = 0; y < S; ++y)
        for (int x = 0; x < S; ++x) {
            float acc[4] = { 0, 0, 0, 0 };
            int cnt = 0, in = 0;
            for (int j = 0; j < 4; ++j)
                for (int i = 0; i < 4; ++i) {
                    const double dx = x + (i + 0.5) / 4 - cx, dy = y + (j + 0.5) / 4 - cx;
                    in += dx * dx + dy * dy <= r * r;
                }
            if (!in) continue;
            for (int j = 0; j < sub; ++j)
                for (int i = 0; i < sub; ++i) {
                    const double qx = x + (i + 0.5) / sub - m, qy = y + (j + 0.5) / sub - m;
                    ++cnt;
                    const int ix = std::max(0, std::min(w - 1, int(sx0 + qx / scale))), iy = std::max(0, std::min(h - 1, int(sy0 + qy / scale)));
                    const stbi_uc* s = px + (size_t(iy) * w + ix) * 4;
                    const float a = s[3] / 255.f;
                    acc[0] += s[0] * a; acc[1] += s[1] * a; acc[2] += s[2] * a; acc[3] += a;
                }
            uint8_t* o = &rgba[(size_t(y) * S + x) * 4];
            const float a = acc[3] / cnt;
            if (acc[3] > 0) for (int k = 0; k < 3; ++k) o[k] = uint8_t(std::lround(std::min(255.f, acc[k] / acc[3])));
            o[3] = uint8_t(std::lround(std::min(255.f, a * 255.f * in / 16.f)));
        }
    stbi_image_free(px);
    out.assign(tpl.begin(), tpl.begin() + 56);
    const uint32_t fmt = 78;                                       // DXGI_FORMAT_BC3_UNORM_SRGB: the same block size as the game's BC7
    memcpy(&out[16], &fmt, 4);
    for (int by = 0; by < S / 4; ++by)
        for (int bx = 0; bx < S / 4; ++bx) {
            uint8_t blk[64], dst[16];
            for (int rr = 0; rr < 4; ++rr) memcpy(blk + rr * 16, &rgba[((size_t(by) * 4 + rr) * S + bx * 4) * 4], 16);
            stb_compress_dxt_block(dst, blk, 1, STB_DXT_HIGHQUAL);
            out.insert(out.end(), dst, dst + 16);
        }
    return true;
}

// ---- what a track is made from ----
struct UseData { bool present = false; std::vector<uint8_t> bank; std::vector<std::pair<uint32_t, std::vector<uint8_t>>> media; };
struct Track {
    std::string key, title, series_key;
    std::string order_name;          // the file / archive / folder name the series' order follows (music_title::natural_less)
    bool prefix_cut = false;         // the title is the file name with its ordering prefix cut off
    bool from_tag = false;           // the title is the file's tag
    bool readable = true;
    std::string audio;               // music_title::audio_digest: the track's identity (renames, moves, tag edits) and cache key
    std::string cache_v1;            // the cache name of 1.52.2 (the whole file's FNV-64 and size): removed at its conversion
    uint32_t order = 0;              // its place in its series (1 = first)
    std::wstring file;               // an audio file
    bool mod = false;                // a replacement-style mod: its banks (uses) below
    UseData uses[3];
    std::vector<uint8_t> carried;    // a stage mod's song (a Wwise Vorbis media), carried as it is
    std::string source;              // a stage mod's option: its place in stage_mods (the log)
    uint32_t id = 0, series = 0;
};
struct SeriesIn { std::string key, name; std::wstring image; uint32_t id = 0; };

// The child .user paths of a container (USR userdata table) and the resource paths of an event list / package (USR resources)
std::vector<std::string> usr_strings(const std::vector<uint8_t>& b, bool userdata) {
    std::vector<std::string> out;
    if (b.size() < 48 || memcmp(b.data(), "USR", 3) != 0) return out;
    uint32_t n; uint64_t tbl;
    memcpy(&n, &b[userdata ? 8 : 4], 4);
    memcpy(&tbl, &b[userdata ? 24 : 16], 8);
    for (uint32_t k = 0; k < n && k < 64; ++k) {
        uint64_t so;
        const size_t at = size_t(tbl) + (userdata ? 16 * k + 8 : 8 * k);
        if (at + 8 > b.size()) break;
        memcpy(&so, &b[at], 8);
        std::string s;
        for (size_t i = size_t(so); i + 1 < b.size() && (b[i] || b[i + 1]); i += 2) s += char(b[i]);
        out.push_back(s);
    }
    return out;
}

// A replacement-style mod under `root` (its natives folder somewhere below): its uses, or why not
bool read_mod(const std::wstring& root, Track& t, std::string& why) {
    std::wstring natives;
    std::function<bool(const std::wstring&, int)> find = [&](const std::wstring& d, int depth) {
        for (auto& e : list_dir(d)) {
            if (!e.dir) continue;
            if (_wcsicmp(e.name.c_str(), L"natives") == 0) { natives = d + L"\\" + e.name; return true; }
            if (depth < 3 && find(d + L"\\" + e.name, depth + 1)) return true;
        }
        return false;
    };
    if (!find(root, 0)) { why = "no natives folder"; return false; }
    int found = 0;
    for (int u = 0; u < 3; ++u) {
        const std::wstring cdir = natives + L"\\stm\\product\\sound\\resource\\snd_container\\cnt_bgm\\cnt_bgm_" + widen(kUses[u].name);
        for (auto& e : list_dir(cdir)) {
            if (e.dir || ext_of(e.name) != L".2") continue;
            std::vector<uint8_t> c;
            if (!read_file(cdir + L"\\" + e.name, c)) continue;
            std::string el, pac;
            for (auto& s : usr_strings(c, true)) {
                const std::string l = lower_a(s);
                if (l.find("snd_eventlist/") != std::string::npos) el = l;
                if (l.find("snd_package/") != std::string::npos) pac = l;
            }
            if (el.empty() || pac.empty()) continue;
            std::vector<uint8_t> eb, pb, bank, spck;
            if (!read_file(natives + L"\\stm\\" + widen(el) + L".2", eb) || !read_file(natives + L"\\stm\\" + widen(pac) + L".2", pb)) continue;
            const auto er = usr_strings(eb, false), pr = usr_strings(pb, false);
            if (er.empty() || pr.empty()) continue;
            auto rel = [](std::string s) { if (!s.empty() && s[0] == '@') s.erase(0, 1); for (auto& ch : s) if (ch == '/') ch = '\\'; return lower_a(s); };
            if (!read_file(natives + L"\\stm\\" + widen(rel(er[0])) + L".1.x64", bank)) continue;
            if (!read_file(natives + L"\\stm\\streaming\\" + widen(rel(pr[0])) + L".1.x64", spck)) continue;
            std::vector<mb::Stream> st;
            if (!mb::spck_streams(spck, st)) continue;
            UseData& ud = t.uses[u];
            ud.present = true;
            ud.bank = std::move(bank);
            for (auto& s : st)
                if (size_t(s.offset) + s.size <= spck.size()) ud.media.push_back({ s.id, std::vector<uint8_t>(spck.begin() + s.offset, spck.begin() + s.offset + s.size) });
            ++found;
            break;
        }
    }
    if (!found) { why = "no music container (snd_container\\cnt_bgm\\...) with its event list, package, bank and streamed package"; return false; }
    if (!t.uses[1].present) { why = "no Music Player (jukebox) bank"; return false; }
    // the title: modinfo.ini's name= when there is one
    std::vector<uint8_t> mi;
    for (const std::wstring& d : { root, natives.substr(0, natives.find_last_of(L'\\')) })
        if (read_file(d + L"\\modinfo.ini", mi)) {
            std::string s(mi.begin(), mi.end());
            size_t i = 0;
            while (i < s.size()) {
                size_t e = s.find('\n', i);
                std::string line = s.substr(i, e == std::string::npos ? std::string::npos : e - i);
                i = e == std::string::npos ? s.size() : e + 1;
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                if (_strnicmp(line.c_str(), "name=", 5) == 0 && line.size() > 5) { t.title = line.substr(5); break; }
            }
            break;
        }
    return true;
}

// A stage mod's music option: the song of its music bank (natives/stm/product/sound/wwise/<name>.sbnk.1.x64) and of that bank's
// streamed package (natives/stm/streaming/product/sound/wwise/<name>.spck.1.x64), music_bank::stage_song; or why not
bool read_stage_song(const StageSong& ss, std::vector<uint8_t>& song, std::string& why) {
    const std::string wwise = "natives/stm/product/sound/wwise/", streamed = "natives/stm/streaming/product/sound/wwise/", ext = ".sbnk.1.x64";
    std::vector<size_t> banks;
    for (size_t i = 0; i < ss.files.size(); ++i) {
        const std::string& p = ss.files[i].first;
        if (p.rfind(wwise, 0) == 0 && p.size() > wwise.size() + ext.size() && p.compare(p.size() - ext.size(), ext.size(), ext) == 0) banks.push_back(i);
    }
    if (banks.empty()) {
        // a container alone (SiRN Training Room's options): it points the stage's music at a music of the game
        std::string to;
        for (auto& [p, d] : ss.files) {
            if (p.find("/snd_container/") == std::string::npos) continue;
            for (auto& s : usr_strings(d, true)) {
                const std::string l = lower_a(s);
                if (l.find("snd_eventlist/") == std::string::npos) continue;
                to = l.substr(l.find_last_of('/') + 1);
                if (to.rfind("snd_", 0) == 0) to.erase(0, 4);
                if (to.size() > 5 && to.compare(to.size() - 5, 5, ".user") == 0) to.resize(to.size() - 5);
                const size_t r = to.find("battle_replase_");
                if (r != std::string::npos && to.size() == r + 15 + 9) to = "track " + std::to_string(strtoul(to.c_str() + r + 15, nullptr, 10));
            }
        }
        why = to.empty() ? "no music bank of its own" : "no music of its own: it plays the game's " + to;
        return false;
    }
    if (banks.size() > 1) { why = std::to_string(banks.size()) + " music banks: one song per option is expected"; return false; }
    const std::string& bp = ss.files[banks[0]].first;
    const std::string sp = streamed + bp.substr(wwise.size(), bp.size() - wwise.size() - ext.size()) + ".spck.1.x64";
    for (auto& [p, d] : ss.files)
        if (p == sp) return music_bank::stage_song(ss.files[banks[0]].second, d, song, why);
    why = "no streamed package beside its bank (" + sp + ")";
    return false;
}

}  // namespace

std::string stem_of(uint32_t mid, int use) {
    char b[48];
    if (use == 0) snprintf(b, sizeof b, "battle_replase_%09u", mid);
    else snprintf(b, sizeof b, "jukebox_%04u_%03u%s", (mid / 1000) % 10000, mid % 1000, use == 2 ? "_preview" : "");
    return b;
}

UsePaths paths_of(uint32_t mid, int u) {
    const std::string st = stem_of(mid, u);
    const Use& x = kUses[u];
    UsePaths p;
    p.pfb = std::string("natives/stm/product/sound/sound_prefab/snd_prefab_bgm/") + x.prefab_dir + "/bgm_" + st + ".pfb.17";
    p.cnt = std::string("natives/stm/product/sound/resource/snd_container/cnt_bgm/cnt_bgm_") + x.name + "/snd_cnt_bgm_" + st + ".user.2";
    p.el = std::string("natives/stm/product/sound/resource/snd_eventlist/el_bgm/el_bgm_") + x.name + "/snd_bgm_" + st + ".user.2";
    p.pac = std::string("natives/stm/product/sound/resource/snd_package/pac_bgm/pac_bgm_") + x.name + "/snd_pac_bgm_" + st + ".user.2";
    p.bank = "natives/stm/product/sound/wwise/bgm_" + st + ".sbnk.1.x64";
    p.stub = "natives/stm/product/sound/wwise/bgm_" + st + ".spck.1.x64";
    p.stream = "natives/stm/streaming/product/sound/wwise/bgm_" + st + ".spck.1.x64";
    p.prefab_ref = std::string("Product/Sound/Sound_Prefab/snd_prefab_bgm/") + x.prefab_dir + "/bgm_" + st + ".pfb";
    return p;
}

const char* use_container(int use) { return kUses[use].container; }

Scan scan(const std::wstring& game_dir) {
    Scan s;
    s.dir = game_dir + L"\\reframework\\music_mods";
    s.data_dir = game_dir + L"\\reframework\\data\\SF6_MusicSlots_Data";
    if (!exists(s.dir)) {
        CreateDirectoryW((game_dir + L"\\reframework").c_str(), nullptr);
        CreateDirectoryW(s.dir.c_str(), nullptr);
    }
    {   // written when missing, rewritten when it is an older text of ours
        const char* t =
            "Music added to Street Fighter 6 by the SF6 Slots Loader (nothing of the game's own music is replaced).\r\n\r\n"
            "  Song.mp3              a track (.mp3 .ogg .wav .flac) in the series \"Wael3rd\"\r\n"
            "  My Series\\*.mp3       a series named after the folder, its tracks in file name order (2 before 10)\r\n"
            "  My Series\\cover.png   that series' logo (or cover.jpg, else the first picture of the folder)\r\n"
            "  A music mod (.7z, .zip, .rar or its folder, the game's sound files as Fluffy Mod Manager installs them)\r\n"
            "                        an added track: the game's track it replaced stays as it is\r\n\r\n"
            "A track's title is the file's own title tag (MP3 ID3, OGG / FLAC comments, WAV INFO) when it has one, else its file\r\n"
            "name without the extension and without an ordering number in front: \"07 - Song.mp3\", \"07.Song.mp3\", \"07_Song.mp3\"\r\n"
            "and \"07) Song.mp3\" all show \"Song\" (\"99 Luftballons.mp3\", a number then only a space, keeps its name). The order\r\n"
            "follows the file names, numbers compared as numbers, so such a number orders the tracks without showing. A music\r\n"
            "mod shows its modinfo.ini name. The tracks are in the Music Player, the Character BGM settings and the battle BGM,\r\n"
            "after all the game's series. A change here is taken at the next game start.\r\n\r\n"
            "A track keeps its number (a Character BGM set on it stays) when its file or its folder is renamed or its tags are\r\n"
            "edited: it is recognised by its audio. A file moved to another folder gets a number of that folder's series, and its\r\n"
            "old number goes on playing it. A file deleted: its number plays the game's main theme.\r\n\r\n"
            "The logo: the ideal picture is SQUARE, 512x512 or any larger square. It is cut to a circle: keep the important part\r\n"
            "(text, face) inside the central circle with a small margin, the corners are cut off. Another shape is cut to its\r\n"
            "centre square first.\r\n";
        std::vector<uint8_t> old;
        const char* ours = "Music added to Street Fighter 6 by the SF6 Slots Loader";
        if (!read_file(s.dir + L"\\README.txt", old) ||
            (old.size() >= strlen(ours) && memcmp(old.data(), ours, strlen(ours)) == 0 && std::string(old.begin(), old.end()) != t))
            write_file(s.dir + L"\\README.txt", t, strlen(t));
    }
    s.present = true;
    std::string acc;
    for (auto& e : list_dir(s.dir)) {
        if (hidden_name(e.name)) continue;
        s.sources.push_back({ e.name, s.dir + L"\\" + e.name, e.dir, e.size, e.mtime });
        if (e.dir) {
            std::function<void(const std::wstring&, const std::string&, int)> walk = [&](const std::wstring& d, const std::string& rel, int depth) {
                for (auto& f : list_dir(d)) {
                    const std::string r = rel + "/" + narrow(f.name);
                    if (f.dir) { if (depth < 6) walk(d + L"\\" + f.name, r, depth + 1); }
                    else acc += r + "|" + std::to_string(f.size) + "|" + std::to_string(f.mtime) + "\n";
                }
            };
            walk(s.dir + L"\\" + e.name, narrow(e.name), 0);
        } else {
            acc += narrow(e.name) + "|" + std::to_string(e.size) + "|" + std::to_string(e.mtime) + "\n";
        }
    }
    std::vector<uint8_t> reg;
    const bool had = read_file(s.data_dir + L"\\registry.json", reg) && reg.size() > 64;
    if (!acc.empty() || had) s.fingerprint = std::string(MUSIC_FORMAT_VERSION) + "\n" + acc + (had && acc.empty() ? "registry only\n" : "");
    return s;
}

bool build(const Scan& sc, PakWriter& w, PakReader& game, const Unpack& unpack, Result& res) {
    using clk = std::chrono::steady_clock;
    const auto t0 = clk::now();
    auto ms_since = [](clk::time_point a) { return std::chrono::duration<double, std::milli>(clk::now() - a).count(); };
    res = Result{};
    if (!sc.present || (sc.fingerprint.empty() && sc.stage.empty())) return false;
    CreateDirectoryW(sc.data_dir.substr(0, sc.data_dir.find_last_of(L'\\')).c_str(), nullptr);   // reframework\data
    CreateDirectoryW(sc.data_dir.c_str(), nullptr);
    CreateDirectoryW((sc.data_dir + L"\\cache").c_str(), nullptr);
    const std::wstring game_dir = sc.dir.substr(0, sc.dir.size() - std::wstring(L"\\reframework\\music_mods").size());

    // 1. the sources: tracks (audio files), series (folders), mods (archives and folders holding natives)
    std::vector<Track> tracks;
    std::map<std::string, SeriesIn> series_in;       // by key ("" = the default series)
    series_in[""] = SeriesIn{ "", kDefaultSeriesName, L"", 0 };
    auto file_track = [](Track& t, const std::wstring& name) {   // its title (tag, else name) and audio identity
        const std::string stem = narrow(stem_w(name));
        t.title = music_title::cut_order_prefix(stem); t.prefix_cut = t.title != stem; t.order_name = narrow(name);
        std::vector<uint8_t> raw;
        if (!read_file(t.file, raw) || raw.empty()) { t.readable = false; return; }
        t.audio = music_title::audio_digest(raw.data(), raw.size());
        t.cache_v1 = hex16(fnv64(raw.data(), raw.size())) + "_" + std::to_string(raw.size());
        const std::string tag = music_title::tag_title(raw.data(), raw.size());
        if (!tag.empty()) { t.title = tag; t.from_tag = true; }
    };
    auto add_mod = [&](const std::wstring& root, const std::string& key, const std::wstring& name) {
        Track t;
        t.key = key; t.mod = true; t.title = narrow(stem_w(name)); t.order_name = narrow(name);
        std::string why;
        if (!read_mod(root, t, why)) { slog("  music: %s: not added (%s)", narrow(name).c_str(), why.c_str()); ++res.skipped; return; }
        tracks.push_back(std::move(t));
    };
    for (auto& src : sc.sources) {
        const std::wstring e = ext_of(src.name);
        if (!src.dir) {
            if (music_wem::audio_extension(e)) {
                Track t;
                t.key = lower_a(narrow(src.name)); t.file = src.path; file_track(t, src.name);
                tracks.push_back(std::move(t));
            } else if (archive_ext(e)) {
                std::wstring dir;
                if (unpack && unpack(src, dir)) add_mod(dir, "mod:" + lower_a(narrow(src.name)), src.name);
                else { slog("  music: %s: not unpacked, not added", narrow(src.name).c_str()); ++res.skipped; }
            } else if (!image_ext(e)) {
                slog("  music: %s: not a music file (.mp3 .ogg .wav .flac), a folder or a music mod: left out", narrow(src.name).c_str());
            }
            continue;
        }
        // a folder: a music mod when it holds a natives folder, else a series
        bool is_mod = false;
        for (auto& f : list_dir(src.path)) if (f.dir && _wcsicmp(f.name.c_str(), L"natives") == 0) is_mod = true;
        if (is_mod) { add_mod(src.path, "mod:" + lower_a(narrow(src.name)), src.name); continue; }
        const std::string skey = lower_a(narrow(src.name));
        SeriesIn si{ skey, narrow(src.name), L"", 0 };
        std::wstring first_image;
        size_t n = 0;
        for (auto& f : list_dir(src.path)) {
            if (f.dir || hidden_name(f.name)) continue;
            const std::wstring fe = ext_of(f.name);
            if (image_ext(fe)) {
                if (_wcsicmp(stem_w(f.name).c_str(), L"cover") == 0) si.image = src.path + L"\\" + f.name;
                else if (first_image.empty()) first_image = src.path + L"\\" + f.name;
            } else if (music_wem::audio_extension(fe)) {
                Track t;
                t.key = skey + "/" + lower_a(narrow(f.name)); t.file = src.path + L"\\" + f.name; t.series_key = skey; file_track(t, f.name);
                tracks.push_back(std::move(t));
                ++n;
            }
        }
        if (si.image.empty()) si.image = first_image;
        if (!n) { slog("  music: folder %s: no music file (.mp3 .ogg .wav .flac): left out", narrow(src.name).c_str()); continue; }
        series_in[skey] = si;
    }
    // the stage mods' music options: a track each in its stage mod's series (key "stage:<mod name>", no folder of music_mods can be
    // named so); an option seen twice (the same mod in two archives) or a song another option already carries is added once
    std::set<std::string> stage_keys, stage_audio;
    for (auto& ss : sc.stage) {
        std::string mod = lower_a(ss.series);
        for (auto& c : mod) if (c == '/') c = ' ';
        Track t;
        t.series_key = "stage:" + mod;
        t.key = t.series_key + "/" + lower_a(ss.option);
        t.title = ss.title; t.order_name = lower_a(ss.option); t.source = ss.source;
        if (!stage_keys.insert(t.key).second) { slog("  music: stage mod %s: \"%s\" is there twice: added once", ss.source.c_str(), ss.title.c_str()); continue; }
        std::string why;
        if (!read_stage_song(ss, t.carried, why)) {
            slog("  music: stage mod %s: \"%s\" not added (%s)", ss.source.c_str(), ss.title.c_str(), why.c_str());
            ++res.skipped;
            continue;
        }
        t.audio = "wem" + hex16(fnv64(t.carried.data(), t.carried.size())) + "_" + std::to_string(t.carried.size());
        if (!stage_audio.insert(t.audio).second) {
            slog("  music: stage mod %s: \"%s\": the same song as an option already added: added once", ss.source.c_str(), ss.title.c_str());
            continue;
        }
        if (!series_in.count(t.series_key)) series_in[t.series_key] = SeriesIn{ t.series_key, ss.series, ss.picture, 0 };
        tracks.push_back(std::move(t));
    }

    // 2. the game's files (the self-checks: each table must rebuild byte-identical from its parse)
    std::map<std::string, std::vector<uint8_t>> gf;
    std::vector<std::string> need = { CAT, TITLE_MSG, SER_USER, SER_MSG, LOGO_CAT, SCENE,
                                      std::string(LOGO_DIR) + "/texture_l/tex_bgmsr001_iam.tex.241101895",
                                      std::string(LOGO_DIR) + "/texture_s/tex_bgmsr001_s_iam.tex.241101895",
                                      std::string(LOGO_DIR) + "/texture_l/prefab/tex_bgmsr001_iam.pfb.17",
                                      std::string(LOGO_DIR) + "/texture_s/prefab/tex_bgmsr001_s_iam.pfb.17" };
    for (int u = 0; u < 3; ++u) {
        const UsePaths p = paths_of(kTemplateTrack, u);
        for (auto& q : { p.pfb, p.cnt, p.el, p.pac, p.bank }) need.push_back(q);
    }
    for (auto& p : need)
        if (!game_read(game, p, gf[p])) { slog("  music: the game's %s is not readable: no added music (game update?)", p.c_str()); return false; }
    mr::File cat, ser, logo, scene;
    struct Chk { mr::File* f; const char* path; const mr::Schema* s; bool scn; };
    for (auto& c : { Chk{ &cat, CAT, &mr::catalogue_schema(), false }, Chk{ &ser, SER_USER, &mr::series_schema(), false },
                     Chk{ &logo, LOGO_CAT, &mr::logo_schema(), false }, Chk{ &scene, SCENE, &mr::scene_schema(), true } }) {
        if (!c.f->parse(gf[c.path], *c.s, c.scn) || c.f->build() != gf[c.path]) {
            slog("  music: the game's %s is not laid out as expected (%s): no added music (game update?)", c.path,
                 c.f->err.empty() ? "it does not rebuild byte-identical" : c.f->err.c_str());
            return false;
        }
    }

    // 3. the catalogue: the template record, the game's numbers, the game tracks (ids to avoid)
    size_t tpl_rec = 0;
    std::set<uint32_t> game_numbers;
    std::vector<uint32_t> game_tracks;
    for (size_t k = 1; k < cat.inst.size(); ++k) {
        if (cat.types[k] != mr::kCatRecord) continue;
        const uint32_t mid = cat.inst[k][0].u;
        game_numbers.insert(mid);
        if (mid == kTemplateTrack) tpl_rec = k;
        if (cat.inst[k][1].u == 1 && mid / 10000000 == 7) game_tracks.push_back(mid);
    }
    if (!tpl_rec) { slog("  music: the game's catalogue has no track %u (the template): no added music", kTemplateTrack); return false; }
    const auto tg = clk::now();
    const std::set<uint32_t> taken = game_ids(game, game_dir, sc.data_dir, game_tracks);
    slog("  music: %zu ids of %zu game tracks' banks to avoid (%.0f ms)", taken.size(), game_tracks.size(), ms_since(tg));
    std::set<uint32_t> used;
    auto new_id = [&](const std::string& tag) {
        for (int k = 0;; ++k) {
            const uint32_t v = fnv1_32(tag + "#" + std::to_string(k));
            if (v && !taken.count(v) && !used.count(v)) { used.insert(v); return v; }
        }
    };

    // 4. numbers: series and tracks through the registry
    const std::wstring reg_path = sc.data_dir + L"\\registry.json";
    Registry reg = load_registry(reg_path);
    std::set<uint32_t> series_taken;
    for (size_t k = 1; k < ser.inst.size(); ++k) if (ser.types[k] == mr::kSerRecord) series_taken.insert(ser.inst[k][0].u);
    std::stable_sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) { return music_title::natural_less(a.order_name, b.order_name); });
    {
        std::vector<music_numbers::Folder> folders;
        for (auto& [k, s] : series_in) folders.push_back({ s.key, s.name, 0 });
        std::sort(folders.begin(), folders.end(), [](const auto& a, const auto& b) { return music_title::natural_less(a.key, b.key); });
        std::vector<music_numbers::Track> nt;
        for (auto& t : tracks) nt.push_back({ t.key, t.series_key, t.audio, t.title, t.mod, 0, 0 });
        std::vector<std::string> log;
        music_numbers::assign(reg, folders, nt, series_taken, game_numbers, log);
        for (auto& l : log) slog("  music: %s", l.c_str());
        for (auto& f : folders) series_in[f.key].id = f.id;
        for (size_t i = 0; i < tracks.size(); ++i) { tracks[i].id = nt[i].id; tracks[i].series = nt[i].series; }
    }
    tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [](const Track& t) { return !t.id; }), tracks.end());
    {   // each series' order: its file names, numbers compared as numbers (tracks is in that order here)
        std::map<uint32_t, uint32_t> next;
        for (auto& t : tracks) t.order = ++next[t.series];
    }
    std::sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) { return a.id < b.id; });

    // 5. each track: its audio (converted, or from the cache), its three uses' files
    std::vector<mb::Derived> tpl_shape(3);
    std::vector<std::vector<uint8_t>> tpl_bank(3);
    for (int u = 0; u < 3; ++u) {
        tpl_bank[u] = gf[paths_of(kTemplateTrack, u).bank];
        std::string err;
        if (!mb::simplify(tpl_bank[u], tpl_shape[u], &err)) {
            slog("  music: the game's bank of track %u (%s) is not of the expected shape (%s): no added music", kTemplateTrack, kUses[u].name, err.c_str());
            return false;
        }
    }
    struct Row { uint32_t id, series; std::string title; bool battle; uint32_t order; };
    std::vector<Row> rows;
    std::vector<std::pair<int, std::pair<std::string, std::string>>> scene_rows;   // use -> (key, prefab path)
    auto put = [&](const std::string& path, std::vector<uint8_t> data) { w.add_uncompressed(H(path), std::move(data)); ++res.files; };
    auto key9 = [](uint32_t id) { char b[16]; snprintf(b, sizeof b, "%09u", id); return std::string(b); };
    for (auto& t : tracks) {
        const auto tt = clk::now();
        std::vector<uint8_t> wem;
        double dur_ms = 0;
        uint32_t plugin = music_wem::kPluginAdpcm;
        size_t prefetch_bytes = 0;                    // the media's head the bank holds
        if (!t.carried.empty()) {
            // a stage mod's song: its own Wwise Vorbis media as it is (we cannot re-encode it, so its level stays the mod's)
            wem = std::move(t.carried);
            mb::Vorbis v;
            mb::vorbis_layout(wem, v);                // read_stage_song checked it
            dur_ms = double(v.samples) * 1000.0 / v.rate;
            plugin = mb::kPluginVorbis;
            prefetch_bytes = mb::vorbis_prefetch(wem, v, 500.0);
            ++res.carried;
            slog("  music: %u \"%s\" (stage mod %s, place %u): its song carried as it is (Wwise Vorbis, %u Hz, %u channel(s), %.1f s, "
                 "its level not changed), prefetch %zu bytes (%.0f ms)", t.id, t.title.c_str(), t.source.c_str(), t.order, v.rate, v.channels,
                 dur_ms / 1000, prefetch_bytes, ms_since(tt));
        } else if (!t.mod) {
            if (!t.readable) { slog("  music: %s: not readable, left out", narrow(t.file).c_str()); ++res.skipped; continue; }
            // the cache name carries the level the track was brought to: a conversion made before (1.52.2's name, then the
            // unlevelled one) or for another level is converted again, its old file removed
            const std::wstring cache = sc.data_dir + L"\\cache\\a" + widen(t.audio) + kLevelTag + L".adpcm.wem";
            const bool from_cache = read_file(cache, wem) && wem.size() > music_wem::wem_header_size();
            std::string level;
            std::vector<uint8_t> raw;
            if (!from_cache && !read_file(t.file, raw)) { slog("  music: %s: not readable, left out", narrow(t.file).c_str()); ++res.skipped; continue; }
            if (!from_cache) {
                music_wem::Pcm pcm;
                std::string err;
                if (!music_wem::decode(raw.data(), raw.size(), pcm, &err)) { slog("  music: %s: not added (%s)", narrow(t.file).c_str(), err.c_str()); ++res.skipped; continue; }
                if (pcm.frames() < size_t(pcm.rate) * 2) { slog("  music: %s: not added (shorter than 2 s)", narrow(t.file).c_str()); ++res.skipped; continue; }
                music_wem::to_stereo(pcm);
                music_wem::resample(pcm, 48000);
                const music_wem::Norm nm = music_wem::normalize(pcm, music_wem::kThemesLevel);
                char lb[160];
                if (!nm.measured) snprintf(lb, sizeof lb, ", its level not measured (silent): left as it is");
                else snprintf(lb, sizeof lb, ", typical %.1f LUFS (integrated %.1f), %+.1f dB to the SF6 themes' %.1f%s", nm.typical, nm.lufs,
                              nm.gain_db, music_wem::kThemesLevel, nm.capped ? " (raised less: its peak)" : "");
                level = lb;
                wem = music_wem::wem(pcm, music_wem::Codec::Adpcm);
                if (!write_file(cache, wem.data(), wem.size())) slog("  music: WARN: the cache cannot be written (%s)", narrow(cache).c_str());
                // the same audio's older conversions: unlevelled, 1.52.2's name, any other level ("a<audio>.lv*.adpcm.wem")
                std::vector<std::wstring> old = { sc.data_dir + L"\\cache\\a" + widen(t.audio) + L".adpcm.wem",
                                                  sc.data_dir + L"\\cache\\" + widen(t.cache_v1) + L".adpcm.wem" };
                WIN32_FIND_DATAW fd;
                const HANDLE fh = FindFirstFileW((sc.data_dir + L"\\cache\\a" + widen(t.audio) + L".lv*.adpcm.wem").c_str(), &fd);
                if (fh != INVALID_HANDLE_VALUE) {
                    do {
                        const std::wstring p = sc.data_dir + L"\\cache\\" + fd.cFileName;
                        if (_wcsicmp(p.c_str(), cache.c_str()) != 0) old.push_back(p);
                    } while (FindNextFileW(fh, &fd));
                    FindClose(fh);
                }
                for (const std::wstring& o : old) DeleteFileW(o.c_str());
                ++res.converted;
            } else {
                ++res.cached;
            }
            uint32_t data_size;
            memcpy(&data_size, &wem[music_wem::wem_header_size() - 4], 4);
            dur_ms = double(data_size) / (0x24 * 2) * 64 / 48.0;
            const size_t blocks = (24000 + 63) / 64;                                    // 0.5 s of whole ADPCM blocks
            prefetch_bytes = std::min(wem.size(), music_wem::wem_header_size() + size_t(0x24 * 2) * blocks);
            slog("  music: %u \"%s\" (title from %s, place %u): %s, %.1f s of audio, %s%s (%.0f ms)", t.id, t.title.c_str(),
                 t.from_tag ? "the file's tag" : t.prefix_cut ? "the file name, ordering prefix cut" : "the file name", t.order,
                 narrow(t.file.substr(sc.dir.size() + 1)).c_str(), dur_ms / 1000, from_cache ? "from the cache" : "converted to Wwise ADPCM",
                 level.c_str(), ms_since(tt));
        }
        const std::string tid = std::to_string(t.id);
        const uint32_t media_new = new_id("sf6music|" + tid + "|media");
        std::map<uint32_t, uint32_t> media_map;      // a mod's media: one new id each, the same in its three banks
        bool battle = false;
        std::string err;
        std::vector<std::pair<std::string, std::vector<uint8_t>>> out;
        std::vector<std::pair<int, std::pair<std::string, std::string>>> my_rows;
        for (int u = 0; u < 3 && err.empty(); ++u) {
            const int src_use = !t.mod || t.uses[u].present ? u : u == 2 ? 1 : -1;   // a mod without a preview bank: its Music Player one
            if (src_use < 0) continue;                                                 // a mod without a battle bank: no battle use
            std::vector<uint8_t> bank;
            std::vector<std::pair<uint32_t, std::vector<uint8_t>>> media;
            std::map<uint32_t, uint32_t> map;
            const std::string tag = "sf6music|" + tid + "|" + kUses[u].name + "|";
            if (!t.mod) {
                bank = tpl_bank[u];
                mb::Derived d = tpl_shape[u];
                for (uint32_t id : mb::own_ids(bank)) map[id] = id == d.media ? media_new : new_id(tag + std::to_string(id));
                if (mb::renumber(bank, map) < 0) { err = "renumbering"; break; }
                d.intro_track = map[d.intro_track]; d.main_track = map[d.main_track]; d.media = media_new;
                std::vector<uint8_t> prefetch(wem.begin(), wem.begin() + prefetch_bytes);
                if (!mb::retime(bank, d, plugin, prefetch, dur_ms, std::min(kIntroMs, dur_ms / 4), &err)) break;
                media.push_back({ media_new, wem });
            } else {
                const UseData& ud = t.uses[src_use];
                bank = ud.bank;
                std::set<uint32_t> mids;
                for (auto& m : ud.media) mids.insert(m.first);
                for (uint32_t id : mb::own_ids(bank)) if (!mids.count(id)) map[id] = new_id(tag + std::to_string(id));
                for (uint32_t id : mids) {
                    if (!media_map.count(id)) media_map[id] = new_id("sf6music|" + tid + "|media|" + std::to_string(id));
                    map[id] = media_map[id];
                }
                if (mb::renumber(bank, map) < 0 || !mb::sort_media(bank)) { err = "its bank cannot be renumbered"; break; }
                for (auto& m : ud.media) media.push_back({ media_map[m.first], m.second });
            }
            // its event goes in the template's event list
            std::vector<mb::Object> os;
            uint32_t ev = 0;
            int events = 0;
            if (mb::objects(bank, os)) for (auto& o : os) if (o.type == mb::kEvent) { ev = o.id; ++events; }
            if (events != 1) { err = "its bank does not hold exactly one event"; break; }
            const UsePaths tp = paths_of(kTemplateTrack, u), np = paths_of(t.id, u);
            const std::string ts = stem_of(kTemplateTrack, u), ns = stem_of(t.id, u);
            auto renamed = [&](std::vector<uint8_t> d) {                       // the template's stem -> ours (same length), ASCII and UTF-16
                std::vector<uint8_t> a(ts.begin(), ts.end()), b(ns.begin(), ns.end()), a16, b16;
                for (char c : ts) { a16.push_back(uint8_t(c)); a16.push_back(0); }
                for (char c : ns) { b16.push_back(uint8_t(c)); b16.push_back(0); }
                const std::pair<const std::vector<uint8_t>*, const std::vector<uint8_t>*> swaps[2] = { { &a16, &b16 }, { &a, &b } };
                for (auto& [from, to] : swaps)
                    for (auto it = std::search(d.begin(), d.end(), from->begin(), from->end()); it != d.end();
                         it = std::search(it, d.end(), from->begin(), from->end()))
                        it = std::copy(to->begin(), to->end(), it);
                return d;
            };
            std::vector<uint8_t> el = renamed(gf[tp.el]);
            bool patched = false;
            for (size_t i = 0; i + 8 <= el.size() && !patched; ++i)
                if (mb::rd32(el, i) == kTrigger) { mb::wr32(el, i + 4, ev); patched = true; }
            if (!patched) { err = "the game's event list holds no play trigger"; break; }
            std::vector<uint8_t> head, full;
            mb::spck(media, head, full);
            out.push_back({ np.pfb, renamed(gf[tp.pfb]) });
            out.push_back({ np.cnt, renamed(gf[tp.cnt]) });
            out.push_back({ np.el, std::move(el) });
            out.push_back({ np.pac, renamed(gf[tp.pac]) });
            out.push_back({ np.bank, std::move(bank) });
            out.push_back({ np.stub, std::move(head) });
            out.push_back({ np.stream, std::move(full) });
            my_rows.push_back({ u, { key9(t.id), np.prefab_ref } });
            if (u == 0) battle = true;
        }
        if (!err.empty()) {
            slog("  music: %u \"%s\": not added (%s)", t.id, t.title.c_str(), err.c_str());
            ++res.skipped;
            continue;
        }
        for (auto& [p, d] : out) {
            // the streamed package is the same for the three uses of an audio track: stored once
            const std::string src = "music:" + hex16(fnv64(d.data(), d.size())) + ":" + std::to_string(d.size());
            if (d.size() > (1u << 16) && w.add_same_source(H(p), src)) { ++res.files; continue; }
            put(p, std::move(d));
            if (p.find("/streaming/") != std::string::npos) w.note_source(src);
        }
        scene_rows.insert(scene_rows.end(), my_rows.begin(), my_rows.end());
        rows.push_back({ t.id, t.series, t.title, battle, t.order });
        ++res.tracks;
        if (t.mod) slog("  music: %u \"%s\" (title from its modinfo.ini, place %u): a music mod's banks renumbered (%s) (%.0f ms)", t.id, t.title.c_str(), t.order,
                        battle ? "battle, Music Player, preview" : "Music Player, preview", ms_since(tt));
    }

    // 6. numbers without a row in the lists: an alias plays its track (a renamed folder's old copy, a moved track's old number),
    //    a removed track (its file gone) the game's main theme
    std::map<uint32_t, bool> built;   // id -> has its battle use
    for (auto& r : rows) built[r.id] = r.battle;
    for (auto& r : reg.tracks) {
        if (r.present && !r.alias) continue;
        const uint32_t to = r.alias ? music_numbers::plays(reg, r.alias) : 0;
        for (int u = 0; u < 3; ++u) {
            const bool alias_use = to && built.count(to) && (u != 0 || built[to]);
            const uint32_t src = alias_use ? to : kFallbackTrack;
            if (alias_use || game.find(H(paths_of(kFallbackTrack, u).pfb))) scene_rows.push_back({ u, { key9(r.id), paths_of(src, u).prefab_ref } });
        }
        ++res.removed;
        if (to && built.count(to))
            slog("  music: %u \"%s\": an alias, plays %u (a saved Character BGM on it plays that track)", r.id, r.title.c_str(), to);
        else
            slog("  music: %u \"%s\": its file is gone: the number now plays the game's track %u (a saved Character BGM stays valid)", r.id, r.title.c_str(), kFallbackTrack);
    }
    if (rows.empty() && !res.removed) { save_registry(reg_path, reg); slog("  music: nothing to add"); return false; }

    // 7. series in use: rows, names, logos
    std::map<uint32_t, SeriesIn*> by_id;
    for (auto& [k, s] : series_in) if (s.id) by_id[s.id] = &s;
    std::set<uint32_t> used_series;
    for (auto& r : rows) used_series.insert(r.series);
    std::vector<MsgEntry> series_names;
    std::vector<std::pair<uint32_t, std::vector<mr::Value>>> ser_items, logo_items;
    for (uint32_t sid : used_series) {
        SeriesIn& s = *by_id[sid];
        const std::vector<uint8_t> g = guid_bytes("series|" + std::to_string(sid) + "|" + s.key);
        series_names.push_back({ guid_text(g), "BgmSeriesMessage" + std::to_string(sid), s.name, {} });
        ser_items.push_back({ mr::kSerRecord, { mr::U(sid), mr::U(sid), mr::Raw(g) } });
        std::vector<uint8_t> img;
        if (!s.image.empty() && !read_file(s.image, img)) slog("  music: series %s: its picture %s is not readable", s.name.c_str(), narrow(s.image).c_str());
        bool default_logo = img.empty();
        char n3[8];
        snprintf(n3, sizeof n3, "%03u", sid);
        for (int big = 1; big >= 0; --big) {
            const std::string sz = big ? "l" : "s", tag = big ? "" : "_s";
            const std::string tpl = std::string(LOGO_DIR) + "/texture_" + sz + "/tex_bgmsr001" + tag + "_iam.tex.241101895";
            std::vector<uint8_t> tex;
            std::string err;
            if (default_logo || !make_logo(img, gf[tpl], big ? 512 : 256, big ? 33 : 16, tex, err)) {
                if (!default_logo) { slog("  music: series %s: its picture cannot be used (%s): the default logo", s.name.c_str(), err.c_str()); default_logo = true; }
                const std::vector<uint8_t> def(kMusicDefaultLogoJpg, kMusicDefaultLogoJpg + sizeof kMusicDefaultLogoJpg);
                if (!make_logo(def, gf[tpl], big ? 512 : 256, big ? 33 : 16, tex, err)) { slog("  music: the default logo: %s", err.c_str()); return false; }
            }
            put(std::string(LOGO_DIR) + "/texture_" + sz + "/tex_bgmsr" + n3 + tag + "_iam.tex.241101895", std::move(tex));
            std::vector<uint8_t> pfb = gf[std::string(LOGO_DIR) + "/texture_" + sz + "/prefab/tex_bgmsr001" + tag + "_iam.pfb.17"];
            const std::string from = "tex_bgmsr001", to = std::string("tex_bgmsr") + n3;
            for (size_t i = 0; i + from.size() * 2 <= pfb.size(); ++i) {
                bool m = true;
                for (size_t c = 0; c < from.size() && m; ++c) m = pfb[i + 2 * c] == uint8_t(from[c]) && pfb[i + 2 * c + 1] == 0;
                if (m) for (size_t c = 0; c < to.size(); ++c) pfb[i + 2 * c] = uint8_t(to[c]);
            }
            put(std::string(LOGO_DIR) + "/texture_" + sz + "/prefab/tex_bgmsr" + n3 + tag + "_iam.pfb.17", std::move(pfb));
        }
        const size_t k = logo_items.size();
        logo_items.push_back({ mr::kLogoPrefab, { mr::U(0), mr::S(std::string("Product/GUI/data/MusicPlayer_Logo/texture_s/prefab/tex_bgmsr") + n3 + "_s_IAM.pfb") } });
        logo_items.push_back({ mr::kLogoPrefab, { mr::U(0), mr::S(std::string("Product/GUI/data/MusicPlayer_Logo/texture_l/prefab/tex_bgmsr") + n3 + "_IAM.pfb") } });
        logo_items.push_back({ mr::kLogoRow, { mr::U(sid), mr::U(mr::File::kNew + uint32_t(k)), mr::U(mr::File::kNew + uint32_t(k + 1)) } });
        // the picture's path from music_mods (a folder's), else from the game folder (a stage mod's screenshot)
        const std::wstring& base = s.image.compare(0, sc.dir.size() + 1, sc.dir + L"\\") == 0 ? sc.dir : game_dir;
        slog("  music: series %u \"%s\": logo from %s", sid, s.name.c_str(), default_logo ? "the default (Wael3rd)" :
             narrow(s.image.size() > base.size() ? s.image.substr(base.size() + 1) : s.image).c_str());
        ++res.series;
    }
    if (!ser_items.empty()) {
        const auto idx = ser.insert(ser.inst.size() - 1, ser_items);
        for (uint32_t i : idx) ser.inst.back()[0].refs.push_back(i);
        put(SER_USER, ser.build());
        const auto li = logo.insert(logo.inst.size() - 1, logo_items);
        for (size_t k = 2; k < li.size(); k += 3) logo.inst.back()[1].refs.push_back(li[k]);
        put(LOGO_CAT, logo.build());
        std::vector<uint8_t> msg = gf[SER_MSG];
        std::string err;
        if (!add_msg_entries(msg, series_names, &err)) { slog("  music: the series names: %s", err.c_str()); return false; }
        put(SER_MSG, std::move(msg));
    }

    // 8. catalogue rows (sorted after every game row: the Music Player orders by SortId) and the titles
    if (!rows.empty()) {
        const std::vector<mr::Value> tr = cat.inst[tpl_rec];      // copies: the inserts below move the vector
        const mr::Value artist = cat.inst[tr[10].u][0];
        std::vector<MsgEntry> titles;
        for (auto& r : rows) {
            const std::vector<uint8_t> tg2 = guid_bytes("title|" + std::to_string(r.id));
            const std::vector<uint8_t> sg = guid_bytes("series|" + std::to_string(r.series) + "|" + by_id[r.series]->key);
            titles.push_back({ guid_text(tg2), "BgmTitleMessage" + std::to_string(r.id), r.title, {} });
            std::vector<mr::Value> rec = tr;
            rec[0] = mr::U(r.id);
            rec[2] = mr::U(mr::File::kNew + 0);
            rec[3] = mr::U(r.series);
            rec[4] = mr::U(mr::File::kNew + 1);
            rec[6] = mr::U(1000000 + r.series * 1000 + r.order);     // after the game's; in a series, its file name order
            rec[8] = mr::U(mr::File::kNew + 2);
            rec[9] = mr::U(0);                                    // StreamNG: never (the Music Player's only check)
            rec[10] = mr::U(mr::File::kNew + 3);
            rec[11] = mr::U(r.battle ? 1 : 0);
            const auto idx = cat.insert(cat.inst.size() - 1, { { mr::kCatTitle, { mr::Raw(tg2) } }, { mr::kCatSeries, { mr::Raw(sg) } },
                                                               { mr::kCatItem, { mr::Raw({ 1, 0, 0, 0, 1, 0, 0, 0 }) } },
                                                               { mr::kCatArtist, { artist } }, { mr::kCatRecord, rec } });
            cat.inst.back()[0].refs.push_back(idx[4]);
        }
        put(CAT, cat.build());
        std::vector<uint8_t> msg = gf[TITLE_MSG];
        std::string err;
        if (!add_msg_entries(msg, titles, &err)) { slog("  music: the track titles: %s", err.c_str()); return false; }
        put(TITLE_MSG, std::move(msg));
    }

    // 9. the prefab containers (by key text, the number on 9 digits)
    for (auto& [u, kp] : scene_rows) {
        size_t ci = 0;
        for (size_t k = 1; k < scene.inst.size(); ++k)
            if (scene.types[k] == mr::kCmp && scene.inst[k][3].s == kUses[u].container) ci = k;
        if (!ci) { slog("  music: the scene has no %s container: no added music", kUses[u].container); return false; }
        const auto idx = scene.insert(ci, { { mr::kPf, { mr::U(0), mr::S(kp.second) } },
                                            { mr::kDc, { mr::S(kp.first), mr::U(mr::key_hash(kp.first)), mr::U(mr::File::kNew + 0) } } });
        scene.inst[ci + 2][5].refs.push_back(idx[1]);
    }
    put(SCENE, scene.build());

    save_registry(reg_path, reg);
    slog("  music: %zu track(s) added in %zu series, %zu converted, %zu from the cache, %zu stage mods' songs carried as they are, %zu numbers "
         "without a row (aliases, removed files), %zu skipped, %zu files (%.0f ms)",
         res.tracks, res.series, res.converted, res.cached, res.carried, res.removed, res.skipped, res.files, ms_since(t0));
    return true;
}

}  // namespace music_slots
