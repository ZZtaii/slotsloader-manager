#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Stage slots, startup pass (DllMain, before the costume loader).
//
// Every stage mod found in reframework\stage_mods (archives as downloaded, folders, paks)
// becomes a variant of the stage it changes. Its files are copied into our own patch pak
// under hashes of their own ("natives/stm/_stageslots/<key>/<vanilla hash>"), so nothing
// replaces the vanilla files; the path_to_hash detour serves a variant's copies when that
// variant is selected (stage_redirect.cpp). The stage pak sits right above the mod paks and
// below the costume pak.
//
// Outputs, in reframework\data\SF6_StageSlots_Data:
//   registry.json        the variants per stage, for the native plugin (names, kind tile / variation, preview textures)
//   loader\variants.tsv  the same with every file redirection, reloaded when nothing changed
// Input: reframework\stage_mods\stage_slots.ini, the user's corrections of the tile / variation guess and of names
// (written as a commented template when missing), applied at every start without rebuilding the pak.
//
// Title screen packs (title_slots.hpp) ride in the same pak: the chosen pack of reframework\title_mods has its files
// written at their real paths (no redirection), and reframework\data\SF6_TitleSlots_Data\registry.json lists the packs.
// So do the UI packs of reframework\ui_mods (ui_slots.hpp): every option at private paths, the launch's ticked options at the
// real paths too, reframework\data\SF6_UISlots_Data\registry.json lists them.

#include "ui_slots.hpp"
#include "sound_mods.hpp"

struct StageVariant {
    std::string key;            // stable id: selection state, pak folder
    uint32_t stage_id = 0;      // the game's stage id (ess0000_00 -> 0, ess0100_00 -> 10000)
    std::string ess;            // stage code, ess0000_00
    std::string name;
    std::string author;
    std::string bundle;         // Fluffy bundle name (nameAsBundle), may be empty
    std::string source;         // where it came from, relative to stage_mods
    bool has_preview = false;
    bool has_thumb = false;
    std::vector<std::pair<uint64_t, uint64_t>> redirects;   // vanilla hash -> hash in our pak
    // Files of other stages the mod lends its scenes (stage_classify.hpp, stage_group_builds): vanilla hash -> hash in our pak,
    // served only while this variant's own stage loads (stage_loader_roots), so the stage they belong to stays itself.
    std::vector<std::pair<uint64_t, uint64_t>> borrowed;
    // The game's own copies of its stage's files that a mod replaces in the game and this mod does not bring: vanilla hash -> hash
    // in our pak. Served for a tile (a place of its own): else the replacement's scene, props or lights showed in it.
    std::vector<std::pair<uint64_t, uint64_t>> originals;
    // What it is (stage_classify.hpp): guessed from its files when the pak is built, kept in variants.tsv...
    bool tile_auto = false;
    std::string reason_auto;
    std::string banner;         // where its preview / thumbnail come from: "mod" (its own menu pictures), "screenshot", ""
    // A stage mod's add-on (a music option, 11/12: stage_classify.hpp stage_addon_parents): the key of the mod's variant it is a
    // look of, "" none. Its redirects are that variant's with its own files over them, its pictures that variant's, its kind
    // that variant's (stage_slots.ini applied); listed right after that variant.
    std::string look_of;
    // ...then reframework\stage_mods\stage_slots.ini applied at every start (registry.json only)
    bool tile = false;
    std::string kind_reason;
    std::string mod_name;       // the mod's own name when stage_slots.ini renamed it (or a tile's name tidied), else ""
};

// The title screen's backgrounds, for the switch on a return to the title (stage_redirect.hpp): per background key (a pack's,
// "game" the game's own), the real title files' hashes -> its copies' in the stage pak (only those the pak holds); a title file a
// pack lacks and another background has -> the game's own copy (title_slots::fill_from_game).
struct TitleTables {
    std::vector<std::pair<std::string, std::vector<std::pair<uint64_t, uint64_t>>>> backgrounds;
    std::string launch;                 // the background this launch wrote at the real paths ("game": none written)
    std::string choice;                 // settings.json's title_pack at launch: "" the game's own, a key, "random"
    std::vector<std::string> random_pool;   // every background Random could serve on a visit ("game" + packs with copies)
    std::vector<std::string> playlist_pool; // every background the core's playlist could give the title's movies: every streamed
                                            // title file has its private data and resource file in the pak
    bool has_selection = false;             // settings.json's title_random_pool at launch (the plugin sends changes live)
    std::vector<std::string> selection;
    std::vector<uint64_t> start_hashes; // title_start.mov's real hashes: a new visit of the title (Random draws again)
    std::wstring bag_path;              // SF6_TitleSlots_Data\shuffle.json: Random's bag (title_slots::Bag), shared with the launch's draw
};

// Scans the mods, rebuilds the stage pak when they changed, fills `out` either way.
void stage_loader_run(const wchar_t* game_dir, std::vector<StageVariant>& out);
// What the last stage_loader_run found for the title screen (empty without reframework\title_mods)
const TitleTables& stage_loader_titles();
// What the last stage_loader_run found of the UI packs (not present without reframework\ui_mods)
const ui_slots::Tables& stage_loader_ui();
// The voice choices of reframework\sound_mods (sound_mods::VoiceSlot: a mod's voice of a fighter, its copies the stage pak holds)
const std::vector<sound_mods::VoiceSlot>& stage_loader_voice();
// The VFX slots of reframework\vfx_mods that the stage pak holds the copies of, "key\tfighter\tname\tcontainers\n" each (vfx_mods.hpp,
// SF6VfxSlots_List). cap must hold the text and its NUL: returns its length, the length needed when cap is too small (nothing written),
// -1 before the loader ran.
// merged: the merged slots instead (SF6VfxSlots_Merged).
int stage_loader_vfx_list(char* buf, int cap, bool merged = false);
// Every stage's root level scenes (level/scene/ess/<ess>v.scn.20 and its _high copy, asked for before the stage's other scenes),
// pak hash -> stage id, from the stage index: the redirect knows from them which stage loads (StageVariant::borrowed).
const std::vector<std::pair<uint64_t, uint32_t>>& stage_loader_roots();

// Path of the preview texture of a variant as the engine's resource API takes it.
std::string stage_preview_resource(const std::string& key);
std::string stage_thumb_resource(const std::string& key);
