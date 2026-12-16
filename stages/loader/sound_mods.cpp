#include "sound_mods.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "music_wem.hpp"
#include "title_audio.hpp"

namespace sound_mods {
namespace {

namespace ww = title_slots::wwise;

std::string norm(const std::string& p) {
    std::string s = p;
    for (auto& c : s) {
        if (c == '\\') c = '/';
        else if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return s;
}

std::string file_of(const std::string& p) {
    const size_t s = p.find_last_of('/');
    return s == std::string::npos ? p : p.substr(s + 1);
}

void put32(std::vector<uint8_t>& o, uint32_t v) { for (int k = 0; k < 4; ++k) o.push_back(uint8_t(v >> (8 * k))); }

// A media's bytes by id (DIDX against DATA), in the bank's order
struct Lines { std::vector<ww::Media> media; std::vector<std::pair<size_t, size_t>> at; };   // at: (offset in the bank, size)
bool lines_of(const std::vector<uint8_t>& b, Lines& out) {
    std::vector<ww::Chunk> cs;
    if (!ww::chunks(b, cs) || !ww::media_of(b, out.media)) return false;
    const ww::Chunk* idx = ww::chunk(cs, "DIDX");
    const ww::Chunk* data = ww::chunk(cs, "DATA");
    for (size_t k = 0; k < out.media.size(); ++k)
        out.at.push_back({ data->data + ww::rd32(b, idx->data + k * 12 + 4), out.media[k].size });
    return true;
}

// A Wwise PCM media (fmt 0xFFFE of 0x18 bytes or 0x0001, 16-bit) to samples; false for anything else
bool wwise_pcm(const uint8_t* w, size_t n, music_wem::Pcm& p) {
    size_t at = 0;
    uint32_t len = 0;
    if (!ww::wem_fmt(w, n, at, len) || len < 16) return false;
    uint16_t tag, ch, bits;
    uint32_t rate;
    memcpy(&tag, w + at, 2); memcpy(&ch, w + at + 2, 2); memcpy(&rate, w + at + 4, 4); memcpy(&bits, w + at + 14, 2);
    if ((tag != 0xFFFE && tag != 0x0001) || bits != 16 || !ch || !rate) return false;
    for (size_t i = 12; i + 8 <= n;) {
        uint32_t len2;
        memcpy(&len2, w + i + 4, 4);
        if (!memcmp(w + i, "data", 4)) {
            const size_t bytes = std::min<size_t>(len2, n - i - 8);
            p = music_wem::Pcm{};
            p.rate = rate;
            p.channels = ch;
            p.s.resize(bytes / 2 / ch * ch);
            memcpy(p.s.data(), w + i + 8, p.s.size() * 2);
            return !p.s.empty();
        }
        if (len2 > n - i - 8) return false;
        i += 8 + len2 + (len2 & 1);
    }
    return false;
}

// Mixed down to `channels` (1 or 2) when it has more: stereo first (title_audio's mix), then the two sides' mean
void fit_channels(music_wem::Pcm& p, uint32_t channels) {
    if (channels < 1 || p.channels <= channels) return;
    if (p.channels > 2) title_audio::downmix_stereo(p);
    if (channels == 1 && p.channels == 2) {
        std::vector<int16_t> m(p.frames());
        for (size_t f = 0; f < m.size(); ++f) m[f] = int16_t((int(p.s[2 * f]) + int(p.s[2 * f + 1])) / 2);
        p.s = std::move(m);
        p.channels = 1;
    }
}

}  // namespace

bool is_sound_path(const std::string& natives_path) {
    const std::string p = norm(natives_path);
    return p.rfind("natives/stm/product/sound/", 0) == 0 || p.rfind("natives/stm/streaming/product/sound/", 0) == 0;
}

bool bank_name(const std::string& path, BankName& out) {
    out = BankName{};
    const std::string f = file_of(norm(path));
    const size_t dot = f.find(".sbnk.");
    if (dot == std::string::npos || dot == 0) return false;
    const std::string base = f.substr(0, dot);
    if (base.size() > 3 && base.compare(base.size() - 3, 3, "_es") == 0) {
        out.event = true;
        out.group = base.substr(0, base.size() - 3);
    } else {
        const size_t m = base.rfind("_m_");
        if (m == std::string::npos || m == 0 || m + 3 >= base.size()) return false;
        out.media = true;
        out.group = base.substr(0, m);
        out.lang = base.substr(m + 3);
    }
    if (out.group.size() >= 6 && out.group.compare(0, 3, "esf") == 0 && isdigit((unsigned char)out.group[3]) &&
        isdigit((unsigned char)out.group[4]) && isdigit((unsigned char)out.group[5]))
        out.fighter = atoi(out.group.substr(3, 3).c_str());
    return true;
}

std::string event_bank_of(const std::string& media_bank_path) {
    BankName b;
    if (!bank_name(media_bank_path, b) || !b.media) return {};
    const std::string p = norm(media_bank_path);
    const size_t slash = p.find_last_of('/');
    const std::string dir = slash == std::string::npos ? std::string() : p.substr(0, slash + 1);
    const std::string f = file_of(p);
    return dir + b.group + "_es" + f.substr(f.find(".sbnk."));
}

int fighter_of(const std::string& path) {
    const std::string f = file_of(norm(path));
    for (size_t i = f.find("esf"); i != std::string::npos; i = f.find("esf", i + 1))
        if (i + 6 <= f.size() && isdigit((unsigned char)f[i + 3]) && isdigit((unsigned char)f[i + 4]) && isdigit((unsigned char)f[i + 5]) &&
            (i == 0 || !isalnum((unsigned char)f[i - 1])))
            return atoi(f.substr(i + 3, 3).c_str());
    return -1;
}

bool is_voice_bank(const BankName& bn) {
    if (bn.fighter < 0 || bn.group.size() < 8) return false;
    return bn.group.compare(6, 2, "_v") == 0 && (bn.group.size() == 8 || bn.group[8] == '_');
}

std::string private_voice_path(const std::string& key, const std::string& path) {
    const std::string root = "natives/stm/", p = norm(path);
    return root + "_voiceslots/" + key + "/" + (p.compare(0, root.size(), root) == 0 ? p.substr(root.size()) : p);
}

std::string voice_key(const std::string& rel, int fighter) {
    uint64_t h = 0xcbf29ce484222325ull;                     // FNV-1a 64
    for (char c : norm(rel) + "|" + std::to_string(fighter)) { h ^= static_cast<uint8_t>(c); h *= 0x100000001b3ull; }
    char buf[16];
    snprintf(buf, sizeof buf, "v%012llx", static_cast<unsigned long long>(h & 0xFFFFFFFFFFFFull));
    return buf;
}

std::string slots_text(const std::vector<VoiceSlot>& slots) {
    std::string out;
    for (auto& s : slots) {
        std::string name = s.name;
        for (auto& c : name) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        out += s.key + "\t" + std::to_string(s.fighter) + "\t" + s.lang + "\t" + name + "\n";
    }
    return out;
}

std::vector<std::string> parse_keys(const char* text) {
    std::vector<std::string> out;
    if (!text) return out;
    std::string k;
    for (const char* p = text;; ++p) {
        if (*p == ',' || *p == 0) {
            if (!k.empty()) out.push_back(k);
            k.clear();
            if (!*p) break;
        } else if (*p != ' ' && *p != '\t' && *p != '"') {
            k += static_cast<char>(tolower(static_cast<unsigned char>(*p)));
        }
    }
    return out;
}

std::vector<std::pair<uint64_t, uint64_t>> serve(const std::vector<VoiceSlot>& slots, const std::vector<std::string>& keys,
                                                 std::vector<std::string>* what) {
    std::map<int, const VoiceSlot*> chosen;                 // fighter -> its slot (the last key named of that fighter)
    for (auto& k : keys)
        for (auto& s : slots)
            if (s.key == k) { chosen[s.fighter] = &s; break; }
    std::vector<std::pair<uint64_t, uint64_t>> out;
    for (auto& [fighter, s] : chosen) {
        out.insert(out.end(), s->files.begin(), s->files.end());
        if (what) what->push_back("\"" + s->name + "\" for fighter " + std::to_string(fighter) + " (" + std::to_string(s->files.size()) + " file(s))");
    }
    return out;
}

Merged merge(const std::vector<uint8_t>& game_bank, const std::vector<uint8_t>& mod_bank, const std::vector<uint8_t>& event_bank) {
    Merged r;
    char b[320];
    std::vector<ww::Chunk> gcs, mcs, ecs;
    Lines g, m;
    if (!ww::chunks(mod_bank, mcs) || !lines_of(mod_bank, m)) { r.why = "not a Wwise media bank"; return r; }
    if (!ww::chunks(game_bank, gcs) || !lines_of(game_bank, g)) { r.why = "the game's bank of that path is not a media bank"; return r; }
    const uint32_t gv = ww::bank_version(game_bank, gcs), mv = ww::bank_version(mod_bank, mcs);
    const uint32_t gid = ww::rd32(game_bank, gcs[0].data + 4), mid = ww::rd32(mod_bank, mcs[0].data + 4);
    if (gv != mv || gid != mid) {
        snprintf(b, sizeof(b), "made for another version of the game (bank version %u, id %08x; the game's: version %u, id %08x)", mv, mid, gv, gid);
        r.why = b;
        return r;
    }
    std::vector<ww::Sound> sounds;
    if (!ww::chunks(event_bank, ecs) || !ww::layout_known(ww::bank_version(event_bank, ecs)) || !ww::sounds_of(event_bank, sounds)) {
        r.why = "the game's event bank of its lines cannot be read";
        return r;
    }
    r.game_media = g.media.size();
    r.mod_media = m.media.size();
    std::map<uint32_t, size_t> mod_at;                 // media id -> index in the mod's bank (a repeated id: the last)
    for (size_t k = 0; k < m.media.size(); ++k) mod_at[m.media[k].id] = k;
    std::map<uint32_t, bool> in_game;
    for (auto& x : g.media) in_game[x.id] = true;
    for (auto& [id, k] : mod_at) if (!in_game.count(id)) ++r.unused;

    auto say = [&](const char* line) { if (r.info.size() < 12) r.info.push_back(line); };
    std::vector<uint8_t> nd, ni;
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> patch;   // media id -> (codec, size) its sounds must declare
    for (size_t k = 0; k < g.media.size(); ++k) {
        const ww::Media& gm = g.media[k];
        const uint8_t* game_bytes = game_bank.data() + g.at[k].first;
        std::vector<uint8_t> line(game_bytes, game_bytes + gm.size);
        auto it = mod_at.find(gm.id);
        if (it != mod_at.end()) {
            const ww::Media& mm = m.media[it->second];
            const uint8_t* w = mod_bank.data() + m.at[it->second].first;
            uint32_t declared = 0, declared_size = 0;
            bool played = false, streamed = false;
            for (auto& s : sounds)
                if (s.media == gm.id) { played = true; declared = s.plugin; declared_size = s.size; streamed |= s.stream != 0; }
            const std::string plain = title_audio::plain_audio_kind(w, mm.size);
            music_wem::Pcm pcm;
            if (!played) {                             // no sound of this event bank plays it: the mod's bytes, nothing to patch
                line.assign(w, w + mm.size);
                ++r.as_is;
            } else if (streamed) {
                ++r.kept_streamed;
                snprintf(b, sizeof(b), "media %u: played streamed: the game's own kept", gm.id);
                say(b);
            } else if (plain.empty() && mm.codec != 0 && mm.codec == declared) {
                line.assign(w, w + mm.size);
                if (mm.size != declared_size) { patch[gm.id] = { declared, mm.size }; ++r.resized; }
                else ++r.as_is;
            } else if (plain.empty() && mm.codec == ww::kAdpcm) {
                line.assign(w, w + mm.size);
                patch[gm.id] = { ww::kAdpcm, mm.size };
                ++r.adpcm;
            } else if ((!plain.empty() && title_audio::decode(w, mm.size, pcm, nullptr)) || (plain.empty() && wwise_pcm(w, mm.size, pcm))) {
                const uint32_t ch0 = pcm.channels;
                fit_channels(pcm, gm.channels == 1 || gm.channels == 2 ? gm.channels : 2);
                line = music_wem::wem(pcm, music_wem::Codec::Adpcm);
                patch[gm.id] = { music_wem::kPluginAdpcm, uint32_t(line.size()) };
                ++r.converted;
                r.converted_from += mm.size;
                r.converted_to += line.size();
                if (r.converted <= 2) {
                    snprintf(b, sizeof(b), "media %u: %s %u ch %u Hz %.2f s -> ADPCM %u ch, %u -> %zu bytes", gm.id,
                             plain.empty() ? "Wwise PCM" : plain.c_str(), ch0, pcm.rate, pcm.rate ? double(pcm.frames()) / pcm.rate : 0.0,
                             pcm.channels, mm.size, line.size());
                    say(b);
                }
            } else {
                ++r.kept_unknown;
                snprintf(b, sizeof(b), "media %u: %s (fmt 0x%x) where the game plays %s: the game's own kept", gm.id,
                         plain.empty() ? ww::codec_name(mm.codec).c_str() : plain.c_str(), mm.format, ww::codec_name(declared).c_str());
                say(b);
            }
        }
        while (nd.size() % 16) nd.push_back(0);
        put32(ni, gm.id);
        put32(ni, uint32_t(nd.size()));
        put32(ni, uint32_t(line.size()));
        nd.insert(nd.end(), line.begin(), line.end());
    }
    // the game's bank again: its chunks in its order, DIDX in the game's order with the new offsets and sizes, DATA 16-aligned
    for (auto& c : gcs) {
        const std::vector<uint8_t>* body = c.tag == "DIDX" ? &ni : c.tag == "DATA" ? &nd : nullptr;
        r.bank.insert(r.bank.end(), c.tag.begin(), c.tag.end());
        if (body) { put32(r.bank, uint32_t(body->size())); r.bank.insert(r.bank.end(), body->begin(), body->end()); }
        else { put32(r.bank, uint32_t(c.size)); r.bank.insert(r.bank.end(), game_bank.begin() + c.data, game_bank.begin() + c.data + c.size); }
    }
    for (auto& s : sounds) {
        auto p = patch.find(s.media);
        if (p != patch.end() && (s.plugin != p->second.first || s.size != p->second.second))
            r.patches.push_back({ 0, s.at, p->second.first, p->second.second });
    }
    if (r.as_is + r.resized + r.adpcm + r.converted == 0) {
        r.why = r.kept_streamed + r.kept_unknown ? "none of its lines can be played by the game" : "none of its lines is one of the game's";
        r.bank.clear();
        r.patches.clear();
        return r;
    }
    r.ok = true;
    return r;
}

}  // namespace sound_mods
