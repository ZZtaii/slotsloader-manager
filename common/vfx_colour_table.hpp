#pragma once
// A fighter's VFX colour table (19/12/2026): where each colour of its effects sits in the game's own files, made from the game by
// tools/vfx_colour/make_tables.py and shipped with the Color Mod (reframework/data/SF6_ColorModNative_data/vfx_colour/esfNNN.txt).
// Read by the stage loader, which serves the fighter's two COLOUR slots (vfx_mods: one private copy of its effects per settings page,
// P1 and P2, each colour nudged so that the copy's colours are its own in memory), and by the Color Mod, which paints them live
// (colour_live.cpp). Format: the tool's header. A file is used only where the game's still has the size and crc32 the table names.
#include <cstdint>
#include <string>
#include <vector>

namespace vfx_colour {

struct Triple {
    uint8_t kind = 0;                  // 0: three u8 (r g b), 1: three f32
    uint32_t off[3] = {};              // file offsets of r, g, b
    double v[3] = {};                  // the game's values (times its picture's hue where the table names the picture: TexFile)
};
struct EfxFile {
    std::string path;                  // natives path, lower case, with its version ("natives/stm/product/vfx/.../x.efx.3474371")
    uint64_t size = 0;
    uint32_t crc = 0;                  // crc32 of the game's file
    std::vector<Triple> tri;
};
struct ProvRow {
    uint32_t off = 0;                  // the red byte of the parameter's colour
    uint32_t rgba = 0;                 // the game's colour, r the low byte
    std::string name;                  // the extern parameter's name (KeyColor, BrushColor1...)
};
struct ProvFile {
    std::string path, short_name;      // natives path; its file name without extension, lower case ("epvs_esf027_skill_2710")
    uint64_t size = 0;
    uint32_t crc = 0;
    std::vector<ProvRow> rows;
};
// A picture of light or fire that holds one hue itself: served in grey beside the colours, whose values carry its hue
struct TexFile {
    std::string path;                  // natives path, lower case, with its version
    uint64_t size = 0;
    uint32_t crc = 0;
};
struct Table {
    int fighter = 0;
    std::vector<TexFile> tex;
    std::vector<EfxFile> efx;
    std::vector<ProvFile> prov;
};

// The table's text read; false (why said) when it is not a table
bool parse(const std::string& text, Table& out, std::string* why = nullptr);
// The table of a file
bool read(const std::wstring& path, Table& out, std::string* why = nullptr);

uint32_t crc32(const uint8_t* data, size_t n);

// The page's copy of a game file: `data` (the game's bytes) with each colour nudged, P1 (page 1): each u8 the table's ^ 1, each f32 + 0.001; P2:
// ^ 2, + 0.002; a provider's colour: its red byte ^ page. False, data unchanged, when the game's file is not the one the table was made
// from (size, crc32) or an offset falls outside it.
bool nudge(const EfxFile& f, std::vector<uint8_t>& data, int page);
bool nudge(const ProvFile& f, std::vector<uint8_t>& data, int page);

// The slot's place as the loader lists it (vfx_slots.tsv's rel column): "colour/esf027/p1"
std::string slot_rel(int fighter, int page);
// fighter and page of such a rel; false for any other
bool parse_slot_rel(const std::string& rel, int& fighter, int& page);
// The file name of a fighter's table: "esf027.txt"
std::string table_name(int fighter);

}  // namespace vfx_colour
