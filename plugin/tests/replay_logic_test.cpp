// Unit test of plugin/src/replay_logic.hpp: the Replay Outfits tab's row cycling, colour cycling, file round trip.
// Build and run: build_replay_logic_test.bat (prints "all ok" and exits 0 when every check passes).
#define _CRT_SECURE_NO_WARNINGS
#include "../src/replay_logic.hpp"
#include "../src/words.hpp"

#include <cmath>
#include <cstdio>

using namespace slots::replay;

static int fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-72s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}

static Fighter ryu() {
    Fighter f;
    f.fid = 1;
    f.name = "Ryu";
    f.outfits = {
        { 9, "abc123", "zeta Ryu", true, { 0, 1, 2 } },
        { 1, "", "Outfit 2", false, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 } },
        { 0, "", "Outfit 1", false, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 200, 201 } },
        { 5, "def456", "Aloha Ryu", true, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 } },
        { 7, "nocol", "No colours", true, {} },
        { 6, "", "Beta (no mod id)", true, { 0, 1 } },
    };
    sort_outfits(f.outfits);
    return f;
}

int main() {
    const Fighter f = ryu();
    check(f.outfits.size() == 5, "an outfit without colours is dropped");
    check(f.outfits[0].costume == 0 && f.outfits[1].costume == 1, "game outfits first, by costume number");
    check(f.outfits[2].name == "Aloha Ryu" && f.outfits[3].name == "Beta (no mod id)" && f.outfits[4].name == "zeta Ryu",
          "then extra outfits by name, case-insensitive");
    {   // the Random outfit: the last value of the Costume row, its one colour reading Random
        Fighter r = ryu();
        Outfit rnd;
        rnd.costume = 104;
        rnd.extra = true;
        rnd.random = true;
        rnd.name = "Random";
        rnd.colors = { 0 };
        r.outfits.insert(r.outfits.begin(), rnd);
        sort_outfits(r.outfits);
        check(r.outfits.size() == 6 && r.outfits.back().random, "the Random outfit last, whatever its name");
        Choice rc;
        for (int i = 0; i < 6; ++i) rc = cycle_outfit(r, rc, +1);
        check(rc.forced && rc.costume == 104 && rc.color == 0, "Right to the last outfit: Random, its one colour");
        check(choice_color_label(r.outfits.back(), rc) == slots::words::game(slots::words::G::Random), "its colour reads Random");
        check(cycle_color(r, rc, +1) == rc, "its Color row has that one value");
        const std::string text = to_json({ { 1, rc } });
        Choices back;
        check(from_json(text, back) && back[1] == rc, "saved and read back by its number");
    }

    // outfit cycling
    Choice c;
    check(row_text(f, c) == "Default", "no entry: Default");
    c = cycle_outfit(f, c, +1);
    check(c.forced && c.costume == 0 && c.mod_id.empty() && c.color == 0, "Right from Default: Outfit 1, colour 0");
    check(row_text(f, c) == "Outfit 1 - Color 01", "row text of Outfit 1 colour 0");
    c.color = 200;
    check(row_text(f, c) == "Outfit 1 - Color DX 1", "colour 200 shows as the game's DX 1");
    check(color_label(9) == "10" && color_label(100) == "EX 1" && color_label(101) == "EX 2" && color_label(105) == "EX 6" &&
          color_label(207) == "DX 8", "colour names as the game's grid: 10, EX 1 (100), EX 2, EX 6, DX 8");
    c = cycle_outfit(f, c, +1);
    check(c.costume == 1 && c.color == 0, "Outfit 2 has no colour 200: its first colour");
    c.color = 5;
    c = cycle_outfit(f, c, +1);
    check(c.costume == 5 && c.mod_id == "def456" && c.color == 5, "Aloha Ryu keeps colour 5");
    c = cycle_outfit(f, c, +1);
    check(c.costume == 6 && c.mod_id.empty() && c.color == 0, "an extra outfit without a mod id: by its number, no colour 5");
    c = cycle_outfit(f, c, +1);
    check(c.costume == 9 && c.mod_id == "abc123" && c.color == 0, "zeta Ryu has no colour 5: colour 0");
    c = cycle_outfit(f, c, +1);
    check(!c.forced && row_text(f, c) == "Default", "Right from the last outfit: back to Default");
    c = cycle_outfit(f, c, -1);
    check(c.forced && c.costume == 9 && c.mod_id == "abc123", "Left from Default: the last outfit");
    c = cycle_outfit(f, c, -1);
    check(c.costume == 6, "Left again: the previous outfit");
    Fighter empty;
    empty.fid = 99;
    check(!cycle_outfit(empty, Choice{}, +1).forced, "a fighter without outfits stays Default");
    Choice k = cycle_outfit(f, Choice{}, +1);              // Outfit 1
    k.color = 5;
    Choice k2 = cycle_outfit(f, k, +1, false);
    check(k2.costume == 1 && k2.color == 0, "a costume change on the page: the colour goes back to 01");
    k2 = cycle_outfit(f, cycle_outfit(f, k2, +1, false), +1, false);   // Aloha Ryu (colours from 0)
    check(k2.color == 0, "the colour reset again on the next costume");

    // colour cycling
    Choice d;
    check(cycle_color(f, d, +1) == d, "colour key on Default: nothing");
    Choice z = cycle_outfit(f, Choice{}, -1);          // zeta Ryu, colours 0 1 2
    z = cycle_color(f, z, +1);
    check(z.color == 1, "colour key: next colour");
    z = cycle_color(f, z, +1);
    z = cycle_color(f, z, +1);
    check(z.random_color && z.color == 0 && z.colormod.empty() && choice_color_label(f.outfits[4], z) == slots::words::game(slots::words::G::Random),
          "after the last colour: Random (colour 0 for the preview), named with the game's word");
    z = cycle_color(f, z, +1);
    check(z.color == 0 && !z.random_color, "colour key wraps to the first colour");
    z = cycle_color(f, z, -1);
    check(z.random_color, "colour key backwards from the first: Random, the last value");
    z = cycle_color(f, z, -1);
    check(z.color == 2 && !z.random_color, "then the last colour");
    {   // Random as a colour: kept by an outfit change that keeps the colour, never by a costume change on the page
        Choice rz = z;
        rz.random_color = true; rz.color = 0;
        check(cycle_outfit(f, rz, -1, true).random_color, "an outfit change keeping the colour keeps Random");
        check(!cycle_outfit(f, rz, -1, false).random_color, "a costume change: back to 01");
        Choice rr = z; rr.random_color = true; rr.color = 0;
        Choice r2 = rr; r2.random_color = false;
        check(!(rr == r2), "Random is another choice than colour 01");
        Choices rc;
        rc[1] = rr;
        const std::string rt = to_json(rc);
        Choices rb;
        check(rt.find("\"color_random\": true") != std::string::npos && from_json(rt, rb) && rb[1] == rr, "Random survives the file");
        check(from_json("{\"version\":1,\"fighters\":{\"1\":{\"mode\":\"forced\",\"costume\":0,\"color\":3}}}", rb) && !rb[1].random_color && rb[1].color == 3,
              "an older file (no color_random): its colour as written");
    }
    Choice o1 = cycle_outfit(f, Choice{}, +1);
    o1.color = 9;
    o1 = cycle_color(f, o1, +1);
    check(o1.color == 200, "Outfit 1: after colour 9 comes the special colour 200");
    Choice gone;
    gone.forced = true; gone.costume = 42; gone.mod_id = "removed";
    check(row_text(f, gone) == "Default" && outfit_index(f, gone) == -1, "an outfit no longer listed shows Default");
    check(cycle_outfit(f, gone, +1).costume == 0, "Right from a vanished outfit: the first outfit");

    // the Color Mod's entries (RW / MC): after the game colours, each one on colour 1, with its own label
    Fighter g;
    g.fid = 1;
    Outfit vag;
    vag.costume = 8; vag.mod_id = "8cd9"; vag.extra = true; vag.name = "Vagrant Ryu"; vag.colors = { 0, 1, 2 };
    vag.cm = { { "..\\color_mods\\Ryu\\Pack\\esf001_009_cmd_003.user.2", "RW 1" },
               { "..\\color_mods\\Ryu\\MANUALCOLORS_01\\esf001_009_cmd_001.user.2", "MC 1" } };
    g.outfits = { vag };
    Choice v = cycle_outfit(g, Choice{}, +1);
    v.color = 2;
    v = cycle_color(g, v, +1);
    check(v.color == 1 && v.colormod == vag.cm[0].id && row_text(g, v) == "Vagrant Ryu - Color RW 1",
          "after the last game colour: the first Color Mod entry, on colour 1, with its label");
    v = cycle_color(g, v, +1);
    check(v.colormod == vag.cm[1].id && choice_color_label(g.outfits[0], v) == "MC 1", "then the next entry (MC 1)");
    v = cycle_color(g, v, +1);
    check(v.random_color && v.colormod.empty(), "after the entries: Random, the last value");
    v = cycle_color(g, v, +1);
    check(v.color == 0 && v.colormod.empty() && !v.random_color, "then back to the first game colour");
    v = cycle_color(g, cycle_color(g, v, -1), -1);
    check(v.colormod == vag.cm[1].id && !v.random_color, "backwards from the first game colour: Random, then the last entry");
    Choice v1 = v; v1.colormod.clear();
    check(!(v1 == v), "an entry is another choice than the game colour 02");
    Choice gone_cm = v; gone_cm.colormod = "removed";
    check(choice_color_label(g.outfits[0], gone_cm) == "02", "an entry the Color Mod no longer lists: shown as worn, 02");
    check(cycle_outfit(g, v, +1, false).colormod.empty(), "a costume change: back to 01, no entry");
    Fighter h = g;
    h.outfits[0].colors = { 0, 2 };
    Choice w = cycle_outfit(h, Choice{}, +1);
    w = cycle_color(h, cycle_color(h, w, +1), +1);
    check(w.random_color && w.colormod.empty(), "an outfit without colour 1 offers no entry (it is their carrier): 02 then Random");
    w = cycle_color(h, w, +1);
    check(w.color == 0 && !w.random_color, "and back to 01");
    Choices cmf;
    cmf[1] = v;
    Choices cmb;
    const std::string cmt = to_json(cmf);
    check(from_json(cmt, cmb) && cmb[1] == v && cmb[1].color == 1, "a Color Mod entry survives the file (its id, colour 1)");
    check(cmt.find("\"colormod\": \"..\\\\color_mods\\\\Ryu\\\\MANUALCOLORS_01\\\\esf001_009_cmd_001.user.2\"") != std::string::npos,
          "the entry is written by its file path (escaped)");

    // file round trip
    Choices cs;
    cs[1] = cycle_outfit(f, Choice{}, +1);
    Choice m = cycle_outfit(f, cycle_outfit(f, cycle_outfit(f, Choice{}, +1), +1), +1);   // Aloha Ryu
    m.color = 7;
    cs[30] = m;
    cs[2] = Choice{};                                   // Default: never written
    const std::string text = to_json(cs);
    Choices back;
    check(from_json(text, back), "written file parses");
    check(back.size() == 2 && back.count(1) && back.count(30) && !back.count(2), "two forced fighters, Default left out");
    check(back[1] == cs[1] && back[30] == cs[30], "values survive the round trip");
    check(back[1].mod_id.empty() && back[30].mod_id == "def456" && back[30].color == 7, "mod_id only for the extra outfit");
    check(text.find("\"mod_id\"") == text.rfind("\"mod_id\""), "one mod_id key in the file");
    Choices none;
    Choices back2;
    check(from_json(to_json(none), back2) && back2.empty(), "no forced fighter: an empty fighters object");
    check(!from_json("{\"version\":2,\"fighters\":{}}", back2), "another version is refused");
    check(!from_json("not json", back2), "garbage is refused");
    check(from_json("{\"version\":1,\"fighters\":{\"7\":{\"mode\":\"auto\",\"costume\":1},\"x\":{\"mode\":\"forced\",\"costume\":1},"
                    "\"8\":{\"mode\":\"forced\",\"costume\":2,\"color\":3}}}", back2) &&
          back2.size() == 1 && back2[8].costume == 2 && back2[8].color == 3,
          "entries not forced, or with a bad id, are skipped");
    // the stage
    StageChoice st;
    st.forced = true; st.id = 40000;
    const std::string with_stage = to_json(cs, st);
    StageChoice st_back;
    Choices back3;
    check(from_json(with_stage, back3, &st_back) && st_back == st && back3.size() == 2, "a forced stage survives the round trip");
    check(with_stage.find("\"stage\": {\"mode\": \"forced\", \"id\": 40000}") != std::string::npos, "the stage entry as written");
    check(to_json(cs) == to_json(cs, StageChoice{}) && to_json(cs).find("stage") == std::string::npos, "Default stage: no entry");
    check(from_json(to_json(none, st), back3, &st_back) && back3.empty() && st_back.forced && st_back.id == 40000,
          "a forced stage with no forced fighter");
    check(from_json("{\"version\":1,\"fighters\":{},\"stage\":{\"mode\":\"auto\",\"id\":3}}", back3, &st_back) && !st_back.forced,
          "a stage entry that is not forced: Default");
    check(st_back.entry.empty() && from_json(with_stage, back3, &st_back) && st_back.entry.empty(),
          "an older file (no \"entry\"): the stage's own look");
    StageChoice tile;
    tile.forced = true; tile.id = 0; tile.entry = "suzaku_castle";
    const std::string with_tile = to_json(cs, tile);
    check(from_json(with_tile, back3, &st_back) && st_back == tile && st_back.entry == "suzaku_castle",
          "a stage slot (tile / variation) survives the round trip, by its key");
    check(with_tile.find("\"stage\": {\"mode\": \"forced\", \"id\": 0, \"entry\": \"suzaku_castle\"}") != std::string::npos,
          "the stage slot as written");
    StageChoice tile2 = tile; tile2.entry.clear();
    check(!(tile2 == tile), "a stage slot is another choice than the vanilla look of its stage");
    check(stage_image_path(40000) == "Product/GUI/data/Area_Image/ess/ess0400_00/tex_StageImage_ess0400_00_IM.tex" &&
          stage_image_path(400000) == "Product/GUI/data/Area_Image/ess/ess4000_00/tex_StageImage_ess4000_00_IM.tex" &&
          stage_image_path(0) == "Product/GUI/data/Area_Image/ess/ess0000_00/tex_StageImage_ess0000_00_IM.tex",
          "stage picture paths (the game's Stage Settings')");

    // cursor and window
    check(move_cursor(0, -1, 32) == 31 && move_cursor(31, 1, 32) == 0 && move_cursor(4, 1, 32) == 5, "Up / Down wrap");
    check(window_top(0, 0, 32, 14) == 0 && window_top(0, 14, 32, 14) == 1 && window_top(10, 3, 32, 14) == 3, "window follows the cursor");
    check(window_top(0, 31, 32, 14) == 18 && window_top(5, 2, 10, 14) == 0, "window clamped at the end, none when all fit");

    // fighter order and names
    std::vector<Fighter> fs(3);
    fs[0].fid = 99; fs[1].fid = 21; fs[2].fid = 1;
    order_fighters(fs);
    check(fs[0].fid == 21 && fs[1].fid == 1 && fs[2].fid == 99, "grid order (Jamie before Ryu), unknown ids last");
    check(face_path(1) == "Product/GUI/data/Character_Image/001/caracterselect/tex_Esf001_face_L_s_IAM.tex" &&
          face_path(30) == "Product/GUI/data/Character_Image/030/characterselect/tex_Esf030_face_L_s_IAM.tex",
          "portrait paths, both folder spellings");
    check(grid_caption("C. Viper") == "C. VIPER", "grid caption in capitals");
    // 32 cells, 4 columns
    check(grid_move(0, -1, 0, 32, 4) == 3 && grid_move(3, 1, 0, 32, 4) == 0, "Left / Right wrap inside the row");
    check(grid_move(0, 0, -1, 32, 4) == 28 && grid_move(29, 0, 1, 32, 4) == 1, "Up / Down wrap inside the column");
    check(grid_move(1, 0, -1, 30, 4) == 29 && grid_move(29, 0, 1, 30, 4) == 1 && grid_move(3, 0, -1, 30, 4) == 27 &&
          grid_move(27, 0, 1, 30, 4) == 3 && grid_move(28, 1, 0, 30, 4) == 29 &&
          grid_move(29, 1, 0, 30, 4) == 28, "a short last row: wraps to the cells that exist");
    check(slots::words::fighter_name(30) == "C. Viper" && slots::words::fighter_name(23).empty() && slots::words::fighter_caption(30) == "C. VIPER", "fighter names");
    check(game_outfit_name(0) == "Outfit 1" && game_outfit_name(3) == "Outfit 4" && game_outfit_name(4) == "DriveTech Wear",
          "game outfit names");

    // the summary on the right: one line per character set to On, the panel's layout
    {
        Fighter luke;
        luke.fid = 2; luke.name = "Luke";
        luke.outfits = { { 3, "", "Outfit 4", false, { 0, 1, 2 } } };
        Fighter vr = g;                                   // Ryu with Vagrant Ryu and its RW / MC entries
        vr.name = "Ryu";
        std::vector<Fighter> cat = { luke, vr };
        Choices sc;
        check(summary_lines(cat, sc, 20) == std::vector<std::string>{ "Default" }, "summary: nobody On, Default");
        Choice lc; lc.forced = true; lc.costume = 3; lc.color = 0;
        Choice rc = cycle_outfit(vr, Choice{}, +1);
        rc.color = 1; rc.colormod = vag.cm[1].id;
        sc[1] = rc; sc[2] = lc;
        const std::vector<std::string> two = summary_lines(cat, sc, 20);
        check(two.size() == 2 && two[0] == "Luke: Outfit 4, 01" && two[1] == "Ryu: Vagrant Ryu, MC 1",
              "summary: the catalog's order, outfit and colour as the page names them");
        Choice lost; lost.forced = true; lost.costume = 99;
        check(summary_line(luke, lost) == "Luke: Default", "summary: an outfit no longer listed shows Default");
        std::vector<Fighter> many;
        Choices all;
        for (int i = 0; i < 25; ++i) {
            Fighter one = luke; one.fid = 100 + i; one.name = "F" + std::to_string(i);
            many.push_back(one);
            all[one.fid] = lc;
        }
        {   // a line's two parts, in the languages' own patterns
            const LineParts en = line_parts("%s: %s, %s", { "Luke", "Outfit 4", "01" });
            check(en.fixed == "Luke: " && en.moving == "Outfit 4, 01" && en.whole() == "Luke: Outfit 4, 01", "parts: the name and its colon stay, the rest moves");
            const LineParts fr = line_parts("%s : %s, %s", { "Luke", "Type 1", "01" });
            check(fr.fixed == "Luke : " && fr.moving == "Type 1, 01", "parts: French, a space before the colon");
            const LineParts ja = line_parts("%s\xEF\xBC\x9A%s\xE3\x80\x81%s", { "L", "A", "01" });
            check(ja.fixed == "L\xEF\xBC\x9A" && ja.moving == "A\xE3\x80\x81" "01", "parts: Japanese, its own colon and comma");
            const LineParts one_value = line_parts("%s: %s", { "Luke", "Default" });
            check(one_value.fixed == "Luke: " && one_value.moving == "Default", "parts: a name and one value");
            const LineParts pct = line_parts("%s%%: %s", { "A", "b" });
            check(pct.fixed == "A%: " && pct.moving == "b", "parts: a percent sign of the pattern");
            const LineParts no_value = line_parts("nothing", {});
            check(no_value.fixed == "nothing" && no_value.moving.empty(), "parts: no value at all");
        }
        const std::vector<std::string> capped = summary_lines(many, all, 20);
        check(capped.size() == 20 && capped[18] == "F18: Outfit 4, 01" && capped[19] == "+ 6 more",
              "summary: 25 On, 19 lines and \"+ 6 more\"");
        const std::vector<LineParts> capped_parts = summary_parts(many, all, 20);
        check(capped_parts[18].fixed == "F18: " && capped_parts[19].fixed.empty(), "summary: a character's line has a fixed part, \"+ 6 more\" none");
        // Battle Settings > Other's "Game Settings" (read 05/11, its own units): Stage Settings (its picture), Battle BGM,
        // Commentary Settings (6 lines), Side Settings, Battle HUD Design; and as measured on screen (y = 189 + 0.81 x layout)
        using K = SumKind;
        const std::vector<float> ys = summary_layout({ K::Name, K::Picture, K::Name, K::Line, K::Name, K::Line, K::Line, K::Line,
                                                       K::Line, K::Line, K::Line, K::Name, K::Line, K::Name, K::Line });
        const float game[] = { 63, 82, 184, 214, 261, 291, 322, 353, 384, 415, 446, 493, 523, 572, 602 };
        const float screen[] = { 240, 256, 338, 362, 401, 424, 449, 475, 499, 525, 550, 589, 613, 652, 676 };
        bool exact = ys.size() == 15, near = ys.size() == 15;
        for (size_t i = 0; exact && i < ys.size(); ++i) exact = std::fabs(ys[i] - game[i]) <= 2.0f;
        for (size_t i = 0; near && i < ys.size(); ++i) near = std::fabs(189.0f + 0.81f * ys[i] - screen[i]) <= 2.0f;
        check(exact, "summary layout: Battle Settings > Other's panel, its units within 2");
        check(near, "summary layout: the same on screen within 2 px");
        const std::vector<float> page = summary_layout({ K::Name, K::Line, K::Name, K::Line, K::Name, K::Line });
        check(page == std::vector<float>{ 63, 93, 140, 170, 217, 247 }, "summary layout: the character page's three settings");
        const std::vector<float> sl = summary_layout({ K::Name, K::Line, K::Name, K::Picture, K::Line });
        check(sl[3] == sl[2] + kSumPicGap && sl[4] == sl[3] + kSumPicH + kSumLineAfterPic, "summary layout: the stage's name under its picture");
    }

    // the costume options saved per fighter and outfit (replay_options.hpp)
    {
        Choices fc;
        Choice bison; bison.forced = true; bison.costume = 0; bison.color = 2;
        fc[26] = bison;
        OptionStore op;
        op[26]["esf026/game outfit 1"] = { "wesker01" };
        op[26]["esf026/other outfit"] = { "a1", "b2" };
        op[30]["esf030/game outfit 1"] = { "body0001" };       // C. Viper set to Off: its options stay
        const std::string t = to_json(fc, StageChoice{}, op);
        Choices fb; OptionStore ob; StageChoice sb;
        check(from_json(t, fb, &sb, &ob), "options: the file parses");
        check(fb.size() == 1 && fb[26] == bison, "options: only the forced fighter is forced");
        check(ob == op, "options: both outfits of a fighter and an Off fighter's survive the file");
        check(t.find("\"30\": {\"mode\": \"off\", \"options\"") != std::string::npos, "options: an Off fighter is written \"off\"");
        Choices fo; OptionStore oo;
        check(from_json("{\"version\":1,\"fighters\":{\"2\":{\"mode\":\"forced\",\"costume\":1,\"color\":0}}}", fo, nullptr, &oo) &&
              fo.size() == 1 && oo.empty(), "options: a file from before them still loads, none saved");
        Choices fn;
        check(from_json(t, fn) && fn.size() == 1, "options: a caller not asking for them reads the same choices");
        check(to_json(fc) == to_json(fc, StageChoice{}, OptionStore{}), "options: none saved, the file is as before");
        check(to_json(fc).find("options") == std::string::npos, "options: none saved, no key");
        check(from_json("{\"version\":1,\"fighters\":{\"7\":{\"mode\":\"off\",\"options\":{\"m\":[\"a\",3,\"\"],\"n\":\"x\"}}}}", fo, nullptr, &oo) &&
              fo.empty() && oo.size() == 1 && oo[7].size() == 1 && oo[7]["m"] == std::vector<std::string>{ "a" },
              "options: what is not a list of ids is left out");
        // an outfit change on the page: the choice changes, what is saved for the outfits does not depend on it
        Fighter two; two.fid = 26; two.name = "M. Bison";
        two.outfits = { { 0, "", "Outfit 1", false, { 0, 1 } }, { 1, "", "Outfit 2", false, { 0, 1 } } };
        fc[26] = cycle_outfit(two, fc[26], +1, false);
        check(fc[26].costume == 1 && to_json(fc, StageChoice{}, op).find("wesker01") != std::string::npos,
              "options: another outfit chosen, the first one's kept");
        fc.erase(26);
        Choices fd; OptionStore od;
        check(from_json(to_json(fc, StageChoice{}, op), fd, nullptr, &od) && fd.empty() && od == op, "options: the fighter set to Off keeps them");
    }

    // ---- the Battle BGM row (replay_bgm.hpp) ----
    {
        // the game's order: its spin's number + 1 is app.SelectBgm (Self, Opponent, Stage, Random)
        check(static_cast<int>(BgmMode::Character) + 1 == 1 && static_cast<int>(BgmMode::Opponent) + 1 == 2 &&
              static_cast<int>(BgmMode::Stage) + 1 == 3 && static_cast<int>(BgmMode::Random) + 1 == 4, "bgm: the values in the game's order");
        check(BgmChoice{}.mode == BgmMode::Random, "bgm: Random by default");
        check(bgm_cycle(BgmMode::Character, 1) == BgmMode::Opponent && bgm_cycle(BgmMode::Random, 1) == BgmMode::Custom &&
              bgm_cycle(BgmMode::Custom, 1) == BgmMode::Character && bgm_cycle(BgmMode::Character, -1) == BgmMode::Custom,
              "bgm: Left / Right wrap, Custom after the game's values");
        BgmChoice bb;
        check(bgm_set(bb) == -1, "bgm: Random leaves the replay's description alone");
        bb.mode = BgmMode::Character; check(bgm_set(bb) == 1, "bgm: Character is P1 (EBgmSet.Player1)");
        bb.mode = BgmMode::Opponent;  check(bgm_set(bb) == 2, "bgm: Opponent is P2 (EBgmSet.Player2)");
        bb.mode = BgmMode::Stage;     check(bgm_set(bb) == 0, "bgm: Stage (EBgmSet.Stage)");
        bb.mode = BgmMode::Custom;    check(bgm_set(bb) == -1, "bgm: Custom with no list behaves as Random");
        bb.list = { 70034001 };       check(bgm_set(bb) == 1, "bgm: Custom with a list is Player1, whose list the load gets replaced");
        bb.mode = BgmMode::Random;    check(bgm_set(bb) == -1, "bgm: a list kept under another value changes nothing");
        bb.mode = BgmMode::Stage;     check(bgm_set(bb) == 0, "bgm: ...nor under Stage");

        // the list in the file
        {
            const Choices ncw;
            BgmChoice cw; cw.mode = BgmMode::Custom; cw.list = { 70034001, 70034002 };
            const std::string ct = to_json(ncw, StageChoice{}, OptionStore{}, cw);
            check(ct.find("\"bgm\": {\"mode\": \"custom\", \"list\": [70034001, 70034002]}") != std::string::npos, "bgm: the list as the file holds it");
            Choices cc; BgmChoice cb;
            check(from_json(ct, cc, nullptr, nullptr, &cb) && cb == cw, "bgm: the list survives the file");
            cw.mode = BgmMode::Random;
            check(from_json(to_json(ncw, StageChoice{}, OptionStore{}, cw), cc, nullptr, nullptr, &cb) && cb == cw, "bgm: left Custom, the list is kept (Random)");
            cw.mode = BgmMode::Stage;
            check(from_json(to_json(ncw, StageChoice{}, OptionStore{}, cw), cc, nullptr, nullptr, &cb) && cb == cw, "bgm: left Custom, the list is kept (Stage)");
            BgmChoice ce; ce.mode = BgmMode::Custom;
            check(to_json(ncw, StageChoice{}, OptionStore{}, ce).find("list") == std::string::npos, "bgm: an empty list: no key");
            check(from_json("{\"version\":1,\"fighters\":{},\"bgm\":{\"mode\":\"custom\"}}", cc, nullptr, nullptr, &cb) && cb.mode == BgmMode::Custom && cb.list.empty(),
                  "bgm: Custom with no list loads");
            check(from_json("{\"version\":1,\"fighters\":{},\"bgm\":{\"mode\":\"custom\",\"list\":[5,5,\"x\",-1,0,7,4294967296]}}", cc, nullptr, nullptr, &cb) &&
                  cb.list == std::vector<uint32_t>{ 5, 7 }, "bgm: in the list, each track once, only what can be a track");
            std::string many = "{\"version\":1,\"fighters\":{},\"bgm\":{\"mode\":\"custom\",\"list\":[1";
            for (int i = 2; i <= 40; ++i) many += "," + std::to_string(i);
            check(from_json(many + "]}}", cc, nullptr, nullptr, &cb) && cb.list.size() == kBgmListMax, "bgm: at most what the dialog takes");
        }
        // the tracks owned
        check(bgm_keep_owned({ 1, 2, 3 }, { 3, 1, 9 }) == std::vector<uint32_t>{ 1, 3 }, "bgm: a track no longer owned is left out, the order kept");
        check(bgm_keep_owned({ 1, 2 }, { 8 }).empty(), "bgm: none owned: an empty list, which plays as Random");
        check(bgm_keep_owned({ 1, 2 }, {}) == std::vector<uint32_t>{ 1, 2 }, "bgm: what is owned not read: the list as it is");
        check(bgm_keep_owned({ 4, 4 }, { 4 }) == std::vector<uint32_t>{ 4 }, "bgm: each track once");
        // the swap: only on the getter's own copy
        {
            int lists[2] = { 0, 0 };          // two lists at two addresses
            check(bgm_swap_allowed(&lists[0], &lists[1]), "bgm: the swap on the getter's copy");
            check(!bgm_swap_allowed(&lists[1], &lists[1]), "bgm: never on the save's own list");
            check(!bgm_swap_allowed(nullptr, &lists[1]), "bgm: no list, no swap");
            check(bgm_swap_allowed(&lists[0], nullptr), "bgm: a fighter with nothing in the save: its copy");
        }
        check(bgm_custom_line("Custom", 3) == "Custom (3)" && bgm_custom_line("Custom", 0) == "Custom (0)", "bgm: the summary's line");

        const Choices no_c;
        check(to_json(no_c).find("bgm") == std::string::npos && to_json(no_c) == to_json(no_c, StageChoice{}, OptionStore{}, BgmChoice{}),
              "bgm: Random writes no key: a file never touched stays as it was");
        for (const BgmMode bm : { BgmMode::Character, BgmMode::Opponent, BgmMode::Stage, BgmMode::Custom }) {
            BgmChoice bw; bw.mode = bm;
            const std::string bt = to_json(no_c, StageChoice{}, OptionStore{}, bw);
            Choices brc; BgmChoice brb;
            check(from_json(bt, brc, nullptr, nullptr, &brb) && brb == bw, "bgm: the value survives the file");
        }
        Choices brc; BgmChoice brb; brb.mode = BgmMode::Stage;
        check(from_json("{\"version\":1,\"fighters\":{}}", brc, nullptr, nullptr, &brb) && brb.mode == BgmMode::Random, "bgm: an old file loads, Random");
        brb.mode = BgmMode::Stage;
        check(from_json("{\"version\":1,\"fighters\":{},\"bgm\":{\"mode\":\"future\"}}", brc, nullptr, nullptr, &brb) && brb.mode == BgmMode::Random,
              "bgm: a value not known: Random");
        brb.mode = BgmMode::Stage;
        check(from_json("{\"version\":1,\"fighters\":{},\"bgm\":3}", brc, nullptr, nullptr, &brb) && brb.mode == BgmMode::Random, "bgm: not an object: Random");
        BgmChoice bsb; bsb.mode = BgmMode::Opponent;
        StageChoice bst; bst.forced = true; bst.id = 40000;
        Choices bfc; StageChoice brs;
        check(from_json(to_json(no_c, bst, OptionStore{}, bsb), bfc, &brs, nullptr, &brb) && brs == bst && brb == bsb, "bgm: with a stage in the file too");
        check(from_json(to_json(no_c, bst, OptionStore{}, bsb), bfc) && bfc.empty(), "bgm: a caller not asking for it reads the same");

        // a System.Guid's bytes in memory
        uint8_t bg[16] = {};
        const uint8_t want[16] = { 0x31, 0x7b, 0x1a, 0x27, 0xf2, 0xb6, 0x21, 0x43, 0xbd, 0x51, 0xc2, 0xe7, 0xb6, 0xc8, 0x62, 0xf6 };
        check(parse_guid("271a7b31-b6f2-4321-bd51-c2e7b6c862f6", bg) && std::equal(bg, bg + 16, want), "bgm: a GUID's text to its bytes in memory");
        check(bgm_value_guid(BgmMode::Custom) == nullptr && !parse_guid(bgm_value_guid(BgmMode::Custom), bg) && std::string(bgm_value_english(BgmMode::Custom)) == "Custom",
              "bgm: Custom's word is ours, no message");
        check(!parse_guid("271a7b31-b6f2-4321-bd51", bg) && !parse_guid("271a7b31xb6f2-4321-bd51-c2e7b6c862f6", bg) && !parse_guid(nullptr, bg) &&
              !parse_guid("271a7b31-b6f2-4321-bd51-c2e7b6c862f6a", bg), "bgm: not a GUID: refused");
        for (const BgmMode bm : { BgmMode::Character, BgmMode::Opponent, BgmMode::Stage, BgmMode::Random })
            check(parse_guid(bgm_value_guid(bm), bg) && bgm_value_english(bm)[0] != 0, "bgm: each value has its words");
    }

    {   // My Own (22/11): the Costume row's first value, On starts on it; its one colour reads My Own; "mode":"own" in the file
        Fighter o = ryu();
        o.outfits.push_back(own_outfit());
        sort_outfits(o.outfits);
        check(o.outfits.size() == 6 && o.outfits[0].own && o.outfits[0].costume == kOwnCostume, "My Own: kept, first in the list");
        check(o.outfits[1].costume == 0, "My Own: then the game outfits");
        const Choice first = cycle_outfit(o, Choice{}, +1);
        check(first.forced && first.costume == kOwnCostume, "My Own: On from Off starts on it");
        check(cycle_outfit(o, first, -1).forced == false, "My Own: Left from it goes back to Off (the row skips it)");
        check(cycle_outfit(o, first, +1).costume == 0, "My Own: Right from it, Outfit 1");
        check(cycle_color(o, first, +1) == first && cycle_color(o, first, -1) == first, "My Own: one colour, nothing to cycle (no Random)");
        check(choice_color_label(o.outfits[0], first) == o.outfits[0].name && !o.outfits[0].name.empty(), "My Own: its Color row reads My Own");
        check(row_text(o, first).find(o.outfits[0].name) == 0, "My Own: the log line");
        Choice rnd = cycle_outfit(o, first, +1);
        rnd = cycle_color(o, rnd, -1);   // Outfit 1, the colour Random (its last value)
        check(rnd.random_color, "Outfit 1 on Random colour");
        check(!cycle_outfit(o, rnd, -1, true).random_color, "back to My Own: no Random colour carried");
        const std::vector<Fighter> cat = { o };
        const Choices sc = { { 1, first } };
        check(summary_lines(cat, sc, 20) == std::vector<std::string>{ "Ryu: " + o.outfits[0].name }, "My Own: one summary line, no colour");
        const std::string own_text = to_json(sc);
        check(own_text.find("\"mode\": \"own\"") != std::string::npos && own_text.find("costume") == std::string::npos, "My Own: written as mode own");
        Choices own_back;
        check(from_json(own_text, own_back) && own_back.size() == 1 && own_back[1] == first, "My Own: read back");
        check(from_json("{\"version\":1,\"fighters\":{\"1\":{\"mode\":\"own\",\"options\":{\"esf001/x\":[\"a\"]}}}}", own_back) && own_back[1].costume == kOwnCostume,
              "My Own: read with options kept beside it");
    }

    // ---- Character Damage (replay_damage.hpp) ----
    {
        const Choices nd;
        check(to_json(nd) == to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false), "damage: Off writes the file as before");
        check(to_json(nd).find("battle_damage") == std::string::npos, "damage: Off, no key");
        const std::string on = to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, true);
        check(on.find("\"battle_damage\": \"on\"") != std::string::npos, "damage: On written");
        Choices dc; bool db = false;
        check(from_json(on, dc, nullptr, nullptr, nullptr, &db) && db, "damage: On read back");
        db = true;
        check(from_json(to_json(nd), dc, nullptr, nullptr, nullptr, &db) && !db, "damage: no key, Off");
        check(from_json("{\"version\":1,\"fighters\":{},\"battle_damage\":true}", dc, nullptr, nullptr, nullptr, &db) && !db,
              "damage: anything but \"on\" is Off");
        BgmChoice bs; bs.mode = BgmMode::Stage;
        BgmChoice bb;
        check(from_json(to_json(nd, StageChoice{}, OptionStore{}, bs, true), dc, nullptr, nullptr, &bb, &db) && db && bb == bs,
              "damage: beside the music, both kept");
        check(damage_cycle(false, 1) && damage_cycle(false, -1) && !damage_cycle(true, 1) && !damage_cycle(true, -1), "damage: either key turns it");
    }
    // ---- AutoPlay ("autoplay": 1) ----
    {
        const Choices nd;
        Choices ac; bool av = true;
        check(to_json(nd) == to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 0, false), "autoplay: Off writes the file as before");
        check(to_json(nd).find("autoplay") == std::string::npos, "autoplay: Off, no key");
        check(from_json(to_json(nd), ac, nullptr, nullptr, nullptr, nullptr, nullptr, &av) && !av, "autoplay: no key, Off");
        const std::string js = to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 2, true);
        av = false;
        check(from_json(js, ac, nullptr, nullptr, nullptr, nullptr, nullptr, &av) && av, "autoplay: round trip, beside force_replay");
        check(js.find("\"autoplay\": 1") != std::string::npos && js.find("\"force_replay\": 2") != std::string::npos, "autoplay: a plain integer next to force_replay");
        for (const char* bad : { "0", "2", "-1", "\"1\"", "true", "1.5", "null" }) {
            av = true;
            const std::string bj = std::string("{\"version\":1,\"fighters\":{},\"autoplay\":") + bad + "}";
            check(from_json(bj, ac, nullptr, nullptr, nullptr, nullptr, nullptr, &av) && !av, (std::string("autoplay: anything but 1 is Off: ") + bad).c_str());
        }
        check(autoplay_cycle(false, 1) && autoplay_cycle(false, -1) && !autoplay_cycle(true, 1) && !autoplay_cycle(true, -1), "autoplay: either key turns it");
    }
    // ---- Faster Replay ("faster_replay": a bit mask, 1 intros, 2 rounds, 4 K.O., 8 demos) ----
    {
        const Choices nd;
        Choices fc; int fv = 7; bool av = false;
        check(to_json(nd) == to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 0, false, 0), "faster: 0 writes the file as before");
        check(to_json(nd).find("faster_replay") == std::string::npos, "faster: 0, no key");
        check(from_json(to_json(nd), fc, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &fv) && fv == 0, "faster: no key, 0");
        for (int fm = 0; fm <= kFasterAll; ++fm) {
            const std::string js = to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 0, false, fm);
            fv = 7;
            check(from_json(js, fc, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &fv) && fv == fm, "faster: round trip of every mask");
            if (fm) check(js.find("\"faster_replay\": " + std::to_string(fm)) != std::string::npos, "faster: a plain integer under \"faster_replay\"");
        }
        const std::string both = to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 2, true, 5);
        fv = 0; av = false;
        check(from_json(both, fc, nullptr, nullptr, nullptr, nullptr, nullptr, &av, &fv) && fv == 5 && av, "faster: beside autoplay, both kept");
        check(to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 0, false, 99).find("faster_replay") == std::string::npos, "faster: out of range never written");
        for (const char* bad : { "0", "64", "-1", "\"1\"", "true", "1.5", "null" }) {
            fv = 7;
            const std::string bj = std::string("{\"version\":1,\"fighters\":{},\"faster_replay\":") + bad + "}";
            check(from_json(bj, fc, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &fv) && fv == 0, (std::string("faster: out of range or not an integer is 0: ") + bad).c_str());
        }
        {   // a file written before the page: 1 meant "everything" and now reads as the intros only
            fv = 0;
            check(from_json("{\"version\":1,\"fighters\":{},\"faster_replay\":1}", fc, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &fv) && fv == kFasterIntros,
                  "faster: an old file's 1 is the intros");
        }
        check(faster_toggle(0, kFasterKo) == 4 && faster_toggle(5, kFasterIntros) == 4 && faster_toggle(15, kFasterDemos) == 7, "faster: a bit toggles alone");
        check(faster_count(0) == 0 && faster_count(5) == 2 && faster_count(15) == 4 && faster_count(31) == 5 && faster_count(63) == 6, "faster: the count of bits On");
        check(faster_toggle(15, kFasterWinner) == 31 && faster_toggle(31, kFasterWinner) == 15, "faster: the winner's banner bit");
    }
    // ---- Force Replay Watching ("force_replay": 0 / 1 / 2) ----
    {
        const Choices nd;
        Choices fc; int fv = 7;
        check(to_json(nd) == to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 0), "force: Off writes the file as before");
        check(to_json(nd).find("force_replay") == std::string::npos, "force: Off, no key");
        check(from_json(to_json(nd), fc, nullptr, nullptr, nullptr, nullptr, &fv) && fv == 0, "force: no key, 0");
        for (int fm : { 0, 1, 2 }) {
            const std::string js = to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, fm);
            fv = 7;
            check(from_json(js, fc, nullptr, nullptr, nullptr, nullptr, &fv) && fv == fm, "force: round trip");
            if (fm) check(js.find("\"force_replay\": " + std::to_string(fm)) != std::string::npos, "force: a plain integer under \"force_replay\"");
        }
        for (const char* bad : { "3", "-1", "9", "\"2\"", "true", "1.5", "null" }) {
            fv = 7;
            const std::string js = std::string("{\"version\":1,\"fighters\":{},\"force_replay\":") + bad + "}";
            check(from_json(js, fc, nullptr, nullptr, nullptr, nullptr, &fv) && fv == 0, (std::string("force: out of range or not an integer is 0: ") + bad).c_str());
        }
        check(to_json(nd, StageChoice{}, OptionStore{}, BgmChoice{}, false, 5).find("force_replay") == std::string::npos, "force: out of range never written");
        BgmChoice bs; bs.mode = BgmMode::Stage; BgmChoice bb; bool db = false;
        check(from_json(to_json(nd, StageChoice{}, OptionStore{}, bs, true, 2), fc, nullptr, nullptr, &bb, &db, &fv) && fv == 2 && db && bb == bs,
              "force: beside the music and the damage, all kept");
        check(force_cycle(0, 1) == 1 && force_cycle(1, 1) == 2 && force_cycle(2, 1) == 0, "force: Right, round the end");
        check(force_cycle(2, -1) == 1 && force_cycle(1, -1) == 0 && force_cycle(0, -1) == 2, "force: Left, round the start");
        check(std::string(force_value_english(0)) == "Off" && std::string(force_value_english(1)) == "After every set" &&
              std::string(force_value_english(2)) == "After every lost set", "force: the values in English");
    }
    // the game's own modes (FBattleConfig.IsDamageExp, read 30/11) and the decision for a fighter built
    {
        bool in = true, out = true;
        for (int gm : { 1, 3, 4, 8, 19, 20, 21, 22, 23 }) in = in && game_damage_mode(gm);
        for (int gm : { -1, 0, 2, 5, 7, 14, 15, 16, 17, 18, 24, 25, 63, 64 }) out = out && !game_damage_mode(gm);
        check(in, "damage: the game has it in its offline battle modes");
        check(out, "damage: and in no other (Training, ranked, casual, the hub, Custom Room, REPLAY, spectate)");
        check(damage_decide(true, true, false, kModeReplay, false, 0, true, 0) == DamageWhy::Make, "damage: a replay's P1: made");
        check(damage_decide(true, true, false, kModeReplay, false, 1, true, 3) == DamageWhy::Make, "damage: a replay's P2: made");
        check(damage_decide(false, true, false, kModeReplay, false, 0, true, 0) == DamageWhy::Off, "damage: the row Off: nothing");
        check(damage_decide(true, false, false, kModeReplay, false, 0, true, 0) == DamageWhy::NotArmed, "damage: no replay armed: nothing");
        check(damage_decide(true, true, true, kModeReplay, false, 0, true, 0) == DamageWhy::Has, "damage: one there already: never two");
        check(damage_decide(true, true, false, 2, false, 0, true, 0) == DamageWhy::NotReplay, "damage: Training's mode: nothing");
        check(damage_decide(true, true, false, 3, false, 0, true, 0) == DamageWhy::GameDoes, "damage: Versus: the game's own");
        check(damage_decide(true, true, false, kModeReplay, true, 0, true, 0) == DamageWhy::Make, "damage: a replay of an online match's P1: made");
        check(damage_decide(true, true, false, kModeReplay, true, 1, true, 1) == DamageWhy::Make, "damage: a replay of an online match's P2: made");
        check(damage_decide(true, true, false, 14, true, 0, true, 0) == DamageWhy::NotReplay, "damage: a live ranked match: nothing");
        check(static_cast<int>(DamageWhy::Count) * 3 <= 64, "damage: one log bit per reason and side");
        check(damage_decide(true, true, false, kModeReplay, false, 2, true, 0) == DamageWhy::BadPlayer, "damage: a third fighter: nothing");
        check(damage_decide(true, true, false, kModeReplay, false, -1, true, 0) == DamageWhy::BadPlayer, "damage: no player index: nothing");
        check(damage_decide(true, true, false, kModeReplay, false, 0, false, 0) == DamageWhy::Fields, "damage: the fields moved: nothing");
        check(damage_decide(true, true, false, kModeReplay, false, 0, true, kDamageMakesMax) == DamageWhy::Cap, "damage: the cap");
        check(std::string(damage_why_text(DamageWhy::Make)) == "made", "damage: its words");
        check(std::string(damage_value_english(true)) == "Show" && std::string(damage_value_english(false)) == "Hide",
              "damage: the values as Options > Character Damage writes them (Show, Hide)");
        check(to_json(Choices{}, StageChoice{}, OptionStore{}, BgmChoice{}, true).find("\"battle_damage\": \"on\"") != std::string::npos,
              "damage: Show is still stored as \"on\" (the file's key and value stable)");
        // Options' Character Damage read as On: our components, armed, in REPLAY only
        check(damage_override(true, kModeReplay, true), "damage: row On, Options Off: our component's Update reads On");
        check(!damage_override(false, kModeReplay, true), "damage: disarmed (row Off, the replay ended, a throw): the game's own value");
        check(!damage_override(true, kModeReplay, false), "damage: a component the game made: the game's own value");
        check(!damage_override(true, 3, true) && !damage_override(true, 2, true) && !damage_override(true, 14, true),
              "damage: Versus, Training, ranked: the game's own value");
        check(!damage_override(true, -1, true), "damage: no battle mode read: the game's own value");
        // Options' Character Damage Online (Wael 02/12): every live online battle, never a replay, never twice
        check(online_decide(true, false, false, 14, true, 0, true, 0) == DamageWhy::Make, "online damage: ranked P1: made");
        check(online_decide(true, false, false, 14, true, 1, true, 1) == DamageWhy::Make, "online damage: ranked P2: made");
        check(online_decide(true, false, false, 25, true, 0, true, 0) == DamageWhy::Make, "online damage: spectating: made");
        check(online_decide(false, false, false, 14, true, 0, true, 0) == DamageWhy::Off, "online damage: the row on Hide: nothing");
        check(online_decide(true, false, false, 2, false, 0, true, 0) == DamageWhy::NotOnline, "online damage: Training: nothing");
        check(online_decide(true, false, false, 3, false, 0, true, 0) == DamageWhy::NotOnline, "online damage: offline Versus: the game's own");
        check(online_decide(true, false, false, kModeReplay, true, 0, true, 0) == DamageWhy::IsReplay,
              "online damage: a replay of an online match keeps the flag: the Replays row decides");
        check(online_decide(true, true, false, 14, true, 0, true, 0) == DamageWhy::Broken, "online damage: after a throw: off for the session");
        check(online_decide(true, false, true, 14, true, 0, true, 0) == DamageWhy::Has, "online damage: one there already: never two");
        check(online_decide(true, false, false, 14, true, 0, false, 0) == DamageWhy::Fields, "online damage: the fields moved: nothing");
        check(online_decide(true, false, false, 3, true, 0, true, 0) == DamageWhy::GameDoes, "online damage: a mode the game has it in: never two");
        check(online_decide(true, false, false, 14, true, 2, true, 0) == DamageWhy::BadPlayer, "online damage: a third fighter: nothing");
        check(online_decide(true, false, false, 14, true, 0, true, kDamageMakesMax) == DamageWhy::Cap, "online damage: the cap");
        check(static_cast<int>(DamageWhy::Count) * 3 <= 64, "online damage: still one log bit per reason and side");
        check(damage_byte(true, 14, false, true) == 1 && damage_byte(true, 14, false, false) == 0,
              "online damage: our component reads the row: Show 1, Hide 0 (whatever Options says)");
        check(damage_byte(false, 14, true, true) == -1 && damage_byte(false, kModeReplay, true, true) == -1,
              "online damage: a component the game made: its own value");
        check(damage_byte(true, kModeReplay, true, false) == 1 && damage_byte(true, kModeReplay, false, true) == -1,
              "online damage: a replay's component: the Replays row as before");
        check(online_damage_choice(true) == 1 && online_damage_choice(false) == 2 && online_damage_from_choice(1) &&
              !online_damage_from_choice(2) && !online_damage_from_choice(0), "online damage: the row's values Show 1, Hide 2");
    }

    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
