#include "vfx_mods.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>

namespace vfx_mods {
namespace {

constexpr const char* kStm = "natives/stm/";
constexpr const char* kVfx = "natives/stm/product/vfx/";
constexpr const char* kFgm = "natives/stm/product/vfx/character/fgm/";
constexpr const char* kRefHead = "product/";
constexpr const char* kRefVfx = "product/vfx/";
constexpr const char* kRefCmn = "product/vfx/character/cmn/";
constexpr size_t kKeyLen = 13;                                  // "x" + 12 hex digits
constexpr size_t kSlotHead = 10 + kKeyLen + 1;                  // "_vfxslots/" + key + "/" = 24: a root takes 24 + code + "/"

// The roots with a name of their own (the others: their whole folder, a code made from it)
struct Fixed { const char* root; const char* code; };
const Fixed kFixed[] = {
    { "product/vfx/character/fgm/", "c" },                     // 26 = 24 + 1 + 1
    { "product/vfx/character/cmn/", "m" },
    { "product/vfx/resource/texture/", "rtex" },               // 29
    { "product/vfx/resource/material/", "rmatl" },             // 30
    { "product/vfx/resource/mesh/", "h" },                     // 26
};

std::string norm(const std::string& p) {
    std::string s = p;
    for (auto& c : s) {
        if (c == '\\') c = '/';
        else if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return s;
}

bool starts(const std::string& s, const char* t) {
    const size_t n = strlen(t);
    return s.size() >= n && s.compare(0, n, t) == 0;
}

bool ends_with(const std::string& s, const char* t) {
    const size_t n = strlen(t);
    return s.size() >= n && s.compare(s.size() - n, n, t) == 0;
}

// The extension of a reference's file name ("tex" for ".../a.tex"), lower case; "" without one
std::string ext_of(const std::string& ref) {
    const size_t s = ref.rfind('/'), d = ref.rfind('.');
    if (d == std::string::npos || (s != std::string::npos && d < s)) return "";
    return norm(ref.substr(d + 1));
}

// `pat` (lower case ASCII) in UTF-16LE at data[i], case-insensitive
bool at16(const std::vector<uint8_t>& d, size_t i, const char* pat) {
    const size_t n = strlen(pat);
    if (i + n * 2 > d.size()) return false;
    for (size_t j = 0; j < n; ++j) {
        const uint8_t c = d[i + 2 * j];
        if (d[i + 2 * j + 1] != 0 || (c >= 'A' && c <= 'Z' ? c + 32 : c) != static_cast<uint8_t>(pat[j])) return false;
    }
    return true;
}

void put16(std::vector<uint8_t>& d, size_t at, const std::string& s) {
    for (size_t j = 0; j < s.size(); ++j) { d[at + 2 * j] = uint8_t(s[j]); d[at + 2 * j + 1] = 0; }
}

uint64_t fnv(const std::string& s, uint64_t h = 0xcbf29ce484222325ull) {
    for (char c : s) { h ^= static_cast<uint8_t>(c); h *= 0x100000001b3ull; }
    return h;
}

// A folder's code of `len` base-36 digits: the same for the same folder (lower case), never one of the fixed roots' codes
std::string folder_code(const std::string& folder, size_t len) {
    static const char kDigits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    for (int salt = 0;; ++salt) {
        std::string code;
        uint64_t h = fnv(folder + "#" + std::to_string(salt));
        for (size_t i = 0; i < len; ++i) {
            if (i && i % 12 == 0) h = fnv(std::to_string(i), h);
            code += kDigits[h % 36];
            h /= 36;
        }
        bool fixed = false;
        for (const Fixed& f : kFixed) fixed = fixed || code == f.code;
        if (!fixed) return code;
    }
}

uint32_t rd32(const std::vector<uint8_t>& d, size_t o) { uint32_t v = 0; if (o + 4 <= d.size()) memcpy(&v, &d[o], 4); return v; }
uint64_t rd64(const std::vector<uint8_t>& d, size_t o) { uint64_t v = 0; if (o + 8 <= d.size()) memcpy(&v, &d[o], 8); return v; }

bool resource_ref(const std::string& ref) {                     // the kinds an effect names outside its folder
    const std::string e = ext_of(ref);
    return e == "tex" || e == "mdf2" || e == "mesh" || e == "uvs" || e == "ucurve";
}

}  // namespace

bool is_vfx_path(const std::string& natives_path) { return starts(norm(natives_path), kVfx); }

bool is_resource_path(const std::string& natives_path) {
    const std::string r = ref_of(natives_path);
    return starts(r, kRefHead) && !starts(r, kRefVfx) && resource_ref(r);
}

int fighter_folder(const std::string& natives_path) {
    const std::string n = norm(natives_path);
    if (!starts(n, kVfx)) return -1;
    if (!starts(n, kFgm)) return 0;
    const std::string r = n.substr(strlen(kFgm));               // esf028/...
    if (r.size() < 7 || r.compare(0, 3, "esf") != 0 || !isdigit((unsigned char)r[3]) || !isdigit((unsigned char)r[4]) ||
        !isdigit((unsigned char)r[5]) || r[6] != '/')
        return 0;
    return atoi(r.substr(3, 3).c_str());
}

std::string esf_name(int fighter) {
    char b[16];
    snprintf(b, sizeof b, "esf%03d", fighter);
    return b;
}

std::string vfx_key(const std::string& rel, int fighter) {
    const uint64_t h = fnv(norm(rel) + "|" + std::to_string(fighter));   // FNV-1a 64 (sound_mods::voice_key's method, another letter)
    char buf[16];
    snprintf(buf, sizeof buf, "x%012llx", static_cast<unsigned long long>(h & 0xFFFFFFFFFFFFull));
    return buf;
}

std::string ref_of(const std::string& natives_path, std::string* version) {
    const std::string n = norm(natives_path);
    if (!starts(n, kStm)) return "";
    const std::string rest = n.substr(strlen(kStm));
    const size_t d = rest.rfind('.'), s = rest.rfind('/');
    if (d == std::string::npos || (s != std::string::npos && d < s) || d + 1 >= rest.size()) return "";
    const std::string v = rest.substr(d + 1);
    for (char c : v) if (!isdigit((unsigned char)c)) return "";
    if (version) *version = v;
    return rest.substr(0, d);
}

std::string game_version(const std::string& ref) {
    static const std::pair<const char*, const char*> kV[] = {
        { "efx", "3474371" }, { "pfb", "17" }, { "user", "2" }, { "tex", "241101895" }, { "mdf2", "31" }, { "uvs", "7" },
        { "mesh", "230110883" }, { "ucurve", "53" }, { "scn", "20" },
    };
    const std::string e = ext_of(ref);
    for (auto& [x, v] : kV) if (e == x) return v;
    return "";
}

std::string natives_of(const std::string& ref, const std::string& version) { return kStm + norm(ref) + "." + version; }

bool private_ref(const std::string& ref, const std::string& key, std::string& out) {
    if (key.size() != kKeyLen) return false;
    const std::string l = norm(ref);
    if (!starts(l, kRefHead)) return false;
    size_t root = 0;
    std::string code;
    for (const Fixed& f : kFixed)
        if (starts(l, f.root)) { root = strlen(f.root); code = f.code; break; }
    if (!root) {
        const size_t s = l.rfind('/');
        root = s + 1;
        if (root < kSlotHead + 2) return false;                 // no room for a code of one digit and its "/"
        code = folder_code(l.substr(0, root), root - kSlotHead - 1);
    }
    out = "_vfxslots/" + key + "/" + code + "/" + ref.substr(root);
    return out.size() == ref.size();
}

std::vector<Ref> refs_in(const std::vector<uint8_t>& d) {
    std::vector<Ref> out;
    const size_t head = strlen(kRefHead) * 2;
    for (size_t i = 0; i + head <= d.size(); ++i) {
        if ((d[i] | 0x20) != 'p' || d[i + 1] != 0 || !at16(d, i, kRefHead)) continue;
        std::string t;
        size_t j = i;
        for (; j + 1 < d.size(); j += 2) {
            const uint8_t c = d[j];
            if (d[j + 1] != 0 || c <= 0x20 || c >= 0x7f) break;
            t += char(c);
        }
        const std::string l = norm(t);
        if (starts(l, kRefVfx) || resource_ref(l)) out.push_back({ i, std::move(t) });
        i = j - 1;
    }
    return out;
}

size_t rewrite_refs(std::vector<uint8_t>& data, const std::set<std::string>& priv, const std::string& key) {
    size_t n = 0;
    for (const Ref& r : refs_in(data)) {
        std::string p;
        if (!priv.count(norm(r.text)) || !private_ref(r.text, key, p)) continue;
        put16(data, r.at, p);
        ++n;
    }
    return n;
}

uint32_t type_hash(const std::string& s) {
    const uint32_t c1 = 0xcc9e2d51, c2 = 0x1b873593;
    uint32_t h = 0xFFFFFFFFu;
    const size_t n = s.size(), blocks = n / 4;
    auto rotl = [](uint32_t x, int r) { return (x << r) | (x >> (32 - r)); };
    for (size_t i = 0; i < blocks; ++i) {
        uint32_t k;
        memcpy(&k, s.data() + i * 4, 4);
        k *= c1; k = rotl(k, 15); k *= c2;
        h ^= k; h = rotl(h, 13); h = h * 5 + 0xe6546b64;
    }
    uint32_t k = 0;
    const size_t tail = blocks * 4;
    switch (n & 3) {
        case 3: k ^= uint32_t(uint8_t(s[tail + 2])) << 16; [[fallthrough]];
        case 2: k ^= uint32_t(uint8_t(s[tail + 1])) << 8; [[fallthrough]];
        case 1: k ^= uint32_t(uint8_t(s[tail])); k *= c1; k = rotl(k, 15); k *= c2; h ^= k;
    }
    h ^= uint32_t(n);
    h ^= h >> 16; h *= 0x85ebca6b; h ^= h >> 13; h *= 0xc2b2ae35; h ^= h >> 16;
    return h;
}

std::string rsz_shape(const std::vector<uint8_t>& d) {
    if (d.size() < 48 || memcmp(d.data(), "USR\0", 4) != 0) return "";
    const uint64_t rsz = rd64(d, 32);                           // USR dataOffset: the RSZ block
    if (rsz + 48 > d.size() || memcmp(&d[rsz], "RSZ\0", 4) != 0) return "";
    const uint32_t count = rd32(d, rsz + 12);                   // instanceCount (index 0 = null)
    const uint64_t infos = rsz + rd64(d, rsz + 24);             // instanceOffset: (type hash, crc) per instance
    if (count == 0 || count > 1000000 || infos + uint64_t(count) * 8 > d.size()) return "";
    std::map<uint32_t, uint32_t> by;
    for (uint32_t i = 0; i < count; ++i)
        if (const uint32_t h = rd32(d, infos + size_t(i) * 8)) ++by[h];
    std::string out;
    char b[32];
    for (auto& [h, n] : by) {
        snprintf(b, sizeof b, "%s%08x:%u", out.empty() ? "" : ",", h, n);
        out += b;
    }
    return out;
}

const char* kind_name(int k) {
    static const char* kN[] = { "fighter efx", "fighter prefab", "fighter container", "other efx", "other prefab", "other container",
                                "texture", "material", "mesh", "uv sequence", "curve", "other" };
    return k >= 0 && k < kKinds ? kN[k] : "?";
}

Kind kind_of(const std::string& ref) {
    const std::string e = ext_of(ref);
    const bool fighter = fighter_folder(kStm + norm(ref)) > 0;
    if (e == "efx") return fighter ? kFighterEfx : kOtherEfx;
    if (e == "pfb") return fighter ? kFighterPrefab : kOtherPrefab;
    if (e == "user") return fighter ? kFighterContainer : kOtherContainer;
    if (e == "tex") return kTexture;
    if (e == "mdf2") return kMaterial;
    if (e == "mesh") return kMesh;
    if (e == "uvs") return kUvs;
    if (e == "ucurve") return kCurve;
    return kOther;
}

ModIndex index_mod(const std::map<std::string, std::vector<uint8_t>>& mod, const ReadFn& game) {
    ModIndex x;
    for (auto& [path, bytes] : mod) {
        if (!is_vfx_path(path) && !is_resource_path(path)) continue;
        ModFile f;
        f.ref = ref_of(path, &f.version);
        if (f.ref.empty()) continue;
        f.data = &bytes;
        f.kind = kind_of(f.ref);
        f.folder = fighter_folder(path);
        const std::string gv = game_version(f.ref);
        std::vector<uint8_t> g;
        if (!gv.empty() && gv != f.version) f.state = kOtherVersion;
        else if (!game(natives_of(f.ref, f.version), g)) f.state = kAdded;
        else f.state = g == bytes ? kIdentical : kChanged;
        if (f.state == kChanged || f.state == kAdded) x.used[f.ref] = x.files.size();
        x.files.push_back(std::move(f));
    }
    return x;
}

namespace {
bool has_scene(int fighter, const ReadFn& game) {
    const std::string esf = esf_name(fighter);
    char b[160];
    std::vector<uint8_t> d;
    for (const char kind : { 'v', 'a' })
        for (int n = 0; n < 100; ++n) {
            snprintf(b, sizeof b, "natives/stm/product/charparam/esf/%s/%s%c%02d.scn.20", esf.c_str(), esf.c_str(), kind, n);
            if (game(b, d)) return true;
        }
    return false;
}
}  // namespace

std::vector<int> slot_fighters(const ModIndex& mod, const ReadFn& game) {
    std::set<int> folders;
    bool any = false;                                           // a file of the VFX folder: resources alone make no slot
    for (auto& [ref, i] : mod.used) {
        any = any || mod.files[i].folder >= 0;
        if (mod.files[i].folder > 0) folders.insert(mod.files[i].folder);
    }
    std::vector<int> out;
    for (int f : folders) if (has_scene(f, game)) out.push_back(f);
    if (out.empty() && any) out.push_back(0);
    return out;
}

Chain build_chain(const std::string& key, int fighter, const ModIndex& mod, const ReadFn& game, const ReadHashFn& game_hash,
                  GameCache* cache) {
    GameCache local;
    GameCache& gc = cache ? *cache : local;
    Chain c;
    // the slot's own files: its fighter's folder and every folder that is no fighter's (a common slot: all); the others are used
    // where the chain reaches them (an aura naming another fighter's prefab) but counted in their own slot
    auto own = [&](const ModFile& f) { return fighter <= 0 || f.folder == fighter || f.folder <= 0; };

    // 1. the mod's files
    bool need_mat = false;                                      // materials / UV sequences name textures and master materials
    for (const ModFile& f : mod.files) {
        if (!own(f)) continue;
        KindCount& k = c.kinds[f.kind];
        switch (f.state) {
            case kChanged: ++k.changed; break;
            case kAdded: ++k.added; break;
            case kIdentical: ++k.identical; break;
            case kOtherVersion:
                ++k.other_version;
                c.skipped.push_back(f.ref + "." + f.version + ": the game reads this kind at version " + game_version(f.ref) + ": left out");
                break;
        }
    }
    for (auto& [ref, i] : mod.used) need_mat = need_mat || mod.files[i].kind == kTexture || mod.files[i].kind == kOther;
    if (mod.used.empty()) { c.why = "no VFX file differs from the game's"; return c; }

    // 2. the game's files, read once a pass: exists, references (the kinds that name files), a container
    auto namer = [&](Kind k) {
        switch (k) {
            case kFighterEfx: case kFighterPrefab: case kFighterContainer: case kOtherEfx: case kOtherPrefab: case kOtherContainer: return true;
            case kMaterial: case kUvs: return need_mat;
            default: return false;
        }
    };
    char cbuf[16];
    snprintf(cbuf, sizeof cbuf, "%08x:", type_hash("app.vfx.VfxDataContainer"));
    const std::string container_mark = cbuf;
    auto refs_of = [](const std::vector<uint8_t>& d) {
        std::vector<std::string> out;
        std::set<std::string> seen;
        for (const Ref& r : refs_in(d)) {
            std::string l = norm(r.text);
            if (seen.insert(l).second) out.push_back(std::move(l));
        }
        return out;
    };
    auto game_file = [&](const std::string& l) -> const GameCache::File& {
        auto it = gc.files.find(l);
        if (it != gc.files.end()) return it->second;
        GameCache::File f;
        std::vector<uint8_t> d;
        const std::string v = game_version(l);
        if (!v.empty() && game(natives_of(l, v), d)) {
            ++gc.reads;
            f.exists = true;
            f.refs = refs_of(d);
            if (ends_with(l, ".user")) {
                const std::string sh = rsz_shape(d);
                f.container = sh.rfind(container_mark, 0) == 0 || sh.find("," + container_mark) != std::string::npos;
            }
        }
        return gc.files.emplace(l, std::move(f)).first->second;
    };

    // 3. the roots: the containers the fighter's costume scenes name, then the common ones (the common fighter scene's)
    auto roots_of = [&](int who) -> const std::vector<std::pair<std::string, std::string>>& {
        auto it = gc.roots.find(who);
        if (it != gc.roots.end()) return it->second;
        std::vector<std::pair<std::string, std::string>> r;
        std::set<std::string> seen;
        size_t scenes = 0;
        auto take = [&](const std::vector<uint8_t>& scn) {
            ++scenes;
            for (const Ref& x : refs_in(scn)) {
                const std::string l = norm(x.text);
                if (!ends_with(l, ".user") || !seen.insert(l).second) continue;
                if (game_file(l).container) r.push_back({ l, x.text });
            }
        };
        std::vector<uint8_t> scn;
        if (who > 0) {
            const std::string esf = esf_name(who);
            char b[160];
            for (const char kind : { 'v', 'a' })
                for (int n = 0; n < 100; ++n) {
                    snprintf(b, sizeof b, "natives/stm/product/charparam/esf/%s/%s%c%02d.scn.20", esf.c_str(), esf.c_str(), kind, n);
                    if (game(b, scn)) take(scn);
                }
        } else if (game_hash && game_hash(kCommonSceneHash, scn)) {
            take(scn);
        }
        gc.scenes[who] = scenes;
        return gc.roots.emplace(who, std::move(r)).first->second;
    };
    // a fighter slot: its fighter's containers; a common slot: every fighter's (a fighter's prefabs name common effects:
    // the Drive effects character/cmn/effecteditor/efd_10_drive_* are named by ~30 fighters' prefabs, scan 18/12)
    if (fighter == 0 && !gc.fighters_known) {           // each fighter's first costume scene: all 35 have a v00 (18/12)
        gc.fighters_known = true;
        std::vector<uint8_t> d;
        for (int f = 1; f < 1000; ++f) {
            const std::string e = esf_name(f);
            if (game("natives/stm/product/charparam/esf/" + e + "/" + e + "v00.scn.20", d)) gc.fighters.push_back(f);
        }
    }
    std::vector<std::pair<std::string, std::string>> roots;
    for (const int f : fighter > 0 ? std::vector<int>{ fighter } : gc.fighters) {
        for (auto& r : roots_of(f)) roots.push_back(r);
        c.scenes += gc.scenes[f];
    }
    c.roots = roots.size();
    const auto& common = roots_of(0);
    if (!gc.scenes[0]) c.skipped.push_back("the game's common fighter scene (pak hash AF520A9DD59892F3) is not found: no common container");
    c.roots_common = common.size();
    for (auto& r : common) roots.push_back(r);
    if (roots.empty()) { c.why = fighter > 0 ? "no costume scene of " + esf_name(fighter) + " names a container" : "no container"; return c; }

    // 4. the chain: what the roots reach, the mod's bytes where it has the file, else the game's
    struct Node { const ModFile* mf = nullptr; const std::vector<std::string>* refs = nullptr; std::vector<std::string> own; };
    std::unordered_map<std::string, Node> reached;
    std::deque<std::string> todo;
    auto visit = [&](const std::string& l) {
        if (reached.count(l)) return;
        auto u = mod.used.find(l);
        if (u != mod.used.end()) {
            Node n;
            n.mf = &mod.files[u->second];
            n.own = refs_of(*n.mf->data);
            reached.emplace(l, std::move(n));
            todo.push_back(l);
            return;
        }
        if (!namer(kind_of(l))) return;
        const GameCache::File& g = game_file(l);
        if (!g.exists) return;
        Node n;
        n.refs = &g.refs;
        reached.emplace(l, std::move(n));
        todo.push_back(l);
    };
    auto refs_at = [](const Node& n) -> const std::vector<std::string>& { return n.mf ? n.own : *n.refs; };
    for (auto& r : roots) visit(r.first);
    while (!todo.empty()) {
        const std::string cur = todo.front();
        todo.pop_front();
        const std::vector<std::string>& rs = refs_at(reached.at(cur));
        for (const std::string& r : rs) visit(r);
    }
    c.reached = reached.size();

    // 5. the private files: the mod's, then what names a private file, to the end
    std::unordered_map<std::string, std::vector<std::string>> namers;
    for (auto& [l, n] : reached)
        for (const std::string& r : refs_at(n))
            if (reached.count(r)) namers[r].push_back(l);
    std::set<std::string> priv;
    std::deque<std::string> q;
    std::string tmp;
    auto make_private = [&](const std::string& l) {
        if (priv.count(l)) return;
        if (!private_ref(l, key, tmp)) {
            ++c.no_private_form;
            c.skipped.push_back(l + ": its folder is too short for a private path: stays the game's");
            return;
        }
        priv.insert(l);
        q.push_back(l);
    };
    for (auto& [l, n] : reached) if (n.mf) make_private(l);
    while (!q.empty()) {
        const std::string cur = q.front();
        q.pop_front();
        auto it = namers.find(cur);
        if (it == namers.end()) continue;
        for (const std::string& nm : it->second)
            if (!mod.common_stays || nm.compare(0, strlen(kRefCmn), kRefCmn) != 0) make_private(nm);
    }
    {   // two private files at one path (two folders whose codes meet): the second stays the game's (never seen; said)
        std::map<std::string, std::string> at;
        for (auto it = priv.begin(); it != priv.end();) {
            private_ref(*it, key, tmp);
            auto [pos, fresh] = at.emplace(norm(tmp), *it);
            if (!fresh) {
                c.skipped.push_back(*it + ": its private path is " + pos->second + "'s: stays the game's");
                it = priv.erase(it);
            } else {
                ++it;
            }
        }
    }

    // 6. the copies
    std::map<std::string, size_t> copy_of;                      // ref -> c.files index
    for (const std::string& l : priv) {
        const Node& n = reached.at(l);
        std::vector<uint8_t> bytes;
        std::string version;
        if (n.mf) {
            bytes = *n.mf->data;
            version = n.mf->version;
        } else {
            version = game_version(l);
            if (!game(natives_of(l, version), bytes)) continue;
        }
        rewrite_refs(bytes, priv, key);
        private_ref(l, key, tmp);
        const Kind k = kind_of(l);
        if (n.mf) {
            c.served.insert(l);
            if (own(*n.mf)) ++c.kinds[k].served;
        } else {
            ++c.kinds[k].game;
        }
        for (const Ref& r : refs_in(bytes)) c.left += priv.count(norm(r.text));
        copy_of[l] = c.files.size();
        c.files.push_back({ natives_of(tmp, version), std::move(bytes) });
    }
    for (auto& f : c.files) c.bytes += f.second.size();
    for (auto& [l, written] : roots) {
        auto it = copy_of.find(l);
        if (it == copy_of.end()) continue;
        std::string p;
        private_ref(written, key, p);
        c.containers.push_back(p + "=" + written);
        std::vector<uint8_t> g;                                 // the game's container: what the Color Mod measures its census against
        game(natives_of(l, game_version(l)), g);
        c.shapes.push_back(rsz_shape(c.files[it->second].second) + "=" + rsz_shape(g));
        if (reached.at(l).mf) ++c.containers_mod;
    }

    // 7. the mod's files of the slot that nothing reached names
    for (const ModFile& f : mod.files) {
        if ((f.state != kChanged && f.state != kAdded) || !own(f) || reached.count(f.ref)) continue;
        c.skipped.push_back(f.ref + "." + f.version + ": " + (f.state == kChanged ? "changed " : "new ") + kind_name(f.kind) +
                            ", no file the slot's containers reach names it: left out");
    }
    if (c.containers.empty()) { c.why = "no container of the slot reaches a file of the mod: nothing to serve"; return c; }
    c.ok = true;
    return c;
}

std::string slots_text(const std::vector<Slot>& slots) {
    std::string out;
    auto clean = [](std::string s) { for (auto& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; };
    auto join = [&](const std::vector<std::string>& v) {
        std::string s;
        for (auto& x : v) s += (s.empty() ? "" : ";") + clean(x);
        return s;
    };
    for (auto& s : slots)
        out += s.key + "\t" + std::to_string(s.fighter) + "\t" + clean(s.name) + "\t" + join(s.containers) + "\t" + join(s.shapes) + "\n";
    return out;
}

std::string container_pak_path(const std::string& entry) {
    const size_t eq = entry.find('=');
    return kStm + norm(entry.substr(0, eq)) + ".2";
}

}  // namespace vfx_mods
