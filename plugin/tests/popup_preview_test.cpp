// Unit test of plugin/src/popup_preview_logic.hpp (Training's popup preview: what it shows and where). build_popup_preview_test.bat
#include <cmath>
#include <cstdio>
#include "../src/popup_preview_logic.hpp"

using namespace slots::popuppreview;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-96s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}
static bool near(double a, double b) { return std::fabs(a - b) < 1e-3; }
static bool is(const Pick& p, int fid, int cos, int col, const char* cm) { return p.fid == fid && p.cos == cos && p.col == col && p.cm == cm; }

int main() {
    std::printf("The picture's place (c_main's space, the window 850 x 490 centred on 0, -68)\n");
    constexpr Place p = picture_place();
    check(near(p.x - p.w / 2, kWinX + kWinHalfW + kGap), "its left edge: the window's right edge + the gap");
    check(p.x - p.w / 2 > kWinX + 919.0 / 2, "clear of the window's shadow (919 wide)");
    check(960 + p.x + p.w / 2 <= 1920 - 16, "with c_main at the screen's x 960: it ends 16 units or more inside the screen");
    check(near(360 + p.y, 540), "with c_main at the screen's y 360: vertically centred on the screen");
    check(360 + p.y - p.h / 2 >= 16 && 360 + p.y + p.h / 2 <= 1080 - 16, "top and bottom 16 units or more inside the screen");
    check(near(p.w / p.h, (kSrcW / kRttW * 1920.0) / (kSrcH / kRttH * 1080.0)), "the target's pixels stay square");
    check(p.u >= 0 && p.u + p.uw <= 1 && p.v >= 0 && p.v + p.vh <= 1, "the band: inside the target");
    check(p.u * kRttW <= 820 && (p.u + p.uw) * kRttW >= 1244 && p.v * kRttH <= 228 && (p.v + p.vh) * kRttH >= 999,
          "the band holds the fighter measured in game (Mai: x 820 to 1244, y 228 to 999)");
    check(p.h / (p.vh * kRttH) >= 0.85, "drawn at 0.85 or more of the target's size (the first framing: 0.52)");

    std::printf("The outfit's name (c_main at the screen's 960, 360)\n");
    check(near(960 + kNameX, 1890) && near(360 + kNameY, 1040), "its right middle: 30 units from the screen's right edge, on the guide's line");
    check(960 + kNameX - kNameRegionW >= 0 && kNameRegionW >= 1500, "its region: wider than any name, inside the screen");
    check(360 + kNameY + kNameRegionH / 2 <= 1080, "its line: inside the screen");
    check(name_shown("CK Mai C1", false, true, "Outfit 1") == "CK Mai C1", "rows free: the name now");
    check(name_shown("", true, true, "CK Mai C1") == "CK Mai C1", "rows held, the same outfit: its last name");
    check(name_shown("Outfit 2", true, false, "CK Mai C1") == "Outfit 2", "rows held, another outfit: its own name");
    check(name_shown("", false, true, "CK Mai C1").empty(), "rows free, nothing read: nothing");

    std::printf("The camera's hints\n");
    check(near(kHintsX, kNameX) && near(360 + kHintsY, 1000), "one line just above the name's (y 1000), on its right edge");
    check(360 + kHintsY > 360 + p.y + p.h / 2 - 30, "at most over the picture's foot");
    const std::string hp = hints_text(true, "Rotate", "Move", "Zoom"), hm = hints_text(false, "Rotate", "Move", "Zoom");
    check(hp == "<ICON StickR> Rotate   <ICON BtnL3>\xEF\xBC\x8B<ICON StickR> Move   <ICON BtnL2><ICON BtnR2> Zoom",
          "pad: right stick turn, L3 + right stick move, L2 R2 zoom (Fighter Settings' glyphs)");
    check(hm == "<ICON MouseL> Rotate   <ICON MouseM> Move   <ICON MouseWD><ICON MouseWU> Zoom",
          "mouse: left drag turn, middle drag move, wheel zoom (Fighter Settings' glyphs)");

    std::printf("What it shows (Costume / Color rows)\n");
    const std::vector<EntryLabel> cm = { { "RW 1", "colormod/ryu/rw1.user.2" }, { "MC 2", "colormod/ryu/mc2.user.2" } };
    const Pick none;
    check(is(preview_pick(1, 3, 4, "05", cm, "Random", -1, false, none), 1, 3, 4, ""), "a game colour: as the rows say");
    check(is(preview_pick(1, 3, 1, "RW 1", cm, "Random", -1, false, none), 1, 3, kCarrier, "colormod/ryu/rw1.user.2"), "an entry's label: that entry on 02");
    check(is(preview_pick(1, 3, 7, "MC 2", cm, "Random", -1, false, none), 1, 3, kCarrier, "colormod/ryu/mc2.user.2"),
          "an entry's label whatever colour the getter answers: 02");
    check(is(preview_pick(1, 3, 1, "Random", cm, "Random", -1, false, none), 1, 3, 0, ""), "the Random colour: colour 01");
    check(is(preview_pick(1, 9, 5, "05", cm, "Random", 9, false, none), 1, 0, 0, ""), "the Random outfit: Outfit 1 in colour 01");
    check(is(preview_pick(1, 3, 4, "", cm, "Random", -1, false, none), 1, 3, 4, ""), "no text read: the game colour");
    check(is(preview_pick(1, 3, 4, "RW 9", cm, "Random", -1, false, none), 1, 3, 4, ""), "a label no entry has: the game colour");
    check(is(preview_pick(1, 3, 4, "Random", cm, "", -1, false, none), 1, 3, 4, ""), "no Random word known: not taken for Random");
    Pick last; last.fid = 1; last.cos = 3; last.col = kCarrier; last.cm = "colormod/ryu/rw1.user.2";
    check(is(preview_pick(1, 3, 1, "Drive colour", cm, "Random", -1, true, last), 1, 3, kCarrier, "colormod/ryu/rw1.user.2"),
          "rows held by a mode: the entry shown stays");
    check(is(preview_pick(1, 4, 0, "", cm, "Random", -1, true, last), 1, 4, 0, ""), "rows held, another outfit: its game colour");
    check(is(preview_pick(2, 3, 2, "", cm, "Random", -1, true, last), 2, 3, 2, ""), "rows held, another fighter: its game colour");
    check(is(preview_pick(0, 3, 4, "05", cm, "Random", -1, false, none), 0, 0, 0, ""), "no fighter read: nothing");
    check(is(preview_pick(1, -1, 4, "05", cm, "Random", -1, false, none), 0, 0, 0, ""), "no costume read: nothing");
    check(is(preview_pick(1, 3, -1, "05", cm, "Random", -1, false, none), 0, 0, 0, ""), "no colour read: nothing");
    check(is(preview_pick(1, 0, 0, "01", {}, "Random", -1, false, none), 1, 0, 0, ""), "Outfit 1 colour 01 (not the Random outfit): shown");
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
