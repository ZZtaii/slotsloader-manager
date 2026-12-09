// SF6 OVERDRIVE MANAGER -- the suite installed and updated from the Manager (suite_update.hpp): the game's updater, driven from here.
#include "suite_update.hpp"

#include <windows.h>

#include <algorithm>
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
#include "version.hpp"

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

bool listed(const std::vector<std::string>& v, const std::string& id) { return std::find(v.begin(), v.end(), id) != v.end(); }

// The Home's plan: every package installed and older (as make_plan updates it), the chosen packages the folder does not have, the
// packages they need; REFramework first when chosen and absent. Notes: what was left out, and why.
Plan manager_plan(const Manifest& m, const ManifestPackage* base, const std::wstring& root, const std::vector<Installed>& installed,
                  bool mgr, const std::vector<std::string>& chosen, std::vector<std::string>* left) {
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
            if (!newer(p.version, in->version)) continue;
            if (!p.requires_bad.empty()) { left->push_back(p.id + " " + p.version + ": " + p.requires_bad); continue; }
            plan.items.push_back({ p, in->version });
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
    // REFramework: only where the folder has none (a REFramework already there, any build, is all it needs: nothing left out)
    if (listed(chosen, kBaseId) && !base_present(root)) {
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
    const bool self_wants = self && (asked || check_on);
    if (self) {
        *self = SelfCheck();
        self->current = kSorterVersion;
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

SuiteInstall suite_install(const std::wstring& game_dir, const SuiteCheck& c, const std::string& lang, bool game_running,
                           Progress* progress, const std::vector<std::string>* chosen, const std::wstring& assets) {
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
        plan = manager_plan(m, has_base ? &base : nullptr, p.root, installed, any && manager_mode(p.root), *chosen, &out.left_out);
        plan.verified = c.plan->manifest.verified();
        std::string asked = "the Home's choice:";
        for (auto& id : *chosen) asked += " " + id;
        log(asked);
        for (auto& l : out.left_out) log("left out: " + l);
    }
    out.version = plan.suite;
    if (plan.items.empty()) {
        out.ok = out.nothing = true;
        cleanup(p, log);
        return out;
    }
    std::string start = "installing release " + plan.suite + ":";
    for (auto& it : plan.items) start += " " + plan_item_text(it) + ";";
    log(start);
    const std::string tag = plan.tag;
    const Fetch fetch = [tag, assets](const PlanItem& it, const std::wstring& dest, const BytesFn& bytes, std::string* why) {
        if (assets.empty()) return fetch_from_github(tag, it, dest, bytes, why);
        if (!CopyFileW((assets + L"\\" + widen(it.pkg.asset)).c_str(), dest.c_str(), FALSE)) {
            if (why) *why = win_error("not in the assets folder");
            return false;
        }
        if (bytes) bytes(it.pkg.size);
        return true;
    };
    const InstallResult i = run_install(p, plan, fetch, log, -1, progress, unpack_item);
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
    return out;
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
    j += "],\"manager_mode\":" + std::string(c.manager ? "true" : "false") + ",\"reframework_present\":" + (c.base_present ? "true" : "false") +
         ",\"reframework\":" + (c.has_base ? json_text(c.base.version) : std::string("null")) + ",\"packages\":[";
    for (size_t k = 0; k < c.packages.size(); ++k) {
        const SuitePackage& p = c.packages[k];
        j += std::string(k ? "," : "") + "{\"id\":" + json_text(p.id) + ",\"version\":" + json_text(p.version) + ",\"installed\":" +
             (p.present ? json_text(p.installed) : std::string("null")) + (p.managed ? ",\"managed\":true" : "") + "}";
    }
    return j + "]}";
}

std::string self_check_json(const SelfCheck& c) {
    static const char* const names[] = { "unknown", "off", "failed", "current", "available" };
    return std::string("{\"sorter\":\"") + names[c.state] + "\",\"current\":" + json_text(c.current) + ",\"latest\":" +
           json_text(c.latest) + ",\"why\":" + json_text(c.why) + "}";
}

std::string suite_install_json(const SuiteInstall& r) {
    std::string said = r.message;
    for (char& ch : said) if (ch == '\n') ch = ' ';
    std::string j = std::string("{\"installed\":") + (r.ok ? "true" : "false") + ",\"nothing\":" + (r.nothing ? "true" : "false") +
                    ",\"version\":" + json_text(r.version) + ",\"count\":" + std::to_string(r.count) + ",\"why\":" + json_text(r.why) +
                    ",\"message\":" + json_text(said) + ",\"left_out\":[";
    for (size_t k = 0; k < r.left_out.size(); ++k) j += std::string(k ? "," : "") + json_text(r.left_out[k]);
    return j + "]}";
}
