#pragma once
// Stage slots: what a stage mod is, from the files it replaces (pure logic, no game, no Windows: stagetest --selftest).
//
// A TILE is a different stage built over a vanilla one (a Suzaku Castle port over the Training Room): it gets its own
// entry in the stage grids (Battle Settings > Other > Stage Settings, Training's Change Stage). A VARIATION only tweaks
// its stage (lighting, materials, a few textures): it is cycled on that stage's own entry. Rule, checked against the 15
// mods on PC3 on 2026-11-05 (38 variants: 8 tiles, all over the Training Room, 30 variations):
//   tile when the variant replaces the stage's root prop scene  environment/stage/scene/ess/<ess>/<ess>_env.scn.*
//                                   its arena mesh             environment/stage/resource/ess/<ess>/<ess>(_00).mesh.*
//                                   or ships collision         *.mcol.*
//                                   or adds >= 20 files the game does not have
//   variation otherwise (light / camera / skydome scenes, materials, textures, effects, env_props_* scenes, a level scene
//   alone: Stage Lighting Overhaul's Suval'hal Arena replaces one).
// reframework\stage_mods\stage_slots.ini overrides the guess per variant (kind=, name=).

#include <cstdint>
#include <string>
#include <vector>

struct StageKind {
    bool tile = false;
    std::string reason;          // why, for registry.json and the log
};

// ess: the variant's stage code (ess0000_00). paths: the variant's files, lower case, '/' separators, as long as known
// (natives/stm/product/...; a pak entry the stage index does not name has no path: count it in new_files only).
// new_files: files of the variant that are not files of the game's stage index (the mod's own new files).
StageKind classify_stage_variant(const std::string& ess, const std::vector<std::string>& paths, size_t new_files);

// A mod that changes the files of several stages is split into one variant per stage. Some of those stages are not changed
// at all: the mod only lends the scenes it builds a few of their assets (SiRN Training Room, a Training Room mod, ships
// Metro City's spark effect, named by its own Training Room VFX scene; SFV Dojo, also over the Training Room, ships
// Colosseo's sky textures, used by its light scene through the game's Colosseo sky material). Such a group gets no
// variant of its own (it was a tile showing the stage unchanged, 04/12): its files go with the stage that uses them.
//
// True when the group builds its stage: one of its files is a scene (*.scn.*) or the stage's arena mesh. paths as above.
bool stage_group_builds(const std::string& ess, const std::vector<std::string>& paths);
// The folder a game file sits in, as the game's own files name it: lower case, natives/stm/ (and streaming/) left out,
// up to its last '/' ("natives/stm/streaming/product/light/skydome/ess1200_00/skybase_ess1200_00.tex.241101895" ->
// "product/light/skydome/ess1200_00/"). "" when it has none.
std::string resource_folder(const std::string& path);
// Whether a file can name other files (scenes, prefabs, materials, user data, effects): what is searched for the names.
bool may_name_files(const std::string& path);
// lowered: a file's bytes, A-Z lowered. True when it holds `needle` (lower case ASCII) as ASCII or as UTF-16LE text.
bool data_names(const std::vector<uint8_t>& lowered, const std::string& needle);

// One section of stage_slots.ini.
struct StageOverride {
    std::string section;         // as written
    std::string kind;            // "tile", "variation" or "" (not set)
    std::string name;            // "" = not set
};

// [section] then key=value lines; ';' and '#' start comments; keys are case-insensitive; a value "tile" / "variation" only
// for kind (anything else is ignored and reported in bad, one line each).
std::vector<StageOverride> parse_stage_overrides(const std::string& text, std::vector<std::string>* bad = nullptr);

// The section that names this variant: its key, its name (the mod's), its source (relative to stage_mods), the first part
// of its source (the archive or folder in stage_mods) or that part without its extension; case-insensitive. The last
// matching section wins (a later, more specific line can refine a whole pack). nullptr: none.
const StageOverride* find_stage_override(const std::vector<StageOverride>& list, const std::string& key,
                                         const std::string& name, const std::string& source);

// The template written when stage_slots.ini does not exist yet.
extern const char* kStageOverridesTemplate;
