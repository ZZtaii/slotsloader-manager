// update_test - the updater's guards, without the game and without the network: versions, the manifest read as hostile input, what is
// offered, which zip entries may be written where (zip slip), the all-or-nothing swap and its journal, the clean-up, the "ignored"
// memory, the restart's waiter. Its files only under --work (a fake game folder made there); never the real game folder.
//
// update_test.exe --work <empty or disposable folder>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <functional>
#include <vector>

#include "../src/update_fs.hpp"
#include "../src/update_install.hpp"
#include "../src/update_logic.hpp"
#include "../src/update_net.hpp"
#include "../src/update_pe.hpp"
#include "../src/update_sign.hpp"
#include "../src/update_sys.hpp"
#include "../src/update_text.hpp"
#include "../../common/third_party/miniz.h"
#include "../../common/third_party/monocypher/monocypher-ed25519.h"
#include "test_keys.hpp"

using namespace sf6up;
namespace fs = std::filesystem;

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_failed; printf("FAILED: %s\n", what.c_str()); }
}
static std::wstring g_work;

static void put(const std::wstring& p, const std::string& text) {
    fs::create_directories(fs::path(p).parent_path());
    std::ofstream f(fs::path(p), std::ios::binary);
    f << text;
}
static std::string get(const std::wstring& p) {
    std::string s;
    read_file(p, &s, 64u << 20);
    return s;
}
// Every file of a tree: relative path -> content
static std::map<std::string, std::string> snapshot(const std::wstring& root) {
    std::map<std::string, std::string> m;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(fs::path(root), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string rel = narrow(fs::relative(it->path(), fs::path(root)).wstring());
        m[rel + (it->is_directory() ? "/" : "")] = it->is_directory() ? "" : get(it->path().wstring());
    }
    return m;
}

// ---- the manifest's signature: hex, a signature by a test key, a text signed as fetch_manifest hands it over ----
static std::string from_hex(const std::string& h) {
    std::string out;
    for (size_t i = 0; i + 1 < h.size(); i += 2) out += (char)std::stoi(h.substr(i, 2), nullptr, 16);
    return out;
}
static std::string sign_text(const unsigned char seed_in[32], const std::string& msg) {
    unsigned char seed[32], secret[64], pub[32], sig[64];
    std::memcpy(seed, seed_in, 32);
    crypto_ed25519_key_pair(secret, pub, seed);
    crypto_ed25519_sign(sig, secret, reinterpret_cast<const uint8_t*>(msg.data()), msg.size());
    return signature_text(sig);
}
// A manifest's text as a signed one (the test active key), as fetch_manifest hands it over
static SignedManifest signed_of(const std::string& text, const unsigned char* seed = test_keys::kActiveSeed) {
    SignedManifest m;
    std::string why;
    check(verify_manifest(text, sign_text(seed, text), &m, &why), "signed_of: " + why);
    return m;
}

// ---- versions ----
static void test_versions() {
    check(newer("1.26.1", "1.26.0"), "1.26.1 > 1.26.0");
    check(!newer("1.26.0", "1.26.1"), "1.26.0 not > 1.26.1");
    check(!newer("1.26.1", "1.26.1"), "equal is not newer");
    check(newer("0.9.10", "0.9.9"), "0.9.10 > 0.9.9 (numbers, not text)");
    check(newer("1.10.0", "1.9.9"), "1.10.0 > 1.9.9");
    check(!newer("1.26", "1.26.0") && !newer("1.26.0", "1.26"), "1.26 == 1.26.0");
    check(newer("1.26.1", "1.26.1-beta"), "a release after its beta");
    check(!newer("1.26.1-beta", "1.26.1"), "a beta before its release");
    check(newer("1.26.1-rc2", "1.26.1-rc1"), "rc2 > rc1");
    check(!newer("2.0.0", "garbage") && !newer("garbage", "1.0"), "not a version: never newer");
    check(!parse_version("") && !parse_version("1..2") && !parse_version(".1") && !parse_version("1.") && !parse_version("v1.2"), "malformed versions");
    check(!parse_version("1.2.3.4.5"), "5 numbers");
    check(!parse_version("1234567.0"), "a number of 7 digits");
    check(!parse_version("1.0-") && !parse_version("1.0-a b") && !parse_version("1.0-../x"), "bad suffixes");
    check(compare_versions("2.2.9", "2.2.10") == -1, "2.2.9 < 2.2.10");
}

// ---- the manifest ----
static Manifest good_manifest() {
    Manifest m;
    m.format = kManifestFormat;
    m.suite = "1.30.1";
    m.tag = "v1.30.1";
    for (auto& k : known_packages()) {
        ManifestPackage p;
        p.id = k.id;
        p.name = k.name;
        p.version = "9.9.9";
        p.asset = std::string(k.id) + "_9.9.9.zip";
        p.size = 1234;
        p.sha256 = std::string(64, 'a');
        p.proof = k.proof;
        m.packages.push_back(p);
    }
    return m;
}

static bool parses(const std::string& t, std::string* why = nullptr) {
    Manifest m;
    std::string w;
    const bool ok = parse_manifest(t, &m, &w);
    if (why) *why = w;
    return ok;
}

static std::string replace_once(std::string s, const std::string& a, const std::string& b) {
    const size_t at = s.find(a);
    if (at != std::string::npos) s.replace(at, a.size(), b);
    return s;
}

static void test_manifest() {
    const std::string good = manifest_json(good_manifest());
    Manifest m;
    std::string why;
    check(parse_manifest(good, &m, &why) && m.packages.size() == 7 && m.suite == "1.30.1", "a good manifest: " + why);
    {   // Custom Combos (1.37.0): known, by its own DLL (an updater before 1.37.0 skips the id: "an unknown package skipped" below)
        const KnownPackage* cc = find_known("custom_combos");
        check(cc && std::string(cc->proof) == "reframework/plugins/SF6_CustomCombos.dll", "custom_combos known, its proof SF6_CustomCombos.dll");
    }
    {   // Training Lab (1.52.0, updater 9): known, by its own DLL; an updater before it skips the id, as above
        const KnownPackage* tl = find_known("training_lab");
        check(tl && std::string(tl->proof) == "reframework/plugins/SF6_TrainingLab.dll" && std::string(tl->name) == "SF6 Training Lab",
              "training_lab known, its proof SF6_TrainingLab.dll");
        bool parsed = false;
        for (auto& p : m.packages) parsed |= p.id == "training_lab" && p.proof == "reframework/plugins/SF6_TrainingLab.dll";
        check(parsed, "training_lab read from a manifest");
        check(!parses(replace_once(good, "\"proof\": \"reframework/plugins/SF6_TrainingLab.dll\"", "\"proof\": \"reframework/plugins/SF6_NativeBoxes.dll\"")),
              "training_lab with another proof file");
    }
    // malformed
    check(!parses(""), "empty");
    check(!parses("not json"), "not JSON");
    check(!parses("[]"), "an array");
    check(!parses(good.substr(0, good.size() / 2)), "cut in half");
    check(!parses(std::string(70000, ' ') + "{}"), "over 64 KiB");
    check(!parses(std::string(2000, '[') + std::string(2000, ']')), "nested 2000 deep");
    {
        std::string deep = "{\"format\":\"sf6suite-manifest-1\",\"suite\":\"1.0\",\"tag\":\"v1.0\",\"packages\":[],\"x\":" + std::string(9, '[') + std::string(9, ']') + "}";
        check(!parses(deep), "nested 11 deep");
    }
    // wrong types
    check(!parses(replace_once(good, "\"size\": 1234", "\"size\": \"1234\"")), "size as a string");
    check(!parses(replace_once(good, "\"size\": 1234", "\"size\": 1234.5")), "size not an integer");
    check(!parses(replace_once(good, "\"size\": 1234", "\"size\": -1")), "negative size");
    check(!parses(replace_once(good, "\"size\": 1234", "\"size\": 99999999999")), "size over 64 MiB");
    check(!parses(replace_once(good, "\"version\": \"9.9.9\"", "\"version\": 9")), "version as a number");
    check(!parses(replace_once(good, "\"version\": \"9.9.9\"", "\"version\": \"latest\"")), "version not a version");
    check(!parses(replace_once(good, "\"suite\": \"1.30.1\"", "\"suite\": [\"1.30.1\"]")), "suite as an array");
    check(!parses(replace_once(good, "\"packages\": [", "\"packages\": {\"a\": [") + "}"), "packages as an object");
    check(!parses(replace_once(good, "\"format\": \"sf6suite-manifest-1\"", "\"format\": \"sf6suite-manifest-2\"")), "an unknown format");
    check(!parses(replace_once(good, "\"tag\": \"v1.30.1\"", "\"tag\": \"v1.30.1/../../x\"")), "a tag that is not v<suite>");
    check(!parses(replace_once(good, "\"sha256\": \"" + std::string(64, 'a'), "\"sha256\": \"" + std::string(63, 'a') + "Z")), "sha256 not hex");
    // paths in the asset
    for (const char* bad : { "../evil.zip", "..\\\\evil.zip", "C:\\\\x.zip", "/etc/x.zip", "a/b.zip", "x.zip/", "x.dll", "x..zip", ".zip", "x:y.zip", "%2e%2e.zip" })
        check(!parses(replace_once(good, "\"asset\": \"slots_loader_9.9.9.zip\"", std::string("\"asset\": \"") + bad + "\"")), std::string("asset ") + bad);
    // the proof must be the one this code knows
    check(!parses(replace_once(good, "\"proof\": \"reframework/plugins/SF6_ColorModNative.dll\"", "\"proof\": \"amd_ags_x64.dll\"")), "another proof file");
    check(!parses(replace_once(good, "\"proof\": \"reframework/plugins/SF6_ColorModNative.dll\"", "\"proof\": \"C:/Windows/System32/x.dll\"")), "an absolute proof");
    check(!parses(replace_once(good, "\"proof\": \"reframework/plugins/SF6_ColorModNative.dll\"", "\"proof\": \"reframework/plugins/../../x.dll\"")), "a proof with ..");
    // a package twice, an asset twice
    {
        Manifest d = good_manifest();
        d.packages.push_back(d.packages[0]);
        check(!parses(manifest_json(d)), "a package twice");
        Manifest e = good_manifest();
        e.packages[1].asset = e.packages[0].asset;
        check(!parses(manifest_json(e)), "an asset twice");
    }
    // unknown packages: skipped, the rest kept
    {
        std::string t = replace_once(good, "\"packages\": [", "\"packages\": [{\"id\": \"future_mod\", \"whatever\": [1, 2]},");
        check(parse_manifest(t, &m, &why) && m.packages.size() == 7 && m.skipped.size() == 1 && m.skipped[0] == "future_mod", "an unknown package skipped: " + why);
        check(!parses(replace_once(good, "\"packages\": [", "\"packages\": [{\"id\": \"../x\"},")), "an unknown id that is not a name");
        check(!parses(replace_once(good, "\"packages\": [", "\"packages\": [7,")), "a package that is not an object");
    }
    {
        Manifest many = good_manifest();
        for (int i = 0; i < 20; ++i) { ManifestPackage p; p.id = "x" + std::to_string(i); many.packages.push_back(p); }
        check(!parses(manifest_json(many)), "17 packages and more");
    }
    // the tools (the Mod Sorter): optional, each entry on its own
    {
        auto tool = [] {
            ManifestTool t;
            t.id = "mod_sorter"; t.name = "SF6 Mod Sorter"; t.version = "1.1.0"; t.asset = "SF6_ModSorter_1.1.0.zip";
            t.size = 4321; t.sha256 = std::string(64, 'b'); t.file = "SF6_ModSorter.exe";
            return t;
        };
        Manifest w = good_manifest();
        w.tools.push_back(tool());
        const std::string with = manifest_json(w);
        Manifest r;
        check(parse_manifest(with, &r, &why) && r.packages.size() == 7 && r.tools.size() == 1 && r.tool_notes.empty(), "a manifest with a tool: " + why);
        const ManifestTool* t = find_tool(r, "mod_sorter");
        check(t && t->version == "1.1.0" && t->asset == "SF6_ModSorter_1.1.0.zip" && t->size == 4321 && t->file == "SF6_ModSorter.exe" &&
              t->sha256 == std::string(64, 'b'), "the tool read back");
        check(!find_tool(r, "other_tool") && !find_tool(m, "mod_sorter"), "a tool that is not there");
        check(manifest_json(r) == with, "a manifest with a tool: written back the same");
        check(manifest_json(good_manifest()).find("\"tools\"") == std::string::npos, "no tool: no tools key");
        // one bad entry: left out with a note, the packages kept
        auto left_out = [&](const std::string& what, const std::function<void(ManifestTool&)>& spoil) {
            Manifest b = good_manifest();
            b.tools.push_back(tool());
            spoil(b.tools[0]);
            Manifest g;
            const bool ok = parse_manifest(manifest_json(b), &g, &why);
            check(ok && g.packages.size() == 7 && g.tools.empty() && g.tool_notes.size() == 1, "a tool " + what + ": left out, the manifest kept");
        };
        left_out("whose file is a path", [](ManifestTool& x) { x.file = "..\\SF6_ModSorter.exe"; });
        left_out("whose file is in a folder", [](ManifestTool& x) { x.file = "bin/SF6_ModSorter.exe"; });
        left_out("whose file is no program", [](ManifestTool& x) { x.file = "SF6_ModSorter.dll"; });
        left_out("without a version", [](ManifestTool& x) { x.version = "latest"; });
        left_out("whose asset is a path", [](ManifestTool& x) { x.asset = "../x.zip"; });
        left_out("whose asset is a package's", [](ManifestTool& x) { x.asset = "slots_loader_9.9.9.zip"; });
        left_out("whose sha256 is not hex", [](ManifestTool& x) { x.sha256 = std::string(64, 'z'); });
        left_out("of no size", [](ManifestTool& x) { x.size = 0; });
        left_out("over 64 MiB", [](ManifestTool& x) { x.size = kAssetMaxBytes + 1; });
        left_out("whose id is not a name", [](ManifestTool& x) { x.id = "../x"; });
        {
            Manifest two = good_manifest();
            two.tools = { tool(), tool() };
            Manifest g;
            check(parse_manifest(manifest_json(two), &g, &why) && g.tools.size() == 1 && g.tool_notes.size() == 1, "a tool twice: the first kept");
        }
        Manifest g;
        check(parse_manifest(replace_once(good, "\"packages\": [", "\"tools\": {\"id\": \"mod_sorter\"}, \"packages\": ["), &g, &why) &&
              g.packages.size() == 7 && g.tools.empty() && g.tool_notes.size() == 1, "tools that is no list: left out");
        check(parse_manifest(replace_once(good, "\"packages\": [", "\"tools\": [7, \"x\"], \"packages\": ["), &g, &why) &&
              g.packages.size() == 7 && g.tools.empty() && g.tool_notes.size() == 2, "tools that are no objects: left out");
    }
    // "base" (REFramework, for the OVERDRIVE Manager's fresh installs, make_manifest.py): a key no updater reads. The game's
    // updater reads the same manifest as without it: same packages, same tools, no note, nothing of REFramework anywhere
    {
        Manifest w = good_manifest();
        ManifestTool t;
        t.id = "mod_sorter"; t.name = "SF6 OVERDRIVE MANAGER"; t.version = "2.0.0"; t.asset = "SF6_OVERDRIVE_Manager_2.0.0.zip";
        t.size = 4321; t.sha256 = std::string(64, 'b'); t.file = "SF6_OVERDRIVE_Manager.exe";
        w.tools.push_back(t);
        const std::string plain = manifest_json(w);
        const std::string base = "\"base\": [{\"id\": \"reframework\", \"name\": \"REFramework\", \"version\": \"1.5.9.1\", "
                                 "\"asset\": \"REFramework_SF6_v1.5.9.1.zip\", \"size\": 1234567, \"sha256\": \"" + std::string(64, 'c') +
                                 "\", \"proof\": \"dinput8.dll\"}], ";
        Manifest a, b, c;
        std::string wa, wb;
        check(parse_manifest(plain, &a, &wa), "base: the manifest without it read: " + wa);
        check(parse_manifest(replace_once(plain, "\"packages\": [", base + "\"packages\": ["), &b, &wb) && wb.empty(),
              "base before the packages: read, no word about it: " + wb);
        check(manifest_json(b) == manifest_json(a) && b.package_notes.empty() && b.tool_notes.empty() && b.skipped.empty(),
              "base before the packages: the same manifest as without it");
        check(parse_manifest(replace_once(plain, "\"tools\": [", base + "\"tools\": ["), &c, &wb) && manifest_json(c) == manifest_json(a),
              "base before the tools: the same manifest as without it");
        const ManifestTool* mt = find_tool(b, "mod_sorter");
        check(mt && mt->file == "SF6_OVERDRIVE_Manager.exe" && mt->asset == "SF6_OVERDRIVE_Manager_2.0.0.zip",
              "the Manager's zip read as the mod_sorter tool (the Mod Sorters 1.1.0 - 1.2.0 update themselves into it)");
        check(manifest_json(b).find("REFramework") == std::string::npos && manifest_json(b).find("dinput8") == std::string::npos,
              "nothing of REFramework kept by the updater");
        Manifest x;
        check(parse_manifest(replace_once(plain, "\"packages\": [", "\"base\": \"spoilt\", \"packages\": ["), &x, &wb) &&
              manifest_json(x) == manifest_json(a), "a base the Manager would refuse: the updater still reads the manifest");
    }
}

// ---- detection and the plan ----
static void test_plan() {
    const std::wstring root = g_work + L"\\plan_game";
    remove_tree(root);
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin");
    put(join(root, "reframework/plugins/SF6_ColorModNative.dll"), "cm");
    put(join(root, "reframework/plugins/sf6core_native.dll"), "core");
    put(join(root, "reframework/plugins/SF6_CRSMNative.dll"), "crsm");      // installed, reports no version
    std::map<std::string, std::string> reports = { { "slots_loader", "1.26.0" }, { "color_mod", "0.26.0" }, { "native_core", "0.9.10" }, { "profile_mod", "1.0.0" } };
    auto reader = [&](const KnownPackage& k) { auto it = reports.find(k.id); return it == reports.end() ? std::string() : it->second; };
    const auto inst = detect_installed(root, reader);
    check(inst.size() == 7, "seven packages looked at");
    int present = 0;
    for (auto& i : inst) present += i.present;
    check(present == 4, "four present (profile_mod's DLL is not there, whatever it would report)");
    Manifest m = good_manifest();
    for (auto& p : m.packages) {
        if (p.id == "slots_loader") p.version = "1.26.1";
        if (p.id == "color_mod") p.version = "0.26.1";
        if (p.id == "native_core") p.version = "0.9.10";
        if (p.id == "recording_manager") p.version = "2.3.0";
        if (p.id == "profile_mod") p.version = "1.1.0";
    }
    Plan plan = make_plan(m, inst, false, "");
    check(plan.items.size() == 2, "two offered (slots 1.26.0 -> 1.26.1, colour 0.26.0 -> 0.26.1): " + std::to_string(plan.items.size()));
    if (plan.items.size() == 2)
        check(plan.items[0].pkg.id == "slots_loader" && plan.items[0].from == "1.26.0" && plan.items[1].pkg.id == "color_mod", "the right two");
    bool crsm_note = false;
    for (auto& n : plan.notes) crsm_note |= n.find("recording_manager") != std::string::npos;
    check(crsm_note, "the Recording Manager without a version: noted, not offered");
    // older or equal never offered (a developer's newer build is never nagged)
    reports["slots_loader"] = "1.27.0-dev";
    reports["color_mod"] = "0.26.1";
    plan = make_plan(m, detect_installed(root, reader), false, "");
    check(plan.items.empty(), "a newer local build and an equal one: nothing");
    reports["slots_loader"] = "1.26.0";
    reports["color_mod"] = "0.26.0";
    // the Slotsloader Manager owns the Slots Loader
    plan = make_plan(m, detect_installed(root, reader), true, "");
    check(plan.items.size() == 1 && plan.items[0].pkg.id == "color_mod", "manager mode: the Slots Loader left out");
    // ignored
    plan = make_plan(m, detect_installed(root, reader), false, "1.30.1");
    check(plan.items.empty(), "the ignored release: nothing");
    plan = make_plan(m, detect_installed(root, reader), false, "1.30.0");
    check(plan.items.size() == 2, "a later release than the ignored one: asked again");
    // a package new in the release (Training Lab, 1.52.0): never installed by the updater, updated once its DLL is there
    {
        bool tl_item = false, tl_note = false;
        plan = make_plan(m, detect_installed(root, reader), false, "");
        for (auto& it : plan.items) tl_item |= it.pkg.id == "training_lab";
        for (auto& n : plan.notes) tl_note |= n.find("training_lab") != std::string::npos;
        check(!tl_item && !tl_note && plan.items.size() == 2, "training_lab in the manifest, not installed: not offered, no note");
        put(join(root, "reframework/plugins/SF6_TrainingLab.dll"), "tl");
        reports["training_lab"] = "1.0.0";
        for (auto& p : m.packages) if (p.id == "training_lab") p.version = "1.0.1";
        plan = make_plan(m, detect_installed(root, reader), false, "");
        tl_item = false;
        for (auto& it : plan.items) tl_item |= it.pkg.id == "training_lab" && it.from == "1.0.0" && it.pkg.version == "1.0.1";
        check(tl_item && plan.items.size() == 3, "training_lab installed at 1.0.0, 1.0.1 out: offered with the others");
        reports["training_lab"] = "1.0.1";
        plan = make_plan(m, detect_installed(root, reader), false, "");
        tl_item = false;
        for (auto& it : plan.items) tl_item |= it.pkg.id == "training_lab";
        check(!tl_item, "training_lab current: not offered");
        DeleteFileW(join(root, "reframework/plugins/SF6_TrainingLab.dll").c_str());
        reports.erase("training_lab");
        for (auto& p : m.packages) if (p.id == "training_lab") p.version = "9.9.9";
    }

    // manager mode read from the Manager's list, as the plugin reads it
    check(!manager_mode(root), "no list: not manager mode");
    const std::string list = "{\"format\": \"sf6-manager-installs-1\", \"mods\": [{\"enabled\": true, \"files\": [{\"path\": \"reframework\\\\plugins\\\\SF6_CostumeSlotsNative.dll\", \"size\": 6}]}]}";
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), list);
    check(manager_mode(root), "the Manager's list holds the plugin at its size: manager mode");
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin, replaced since");
    check(!manager_mode(root), "the plugin replaced since: not manager mode");
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), "{ broken");
    check(!manager_mode(root), "a broken list: not manager mode");

    // any package the Manager installed is the Manager's (the Native Core beside a loader it did not install)
    for (auto& p : m.packages)
        if (p.id == "native_core") p.version = "0.9.11";
    plan = make_plan(m, detect_installed(root, reader), manager_mode(root), "");
    check(plan.items.size() == 3, "no list: the core offered with the two others: " + std::to_string(plan.items.size()));
    const std::string core_rel = "reframework/plugins/sf6core_native.dll";
    const std::string core_list = "{\"format\": \"sf6-manager-installs-1\", \"mods\": [{\"enabled\": true, \"files\": [{\"path\": \"Reframework\\\\Plugins\\\\SF6Core_Native.dll\", \"size\": 4}]}]}";
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), core_list);
    check(manager_lists(root, core_rel) && !manager_mode(root), "the Manager's list holds the core at its size, not the plugin");
    plan = make_plan(m, detect_installed(root, reader), manager_mode(root), "");
    check(plan.items.size() == 3, "the Manager's core beside a loader it did not install: not manager mode, offered as always: " + std::to_string(plan.items.size()));
    // manager mode (the list holds the plugin too): the Manager's core is left out with the loader
    const std::string both_list = "{\"format\": \"sf6-manager-installs-1\", \"mods\": [{\"enabled\": true, \"files\": [{\"path\": \"reframework/plugins/SF6_CostumeSlotsNative.dll\", \"size\": 6}, "
                                  "{\"path\": \"Reframework\\\\Plugins\\\\SF6Core_Native.dll\", \"size\": 4}]}]}";
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), both_list);
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin");      // the size the list gives again (replaced above)
    check(manager_mode(root) && manager_lists(root, core_rel), "the Manager's list holds the plugin and the core");
    plan = make_plan(m, detect_installed(root, reader), manager_mode(root), "");
    bool core_offered = false, core_note = false;
    for (auto& it : plan.items) core_offered |= it.pkg.id == "native_core";
    for (auto& n : plan.notes) core_note |= n.find("native_core: installed by the Slotsloader Manager") != std::string::npos;
    check(plan.items.size() == 1 && plan.items[0].pkg.id == "color_mod" && !core_offered && core_note, "manager mode: the Manager's core left out and noted with the loader, the Color Mod offered");
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), core_list);
    put(join(root, core_rel), "core, replaced since");
    check(!manager_lists(root, core_rel), "the core replaced since: no longer the Manager's");
    put(join(root, core_rel), "core");
    std::string off_list = core_list;
    off_list.replace(off_list.find("\"enabled\": true"), 15, "\"enabled\": false");
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), off_list);
    check(!manager_lists(root, core_rel), "a mod turned off in the Manager claims nothing");
    check(!manager_lists(root, "reframework/plugins/not_there.dll"), "a file that is not there: not the Manager's");

    // the list gives each file's sha256 (the Manager writes it; older Managers did not): size and sha256 must both match
    const std::string plugin_sha = "5e689e2b01672bf33996e75d5e372ff60c536ce1599a1458e867cd8f4bef5160";   // of "plugin"
    const std::string core_sha = "0d45f5fd462b8c70bffb10021ac1bcff3f58f29b1faf7568595095427d42812c";     // of "core"
    const std::string sha_list = "{\"format\": \"sf6-manager-installs-1\", \"mods\": [{\"enabled\": true, \"files\": ["
                                 "{\"path\": \"reframework/plugins/SF6_CostumeSlotsNative.dll\", \"size\": 6, \"sha256\": \"" + plugin_sha + "\"}, "
                                 "{\"path\": \"reframework/plugins/sf6core_native.dll\", \"size\": 4, \"sha256\": \"" + core_sha + "\"}]}]}";
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), sha_list);
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin");
    std::string why;
    check(manager_mode(root, &why) && why.find("size and sha256 matched") != std::string::npos, "sha256 in the list, the same plugin: manager mode (" + why + ")");
    check(manager_lists(root, core_rel), "sha256 in the list, the same core: the Manager's");
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "PLUGIN");   // same size, other bytes: put back by hand or by Fluffy
    check(!manager_mode(root, &why) && why.find("sha256 differs") != std::string::npos, "same size, other sha256: not manager mode (" + why + ")");
    plan = make_plan(m, detect_installed(root, reader), manager_mode(root), "");
    bool loader_offered = false;
    for (auto& it : plan.items) loader_offered |= it.pkg.id == "slots_loader";
    check(loader_offered, "same size, other sha256: the Slots Loader offered as always");
    put(join(root, core_rel), "CORE");
    check(!manager_lists(root, core_rel), "the core at the listed size with other bytes: not the Manager's");
    put(join(root, core_rel), "core");
    std::string upper_list = sha_list;
    for (size_t at = upper_list.find(plugin_sha), i = 0; i < plugin_sha.size(); ++i) upper_list[at + i] = (char)std::toupper((unsigned char)upper_list[at + i]);
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), upper_list);
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin");
    check(manager_mode(root), "a sha256 in capitals: still the same file");
    put(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json"), both_list);   // no sha256: the size alone, as before
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "PLUGIN");
    check(manager_mode(root, &why) && why.find("no sha256") != std::string::npos, "no sha256 in the list: the size alone decides, as before (" + why + ")");
    check(manager_lists(root, core_rel), "no sha256 in the list: the core at its size is the Manager's, as before");
    std::filesystem::remove(std::filesystem::path(join(root, "reframework/data/SF6_Costumes_Data/manager_installs.json")));
    check(!manager_mode(root, &why) && why.empty(), "no list: nothing to log");
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin");
}

// ---- zip entries ----
static void test_entries() {
    struct Case { const char* name; Entry want; };
    const Case cases[] = {
        { "modinfo.ini", Entry::Skip }, { "README.txt", Entry::Skip },
        { "amd_ags_x64.dll", Entry::File }, { "amd_ags_x64_real.dll", Entry::File }, { "SF6_SlotsClean.exe", Entry::File },
        { "reframework/plugins/SF6_ColorModNative.dll", Entry::File },
        { "reframework/data/SF6_NativeLocale_data/locale.json", Entry::File },
        { "reframework/data/SF6_Costumes_Data/loader/static/esf.scn.20", Entry::File },
        { "reframework/data/SF6_CRSMNative_data/settings.json", Entry::KeepIfPresent },
        { "reframework/costume_mods/LISEZMOI.txt", Entry::File }, { "reframework/costume_mods/SF6_CostumeAudit.bat", Entry::File },
        { "reframework/costume_mods/Ryu/", Entry::Dir }, { "reframework/color_mods/all_chars/", Entry::Dir }, { "reframework/stage_mods/README.txt", Entry::File },
        { "reframework/data/SF6_Update_data/", Entry::Refuse }, { "reframework/data/SF6_Update_data/state.json", Entry::Refuse },
        { "reframework/costume_mods/settings.ini", Entry::KeepIfPresent },
        // zip slip and friends
        { "../evil.dll", Entry::Refuse }, { "..\\evil.dll", Entry::Refuse }, { "reframework/plugins/../../evil.dll", Entry::Refuse },
        { "reframework/../../evil.dll", Entry::Refuse }, { "reframework/data/x/../../../evil.dll", Entry::Refuse },
        { "/evil.dll", Entry::Refuse }, { "\\evil.dll", Entry::Refuse }, { "C:/Windows/evil.dll", Entry::Refuse }, { "C:evil.dll", Entry::Refuse },
        { "\\\\server\\share\\evil.dll", Entry::Refuse }, { "reframework/plugins/x.dll:stream", Entry::Refuse },
        { "reframework/plugins/./x.dll", Entry::Refuse }, { "reframework//plugins/x.dll", Entry::Refuse },
        { "reframework/plugins/x.dll.", Entry::Refuse }, { "reframework/plugins/x.dll ", Entry::Refuse },
        { "reframework/data/x/CON", Entry::Refuse }, { "reframework/data/x/nul.txt", Entry::Refuse }, { "reframework/data/x/COM1.json", Entry::Refuse },
        { "reframework/data/x/a\x01.txt", Entry::Refuse }, { "reframework/data/x/a?.txt", Entry::Refuse },
        // outside the known roots
        { "dinput8.dll", Entry::Refuse }, { "StreetFighter6.exe", Entry::Refuse }, { "steam_api64.dll", Entry::Refuse }, { "re_chunk_000.pak", Entry::Refuse },
        { "natives/stm/x.pak", Entry::Refuse }, { "reframework/autorun/x.lua", Entry::Refuse }, { "reframework/plugins/x.exe", Entry::Refuse },
        { "reframework/plugins/sub/x.dll", Entry::Refuse }, { "reframework/x.dll", Entry::Refuse }, { "reframework/data/x.json", Entry::Refuse },
        { "reframework/data/SF6_Community_data/identity.json", Entry::Refuse },
        { "reframework/costume_mods/Ryu/mod.zip", Entry::Refuse }, { "reframework/costume_mods/Ryu/sub/", Entry::Refuse },
        { "reframework/data/x/a.dll.old-1.0", Entry::Refuse }, { "", Entry::Refuse }, { "a/", Entry::Refuse },
    };
    for (auto& c : cases) {
        const EntryRule r = classify_entry(c.name);
        check(r.kind == c.want, std::string("entry \"") + c.name + "\": got " + std::to_string((int)r.kind) + " " + r.why);
    }
    check(classify_entry(std::string(201, 'a')).kind == Entry::Refuse, "a name over 200 characters");
    check(classify_entry("reframework/data/a/b/c/d/e/f/g.txt").kind == Entry::Refuse, "9 levels");
}

// A zip of (name, data); names with "@@" are patched afterwards to start with '/' (miniz refuses to write one)
static std::wstring make_zip(const std::wstring& path, const std::vector<std::pair<std::string, std::string>>& entries) {
    mz_zip_archive z{};
    mz_zip_writer_init_heap(&z, 0, 0);
    for (auto& e : entries) mz_zip_writer_add_mem(&z, e.first.c_str(), e.second.data(), e.second.size(), (mz_uint)MZ_DEFAULT_COMPRESSION);
    void* buf = nullptr;
    size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&z, &buf, &size);
    std::string data(static_cast<const char*>(buf), size);
    mz_free(buf);
    mz_zip_writer_end(&z);
    for (size_t at; (at = data.find("@@")) != std::string::npos;) data.replace(at, 2, "/x");
    put(path, data);
    return path;
}

static void test_extract() {
    const std::wstring dir = g_work + L"\\extract";
    remove_tree(dir);
    const std::wstring tree = dir + L"\\tree";
    Staged st;
    std::string why;
    const std::vector<std::pair<std::string, std::string>> ok_entries = {
        { "modinfo.ini", "name=x" }, { "README.txt", "readme" }, { "amd_ags_x64.dll", "proxy" }, { "reframework/plugins/A.dll", "a" },
        { "reframework/costume_mods/Ryu/", "" }, { "reframework/data/Pkg_data/locale.json", "{}" }, { "reframework/data/SF6_CRSMNative_data/settings.json", "{}" },
        { "reframework/data/Pkg_data/caf\xc3\xa9.txt", "utf8 name" },
    };
    check(extract_zip(make_zip(dir + L"\\ok.zip", ok_entries), tree, "pkg", "1.0", &st, &why), "a good zip: " + why);
    check(st.files.size() == 5 && st.dirs.size() == 1, "5 files, 1 folder (modinfo.ini and README.txt skipped): " + std::to_string(st.files.size()));
    check(!exists(join(tree, "modinfo.ini")) && get(join(tree, "reframework/plugins/A.dll")) == "a", "the files staged");
    check(exists(join(tree, "reframework/data/Pkg_data/caf\xc3\xa9.txt")), "a UTF-8 name staged");
    bool keep = false;
    for (auto& f : st.files) keep |= f.kind == Entry::KeepIfPresent;
    check(keep, "settings.json staged as the player's");

    // hostile zips: refused, and nothing of them written
    const std::vector<std::vector<std::pair<std::string, std::string>>> bad = {
        { { "reframework/plugins/A.dll", "a" }, { "../evil.dll", "x" } },
        { { "reframework/plugins/A.dll", "a" }, { "reframework/plugins/../../../evil.dll", "x" } },
        { { "reframework/plugins/A.dll", "a" }, { "..\\..\\evil.dll", "x" } },
        { { "reframework/plugins/A.dll", "a" }, { "C:\\Windows\\evil.dll", "x" } },
        { { "reframework/plugins/A.dll", "a" }, { "@@evil.dll", "x" } },                         // "/xevil.dll": an absolute path
        { { "reframework/plugins/A.dll", "a" }, { "reframework/autorun/evil.lua", "x" } },
        { { "reframework/plugins/A.dll", "a" }, { "dinput8.dll", "x" } },
        { { "reframework/plugins/A.dll", "a" }, { "reframework/plugins/a.DLL", "x" } },          // the same file twice (case)
        { { "reframework/plugins/A.dll", "a" }, { "reframework/costume_mods/Ryu/mod.zip", "x" } },
        { { "reframework/plugins/A.dll", "a" }, { "reframework/data/SF6_Community_data/identity.json", "x" } },
    };
    int k = 0;
    for (auto& entries : bad) {
        const std::wstring t = dir + L"\\bad" + std::to_wstring(k) + L"_tree";
        Staged s2;
        const bool got = extract_zip(make_zip(dir + L"\\bad" + std::to_wstring(k) + L".zip", entries), t, "pkg", "1.0", &s2, &why);
        check(!got, "hostile zip " + std::to_string(k) + " refused");
        check(!exists(t) && s2.files.empty(), "hostile zip " + std::to_string(k) + ": nothing staged (" + why + ")");
        ++k;
    }
    check(!exists(g_work + L"\\evil.dll") && !exists(dir + L"\\evil.dll"), "no evil.dll anywhere");
    check(!extract_zip(dir + L"\\none.zip", tree, "pkg", "1.0", &st, &why), "a missing zip");
    put(dir + L"\\junk.zip", "PK not really");
    check(!extract_zip(dir + L"\\junk.zip", tree, "pkg", "1.0", &st, &why), "not a zip");
    // one file of a zip's root (a tool's program)
    {
        const std::wstring z = make_zip(dir + L"\\tool.zip", { { "modinfo.ini", "name=x" }, { "README.txt", "readme" },
                                                                 { "sub/SF6_ModSorter.exe", "in a folder" }, { "SF6_ModSorter.exe", "the program" } });
        const std::wstring out = dir + L"\\one\\SF6_ModSorter.exe.new";
        fs::create_directories(fs::path(out).parent_path());
        check(extract_one(z, "SF6_ModSorter.exe", out, &why) && get(out) == "the program", "one file taken out of a zip: " + why);
        check(extract_one(z, "sf6_modsorter.EXE", out, &why) && get(out) == "the program", "its name whatever the case");
        check(snapshot(dir + L"\\one").size() == 1, "nothing else written");
        check(!extract_one(z, "Other.exe", dir + L"\\one\\o.exe", &why) && !exists(dir + L"\\one\\o.exe"), "a file the zip does not hold");
        check(!extract_one(dir + L"\\none.zip", "SF6_ModSorter.exe", dir + L"\\one\\o.exe", &why), "no zip");
        put(dir + L"\\junk.zip", "this is no zip");
        check(!extract_one(dir + L"\\junk.zip", "SF6_ModSorter.exe", dir + L"\\one\\o.exe", &why), "not a zip");
        const std::wstring twice = make_zip(dir + L"\\twice.zip", { { "A.exe", "one" }, { "a.exe", "two" } });
        check(!extract_one(twice, "A.exe", dir + L"\\one\\o.exe", &why) && !exists(dir + L"\\one\\o.exe"), "the same name twice: refused");
        const std::wstring empty = make_zip(dir + L"\\empty.zip", { { "A.exe", "" } });
        check(!extract_one(empty, "A.exe", dir + L"\\one\\o.exe", &why), "an empty program: refused");
    }
}

// ---- the swap ----
static void make_game(const std::wstring& root) {
    remove_tree(root);
    put(join(root, "amd_ags_x64.dll"), "proxy old");
    put(join(root, "reframework/plugins/A.dll"), "A old");
    put(join(root, "reframework/plugins/B.dll"), "B same");
    put(join(root, "reframework/data/Pkg_data/locale.json"), "locale old");
    put(join(root, "reframework/data/SF6_CRSMNative_data/settings.json"), "the player's settings");
    put(join(root, "reframework/data/Pkg_data/user_state.json"), "not shipped: untouched");
    put(join(root, "reframework/costume_mods/Ryu/my_mod.zip"), "the player's mod");
}
static Staged make_tree(const std::wstring& tree) {
    remove_tree(tree);
    Staged st;
    auto add = [&](const std::string& rel, const std::string& data, Entry kind = Entry::File) {
        put(join(tree, rel), data);
        st.files.push_back({ rel, kind, "pkg", "1.0.0" });
    };
    add("amd_ags_x64.dll", "proxy new");
    add("reframework/plugins/A.dll", "A new");
    add("reframework/plugins/B.dll", "B same");
    add("reframework/plugins/C.dll", "C added");
    add("reframework/data/Pkg_data/locale.json", "locale new");
    add("reframework/data/SF6_CRSMNative_data/settings.json", "shipped defaults", Entry::KeepIfPresent);
    st.dirs = { "reframework/costume_mods/Ryu", "reframework/costume_mods/Ken" };
    return st;
}

static void test_swap() {
    const std::wstring root = g_work + L"\\swap_game", tree = g_work + L"\\swap_tree", journal = g_work + L"\\swap_journal.json";
    // every step failing in turn: the game folder exactly as before
    for (int fail = 0; fail < 4; ++fail) {
        make_game(root);
        const auto before = snapshot(root);
        const Staged st = make_tree(tree);
        const SwapResult r = swap_in(root, tree, st, journal, fail);
        check(!r.ok, "failure at step " + std::to_string(fail) + ": reported");
        const auto after = snapshot(root);
        check(after == before, "failure at step " + std::to_string(fail) + ": the game folder unchanged (" + r.why + ")");
        check(!exists(journal), "failure at step " + std::to_string(fail) + ": the journal removed");
        check(get(join(tree, "reframework/plugins/A.dll")) == "A new", "failure at step " + std::to_string(fail) + ": the new file back in the staging tree");
    }
    // a file the game holds open without sharing (a file in use): the swap stops and puts everything back
    {
        make_game(root);
        const Staged st = make_tree(tree);
        HANDLE h = CreateFileW(join(root, "reframework/data/Pkg_data/locale.json").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        const auto before = snapshot(root);   // (the locked file reads as empty in both snapshots)
        const SwapResult r = swap_in(root, tree, st, journal);
        const auto after = snapshot(root);
        CloseHandle(h);
        check(!r.ok && after == before, "a locked file: nothing changed (" + r.why + ")");
    }
    // success
    make_game(root);
    const Staged st = make_tree(tree);
    const SwapResult r = swap_in(root, tree, st, journal);
    check(r.ok, "the swap: " + r.why);
    check(r.replaced == 3 && r.added == 1 && r.same == 1 && r.kept == 1, "3 replaced, 1 added, 1 unchanged, 1 kept: " + std::to_string(r.replaced) + " " +
          std::to_string(r.added) + " " + std::to_string(r.same) + " " + std::to_string(r.kept));
    check(get(join(root, "amd_ags_x64.dll")) == "proxy new" && get(join(root, "reframework/plugins/A.dll")) == "A new" &&
          get(join(root, "reframework/plugins/C.dll")) == "C added" && get(join(root, "reframework/data/Pkg_data/locale.json")) == "locale new", "the new files in place");
    check(get(join(root, "reframework/plugins/A.dll.old-1.0.0")) == "A old" && get(join(root, "amd_ags_x64.dll.old-1.0.0")) == "proxy old", "the old ones kept as .old-<version>");
    check(!exists(join(root, "reframework/plugins/B.dll.old-1.0.0")), "an unchanged file not touched");
    check(get(join(root, "reframework/data/SF6_CRSMNative_data/settings.json")) == "the player's settings", "the player's settings kept");
    check(get(join(root, "reframework/data/Pkg_data/user_state.json")) == "not shipped: untouched" && get(join(root, "reframework/costume_mods/Ryu/my_mod.zip")) == "the player's mod",
          "the player's files untouched");
    check(exists(join(root, "reframework/costume_mods/Ken")), "a missing folder made");
    check(!exists(journal), "the journal removed");
    // a second update of the same file: the next free name
    {
        Staged st2 = make_tree(tree);
        put(join(tree, "reframework/plugins/A.dll"), "A newer");
        const SwapResult r2 = swap_in(root, tree, st2, journal);
        check(r2.ok && get(join(root, "reframework/plugins/A.dll.old-1.0.0.1")) == "A new", "a taken backup name: .1");
    }
    // the clean-up: only the backups named, only old copies
    {
        std::string l;
        std::vector<std::string> list = r.backups;
        list.push_back("reframework/plugins/A.dll");                   // not a backup name: never deleted
        list.push_back("dinput8.dll.old-1.0");                         // not a path a package writes: never deleted
        put(join(root, "dinput8.dll.old-1.0"), "x");
        const auto left = cleanup_backups(root, list, &l);
        check(left.empty(), "the clean-up: " + l);
        check(!exists(join(root, "reframework/plugins/A.dll.old-1.0.0")) && !exists(join(root, "amd_ags_x64.dll.old-1.0.0")), "the old copies deleted");
        check(exists(join(root, "reframework/plugins/A.dll")) && exists(join(root, "dinput8.dll.old-1.0")), "nothing else deleted");
        // a backup still in use (opened without delete sharing): kept for the next start
        put(join(root, "reframework/plugins/D.dll.old-1.0"), "in use");
        HANDLE h = CreateFileW(join(root, "reframework/plugins/D.dll.old-1.0").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        const auto left2 = cleanup_backups(root, { "reframework/plugins/D.dll.old-1.0" }, &l);
        CloseHandle(h);
        check(left2.size() == 1, "a backup in use: kept for the next start");
    }
}

// A swap stopped in the middle (the game crashed): undone at the next start
static void test_journal() {
    const std::wstring root = g_work + L"\\journal_game", tree = g_work + L"\\journal_tree", journal = g_work + L"\\journal.json";
    make_game(root);
    const auto before = snapshot(root);
    const Staged st = make_tree(tree);
    // the steps the swap would take, done by hand up to the middle: A renamed and replaced, the proxy renamed only, C added
    std::string esc;
    for (char c : narrow(tree)) { esc += c; if (c == '\\') esc += '\\'; }
    put(journal, "{\"format\":\"sf6suite-swap-1\",\"tree\":\"" + esc + "\",\"steps\":["
                 "{\"target\":\"amd_ags_x64.dll\",\"backup\":\"amd_ags_x64.dll.old-1.0.0\"},"
                 "{\"target\":\"reframework/plugins/A.dll\",\"backup\":\"reframework/plugins/A.dll.old-1.0.0\"},"
                 "{\"target\":\"reframework/plugins/C.dll\",\"backup\":\"\"},"
                 "{\"target\":\"reframework/data/Pkg_data/locale.json\",\"backup\":\"reframework/data/Pkg_data/locale.json.old-1.0.0\"}]}");
    MoveFileW(join(root, "amd_ags_x64.dll").c_str(), join(root, "amd_ags_x64.dll.old-1.0.0").c_str());
    MoveFileW(join(root, "reframework/plugins/A.dll").c_str(), join(root, "reframework/plugins/A.dll.old-1.0.0").c_str());
    MoveFileW(join(tree, "reframework/plugins/A.dll").c_str(), join(root, "reframework/plugins/A.dll").c_str());
    MoveFileW(join(tree, "reframework/plugins/C.dll").c_str(), join(root, "reframework/plugins/C.dll").c_str());
    std::string l;
    check(recover_journal(root, journal, &l), "a journal found");
    const auto after = snapshot(root);
    check(after == before, "the half-done swap undone: " + l);
    check(!exists(journal), "the journal removed");
    check(!recover_journal(root, journal, &l), "no journal: nothing");
}

// ---- the state: the ignored release, the off switch, unknown keys kept ----
static void test_state() {
    State s = parse_state("");
    check(s.check && s.ignored.empty() && s.cleanup.empty(), "no file: on, nothing ignored");
    s = parse_state("{\"check_for_updates\": false, \"ignored_suite_version\": \"1.30.1\", \"my_note\": \"keep me\", \"pending_cleanup\": [\"a.dll.old-1\", 5]}");
    check(!s.check && s.ignored == "1.30.1" && s.cleanup.size() == 1, "read back");
    s.ignored = "1.31.0";
    const std::string out = state_json(s);
    const State t = parse_state(out);
    check(!t.check && t.ignored == "1.31.0" && out.find("keep me") != std::string::npos, "written back with the player's own keys");
    check(parse_state("{\"check_for_updates\": \"no\"}").check, "a wrong type: the default (on)");
    check(parse_state("[1,2]").check && parse_state("garbage").check, "garbage: the defaults");
    {   // a big update (1.73.7: 556 files replaced): every old copy stays listed through a read and a write
        State big;
        for (int i = 0; i < 600; ++i) big.cleanup.push_back("reframework/data/SF6_CustomTrials_data/Ryu/" + std::to_string(i) + ".json.old-1.2.5");
        const State back = parse_state(state_json(big));
        check(back.cleanup.size() == 600 && back.cleanup.back() == big.cleanup.back(), "600 old copies listed: all read back (256 before 1.73.7)");
    }
    // through the file, as the host does
    const Paths p(g_work + L"\\state_game");
    remove_tree(p.root);
    check(update_state(p, [](State& st) { st.ignored = "1.30.1"; }), "state.json written");
    check(load_state(p).ignored == "1.30.1" && load_state(p).check, "the ignored release remembered");
    put(p.state, "{\"check_for_updates\": false}");
    check(update_state(p, [](State& st) { st.ignored = "1.30.2"; }) && !load_state(p).check, "the player's off switch kept when the module writes");

    // the Slotsloader Manager's installs: nothing is fetched from the game unless the player asks for it
    std::string why;
    check(check_allowed(parse_state(""), false, &why) && why.empty(), "not manager mode: checked");
    check(!check_allowed(parse_state(""), true, &why) && why.find("Slotsloader Manager") != std::string::npos, "manager mode: off, and the log says why");
    check(check_allowed(parse_state("{\"check_in_manager_mode\": true}"), true, nullptr), "manager mode, asked for: checked");
    check(!check_allowed(parse_state("{\"check_for_updates\": false, \"check_in_manager_mode\": true}"), true, &why) && why.find("check_for_updates") != std::string::npos,
          "the off switch wins");
    check(!check_allowed(parse_state("{\"check_for_updates\": false}"), false, nullptr), "the off switch, not manager mode: off as before");
    check(!check_allowed(parse_state("{\"check_in_manager_mode\": \"yes\"}"), true, nullptr), "a wrong type: the default (off in manager mode)");
    s = parse_state("{\"check_in_manager_mode\": true}");
    s.ignored = "1.31.0";
    check(parse_state(state_json(s)).check_managed, "the player's key kept when the module writes");
}

// ---- the restart's waiter: run for real against a short process, with a marker file instead of Steam ----
static void test_waiter() {
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring cmd = waiter_command(sys, 1234, L"StreetFighter6.exe", L"start \"\" \"steam://rungameid/1364780\"");
    check(cmd.find(L"PID eq 1234") != std::wstring::npos && cmd.find(L"IMAGENAME eq StreetFighter6.exe") != std::wstring::npos &&
          cmd.find(L"steam://rungameid/1364780") != std::wstring::npos && cmd.find(L"(1,1,120)") != std::wstring::npos, "the waiter's command line");
    // a process that lives ~3 s (ping), the marker written once it is gone
    const std::wstring marker = g_work + L"\\waiter_marker.txt";
    DeleteFileW(marker.c_str());
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring pcmd = std::wstring(sys) + L"\\PING.EXE -n 4 127.0.0.1";
    if (!CreateProcessW(nullptr, pcmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { check(false, "ping started"); return; }
    std::string why;
    const ULONGLONG t0 = GetTickCount64();
    check(start_waiter_with(pi.dwProcessId, L"PING.EXE", L"echo restarted> \"" + marker + L"\"", &why), "the waiter started: " + why);
    bool early = false;
    while (GetTickCount64() - t0 < 30000 && !exists(marker)) {
        if (WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT && exists(marker)) early = true;
        Sleep(200);
    }
    const DWORD alive = WaitForSingleObject(pi.hProcess, 0);
    check(alive == WAIT_OBJECT_0, "the process ended");
    check(exists(marker) && !early, "the marker written after the process ended, not before");
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

// ---- a package's version read from its DLL's file (the mod sorter: the game closed, nothing loaded) ----
// A small PE32+ image: one section at 0x1000 (file 0x200) with the export directory, the export's code and its string
static std::string pe_image(const std::string& export_name, const std::string& version, int shape) {
    std::string b(0x400, '\0');
    auto u16 = [&](size_t o, uint16_t v) { std::memcpy(&b[o], &v, 2); };
    auto u32 = [&](size_t o, uint32_t v) { std::memcpy(&b[o], &v, 4); };
    auto raw = [](uint32_t rva) { return size_t(rva - 0x1000 + 0x200); };
    u16(0, 0x5A4D); u32(0x3C, 0x40); u32(0x40, 0x00004550);
    u16(0x44, 0x8664); u16(0x46, 1); u16(0x54, 240);                    // machine, one section, the optional header's size
    u16(0x58, 0x20B); u32(0x58 + 108, 16); u32(0x58 + 112, 0x1000); u32(0x58 + 116, 40);
    const size_t row = 0x58 + 240;
    u32(row + 8, 0x200); u32(row + 12, 0x1000); u32(row + 16, 0x200); u32(row + 20, 0x200);
    u32(raw(0x1000) + 20, 1); u32(raw(0x1000) + 24, 1); u32(raw(0x1000) + 28, 0x1040); u32(raw(0x1000) + 32, 0x1044); u32(raw(0x1000) + 36, 0x1048);
    u32(raw(0x1040), shape == 1 ? 0x1070 : 0x1080);                     // shape 1: the export is a jmp to the code
    u32(raw(0x1044), 0x1050);
    std::memcpy(&b[raw(0x1050)], export_name.c_str(), export_name.size() + 1);
    const unsigned char jmp[5] = { 0xE9, 0x0B, 0, 0, 0 };               // 0x1070 + 5 + 0x0B = 0x1080
    std::memcpy(&b[raw(0x1070)], jmp, 5);
    const unsigned char lea[8] = { 0x48, 0x8D, 0x05, 0x19, 0, 0, 0, 0xC3 };   // 0x1080 + 7 + 0x19 = 0x10A0
    std::memcpy(&b[raw(0x1080)], lea, 8);
    if (shape == 2) b[raw(0x1080) + 1] = char(0x8B);                    // shape 2: a mov, not the lea
    std::memcpy(&b[raw(0x10A0)], version.data(), version.size());       // shape 3: no end within 32 characters
    if (shape == 3) std::memset(&b[raw(0x10A0)], '1', 0x60);
    return b;
}

static void test_pe() {
    const std::string name = "sf6suite_package_version";
    const std::string good = pe_image(name, "1.27.0", 0);
    check(image_package_version(good) == "1.27.0", "the version of a DLL's file: " + image_package_version(good));
    check(image_package_version(pe_image(name, "0.9.11", 1)) == "0.9.11", "the export a jmp to its code");
    check(image_package_version(pe_image(name, "2.2.10-beta", 0)) == "2.2.10-beta", "a suffix");
    check(image_package_version(pe_image("sf6suite_updater_rank", "1.27.0", 0)).empty(), "no such export: nothing");
    check(image_package_version(pe_image(name + "2", "1.27.0", 0)).empty(), "a longer export name: nothing");
    check(image_package_version(pe_image(name, "hello", 0)).empty(), "not a version: nothing");
    check(image_package_version(pe_image(name, "1.27.0", 2)).empty(), "another code shape: nothing");
    check(image_package_version(pe_image(name, "1", 3)).empty(), "a string without its end: nothing");
    check(image_package_version("").empty() && image_package_version("MZ").empty(), "not an image: nothing");
    bool cut_ok = true;
    for (size_t n = 0; n < good.size(); ++n) {                          // every cut of the file: no read outside it
        const std::string v = image_package_version(good.substr(0, n));
        cut_ok = cut_ok && (v.empty() || v == "1.27.0");
    }
    check(cut_ok, "a cut file: nothing, or the version when all it needs is there");
    std::string wild = good;
    for (size_t o : { size_t(0x3C), size_t(0x58 + 112), size_t(0x58 + 240 + 12), size_t(0x58 + 240 + 20), size_t(0x21C), size_t(0x220), size_t(0x240), size_t(0x244), size_t(0x283) }) {
        std::string w = good;
        const uint32_t big = 0xFFFFFFF0u;
        std::memcpy(&w[o], &big, 4);
        check(image_package_version(w).empty(), "an offset out of the file at " + std::to_string(o) + ": nothing");
    }
    const std::wstring f = g_work + L"\\pe_test.dll";
    put(f, good);
    check(file_package_version(f) == "1.27.0", "read from a file");
    check(file_package_version(g_work + L"\\no_such.dll").empty(), "no file: nothing");
}

// ---- the boxes' texts ----
static void test_texts() {
    Plan plan;
    plan.suite = "1.31.0";
    ManifestPackage a, b;
    a.name = "SF6 Slots Loader"; a.version = "1.27.0";
    b.name = "SF6 Color Mod"; b.version = "0.27.0";
    plan.items = { { a, "1.26.1" }, { b, "0.26.1" } };
    const std::string en = text::offer("en", plan), fr = text::offer("fr", plan);
    check(en.find("SF6 OVERDRIVE EDITION 1.31.0 is out") == 0, "English offer: " + en);
    check(en.find("SF6 Slots Loader 1.26.1 -> 1.27.0\nSF6 Color Mod 0.26.1 -> 0.27.0") != std::string::npos, "one line per package: " + en);
    check(en.find("(Ignore: never ask again for 1.31.0.)") != std::string::npos, "the release ignored is named, with the button that ignores it");
    check(fr.find("SF6 OVERDRIVE EDITION 1.31.0 est sortie") == 0 && fr.find("SF6 Color Mod 0.26.1 -> 0.27.0") != std::string::npos, "French offer: " + fr);
    check(text::offer("xx", plan) == en, "an unknown language: English");
    check(text::title("ja") != text::title("en") && !text::title("ja").empty(), "Japanese title");
    const std::string blocked = text::failed("en", Fail::Blocked, "SF6_ColorModNative.dll");
    check(blocked.find("Smart App Control blocks SF6_ColorModNative.dll") != std::string::npos, "the blocked file named: " + blocked);
    check(text::failed("fr", Fail::Download, "").find("un téléchargement a échoué") != std::string::npos, "French download failure");
    check(text::done("en").find("Fluffy Mod Manager") != std::string::npos, "the success text names Fluffy once");
    for (const char* l : { "en", "fr", "ja", "zh-Hans", "it", "de", "es", "es-419", "ru", "pl", "pt", "ko", "zh-Hant", "ar" }) {
        const std::string sz = text::show_zip(l), d = text::done(l);
        check(!sz.empty() && sz.size() <= 24 && d.find(sz) != std::string::npos && d.find("Fluffy Mod Manager") != std::string::npos,
              std::string("restart box in ") + l + ": its last line names the third button's word");
    }
    check(text::format("%s and %s, 100%%", { "a" }) == "a and , 100%", "format: a missing argument, a percent");
    for (const char* l : { "en", "fr", "ja", "zh-Hans", "it", "de", "es", "es-419", "ru", "pl", "pt", "ko", "zh-Hant", "ar" }) {
        const std::string t = text::offer(l, plan);
        check(t.find("1.31.0") != std::string::npos && t.find("0.26.1 -> 0.27.0") != std::string::npos && t.find("%s") == std::string::npos,
              std::string("offer in ") + l + ": every slot filled");
        const std::string ign = text::ignore(l);
        check(!ign.empty() && t.find(ign) != std::string::npos, std::string("offer in ") + l + ": its last line names the third button's word");
        check(!text::details(l).empty(), std::string("the Details key's word in ") + l);
    }
    // the Details key's word: the game's own (InputGuideMessage16), never English in another language (11/12: "T Details" in French)
    check(text::details("fr") == "Détails" && text::details("ja") == "詳細" && text::details("en") == "Details",
          "the Details key's word in the game's language: " + text::details("fr"));
    // the ticker's lines while an update installs, and the progress they read
    {
        Progress pr;
        check(pr.percent() == 0, "progress: nothing yet");
        pr.total = 1000; pr.done = 420;
        check(pr.percent() == 42, "progress: 42 %");
        pr.done = 999;
        check(pr.percent() == 99, "progress: never 100 before the end");
        pr.done = 5000;
        check(pr.percent() == 100, "progress: capped at 100");
        pr.total = 0;
        check(pr.percent() == 0, "progress: no total");
        pr.total = (int64_t)60 << 20; pr.done = (int64_t)59 << 20;
        check(pr.percent() == 98, "progress: large sizes");
        pr.step = Progress::Install;
        pr.reset();
        check(pr.step == Progress::Idle && pr.done == 0 && pr.total == 0, "progress: reset");
        const std::string d = text::downloading("en", "1.34.0", 42);
        check(d == "Downloading SF6 OVERDRIVE EDITION 1.34.0: 42 %", "English download line: " + d);
        check(text::installing("en", "1.34.0") == "Installing SF6 OVERDRIVE EDITION 1.34.0...", "English install line");
        for (const char* l : { "en", "fr", "ja", "zh-Hans", "it", "de", "es", "es-419", "ru", "pl", "pt", "ko", "zh-Hant", "ar" }) {
            const std::string dl = text::downloading(l, "1.34.0", 7), in = text::installing(l, "1.34.0");
            check(dl.find("1.34.0") != std::string::npos && dl.find("7") != std::string::npos && dl.find("%s") == std::string::npos &&
                  dl.find("%%") == std::string::npos && dl.find('%') != std::string::npos, std::string("download line in ") + l + ": " + dl);
            check(in.find("1.34.0") != std::string::npos && in.find("%s") == std::string::npos && in != dl, std::string("install line in ") + l + ": " + in);
        }
    }
}

// ---- the zips kept for Fluffy Mod Manager's players: downloads/, previous_version/ ----
static void test_downloads() {
    check(asset_family("SF6_SlotsLoader_v1.27.2.zip") == "sf6_slotsloader", "family: _v1.27.2");
    check(asset_family("SF6_NativeCore_0.9.12.zip") == "sf6_nativecore", "family: _0.9.12");
    check(asset_family("SF6_CRSM_2.2.10.zip") == asset_family("SF6_CRSM_2.2.9.zip"), "family: two versions, one package");
    check(asset_family("SF6_ColorMod_0.26.2.zip") != asset_family("SF6_CRSM_2.2.10.zip"), "family: two packages");
    check(asset_family("SF6_ModSuite_AllInOne_v1.35.0.zip") == "sf6_modsuite_allinone", "family: the AllInOne");
    check(asset_family("Readme.ZIP") == "readme" && asset_family("notes.txt").empty() && asset_family(".zip").empty(), "family: odd names");
    check(asset_family("SF6_Thing_vX.zip") == "sf6_thing_vx", "family: no version, the whole name");

    const std::wstring root = join(g_work, "downloads_game");
    remove_tree(root);
    const Paths p(root);
    const std::wstring from = join(root, "staging_zips");
    auto stage = [&](const std::string& n) { put(join(from, n), "zip " + n); };
    auto kept = [&](const std::wstring& dir) {
        std::vector<std::string> v;
        std::error_code ec;
        for (auto& e : fs::directory_iterator(fs::path(dir), ec))
            if (e.is_regular_file()) v.push_back(narrow(e.path().filename().wstring()));
        std::sort(v.begin(), v.end());
        std::string s;
        for (auto& x : v) s += (s.empty() ? "" : ",") + x;
        return s;
    };
    check(newest_download(p).empty(), "no download yet: nothing to show");
    // the first update: kept, nothing before it
    stage("SF6_SlotsLoader_v1.27.2.zip"); stage("SF6_NativeCore_0.9.12.zip");
    check(keep_downloads(p, { "SF6_SlotsLoader_v1.27.2.zip", "SF6_NativeCore_0.9.12.zip" }, from, nullptr) == 2, "first update: two zips kept");
    check(kept(p.downloads) == "SF6_NativeCore_0.9.12.zip,SF6_SlotsLoader_v1.27.2.zip", "first update: in downloads/ " + kept(p.downloads));
    check(!exists(p.previous), "first update: no previous_version/");
    check(get(join(p.downloads, "SF6_SlotsLoader_v1.27.2.zip")) == "zip SF6_SlotsLoader_v1.27.2.zip", "first update: the zip itself");
    check(!exists(join(from, "SF6_SlotsLoader_v1.27.2.zip")), "first update: moved, not copied");
    // the second: the Slots Loader's old zip goes to previous_version/, the Native Core's stays (not in this update)
    Sleep(20);
    stage("SF6_SlotsLoader_v1.27.3.zip");
    check(keep_downloads(p, { "SF6_SlotsLoader_v1.27.3.zip" }, from, nullptr) == 1, "second update: one zip kept");
    check(kept(p.downloads) == "SF6_NativeCore_0.9.12.zip,SF6_SlotsLoader_v1.27.3.zip", "second update: downloads/ " + kept(p.downloads));
    check(kept(p.previous) == "SF6_SlotsLoader_v1.27.2.zip", "second update: previous_version/ " + kept(p.previous));
    check(newest_download(p) == join(p.downloads, "SF6_SlotsLoader_v1.27.3.zip"), "the newest zip is the one shown");
    // the third: two versions at most, the oldest one gone
    stage("SF6_SlotsLoader_v1.27.4.zip"); stage("SF6_NativeCore_0.9.13.zip");
    check(keep_downloads(p, { "SF6_SlotsLoader_v1.27.4.zip", "SF6_NativeCore_0.9.13.zip" }, from, nullptr) == 2, "third update: two zips kept");
    check(kept(p.downloads) == "SF6_NativeCore_0.9.13.zip,SF6_SlotsLoader_v1.27.4.zip", "third update: downloads/ " + kept(p.downloads));
    check(kept(p.previous) == "SF6_NativeCore_0.9.12.zip,SF6_SlotsLoader_v1.27.3.zip", "third update: previous_version/ " + kept(p.previous));
    // the same release again (a reinstall): the new copy replaces it, previous_version/ unchanged
    put(join(from, "SF6_SlotsLoader_v1.27.4.zip"), "again");
    check(keep_downloads(p, { "SF6_SlotsLoader_v1.27.4.zip" }, from, nullptr) == 1, "the same zip again: kept");
    check(get(join(p.downloads, "SF6_SlotsLoader_v1.27.4.zip")) == "again", "the same zip again: the new copy");
    check(kept(p.previous) == "SF6_NativeCore_0.9.12.zip,SF6_SlotsLoader_v1.27.3.zip", "the same zip again: previous_version/ unchanged");
    // a zip the install did not leave (an odd name, none there): nothing kept, nothing broken
    check(keep_downloads(p, { "SF6_ColorMod_0.26.3.zip", "manifest.json" }, from, nullptr) == 0, "nothing to keep: 0");
    check(kept(p.downloads) == "SF6_NativeCore_0.9.13.zip,SF6_SlotsLoader_v1.27.4.zip", "nothing to keep: downloads/ unchanged");
    remove_tree(root);
}

// ---- packages new to the player (updater 10): "offer_new", "requires", the answers remembered, the install of one ----
static bool has_item(const Plan& p, const std::string& id, bool fresh) {
    for (auto& it : p.items)
        if (it.pkg.id == id && it.fresh == fresh) return true;
    return false;
}
static bool has_note(const Plan& p, const std::string& part) {
    for (auto& n : p.notes)
        if (n.find(part) != std::string::npos) return true;
    return false;
}
static std::string ids_of(const Plan& p) {
    std::string s;
    for (auto& it : p.items) s += (s.empty() ? "" : ",") + it.pkg.id + (it.fresh ? "(new)" : "");
    return s;
}

static void test_new_packages() {
    // the manifest: the keys read, written back, an older manifest unchanged
    Manifest m = good_manifest();
    for (auto& p : m.packages)
        if (p.id == "training_lab") { p.offer_new = true; p.needs = { { "native_core", "0.9.38" } }; }
    const std::string text = manifest_json(m);
    check(text.find("\"offer_new\": true") != std::string::npos && text.find("\"requires\": {") != std::string::npos, "offer_new and requires written");
    check(manifest_json(good_manifest()).find("offer_new") == std::string::npos && manifest_json(good_manifest()).find("requires") == std::string::npos,
          "a manifest without them: neither key (the text of the releases before updater 10)");
    Manifest r;
    std::string why;
    check(parse_manifest(text, &r, &why) && r.package_notes.empty(), "a manifest with offer_new and requires: read: " + why);
    const ManifestPackage* tl = nullptr;
    for (auto& p : r.packages) if (p.id == "training_lab") tl = &p;
    check(tl && tl->offer_new && tl->needs.size() == 1 && tl->needs[0].first == "native_core" && tl->needs[0].second == "0.9.38", "training_lab: offered as new, needs native_core 0.9.38");
    check(manifest_json(r) == text, "written back the same");
    {
        Manifest old;
        check(parse_manifest(manifest_json(good_manifest()), &old, &why), "an older manifest: read");
        bool none = true;
        for (auto& p : old.packages) none = none && !p.offer_new && p.needs.empty() && p.requires_bad.empty();
        check(none, "an older manifest: nothing offered as new, nothing needed");
    }
    // each key on its own: the manifest stays good
    auto tl_entry = [](const std::string& t, Manifest* out) {
        std::string w;
        if (!parse_manifest(t, out, &w)) return (const ManifestPackage*)nullptr;
        for (auto& p : out->packages) if (p.id == "training_lab") return (const ManifestPackage*)&p;
        return (const ManifestPackage*)nullptr;
    };
    {
        Manifest g;
        const ManifestPackage* p = tl_entry(replace_once(text, "\"offer_new\": true", "\"offer_new\": \"yes\""), &g);
        check(p && !p->offer_new && g.package_notes.size() == 1, "offer_new not a boolean: false, noted, the manifest kept");
        for (const char* bad : { "\"requires\": \"native_core\"", "\"requires\": [\"native_core\"]", "\"requires\": {\"native_core\": 38}",
                                 "\"requires\": {\"native_core\": \"latest\"}", "\"requires\": {\"../x\": \"1.0\"}",
                                 "\"requires\": {\"a\": \"1\", \"b\": \"1\", \"c\": \"1\", \"d\": \"1\", \"e\": \"1\", \"f\": \"1\", \"g\": \"1\", \"h\": \"1\", \"i\": \"1\"}" }) {
            std::string t = text;
            const size_t a = t.find("\"requires\": {"), b = t.find('}', a);
            t.replace(a, b + 1 - a, bad);
            Manifest h;
            const ManifestPackage* q = tl_entry(t, &h);
            check(q && !q->requires_bad.empty() && q->needs.empty() && h.packages.size() == 7, std::string("a bad requires (") + bad + "): the package marked, the manifest kept");
        }
    }

    // the plan. The installed: the Slots Loader, the core and the Color Mod, all current but the core
    auto inst = [](std::map<std::string, std::string> v) {
        std::vector<Installed> out;
        for (auto& k : known_packages()) {
            Installed i;
            i.id = k.id;
            auto it = v.find(k.id);
            i.present = it != v.end();
            if (i.present) i.version = it->second;
            out.push_back(i);
        }
        return out;
    };
    Manifest rel = r;                                // the release: every package 9.9.9, training_lab new, needing native_core 0.9.38
    const auto base = inst({ { "slots_loader", "9.9.9" }, { "native_core", "9.9.9" }, { "color_mod", "9.9.9" } });
    Plan plan = make_plan(rel, base, false, "");
    check(plan.items.size() == 1 && has_item(plan, "training_lab", true) && plan.items[0].from.empty(), "a new package, its need met: offered as new: " + ids_of(plan));
    check(plan_item_text(plan.items[0]) == "training_lab new 9.9.9", "its log text: " + plan_item_text(plan.items[0]));
    {
        const std::string en = text::offer("en", plan), fr = text::offer("fr", plan);
        check(en.find("\nSF6 Training Lab 9.9.9 (new)\n") != std::string::npos && en.find("->") == std::string::npos, "the box line: " + en);
        check(fr.find("SF6 Training Lab 9.9.9 (nouveau)") != std::string::npos, "the box line in French: " + fr);
        for (const char* l : { "en", "fr", "ja", "zh-Hans", "it", "de", "es", "es-419", "ru", "pl", "pt", "ko", "zh-Hant", "ar" }) {
            const std::string t = text::offer(l, plan);
            check(t.find("SF6 Training Lab 9.9.9") != std::string::npos && t.find("%s") == std::string::npos && t.find(" -> ") == std::string::npos,
                  std::string("new line in ") + l + ": every slot filled");
        }
    }
    // not offered as new: no offer_new (as before updater 10, no note), declined, seen before, Manager mode, nothing installed, ignored
    check(make_plan(good_manifest(), base, false, "").items.empty() && !has_note(make_plan(good_manifest(), base, false, ""), "training_lab"),
          "no offer_new: not installed, not offered, no note (as before)");
    plan = make_plan(rel, base, false, "", { { "training_lab" }, {} });
    check(plan.items.empty() && has_note(plan, "declined by the player"), "declined: not offered, noted");
    plan = make_plan(rel, base, false, "", { {}, { "slots_loader", "training_lab" } });
    check(plan.items.empty() && has_note(plan, "removed since"), "seen installed before, gone now: removed by the player, not offered");
    plan = make_plan(rel, base, true, "");
    check(plan.items.empty() && has_note(plan, "the updater adds no package there"), "manager mode: no new package, noted");
    plan = make_plan(rel, inst({}), false, "");
    check(plan.items.empty() && has_note(plan, "no package of the suite is installed"), "nothing of the suite installed: nothing offered");
    plan = make_plan(rel, base, false, "1.30.1");
    check(plan.items.empty(), "the release ignored: the new package not offered either");
    plan = make_plan(rel, base, false, "1.30.0");
    check(has_item(plan, "training_lab", true), "a later release than the ignored one: offered");
    // with updates: in the manifest's order, one box
    plan = make_plan(rel, inst({ { "slots_loader", "9.9.8" }, { "native_core", "9.9.9" }, { "color_mod", "9.9.8" } }), false, "");
    check(ids_of(plan) == "slots_loader,color_mod,training_lab(new)", "updates and a new package together, in the manifest's order: " + ids_of(plan));

    // the needs
    auto with_need = [&](const std::string& id, const std::string& dep, const std::string& least) {
        for (auto& p : rel.packages) if (p.id == id) p.needs = { { dep, least } };
    };
    // met by the update planned
    plan = make_plan(rel, inst({ { "slots_loader", "9.9.9" }, { "native_core", "0.9.30" } }), false, "");
    check(ids_of(plan) == "native_core,training_lab(new)" && plan.items[0].needed_by.empty(), "the need met by the core's own update: " + ids_of(plan));
    // pulled in: the core not installed (a Slots Loader alone)
    plan = make_plan(rel, inst({ { "slots_loader", "9.9.9" } }), false, "");
    check(ids_of(plan) == "native_core(new),training_lab(new)", "the needed core not installed: planned new with it: " + ids_of(plan));
    if (plan.items.size() == 2)
        check(plan.items[0].needed_by == "training_lab" && plan_item_text(plan.items[0]) == "native_core new 9.9.9, for training_lab", "the core's log text: " + plan_item_text(plan.items[0]));
    // pulled in even when it was declined as new on its own (the player is asked in the same box)
    plan = make_plan(rel, inst({ { "slots_loader", "9.9.9" } }), false, "", { { "native_core" }, {} });
    check(ids_of(plan) == "native_core(new),training_lab(new)", "a declined package needed by a planned one: planned with it: " + ids_of(plan));
    // an update that needs a newer core: the core's update is planned anyway; a Manager's core: the update left out
    with_need("color_mod", "native_core", "9.9.9");
    plan = make_plan(rel, inst({ { "slots_loader", "9.9.9" }, { "native_core", "9.9.0" }, { "color_mod", "9.9.0" }, { "training_lab", "9.9.9" } }), false, "");
    check(ids_of(plan) == "color_mod,native_core", "an update needing the core's update: both: " + ids_of(plan));
    {
        auto mgr = inst({ { "slots_loader", "9.9.9" }, { "native_core", "9.9.0" }, { "color_mod", "9.9.0" }, { "training_lab", "9.9.9" } });
        for (auto& i : mgr) if (i.id == "native_core") i.managed = true;
        plan = make_plan(rel, mgr, true, "");
        check(plan.items.empty() && has_note(plan, "color_mod 9.9.9: needs native_core 9.9.9 or newer (native_core: installed by the Slotsloader Manager"),
              "manager mode, the core the Manager's: the Color Mod that needs a newer one left out: " + ids_of(plan));
        for (auto& i : mgr) if (i.id == "native_core") i.version = "9.9.9";
        plan = make_plan(rel, mgr, true, "");
        check(ids_of(plan) == "color_mod", "manager mode, the Manager's core new enough: the Color Mod updated as before: " + ids_of(plan));
    }
    with_need("color_mod", "native_core", "0.0.1");
    // cannot be met: the release's core too old, an unknown package, a package the release does not have; and in cascade
    with_need("training_lab", "native_core", "10.0.0");
    plan = make_plan(rel, base, false, "");
    check(plan.items.empty() && has_note(plan, "training_lab 9.9.9: needs native_core 10.0.0 or newer (the release has native_core 9.9.9): not offered"),
          "a need the release cannot meet: left out with its reason");
    with_need("training_lab", "future_core", "1.0.0");
    plan = make_plan(rel, base, false, "");
    check(plan.items.empty() && has_note(plan, "future_core is not a package this version knows"), "a need on an unknown package: left out");
    {
        Manifest no_core = rel;
        no_core.packages.erase(std::remove_if(no_core.packages.begin(), no_core.packages.end(), [](const ManifestPackage& p) { return p.id == "native_core"; }),
                               no_core.packages.end());
        for (auto& p : no_core.packages) if (p.id == "training_lab") p.needs = { { "native_core", "9.9.9" } };
        plan = make_plan(no_core, inst({ { "slots_loader", "9.9.9" } }), false, "");
        check(plan.items.empty() && has_note(plan, "the release has no native_core"), "the needed package not in the release, not installed: left out");
        plan = make_plan(no_core, inst({ { "slots_loader", "9.9.9" }, { "native_core", "9.9.9" } }), false, "");
        check(ids_of(plan) == "training_lab(new)", "not in the release, but installed new enough: met");
    }
    // in cascade: the Color Mod's update needs Training Lab, which needs a core the release does not have
    with_need("training_lab", "native_core", "10.0.0");
    with_need("color_mod", "training_lab", "9.9.9");
    plan = make_plan(rel, inst({ { "slots_loader", "9.9.9" }, { "native_core", "9.9.9" }, { "color_mod", "9.9.0" } }), false, "");
    check(plan.items.empty() && has_note(plan, "color_mod 9.9.9: needs training_lab 9.9.9"), "in cascade: both left out: " + ids_of(plan));
    // a cycle: both planned, the loop ends
    with_need("training_lab", "color_mod", "9.9.9");
    plan = make_plan(rel, inst({ { "slots_loader", "9.9.9" }, { "native_core", "9.9.9" }, { "color_mod", "9.9.0" } }), false, "");
    check(ids_of(plan) == "color_mod,training_lab(new)", "two packages needing each other: both: " + ids_of(plan));
    // a package's bad requires: left out alone
    for (auto& p : rel.packages) {
        if (p.id == "color_mod") p.needs.clear();
        if (p.id == "training_lab") { p.needs.clear(); p.requires_bad = "\"requires\" is not an object"; }
    }
    plan = make_plan(rel, base, false, "");
    check(plan.items.empty() && has_note(plan, "training_lab 9.9.9: new, not offered"), "a bad requires: not offered as new");

    // the check through the files: seen_installed written, a package removed since not offered again, declined_new read
    const std::wstring root = g_work + L"\\new_game";
    remove_tree(root);
    const Paths p(root);
    put(join(root, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin");
    put(join(root, "reframework/plugins/sf6core_native.dll"), "core");
    std::map<std::string, std::string> reports = { { "slots_loader", "9.9.9" }, { "native_core", "9.9.9" } };
    auto reader = [&](const KnownPackage& k) { auto it = reports.find(k.id); return it == reports.end() ? std::string() : it->second; };
    // the release: training_lab's zip for real (its DLL a signed system DLL, so that Smart App Control lets the copy load)
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::string dll = get(std::wstring(sys) + L"\\version.dll");
    check(!dll.empty(), "a system DLL to ship");
    const std::wstring zips = g_work + L"\\new_zips";
    remove_tree(zips);
    const std::wstring zip = make_zip(zips + L"\\SF6_TrainingLab_1.0.0.zip", { { "modinfo.ini", "name=SF6 Training Lab\nversion=1.0.0\n" }, { "README.txt", "readme" },
                                                                               { "reframework/plugins/SF6_TrainingLab.dll", dll },
                                                                               { "reframework/data/SF6_TrainingLab_data/notes.txt", "tl data" } });
    Manifest live = good_manifest();
    for (auto& q : live.packages) {
        if (q.id == "training_lab") {
            q.version = "1.0.0"; q.asset = "SF6_TrainingLab_1.0.0.zip"; q.size = file_size(zip); q.sha256 = sha256_file(zip);
            q.offer_new = true; q.needs = { { "native_core", "0.9.38" } };
        }
        if (q.id == "slots_loader" || q.id == "native_core") q.version = "9.9.9";
    }
    const std::string live_text = manifest_json(live);
    CheckResult c = run_check(p, reader, signed_of(live_text), "");
    check(c.ok && ids_of(c.plan) == "training_lab(new)", "run_check: training_lab offered as new: " + ids_of(c.plan));
    State st = load_state(p);
    check(st.seen_installed.size() == 2 && st.declined_new.empty(), "run_check: the installed packages seen (2)");
    // the install: a zip that is not the release's stops it, nothing changed
    const Fetch local = [&](const PlanItem& it, const std::wstring& dest, const BytesFn&, std::string* w) {
        if (!CopyFileW(join(zips, it.pkg.asset).c_str(), dest.c_str(), FALSE)) { *w = "no local copy"; return false; }
        return true;
    };
    if (!c.plan.items.empty()) {
        Plan spoiled = c.plan;
        spoiled.items[0].pkg.sha256 = std::string(64, 'c');
        const InstallResult bad = run_install(p, spoiled, local, nullptr);
        check(!bad.ok && bad.fail == Fail::Check && !exists(join(root, "reframework/plugins/SF6_TrainingLab.dll")), "a fresh install, another zip's hash: refused, nothing added");
        // a swap that fails half way: undone, the new package's files gone
        const InstallResult half = run_install(p, c.plan, local, nullptr, 1);
        check(!half.ok && half.fail == Fail::Files && !exists(join(root, "reframework/plugins/SF6_TrainingLab.dll")) &&
                  !exists(join(root, "reframework/data/SF6_TrainingLab_data")), "a fresh install failing in its swap: undone, nothing of it left: " + half.why);
    }
    const InstallResult ok = run_install(p, c.plan, local, nullptr);
    check(ok.ok && ok.swap.added == 2 && ok.swap.replaced == 0 && ok.swap.backups.empty(), "the fresh install: 2 files added, nothing replaced, no old copy: " + ok.why);
    check(get(join(root, "reframework/plugins/SF6_TrainingLab.dll")) == dll && get(join(root, "reframework/data/SF6_TrainingLab_data/notes.txt")) == "tl data",
          "its files in the game folder");
    check(exists(join(p.downloads, "SF6_TrainingLab_1.0.0.zip")) && !exists(p.staging), "its zip kept in downloads/, no staging left");
    // the next start: the new package reports its version, nothing offered; seen
    reports["training_lab"] = "1.0.0";
    c = run_check(p, reader, signed_of(live_text), "");
    check(c.ok && c.plan.items.empty(), "the next start: nothing offered: " + ids_of(c.plan));
    st = load_state(p);
    check(std::find(st.seen_installed.begin(), st.seen_installed.end(), "training_lab") != st.seen_installed.end(), "training_lab now seen installed");
    // updated like any other from then on
    for (auto& q : live.packages) if (q.id == "training_lab") q.version = "1.0.1";
    c = run_check(p, reader, signed_of(manifest_json(live)), "");
    check(has_item(c.plan, "training_lab", false) && c.plan.items[0].from == "1.0.0", "a later version: an update as for any package");
    for (auto& q : live.packages) if (q.id == "training_lab") q.version = "1.0.0";
    // the player removes it (Fluffy Mod Manager turned it off): never offered back as new
    DeleteFileW(join(root, "reframework/plugins/SF6_TrainingLab.dll").c_str());
    reports.erase("training_lab");
    c = run_check(p, reader, signed_of(live_text), "");
    check(c.ok && c.plan.items.empty() && has_note(c.plan, "removed since"), "removed by the player: not offered again");
    // a fresh game folder of the same player who answered Ignore: declined_new keeps it out
    remove_tree(p.data);
    update_state(p, [](State& s) { s.declined_new = { "training_lab" }; });
    c = run_check(p, reader, signed_of(live_text), "");
    check(c.ok && c.plan.items.empty() && has_note(c.plan, "declined by the player"), "declined_new in state.json: not offered");
    remove_tree(p.data);
    c = run_check(p, reader, signed_of(live_text), "");
    check(c.ok && has_item(c.plan, "training_lab", true), "no state: offered again (the package was never seen in this folder)");

    // the state's keys: read, written, garbage left out, an older state.json unchanged
    State s = parse_state("{\"declined_new\": [\"training_lab\", 5, \"../x\", \"training_lab\"], \"seen_installed\": \"native_core\", \"my_note\": 1}");
    check(s.declined_new.size() == 1 && s.declined_new[0] == "training_lab" && s.seen_installed.empty(), "declined_new read, its garbage left out");
    s.seen_installed = { "native_core" };
    const State t = parse_state(state_json(s));
    check(t.declined_new == s.declined_new && t.seen_installed == s.seen_installed && state_json(s).find("my_note") != std::string::npos, "both written back");
    const std::string plain = state_json(parse_state("{\"ignored_suite_version\": \"1.0\"}"));
    check(plain.find("declined_new") == std::string::npos && plain.find("seen_installed") == std::string::npos, "nothing to say: neither key written");
    remove_tree(root);
    remove_tree(zips);
}

// ---- the manifest's signature (update_sign.hpp): Ed25519 as RFC 8032 says, the keys, the .sig's text, what is accepted ----
static void test_signature() {
    // RFC 8032 7.1, tests 1 to 3: the vendored Monocypher's Ed25519 (SHA-512) is the standard one
    const char* const rfc[3][4] = {
        { "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
          "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b" },
        { "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
          "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00" },
        { "c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7", "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
          "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a" },
    };
    for (int t = 0; t < 3; ++t) {
        const std::string seed = from_hex(rfc[t][0]), pub = from_hex(rfc[t][1]), msg = from_hex(rfc[t][2]);
        unsigned char s[32], secret[64], p[32];
        std::memcpy(s, seed.data(), 32);
        crypto_ed25519_key_pair(secret, p, s);
        check(std::string((const char*)p, 32) == pub, "RFC 8032 test " + std::to_string(t + 1) + ": the public key");
        const std::string sig = sign_text(reinterpret_cast<const unsigned char*>(seed.data()), msg);
        check(sig == std::string(rfc[t][3]) + "\n", "RFC 8032 test " + std::to_string(t + 1) + ": the signature");
        TrustedKey k{ "rfc", {} };
        std::memcpy(k.pub, pub.data(), 32);
        std::string which;
        check(signature_valid(msg, sig, KeySet{ &k, 1 }, &which, nullptr) && which == "rfc", "RFC 8032 test " + std::to_string(t + 1) + ": checked");
    }
    // the keys: this binary trusts the two test keys only; the release keys are two, distinct, filled in, none of them a test key
    check(test_keys_build() && trusted_keys().count == 2 && std::string(trusted_keys().keys[0].name) == "test_active", "a test build: the test keys trusted");
    const KeySet rel = release_keys();
    check(rel.count == 2 && std::string(rel.keys[0].name) == "active" && std::string(rel.keys[1].name) == "standby", "two release keys: active, standby");
    if (rel.count == 2) {
        const unsigned char zero[32] = {};
        check(std::memcmp(rel.keys[0].pub, rel.keys[1].pub, 32) != 0 && std::memcmp(rel.keys[0].pub, zero, 32) != 0 && std::memcmp(rel.keys[1].pub, zero, 32) != 0,
              "the release keys: distinct, filled in");
        for (auto* tk : { &test_keys::kTrusted[0], &test_keys::kTrusted[1], &test_keys::kUnknown })
            for (size_t r = 0; r < 2; ++r) check(std::memcmp(tk->pub, rel.keys[r].pub, 32) != 0, std::string("no release key is ") + tk->name);
    }
    // the test seeds give the test public keys
    const std::pair<const unsigned char*, const TrustedKey*> pairs[] = {
        { test_keys::kActiveSeed, &test_keys::kTrusted[0] }, { test_keys::kStandbySeed, &test_keys::kTrusted[1] }, { test_keys::kUnknownSeed, &test_keys::kUnknown } };
    for (auto& [seed, key] : pairs) {
        unsigned char s[32], secret[64], p[32];
        std::memcpy(s, seed, 32);
        crypto_ed25519_key_pair(secret, p, s);
        check(std::memcmp(p, key->pub, 32) == 0, std::string("the seed of ") + key->name + " gives its public key");
    }

    // the .sig's text
    unsigned char sig[64];
    const std::string m = "{\"format\": \"sf6suite-manifest-1\"}\n";
    const std::string good = sign_text(test_keys::kActiveSeed, m);
    const std::string bare = good.substr(0, 128);
    std::string upper = bare;
    for (char& c : upper) c = (char)std::toupper((unsigned char)c);
    check(good.size() == 129 && parse_signature(good, sig) && parse_signature(bare, sig) && parse_signature(bare + "\r\n", sig) && parse_signature(upper, sig),
          "a .sig: 128 hex digits, a line end or none, either case");
    check(!parse_signature(bare.substr(0, 127), sig) && !parse_signature(bare + "0", sig) && !parse_signature(bare + " ", sig) && !parse_signature(bare + "\n\n", sig) &&
              !parse_signature("", sig) && !parse_signature(std::string(127, 'a') + "g", sig) && !parse_signature(" " + bare, sig),
          "a .sig: anything else refused");

    // what is accepted
    SignedManifest out;
    std::string why;
    check(verify_manifest(m, good, &out, &why) && out.verified() && out.text() == m && out.key() == "test_active", "a valid signature (active key): read");
    check(verify_manifest(m, sign_text(test_keys::kStandbySeed, m), &out, &why) && out.verified() && out.key() == "test_standby", "a signature by the standby key: read");
    check(!verify_manifest(m, sign_text(test_keys::kUnknownSeed, m), &out, &why) && !out.verified() && out.text().empty(), "a signature by an unknown key: refused: " + why);
    check(!verify_manifest(m, "", &out, &why) && !out.verified(), "no .sig (empty): refused: " + why);
    std::string flipped = m;
    flipped[5] ^= 1;
    check(!verify_manifest(flipped, good, &out, &why), "a manifest changed by one bit: refused");
    check(!verify_manifest(m + " ", good, &out, &why) && !verify_manifest(m.substr(0, m.size() - 1), good, &out, &why), "a byte added / removed: refused");
    std::string bad_sig = good;
    bad_sig[10] = bad_sig[10] == '0' ? '1' : '0';
    check(!verify_manifest(m, bad_sig, &out, &why), "a signature changed by one digit: refused");
    check(!verify_manifest("{}", good, &out, &why), "a valid signature of another manifest: refused");
    check(!verify_manifest(m, good + std::string(200, ' '), &out, &why), "a .sig over its size: refused");
    check(!verify_manifest(m, good, &out, &why, release_keys()), "a test key's signature against the release keys: refused");
    // a valid one, then an invalid one into the same object: nothing of the first is left
    verify_manifest(m, good, &out, &why);
    check(!verify_manifest(flipped, good, &out, &why) && !out.verified() && out.text().empty(), "a refused check leaves nothing verified behind");

    // the release a .sig comes from: the tag of the latest address's redirect
    check(release_tag_of("https://github.com/Wael3rd/SF6-ModSuite/releases/download/v1.70.1/manifest.json", "manifest.json") == "v1.70.1", "tag of the redirect");
    check(release_tag_of("https://github.com/Other/SF6-ModSuite/releases/download/v1.70.1/manifest.json", "manifest.json").empty(), "another repository: no tag");
    check(release_tag_of("https://github.com/Wael3rd/SF6-ModSuite/releases/download/v1.70.1/other.json", "manifest.json").empty(), "another asset: no tag");
    check(release_tag_of("https://github.com/Wael3rd/SF6-ModSuite/releases/download/a/b/manifest.json", "manifest.json").empty() &&
              release_tag_of("https://github.com/Wael3rd/SF6-ModSuite/releases/download/../manifest.json", "manifest.json").empty() &&
              release_tag_of("https://github.com/Wael3rd/SF6-ModSuite/releases/download//manifest.json", "manifest.json").empty() &&
              release_tag_of("", "manifest.json").empty(),
          "odd tags: none");
    check(asset_url("v1.70.1", kSignatureAsset) == "https://github.com/Wael3rd/SF6-ModSuite/releases/download/v1.70.1/manifest.json.sig", "the .sig's address");
}

// ---- what the check and the install do with the signature and the versions already read ----
static void test_signed_check() {
    const std::wstring root = g_work + L"\\signed_game";
    remove_tree(root);
    const Paths p(root);
    auto reader = [](const KnownPackage& k) { return std::string(k.id) == "color_mod" ? std::string("0.26.0") : std::string(); };
    Manifest rel = good_manifest();
    auto text_of = [&](const std::string& suite) {
        Manifest m = rel;
        m.suite = suite;
        m.tag = "v" + suite;
        return manifest_json(m);
    };
    // nothing installed: read, nothing written
    CheckResult c = run_check(p, reader, signed_of(text_of("1.30.1")), "");
    check(c.ok && c.plan.verified && !exists(p.state), "nothing of the suite installed: read, nothing written");
    // a manifest whose signature was never checked: refused before reading, nothing written
    put(join(root, "reframework/plugins/SF6_ColorModNative.dll"), "color");
    c = run_check(p, reader, SignedManifest(), "");
    check(!c.ok && c.plan.items.empty() && !exists(p.state), "an unchecked manifest: refused, nothing written: " + c.why);
    // signed, the Color Mod installed: offered, the plan verified, the suite remembered
    c = run_check(p, reader, signed_of(text_of("1.30.1")), "");
    check(c.ok && c.plan.verified && has_item(c.plan, "color_mod", false), "signed: the Color Mod offered, the plan verified");
    check(load_state(p).verified_suite == "1.30.1", "highest_verified_suite 1.30.1: " + load_state(p).verified_suite);
    // the standby key's: read the same
    c = run_check(p, reader, signed_of(text_of("1.30.1"), test_keys::kStandbySeed), "");
    check(c.ok && c.plan.verified, "signed by the standby key: read");
    // an older signed manifest replayed: refused, nothing offered, the remembered suite kept
    c = run_check(p, reader, signed_of(text_of("1.30.0")), "");
    check(!c.ok && c.plan.items.empty() && !c.plan.verified && c.why.find("older") != std::string::npos, "an older signed manifest: refused: " + c.why);
    check(load_state(p).verified_suite == "1.30.1", "the remembered suite unchanged");
    // a newer one: read, remembered; then the one before it is refused
    c = run_check(p, reader, signed_of(text_of("1.31.0")), "");
    check(c.ok && load_state(p).verified_suite == "1.31.0", "a newer one: read, 1.31.0 remembered");
    c = run_check(p, reader, signed_of(text_of("1.30.1")), "");
    check(!c.ok, "then 1.30.1 replayed: refused");
    c = run_check(p, reader, signed_of(text_of("1.31.0-beta")), "");
    check(!c.ok, "a pre-release of the suite already read: older, refused");
    // the key in state.json: kept by the other writers, garbage ignored
    update_state(p, [](State& s) { s.ignored = "1.31.0"; });
    check(load_state(p).verified_suite == "1.31.0" && load_state(p).ignored == "1.31.0", "kept when another key is written");
    check(parse_state("{\"highest_verified_suite\": \"not a version\"}").verified_suite.empty() &&
              parse_state("{\"highest_verified_suite\": 5}").verified_suite.empty() &&
              state_json(parse_state("{\"ignored_suite_version\": \"1.0\"}")).find("highest_verified_suite") == std::string::npos,
          "highest_verified_suite: garbage ignored, written only once there is one");
    // the install: a plan without verified is refused before anything is fetched
    Plan plan = make_plan([&] { Manifest m; std::string w; parse_manifest(text_of("1.31.0"), &m, &w); return m; }(),
                          { { "color_mod", true, "0.26.0", false } }, false, "");
    check(!plan.verified && !plan.items.empty(), "make_plan alone: not verified");
    int fetched = 0;
    const Fetch count = [&](const PlanItem&, const std::wstring&, const BytesFn&, std::string*) { ++fetched; return false; };
    const InstallResult r = run_install(p, plan, count, nullptr);
    check(!r.ok && r.fail == Fail::Package && fetched == 0 && !exists(p.staging), "an unverified plan: refused, nothing fetched: " + r.why);
    remove_tree(root);
}

// ---- a zip changed on disk between its check and its unpacking: the bytes unpacked are the bytes checked ----
static std::string stored_zip(const std::vector<std::pair<std::string, std::string>>& entries) {
    mz_zip_archive z{};
    mz_zip_writer_init_heap(&z, 0, 0);
    for (auto& e : entries) mz_zip_writer_add_mem(&z, e.first.c_str(), e.second.data(), e.second.size(), (mz_uint)MZ_NO_COMPRESSION);
    void* buf = nullptr;
    size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&z, &buf, &size);
    std::string data(static_cast<const char*>(buf), size);
    mz_free(buf);
    mz_zip_writer_end(&z);
    return data;
}

static void test_hash_gap() {
    const std::wstring src = g_work + L"\\gap_zips";
    remove_tree(src);
    const std::string a = stored_zip({ { "reframework/data/SF6_ColorMod_data/notes.txt", std::string(4000, 'A') } });
    const std::string b = stored_zip({ { "reframework/data/sf6core/notes.txt", std::string(3000, 'B') } });
    // another zip of the same size, valid, other bytes: what an attacker on the disk would put in place of the first one
    const std::string evil = stored_zip({ { "reframework/data/SF6_ColorMod_data/notes.txt", std::string(4000, 'E') } });
    check(evil.size() == a.size() && evil != a, "the other zip: same size, other bytes");
    put(src + L"\\SF6_ColorMod_9.zip", a);
    put(src + L"\\SF6_NativeCore_9.zip", b);
    Plan plan;
    plan.suite = "9.9.9";
    plan.tag = "v9.9.9";
    plan.verified = true;                              // as run_check makes it from a signed manifest
    auto item = [&](const char* id, const char* asset, const std::string& data) {
        PlanItem it;
        it.pkg.id = id;
        it.pkg.name = id;
        it.pkg.version = "9.9.9";
        it.pkg.asset = asset;
        it.pkg.size = (int64_t)data.size();
        it.pkg.sha256 = sha256_bytes(data);
        it.pkg.proof = find_known(id)->proof;
        it.from = "1.0.0";
        return it;
    };
    plan.items = { item("color_mod", "SF6_ColorMod_9.zip", a), item("native_core", "SF6_NativeCore_9.zip", b) };
    check(sha256_bytes(a) == sha256_file(src + L"\\SF6_ColorMod_9.zip") && sha256_bytes("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "sha256_bytes: the file's, and SHA-256(\"abc\")");
    auto copy = [&](const PlanItem& it, const std::wstring& dest, const BytesFn&, std::string* w) {
        if (!CopyFileW(join(src, it.pkg.asset).c_str(), dest.c_str(), FALSE)) { *w = "no copy"; return false; }
        return true;
    };
    // the control: the same plan installs
    const Paths good(g_work + L"\\gap_good");
    remove_tree(good.root);
    InstallResult r = run_install(good, plan, copy, nullptr);
    check(r.ok && get(join(good.root, "reframework/data/SF6_ColorMod_data/notes.txt")) == std::string(4000, 'A'), "the control: installed: " + r.why);
    // the first zip replaced on disk after its check (while the second one downloads): refused, nothing installed
    const Paths p(g_work + L"\\gap_game");
    remove_tree(p.root);
    make_dirs(p.root);
    const Fetch swap_first = [&](const PlanItem& it, const std::wstring& dest, const BytesFn& bytes, std::string* w) {
        if (it.pkg.id == "native_core") put((fs::path(dest).parent_path() / "SF6_ColorMod_9.zip").wstring(), evil);
        return copy(it, dest, bytes, w);
    };
    r = run_install(p, plan, swap_first, nullptr);
    check(!r.ok && r.fail == Fail::Check && r.why.find("changed since its download") != std::string::npos, "a zip changed after its check: refused: " + r.why);
    check(!exists(join(p.root, "reframework/data/SF6_ColorMod_data")) && !exists(join(p.root, "reframework/data/sf6core")) && !exists(p.staging),
          "nothing of it in the game folder, no staging left");
    // extract_zip_data / extract_one_data: from the bytes given
    Staged st;
    std::string why;
    const std::wstring tree = g_work + L"\\gap_tree";
    remove_tree(tree);
    check(extract_zip_data(a, tree, "color_mod", "", &st, &why) && get(join(tree, "reframework/data/SF6_ColorMod_data/notes.txt")) == std::string(4000, 'A'),
          "extract_zip_data: the bytes given: " + why);
    check(extract_one_data(a, "reframework/data/SF6_ColorMod_data/notes.txt", tree + L"\\one.txt", &why) && get(tree + L"\\one.txt") == std::string(4000, 'A'),
          "extract_one_data: the bytes given: " + why);
    check(verify_bytes(a, (int64_t)a.size(), sha256_bytes(a), &why) && !verify_bytes(evil, (int64_t)a.size(), sha256_bytes(a), &why) &&
              !verify_bytes(a, (int64_t)a.size() + 1, sha256_bytes(a), &why),
          "verify_bytes: size and sha256 of the bytes");
    remove_tree(src);
    remove_tree(good.root);
    remove_tree(p.root);
    remove_tree(tree);
}

// ---- amd_ags_x64.dll holding another program's proxy: it becomes amd_ags_x64_chain.dll (the loader's proxy loads it), or goes
// aside when a chain file is there; never an old copy, never cleaned up. Ours and AMD's are replaced as any file ----
static void test_ags_chain() {
    const std::wstring root = g_work + L"\\ags_game", tree = g_work + L"\\ags_tree", journal = g_work + L"\\ags_journal.json";
    const std::wstring slot = join(root, "amd_ags_x64.dll"), chain = join(root, "amd_ags_x64_chain.dll"), real = join(root, "amd_ags_x64_real.dll");
    const std::string ours_old = pe_image("SF6SlotsLoader_Build", "1.0.0", 0), ours_new = pe_image("SF6SlotsLoader_Build", "2.0.0", 0);
    const std::string amd = pe_image("agsInitialize", "6.2.0", 0), other = pe_image("OtherProxy_Init", "1.0.0", 0),
                      other2 = pe_image("OtherProxy_Start", "2.0.0", 0);
    // the classifier, one for the updater and the Manager's uninstall
    check(image_ags_kind(ours_old) == AgsKind::Ours && image_ags_kind(amd) == AgsKind::Amd && image_ags_kind(other) == AgsKind::Other,
          "amd_ags_x64.dll: the loader's proxy, AMD's library, another program's");
    check(image_ags_kind("proxy old") == AgsKind::Other && image_ags_kind("") == AgsKind::Other, "not a DLL: not ours, not AMD's");
    put(g_work + L"\\ags_other.dll", other);
    put(g_work + L"\\ags_text.dll", "proxy old");
    put(g_work + L"\\ags_amd.dll", amd);
    check(file_is_other_proxy(g_work + L"\\ags_other.dll") && !file_is_other_proxy(g_work + L"\\ags_text.dll") &&
              !file_is_other_proxy(g_work + L"\\ags_amd.dll") && !file_is_other_proxy(g_work + L"\\ags_none.dll"),
          "another program's proxy: a DLL, neither ours nor AMD's (a text file, AMD's, no file: not one)");
    check(file_ags_kind(g_work + L"\\ags_none.dll") == AgsKind::Missing && file_ags_kind(g_work + L"\\ags_amd.dll") == AgsKind::Amd, "read from a file");
    // Steam's file check put the game's own file back (27/12): the same version is offered again, as a repair
    {
        const std::wstring g = g_work + L"\\ags_repair";
        remove_tree(g);
        put(join(g, "reframework/plugins/SF6_CostumeSlotsNative.dll"), "plugin");
        std::string has = "1.26.0";
        auto reader = [&](const KnownPackage& k) { return std::string(k.id) == "slots_loader" ? has : std::string(); };
        Manifest m = good_manifest();
        for (auto& p : m.packages) if (p.id == "slots_loader") p.version = "1.26.0";
        auto slots = [&](const std::string& in_slot, bool manager, const std::string& ignored) {
            put(join(g, "amd_ags_x64.dll"), in_slot);
            const Plan plan = make_plan(m, detect_installed(g, reader), manager, ignored);
            for (auto& it : plan.items) if (it.pkg.id == "slots_loader") return std::string(it.repair ? "repair" : "update");
            return std::string("nothing");
        };
        check(slots(amd, false, "") == "repair", "AMD's file in the loader's place, same version: a repair");
        check(slots(ours_old, false, "") == "nothing", "the loader in place, same version: nothing");
        check(slots(other, false, "") == "nothing", "another program's proxy: left alone");
        check(slots(amd, true, "") == "nothing", "the Slotsloader Manager's install: left to it");
        check(slots(amd, false, m.suite) == "nothing", "the release ignored: not asked again");
        has = "1.27.0";
        check(slots(amd, false, "") == "nothing", "a newer build than the release: never put back");
        has = "1.25.0";
        check(slots(amd, false, "") == "update", "an older version: its update, no repair");
        has = "1.26.0";
        put(join(g, "amd_ags_x64.dll"), amd);
        const Plan plan = make_plan(m, detect_installed(g, reader), false, "");
        const std::string box = text::offer("en", plan);
        check(box.find("1.26.0 (repair)") != std::string::npos && box.find("->") == std::string::npos, "the box says (repair): " + box);
    }
    // a game folder with `in_slot` in amd_ags_x64.dll (and `in_chain` as amd_ags_x64_chain.dll), AMD's as amd_ags_x64_real.dll; the
    // package's proxy and a plugin staged
    auto setup = [&](const std::string& in_slot, const std::string& in_chain) {
        remove_tree(root);
        put(slot, in_slot);
        put(real, amd);
        if (!in_chain.empty()) put(chain, in_chain);
        remove_tree(tree);
        put(join(tree, "amd_ags_x64.dll"), ours_new);
        put(join(tree, "reframework/plugins/A.dll"), "A new");
        Staged st;
        st.files.push_back({ "amd_ags_x64.dll", Entry::File, "slots_loader", "1.0.0" });
        st.files.push_back({ "reframework/plugins/A.dll", Entry::File, "slots_loader", "1.0.0" });
        return st;
    };
    const std::vector<std::string> none, to_chain = { "amd_ags_x64_chain.dll" };
    // another program's proxy in the slot: it becomes the chain file, the package's in its place, AMD's kept
    {
        const SwapResult r = swap_in(root, tree, setup(other, ""), journal);
        check(r.ok && get(slot) == ours_new && get(chain) == other && get(real) == amd, "another program's proxy: amd_ags_x64_chain.dll, ours in the slot: " + r.why);
        check(r.others == to_chain && r.backups.empty() && r.replaced == 1 && r.added == 1 && !exists(join(root, "amd_ags_x64.dll.old-1.0.0")),
              "... not an old copy: never cleaned up");
        std::string l;
        check(cleanup_backups(root, to_chain, &l).empty() && get(chain) == other, "the chain file listed for the clean-up by mistake: not a backup, kept");
    }
    // another program's proxy and a chain file already there: the chain stays, the slot's file goes aside, then .1
    {
        const SwapResult r = swap_in(root, tree, setup(other2, other), journal);
        check(r.ok && get(slot) == ours_new && get(chain) == other && get(join(root, "amd_ags_x64.dll.other-program")) == other2,
              "a chain there: kept, the slot's file aside as amd_ags_x64.dll.other-program: " + r.why);
        check(r.others == std::vector<std::string>{ "amd_ags_x64.dll.other-program" } && r.backups.empty(), "... not an old copy");
        put(slot, other2);
        put(join(tree, "amd_ags_x64.dll"), ours_new);
        Staged st;
        st.files.push_back({ "amd_ags_x64.dll", Entry::File, "slots_loader", "2.0.0" });
        const SwapResult r2 = swap_in(root, tree, st, journal);
        check(r2.ok && get(join(root, "amd_ags_x64.dll.other-program.1")) == other2 && get(chain) == other, "that name taken: .1");
    }
    // ours in the slot: replaced as any file (an old copy), no chain made; a chain file there is not touched
    {
        SwapResult r = swap_in(root, tree, setup(ours_old, ""), journal);
        check(r.ok && get(slot) == ours_new && get(join(root, "amd_ags_x64.dll.old-1.0.0")) == ours_old && !exists(chain) && r.others.empty() &&
                  r.backups == std::vector<std::string>{ "amd_ags_x64.dll.old-1.0.0" },
              "ours in the slot: plainly replaced: " + r.why);
        r = swap_in(root, tree, setup(ours_old, other), journal);
        check(r.ok && get(slot) == ours_new && get(chain) == other && r.others.empty(), "ours in the slot, a chain there: the chain untouched");
    }
    // AMD's in the slot: replaced as any file
    {
        const SwapResult r = swap_in(root, tree, setup(amd, ""), journal);
        check(r.ok && get(slot) == ours_new && get(join(root, "amd_ags_x64.dll.old-1.0.0")) == amd && !exists(chain) && r.others.empty(),
              "AMD's in the slot: plainly replaced: " + r.why);
    }
    // a failure at any step: the folder as before, the other program's proxy back in the slot
    for (int fail = 0; fail < 2; ++fail) {
        const Staged st = setup(other, "");
        const auto before = snapshot(root);
        const SwapResult r = swap_in(root, tree, st, journal, fail);
        check(!r.ok && snapshot(root) == before && !exists(journal), "another program's proxy, a failure at step " + std::to_string(fail) + ": nothing changed");
    }
    // a swap stopped in the middle (the chain step done): undone at the next start; a journal naming another file: not followed
    {
        const Staged st = setup(other, "");
        const auto before = snapshot(root);
        std::string esc;
        for (char c : narrow(tree)) { esc += c; if (c == '\\') esc += '\\'; }
        put(journal, "{\"format\":\"sf6suite-swap-1\",\"tree\":\"" + esc + "\",\"steps\":["
                     "{\"target\":\"amd_ags_x64.dll\",\"backup\":\"amd_ags_x64_chain.dll\"}]}");
        MoveFileW(slot.c_str(), chain.c_str());
        MoveFileW(join(tree, "amd_ags_x64.dll").c_str(), slot.c_str());
        std::string l;
        check(recover_journal(root, journal, &l) && snapshot(root) == before && get(join(tree, "amd_ags_x64.dll")) == ours_new,
              "the chain step undone: " + l);
        put(join(root, "reframework/plugins/A.dll"), "A in place");
        put(journal, "{\"format\":\"sf6suite-swap-1\",\"tree\":\"" + esc + "\",\"steps\":["
                     "{\"target\":\"reframework/plugins/A.dll\",\"backup\":\"amd_ags_x64_chain.dll\"}]}");
        put(chain, other2);
        recover_journal(root, journal, &l);
        check(get(join(root, "reframework/plugins/A.dll")) == "A in place" && get(chain) == other2, "the chain's name for another file: not followed");
    }
    // the whole install (run_install), the package's proxy a DLL Windows loads (its Smart App Control check): the line in the log,
    // the chain file never in the clean-up
    {
        const Paths p(g_work + L"\\ags_install");
        remove_tree(p.root);
        put(join(p.root, "amd_ags_x64.dll"), other);
        put(join(p.root, "amd_ags_x64_real.dll"), amd);
        wchar_t sys[MAX_PATH] = {};
        GetSystemDirectoryW(sys, MAX_PATH);
        std::string dll;
        read_file(std::wstring(sys) + L"\\version.dll", &dll, 64u << 20);
        const std::string zip = stored_zip({ { "amd_ags_x64.dll", dll } });
        Plan plan;
        plan.suite = "9.9.9";
        plan.tag = "v9.9.9";
        plan.verified = true;
        PlanItem it;
        it.pkg.id = "slots_loader";
        it.pkg.name = "slots_loader";
        it.pkg.version = "9.9.9";
        it.pkg.asset = "SF6_SlotsLoader_v9.9.9.zip";
        it.pkg.size = (int64_t)zip.size();
        it.pkg.sha256 = sha256_bytes(zip);
        it.pkg.proof = find_known("slots_loader")->proof;
        it.from = "1.0.0";
        plan.items = { it };
        const Fetch fetch = [&](const PlanItem&, const std::wstring& dest, const BytesFn&, std::string*) { put(dest, zip); return true; };
        std::vector<std::string> lines;
        const LogFn log = [&](const std::string& l) { lines.push_back(l); };
        const InstallResult r = run_install(p, plan, fetch, log);
        check(!dll.empty() && r.ok && get(join(p.root, "amd_ags_x64.dll")) == dll && get(join(p.root, "amd_ags_x64_chain.dll")) == other,
              "run_install: another program's proxy became the chain file: " + r.why);
        bool said = false;
        for (auto& l : lines) said = said || l == "amd_ags_x64.dll held another program's proxy: renamed amd_ags_x64_chain.dll (the loader's proxy loads it)";
        check(said, "run_install: said in the log");
        const State s = load_state(p);
        check(std::find(s.cleanup.begin(), s.cleanup.end(), "amd_ags_x64_chain.dll") == s.cleanup.end(), "run_install: the chain file not in pending_cleanup");
        cleanup(p, log);
        check(get(join(p.root, "amd_ags_x64_chain.dll")) == other, "the next start's clean-up: the chain file kept");
        remove_tree(p.root);
    }
    remove_tree(root);
    remove_tree(tree);
}

// Disable Online (common/online_gate.hpp): the in-game host's gate is asked before every request of both calls; refused, nothing
// is sent (no connection opened: the answer comes back before WinHTTP is touched) and the result says why
static int g_gate_asked = 0;
static bool g_gate_open = false;
static bool gate_fn() { ++g_gate_asked; return g_gate_open; }
static void test_gate() {
    using namespace sf6up;
    set_request_gate(gate_fn);
    g_gate_open = false;
    std::string body = "untouched";
    HttpResult r = http_get("https://127.0.0.1/manifest.json", 1 << 20, &body);
    check(!r.ok && r.why == kGateRefused && g_gate_asked == 1, "gate closed: http_get not sent, why = Disable Online");
    check(body.empty() && r.status == 0, "gate closed: no answer, nothing in the body (http_get empties it first, as always)");
    const std::wstring f = g_work + L"\\gate_file.bin";
    DeleteFileW(f.c_str());
    r = http_get_file("https://127.0.0.1/pkg.zip", 1 << 20, f);
    check(!r.ok && r.why == kGateRefused && g_gate_asked == 2, "gate closed: http_get_file not sent");
    check(GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES, "gate closed: no file made");
    g_gate_open = true;
    r = http_get("https://127.0.0.1/manifest.json", 1 << 20, &body);
    check(!r.ok && r.why != kGateRefused && g_gate_asked == 3, "gate open: the request goes on (here it fails on the connection)");
    set_request_gate(nullptr);
    r = http_get("https://127.0.0.1/manifest.json", 1 << 20, &body);
    check(r.why != kGateRefused && g_gate_asked == 3, "no gate (the Manager, the tests): every request goes, nothing asked");
}

int main(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; ++i)
        if (!std::strcmp(argv[i], "--work")) g_work = widen(argv[i + 1]);
    if (g_work.empty()) { printf("usage: update_test.exe --work <folder>\n"); return 2; }
    make_dirs(g_work);
    test_versions();
    test_manifest();
    test_plan();
    test_entries();
    test_extract();
    test_swap();
    test_journal();
    test_state();
    test_texts();
    test_downloads();
    test_new_packages();
    test_signature();
    test_signed_check();
    test_hash_gap();
    test_ags_chain();
    test_pe();
    test_waiter();
    test_gate();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
