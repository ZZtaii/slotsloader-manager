#include "vfx_colour_table.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace vfx_colour {
namespace {

bool num_u(const std::string& s, uint64_t& out, int base = 10) {
    if (s.empty()) return false;
    char* e = nullptr;
    out = std::strtoull(s.c_str(), &e, base);
    return e && *e == 0;
}
bool num_d(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* e = nullptr;
    out = std::strtod(s.c_str(), &e);
    return e && *e == 0;
}
std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

}  // namespace

uint32_t crc32(const uint8_t* data, size_t n) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        made = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

bool parse(const std::string& text, Table& out, std::string* why) {
    out = Table{};
    auto fail = [&](size_t line, const char* what) {
        if (why) { char b[120]; std::snprintf(b, sizeof b, "line %zu: %s", line, what); *why = b; }
        return false;
    };
    std::istringstream in(text);
    std::string line;
    size_t n = 0;
    while (std::getline(in, line)) {
        ++n;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (n == 1) { if (line != "SF6 VFX COLOUR 1") return fail(n, "not a VFX colour table (version 1)"); continue; }
        std::vector<std::string> w;
        { std::istringstream ls(line); std::string x; while (ls >> x) w.push_back(x); }
        if (w.empty()) continue;
        const std::string& k = w[0];
        uint64_t a = 0, b = 0;
        if (k == "fighter") {
            if (w.size() != 2 || !num_u(w[1], a) || a == 0 || a > 999) return fail(n, "fighter");
            out.fighter = int(a);
        } else if (k == "efx" || k == "prov") {
            if (w.size() != 4 || !num_u(w[2], a) || !num_u(w[3], b, 16) || b > 0xFFFFFFFFull) return fail(n, "file");
            if (k == "efx") {
                EfxFile f; f.path = lower(w[1]); f.size = a; f.crc = uint32_t(b);
                out.efx.push_back(std::move(f));
            } else {
                ProvFile f; f.path = lower(w[1]); f.size = a; f.crc = uint32_t(b);
                const size_t s = f.path.find_last_of('/');
                f.short_name = f.path.substr(s == std::string::npos ? 0 : s + 1);
                f.short_name = f.short_name.substr(0, f.short_name.find('.'));
                out.prov.push_back(std::move(f));
            }
        } else if (k == "tex") {
            if (w.size() != 4 || !num_u(w[2], a) || !num_u(w[3], b, 16) || b > 0xFFFFFFFFull) return fail(n, "picture");
            out.tex.push_back(TexFile{ lower(w[1]), a, uint32_t(b) });
        } else if (k == "b" || k == "f") {
            if (out.efx.empty() || w.size() != 7) return fail(n, "colour outside a file");
            Triple t;
            t.kind = k == "f" ? 1 : 0;
            for (int c = 0; c < 3; ++c) {
                uint64_t o = 0;
                if (!num_u(w[1 + c], o) || o + (t.kind ? 4 : 1) > out.efx.back().size) return fail(n, "offset");
                t.off[c] = uint32_t(o);
                if (!num_d(w[4 + c], t.v[c]) || (!t.kind && (t.v[c] < 0 || t.v[c] > 255))) return fail(n, "value");
            }
            out.efx.back().tri.push_back(t);
        } else if (k == "p") {
            if (out.prov.empty() || w.size() != 4 || !num_u(w[1], a) || a >= out.prov.back().size || !num_u(w[2], b, 16) ||
                b > 0xFFFFFFFFull)
                return fail(n, "provider colour");
            out.prov.back().rows.push_back(ProvRow{ uint32_t(a), uint32_t(b), w[3] });
        } else {
            return fail(n, "unknown record");
        }
    }
    if (n == 0) return fail(0, "empty");
    if (!out.fighter) return fail(n, "no fighter");
    return true;
}

bool read(const std::wstring& path, Table& out, std::string* why) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) { if (why) *why = "cannot open"; return false; }
    std::string text;
    char buf[65536];
    for (size_t got; (got = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, got);
    std::fclose(f);
    return parse(text, out, why);
}

bool nudge(const EfxFile& f, std::vector<uint8_t>& data, int page) {
    if (page < 1 || page > 2 || data.size() != f.size || crc32(data.data(), data.size()) != f.crc) return false;
    for (const Triple& t : f.tri)
        for (int c = 0; c < 3; ++c)
            if (t.off[c] + (t.kind ? 4u : 1u) > data.size()) return false;
    for (const Triple& t : f.tri)
        for (int c = 0; c < 3; ++c) {
            if (!t.kind) { data[t.off[c]] = uint8_t(uint8_t(t.v[c]) ^ page); continue; }
            float v;
            std::memcpy(&v, &data[t.off[c]], 4);
            v = float(double(v) + 0.001 * page);      // as the tool's struct.pack("<f", value + 0.001 * page)
            std::memcpy(&data[t.off[c]], &v, 4);
        }
    return true;
}

bool nudge(const ProvFile& f, std::vector<uint8_t>& data, int page) {
    if (page < 1 || page > 2 || data.size() != f.size || crc32(data.data(), data.size()) != f.crc) return false;
    for (const ProvRow& r : f.rows) if (r.off >= data.size()) return false;
    for (const ProvRow& r : f.rows) data[r.off] ^= uint8_t(page);
    return true;
}

std::string slot_rel(int fighter, int page) {
    char b[32];
    std::snprintf(b, sizeof b, "colour/esf%03d/p%d", fighter, page);
    return b;
}

bool parse_slot_rel(const std::string& rel, int& fighter, int& page) {
    if (rel.size() != 16 || rel.compare(0, 10, "colour/esf") != 0 || rel.compare(13, 2, "/p") != 0) return false;
    for (int i = 10; i < 13; ++i) if (rel[i] < '0' || rel[i] > '9') return false;
    if (rel[15] != '1' && rel[15] != '2') return false;
    fighter = std::atoi(rel.substr(10, 3).c_str());
    page = rel[15] - '0';
    return fighter > 0;
}

std::string table_name(int fighter) {
    char b[16];
    std::snprintf(b, sizeof b, "esf%03d.txt", fighter);
    return b;
}

}  // namespace vfx_colour
