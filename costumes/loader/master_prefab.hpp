#pragma once
// The World Tour master of a fighter dressed in another outfit, an extra one or one of the game's own (docs/MANAGER_CONTRACT.md, "World Tour masters").
// Each master has a prefab of its own, product/model/npc/prefab/npc0 l/npc<fighter>_00.pfb, that names the files of the
// fighter's Outfit 1: its three model parts (00, 01, 02), colours, chains, cloth and joint files. Pointed at an extra
// outfit's files instead, the master alone wears it: Outfit 1 and its replacements stay as they are everywhere else.
// Names change for ones of the same length (every costume folder has three digits), so nothing in the file moves
// and no hash is stored anywhere (checked 30 Dec 2026: the same letters put in a match scene give the loader's own scene).
// Two more things a match gives the outfit and the prefab must name as well:
//  - its skeleton. A costume built on another fighter's body (Sakura as Ryu Outfit 1: Juri's) has a scene that starts from that
//    fighter's prefab, which names the skeleton, and names that fighter's joint, muscle and chain files: outfit_of reads them;
//  - its joint files. A match takes a part's from the part's _jcs.user; the ones the scene names itself can be Outfit 1's (Manon's Outfit 3).
// The Havok cloth of a part, which needs an entry of its own in the file: master_rsz.hpp.
// Plain bytes: no REFramework or Windows dependency.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace master_prefab {

struct Ref { std::string text; std::vector<size_t> at; };   // as written, without "@"; the offset of every occurrence

inline std::string lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return s;
}

// Every file of the fighter's model folder the data names ("Product/Model/esf/esf004/..."), each once
inline std::vector<Ref> refs(const std::vector<uint8_t>& d, const std::string& fd) {
    const std::string root = "product/model/esf/" + fd + "/";
    std::vector<Ref> out;
    std::map<std::string, size_t> index;
    for (size_t i = 0; i + 1 < d.size(); i += 2) {
        size_t j = i;
        std::string s;
        while (j + 1 < d.size() && d[j + 1] == 0 && d[j] >= 0x20 && d[j] < 0x7f) { s += (char)d[j]; j += 2; }
        if (s.empty()) continue;
        const size_t lead = s.find_first_not_of("@ ");
        if (lead != std::string::npos) {
            const std::string t = s.substr(lead), low = lower(t);
            if (low.compare(0, root.size(), root) == 0) {
                auto it = index.find(low);
                if (it == index.end()) { it = index.emplace(low, out.size()).first; out.push_back({t, {}}); }
                out[it->second].at.push_back(i + 2 * lead);
            }
        }
        i = j;
    }
    return out;
}

// A path below the fighter's model folder, taken apart: "001/01/esf004_001_01_v00.mdf2" -> folder 001, part 01, what
// "01_v00.mdf2" (the name without the fighter and the costume)
struct Named { std::string folder, part, what, prefix, name; bool ok = false; };
inline Named take_apart(const std::string& text, const std::string& fd) {
    const std::string low = lower(text), root = "product/model/esf/" + fd + "/";
    const auto digits = [&](size_t a, size_t n) {
        if (a + n > low.size()) return false;
        for (size_t i = a; i < a + n; i++) if (low[i] < '0' || low[i] > '9') return false;
        return true;
    };
    Named r;
    if (low.compare(0, root.size(), root) != 0) return r;
    size_t p = root.size();
    if (!digits(p, 3) || p + 3 >= low.size() || low[p + 3] != '/') return r;
    r.folder = low.substr(p, 3);
    p += 4;
    if (digits(p, 2) && p + 2 < low.size() && low[p + 2] == '/') { r.part = low.substr(p, 2); p += 3; }
    r.name = low.substr(p);
    if (r.name.empty() || r.name.find('/') != std::string::npos) return r;
    size_t q = p;
    if (low.compare(q, 13, "pubbuttleset_") == 0) q += 13;
    if (low.compare(q, fd.size() + 1, fd + "_") == 0) {
        q += fd.size() + 1;
        if (digits(q, 3) && q + 3 < low.size() && low[q + 3] == '_') q += 4;
    }
    r.what = low.substr(q);
    r.ok = true;
    return r;
}
// The fighter a name of the model folder is for: "product/model/esf/esf016/..." -> "esf016"; "" for another name
inline std::string fighter_of(const std::string& text) {
    const std::string low = lower(text), root = "product/model/esf/esf";
    if (low.compare(0, root.size(), root) != 0 || low.size() < root.size() + 4 || low[root.size() + 3] != '/') return "";
    for (size_t i = 0; i < 3; i++) if (low[root.size() + i] < '0' || low[root.size() + i] > '9') return "";
    return low.substr(root.size() - 3, 6);
}
inline bool ends(const std::string& s, const char* e) {
    const size_t n = std::strlen(e);
    return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}

// Every "Product/..." name in the data, as written without "@"
inline std::vector<std::string> names(const std::vector<uint8_t>& d) {
    std::vector<std::string> out;
    for (size_t i = 0; i + 1 < d.size(); i += 2) {
        size_t j = i;
        std::string s;
        while (j + 1 < d.size() && d[j + 1] == 0 && d[j] >= 0x20 && d[j] < 0x7f) { s += (char)d[j]; j += 2; }
        if (s.empty()) continue;
        const size_t lead = s.find_first_not_of("@ ");
        if (lead != std::string::npos && lower(s.substr(lead, 8)) == "product/") out.push_back(s.substr(lead));
        i = j;
    }
    return out;
}

// What a match gives the outfit besides the files its scene names itself
struct Outfit {
    std::string skeleton, face_start;                 // of the fighter prefab its scene starts from (".fbxskel", "FCE_Init.motbank")
    std::map<std::string, std::string> joints;        // what ("01_drv_rpy.jcns") -> file, from the parts' _jcs.user files
    std::map<std::string, std::string> borrowed;      // what -> file of another fighter, or named as one, the scene names (never a model part)
    struct Part { std::string chain, havok; std::vector<std::string> joints; };
    std::map<std::string, Part> parts;                // part ("01") -> its _havok.user and the files its _jcs.user names; only parts the scene has
    std::set<std::string> done;                       // names (lower case) already right in the prefab: dress leaves them
};
// The parts of a match scene (app.battle.assets.FighterVisualHolder.PartsHolder): the part of the mesh's folder -> the four user
// files after its mesh and its material: joints, chain, ambient occlusion, Havok cloth ("" for none)
inline std::map<std::string, std::vector<std::string>> parts_of(const std::vector<uint8_t>& d) {
    std::map<std::string, std::vector<std::string>> out;
    const auto u32 = [&](size_t p) { uint32_t v = 0; if (p + 4 <= d.size()) std::memcpy(&v, &d[p], 4); return v; };
    const auto u64 = [&](size_t p) { uint64_t v = 0; if (p + 8 <= d.size()) std::memcpy(&v, &d[p], 8); return v; };
    if (d.size() < 112 || std::memcmp(d.data(), "SCN\0", 4) != 0) return out;
    const uint64_t R = u64(56);
    if (R > d.size() - 48 || std::memcmp(&d[(size_t)R], "RSZ\0", 4) != 0) return out;
    const size_t Z = (size_t)R;
    const uint64_t users = u32(Z + 16), at = u64(Z + 40), data = u64(Z + 32);
    if (users > d.size() / 16 || at > d.size() || data > d.size()) return out;
    std::map<uint32_t, std::string> user;
    for (uint64_t i = 0; i < users; i++) {
        const size_t e = Z + (size_t)(at + 16 * i);
        const uint64_t so = u64(e + 8);
        if (so > d.size()) return out;
        std::string s;
        for (size_t k = Z + (size_t)so; k + 1 < d.size() && (d[k] || d[k + 1]); k += 2) s += (char)d[k];
        user[u32(e)] = s;
    }
    const auto text = [&](size_t& p, std::string& s) {   // a string field; p goes behind it
        p = (p + 3) & ~size_t(3);
        const uint32_t n = u32(p);
        s.clear();
        if (p + 4 > d.size() || n > 400 || (d.size() - p - 4) / 2 < n) return false;
        for (uint32_t i = 0; i < n; i++) { if (d[p + 5 + 2 * i]) return false; if (d[p + 4 + 2 * i]) s += (char)d[p + 4 + 2 * i]; }
        p += 4 + 2 * (size_t)n;
        return true;
    };
    for (size_t p = (Z + (size_t)data + 3) & ~size_t(3); p + 4 < d.size(); p += 4) {
        const uint32_t n = u32(p);
        if (n < 20 || n > 400) continue;
        size_t q = p;
        std::string mesh, material;
        if (!text(q, mesh) || !ends(lower(mesh), ".mesh") || !text(q, material) || !ends(lower(material), ".mdf2")) continue;
        q = (q + 3) & ~size_t(3);
        std::vector<std::string> f;
        for (size_t i = 0; i < 4 && q + 16 <= d.size(); i++) {
            const uint32_t id = u32(q + 4 * i);
            const auto u = user.find(id);
            if (id && u == user.end()) break;
            f.push_back(id ? u->second.substr(u->second.find_first_not_of("@ ")) : std::string());
        }
        const std::string m = mesh.substr(mesh.find_first_not_of("@ "));
        const Named w = take_apart(m, fighter_of(m));
        if (f.size() == 4 && w.ok && !w.part.empty()) out.emplace(w.part, f);
    }
    return out;
}
// read_ref: the bytes of a file by its name ("Product/..."), empty when there is none
inline Outfit outfit_of(const std::vector<uint8_t>& scene, const std::string& fd, const std::function<std::vector<uint8_t>(const std::string&)>& read_ref) {
    Outfit o;
    for (auto& t : names(scene)) {
        const std::string low = lower(t);
        // "product/charparam/esf/esf016/prefab/esf016v00.pfb"
        if (low.compare(0, 25, "product/charparam/esf/esf") == 0 && low.size() == 49 && low.compare(28, 11, "/prefab/esf") == 0 && ends(low, ".pfb") && low[42] == 'v') {
            if (o.skeleton.empty()) for (auto& p : names(read_ref(t))) {
                const std::string l = lower(p);
                if (o.skeleton.empty() && ends(l, ".fbxskel")) o.skeleton = p;
                if (o.face_start.empty() && ends(l, "/fce_init.motbank")) o.face_start = p;
            }
            continue;
        }
        const std::string who = fighter_of(t);
        if (who.empty()) continue;
        const Named n = take_apart(t, who);
        if (!n.ok) continue;
        if (ends(n.name, "_jcs.user")) {
            for (auto& j : names(read_ref(t))) {
                const std::string jw = fighter_of(j);
                if (jw.empty() || !ends(lower(j), ".jcns")) continue;
                if (const Named jn = take_apart(j, jw); jn.ok) o.joints.emplace(jn.what, j);
            }
        }
        // (a swap can keep the other fighter's file names in this one's folder: "esf010/001/esf028_003_01_chain.user")
        std::string what = n.what;
        const auto digit = [&](size_t i) { return what[i] >= '0' && what[i] <= '9'; };
        const bool renamed = what.size() > 11 && what[6] == '_' && digit(7) && digit(8) && digit(9) && what[10] == '_';
        if (renamed) what = what.substr(11);
        if ((who != fd || renamed) && !ends(n.name, ".mesh") && !ends(n.name, ".mdf2")) o.borrowed.emplace(what, t);
    }
    for (auto& [part, f] : parts_of(scene)) {
        Outfit::Part p;
        p.chain = f[1];
        p.havok = f[3];
        if (!f[0].empty()) for (auto& j : names(read_ref(f[0])))
            if (ends(lower(j), ".jcns") && std::none_of(p.joints.begin(), p.joints.end(), [&](auto& x) { return lower(x) == lower(j); })) p.joints.push_back(j);
        o.parts.emplace(part, std::move(p));
    }
    return o;
}

// Puts `to` wherever the data names `was`, both of one length. How many names were changed.
inline size_t rename(std::vector<uint8_t>& d, const std::string& was, const std::string& to) {
    if (was.empty() || was.size() != to.size() || lower(was) == lower(to)) return 0;
    const std::string low = lower(was);
    size_t n = 0;
    for (size_t i = 0; i + 2 * was.size() <= d.size(); i += 2) {
        size_t k = 0;
        while (k < low.size() && !d[i + 2 * k + 1] && lower(std::string(1, (char)d[i + 2 * k]))[0] == low[k]) k++;
        if (k < low.size()) continue;
        for (k = 0; k < to.size(); k++) d[i + 2 * k] = (uint8_t)to[k];
        n++;
    }
    return n;
}

struct Result {
    std::string skeleton;                     // another fighter's skeleton the master stands on now
    size_t parts = 0, files = 0;              // model parts and other files that are the outfit's now
    std::vector<std::string> kept;            // left as they are: Outfit 1's (nothing of the outfit answers to them)
    std::vector<std::string> too_long;        // the outfit's name has another length: left as it is
    std::vector<std::pair<std::string, std::string>> copies;   // a file (first) to be there under a second name too, one that fits
};

// A name as long as `was` for a file of the part `what` in `folder` that the game does not have: "" when there is none.
// Luke's master names "esf002_000_02.mdf2" where every other outfit's file is "esf002_002_02_v00.mdf2".
inline std::string fitting(const std::string& was, const std::string& fd, const std::string& folder, const std::function<bool(const std::string&)>& there) {
    const std::string root = "Product/Model/esf/" + fd + "/", low = lower(was), old = take_apart(was, fd).folder;
    if (old.empty()) return "";
    std::string s = root + folder + was.substr(root.size() + 3);
    if (const size_t at = low.rfind("_" + old + "_"); at != std::string::npos) s.replace(at + 1, 3, folder);
    const size_t dot = s.rfind('.');
    if (dot == std::string::npos || dot < root.size() + 8) return "";
    for (const char* c = " zyxw"; *c; c++) {
        if (*c != ' ') s[dot - 1] = *c;
        if (!there(s)) return s;
    }
    return "";
}

// Names the outfit's files in the master's prefab. scene: the outfit's own match scene, which names what it wears. folder:
// its costume folder, from: the folder of the outfit it is made from (the same for one of the game's own). there: whether a file ("Product/Model/...") exists.
// False (data untouched) when no model part could be given: then the master would stay in Outfit 1 anyway.
inline bool dress(std::vector<uint8_t>& prefab, const std::vector<uint8_t>& scene, const std::string& fd, const std::string& folder,
                  const std::string& from, const std::function<bool(const std::string&)>& there, Result& res, const Outfit& outfit = {}) {
    std::map<std::string, std::string> mesh, material, other;   // part -> mesh, part -> material file, what -> file
    for (auto& r : refs(scene, fd)) {
        const Named n = take_apart(r.text, fd);
        if (!n.ok) continue;
        if (!n.part.empty() && ends(n.name, ".mesh")) mesh.emplace(n.part, r.text);
        else if (!n.part.empty() && ends(n.name, ".mdf2")) material.emplace(n.part, r.text);
        else other.emplace(n.what, r.text);
    }
    std::vector<std::pair<const Ref*, std::string>> todo;
    const auto names = refs(prefab, fd);
    const std::string root = "Product/Model/esf/" + fd + "/";
    std::set<std::string> parts;
    for (auto& r : names) {
        const Named n = take_apart(r.text, fd);
        if (!n.ok || outfit.done.count(lower(r.text))) continue;
        std::string to;
        const bool is_mesh = !n.part.empty() && ends(n.name, ".mesh"), is_mat = !n.part.empty() && ends(n.name, ".mdf2");
        if (is_mesh || is_mat) {
            // A part this outfit does not have (its hair is in its head's mesh): the head's files stand in, drawn twice at the
            // same place, so that Outfit 1's part does not show
            std::string part = n.part;
            if (!mesh.count(part) || !material.count(part)) {
                part.clear();
                for (auto& [p, m] : mesh) if (material.count(p) && p != "10") { part = p; break; }
            }
            if (!part.empty()) { to = is_mesh ? mesh[part] : material[part]; parts.insert(n.part); }
        } else if (auto j = outfit.joints.find(n.what); j != outfit.joints.end() && there(j->second)) {
            to = j->second;
        } else if (auto it = other.find(n.what); it != other.end()) {
            to = it->second;
        } else if (auto b = outfit.borrowed.find(n.what); b != outfit.borrowed.end() && there(b->second)) {
            to = b->second;
        } else {
            // A file the match scene names through another one (joint files): the outfit's own of that name, else the one of the
            // outfit it is made from
            const std::string dir = n.part.empty() ? std::string() : n.part + "/";
            std::vector<std::pair<std::string, std::string>> dirs{{folder, folder}, {folder, from}, {from, from}};
            // ... else the one of the outfit whose model this part is (Rashid's DriveTech wears his Outfit 3's hair)
            if (auto m = mesh.find(n.part); m != mesh.end())
                if (const Named o = take_apart(m->second, fd); o.ok) dirs.push_back({o.folder, o.folder});
            for (auto& [f, c] : dirs) {
                const std::string p = root + f + "/" + dir + fd + "_" + c + "_" + n.what;
                if (there(p)) { to = p; break; }
            }
            // ... in the costume folder itself (Luke's Outfit 3 to 5 keep their chains there): under a second name, one that fits
            if (to.empty() && !dir.empty())
                for (auto& [f, c] : dirs) {
                    const std::string at = root + f + "/" + fd + "_" + c + "_" + n.what, p = root + f + "/" + dir + fd + "_" + c + "_" + n.what;
                    if (p.size() == r.text.size() && there(at)) { res.copies.push_back({at, p}); to = p; break; }
                }
        }
        if (to.empty()) { res.kept.push_back(r.text); continue; }
        // A match names "PubButtleSet_esf004_003_01_drv_RPY.jcns" where the game's master names the file without that word, for Outfit 1
        // too: the outfit's own of that kind, where it has one
        if (const size_t pub = lower(to).find("/pubbuttleset_"); to.size() != r.text.size() && pub != std::string::npos) {
            const std::string plain = to.substr(0, pub + 1) + to.substr(pub + 14);
            if (plain.size() == r.text.size() && there(plain)) to = plain;
        }
        // (Luke's materials, and the joint files an outfit has for matches only)
        const auto taken = [&](const std::string& p) {
            return there(p) || std::any_of(res.copies.begin(), res.copies.end(), [&](auto& c) { return lower(c.second) == lower(p); });
        };
        if (to.size() != r.text.size())
            if (const std::string f = fitting(r.text, fd, take_apart(to, fd).folder, taken); f.size() == r.text.size()) { res.copies.push_back({to, f}); to = f; }
        if (lower(to) == lower(r.text)) continue;
        if (to.size() != r.text.size()) { res.too_long.push_back(to); if (is_mesh || is_mat) parts.erase(n.part); continue; }
        if (!is_mesh && !is_mat) res.files++;
        todo.push_back({&r, to});
    }
    // A mesh and its material file change together or not at all
    for (auto it = todo.begin(); it != todo.end(); ) {
        const Named n = take_apart(it->first->text, fd);
        const bool model = !n.part.empty() && (ends(n.name, ".mesh") || ends(n.name, ".mdf2"));
        it = model && !parts.count(n.part) ? todo.erase(it) : it + 1;
    }
    res.parts = parts.size();
    if (parts.empty()) { res.copies.clear(); return false; }
    for (auto& [r, to] : todo)
        for (const size_t at : r->at)
            for (size_t i = 0; i < to.size(); i++) { prefab[at + 2 * i] = (uint8_t)to[i]; prefab[at + 2 * i + 1] = 0; }
    // The skeleton the outfit is built on, with the face's first pose, which stands on it too
    if (!outfit.skeleton.empty())
        for (auto& t : master_prefab::names(prefab)) if (ends(lower(t), ".fbxskel") && there(outfit.skeleton) && rename(prefab, t, outfit.skeleton)) {
            res.skeleton = outfit.skeleton;
            if (!outfit.face_start.empty() && there(outfit.face_start))
                for (auto& f : master_prefab::names(prefab)) if (ends(lower(f), "/fce_init.motbank")) { rename(prefab, f, outfit.face_start); break; }
            break;
        }
    return true;
}

} // namespace master_prefab
