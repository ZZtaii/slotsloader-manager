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
//   alone: Stage Lighting Overhaul's Suval'hal Arena replaces one). A variation whose files are all the stage's sound files
//   says so in its reason. A stage mod's music options (Moonlit Wilderness, SOTN Bloodlines, SiRN Training Room, 11/12) are
//   neither: tracks of the game's music list (stage_music_only below), no look, no variation (Wael 11/12: "variations must be
//   visual only"). Its other add-ons are LOOKS of the mod's variant (stage_addon_parents below), its kind theirs.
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
// matching section wins (a later, more specific line can refine a whole pack). alias: another name it goes by (a tile's
// name as shown, tidy_tile_name: a section written with the name shown before or after 11/12 names it). nullptr: none.
const StageOverride* find_stage_override(const std::vector<StageOverride>& list, const std::string& key,
                                         const std::string& name, const std::string& source, const std::string& alias = std::string());

// A tile's name as the menus show it, when stage_slots.ini gives none (11/12): " Over Training Room" dropped, at the end or
// inside, in parentheses or not, any case ("Suzaku Castle Over Training Room" -> "Suzaku Castle", "King's Court Over Training
// Room Day Time" -> "King's Court Day Time"); with a bundle name (Fluffy's NameAsBundle), an option name that carries a version
// gives way to it ("SiRN Training Room 1.1" -> "SiRN Training Room"). A version: a last word "1.1", "2.0.3", "v2", "v1.1",
// "(v1.1)"; a plain number is none ("Stage 2"). A name with nothing left stays as it is.
std::string tidy_tile_name(const std::string& name, const std::string& bundle);
// The tiles' names shown: each tidied name, unless it would give two tiles of one stage the same name where their names
// differed (two versions of SiRN Training Room installed: "SiRN Training Room 1.1" keeps its version beside "SiRN Training
// Room"). before: its name until now (the mod's, or stage_slots.ini's); tidied: tidy_tile_name's (before when the ini names it).
struct TileName { uint32_t stage = 0; std::string before, tidied; };
std::vector<std::string> tidy_without_clash(const std::vector<TileName>& tiles);

// ---- a stage mod's add-ons (11/12) ----
// Moonlit Wilderness, SOTN Bloodlines and SiRN Training Room ship their stage (a tile over the Training Room) with options
// that change only the Training Room's music, each marked AddonFor= the mod (SiRN's through a DummyMod title "Choose Stage
// BGM" whose own AddonFor is the bundle's name): Fluffy installs one with its mod only. Taken alone they were 30 variations of
// the plain Training Room playing a stage mod's music. Such an option is a LOOK of its mod's variant: that variant with the
// option's files over it, offered on the mod's entry only (stage_loader.cpp).
struct AddonNode {
    std::string source;          // the archive or folder in stage_mods it comes from
    std::string name, bundle;    // its modinfo's name, NameAsBundle
    std::string addon_for;       // its modinfo's AddonFor ("" none)
    std::string requires_;       // its modinfo's Requires ("" none)
    bool dummy = false;          // a folder holding a modinfo.ini and no files (a DummyMod: a menu title)
    bool sound_only = false;     // its stage files are all sound files (product/sound/)
    std::vector<std::string> stages;   // the stages it has files of (ess codes)
};
// For each node, the node it is an add-on of: an option of its own (never a DummyMod, never an add-on itself), found by the
// name AddonFor gives (else Requires), through DummyMod titles and add-ons of add-ons, by its name or its NameAsBundle in any
// case, in the same source first, then in any. -1: an option of its own (no note; a Requires naming nothing installed; a loop;
// a DummyMod). -2: an AddonFor naming nothing installed: not offered (Fluffy would not install it alone). Without a note, an
// option whose files are all sound files is an add-on of the one other option of its source that is not (and shares a
// stage with it). why: a line per add-on and per node not offered, for the log.
std::vector<int> stage_addon_parents(const std::vector<AddonNode>& nodes, std::vector<std::string>* why = nullptr);

// ---- a stage mod's music (Wael 11/12: its music goes into the game's music list, its stage keeps only its looks) ----
// A file of a stage's music: under product/sound/, a folder or a name of its path past there naming the BGM (wwise/bgm_*.sbnk
// and .spck, their streamed copy, snd_container/cnt_bgm/, snd_eventlist/el_bgm/, snd_package/pac_bgm/, sound_prefab/
// snd_prefab_bgm/; a sound scene such as wtc0404_bgm.scn is none). path: lower case or not, '/' separators.
bool stage_music_file(const std::string& path);
// An option whose stage files (paths as for classify_stage_variant) are all music files: a music option, handed to the added
// music by the stage loader (music_slots.hpp StageSong): never a look, never a variation.
bool stage_music_only(const std::vector<std::string>& paths);

// The template written when stage_slots.ini does not exist yet.
extern const char* kStageOverridesTemplate;
