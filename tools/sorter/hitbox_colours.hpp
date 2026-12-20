// SF6 OVERDRIVE MANAGER -- More > Hitbox Colours: the colour, the fill opacity and the outline thickness of each box kind of the
// Training Lab's hitbox display, kept in the Training Lab's own settings file, reframework\data\SF6_TrainingLab\config.json:
//     "box_colours": {"hitbox": {"rgb": "FF0000", "alpha": 255, "outline": 3}, ...}
// (traininglab/src/box_colours.hpp: the kinds, their defaults, the reader the game uses and the patch). The Manager changes that
// one key and nothing else: the file is read again right before each write, the key's value replaced in its text (added as the
// first member when missing, taken out when every kind is back at its default), every other byte kept, and the file written whole
// through a temporary file replaced in one move (costume_show.hpp's show_write_file). The Training Lab reads the file again about
// 2 seconds after it changes: the colours change on screen while the game runs.
//
// Nothing is written where the Training Lab is not installed (no reframework\plugins\SF6_TrainingLab.dll), nor into a file that
// holds no JSON object.
#pragma once

#include <cstdint>
#include <string>

#include "../../traininglab/src/box_colours.hpp"

// Under the game folder
inline constexpr const wchar_t* kHbConfigRel = L"reframework\\data\\SF6_TrainingLab\\config.json";
inline constexpr const wchar_t* kHbOldConfigRel = L"reframework\\data\\native_boxes.json";   // the module's first builds (the game copies it once)
inline constexpr const wchar_t* kHbPluginRel = L"reframework\\plugins\\SF6_TrainingLab.dll";

struct HbFile {
    bool installed = false;            // the Training Lab is in the game folder
    bool exists = false;               // its settings file is there
    unsigned long error = 0;           // there but not readable now (its Windows error): the defaults are shown, nothing is written
    bc::Table table;                   // the colours the game would read (the defaults where the file says nothing)
    int own_line = 1;                  // the outline thickness of a kind that has none of its own (table.c[k].line 0), in pixels,
                                       // bc::kLineMin .. kLineMax: the display's own, from the file's "line_px" (absent or 0: 1,
                                       // 2 with "renderer": "primitive", as the game takes it)
};
HbFile hb_load(const std::wstring& game_dir);

enum class HbSave { Ok, NotInstalled, NotSettings, Failed };   // NotSettings: the file holds no JSON object (never overwritten)
// The table written into the settings file (see above). Failed: *error is the Windows error, the file is as it was.
HbSave hb_save(const std::wstring& game_dir, const bc::Table& t, unsigned long* error = nullptr);

// The colour picker's values: hue 0..359, saturation and brightness 0..100; the fill opacity 0..100 % of the file's 0..255
void hb_rgb_to_hsv(uint32_t rgb, int& h, int& s, int& v);
uint32_t hb_hsv_to_rgb(int h, int s, int v);
int hb_alpha_to_percent(uint32_t alpha);
uint32_t hb_percent_to_alpha(int percent);
// The outline thickness kind k is drawn with, in pixels: its own, else the display's (f.own_line)
int hb_line(const HbFile& f, int k);
// What is kept for kind k when its thickness is set to px: px, or 0 (none of its own) when px is the display's own thickness
uint32_t hb_line_value(const HbFile& f, int px);

// tests (--hitbox-colours): what hb_load reads, one JSON line
std::string hb_json(const HbFile& f);
