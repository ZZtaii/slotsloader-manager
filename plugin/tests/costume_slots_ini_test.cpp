// Unit test of common/costume_slots_ini.hpp (reframework\costume_mods\costume_slots.ini: the loader writes it, the plugin reads
// it) and of what the plugin does with a hidden outfit through its pure parts: the game's outfit list (ownership.hpp nsfw_drops)
// and Random's draws (random_logic.hpp). Build and run: build_costume_slots_ini_test.bat ("all ok", exit 0).
#include "../../common/costume_slots_ini.hpp"
#include "../src/ownership.hpp"
#include "../src/random_logic.hpp"

#include <cstdio>
#include <random>

namespace csi = costume_slots_ini;

static int fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-84s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
static bool has(const std::string& s, const std::string& sub) { return s.find(sub) != std::string::npos; }

int main() {
    // ---- the key ----
    check(csi::slot_key("ESF022", "03160257a1735aed", 0) == "esf022/03160257a1735aed/0", "key: fighter folder (lower case) / mod id / game outfit");
    check(csi::slot_key("esf032", "8f696c1640c094af", 1) != csi::slot_key("esf032", "8f696c1640c094af", 2),
          "key: one mod's outfits for two game outfits (Ingrid AoD) are two keys");

    // ---- show= values ----
    bool b = true;
    check(csi::parse_show("no", b) && !b && csi::parse_show(" Hidden ", b) && !b && csi::parse_show("0", b) && !b && csi::parse_show("FALSE", b) && !b,
          "show: no / hidden / 0 / false hide");
    check(csi::parse_show("yes", b) && b && csi::parse_show("Visible", b) && b && csi::parse_show("1", b) && b && csi::parse_show("true", b) && b,
          "show: yes / visible / 1 / true show");
    check(!csi::parse_show("maybe", b) && !csi::parse_show("", b), "show: anything else is no value");

    // ---- reading: comments, BOM, CR LF, the lines not understood ----
    const std::string text =
        "\xEF\xBB\xBF; a comment\r\n"
        "stray line\r\n"
        "show=no\r\n"
        "[esf022/aaaa/0]\r\n"
        "fighter=Akuma\r\n"
        "outfit=Heihachi\r\n"
        "show=hidden\r\n"
        "colour=red\r\n"
        "# another comment\r\n"
        "[]\r\n"
        "[esf022/bbbb/1]\r\n"
        "show=perhaps\r\n"
        "no equal sign here\r\n"
        "[ESF033/cccc/0]\r\n"
        "SHOW = Yes\r\n";
    const csi::Parsed p = csi::parse(text);
    check(p.sections.size() == 3, "read: three sections ([] is not one)");
    check(p.bad.size() == 6, "read: 6 lines not understood (outside a section x2, unknown key, [], bad value, no '=')");
    check(p.by_key("esf022/aaaa/0") && p.by_key("esf022/aaaa/0")->fighter == "Akuma" && p.by_key("esf022/aaaa/0")->outfit == "Heihachi",
          "read: fighter= and outfit= of a section");
    check(p.by_key("esf022/bbbb/1") && !p.by_key("esf022/bbbb/1")->has_show, "read: a show= not understood leaves the section without one (shown)");
    check(csi::hidden_keys(p) == std::set<std::string>{ "esf022/aaaa/0" }, "read: only show=hidden hides; a key's case does not matter");
    const csi::Parsed twice = csi::parse("[k/1/0]\nshow=no\n[k/1/0]\nshow=yes\n");
    check(csi::hidden_keys(twice).empty(), "read: a key written twice: the last section decides");

    // ---- the plugin's reading: which (fighter, number) the file hides ----
    std::vector<csi::RegistrySlot> reg = {
        { 22, 8, 0, "esf022", "aaaa" }, { 22, 5, 0, "esf022", "dddd" }, { 33, 7, 0, "esf033", "cccc" }, { 32, 9, 1, "esf032", "eeee" },
        { 32, 10, 2, "esf032", "eeee" } };
    const csi::Parsed ini = csi::parse("[esf022/aaaa/0]\nshow=no\n[esf032/eeee/2]\nshow=0\n[esf033/cccc/0]\nshow=yes\n");
    const auto hidden = csi::hidden_outfits(reg, ini);
    check(hidden == std::set<std::pair<int, int>>{ { 22, 8 }, { 32, 10 } }, "plugin: v08 of F22 and v10 of F32 hidden, nothing else");
    check(csi::hidden_outfits(reg, csi::parse("")).empty(), "plugin: no file: every outfit shown");

    // ---- writing: every outfit, grouped by fighter, the player's show= kept ----
    std::vector<csi::Outfit> now = {
        { "esf033/cccc/0", "Yasmine", "Josie Rider", "Yasmine Josie Rider Outfit.zip", false, 7 },
        { "esf022/dddd/0", "Akuma", "Oni (Base Mod)", "Oni (Base mod).rar", false, 5 },
        { "esf022/aaaa/0", "Akuma", "Akuma Heihachi TK8", "Akuma Heihachi Bundle.zip", false, 8 },
        { "esf030/ffff/1", "C. Viper", "Lace lingerie", "C.Viper Lace lingerie C2.zip", true, 20 } };
    const std::string first = csi::render(now, csi::parse(""));
    const csi::Parsed fp = csi::parse(first);
    check(has(first, "; SF6 Costume Slots") && fp.bad.empty(), "write: the header, and the file reads back with nothing not understood");
    check(fp.sections.size() == 4 && csi::hidden_keys(fp).empty(), "write: a new file lists every outfit, show=yes");
    check(fp.sections[0].fighter == "Akuma" && fp.sections[0].key == "esf022/dddd/0" && fp.sections[1].key == "esf022/aaaa/0"
              && fp.sections[2].fighter == "C. Viper" && fp.sections[3].fighter == "Yasmine",
          "write: grouped by fighter (by name), in number order within a fighter");
    check(has(first, "; Akuma / Akuma Heihachi Bundle.zip\r\n[esf022/aaaa/0]\r\nfighter=Akuma\r\noutfit=Akuma Heihachi TK8\r\nshow=yes\r\n"),
          "write: a section as the format says (comment, [key], fighter=, outfit=, show=)");
    check(has(first, "C.Viper Lace lingerie C2.zip (costume_mods_nsfw)"), "write: an NSFW folder outfit is listed, said on its comment line");

    // the player hides Heihachi (and edits its outfit= line, a comment, an unknown key): a rewrite keeps show=no, writes outfit= again
    std::string edited = first;
    edited.replace(edited.find("outfit=Akuma Heihachi TK8\r\nshow=yes"), 39, "outfit=whatever\r\nshow=no\r\nnote=mine");
    const csi::Parsed ep = csi::parse(edited);
    check(ep.bad.size() == 1, "player's edit: the unknown key is a line not understood");
    const std::string second = csi::render(now, ep);
    const csi::Parsed sp = csi::parse(second);
    check(csi::hidden_keys(sp) == std::set<std::string>{ "esf022/aaaa/0" }, "rewrite: the player's show=no survives");
    check(sp.by_key("esf022/aaaa/0")->outfit == "Akuma Heihachi TK8" && sp.bad.empty(), "rewrite: outfit= is the game's again, the unknown line gone");
    check(csi::render(now, sp) == second, "rewrite: a second rewrite changes nothing (the loader writes only a changed text)");
    check(csi::hidden_outfits(reg, sp) == std::set<std::pair<int, int>>{ { 22, 8 } }, "rewrite: the plugin hides that outfit");

    // a mod added: the others' sections and show= stay
    std::vector<csi::Outfit> more = now;
    more.push_back({ "esf022/gggg/0", "Akuma", "SpecterAkuma", "SpecterAkuma.zip", false, 6 });
    const csi::Parsed mp = csi::parse(csi::render(more, sp));
    check(mp.sections.size() == 5 && csi::hidden_keys(mp) == std::set<std::string>{ "esf022/aaaa/0" }, "a mod added: listed shown, the hidden one stays hidden");
    // a mod removed: its section dropped, said when it was hidden
    std::vector<csi::Outfit> fewer(now.begin() + 1, now.end());   // Josie gone
    std::vector<std::string> notes;
    const csi::Parsed lp = csi::parse(csi::render(fewer, sp, &notes));
    check(lp.sections.size() == 3 && !lp.by_key("esf033/cccc/0") && notes.empty(), "a mod removed: its section dropped (shown: no note)");
    std::vector<csi::Outfit> no_heihachi = { now[0], now[1], now[3] };
    notes.clear();
    csi::render(no_heihachi, sp, &notes);
    check(notes.size() == 1 && has(notes[0], "not installed any more"), "a hidden mod removed: dropped, with a note for the log");
    // toggle back: show=yes again -> shown
    std::string back = second;
    back.replace(back.find("\nshow=no\r"), 9, "\nshow=yes\r");   // (the header's "show=no hides" is a comment)
    check(csi::hidden_outfits(reg, csi::parse(back)).empty(), "toggle back: show=yes shows it again");
    // a new loader gives the same outfit another key: show=no follows it by fighter and name
    std::vector<csi::Outfit> rekeyed = now;
    rekeyed[2].key = "esf022/aaaa2/0";
    notes.clear();
    const csi::Parsed rp = csi::parse(csi::render(rekeyed, sp, &notes));
    check(csi::hidden_keys(rp) == std::set<std::string>{ "esf022/aaaa2/0" } && notes.size() == 1, "new key, same fighter and outfit: show=no carried, said");

    // ---- the plugin with a hidden outfit: the game's list and Random ----
    // CostumeInventory.GetCostumeNoList of Akuma: the game's 0-4, our 5, 6, 8 and Random 104; v08 hidden
    // Fluffy's mods: replace only
    check(csi::fluffy_source("Fluffy Mod Manager/Mai suit.zip") && csi::fluffy_source("re_chunk_000.pak.patch_005.pak") && csi::fluffy_source("natives (Fluffy Mod Manager)")
              && !csi::fluffy_source("Mai/Mai suit.zip") && !csi::fluffy_source("Mai/re_chunk_000.pak.patch_005.pak") && !csi::fluffy_source(""), "fluffy: what Fluffy put in the game, nothing of costume_mods");
    const std::string set0 = "; settings\r\nFluffyModManager=D:\\F\r\n; FluffyReplaceOnly=yes\r\n";
    check(!csi::replace_only("") && !csi::replace_only(set0) && csi::with_replace_only(set0, false) == set0, "replace only: off without its line, a comment is no line");
    const std::string set1 = csi::with_replace_only(set0, true), set2 = csi::with_replace_only(set1, false);
    check(csi::replace_only(set1) && set1.rfind(set0, 0) == 0 && !csi::replace_only(set2) && csi::with_replace_only(set2, true) == set1, "replace only: added at the end, then only its value changes");
    check(csi::replace_only("fluffyreplaceonly = On") && !csi::replace_only("FluffyReplaceOnly=maybe") && csi::with_replace_only("FluffyReplaceOnly=0\nX=1", true) == "FluffyReplaceOnly=yes\nX=1",
          "replace only: any case, unknown = off, the other lines untouched");
    const std::vector<uint32_t> listed = { 0, 1, 2, 3, 4, 5, 6, 8, 104 };
    const std::vector<int> drops = slots::ownership::nsfw_drops(listed, { 8 });
    check(drops == std::vector<int>{ 7 }, "list: the hidden outfit's place only is taken out");
    std::vector<uint32_t> after = listed;
    for (int i : drops) after.erase(after.begin() + i);
    check(after == std::vector<uint32_t>({ 0, 1, 2, 3, 4, 5, 6, 104 }), "list: every other outfit keeps its number");
    check(slots::ownership::nsfw_drops(listed, { 5, 6, 8 }) == std::vector<int>({ 7, 6, 5 }) ,
          "list: every mod outfit hidden: the game's outfits and Random stay");
    // Random: the pool is the game's outfits and the slots the player sees (costumes.cpp rand_slots_of: visible(), false for a
    // hidden slot), each draw allowed by rand_allowed (false for a hidden number): both from what the file hides
    std::vector<int> seen_slots;
    for (int s : { 5, 6, 8 }) if (!hidden.count({ 22, s })) seen_slots.push_back(s);
    const std::vector<int> game = { 0, 1, 2 };
    const std::vector<int> pool = slots::rnd::pool_of(&game, seen_slots);
    check(std::find(pool.begin(), pool.end(), 8) == pool.end() && pool.size() == 5, "Random: the hidden outfit is not in the pool");
    slots::rnd::Fighter f;
    std::mt19937 mt(7);
    const slots::rnd::Rng rng = [&mt]() { return static_cast<uint32_t>(mt()); };
    const slots::rnd::Allowed allowed = [&hidden](int c) { return !hidden.count({ 22, c }); };
    bool drew_hidden = false;
    std::set<int> drawn;
    for (int i = 0; i < 400; ++i) {
        const slots::rnd::Draw d = slots::rnd::draw_outfit(f, { 0, 1, 2, 5, 6, 8 }, allowed,
                                                           [](int) { return std::vector<int>{ 0 }; }, rng);
        if (!d.valid()) continue;
        drawn.insert(d.costume);
        drew_hidden |= d.costume == 8;
    }
    check(drawn.size() == 5 && !drew_hidden, "Random: 400 draws, every other outfit drawn, the hidden one never (even when the pool names it)");
    // toggle back: the file shows it again, the draws take it again
    const auto none = csi::hidden_outfits(reg, csi::parse(back));
    slots::rnd::Fighter g;
    bool drew_back = false;
    for (int i = 0; i < 400; ++i)
        drew_back |= slots::rnd::draw_outfit(g, { 0, 1, 2, 5, 6, 8 }, [&none](int c) { return !none.count({ 22, c }); },
                                             [](int) { return std::vector<int>{ 0 }; }, rng).costume == 8;
    check(drew_back, "Random: shown again, it is drawn again");

    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
