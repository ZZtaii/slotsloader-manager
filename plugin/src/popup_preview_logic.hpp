// SF6 Slots — Training's popup preview (popup_preview.cpp): what it shows and where, without the game. Unit-tested
// (plugin/tests/popup_preview_test.cpp).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace slots::popuppreview {

// ---- the place: the popup's c_main space (its window, c_WindowBG, is centred on (kWinX, kWinY) there: 850 x 490, its shadow
// 919 x 560; read 01/12 in Training). Our picture is a child of c_main, placed by its centre (ControlPoint CenterCenter), so it
// follows the popup's own fades and moves, whichever way the GUI's y axis runs. Tune these.
constexpr float kWinX = 0, kWinY = -68;           // the window's centre in c_main (c_WindowBG's position)
constexpr float kWinHalfW = 425;                  // half the window's width (e_tex_base, 850)
constexpr float kGap = 36;                        // from the window's right edge to the picture's left edge (its shadow: 34.5)
constexpr float kPicH = 900;                      // the picture's height: most of the screen (Wael 01/12: closer, bigger)
constexpr float kOffY = 248;                      // the picture's centre from the window's centre, vertically: the screen's middle
// The part of the room's render target shown (its pixels, 1920 x 1080): a band around the fighter, who stands about its middle
// (Battle Settings draws the whole target 1:1 from x 320, the fighter between its rows and its summary, about x 1250: target
// x 930). The whole height: the fighter's head to feet.
constexpr float kRttW = 1920, kRttH = 1080;
// Measured in game on 01/12 with the first framing (the whole height, 840 wide around x 960: the fighter came out 400 px
// tall, far right): Mai stands in the target from y 228 (her hat) to 999 (her feet), x 820 to 1244 with her fans out, her
// body about x 1000. So: a band 520 wide around x 1000, from y 60 to 1060, drawn at 0.9 (the fighter about 690 px tall).
constexpr float kSrcCX = 1000, kSrcW = 520;       // the band's centre and width
constexpr float kSrcTop = 60, kSrcH = 1000;       // its top and height
constexpr float kPicW = kPicH * kSrcW / kSrcH;    // the target's pixels kept square: 468
// With the popup's c_main at the screen's 960, 360 (1920 x 1080): the picture from x 1421 to 1889, y 90 to 990
static_assert(kSrcCX - kSrcW / 2 >= 0 && kSrcCX + kSrcW / 2 <= kRttW && kSrcTop >= 0 && kSrcTop + kSrcH <= kRttH, "band inside the target");
static_assert(960 + kWinX + kWinHalfW + kGap + kPicW <= 1920 - 16, "the picture ends inside the screen");

struct Place {
    float x = 0, y = 0, w = 0, h = 0;             // centre and size, in c_main's space
    double u = 0, v = 0, uw = 0, vh = 0;          // the band of the target, in ratio units (via.gui UVType 1)
};
constexpr Place picture_place() {
    Place p;
    p.w = kPicW;
    p.h = kPicH;
    p.x = kWinX + kWinHalfW + kGap + kPicW / 2;
    p.y = kWinY + kOffY;
    p.u = (kSrcCX - kSrcW / 2) / kRttW;
    p.uw = kSrcW / kRttW;
    p.v = kSrcTop / kRttH;
    p.vh = kSrcH / kRttH;
    return p;
}

// ---- the outfit's name: the screen's bottom right, on the guide bar's line (the popup's guide at the bottom left, about y 1040),
// right-aligned (its right middle there, a long name grows to the left), never squeezed nor cut: its region wider than any name.
// In c_main's space (c_main at the screen's 960, 360, y down: the picture's framing, seen 01/12).
constexpr float kNameX = 930, kNameY = 680;       // its right middle: the screen's 1890, 1040 (30 from the right edge)
constexpr float kNameRegionW = 1800, kNameRegionH = 60;
// Their look: the guide bar's text at the bottom left (InputGuide > c_guideBtn > e_text_0_d_*, Wael 01/12: "the same font and
// size"), read from it when it is on screen; these, read in game on 01/12, otherwise. via.Color raw (R in the low byte).
struct TextLook {
    int64_t font_slot = 2;                        // via.gui.FontSlot
    float font[2] = { 23, 23 }, raster[2] = { 46, 46 };
    uint32_t color = 0xFFFFFFFF;
    float glow_blur[2] = { 10, 10 };
    uint32_t glow_color = 0x66000000;
    double glow_strength = 5;
    bool shadow = true;
    float shadow_blur[2] = { 3, 3 };
    double shadow_distance = 0, shadow_rotation = 0, shadow_strength = 10;
    bool auto_rtl = false;
    // read from the guide only (equal to ours on 01/12: the constants leave the copy's)
    bool has_glow = false, glow = false, has_shadow_color = false;
    uint32_t shadow_color = 0;
};
static_assert(960 + kNameX == 1920 - 30 && 360 + kNameY == 1040, "the name's right middle: 30 from the screen's right, the guide's line");
static_assert(960 + kNameX - kNameRegionW >= 0, "its region stays inside the screen");
// The camera's control hints: one line just above the name's, right-aligned on the same right edge (over the picture's foot)
constexpr float kHintsLineStep = 40;
constexpr float kHintsX = kNameX, kHintsY = kNameY - kHintsLineStep;   // the screen's 1890, 1000
static_assert(360 + kHintsY == 1000, "the hints' line: 40 above the name's");
// What they say, as Fighter Settings' camera hint blocks (rto_camera.cpp) with the turn they leave to the game's own block: each
// control's glyphs (the game's icon tags), then its word: turn (right stick / left drag), move (L3 + right stick / middle
// drag), zoom (L2 R2 / wheel down, up)
inline std::string hints_text(bool pad, const std::string& turn, const std::string& move, const std::string& zoom) {
    const std::string gap = "   ";
    const std::string plus = "\xEF\xBC\x8B";      // U+FF0B fullwidth plus (Fighter Settings' Move block)
    if (pad)
        return "<ICON StickR> " + turn + gap + "<ICON BtnL3>" + plus + "<ICON StickR> " + move + gap + "<ICON BtnL2><ICON BtnR2> " + zoom;
    return "<ICON MouseL> " + turn + gap + "<ICON MouseM> " + move + gap + "<ICON MouseWD><ICON MouseWU> " + zoom;
}
// The name shown: a mode borrowing the rows (the Color Mod's DI mode, our costume options) leaves the Costume row showing
// something else: the same outfit keeps its last name. "" = nothing to show
inline std::string name_shown(const std::string& now, bool rows_held, bool same_outfit, const std::string& last) {
    if (rows_held && same_outfit && !last.empty()) return last;
    return now;
}

// ---- what it shows: the popup's Costume and Color rows ----
constexpr int kCarrier = 1;                       // the game colour every Color Mod entry rides on ("02": replay_logic.hpp)
struct Pick {
    int fid = 0, cos = 0, col = 0;
    std::string cm;                               // a Color Mod entry's id ("" the game colour)
    bool operator==(const Pick& o) const { return fid == o.fid && cos == o.cos && col == o.col && cm == o.cm; }
};
struct EntryLabel { std::string label, id; };     // a Color Mod entry: its label as the Color row shows it ("RW 3"), its id
// fid / cos / col: the popup's FighterId, GetCostumeId(), GetColorId(); color_text: what its Color row shows; entries: the
// Color Mod's of that outfit; random_word: the game's "Random" (the Random colour's value); random_outfit: the fighter's
// Random outfit (-1 none); rows_held: the Color Mod's DI mode or our costume options hold the popup's rows (its getters answer
// what it had, the Color row shows something else); last: the previous pick.
// - nothing readable (fid <= 0, cos or col < 0): nothing shown (fid 0);
// - the Random outfit: Outfit 1 in colour 01, as Replays and the game preview it;
// - rows held: the same outfit keeps the entry it showed (on 02), another gets the game colour;
// - the Random colour: colour 01, as Replays previews it;
// - an entry's label: that entry on colour 02;
// - else the game colour.
inline Pick preview_pick(int fid, int cos, int col, const std::string& color_text, const std::vector<EntryLabel>& entries,
                         const std::string& random_word, int random_outfit, bool rows_held, const Pick& last) {
    Pick p;
    if (fid <= 0 || cos < 0 || col < 0) return p;
    p.fid = fid;
    if (random_outfit >= 0 && cos == random_outfit) return p;   // cos 0, col 0
    p.cos = cos;
    p.col = col;
    if (rows_held) {
        if (last.fid == fid && last.cos == cos && !last.cm.empty()) { p.col = kCarrier; p.cm = last.cm; }
        return p;
    }
    if (color_text.empty()) return p;
    if (!random_word.empty() && color_text == random_word) { p.col = 0; return p; }
    for (const EntryLabel& e : entries)
        if (!e.label.empty() && !e.id.empty() && e.label == color_text) { p.col = kCarrier; p.cm = e.id; return p; }
    return p;
}

}  // namespace slots::popuppreview
