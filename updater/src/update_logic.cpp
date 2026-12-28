// SF6 Mod Suite updater: the pure part (update_logic.hpp).
#include "update_logic.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <set>

#include "nlohmann/json.hpp"

namespace sf6up {

using json = nlohmann::json;

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string asset_family(const std::string& asset) {
    if (asset.size() < 5 || lower(asset.substr(asset.size() - 4)) != ".zip") return "";
    std::string stem = asset.substr(0, asset.size() - 4);
    const size_t us = stem.find_last_of('_');
    if (us != std::string::npos && us > 0) {
        size_t v = us + 1;
        if (v < stem.size() && (stem[v] == 'v' || stem[v] == 'V')) ++v;
        if (v < stem.size() && std::isdigit((unsigned char)stem[v])) stem.resize(us);   // "_1.2.3", "_v1.2.3": the version
    }
    return lower(stem);
}

// ---- versions ----------------------------------------------------------------------------------------------------------------------
std::optional<Version> parse_version(const std::string& s) {
    if (s.empty() || s.size() > 32) return std::nullopt;
    Version v;
    size_t i = 0;
    while (true) {
        size_t start = i;
        uint64_t x = 0;
        while (i < s.size() && std::isdigit((unsigned char)s[i])) {
            x = x * 10 + (uint64_t)(s[i] - '0');
            if (++i - start > 6) return std::nullopt;
        }
        if (i == start) return std::nullopt;
        v.n.push_back((uint32_t)x);
        if (v.n.size() > 4) return std::nullopt;
        if (i == s.size()) break;
        if (s[i] == '.') { ++i; continue; }
        if (s[i] == '-') {
            v.pre = s.substr(i + 1);
            if (v.pre.empty()) return std::nullopt;
            for (char c : v.pre)
                if (!std::isalnum((unsigned char)c) && c != '.') return std::nullopt;
            break;
        }
        return std::nullopt;
    }
    return v;
}

std::optional<int> compare_versions(const std::string& a, const std::string& b) {
    auto va = parse_version(a), vb = parse_version(b);
    if (!va || !vb) return std::nullopt;
    const size_t n = std::max(va->n.size(), vb->n.size());
    for (size_t i = 0; i < n; ++i) {
        const uint32_t x = i < va->n.size() ? va->n[i] : 0, y = i < vb->n.size() ? vb->n[i] : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    if (va->pre == vb->pre) return 0;
    if (va->pre.empty()) return 1;           // a release after its pre-releases
    if (vb->pre.empty()) return -1;
    return va->pre < vb->pre ? -1 : 1;
}

bool newer(const std::string& a, const std::string& b) {
    auto c = compare_versions(a, b);
    return c && *c > 0;
}

// ---- the packages ------------------------------------------------------------------------------------------------------------------
const std::vector<KnownPackage>& known_packages() {
    static const std::vector<KnownPackage> k = {
        { "slots_loader", "SF6 Slots Loader", "reframework/plugins/SF6_CostumeSlotsNative.dll" },
        { "color_mod", "SF6 Color Mod", "reframework/plugins/SF6_ColorModNative.dll" },
        { "native_core", "SF6 Native Core", "reframework/plugins/sf6core_native.dll" },
        { "recording_manager", "SF6 Recording Manager", "reframework/plugins/SF6_CRSMNative.dll" },
        { "profile_mod", "SF6 Profile Mod", "reframework/plugins/profile_mod.dll" },
        { "custom_combos", "SF6 Custom Combos", "reframework/plugins/SF6_CustomCombos.dll" },   // 1.37.0: updaters before it skip it
        { "training_lab", "SF6 Training Lab", "reframework/plugins/SF6_TrainingLab.dll" },      // 1.52.0 (updater 9): updaters before it skip it
    };
    return k;
}

const KnownPackage* find_known(const std::string& id) {
    for (auto& k : known_packages())
        if (id == k.id) return &k;
    return nullptr;
}

bool is_sha256_hex(const std::string& s) {
    if (s.size() != 64) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

namespace {

// The deepest nesting of a JSON text (strings skipped), so that a hostile one is refused before it is parsed
int json_depth(const std::string& t) {
    int depth = 0, best = 0;
    bool in_str = false, esc = false;
    for (char c : t) {
        if (in_str) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') in_str = false;
            continue;
        }
        if (c == '"') in_str = true;
        else if (c == '[' || c == '{') best = std::max(best, ++depth);
        else if (c == ']' || c == '}') --depth;
    }
    return best;
}

bool asset_name_ok(const std::string& a) {
    if (a.size() < 5 || a.size() > 100 || lower(a.substr(a.size() - 4)) != ".zip") return false;
    if (!std::isalnum((unsigned char)a[0])) return false;
    for (char c : a)
        if (!std::isalnum((unsigned char)c) && c != '_' && c != '.' && c != '-') return false;
    return a.find("..") == std::string::npos;
}

// A tool's program: a bare .exe name (letters, digits, _ - .), nothing that is a path
bool tool_file_ok(const std::string& f) {
    if (f.size() < 5 || f.size() > 64 || lower(f.substr(f.size() - 4)) != ".exe") return false;
    if (!std::isalnum((unsigned char)f[0])) return false;
    for (char c : f)
        if (!std::isalnum((unsigned char)c) && c != '_' && c != '.' && c != '-') return false;
    return f.find("..") == std::string::npos;
}

bool str_field(const json& o, const char* k, std::string* out, size_t max) {
    auto it = o.find(k);
    if (it == o.end() || !it->is_string()) return false;
    *out = it->get<std::string>();
    return !out->empty() && out->size() <= max;
}

}  // namespace

bool parse_manifest(const std::string& text, Manifest* out, std::string* why) {
    auto fail = [&](const std::string& w) { if (why) *why = w; return false; };
    if (text.size() > kManifestMaxBytes) return fail("manifest too large");
    if (json_depth(text) > 8) return fail("manifest nested too deep");
    json j;
    try {
        j = json::parse(text);
    } catch (...) {
        return fail("manifest is not JSON");
    }
    if (!j.is_object()) return fail("manifest is not an object");
    Manifest m;
    if (!str_field(j, "format", &m.format, 64) || m.format != kManifestFormat) return fail("unknown manifest format");
    if (!str_field(j, "suite", &m.suite, 32) || !parse_version(m.suite)) return fail("no suite version");
    if (!str_field(j, "tag", &m.tag, 33) || m.tag != "v" + m.suite) return fail("tag is not v<suite>");
    auto pk = j.find("packages");
    if (pk == j.end() || !pk->is_array()) return fail("no packages");
    if (pk->size() > kMaxPackages) return fail("too many packages");
    std::set<std::string> ids, assets;
    for (const json& p : *pk) {
        if (!p.is_object()) return fail("a package is not an object");
        ManifestPackage mp;
        if (!str_field(p, "id", &mp.id, 40)) return fail("a package has no id");
        if (!ids.insert(mp.id).second) return fail("package " + mp.id + " twice");
        const KnownPackage* k = find_known(mp.id);
        if (!k) {
            for (char c : mp.id)
                if (!std::isalnum((unsigned char)c) && c != '_') return fail("a package id is not a name");
            m.skipped.push_back(mp.id);
            continue;
        }
        if (!str_field(p, "name", &mp.name, 80)) return fail(mp.id + ": no name");
        if (!str_field(p, "version", &mp.version, 32) || !parse_version(mp.version)) return fail(mp.id + ": no version");
        if (!str_field(p, "asset", &mp.asset, 100) || !asset_name_ok(mp.asset)) return fail(mp.id + ": the asset is not a zip name");
        if (!assets.insert(lower(mp.asset)).second) return fail(mp.id + ": its asset twice");
        if (!str_field(p, "sha256", &mp.sha256, 64) || !is_sha256_hex(mp.sha256)) return fail(mp.id + ": no sha256");
        if (!str_field(p, "proof", &mp.proof, 200) || mp.proof != k->proof) return fail(mp.id + ": its proof file is not " + k->proof);
        auto sz = p.find("size");
        if (sz == p.end() || !sz->is_number_integer()) return fail(mp.id + ": no size");
        mp.size = sz->get<int64_t>();
        if (mp.size <= 0 || mp.size > kAssetMaxBytes) return fail(mp.id + ": size out of range");
        // the optional keys of updater 10: each one on its own, the manifest stays good
        if (auto on = p.find("offer_new"); on != p.end()) {
            if (on->is_boolean()) mp.offer_new = on->get<bool>();
            else m.package_notes.push_back(mp.id + ": \"offer_new\" is not true or false: read as false");
        }
        if (auto rq = p.find("requires"); rq != p.end()) {
            if (!rq->is_object() || rq->size() > kMaxRequires) {
                mp.requires_bad = "\"requires\" is not an object of " + std::to_string(kMaxRequires) + " entries at most";
            } else {
                for (auto it = rq->begin(); it != rq->end() && mp.requires_bad.empty(); ++it) {
                    const std::string& dep = it.key();
                    bool name = !dep.empty() && dep.size() <= 40;
                    for (char c : dep)
                        if (!std::isalnum((unsigned char)c) && c != '_') name = false;
                    if (!name) mp.requires_bad = "\"requires\" names a package id that is not a name";
                    else if (!it->is_string() || !parse_version(it->get<std::string>())) mp.requires_bad = "\"requires\": " + dep + " without a version";
                    else mp.needs.emplace_back(dep, it->get<std::string>());
                }
            }
            if (!mp.requires_bad.empty()) { mp.needs.clear(); m.package_notes.push_back(mp.id + ": " + mp.requires_bad); }
        }
        m.packages.push_back(std::move(mp));
    }
    // the tools: optional, each entry on its own (one that is not as expected is left out, the manifest stays good)
    if (auto tl = j.find("tools"); tl != j.end()) {
        if (!tl->is_array() || tl->size() > kMaxTools) {
            m.tool_notes.push_back("tools: not a list of " + std::to_string(kMaxTools) + " entries at most: left out");
        } else {
            std::set<std::string> tool_ids;
            for (const json& t : *tl) {
                ManifestTool mt;
                if (!t.is_object() || !str_field(t, "id", &mt.id, 40)) { m.tool_notes.push_back("a tool without an id: left out"); continue; }
                bool id_ok = true;
                for (char c : mt.id)
                    if (!std::isalnum((unsigned char)c) && c != '_') id_ok = false;
                if (!id_ok) { m.tool_notes.push_back("a tool's id is not a name: left out"); continue; }
                auto out_tool = [&](const char* w) { m.tool_notes.push_back("tool " + mt.id + ": " + w + ": left out"); };
                if (!tool_ids.insert(mt.id).second) { out_tool("twice"); continue; }
                if (!str_field(t, "name", &mt.name, 80)) { out_tool("no name"); continue; }
                if (!str_field(t, "version", &mt.version, 32) || !parse_version(mt.version)) { out_tool("no version"); continue; }
                if (!str_field(t, "asset", &mt.asset, 100) || !asset_name_ok(mt.asset)) { out_tool("the asset is not a zip name"); continue; }
                if (assets.count(lower(mt.asset))) { out_tool("its asset is another entry's"); continue; }
                if (!str_field(t, "sha256", &mt.sha256, 64) || !is_sha256_hex(mt.sha256)) { out_tool("no sha256"); continue; }
                if (!str_field(t, "file", &mt.file, 64) || !tool_file_ok(mt.file)) { out_tool("its file is not a program's name"); continue; }
                auto sz = t.find("size");
                if (sz == t.end() || !sz->is_number_integer()) { out_tool("no size"); continue; }
                mt.size = sz->get<int64_t>();
                if (mt.size <= 0 || mt.size > kAssetMaxBytes) { out_tool("size out of range"); continue; }
                assets.insert(lower(mt.asset));
                m.tools.push_back(std::move(mt));
            }
        }
    }
    *out = std::move(m);
    return true;
}

const ManifestTool* find_tool(const Manifest& m, const std::string& id) {
    for (auto& t : m.tools)
        if (t.id == id) return &t;
    return nullptr;
}

std::string manifest_json(const Manifest& m) {
    json j = json::object();
    j["format"] = m.format;
    j["suite"] = m.suite;
    j["tag"] = m.tag;
    json arr = json::array();
    for (auto& p : m.packages) {
        json e = { { "id", p.id }, { "name", p.name }, { "version", p.version }, { "asset", p.asset }, { "size", p.size },
                   { "sha256", p.sha256 }, { "proof", p.proof } };
        if (p.offer_new) e["offer_new"] = true;
        if (!p.needs.empty()) {
            json r = json::object();
            for (auto& [dep, v] : p.needs) r[dep] = v;
            e["requires"] = r;
        }
        arr.push_back(e);
    }
    j["packages"] = arr;
    if (!m.tools.empty()) {
        json tools = json::array();
        for (auto& t : m.tools)
            tools.push_back({ { "id", t.id }, { "name", t.name }, { "version", t.version }, { "asset", t.asset }, { "size", t.size },
                              { "sha256", t.sha256 }, { "file", t.file } });
        j["tools"] = tools;
    }
    return j.dump(2);
}

// ---- the plan ----------------------------------------------------------------------------------------------------------------------
bool needs_repair(const Installed& in, const std::string& release) {
    return in.loader_gone && !newer(release, in.version) && !newer(in.version, release);
}

Plan make_plan(const Manifest& m, const std::vector<Installed>& installed, bool manager_mode, const std::string& ignored,
               const NewRules& rules) {
    Plan plan;
    plan.suite = m.suite;
    plan.tag = m.tag;
    for (auto& s : m.skipped) plan.notes.push_back(s + ": not a package this version knows");
    for (auto& s : m.tool_notes) plan.notes.push_back(s);
    for (auto& s : m.package_notes) plan.notes.push_back(s);
    auto installed_of = [&](const std::string& id) -> const Installed* {
        for (auto& i : installed)
            if (i.id == id && i.present) return &i;
        return nullptr;
    };
    auto listed = [](const std::vector<std::string>& v, const std::string& id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    bool any_installed = false;
    for (auto& i : installed) any_installed |= i.present;
    std::map<std::string, std::string> blocked;      // never planned this time, and why: a need on it cannot be met by planning it
    // an installed package that cannot be updated says why ("" = it can, or it is current)
    auto update_refused = [&](const Installed& in, const std::string& id) -> std::string {
        if (in.version.empty()) return "installed, but its DLL reports no version: not offered";
        if (!parse_version(in.version)) return "its DLL reports \"" + in.version + "\": not a version";
        if (manager_mode && (in.managed || id == "slots_loader"))      // nothing of this outside Manager mode
            return "installed by the Slotsloader Manager: its updates are the Manager's";
        return "";
    };
    for (auto& p : m.packages) {
        const Installed* in = installed_of(p.id);
        if (in) {
            if (const std::string no = update_refused(*in, p.id); !no.empty()) {
                blocked[p.id] = no;
                // a current package of the Manager's is no news: the note only when the release has a newer one, as before
                if (in->version.empty() || !parse_version(in->version) || newer(p.version, in->version)) plan.notes.push_back(p.id + ": " + no);
                continue;
            }
            const bool repair = needs_repair(*in, p.version);
            if (!newer(p.version, in->version) && !repair) continue;
            if (!p.requires_bad.empty()) { blocked[p.id] = p.requires_bad; plan.notes.push_back(p.id + " " + p.version + ": not offered (" + p.requires_bad + ")"); continue; }
            plan.items.push_back({ p, in->version });
            plan.items.back().repair = repair;
            continue;
        }
        if (!p.offer_new) continue;                  // a package not installed and not offered as new: left out, as always
        std::string no;
        if (!any_installed) no = "no package of the suite is installed";
        else if (manager_mode) no = "the Slotsloader Manager's install: the updater adds no package there";
        else if (listed(rules.declined, p.id)) no = "declined by the player (declined_new in state.json)";
        else if (listed(rules.seen, p.id)) no = "installed before and removed since (seen_installed in state.json)";
        else if (!p.requires_bad.empty()) no = p.requires_bad;
        if (!no.empty()) { plan.notes.push_back(p.id + " " + p.version + ": new, not offered (" + no + ")"); continue; }
        PlanItem it{ p, "" };
        it.fresh = true;
        plan.items.push_back(it);
    }
    // the needs: met by what is installed or planned, else the needed package planned too, else the one that needs it left out
    auto planned = [&](const std::string& id) -> const PlanItem* {
        for (auto& it : plan.items)
            if (it.pkg.id == id) return &it;
        return nullptr;
    };
    auto release_of = [&](const std::string& id) -> const ManifestPackage* {
        for (auto& p : m.packages)
            if (p.id == id) return &p;
        return nullptr;
    };
    // the item that would meet `dep` at `least`, or why there is none
    auto pull = [&](const std::string& dep, const std::string& least, const std::string& by, PlanItem* out) -> std::string {
        const ManifestPackage* r = release_of(dep);
        if (!r) return find_known(dep) ? "the release has no " + dep : dep + " is not a package this version knows";
        if (newer(least, r->version)) return "the release has " + dep + " " + r->version;
        if (auto b = blocked.find(dep); b != blocked.end()) return dep + ": " + b->second;
        if (!r->requires_bad.empty()) return dep + " " + r->requires_bad;
        const Installed* in = installed_of(dep);
        if (in) {                                    // installed but older than `least`, and allowed (else blocked): an update
            *out = { *r, in->version };
        } else {
            if (manager_mode) return dep + " is not installed, and the updater adds no package to the Slotsloader Manager's install";
            *out = { *r, "" };
            out->fresh = true;
        }
        out->needed_by = by;
        return "";
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = 0; k < plan.items.size() && !changed; ++k) {
            const PlanItem it = plan.items[k];
            for (auto& [dep, least] : it.pkg.needs) {
                std::string have;
                if (const PlanItem* q = planned(dep)) have = q->pkg.version;
                else if (const Installed* in = installed_of(dep); in && parse_version(in->version)) have = in->version;
                if (!have.empty() && !newer(least, have)) continue;
                PlanItem add;
                const std::string no = planned(dep) ? "the release has " + dep + " " + have : pull(dep, least, it.pkg.id, &add);
                if (no.empty()) {
                    plan.items.push_back(add);
                } else {
                    plan.notes.push_back(it.pkg.id + " " + it.pkg.version + ": needs " + dep + " " + least + " or newer (" + no + "): not offered");
                    blocked[it.pkg.id] = "its own needs are not met";
                    plan.items.erase(plan.items.begin() + (std::ptrdiff_t)k);
                }
                changed = true;
                break;
            }
        }
    }
    std::stable_sort(plan.items.begin(), plan.items.end(), [&](const PlanItem& a, const PlanItem& b) {
        auto at = [&](const std::string& id) {
            for (size_t i = 0; i < m.packages.size(); ++i)
                if (m.packages[i].id == id) return i;
            return m.packages.size();
        };
        return at(a.pkg.id) < at(b.pkg.id);
    });
    if (!plan.items.empty() && !ignored.empty() && ignored == m.suite) {
        plan.notes.push_back("suite " + m.suite + " was ignored by the player: not offered");
        plan.items.clear();
    }
    return plan;
}

std::string plan_item_text(const PlanItem& it) {
    std::string s = it.pkg.id + (it.repair ? " " + it.pkg.version + " again (the game's own amd_ags_x64.dll took the loader's place)" : it.fresh ? " new " + it.pkg.version : " " + it.from + " -> " + it.pkg.version);
    if (!it.needed_by.empty()) s += ", for " + it.needed_by;
    return s;
}

// ---- zip entries -------------------------------------------------------------------------------------------------------------------
const std::vector<std::string>& keep_if_present() {
    // The Recording Manager's settings.json: its owners (lua / native) are the player's choice once written. The loader's
    // costume_mods/settings.ini (the player's Fluffy Mod Manager folder, NSFW words): no package ships it today.
    static const std::vector<std::string> k = { "reframework/data/sf6_crsmnative_data/settings.json", "reframework/costume_mods/settings.ini" };
    return k;
}

namespace {

bool reserved_segment(const std::string& seg) {
    std::string base = lower(seg.substr(0, seg.find('.')));
    static const char* names[] = { "con", "prn", "aux", "nul", "clock$", "conin$", "conout$" };
    for (const char* n : names)
        if (base == n) return true;
    if (base.size() == 4 && (base.rfind("com", 0) == 0 || base.rfind("lpt", 0) == 0) && base[3] >= '0' && base[3] <= '9') return true;
    return false;
}

constexpr const char* kModFolders[] = { "costume_mods", "costume_mods_nsfw", "color_mods", "stage_mods", "title_mods", "ui_mods" };
constexpr const char* kRootFiles[] = { "amd_ags_x64.dll", "amd_ags_x64_real.dll", "sf6_slotsclean.exe" };

}  // namespace

EntryRule classify_entry(const std::string& raw) {
    EntryRule r;
    auto refuse = [&](const std::string& w) { r.kind = Entry::Refuse; r.why = w; return r; };
    if (raw.empty() || raw.size() > 200) return refuse("empty or too long");
    std::string p = raw;
    for (char& c : p) if (c == '\\') c = '/';
    const bool is_dir = p.back() == '/';
    if (is_dir) p.pop_back();
    if (p.empty() || p[0] == '/') return refuse("an absolute path");
    std::vector<std::string> seg;
    size_t a = 0;
    while (true) {
        size_t b = p.find('/', a);
        seg.push_back(p.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    if (seg.size() > 8) return refuse("too deep");
    for (auto& s : seg) {
        if (s.empty() || s == "." || s == "..") return refuse("an empty, . or .. segment");
        if (s.back() == '.' || s.back() == ' ' || s.front() == ' ') return refuse("a segment ending with a dot or a space");
        for (unsigned char c : s)
            if (c < 0x20 || c == ':' || c == '<' || c == '>' || c == '"' || c == '|' || c == '?' || c == '*') return refuse("a character Windows refuses");
        if (reserved_segment(s)) return refuse("a reserved name");
    }
    r.path = p;
    const std::string lp = lower(p);
    std::vector<std::string> ls;
    for (auto& s : seg) ls.push_back(lower(s));
    if (seg.size() == 1) {
        if (is_dir) return refuse("a folder at the game's root");
        if (ls[0] == "modinfo.ini" || ls[0] == "readme.txt") { r.kind = Entry::Skip; return r; }
        for (const char* f : kRootFiles)
            if (ls[0] == f) { r.kind = Entry::File; return r; }
        return refuse("a file at the game's root that no package installs");
    }
    if (ls[0] != "reframework") return refuse("outside reframework/");
    if (seg.size() == 2) {
        if (is_dir) { r.kind = Entry::Dir; return r; }
        return refuse("a file directly in reframework/");
    }
    if (ls[1] == "plugins") {
        if (is_dir) return refuse("a folder in reframework/plugins/");
        if (seg.size() != 3 || ls[2].size() < 5 || ls[2].substr(ls[2].size() - 4) != ".dll") return refuse("not a DLL in reframework/plugins/");
        r.kind = Entry::File;
        return r;
    }
    if (ls[1] == "data") {
        if (seg.size() >= 3 && ls[2] == "sf6_update_data") return refuse("the updater's own folder");
        if (is_dir) { r.kind = Entry::Dir; return r; }
        if (seg.size() < 4) return refuse("a file directly in reframework/data/");
        if (ls.back() == "identity.json") return refuse("a player's token");
        if (is_backup_name(ls.back())) return refuse("a backup name");
        for (auto& k : keep_if_present())
            if (lp == k) { r.kind = Entry::KeepIfPresent; return r; }
        r.kind = Entry::File;
        return r;
    }
    for (const char* f : kModFolders) {
        if (ls[1] != f) continue;
        if (is_dir) {
            if (seg.size() > 3) return refuse("a folder inside a mod folder's folder");
            r.kind = Entry::Dir;
            return r;
        }
        if (seg.size() != 3) return refuse("a file inside a player's mod folder");
        for (auto& k : keep_if_present())
            if (lp == k) { r.kind = Entry::KeepIfPresent; return r; }
        r.kind = Entry::File;     // the folder's own readme and tools (README.txt, SF6_CostumeAudit.bat)
        return r;
    }
    return refuse("not a folder a package installs to");
}

// ---- state -------------------------------------------------------------------------------------------------------------------------
static constexpr size_t kMaxCleanup = 16384;   // the old copies one state.json lists (pending_cleanup)

State parse_state(const std::string& text) {
    State s;
    s.raw = text;
    if (text.empty() || text.size() > 4 * 1024 * 1024 || json_depth(text) > 8) return s;   // 4 MB: pending_cleanup can list thousands of files
    try {
        json j = json::parse(text);
        if (!j.is_object()) return s;
        if (auto it = j.find("check_for_updates"); it != j.end() && it->is_boolean()) s.check = it->get<bool>();
        if (auto it = j.find("check_in_manager_mode"); it != j.end() && it->is_boolean()) s.check_managed = it->get<bool>();
        if (auto it = j.find("ignored_suite_version"); it != j.end() && it->is_string()) s.ignored = it->get<std::string>();
        if (auto it = j.find("pending_cleanup"); it != j.end() && it->is_array())
            for (auto& e : *it)
                if (e.is_string() && s.cleanup.size() < kMaxCleanup) s.cleanup.push_back(e.get<std::string>());   // 256 before 1.73.7: an update
                    // replacing more files (1.73.7: 553 combos) lost the rest of the list and left their .old- copies for good
        // the package ids of the answers about new packages: names only, 32 at most each
        auto ids = [&](const char* key, std::vector<std::string>* out) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_array()) return;
            for (auto& e : *it) {
                if (!e.is_string() || out->size() >= 32) continue;
                std::string id = e.get<std::string>();
                bool name = !id.empty() && id.size() <= 40;
                for (char c : id)
                    if (!std::isalnum((unsigned char)c) && c != '_') name = false;
                if (name && std::find(out->begin(), out->end(), id) == out->end()) out->push_back(id);
            }
        };
        ids("declined_new", &s.declined_new);
        ids("seen_installed", &s.seen_installed);
        if (auto it = j.find("highest_verified_suite"); it != j.end() && it->is_string()) {
            const std::string v = it->get<std::string>();
            if (v.size() <= 32 && parse_version(v)) s.verified_suite = v;
        }
    } catch (...) {
    }
    return s;
}

std::string state_json(const State& s) {
    json j = json::object();
    try {
        if (!s.raw.empty() && json_depth(s.raw) <= 8) {
            json old = json::parse(s.raw);
            if (old.is_object()) j = old;
        }
    } catch (...) {
    }
    j["check_for_updates"] = s.check;
    j["ignored_suite_version"] = s.ignored;
    j["pending_cleanup"] = s.cleanup;
    // written once there is something to say: a state.json of an older updater keeps its keys as they were
    if (!s.declined_new.empty() || j.contains("declined_new")) j["declined_new"] = s.declined_new;
    if (!s.seen_installed.empty() || j.contains("seen_installed")) j["seen_installed"] = s.seen_installed;
    if (!s.verified_suite.empty()) j["highest_verified_suite"] = s.verified_suite;
    return j.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

// "check_in_manager_mode" is the player's own key: state_json keeps it as it was read (s.raw), the module never writes it.
bool check_allowed(const State& s, bool manager_mode, std::string* why) {
    if (!s.check) {
        if (why) *why = "off (check_for_updates is false in state.json): nothing fetched";
        return false;
    }
    if (manager_mode && !s.check_managed) {
        if (why) *why = "off (installed by the Slotsloader Manager: its updates are the Manager's; \"check_in_manager_mode\": true in "
                        "state.json turns the check on): nothing fetched";
        return false;
    }
    return true;
}

// ---- backups -----------------------------------------------------------------------------------------------------------------------
std::string backup_name(const std::string& file_name, const std::string& version, int n) {
    std::string v;
    for (char c : version) v += (std::isalnum((unsigned char)c) || c == '.' || c == '-') ? c : '_';
    if (v.empty()) v = "unknown";
    std::string out = file_name + ".old-" + v;
    if (n > 0) out += "." + std::to_string(n);
    return out;
}

bool is_backup_name(const std::string& file_name) {
    return lower(file_name).find(".old-") != std::string::npos;
}

std::string ags_aside_name(int n) {
    std::string out = std::string(kAgsSlot) + ".other-program";
    if (n > 0) out += "." + std::to_string(n);
    return out;
}

bool is_ags_moved_name(const std::string& rel) {
    const std::string l = lower(rel), aside = ags_aside_name(0);
    if (l == kAgsChain || l == aside) return true;
    if (l.size() <= aside.size() + 1 || l.compare(0, aside.size() + 1, aside + ".") != 0) return false;
    for (size_t i = aside.size() + 1; i < l.size(); ++i)
        if (l[i] < '0' || l[i] > '9') return false;
    return true;
}

// ---- addresses ---------------------------------------------------------------------------------------------------------------------
std::string asset_url(const std::string& tag, const std::string& asset) {
    return std::string("https://github.com/") + kRepo + "/releases/download/" + tag + "/" + asset;
}

std::string release_tag_of(const std::string& url, const std::string& asset) {
    const std::string head = std::string("https://github.com/") + kRepo + "/releases/download/";
    const std::string tail = "/" + asset;
    if (url.size() <= head.size() + tail.size() || url.compare(0, head.size(), head) != 0 ||
        url.compare(url.size() - tail.size(), tail.size(), tail) != 0)
        return "";
    const std::string tag = url.substr(head.size(), url.size() - head.size() - tail.size());
    if (tag.empty() || tag.size() > 40 || tag.find("..") != std::string::npos) return "";
    for (char c : tag)
        if (!std::isalnum((unsigned char)c) && c != '.' && c != '_' && c != '-') return "";
    return tag;
}

static std::string g_extra_host;
void allow_extra_host(const std::string& host) { g_extra_host = lower(host); }

bool host_allowed(const std::string& host) {
    const std::string h = lower(host);
    if (!g_extra_host.empty() && h == g_extra_host) return true;
#ifdef SF6UP_LOCAL_TEST_SERVER   // update_host_test.exe only (build_update_tests.bat defines it): its counting server on 127.0.0.1:443
    if (h == "127.0.0.1") return true;
#endif
    return h == "github.com" || h == "objects.githubusercontent.com" || h == "release-assets.githubusercontent.com";
}

}  // namespace sf6up
