// SF6 OVERDRIVE MANAGER -- the suite installed and updated from the Manager (suite_update.hpp): the game's updater, driven from here.
#include "suite_update.hpp"

#include <windows.h>

#include <algorithm>
#include <ctime>
#include <cctype>
#include <set>

#include "../../updater/src/update_fs.hpp"
#include "../../updater/src/update_install.hpp"
#include "../../updater/src/update_logic.hpp"
#include "../../updater/src/update_net.hpp"
#include "../../updater/src/update_pe.hpp"
#include "../../updater/src/update_sign.hpp"
#include "../../updater/src/update_sys.hpp"
#include "../../updater/src/update_text.hpp"
#include "nlohmann/json.hpp"
#include "this_pc.hpp"
#include "uninstall.hpp"
#include "version.hpp"

#pragma comment(lib, "version.lib")   // GetFileVersionInfoW: the dinput8.dll's version resources compared

using namespace sf6up;

// gamedir.cpp (sorter.hpp): the Manager's own settings.ini
std::string settings_value(const char* key);
void save_settings_value(const char* key, const std::string& value);

struct SuitePlan {
    SignedManifest manifest;   // the manifest the check read, its signature checked (update_sign.hpp): nothing installs without it
    bool local = false;        // from a file (tests): installed only from an assets folder
};

namespace {

// settings.ini: the highest suite of a signed manifest this Manager read; a lower one (an older signed manifest replayed) is refused,
// with or without a game folder (the game folder's state.json keeps its own, run_check)
constexpr const char* kSeenSuiteSetting = "highest_verified_suite";
// settings.ini: the packages the player left out on the Home's list (ids, commas): never said to be missing
constexpr const char* kLeftOutSetting = "left_out";

constexpr const char* kSelfId = "mod_sorter";   // the Manager's entry in the manifest's "tools" (the Mod Sorter's id, kept)
constexpr const char* kBaseProof = "dinput8.dll";                 // REFramework is there: any build, never touched
constexpr const char* kBaseFiles[] = { "dinput8.dll", "REFramework_LICENSE.txt" };   // what of its zip goes in (the all-in-one's)

VersionReader file_versions(const std::wstring& root) {
    return [root](const KnownPackage& k) { return file_package_version(join(root, k.proof)); };
}

LogFn manager_log(const Paths& p) {
    return [&p](const std::string& line) { append_log(p, "overdrive manager: " + line); };
}

std::string json_text(const std::string& s) {
    std::string o = "\"";
    for (const char ch : s) {
        const unsigned char c = (unsigned char)ch;
        if (c == '"' || c == '\\') { o += '\\'; o += ch; }
        else if (c < 0x20) o += ' ';
        else o += ch;
    }
    return o + "\"";
}

std::string win_error(const char* what) { return std::string(what) + " (error " + std::to_string(GetLastError()) + ")"; }

bool asset_ok(const std::string& a) {
    if (a.size() < 5 || a.size() > 100 || lower(a.substr(a.size() - 4)) != ".zip" || !std::isalnum((unsigned char)a[0])) return false;
    for (char c : a)
        if (!std::isalnum((unsigned char)c) && c != '_' && c != '.' && c != '-') return false;
    return a.find("..") == std::string::npos;
}

// The manifest's "base": REFramework's zip, read as hostile as the rest (the in-game updaters and the Mod Sorters up to 1.2.0 never
// read the key). A key missing or not as expected: no base (why says it), the packages unchanged.
bool parse_base(const std::string& text, const Manifest& m, ManifestPackage* out, std::string* why) {
    auto no = [&](const std::string& w) { if (why) *why = w; return false; };
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(text);
    } catch (...) {
        return no("not JSON");
    }
    auto b = j.find("base");
    if (b == j.end()) return no("");
    if (!b->is_array() || b->size() > 4) return no("\"base\" is not a list of 4 entries at most");
    for (const auto& e : *b) {
        if (!e.is_object()) continue;
        auto str = [&](const char* k, size_t max, std::string* o) {
            auto it = e.find(k);
            if (it == e.end() || !it->is_string()) return false;
            *o = it->get<std::string>();
            return !o->empty() && o->size() <= max;
        };
        std::string id;
        if (!str("id", 40, &id) || id != kBaseId) continue;
        ManifestPackage p;
        p.id = kBaseId;
        if (!str("name", 80, &p.name)) return no("base: no name");
        if (!str("version", 32, &p.version) || !parse_version(p.version)) return no("base: no version");
        if (!str("asset", 100, &p.asset) || !asset_ok(p.asset)) return no("base: the asset is not a zip name");
        for (auto& q : m.packages)
            if (lower(q.asset) == lower(p.asset)) return no("base: its asset is a package's");
        for (auto& t : m.tools)
            if (lower(t.asset) == lower(p.asset)) return no("base: its asset is a tool's");
        if (!str("sha256", 64, &p.sha256) || !is_sha256_hex(p.sha256)) return no("base: no sha256");
        if (!str("proof", 64, &p.proof) || p.proof != kBaseProof) return no(std::string("base: its proof is not ") + kBaseProof);
        auto sz = e.find("size");
        if (sz == e.end() || !sz->is_number_integer()) return no("base: no size");
        p.size = sz->get<int64_t>();
        if (p.size <= 0 || p.size > kAssetMaxBytes) return no("base: size out of range");
        *out = std::move(p);
        return true;
    }
    return no("\"base\" has no reframework entry");
}

bool base_present(const std::wstring& root) { return exists(join(root, kBaseProof)); }

// Where suite_reframework_compare keeps the release's REFramework zip it checked (the install takes it from there)
std::wstring ref_cache_dir() {
    wchar_t tmp[MAX_PATH + 1];
    const DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
    return n && n <= MAX_PATH ? std::wstring(tmp, n) + L"SF6_ModSorter_ref" : L"";
}

// A DLL's version resource (VS_FIXEDFILEINFO), 0 when it has none
uint64_t file_version_of(const std::wstring& path) {
    DWORD h = 0;
    const DWORD n = GetFileVersionInfoSizeW(path.c_str(), &h);
    if (!n) return 0;
    std::string buf(n, '\0');
    if (!GetFileVersionInfoW(path.c_str(), 0, n, buf.data())) return 0;
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi || len < sizeof(VS_FIXEDFILEINFO)) return 0;
    return ((uint64_t)fi->dwFileVersionMS << 32) | fi->dwFileVersionLS;
}

std::string version_text(uint64_t v) {
    return std::to_string((v >> 48) & 0xFFFF) + "." + std::to_string((v >> 32) & 0xFFFF) + "." + std::to_string((v >> 16) & 0xFFFF) + "." +
           std::to_string(v & 0xFFFF);
}

// A PE file's build time (its header's TimeDateStamp), 0 when it is no PE or the time is not a plausible one (a reproducible
// build writes a hash there): after 2015 and not in the future
int64_t pe_build_time(const std::string& img) {
    if (img.size() < 0x40 || img[0] != 'M' || img[1] != 'Z') return 0;
    const uint32_t pe = *(const uint32_t*)(img.data() + 0x3C);
    if ((uint64_t)pe + 12 > img.size() || img.compare(pe, 4, std::string("PE\0\0", 4)) != 0) return 0;
    const int64_t t = *(const uint32_t*)(img.data() + pe + 8);
    return t >= 1420070400 && t <= (int64_t)time(nullptr) + 86400 ? t : 0;
}

std::string date_text(int64_t t) {
    const time_t tt = (time_t)t;
    tm g{};
    gmtime_s(&g, &tt);
    char b[16];
    snprintf(b, sizeof b, "%04d-%02d-%02d", g.tm_year + 1900, g.tm_mon + 1, g.tm_mday);
    return b;
}

bool listed(const std::vector<std::string>& v, const std::string& id) { return std::find(v.begin(), v.end(), id) != v.end(); }

// The Home's plan: every package installed and older (as make_plan updates it), the chosen packages the folder does not have, the
// packages they need; REFramework first when chosen and absent. Notes: what was left out, and why.
Plan manager_plan(const Manifest& m, const ManifestPackage* base, const std::wstring& root, const std::vector<Installed>& installed,
                  bool mgr, const std::vector<std::string>& chosen, std::vector<std::string>* left, bool replace_base = false) {
    Plan plan;
    plan.suite = m.suite;
    plan.tag = m.tag;
    auto installed_of = [&](const std::string& id) -> const Installed* {
        for (auto& i : installed)
            if (i.id == id && i.present) return &i;
        return nullptr;
    };
    // an installed package that cannot be updated from here, and why ("": it can)
    auto blocked = [&](const Installed& in) -> std::string {
        if (in.version.empty()) return "installed, but its DLL reports no version (older than 1.32.0)";
        if (!parse_version(in.version)) return "its DLL reports \"" + in.version + "\": not a version";
        if (mgr && (in.managed || in.id == "slots_loader")) return "installed by the Slotsloader Manager: its updates are the Manager's";
        return "";
    };
    auto release_of = [&](const std::string& id) -> const ManifestPackage* {
        for (auto& p : m.packages)
            if (p.id == id) return &p;
        return nullptr;
    };
    for (auto& p : m.packages) {
        if (const Installed* in = installed_of(p.id)) {
            const std::string no = blocked(*in);
            if (!no.empty()) {
                if (in->version.empty() || !parse_version(in->version) || newer(p.version, in->version)) left->push_back(p.id + ": " + no);
                continue;
            }
            const bool repair = needs_repair(*in, p.version);
            if (!newer(p.version, in->version) && !repair) continue;
            if (!p.requires_bad.empty()) { left->push_back(p.id + " " + p.version + ": " + p.requires_bad); continue; }
            plan.items.push_back({ p, in->version });
            plan.items.back().repair = repair;
            continue;
        }
        if (!listed(chosen, p.id)) continue;
        if (mgr) { left->push_back(p.id + ": the Slotsloader Manager's install: no package is added to it"); continue; }
        if (!p.requires_bad.empty()) { left->push_back(p.id + " " + p.version + ": " + p.requires_bad); continue; }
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
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = 0; k < plan.items.size() && !changed; ++k) {
            const PlanItem it = plan.items[k];
            for (auto& [dep, least] : it.pkg.needs) {
                std::string have;
                if (const PlanItem* q = planned(dep)) have = q->pkg.version;
                else if (const Installed* in = installed_of(dep); in && parse_version(in->version)) have = in->version;
                if (!have.empty() && !newer(least, have)) continue;
                std::string no;
                PlanItem add;
                const ManifestPackage* r = release_of(dep);
                if (planned(dep)) no = "the release has " + dep + " " + have;
                else if (!r) no = "the release has no " + dep;
                else if (newer(least, r->version)) no = "the release has " + dep + " " + r->version;
                else if (!r->requires_bad.empty()) no = dep + " " + r->requires_bad;
                else if (const Installed* in = installed_of(dep)) {
                    no = blocked(*in);
                    if (no.empty()) add = { *r, in->version };
                } else if (mgr) {
                    no = dep + " is not installed, and no package is added to the Slotsloader Manager's install";
                } else {
                    add = { *r, "" };
                    add.fresh = true;
                }
                if (no.empty()) {
                    add.needed_by = it.pkg.id;
                    plan.items.push_back(add);
                } else {
                    left->push_back(it.pkg.id + " " + it.pkg.version + ": needs " + dep + " " + least + " or newer (" + no + ")");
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
    // REFramework: where the folder has none (a REFramework already there, any build, is all it needs: nothing left out), or over
    // the one there on the player's word (replace_base)
    if (listed(chosen, kBaseId) && (!base_present(root) || replace_base)) {
        if (!base) left->push_back("reframework: the release has none");
        else {
            PlanItem it{ *base, "" };
            it.fresh = true;
            plan.items.insert(plan.items.begin(), it);
        }
    }
    return plan;
}

// REFramework's zip into the staging tree: its dinput8.dll and its licence, nothing else (the all-in-one's layout); the packages'
// zips as the game's updater unpacks them (every entry checked). From the zip's bytes run_install has just checked.
bool unpack_item(const PlanItem& it, const std::string& zip, const std::wstring& tree, Staged* out, std::string* why) {
    if (it.pkg.id != kBaseId) return extract_zip_data(zip, tree, it.pkg.id, it.from, out, why);
    if (!make_dirs(tree)) { if (why) *why = "the staging folder cannot be made"; return false; }
    for (const char* f : kBaseFiles) {
        std::string w;
        if (!extract_one_data(zip, f, join(tree, f), &w)) {
            if (std::string(f) == kBaseProof) { if (why) *why = w; return false; }
            continue;                                  // the licence: kept when the zip has it
        }
        StagedFile sf;
        sf.rel = f;
        sf.kind = Entry::File;
        sf.package = kBaseId;
        out->files.push_back(sf);
    }
    return true;
}

void fill_release(SuiteCheck& c, const Manifest& m, const std::string& text, const std::vector<Installed>& installed, const std::wstring& root) {
    c.latest = m.suite;
    c.packages.clear();
    for (auto& p : m.packages) {
        SuitePackage sp;
        sp.id = p.id;
        sp.name = p.name;
        sp.version = p.version;
        sp.size = p.size;
        for (auto& [dep, least] : p.needs) sp.needs.push_back(dep);
        for (auto& i : installed)
            if (i.id == p.id && i.present) {
                sp.present = true;
                sp.installed = i.version;
                sp.managed = c.manager && (i.managed || i.id == "slots_loader");
            }
        c.packages.push_back(sp);
    }
    ManifestPackage b;
    c.has_base = parse_base(text, m, &b, nullptr);
    if (c.has_base) c.base = { b.name, b.version, b.asset, b.size };
    c.base_present = !root.empty() && base_present(root);
}

}  // namespace

bool set_suite_auto(const std::wstring& game_dir, bool on) {
    if (game_dir.empty()) return false;
    const Paths p(game_dir);
    if (!make_dirs(p.data)) return false;
    // the Manager's own switch followed this one until now (absent): written down as it is, so that its row stays as it shows
    if (settings_value(kSelfAutoSetting).empty()) set_self_auto(load_state(p).check);
    if (!update_state(p, [&](State& s) { s.check = on; })) return false;   // the player's other keys and answers kept
    append_log(p, std::string("Manager: the automatic look-up for updates turned ") + (on ? "on" : "off") + " (Options)");
    return true;
}

void set_self_auto(bool on) { save_settings_value(kSelfAutoSetting, on ? "1" : "0"); }

SuiteCheck suite_check(const std::wstring& game_dir, bool asked, const std::wstring& manifest_file, SelfCheck* self, const std::string& tag) {
    SuiteCheck c;
    const Paths p(game_dir);
    const VersionReader version_of = file_versions(p.root);
    State s;
    bool check_on = true;        // no game folder, or nothing of the suite in it: no state.json to turn the look-up off
    bool suite_wants = false;    // the release compared with what is installed (written: update.log, state.json)
    bool fresh_wants = false;    // nothing of the suite there: the release read for a first install (nothing written)
    std::vector<Installed> installed;
    if (!game_dir.empty()) {
        installed = detect_installed(p.root, version_of);
        for (auto& i : installed) {
            if (!i.present) continue;
            ++c.installed;
            if (i.version.empty()) ++c.unversioned;
        }
        c.manager = c.installed > 0 && manager_mode(p.root);
        if (!c.installed) {
            c.state = SuiteCheck::NotInstalled;
            fresh_wants = true;
        } else {
            s = load_state(p);
            check_on = s.check;
            if (!asked && !s.check) c.state = SuiteCheck::Off;
            else suite_wants = true;
        }
        c.base_present = base_present(p.root);
    }
    c.auto_on = check_on;
    // the Manager's own switch (settings.ini self_updates); absent: the game folder's, as before it had its own
    const std::string own = settings_value(kSelfAutoSetting);
    const bool self_on = own == "1" ? true : own == "0" ? false : check_on;
    const bool self_wants = self && (asked || self_on);
    if (self) {
        *self = SelfCheck();
        self->current = kSorterVersion;
        self->auto_on = self_on;
        self->state = self_wants ? SelfCheck::Unknown : SelfCheck::Off;
    }
    if (!suite_wants && !fresh_wants && !self_wants) return c;
    const LogFn log = suite_wants ? manager_log(p) : LogFn([](const std::string&) {});
    auto plan = std::make_shared<SuitePlan>();
    std::string why;
    // the manifest with its signature (manifest.json.sig of the same release), checked before anything of it is read: no valid
    // signature by a key this exe trusts = no manifest. A manifest file (tests) is checked the same way, its signature beside it
    // (<file>.sig): the released exe trusts the release keys only, so a file is no way around the check; the offline tests run
    // the test build (build\update_tests\SF6_OVERDRIVE_Manager_testkeys.exe), which trusts the test keys only.
    if (!manifest_file.empty()) {
        plan->local = true;
        std::string text, sig;
        if (!read_file(manifest_file, &text, kManifestMaxBytes)) why = "the manifest file cannot be read";
        else if (!read_file(manifest_file + L".sig", &sig, kSignatureMaxBytes)) why = std::string("no ") + kSignatureAsset + " beside the manifest file";
        else if (!verify_manifest(text, sig, &plan->manifest, &why) && why.empty()) why = "not signed";
    } else if (!tag.empty()) {
        fetch_manifest_at("v" + tag, &plan->manifest, &why);
    } else {
        fetch_manifest(&plan->manifest, &why);
    }
    if (why.empty() && !plan->manifest.verified()) why = "its signature was not checked";
    Manifest m;
    std::string bad;
    bool parsed = false;
    if (why.empty()) {
        parsed = parse_manifest(plan->manifest.text(), &m, &bad);
        const std::string seen = settings_value(kSeenSuiteSetting);
        const bool seen_ok = !seen.empty() && parse_version(seen);
        if (parsed && seen_ok && newer(seen, m.suite))
            why = "suite " + m.suite + " is older than " + seen + ", already read by this Manager (an older signed manifest): refused";
        else if (parsed && (!seen_ok || newer(m.suite, seen)))
            save_settings_value(kSeenSuiteSetting, m.suite);
    }
    if (!why.empty()) {
        if (suite_wants || fresh_wants) { c.state = SuiteCheck::Failed; c.why = why; }
        if (self_wants) { self->state = SelfCheck::Failed; self->why = why; }
        log("no manifest from the latest release: " + why);
        return c;
    }
    log("the release's manifest: signature valid (the " + plan->manifest.key() + " key)");
    if (self_wants) {
        if (!parsed) {
            self->state = SelfCheck::Failed;
            self->why = bad;
        } else {
            const ManifestTool* t = find_tool(m, kSelfId);
            self->latest = t ? t->version : "";
            self->state = t && newer(t->version, kSorterVersion) ? SelfCheck::Available : SelfCheck::Current;
            if (self->state == SelfCheck::Available) {
                self->plan = plan;
                log(std::string("the release ships OVERDRIVE Manager ") + t->version + " (this one: " + kSorterVersion + ")");
            }
        }
    }
    if (fresh_wants) {
        if (!parsed) { c.state = SuiteCheck::Failed; c.why = bad; return c; }
        fill_release(c, m, plan->manifest.text(), installed, p.root);
        c.plan = plan;
        return c;
    }
    if (!suite_wants) return c;
    const CheckResult r = run_check(p, version_of, plan->manifest, "");
    if (!r.ok) {
        c.state = SuiteCheck::Failed;
        c.why = r.why;
        log("the latest release's manifest was refused: " + r.why);
        return c;
    }
    fill_release(c, m, plan->manifest.text(), installed, p.root);
    c.plan = plan;
    c.latest = r.plan.suite;
    for (auto& it : r.plan.items) c.lines.push_back({it.pkg.name, it.from, it.pkg.version});
    if (c.lines.empty()) {
        c.state = SuiteCheck::Current;
        log("nothing newer to offer (latest release " + c.latest + ")");
        return c;
    }
    c.state = SuiteCheck::Available;
    c.ignored = s.ignored == c.latest;
    std::string offer = "release " + c.latest + " offers:";
    for (auto& it : r.plan.items) offer += " " + it.pkg.id + " " + it.from + " -> " + it.pkg.version + ";";
    log(offer);
    return c;
}

std::vector<std::string> suite_choice_closure(const SuiteCheck& c, const std::vector<std::string>& on) {
    std::vector<std::string> out;
    auto add = [&](const std::string& id) { if (!listed(out, id)) out.push_back(id); };
    add(kBaseId);
    for (auto& p : c.packages)
        if (p.id == "native_core") add(p.id);
    for (auto& id : on)
        for (auto& p : c.packages)
            if (p.id == id) add(id);
    for (bool grew = true; grew;) {
        grew = false;
        for (auto& p : c.packages) {
            if (!listed(out, p.id)) continue;
            for (auto& d : p.needs)
                for (auto& q : c.packages)
                    if (q.id == d && !listed(out, d)) { out.push_back(d); grew = true; }
        }
    }
    return out;
}

namespace {

std::vector<std::string> left_out_ids() {
    std::vector<std::string> v;
    const std::string s = settings_value(kLeftOutSetting);
    for (size_t a = 0; a < s.size();) {
        const size_t b = std::min(s.find(',', a), s.size());
        if (b > a) v.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    return v;
}

void save_left_out(const std::vector<std::string>& v) {
    std::string s;
    for (auto& id : v) s += (s.empty() ? "" : ",") + id;
    if (s != settings_value(kLeftOutSetting)) save_settings_value(kLeftOutSetting, s);
}

// The list's choice was installed: what it left out is the player's word, what it took no longer is
void choice_kept(const SuiteCheck& c, const std::vector<std::string>& chosen) {
    std::vector<std::string> v;
    for (auto& p : c.packages)
        if (!p.present && !p.managed && !listed(chosen, p.id)) v.push_back(p.id);
    save_left_out(v);
}

}  // namespace

bool suite_left_out(const std::string& id) { return listed(left_out_ids(), id); }

void suite_set_left_out(const std::string& id, bool out) {
    std::vector<std::string> v = left_out_ids();
    v.erase(std::remove(v.begin(), v.end(), id), v.end());
    if (out) v.push_back(id);
    save_left_out(v);
}

std::vector<std::string> suite_missing(const SuiteCheck& c) {
    std::vector<std::string> v;
    if (c.state != SuiteCheck::Current && c.state != SuiteCheck::Available) return v;
    const std::vector<std::string> out = left_out_ids();
    for (auto& p : c.packages)
        if (!p.present && !listed(out, p.id)) v.push_back(p.id);
    return v;
}

SuiteInstall suite_install(const std::wstring& game_dir, const SuiteCheck& c, const std::string& lang, bool game_running,
                           Progress* progress, const std::vector<std::string>* chosen, const std::wstring& assets, bool replace_ref) {
    SuiteInstall out;
    auto refuse = [&](const std::string& why) {
        out.why = why;
        out.fail = (int)Fail::Package;
        out.message = text::failed(lang, Fail::Package, "");
        return out;
    };
    if (game_dir.empty() || !c.plan) return refuse("nothing to install");
    if (!c.plan->manifest.verified()) return refuse("the manifest's signature was not checked: nothing installed");
    if (!chosen && c.state != SuiteCheck::Available) return refuse("nothing to install");
    if (chosen && c.state != SuiteCheck::Available && c.state != SuiteCheck::Current && c.state != SuiteCheck::NotInstalled)
        return refuse("nothing to install");
    if (c.plan->local && assets.empty()) return refuse("a manifest read from a file is installed only from an assets folder (tests)");
    if (game_running) return refuse("the game is running");
    const Paths p(game_dir);
    const LogFn log = manager_log(p);
    recover(p, log);                                   // a swap the game or the Manager did not finish: undone first
    // what is installed now: the game may have updated itself since the check
    Plan plan;
    if (!chosen) {
        const CheckResult r = run_check(p, file_versions(p.root), c.plan->manifest, "");
        if (!r.ok) return refuse(r.why);
        plan = r.plan;
    } else {
        Manifest m;
        std::string why;
        if (!parse_manifest(c.plan->manifest.text(), &m, &why)) return refuse(why);
        if (const State st = load_state(p); !st.verified_suite.empty() && newer(st.verified_suite, m.suite))
            return refuse("suite " + m.suite + " is older than " + st.verified_suite + ", already read here (an older signed manifest)");
        ManifestPackage base;
        std::string base_why;
        const bool has_base = parse_base(c.plan->manifest.text(), m, &base, &base_why);
        if (!has_base && !base_why.empty()) log("the manifest's REFramework is left out: " + base_why);
        const std::vector<Installed> installed = detect_installed(p.root, file_versions(p.root));
        bool any = false;
        for (auto& i : installed) any |= i.present;
        plan = manager_plan(m, has_base ? &base : nullptr, p.root, installed, any && manager_mode(p.root), *chosen, &out.left_out,
                            replace_ref);
        plan.verified = c.plan->manifest.verified();
        std::string asked = "the Home's choice:";
        for (auto& id : *chosen) asked += " " + id;
        log(asked);
        for (auto& l : out.left_out) log("left out: " + l);
    }
    out.version = plan.suite;
    if (plan.items.empty()) {
        out.ok = out.nothing = true;
        if (chosen) choice_kept(c, *chosen);
        cleanup(p, log);
        return out;
    }
    std::string start = "installing release " + plan.suite + ":";
    for (auto& it : plan.items) start += " " + plan_item_text(it) + ";";
    log(start);
    // the player's REFramework replaced on their word: a copy of it first, kept once the install is in
    bool replacing = false;
    for (auto& it : plan.items) replacing = replacing || (it.pkg.id == kBaseId && base_present(p.root));
    const std::wstring ref_dl = join(p.root, kBaseProof), ref_keep = p.root + L"\\" + kRefBackup, ref_tmp = ref_keep + L".tmp";
    if (replacing) {
        if (!CopyFileW(ref_dl.c_str(), ref_tmp.c_str(), FALSE)) return refuse(win_error("the player's dinput8.dll cannot be copied aside"));
        log("REFramework: the player's dinput8.dll replaced on their word, kept as " + narrow(kRefBackup));
    }
    const std::string tag = plan.tag;
    const std::wstring cached = ref_cache_dir();
    const Fetch fetch = [tag, assets, cached](const PlanItem& it, const std::wstring& dest, const BytesFn& bytes, std::string* why) {
        // REFramework's zip as suite_reframework_compare fetched and checked it a moment ago (checked again after this)
        if (it.pkg.id == kBaseId && !cached.empty()) {
            const std::wstring z = cached + L"\\" + widen(it.pkg.asset);
            std::string data;
            if (read_file(z, &data, (size_t)kAssetMaxBytes) && verify_bytes(data, it.pkg.size, it.pkg.sha256, nullptr) &&
                CopyFileW(z.c_str(), dest.c_str(), FALSE)) {
                if (bytes) bytes(it.pkg.size);
                return true;
            }
        }
        if (assets.empty()) return fetch_from_github(tag, it, dest, bytes, why);
        if (!CopyFileW((assets + L"\\" + widen(it.pkg.asset)).c_str(), dest.c_str(), FALSE)) {
            if (why) *why = win_error("not in the assets folder");
            return false;
        }
        if (bytes) bytes(it.pkg.size);
        return true;
    };
    const InstallResult i = run_install(p, plan, fetch, log, -1, progress, unpack_item);
    if (!cached.empty()) remove_tree(cached);   // the comparison's copy of REFramework's zip: used or not, no longer needed
    if (replacing) {
        if (i.ok && MoveFileExW(ref_tmp.c_str(), ref_keep.c_str(), MOVEFILE_REPLACE_EXISTING)) out.ref_replaced = true;
        else {
            if (i.ok) log("REFramework: the copy of the player's dinput8.dll could not be named " + narrow(kRefBackup));
            DeleteFileW(ref_tmp.c_str());
        }
    }
    if (!i.ok) {
        out.why = i.why;
        out.fail = (int)i.fail;
        out.what = i.what;
        out.message = text::failed(lang, i.fail, i.what);
        return out;
    }
    cleanup(p, log);                                   // the game is closed: the old copies go now
    out.ok = true;
    out.count = (int)plan.items.size();
    if (chosen) choice_kept(c, *chosen);
    return out;
}

RefCompare suite_reframework_compare(const std::wstring& game_dir, const SuiteCheck& c, const std::wstring& assets, Progress* progress) {
    RefCompare out;
    auto failed = [&](const std::string& why) { out.state = RefCompare::Failed; out.why = why; return out; };
    if (game_dir.empty() || !c.plan || !c.has_base) return out;
    const std::wstring theirs = join(game_dir, kBaseProof);
    if (!exists(theirs)) { out.state = RefCompare::Absent; return out; }
    if (!c.plan->manifest.verified()) return failed("the manifest's signature was not checked");
    if (c.plan->local && assets.empty()) return failed("a manifest read from a file is installed only from an assets folder (tests)");
    Manifest m;
    ManifestPackage base;
    std::string why;
    if (!parse_manifest(c.plan->manifest.text(), &m, &why)) return failed(why);
    if (!parse_base(c.plan->manifest.text(), m, &base, &why)) return failed("the manifest's REFramework: " + why);
    const std::wstring dir = ref_cache_dir();
    if (dir.empty() || !make_dirs(dir)) return failed("no temporary folder");
    const std::wstring zip = dir + L"\\" + widen(base.asset), ours = dir + L"\\dinput8.dll";
    // the release's zip: the one checked earlier when it is still the same, else fetched; its size and sha256 checked
    std::string data;
    if (!read_file(zip, &data, (size_t)kAssetMaxBytes) || !verify_bytes(data, base.size, base.sha256, nullptr)) {
        if (progress) { progress->reset(); progress->total.store(base.size); progress->step.store(Progress::Download); }
        if (!assets.empty()) {
            if (!CopyFileW((assets + L"\\" + widen(base.asset)).c_str(), zip.c_str(), FALSE)) return failed(win_error("not in the assets folder"));
        } else {
            const int64_t size = base.size;
            const HttpResult h = http_get_file(asset_url(m.tag, base.asset), base.size, zip, [progress, size](int64_t got) {
                if (progress) progress->done.store(std::max<int64_t>(0, std::min(got, size)));
            });
            if (!h.ok) return failed(base.asset + ": " + h.why);
        }
        if (progress) progress->done.store(base.size);
        if (!read_file(zip, &data, (size_t)kAssetMaxBytes)) return failed(base.asset + ": the zip cannot be read");
        if (!verify_bytes(data, base.size, base.sha256, &why)) { DeleteFileW(zip.c_str()); return failed(base.asset + ": " + why); }
    }
    DeleteFileW(ours.c_str());
    if (!extract_one_data(data, kBaseProof, ours, &why)) return failed(base.asset + ": " + why);
    std::string a, b;
    if (!read_file(theirs, &a, (size_t)kAssetMaxBytes) || !read_file(ours, &b, (size_t)kAssetMaxBytes)) return failed("a dinput8.dll cannot be read");
    const uint64_t vt = a == b ? 0 : file_version_of(theirs), vo = a == b ? 0 : file_version_of(ours);
    DeleteFileW(ours.c_str());   // read: the zip alone stays for the install
    if (a == b) { out.state = RefCompare::Same; return out; }
    out.state = RefCompare::Differs;
    const int64_t tt = pe_build_time(a), to = pe_build_time(b);
    if (vt && vo && vt != vo) {
        out.theirs = version_text(vt);
        out.ours = version_text(vo);
        out.order = vt > vo ? RefCompare::TheirsNewer : RefCompare::TheirsOlder;
    } else if (tt && to && tt != to) {
        out.theirs = date_text(tt);
        out.ours = date_text(to);
        out.order = tt > to ? RefCompare::TheirsNewer : RefCompare::TheirsOlder;
    } else {
        out.theirs = vt ? version_text(vt) : tt ? date_text(tt) : "";
        out.ours = vo ? version_text(vo) : to ? date_text(to) : "";
    }
    return out;
}

std::string ref_compare_json(const RefCompare& r) {
    static const char* const kState[] = { "no_base", "absent", "same", "differs", "failed" };
    static const char* const kOrder[] = { "unknown", "theirs_newer", "theirs_older" };
    return std::string("{\"ref_compare\":\"") + kState[(int)r.state] + "\",\"order\":\"" + kOrder[(int)r.order] + "\",\"theirs\":" +
           json_text(r.theirs) + ",\"ours\":" + json_text(r.ours) + ",\"why\":" + json_text(r.why) + "}";
}

std::wstring self_exe_path() {
    std::wstring buf(1024, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
        if (!n) return L"";
        if (n < buf.size()) { buf.resize(n); return buf; }
        if (buf.size() >= 32768) return L"";
        buf.resize(buf.size() * 2);
    }
}

void self_cleanup() {
    const std::wstring exe = self_exe_path();
    if (!exe.empty()) DeleteFileW((exe + L".old").c_str());
}

SelfInstall self_install(const SelfCheck& c, const std::string& lang, Progress* progress, const std::wstring& exe_given,
                         const std::wstring& assets) {
    SelfInstall out;
    std::wstring dir, fresh;                           // what a failure leaves nothing of
    auto fail = [&](Fail f, const std::string& why, const std::string& what = "") {
        if (!fresh.empty()) DeleteFileW(fresh.c_str());
        if (!dir.empty()) remove_tree(dir);
        out.why = why;
        out.fail = (int)f;
        out.what = what;
        out.message = text::failed(lang, f, what);
        return out;
    };
    if (c.state != SelfCheck::Available || !c.plan) return fail(Fail::Package, "nothing to install");
    if (!c.plan->manifest.verified()) return fail(Fail::Package, "the manifest's signature was not checked: nothing installed");
    if (c.plan->local && assets.empty()) return fail(Fail::Package, "a manifest read from a file is never installed");
    Manifest m;
    std::string why;
    if (!parse_manifest(c.plan->manifest.text(), &m, &why)) return fail(Fail::Package, why);
    const ManifestTool* t = find_tool(m, kSelfId);
    if (!t || !newer(t->version, kSorterVersion)) return fail(Fail::Package, "the release ships no newer OVERDRIVE Manager");
    const std::wstring exe = exe_given.empty() ? self_exe_path() : exe_given;
    if (exe.empty() || GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) return fail(Fail::Files, "the exe to replace is not found");

    wchar_t tmp[MAX_PATH + 1];
    const DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
    if (!n || n > MAX_PATH) return fail(Fail::Files, "no temporary folder");
    dir = std::wstring(tmp, n) + L"SF6_ModSorter_update";
    remove_tree(dir);
    if (!make_dirs(dir)) return fail(Fail::Files, "the temporary folder cannot be made");
    const std::wstring zip = dir + L"\\" + widen(t->asset);

    // the zip: downloaded (or, tests, copied from a folder), then its size and sha256 against the manifest's
    if (progress) { progress->reset(); progress->total.store(t->size); progress->step.store(Progress::Download); }
    if (!assets.empty()) {
        if (!CopyFileW((assets + L"\\" + widen(t->asset)).c_str(), zip.c_str(), FALSE)) return fail(Fail::Download, win_error("the zip is not in the assets folder"));
    } else {
        const int64_t size = t->size;
        const HttpResult h = http_get_file(asset_url(m.tag, t->asset), t->size, zip, [progress, size](int64_t got) {
            if (progress) progress->done.store(std::max<int64_t>(0, std::min(got, size)));
        });
        if (!h.ok) return fail(Fail::Download, t->asset + ": " + h.why);
    }
    if (progress) { progress->done.store(t->size); progress->step.store(Progress::Install); }
    // read once: these bytes checked and these bytes unpacked (the file changed on disk after its check is never what is unpacked)
    std::string data;
    if (!read_file(zip, &data, (size_t)kAssetMaxBytes)) return fail(Fail::Check, t->asset + ": the zip cannot be read");
    if (!verify_bytes(data, t->size, t->sha256, &why)) return fail(Fail::Check, t->asset + ": " + why);

    // the exe out of it, next to the one it replaces (the same volume: the swap is two renames), judged by Smart App Control
    fresh = exe + L".new";
    DeleteFileW(fresh.c_str());
    if (!extract_one_data(data, t->file, fresh, &why)) return fail(Fail::Package, t->asset + ": " + why);
    const SacResult sac = sac_check(fresh);
    if (sac.verdict == Sac::Blocked) return fail(Fail::Blocked, "Smart App Control blocks " + t->file, t->file);
    if (sac.verdict != Sac::Ok) return fail(Fail::Package, t->file + " is no program Windows loads (error " + std::to_string(sac.error) + ")");

    // the swap: a running exe can be renamed, not overwritten
    const std::wstring old = exe + L".old";
    if (!MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) return fail(Fail::Files, win_error("the exe cannot be renamed"));
    if (!MoveFileExW(fresh.c_str(), exe.c_str(), 0)) {
        const std::string e = win_error("the new exe cannot be put in place");
        MoveFileExW(old.c_str(), exe.c_str(), 0);      // back as it was
        return fail(Fail::Files, e);
    }
    fresh.clear();
    if (pc_running_installed()) refresh_shell_icons();   // the installed exe was replaced: its icon may have changed
    remove_tree(dir);
    out.ok = true;
    out.version = t->version;
    return out;
}

void suite_log(const std::wstring& game_dir, const std::string& line) {
    if (game_dir.empty()) return;
    const Paths p(game_dir);
    append_log(p, "overdrive manager: " + line);
}

std::string suite_line_text(const SuiteLine& l, const std::string& lang) {
    if (!l.from.empty() && l.from == l.to) return text::format(text::tr(lang, text::Word::LineRepair), {l.name, l.to});   // PlanItem::repair
    return text::format(text::tr(lang, text::Word::Line), {l.name, l.from, l.to});
}

std::string suite_fail_text(int fail, const std::string& what, const std::string& lang) {
    return text::failed(lang, (Fail)fail, what);
}

std::string suite_check_json(const SuiteCheck& c) {
    static const char* const names[] = { "no_game", "off", "not_installed", "failed", "current", "available" };
    std::string j = std::string("{\"state\":\"") + names[c.state] + "\",\"latest\":" + json_text(c.latest) + ",\"installed\":" +
                    std::to_string(c.installed) + ",\"unversioned\":" + std::to_string(c.unversioned) + ",\"ignored\":" +
                    (c.ignored ? "true" : "false") + ",\"why\":" + json_text(c.why) + ",\"lines\":[";
    for (size_t k = 0; k < c.lines.size(); ++k)
        j += std::string(k ? "," : "") + "{\"name\":" + json_text(c.lines[k].name) + ",\"from\":" + json_text(c.lines[k].from) + ",\"to\":" +
             json_text(c.lines[k].to) + "}";
    j += "],\"auto\":" + std::string(c.auto_on ? "true" : "false") + ",\"manager_mode\":" + (c.manager ? "true" : "false") +
         ",\"reframework_present\":" + (c.base_present ? "true" : "false") +
         ",\"reframework\":" + (c.has_base ? json_text(c.base.version) : std::string("null")) + ",\"packages\":[";
    for (size_t k = 0; k < c.packages.size(); ++k) {
        const SuitePackage& p = c.packages[k];
        j += std::string(k ? "," : "") + "{\"id\":" + json_text(p.id) + ",\"version\":" + json_text(p.version) + ",\"installed\":" +
             (p.present ? json_text(p.installed) : std::string("null")) + (p.managed ? ",\"managed\":true" : "") + "}";
    }
    j += "],\"missing\":[";
    const std::vector<std::string> miss = suite_missing(c);
    for (size_t k = 0; k < miss.size(); ++k) j += std::string(k ? "," : "") + json_text(miss[k]);
    return j + "]}";
}

std::string self_check_json(const SelfCheck& c) {
    static const char* const names[] = { "unknown", "off", "failed", "current", "available" };
    return std::string("{\"sorter\":\"") + names[c.state] + "\",\"auto\":" + (c.auto_on ? "true" : "false") + ",\"current\":" +
           json_text(c.current) + ",\"latest\":" + json_text(c.latest) + ",\"why\":" + json_text(c.why) + "}";
}

std::string suite_install_json(const SuiteInstall& r) {
    std::string said = r.message;
    for (char& ch : said) if (ch == '\n') ch = ' ';
    std::string j = std::string("{\"installed\":") + (r.ok ? "true" : "false") + ",\"nothing\":" + (r.nothing ? "true" : "false") +
                    ",\"version\":" + json_text(r.version) + ",\"count\":" + std::to_string(r.count) + ",\"why\":" + json_text(r.why) +
                    ",\"message\":" + json_text(said) + ",\"left_out\":[";
    for (size_t k = 0; k < r.left_out.size(); ++k) j += std::string(k ? "," : "") + json_text(r.left_out[k]);
    return j + "],\"ref_replaced\":" + (r.ref_replaced ? "true" : "false") + "}";
}
