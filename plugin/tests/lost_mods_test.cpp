// Unit test of plugin/src/lost_mods_logic.hpp: the mods overdrive_needs_reinstall.json marks gone, and the text of the box said at
// the main menu. Builds with build_lost_mods_test.bat.
#include "../src/lost_mods_logic.hpp"

#include <cstdio>
#include <string>

using namespace slots;

static int g_failed = 0, g_checks = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        std::printf("FAILED: %s\n", what);
    }
}

int main() {
    using lostmods::box_text;
    using lostmods::gone_names;
    check(gone_names("").empty(), "no file: nothing");
    check(gone_names("{not json").empty(), "unreadable: nothing");
    check(gone_names("{\"version\":1,\"mods\":[{\"archive\":\"costume_mods/Ryu/a.zip\",\"mod\":\"a.zip\",\"why\":\"its files could not be read\"}]}").empty(),
          "an older file (no gone), a read that failed: nothing");
    const auto old = gone_names(
        "{\"version\":1,\"mods\":["
        "{\"archive\":\"costume_mods/E. Honda/Honda Kingpin-266-2-0-1749200074.zip\",\"mod\":\"Honda Kingpin-266-2-0-1749200074.zip\",\"why\":\"hollow files not in the previous pak\"},"
        "{\"archive\":\"costume_mods/Ryu/a.zip\",\"mod\":\"a.zip\",\"why\":\"its files could not be read\"},"
        "{\"archive\":\"costume_mods/Elena/e.rar\",\"mod\":\"e.rar\",\"why\":\"cache folder gone\"}"
        "]}");
    check(old.size() == 2 && old[0] == "Honda Kingpin-266-2-0-1749200074.zip" && old[1] == "e.rar",
          "an older file (v1.69.0 to v1.73.3, no gone): its mods left out for good are gone, named by their file");
    check(gone_names("{\"version\":1,\"mods\":[{\"archive\":\"costume_mods/Ryu/a.zip\",\"mod\":\"a.zip\",\"why\":\"cache folder gone\",\"gone\":false}]}").empty(),
          "gone false wins over the reason");
    const std::string list =
        "{\"version\":1,\"mods\":["
        "{\"archive\":\"costume_mods/Elena/Elena Lucha Libre Outfit.rar\",\"mod\":\"Elena Lucha Libre Outfit.rar\",\"name\":\"Elena\",\"why\":\"hollow files not in the previous pak\",\"gone\":true},"
        "{\"archive\":\"costume_mods/Ken/k.zip\",\"mod\":\"k.zip\",\"name\":\"Ken K\",\"why\":\"its files could not be read\",\"gone\":false},"
        "{\"archive\":\"costume_mods/E. Honda/h.zip\",\"mod\":\"Honda Kingpin.zip\",\"why\":\"cache folder gone\",\"gone\":true},"
        "{\"archive\":\"costume_mods_nsfw/Elena/e.zip\",\"mod\":\"e.zip\",\"name\":\"Elena\",\"why\":\"cache folder gone\",\"gone\":true}"
        "]}";
    const auto n = gone_names(list);
    check(n.size() == 2 && n[0] == "Elena" && n[1] == "Honda Kingpin.zip", "gone only, in order, each name once, the file name without a name");

    words::set_lang("en");
    check(box_text({ "Elena" }) == "1 outfit could not be built again: Elena.\nIts files are no longer on this PC. Add it again in "
                                   "SF6 OVERDRIVE MANAGER with the file you downloaded.", "one, en");
    const std::string two = box_text({ "Elena", "Honda Kingpin" });
    check(two.rfind("2 outfits could not be built again: Elena, Honda Kingpin.\n", 0) == 0, "two, en");
    words::set_lang("fr");
    check(box_text({ "Elena", "Honda Kingpin" }).rfind("2 tenues n'ont pas pu \xC3\xAAtre reconstruites : Elena, Honda Kingpin.\n", 0) == 0, "two, fr");
    words::set_lang("ja");
    check(box_text({ "A", "B" }).find("A\xE3\x80\x81" "B") != std::string::npos, "ja: the ideographic comma");
    words::set_lang("en");
    std::vector<std::string> many;
    for (int i = 0; i < 11; ++i) many.push_back("M" + std::to_string(i));
    const std::string t = box_text(many);
    check(t.rfind("11 outfits could not be built again: M0, M1, M2, M3, M4, M5, M6, M7 (+3).\n", 0) == 0, "more than 8: the first 8, then (+3)");
    for (int l = 0; l < words::kLangCount; ++l) {
        words::set_lang(words::kLangs[l]);
        const std::string a = box_text({ "Elena" }), b = box_text({ "Elena", "Kingpin" });
        check(a.find("Elena") != std::string::npos && a.find("SF6 OVERDRIVE MANAGER") != std::string::npos && a.find('%') == std::string::npos,
              "every language: one");
        check(b.find("Kingpin") != std::string::npos && b.find('2') != std::string::npos && b.find('%') == std::string::npos,
              "every language: many");
        check(std::string(words::tr(words::W::LostTitle)) == "SF6 OVERDRIVE EDITION", "every language: the title");
    }
    std::printf("%d checks, %d failed\n%s\n", g_checks, g_failed, g_failed ? "FAIL" : "PASS");
    return g_failed ? 1 : 0;
}
