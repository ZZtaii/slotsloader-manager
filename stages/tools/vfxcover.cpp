// vfxcover: how much of a downloaded VFX mod the loader's VFX slots (stages/loader/vfx_mods.*) serve per side, by kind, and why the
// rest is lost.
//   vfxcover <game dir> <archive>... > out.json
//   vfxcover --extract <archive>...       every /vfx/ file kept in C:\t\vfxcover\keep\<modId>\<archive>\ (research)
// Read only: the game's paks are opened for reading, archives are read through the archive library (their VFX files are extracted
// under C:\t\vfxcover\x\<archive>\ and removed again). This runs the REAL vfx_mods::index_mod / slot_fighters / build_chain with a
// game reader built like the loader's (re_chunk_000.pak + sub paks), per variant (the folder holding natives/), a fresh cache per
// variant (the cost of a loader pass with that mod alone).
#include <windows.h>
#include <stdio.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "pak.hpp"
#include "archive.hpp"
#include "../loader/vfx_mods.hpp"

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static std::string lower(std::string s) {
    for (auto& c : s) { if (c == '\\') c = '/'; else if (c >= 'A' && c <= 'Z') c = char(c + 32); }
    return s;
}
static std::string narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? char(c) : '?';
    return s;
}
static bool has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }
static bool ends(const std::string& s, const char* t) { size_t n = strlen(t); return s.size() >= n && s.compare(s.size() - n, n, t) == 0; }

// ---- JSON out ----
static std::string jstr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\"; else if (c < 0x20) o += ' ';
        else if (c >= 0x80) o += '?'; else o += char(c);
    }
    return o + "\"";
}
struct J {  // tiny object builder
    std::string s; bool first = true;
    void key(const char* k) { s += first ? "" : ","; first = false; s += jstr(k) + ":"; }
    void num(const char* k, double v) { key(k); char b[40]; snprintf(b, sizeof b, v == (long long)v ? "%.0f" : "%.2f", v); s += b; }
    void str(const char* k, const std::string& v) { key(k); s += jstr(v); }
    void boolean(const char* k, bool v) { key(k); s += v ? "true" : "false"; }
    void raw(const char* k, const std::string& v) { key(k); s += v; }
    std::string done() const { return "{" + s + "}"; }
};
static std::string jarr(const std::vector<std::string>& v, size_t max = 1000) {
    std::string o = "[";
    for (size_t i = 0; i < v.size() && i < max; ++i) o += (i ? "," : "") + jstr(v[i]);
    return o + "]";
}

// ---- the game ----
struct Game {
    PakReader base;
    std::vector<std::unique_ptr<PakReader>> subs, patches;   // patches: ascending number
    bool open(const std::string& dir) {
        if (!base.open((dir + "\\re_chunk_000.pak").c_str())) return false;
        for (int k = 0; k < 16; ++k) {
            char n[64]; snprintf(n, sizeof n, "\\re_chunk_000.pak.sub_%03d.pak", k);
            if (!fs::exists(dir + n)) continue;
            auto r = std::make_unique<PakReader>();
            if (r->open((dir + n).c_str())) { base.add_overlay(r.get()); subs.push_back(std::move(r)); }
        }
        for (int k = 1; k < 100; ++k) {
            char n[64]; snprintf(n, sizeof n, "\\re_chunk_000.pak.patch_%03d.pak", k);
            if (!fs::exists(dir + n)) continue;
            auto r = std::make_unique<PakReader>();
            if (r->open((dir + n).c_str())) patches.push_back(std::move(r));
        }
        return true;
    }
    bool base_read(const std::string& p, Bytes& out) {
        const PakEntry* e = base.find(pak_path_hash(std::string_view(p)));
        if (!e) return false;
        out = base.read(*e);
        return !out.empty();
    }
    bool hash_read(uint64_t h, Bytes& out) {
        const PakEntry* e = base.find(h);
        if (!e) return false;
        out = base.read(*e);
        return !out.empty();
    }
};

// ---- categories ----
static const char* kCats[] = { "fighter_efx", "fighter_provider", "common_vfx", "other_char_folder", "textures", "materials", "curves", "other_vfx",
                               "non_vfx_natives", "outside_natives" };
struct Cat { size_t n = 0; std::vector<std::string> ex; };
static std::string classify(const std::string& rawpath, std::string& other_folder) {
    const std::string p = lower(rawpath);
    size_t k = p.find("natives/stm/");
    size_t rel = std::string::npos;
    if (k != std::string::npos) rel = k + 12;
    else if (p.rfind("stm/", 0) == 0) rel = 4;
    else if ((k = p.find("/stm/product/")) != std::string::npos) rel = k + 5;
    if (rel == std::string::npos) return "outside_natives";
    const std::string r = p.substr(rel);
    if (k == std::string::npos || p.find("natives/stm/") == std::string::npos) return "outside_natives";   // vfx-like but not under natives/stm
    const bool vfx = r.rfind("product/vfx/", 0) == 0 || has(r, "/vfx/");
    if (!vfx) return "non_vfx_natives";
    if (has(r, ".tex.")) return "textures";
    if (has(r, ".mdf2.") || has(r, "vfx/resource/material/")) return "materials";
    if (has(r, ".ucurve.")) return "curves";
    const std::string root = "product/vfx/character/";
    if (r.rfind(root, 0) == 0) {
        const std::string rest = r.substr(root.size());
        const size_t sl = rest.find('/');
        const std::string who = rest.substr(0, sl);
        if (who == "fgm") {
            if (rest.size() > 4 + 6 && rest.compare(4, 3, "esf") == 0) {
                if (has(rest, "/effecteditor/") && has(rest, ".efx.")) return "fighter_efx";
                if (has(rest, "/effectprovider/") && (has(rest, ".pfb.") || has(rest, ".user."))) return "fighter_provider";
            }
            return "other_vfx";
        }
        if (who == "cmn") return "common_vfx";
        other_folder = who;
        return "other_char_folder";
    }
    return "other_vfx";
}

// ---- archives ----
static bool keep_filter(const std::wstring& e) { return has(lower(narrow(e)), "/vfx/"); }
static void safe_remove(const fs::path& p) {   // literal C:\t\vfxcover\ only
    const std::string s = lower(p.string());
    if (s.rfind("c:/t/vfxcover/x/", 0) != 0 || has(s, "..")) { fprintf(stderr, "refusing to delete %s\n", s.c_str()); return; }
    std::error_code ec;
    fs::remove_all(p, ec);
}
static bool read_file(const fs::path& p, Bytes& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}
static double now_ms() {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return 1000.0 * double(c.QuadPart) / double(f.QuadPart);
}

// --extract: every file under natives/.../vfx/ of each archive, kept in C:\t\vfxcover\keep\<modId>\<archive>\ (research)
static int extract_all(int argc, char** argv) {
    for (int ai = 2; ai < argc; ++ai) {
        const fs::path ap = fs::absolute(argv[ai]);
        const fs::path out = fs::path("C:\\t\\vfxcover\\keep") / ap.parent_path().filename() / ap.filename();
        const std::string s = lower(out.string());
        if (s.rfind("c:/t/vfxcover/keep/", 0) != 0 || has(s, "..")) { fprintf(stderr, "refusing %s\n", s.c_str()); continue; }
        std::error_code ec;
        fs::remove_all(out, ec);
        fs::create_directories(out);
        ArchiveResult ar = archive_extract(ap.wstring(), out.wstring(), keep_filter);
        fprintf(stderr, "%s: %s %d file(s)\n", ap.filename().string().c_str(), ar.ok ? "ok" : ar.error.c_str(), ar.files_written);
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 3 && strcmp(argv[1], "--extract") == 0) return extract_all(argc, argv);
    if (argc < 3) { fprintf(stderr, "usage: vfxcover <game dir> <archive>... > out.json\n"); return 2; }
    Game game;
    if (!game.open(argv[1])) { fprintf(stderr, "cannot open the game's pak\n"); return 1; }
    fprintf(stderr, "game: %zu sub pak(s)\n", game.subs.size());
    const vfx_mods::ReadFn rd = [&](const std::string& p, Bytes& o) { return game.base_read(p, o); };
    const vfx_mods::ReadHashFn rdh = [&](uint64_t h, Bytes& o) { return game.hash_read(h, o); };
    printf("[\n");
    for (int ai = 2; ai < argc; ++ai) {
        const fs::path ap = fs::absolute(argv[ai]);
        const std::string aname = ap.filename().string();
        fprintf(stderr, "[%d/%d] %s\n", ai - 1, argc - 2, aname.c_str());
        J rec;
        rec.str("archive", aname);
        rec.str("modId", ap.parent_path().filename().string());
        std::wstring wa = ap.wstring();
        std::vector<std::wstring> names;
        if (!archive_list(wa, names)) { rec.str("error", "archive_list failed"); printf("%s%s\n", ai > 2 ? "," : "", rec.done().c_str()); fflush(stdout); continue; }
        {   // what the archive holds, by category
            std::map<std::string, Cat> cats;
            std::set<std::string> other_folders;
            for (auto& w : names) {
                std::string of;
                Cat& ct = cats[classify(narrow(w), of)];
                if (!of.empty()) other_folders.insert(of);
                ++ct.n;
                if (ct.ex.size() < 5) ct.ex.push_back(narrow(w));
            }
            J cj;
            for (const char* k : kCats) { J o; o.num("n", cats[k].n); o.raw("examples", jarr(cats[k].ex)); cj.raw(k, o.done()); }
            rec.raw("categories", cj.done());
            rec.num("files_total", (double)names.size());
            rec.raw("other_char_folders", jarr(std::vector<std::string>(other_folders.begin(), other_folders.end())));
        }
        const fs::path out = fs::path("C:\\t\\vfxcover\\x") / ap.parent_path().filename() / ap.filename();
        safe_remove(out);
        fs::create_directories(out);
        ArchiveResult ar = archive_extract(wa, out.wstring(), keep_filter);
        if (!ar.ok) { rec.str("error", "extract: " + ar.error); printf("%s%s\n", ai > 2 ? "," : "", rec.done().c_str()); fflush(stdout); safe_remove(out); continue; }
        std::map<std::string, std::map<std::string, Bytes>> variants;   // the folder holding natives/ -> natives path -> bytes
        for (auto it = fs::recursive_directory_iterator(out); it != fs::recursive_directory_iterator(); ++it) {
            if (!it->is_regular_file()) continue;
            const std::string rel = lower(fs::relative(it->path(), out).generic_string());
            const size_t k = rel.find("natives/stm/");
            if (k == std::string::npos || !vfx_mods::is_vfx_path(rel.substr(k))) continue;
            Bytes d;
            if (read_file(it->path(), d)) variants[rel.substr(0, k)][rel.substr(k)] = std::move(d);
        }
        // per kind, over the variants: the mod's files (changed, new, identical, other version), served by a slot, the game's made private
        size_t n_ch[vfx_mods::kKinds] = {}, n_add[vfx_mods::kKinds] = {}, n_same[vfx_mods::kKinds] = {}, n_ver[vfx_mods::kKinds] = {};
        size_t n_served[vfx_mods::kKinds] = {}, n_game[vfx_mods::kKinds] = {};
        std::vector<std::string> slot_recs, lost;
        std::map<std::string, size_t> lost_why;
        size_t slots_ok = 0, slots_bad = 0;
        double ms_total = 0;
        for (auto& [var, files] : variants) {
            const double t0 = now_ms();
            const vfx_mods::ModIndex index = vfx_mods::index_mod(files, rd);
            const std::vector<int> fighters = vfx_mods::slot_fighters(index, rd);
            const double t_index = now_ms() - t0;
            ms_total += t_index;
            vfx_mods::GameCache cache;
            std::set<std::string> served;
            for (const int f : fighters) {
                const std::string key = vfx_mods::vfx_key(aname + "/" + var, f);
                const double t1 = now_ms();
                const size_t r0 = cache.reads;
                const vfx_mods::Chain c = vfx_mods::build_chain(key, f, index, rd, rdh, &cache);
                const double ms = now_ms() - t1;
                ms_total += ms;
                served.insert(c.served.begin(), c.served.end());
                for (int k = 0; k < vfx_mods::kKinds; ++k) n_game[k] += c.kinds[k].game;
                (c.ok ? slots_ok : slots_bad)++;
                J sj;
                sj.str("variant", var); sj.num("fighter", f); sj.boolean("ok", c.ok); sj.str("why", c.why);
                sj.num("containers", (double)c.containers.size()); sj.num("containers_mod", (double)c.containers_mod);
                sj.num("roots", (double)c.roots); sj.num("roots_common", (double)c.roots_common); sj.num("scenes", (double)c.scenes);
                sj.num("reached", (double)c.reached); sj.num("copies", (double)c.files.size()); sj.num("mb", double(c.bytes) / 1048576.0);
                sj.num("ms", ms); sj.num("index_ms", t_index); sj.num("game_reads", double(cache.reads - r0));
                sj.num("no_private_form", (double)c.no_private_form); sj.num("left", (double)c.left);
                std::vector<std::string> conts;
                for (size_t i = 0; i < c.containers.size(); ++i) conts.push_back(c.containers[i].substr(c.containers[i].find('=') + 1) + " " + c.shapes[i]);
                sj.raw("container_list", jarr(conts, 60));
                slot_recs.push_back(sj.done());
            }
            std::set<int> slotted(fighters.begin(), fighters.end());
            for (const auto& mf : index.files) {
                const int k = mf.kind;
                switch (mf.state) {
                    case vfx_mods::kChanged: ++n_ch[k]; break;
                    case vfx_mods::kAdded: ++n_add[k]; break;
                    case vfx_mods::kIdentical: ++n_same[k]; continue;
                    case vfx_mods::kOtherVersion: ++n_ver[k]; break;
                }
                if (mf.state == vfx_mods::kOtherVersion) { ++lost_why["other version"]; lost.push_back(mf.ref + "." + mf.version + "\tother version\t" + vfx_mods::kind_name(k)); continue; }
                if (served.count(mf.ref)) { ++n_served[k]; continue; }
                const char* why = mf.folder > 0 && !slotted.count(mf.folder) ? "fighter folder without a costume scene, no slot reaches it"
                                                                            : "no file a slot reaches names it";
                ++lost_why[why];
                lost.push_back(mf.ref + "\t" + (mf.state == vfx_mods::kChanged ? "changed" : "new") + "\t" + vfx_mods::kind_name(k) + "\t" + why);
            }
        }
        J kj;
        for (int k = 0; k < vfx_mods::kKinds; ++k) {
            if (!n_ch[k] && !n_add[k] && !n_same[k] && !n_ver[k] && !n_game[k]) continue;
            J o;
            o.num("changed", (double)n_ch[k]); o.num("new", (double)n_add[k]); o.num("identical", (double)n_same[k]);
            o.num("other_version", (double)n_ver[k]); o.num("served", (double)n_served[k]); o.num("game_made_private", (double)n_game[k]);
            kj.raw(vfx_mods::kind_name(k), o.done());
        }
        rec.num("variants", (double)variants.size());
        rec.raw("kinds", kj.done());
        rec.num("slots_ok", (double)slots_ok); rec.num("slots_not_ok", (double)slots_bad); rec.num("ms_total", ms_total);
        { J w; for (auto& [k, v] : lost_why) w.num(k.c_str(), (double)v); rec.raw("lost_why", w.done()); }
        rec.raw("lost", jarr(lost, 100000));
        rec.raw("slots", "[" + [&] { std::string x; for (size_t i = 0; i < slot_recs.size(); ++i) x += (i ? "," : "") + slot_recs[i]; return x; }() + "]");
        printf("%s%s\n", ai > 2 ? "," : "", rec.done().c_str());
        fflush(stdout);
        safe_remove(out);
    }
    printf("]\n");
    return 0;
}
