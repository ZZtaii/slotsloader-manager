#pragma once
// The World Tour master of a fighter dressed in another outfit, an extra one or one of the game's own (docs/MANAGER_CONTRACT.md, "World Tour masters").
// Each master has a prefab of its own, product/model/npc/prefab/npc0 l/npc<fighter>_00.pfb, that names the files of the
// fighter's Outfit 1: its three model parts (00, 01, 02), colours, chains, cloth and joint files. Pointed at an extra
// outfit's files instead, the master alone wears it: Outfit 1 and its replacements stay as they are everywhere else.
// Only names change, each for one of the same length (every costume folder has three digits), so nothing in the file moves
// and no hash is stored anywhere (checked 30 Dec 2026: the same letters put in a match scene give the loader's own scene).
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
inline bool ends(const std::string& s, const char* e) {
    const size_t n = std::strlen(e);
    return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}

struct Result {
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
                  const std::string& from, const std::function<bool(const std::string&)>& there, Result& res) {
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
        if (!n.ok) continue;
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
        } else if (auto it = other.find(n.what); it != other.end()) {
            to = it->second;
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
    return true;
}

} // namespace master_prefab
